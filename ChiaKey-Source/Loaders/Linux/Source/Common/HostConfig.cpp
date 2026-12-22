//
// HostConfig.cpp
//

#include "HostConfig.h"

#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>

#ifndef CHIAKEY_DATA_DIR
#define CHIAKEY_DATA_DIR "/usr/share/chiakey"
#endif

namespace ChiaKeyLinux {

namespace {

constexpr const char* kGroup = "ChiaKey";

// Written when there is no file yet: the defaults, each with what it does,
// in the user's language. Load() reads the same keys back.
constexpr const char* kTemplate = R"(# 千秋輸入法 Linux 版設定（IBus 版與 Fcitx 5 版共用）。存檔後切換一次視窗或輸入框即套用，不必重開輸入法。

[ChiaKey]
# 注音鍵盤排列：Standard（大千）、ETen（倚天）、Hsu（許氏）、ETen26、IBM、HanyuPinyin
KeyboardLayout=Standard
# 選字鍵，也決定每頁候選字數
SelectionKeys=1234567890
# 候選字橫排
HorizontalCandidates=false
# 組字時按空白鍵開候選字
ShowCandidateListWithSpace=true
# 候選字游標在詞尾（KeyKey 的「選字時游標在詞後」）
CandidateCursorAtEndOfTargetBlock=false
# Esc 清除整個組字區
ClearComposingTextWithEsc=false
# Shift+英文字母一律送出大寫
ShiftAlwaysCommitsUppercase=false
# 先按 ` 再按標點，輸入全形標點
BacktickPunctuationPrefix=false
# 沒有注音時按聲調鍵，改前一個字的聲調
ToneKeyReplacesPreviousTone=true
# 標點寬度：Lexicon、FullWidth、HalfWidth、Remembered
PunctuationWidth=Lexicon
# 暫停學習：選字不再影響之後的排序
LearningPaused=false
# 組字區最多幾個字，超過時自動送出前面的字
ComposingTextBufferSize=20
# 輸入法：留空為智慧注音（SmartMandarin），TraditionalMandarin 為傳統注音
InputMethod=
# 聯想詞
AssociatedPhrases=false
# 單按 Shift 切換中英
ShiftTogglesMode=true
# 新的輸入框以中文開始
StartInChinese=true
)";

bool GetBool(GKeyFile* file, const char* key, bool fallback) {
  GError* error = nullptr;
  const gboolean value = g_key_file_get_boolean(file, kGroup, key, &error);
  if (error) {
    g_error_free(error);
    return fallback;
  }
  return value;
}

std::string GetString(GKeyFile* file, const char* key, const std::string& fallback) {
  gchar* value = g_key_file_get_string(file, kGroup, key, nullptr);
  if (!value) return fallback;
  g_strstrip(value);
  std::string result = value;
  g_free(value);
  return result;
}

int GetInt(GKeyFile* file, const char* key, int fallback) {
  GError* error = nullptr;
  const gint value = g_key_file_get_integer(file, kGroup, key, &error);
  if (error) {
    g_error_free(error);
    return fallback;
  }
  return value;
}

}  // namespace

std::string HostConfig::Path() {
  gchar* path = g_build_filename(g_get_user_config_dir(), "chiakey", "chiakey.conf", nullptr);
  std::string result = path;
  g_free(path);
  return result;
}

std::time_t HostConfig::ModificationTime() {
  GStatBuf info;
  if (g_stat(Path().c_str(), &info) != 0) return 0;
  return info.st_mtime;
}

HostConfig HostConfig::Load() {
  HostConfig config;
  // defaults that differ from ChiaKey::EngineConfig's
  config.engine.horizontalCandidatePanel = false;
  config.engine.candidateSelectionKeys = "1234567890";

  const std::string path = Path();
  if (!g_file_test(path.c_str(), G_FILE_TEST_EXISTS)) {
    gchar* directory = g_path_get_dirname(path.c_str());
    g_mkdir_with_parents(directory, 0700);
    g_free(directory);
    g_file_set_contents(path.c_str(), kTemplate, -1, nullptr);
  }

  GKeyFile* file = g_key_file_new();
  if (g_key_file_load_from_file(file, path.c_str(), G_KEY_FILE_NONE, nullptr)) {
    ChiaKey::EngineConfig& engine = config.engine;
    engine.keyboardLayout = GetString(file, "KeyboardLayout", engine.keyboardLayout);
    if (engine.keyboardLayout.empty()) engine.keyboardLayout = "Standard";
    engine.candidateSelectionKeys = GetString(file, "SelectionKeys", engine.candidateSelectionKeys);
    if (engine.candidateSelectionKeys.empty()) engine.candidateSelectionKeys = "1234567890";
    engine.horizontalCandidatePanel = GetBool(file, "HorizontalCandidates", engine.horizontalCandidatePanel);
    engine.showCandidateListWithSpace =
        GetBool(file, "ShowCandidateListWithSpace", engine.showCandidateListWithSpace);
    engine.candidateCursorAtEndOfTargetBlock =
        GetBool(file, "CandidateCursorAtEndOfTargetBlock", engine.candidateCursorAtEndOfTargetBlock);
    engine.clearComposingTextWithEsc =
        GetBool(file, "ClearComposingTextWithEsc", engine.clearComposingTextWithEsc);
    engine.shiftKeyAlwaysCommitUppercaseCharacters =
        GetBool(file, "ShiftAlwaysCommitsUppercase", engine.shiftKeyAlwaysCommitUppercaseCharacters);
    engine.backtickPunctuationPrefix =
        GetBool(file, "BacktickPunctuationPrefix", engine.backtickPunctuationPrefix);
    engine.toneKeyReplacesPreviousTone =
        GetBool(file, "ToneKeyReplacesPreviousTone", engine.toneKeyReplacesPreviousTone);
    engine.punctuationWidth = GetString(file, "PunctuationWidth", engine.punctuationWidth);
    if (engine.punctuationWidth.empty()) engine.punctuationWidth = "Lexicon";
    engine.learningPaused = GetBool(file, "LearningPaused", engine.learningPaused);
    const int bufferSize = GetInt(file, "ComposingTextBufferSize",
                                  static_cast<int>(engine.composingTextBufferSize));
    if (bufferSize >= 4 && bufferSize <= 100) engine.composingTextBufferSize = bufferSize;
    config.inputMethod = GetString(file, "InputMethod", config.inputMethod);
    config.associatedPhrases = GetBool(file, "AssociatedPhrases", config.associatedPhrases);
    config.shiftTogglesMode = GetBool(file, "ShiftTogglesMode", config.shiftTogglesMode);
    config.startInChinese = GetBool(file, "StartInChinese", config.startInChinese);
  }
  g_key_file_free(file);
  // The engine can expand a vertical list into columns of pages (Right
  // arrow); IBus's lookup table and the Fcitx candidate list show one list only, so it is never expanded.
  config.engine.expandableCandidatePanel = false;
  return config;
}

bool HostConfig::save() const {
  const std::string path = Path();
  GKeyFile* file = g_key_file_new();
  // keep the comments of the file the user may have edited
  if (!g_key_file_load_from_file(file, path.c_str(), G_KEY_FILE_KEEP_COMMENTS, nullptr)) {
    g_key_file_load_from_data(file, kTemplate, -1, G_KEY_FILE_KEEP_COMMENTS, nullptr);
  }
  g_key_file_set_boolean(file, kGroup, "LearningPaused", engine.learningPaused);
  g_key_file_set_boolean(file, kGroup, "AssociatedPhrases", associatedPhrases);
  g_key_file_set_string(file, kGroup, "InputMethod", inputMethod.c_str());
  gchar* directory = g_path_get_dirname(path.c_str());
  g_mkdir_with_parents(directory, 0700);
  g_free(directory);
  const bool saved = g_key_file_save_to_file(file, path.c_str(), nullptr);
  g_key_file_free(file);
  return saved;
}

std::string DataDirectory() {
  const char* overridden = g_getenv("CHIAKEY_DATA_DIR");
  return overridden && *overridden ? overridden : CHIAKEY_DATA_DIR;
}

std::string LexiconDatabasePath() {
  // for running from a build tree and for tests
  const char* overridden = g_getenv("CHIAKEY_LEXICON_DB");
  if (overridden && *overridden) return overridden;
  gchar* path = g_build_filename(DataDirectory().c_str(), "LexiconV2", "lexicon.db", nullptr);
  std::string result = path;
  g_free(path);
  return result;
}

std::string UserDataDirectory() {
  gchar* path = g_build_filename(g_get_user_data_dir(), "chiakey", nullptr);
  g_mkdir_with_parents(path, 0700);
  std::string result = path;
  g_free(path);
  return result;
}

}  // namespace ChiaKeyLinux
