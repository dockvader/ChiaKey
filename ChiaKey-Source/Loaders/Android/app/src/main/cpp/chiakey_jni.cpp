#include <android/log.h>
#include <jni.h>
#include <sqlite3.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "AndroidBigramLookup.h"
#include "ChiaKeyCore/ChiaKeyCore.h"
#include "FastZhuyinIndex.h"
#include "OVBase.h"
#include "OVKey.h"

namespace {

constexpr const char* kLogTag = "ChiaKeyJNI";

// Convert UTF-8 std::string to Java String via UTF-16 to avoid Modified UTF-8
// issues with supplementary CJK Extension B+ code points and emojis.
jstring Utf8ToJString(JNIEnv* env, const std::string& utf8) {
  std::vector<jchar> utf16;
  utf16.reserve(utf8.size());
  size_t i = 0;
  const size_t n = utf8.size();
  while (i < n) {
    uint32_t cp = 0;
    const unsigned char c = static_cast<unsigned char>(utf8[i]);
    if (c < 0x80) {
      cp = c;
      i += 1;
    } else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
      cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(utf8[i + 1]) & 0x3F);
      i += 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
      cp = ((c & 0x0F) << 12) |
           ((static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 6) |
           (static_cast<unsigned char>(utf8[i + 2]) & 0x3F);
      i += 3;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
      cp = ((c & 0x07) << 18) |
           ((static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 12) |
           ((static_cast<unsigned char>(utf8[i + 2]) & 0x3F) << 6) |
           (static_cast<unsigned char>(utf8[i + 3]) & 0x3F);
      i += 4;
    } else {
      cp = 0xFFFD;
      i += 1;
    }

    if (cp <= 0xFFFF) {
      utf16.push_back(static_cast<jchar>(cp));
    } else if (cp <= 0x10FFFF) {
      cp -= 0x10000;
      utf16.push_back(static_cast<jchar>(0xD800 + (cp >> 10)));
      utf16.push_back(static_cast<jchar>(0xDC00 + (cp & 0x3FF)));
    } else {
      utf16.push_back(0xFFFD);
    }
  }
  return env->NewString(utf16.empty() ? reinterpret_cast<const jchar*>(u"") : utf16.data(),
                        static_cast<jsize>(utf16.size()));
}

std::string JStringToUtf8(JNIEnv* env, jstring jstr) {
  if (!jstr) return {};
  const jsize len = env->GetStringLength(jstr);
  if (len <= 0) return {};
  const jchar* chars = env->GetStringChars(jstr, nullptr);
  if (!chars) return {};

  std::string out;
  out.reserve(static_cast<size_t>(len) * 3);
  for (jsize i = 0; i < len; ++i) {
    uint32_t cp = chars[i];
    if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < len) {
      const uint32_t low = chars[i + 1];
      if (low >= 0xDC00 && low <= 0xDFFF) {
        cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
        ++i;
      }
    }
    if (cp < 0x80) {
      out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
      out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }
  env->ReleaseStringChars(jstr, chars);
  return out;
}

unsigned CodePointCount(const std::string& utf8) {
  unsigned count = 0;
  for (unsigned char c : utf8) {
    if ((c & 0xC0) != 0x80) ++count;
  }
  return count;
}

std::string SubstringByCodePoints(const std::string& utf8, unsigned start, unsigned length) {
  size_t begin = utf8.size();
  size_t end = utf8.size();
  unsigned index = 0;
  for (size_t i = 0; i <= utf8.size(); ++i) {
    const bool boundary =
        i == utf8.size() || (static_cast<unsigned char>(utf8[i]) & 0xC0) != 0x80;
    if (!boundary) continue;
    if (index == start) begin = i;
    if (index == start + length) {
      end = i;
      break;
    }
    ++index;
  }
  return begin >= end ? std::string() : utf8.substr(begin, end - begin);
}

std::string LastCodePoint(const std::string& utf8) {
  if (utf8.empty()) return {};
  size_t i = utf8.size() - 1;
  while (i > 0 && (static_cast<unsigned char>(utf8[i]) & 0xC0) == 0x80) {
    --i;
  }
  return utf8.substr(i);
}

struct BridgeState {
  std::mutex mutex;
  std::shared_ptr<ChiaKey::Runtime> runtime;
  std::unique_ptr<ChiaKey::Engine> engine;
  sqlite3* associatedDb = nullptr;
  sqlite3_stmt* associatedStmt = nullptr;
  ChiaKeyAndroid::FastZhuyinIndex fastIndex;
  ChiaKeyAndroid::AndroidBigramLookup bigramLookup;
  std::string pendingCommit;
  bool associatedEnabled = true;

  struct BigramAdapter : public ChiaKeyAndroid::BigramScoreSource {
    const ChiaKeyAndroid::AndroidBigramLookup* store = nullptr;
    bool findScore(const std::string& prevText, const std::string& currReading,
                   const std::string& currText, double* outScore) const override {
      return store && store->findScore(prevText, currReading, currText, outScore);
    }
  };

  void closeAssociatedDbLocked() {
    fastIndex.clear();
    bigramLookup.closeAndClear();
    if (associatedStmt) {
      sqlite3_finalize(associatedStmt);
      associatedStmt = nullptr;
    }
    if (associatedDb) {
      sqlite3_close(associatedDb);
      associatedDb = nullptr;
    }
  }

  void openAssociatedDbLocked(const std::string& lexiconDbPath) {
    closeAssociatedDbLocked();
    if (lexiconDbPath.empty()) return;
    if (sqlite3_open_v2(lexiconDbPath.c_str(), &associatedDb, SQLITE_OPEN_READONLY, nullptr) !=
        SQLITE_OK) {
      __android_log_print(ANDROID_LOG_WARN, kLogTag,
                          "Cannot open associated_phrases DB %s", lexiconDbPath.c_str());
      closeAssociatedDbLocked();
      return;
    }
    if (sqlite3_prepare_v2(associatedDb,
                           "SELECT data FROM associated_phrases WHERE headchar = ?",
                           -1, &associatedStmt, nullptr) != SQLITE_OK) {
      __android_log_print(ANDROID_LOG_WARN, kLogTag,
                          "associated_phrases table unavailable in %s", lexiconDbPath.c_str());
      if (associatedStmt) {
        sqlite3_finalize(associatedStmt);
        associatedStmt = nullptr;
      }
    }
    if (fastIndex.loadFromSqlite(associatedDb)) {
      __android_log_print(ANDROID_LOG_INFO, kLogTag,
                          "FastZhuyinIndex loaded %zu entries", fastIndex.entryCount());
    } else {
      __android_log_print(ANDROID_LOG_WARN, kLogTag,
                          "FastZhuyinIndex failed to load unigrams from %s", lexiconDbPath.c_str());
    }
    // Open sibling bigrams.ckb for real ChiaKey context ranking and next-word predictions.
    const size_t slash = lexiconDbPath.find_last_of('/');
    if (slash != std::string::npos) {
      const std::string bigramsPath = lexiconDbPath.substr(0, slash + 1) + "bigrams.ckb";
      std::string err;
      if (bigramLookup.openAndIndex(bigramsPath, &err)) {
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                            "AndroidBigramLookup opened %s (%zu entries, %zu rows)",
                            bigramsPath.c_str(), bigramLookup.entryCount(),
                            bigramLookup.rowCount());
      } else {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                            "AndroidBigramLookup failed for %s: %s",
                            bigramsPath.c_str(), err.c_str());
      }
    }
  }

  void collectCommitLocked() {
    if (!engine) return;
    const ChiaKey::EngineState state = engine->snapshot();
    if (!state.committedText.empty()) {
      pendingCommit += state.committedText;
      engine->acknowledgeCommit();
    }
  }

  std::string commitCompositionLocked() {
    if (!engine) return {};
    for (int attempt = 0; attempt < 3 && engine->isComposing(); ++attempt) {
      if (engine->snapshot().candidateState.visible) {
        ChiaKey::KeyEvent esc;
        esc.keyCode = OpenVanilla::OVKeyCode::Esc;
        engine->handleKey(esc);
      }
      ChiaKey::KeyEvent ret;
      ret.keyCode = OpenVanilla::OVKeyCode::Return;
      engine->handleKey(ret);
      collectCommitLocked();
    }
    if (engine->isComposing()) {
      pendingCommit += engine->snapshot().composingText;
      engine->reset();
    }
    std::string out;
    out.swap(pendingCommit);
    return out;
  }

  void shutdownLocked() {
    engine.reset();
    if (runtime) {
      runtime->saveLearning();
      runtime.reset();
    }
    closeAssociatedDbLocked();
    pendingCommit.clear();
  }
};

BridgeState& GetState() {
  static BridgeState state;
  return state;
}

std::vector<std::string> SplitCsv(const char* text, size_t maxCount) {
  std::vector<std::string> items;
  if (!text || !*text || maxCount == 0) return items;
  std::unordered_set<std::string> seen;
  const char* p = text;
  while (*p && items.size() < maxCount) {
    const char* comma = std::strchr(p, ',');
    const size_t len = comma ? static_cast<size_t>(comma - p) : std::strlen(p);
    if (len > 0) {
      std::string item(p, len);
      if (seen.insert(item).second) {
        items.push_back(std::move(item));
      }
    }
    if (!comma) break;
    p = comma + 1;
  }
  return items;
}

jobjectArray MakeStringArray(JNIEnv* env, const std::vector<std::string>& items) {
  jclass stringClass = env->FindClass("java/lang/String");
  jobjectArray array = env->NewObjectArray(static_cast<jsize>(items.size()), stringClass, nullptr);
  for (size_t i = 0; i < items.size(); ++i) {
    jstring js = Utf8ToJString(env, items[i]);
    env->SetObjectArrayElement(array, static_cast<jsize>(i), js);
    env->DeleteLocalRef(js);
  }
  env->DeleteLocalRef(stringClass);
  return array;
}

jbooleanArray MakeBooleanArray(JNIEnv* env, const std::vector<bool>& items) {
  jbooleanArray array = env->NewBooleanArray(static_cast<jsize>(items.size()));
  if (!items.empty()) {
    std::vector<jboolean> buf(items.size());
    for (size_t i = 0; i < items.size(); ++i) {
      buf[i] = items[i] ? JNI_TRUE : JNI_FALSE;
    }
    env->SetBooleanArrayRegion(array, 0, static_cast<jsize>(buf.size()), buf.data());
  }
  return array;
}

}  // namespace

extern "C" {

JNIEXPORT jstring JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeInit(
    JNIEnv* env, jobject /*thiz*/,
    jstring jLoadedPath, jstring jResourcePath, jstring jWritablePath,
    jstring jLexiconDbPath, jstring jLexiconPackageRoot,
    jstring jKeyboardLayout, jboolean jAssociatedEnabled, jboolean jLearningPaused) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  state.shutdownLocked();

  ChiaKey::RuntimePaths paths;
  paths.loadedPath = JStringToUtf8(env, jLoadedPath);
  paths.resourcePath = JStringToUtf8(env, jResourcePath);
  paths.writablePath = JStringToUtf8(env, jWritablePath);
  paths.lexiconDatabasePath = JStringToUtf8(env, jLexiconDbPath);
  paths.lexiconPackageRoot = JStringToUtf8(env, jLexiconPackageRoot);

  ChiaKey::EngineConfig config;
  config.locale = "zh_TW";
  config.keyboardLayout = JStringToUtf8(env, jKeyboardLayout);
  if (config.keyboardLayout.empty()) config.keyboardLayout = "Standard";
  config.horizontalCandidatePanel = true;
  config.expandableCandidatePanel = false;
  config.showCandidateListWithSpace = true;
  config.toneKeyReplacesPreviousTone = true;
  config.punctuationWidth = "FullWidth";
  config.learningPaused = (jLearningPaused == JNI_TRUE);
  config.composingTextBufferSize = 40;

  std::string error;
  state.runtime = ChiaKey::Runtime::Create(paths, config, &error);
  if (!state.runtime) {
    if (error.empty()) error = "Failed to initialize ChiaKey runtime";
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Runtime::Create failed: %s", error.c_str());
    return Utf8ToJString(env, error);
  }

  state.runtime->setPrimaryInputMethod(ChiaKey::Runtime::SmartMandarinIdentifier());
  state.associatedEnabled = (jAssociatedEnabled == JNI_TRUE);
  state.runtime->setAssociatedPhrasesEnabled(state.associatedEnabled);

  state.engine = state.runtime->createEngine(&error);
  if (!state.engine) {
    if (error.empty()) error = "Failed to create ChiaKey engine";
    state.runtime.reset();
    return Utf8ToJString(env, error);
  }

  // Open the active lexicon DB read-only for fast Gboard-style associated phrase lookups.
  std::string activeDb = paths.lexiconDatabasePath;
  const std::string pkgName = state.runtime->lexiconPackageName();
  if (!pkgName.empty() && !paths.lexiconPackageRoot.empty()) {
    // Package DBs live under <root>/f<F>/packages/<pkgName>/lexicon.db; probe f3 then f2.
    for (const char* fmt : {"f3", "f2"}) {
      const std::string candidate =
          paths.lexiconPackageRoot + "/" + fmt + "/packages/" + pkgName + "/lexicon.db";
      sqlite3* probe = nullptr;
      if (sqlite3_open_v2(candidate.c_str(), &probe, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK) {
        sqlite3_close(probe);
        activeDb = candidate;
        break;
      }
      if (probe) sqlite3_close(probe);
    }
  }
  state.openAssociatedDbLocked(activeDb);

  __android_log_print(ANDROID_LOG_INFO, kLogTag,
                      "ChiaKey initialized (version=%s, db=%s)",
                      state.runtime->lexiconPackageVersion().c_str(), activeDb.c_str());
  return nullptr;
}

JNIEXPORT void JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeShutdown(JNIEnv* /*env*/, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  state.shutdownLocked();
}

JNIEXPORT jboolean JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeIsReady(JNIEnv* /*env*/, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  return (state.runtime && state.engine) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeSetConfig(
    JNIEnv* env, jobject /*thiz*/, jstring jKeyboardLayout,
    jboolean jAssociatedEnabled, jboolean jLearningPaused) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (!state.runtime) return;

  ChiaKey::EngineConfig cfg = state.runtime->config();
  const std::string layout = JStringToUtf8(env, jKeyboardLayout);
  if (!layout.empty()) cfg.keyboardLayout = layout;
  cfg.learningPaused = (jLearningPaused == JNI_TRUE);
  state.runtime->setConfig(cfg);

  const bool assoc = (jAssociatedEnabled == JNI_TRUE);
  if (assoc != state.associatedEnabled) {
    state.associatedEnabled = assoc;
    state.runtime->setAssociatedPhrasesEnabled(assoc);
  }
}

JNIEXPORT jboolean JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeHandleKey(
    JNIEnv* env, jobject /*thiz*/,
    jint keyCode, jstring jReceivedString,
    jboolean shift, jboolean ctrl, jboolean alt, jboolean directText) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (!state.engine) return JNI_FALSE;

  ChiaKey::KeyEvent event;
  event.keyCode = static_cast<int>(keyCode);
  event.receivedString = JStringToUtf8(env, jReceivedString);
  event.modifiers.shift = (shift == JNI_TRUE);
  event.modifiers.ctrl = (ctrl == JNI_TRUE);
  event.modifiers.alt = (alt == JNI_TRUE);
  event.modifiers.directText = (directText == JNI_TRUE);

  const bool handled = state.engine->handleKey(event);
  state.collectCommitLocked();
  return handled ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeHandleAsciiKey(
    JNIEnv* /*env*/, jobject /*thiz*/, jchar asciiChar, jboolean shift) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (!state.engine) return JNI_FALSE;

  ChiaKey::KeyModifiers modifiers;
  modifiers.shift = (shift == JNI_TRUE);
  const bool handled = state.engine->handleAsciiKey(static_cast<char>(asciiChar), modifiers);
  state.collectCommitLocked();
  return handled ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeSelectCandidate(
    JNIEnv* /*env*/, jobject /*thiz*/, jint index) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (!state.engine || index < 0) return JNI_FALSE;

  const bool ok = state.engine->selectCandidate(static_cast<size_t>(index));
  state.collectCommitLocked();
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeReset(JNIEnv* /*env*/, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (state.engine) state.engine->reset();
  state.pendingCommit.clear();
}

JNIEXPORT jstring JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeCommitComposition(
    JNIEnv* env, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  return Utf8ToJString(env, state.commitCompositionLocked());
}

JNIEXPORT jboolean JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeIsComposing(
    JNIEnv* /*env*/, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  return (state.engine && state.engine->isComposing()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobject JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeSnapshot(JNIEnv* env, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (!state.engine) return nullptr;

  state.collectCommitLocked();
  const ChiaKey::EngineState snap = state.engine->snapshot();

  // Merge composingText and readingText at the cursor position (same as Linux/macOS/Windows).
  const unsigned composingLen = CodePointCount(snap.composingText);
  const unsigned cursor = std::min<unsigned>(static_cast<unsigned>(snap.cursorPosition), composingLen);
  const unsigned readingLen = CodePointCount(snap.readingText);
  const std::string preedit =
      SubstringByCodePoints(snap.composingText, 0, cursor) + snap.readingText +
      SubstringByCodePoints(snap.composingText, cursor, composingLen - cursor);

  unsigned highlightStart = static_cast<unsigned>(snap.highlight.location);
  if (snap.highlight.length > 0 && highlightStart >= cursor) {
    highlightStart += readingLen;
  }

  std::string committed;
  committed.swap(state.pendingCommit);

  jclass cls = env->FindClass("org/chiakey/android/core/EngineState");
  if (!cls) return nullptr;
  jmethodID ctor = env->GetMethodID(
      cls, "<init>",
      "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;"
      "III[Ljava/lang/String;[ZZZIZLjava/lang/String;Z)V");
  if (!ctor) {
    env->DeleteLocalRef(cls);
    return nullptr;
  }

  jstring jReading = Utf8ToJString(env, snap.readingText);
  jstring jComposing = Utf8ToJString(env, snap.composingText);
  jstring jPreedit = Utf8ToJString(env, preedit);
  jstring jCommitted = Utf8ToJString(env, committed);
  jobjectArray jCandidates = MakeStringArray(env, snap.candidateState.candidates);
  jbooleanArray jContextPicks = MakeBooleanArray(env, snap.candidateState.contextPicks);
  jstring jTooltip = Utf8ToJString(env, snap.tooltip);

  jobject result = env->NewObject(
      cls, ctor,
      jReading, jComposing, jPreedit, jCommitted,
      static_cast<jint>(cursor + readingLen),
      static_cast<jint>(highlightStart),
      static_cast<jint>(snap.highlight.length),
      jCandidates, jContextPicks,
      snap.candidateState.visible ? JNI_TRUE : JNI_FALSE,
      snap.candidateState.phraseCompletion ? JNI_TRUE : JNI_FALSE,
      static_cast<jint>(snap.candidateState.highlightedCandidateIndex),
      snap.candidateState.horizontal ? JNI_TRUE : JNI_FALSE,
      jTooltip,
      snap.beeped ? JNI_TRUE : JNI_FALSE);

  env->DeleteLocalRef(jReading);
  env->DeleteLocalRef(jComposing);
  env->DeleteLocalRef(jPreedit);
  env->DeleteLocalRef(jCommitted);
  env->DeleteLocalRef(jCandidates);
  env->DeleteLocalRef(jContextPicks);
  env->DeleteLocalRef(jTooltip);
  env->DeleteLocalRef(cls);
  return result;
}

JNIEXPORT void JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeAcknowledgeCommit(
    JNIEnv* /*env*/, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (state.engine) state.engine->acknowledgeCommit();
  state.pendingCommit.clear();
}

JNIEXPORT jobjectArray JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeQueryAssociatedPhrases(
    JNIEnv* env, jobject /*thiz*/, jstring jText, jint limit) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  std::vector<std::string> results;
  if (!state.associatedEnabled || limit <= 0) {
    return MakeStringArray(env, results);
  }

  const size_t maxItems = static_cast<size_t>(limit);
  const std::string text = JStringToUtf8(env, jText);
  const std::string headChar = LastCodePoint(text);
  if (text.empty()) return MakeStringArray(env, results);

  std::unordered_set<std::string> seen;
  auto pushUnique = [&](const std::string& item) {
    if (item.empty() || results.size() >= maxItems) return;
    if (seen.insert(item).second) results.push_back(item);
  };

  // 1. Primary: real ChiaKey bigrams.ckb next-word predictions for the exact word just typed.
  if (state.bigramLookup.isOpen()) {
    const auto exactNext = state.bigramLookup.topNextWords(text, maxItems);
    for (const auto& w : exactNext) pushUnique(w.text);

    // If multi-char phrase had few outgoing rows, also check the trailing character.
    if (results.size() < maxItems / 2 && !headChar.empty() && headChar != text) {
      const auto charNext = state.bigramLookup.topNextWords(headChar, maxItems);
      for (const auto& w : charNext) pushUnique(w.text);
    }
  }

  // 2. Supplement/fallback: ChiaKey's curated associated_phrases table by trailing character.
  if (state.associatedStmt && !headChar.empty() && results.size() < maxItems) {
    sqlite3_reset(state.associatedStmt);
    sqlite3_clear_bindings(state.associatedStmt);
    sqlite3_bind_text(state.associatedStmt, 1, headChar.c_str(),
                      static_cast<int>(headChar.size()), SQLITE_TRANSIENT);
    if (sqlite3_step(state.associatedStmt) == SQLITE_ROW) {
      const unsigned char* col = sqlite3_column_text(state.associatedStmt, 0);
      if (col) {
        const auto csv = SplitCsv(reinterpret_cast<const char*>(col), maxItems);
        for (const auto& item : csv) pushUnique(item);
      }
    }
    sqlite3_reset(state.associatedStmt);
  }
  return MakeStringArray(env, results);
}

JNIEXPORT jobject JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeQueryFastZhuyin(
    JNIEnv* env, jobject /*thiz*/, jstring jZhuyin, jstring jPrevText, jint limit) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (limit <= 0 || state.fastIndex.entryCount() == 0) return nullptr;

  const std::string zhuyin = JStringToUtf8(env, jZhuyin);
  const std::string prevText = JStringToUtf8(env, jPrevText);
  BridgeState::BigramAdapter adapter;
  adapter.store = state.bigramLookup.isOpen() ? &state.bigramLookup : nullptr;
  const ChiaKeyAndroid::FastQueryResult res =
      state.fastIndex.query(zhuyin, static_cast<size_t>(limit), prevText,
                            adapter.store ? &adapter : nullptr);

  jclass cls = env->FindClass("org/chiakey/android/core/FastZhuyinResult");
  if (!cls) return nullptr;
  jmethodID ctor = env->GetMethodID(
      cls, "<init>",
      "([Ljava/lang/String;[Ljava/lang/String;[ILjava/lang/String;)V");
  if (!ctor) {
    env->DeleteLocalRef(cls);
    return nullptr;
  }

  std::vector<std::string> candidateTexts;
  std::vector<jint> consumed;
  candidateTexts.reserve(res.candidates.size());
  consumed.reserve(res.candidates.size());
  for (const auto& c : res.candidates) {
    candidateTexts.push_back(c.text);
    consumed.push_back(static_cast<jint>(c.consumedSyllables));
  }

  jobjectArray jSyllables = MakeStringArray(env, res.syllableTexts);
  jobjectArray jCandidates = MakeStringArray(env, candidateTexts);
  jintArray jConsumed = env->NewIntArray(static_cast<jsize>(consumed.size()));
  if (!consumed.empty()) {
    env->SetIntArrayRegion(jConsumed, 0, static_cast<jsize>(consumed.size()), consumed.data());
  }
  jstring jBest = Utf8ToJString(env, res.bestPreviewText);

  jobject out = env->NewObject(cls, ctor, jSyllables, jCandidates, jConsumed, jBest);

  env->DeleteLocalRef(jSyllables);
  env->DeleteLocalRef(jCandidates);
  env->DeleteLocalRef(jConsumed);
  env->DeleteLocalRef(jBest);
  env->DeleteLocalRef(cls);
  return out;
}

JNIEXPORT void JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeRecordUserSelection(
    JNIEnv* env, jobject /*thiz*/, jstring jText) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  state.fastIndex.recordUserSelection(JStringToUtf8(env, jText));
}

JNIEXPORT jstring JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeLexiconVersion(
    JNIEnv* env, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (!state.runtime) return Utf8ToJString(env, "");
  return Utf8ToJString(env, state.runtime->lexiconPackageVersion());
}

JNIEXPORT jboolean JNICALL
Java_org_chiakey_android_core_ChiaKeyNative_nativeSaveLearning(
    JNIEnv* /*env*/, jobject /*thiz*/) {
  BridgeState& state = GetState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (!state.runtime) return JNI_TRUE;
  return state.runtime->saveLearning() ? JNI_TRUE : JNI_FALSE;
}

}  // extern "C"
