#ifndef CHIAKEY_ANDROID_FAST_ZHUYIN_INDEX_H
#define CHIAKEY_ANDROID_FAST_ZHUYIN_INDEX_H

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ChiaKeyAndroid {

// Abstract bigram score provider so FastZhuyinIndex stays unit-testable on host
// without needing a mmap'd bigrams.ckb file.
class BigramScoreSource {
 public:
  virtual ~BigramScoreSource() = default;
  virtual bool findScore(const std::string& prevText, const std::string& currReading,
                         const std::string& currText, double* outScore) const = 0;
};

// Decoded representation of a single Bopomofo syllable matching
// Formosa::Mandarin::BopomofoSyllable::absoluteOrder() encoding:
//   order = consonant (0..21)
//         + middleVowel (0..3) * 22
//         + vowel (0..13) * 22 * 4
//         + tone (0..4) * 22 * 4 * 14
//   qstring bytes: low = 48 + (order % 79), high = 48 + (order / 79)
struct Syllable {
  uint8_t consonant = 0;    // 0 = none, 1..21 = ㄅ..ㄙ
  uint8_t middleVowel = 0;  // 0 = none, 1..3 = ㄧ,ㄨ,ㄩ
  uint8_t vowel = 0;        // 0 = none, 1..13 = ㄚ..ㄦ
  uint8_t tone = 0;         // 0 = 1st/neutral, 1 = ˊ, 2 = ˇ, 3 = ˋ, 4 = ˙
  bool hasTone = false;     // only meaningful for user input patterns

  bool empty() const { return consonant == 0 && middleVowel == 0 && vowel == 0; }

  // Bucket key 0..37: consonant (1..21), or medial (22..24), or vowel (25..37).
  uint8_t firstSymbol() const {
    if (consonant != 0) return consonant;
    if (middleVowel != 0) return static_cast<uint8_t>(21 + middleVowel);
    if (vowel != 0) return static_cast<uint8_t>(24 + vowel);
    return 0;
  }
};

struct FastCandidate {
  std::string text;
  int consumedSyllables = 0;
  double score = -100.0;
};

struct FastQueryResult {
  std::vector<std::string> syllableTexts;
  std::vector<FastCandidate> candidates;
  std::string bestPreviewText;
};

class FastZhuyinIndex {
 public:
  static constexpr size_t kMaxIndexedLen = 6;
  static constexpr size_t kBucketCount = 38;  // 0..37
  static constexpr double kPhraseLengthBonus = 1.05;
  static constexpr double kDefaultBackoff = -0.52;  // ~log10(0.3)

  struct Entry {
    std::string qstring;
    std::string text;
    double probability = -99.0;
    double backoff = kDefaultBackoff;
    std::array<Syllable, kMaxIndexedLen> syllables{};
    uint8_t length = 0;
  };

  void clear() {
    for (auto& lenBuckets : buckets_) {
      for (auto& bucket : lenBuckets) {
        bucket.clear();
      }
    }
    userBoosts_.clear();
    entryCount_ = 0;
  }

  size_t entryCount() const { return entryCount_; }

  void recordUserSelection(const std::string& text) {
    if (text.empty()) return;
    double& boost = userBoosts_[text];
    boost = std::min(boost + 0.35, 2.1);
  }

  void clearUserBoosts() { userBoosts_.clear(); }

  bool addEntry(const std::string& qstring, const std::string& text, double probability,
                double backoff = kDefaultBackoff) {
    if (qstring.empty() || text.empty() || (qstring.size() % 2) != 0) return false;
    // Skip special lexicon rows (_punctuation_*, _passthru_*, _ctrl_*, !, $, *)
    const unsigned char lead = static_cast<unsigned char>(qstring[0]);
    if (lead < 48 || lead >= 48 + 79) return false;
    if (text[0] == '_' || text == "!" || text == "$" || text == "*") return false;

    const size_t len = qstring.size() / 2;
    if (len == 0 || len > kMaxIndexedLen) return false;

    Entry entry;
    entry.qstring = qstring;
    entry.text = text;
    entry.probability = probability;
    entry.backoff = backoff;
    entry.length = static_cast<uint8_t>(len);

    for (size_t i = 0; i < len; ++i) {
      if (!DecodeAbsoluteOrderPair(qstring[i * 2], qstring[i * 2 + 1], &entry.syllables[i])) {
        return false;
      }
      if (entry.syllables[i].empty()) return false;
    }

    const uint8_t first = entry.syllables[0].firstSymbol();
    if (first == 0 || first >= kBucketCount) return false;

    buckets_[len][first].push_back(std::move(entry));
    ++entryCount_;
    return true;
  }

  void finalize() {
    for (size_t len = 1; len <= kMaxIndexedLen; ++len) {
      for (size_t b = 1; b < kBucketCount; ++b) {
        auto& vec = buckets_[len][b];
        std::sort(vec.begin(), vec.end(),
                  [](const Entry& a, const Entry& b) { return a.probability > b.probability; });
      }
    }
  }

  bool loadFromSqlite(sqlite3* db) {
    clear();
    if (!db) return false;

    sqlite3_stmt* stmt = nullptr;
    // Try including backoff column (standard in ChiaKey V1/V2 unigrams).
    const bool hasBackoff =
        sqlite3_prepare_v2(db, "SELECT qstring, current, probability, backoff FROM unigrams", -1,
                           &stmt, nullptr) == SQLITE_OK;
    if (!hasBackoff) {
      if (stmt) sqlite3_finalize(stmt);
      if (sqlite3_prepare_v2(db, "SELECT qstring, current, probability FROM unigrams", -1, &stmt,
                             nullptr) != SQLITE_OK) {
        return false;
      }
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
      const unsigned char* q = sqlite3_column_text(stmt, 0);
      const int qLen = sqlite3_column_bytes(stmt, 0);
      const unsigned char* cur = sqlite3_column_text(stmt, 1);
      const int curLen = sqlite3_column_bytes(stmt, 1);
      if (!q || !cur || qLen <= 0 || curLen <= 0) continue;
      if (q[0] == '_' || q[0] == '!' || q[0] == '$' || q[0] == '*') continue;
      const double prob = sqlite3_column_double(stmt, 2);
      const double backoff = hasBackoff ? sqlite3_column_double(stmt, 3) : kDefaultBackoff;
      addEntry(std::string(reinterpret_cast<const char*>(q), static_cast<size_t>(qLen)),
               std::string(reinterpret_cast<const char*>(cur), static_cast<size_t>(curLen)), prob,
               backoff);
    }

    sqlite3_finalize(stmt);
    finalize();
    return entryCount_ > 0;
  }

  // Segments a raw UTF-8 Bopomofo string into syllables using strict Mandarin phonetic order:
  //   [Consonant] [Medial] [Vowel] [Tone]
  static std::vector<Syllable> SegmentZhuyin(const std::string& utf8,
                                             std::vector<std::string>* syllableTexts = nullptr) {
    std::vector<Syllable> result;
    if (syllableTexts) syllableTexts->clear();

    Syllable current;
    std::string currentText;

    auto flush = [&]() {
      if (!current.empty()) {
        result.push_back(current);
        if (syllableTexts) syllableTexts->push_back(currentText);
      }
      current = Syllable{};
      currentText.clear();
    };

    size_t i = 0;
    while (i < utf8.size()) {
      const size_t start = i;
      uint32_t cp = NextCodePoint(utf8, &i);
      const std::string sym = utf8.substr(start, i - start);

      uint8_t value = 0;
      const SymbolKind kind = ClassifySymbol(cp, &value);
      if (kind == SymbolKind::None) continue;

      switch (kind) {
        case SymbolKind::Consonant:
          if (!current.empty()) flush();
          current.consonant = value;
          currentText += sym;
          break;
        case SymbolKind::Medial:
          if (current.hasTone || current.middleVowel != 0 || current.vowel != 0) flush();
          current.middleVowel = value;
          currentText += sym;
          break;
        case SymbolKind::Vowel:
          if (current.hasTone || current.vowel != 0) flush();
          current.vowel = value;
          currentText += sym;
          break;
        case SymbolKind::Tone:
          if (current.empty()) break;
          if (current.hasTone) {
            current.tone = value;
            PopLastCodePoint(&currentText);
            currentText += sym;
          } else {
            current.tone = value;
            current.hasTone = true;
            currentText += sym;
            flush();
          }
          break;
        case SymbolKind::None:
          break;
      }
    }
    flush();
    return result;
  }

  // Context-aware fast-Zhuyin query using ChiaKey's unigrams, optional BigramScoreSource,
  // and previously committed word (prevText) for Gboard-style sentence & contextual ranking.
  FastQueryResult query(const std::string& rawZhuyin, size_t maxResults = 36,
                        const std::string& prevText = "",
                        const BigramScoreSource* bigrams = nullptr) const {
    FastQueryResult output;
    if (maxResults == 0) return output;

    const std::vector<Syllable> pattern = SegmentZhuyin(rawZhuyin, &output.syllableTexts);
    if (pattern.empty()) return output;

    std::unordered_set<std::string> seen;
    auto pushUnique = [&](const std::string& text, int consumed, double score) {
      if (text.empty() || output.candidates.size() >= maxResults) return;
      if (seen.insert(text).second) {
        output.candidates.push_back(FastCandidate{text, consumed, score});
      }
    };

    // 1. Exact-length matches for the full syllable sequence, re-ranked with bigram context.
    std::vector<ScoredEntry> fullMatches;
    if (pattern.size() <= kMaxIndexedLen) {
      fullMatches = matchSlice(pattern, 0, pattern.size(), maxResults, prevText, bigrams);
    }

    // 2. For multi-syllable input (>= 2), run beam Viterbi DP using ChiaKey's bigram model
    //    (e.g. ㄐㄊㄊㄑㄏㄣㄏㄠ -> 今天天氣很好, or 今天 + ㄊㄑ -> 天氣).
    std::string viterbiBest;
    double viterbiScore = -1e9;
    bool viterbiExact = false;
    if (pattern.size() >= 2) {
      viterbiExact = decodeSentence(pattern, prevText, bigrams, &viterbiBest, &viterbiScore);
    }

    // Decide whether the Viterbi multi-word sentence beats the top single unigram.
    if (!viterbiBest.empty()) {
      const bool hasExactFull = !fullMatches.empty() && fullMatches[0].exactRhyme;
      const double singleTopScore = hasExactFull ? fullMatches[0].score : -1e9;
      if (!hasExactFull || (viterbiExact && viterbiScore > singleTopScore + 0.05)) {
        pushUnique(viterbiBest, static_cast<int>(pattern.size()), viterbiScore);
      }
    }

    for (const auto& m : fullMatches) {
      pushUnique(m.entry->text, static_cast<int>(pattern.size()), m.score);
      if (output.candidates.size() >= maxResults) break;
    }

    // Ensure Viterbi sentence is still offered near the top even if a single phrase tied it.
    if (!viterbiBest.empty() && output.candidates.size() < maxResults) {
      pushUnique(viterbiBest, static_cast<int>(pattern.size()), viterbiScore);
    }

    // 3. Alternate 2-syllable split for single 2-symbol inputs like ㄊㄨ ([ㄊㄨ] vs [ㄊ][ㄨ]).
    if (pattern.size() == 1 && pattern[0].consonant != 0 &&
        (pattern[0].middleVowel != 0 || pattern[0].vowel != 0) &&
        !pattern[0].hasTone && output.candidates.size() < maxResults) {
      std::vector<Syllable> split(2);
      split[0].consonant = pattern[0].consonant;
      split[1].middleVowel = pattern[0].middleVowel;
      split[1].vowel = pattern[0].vowel;
      auto splitMatches = matchSlice(split, 0, 2, 6, prevText, bigrams);
      for (const auto& m : splitMatches) {
        pushUnique(m.entry->text, 1, m.score);
      }
    }

    // 4. Shorter prefix matches (consumedSyllables = len - 1 down to 1) so users can always
    //    pick a single character or prefix phrase and keep typing the remaining syllables.
    for (size_t len = std::min(pattern.size(), kMaxIndexedLen); len >= 1; --len) {
      if (len == pattern.size()) continue;
      if (output.candidates.size() >= maxResults) break;
      const size_t want = std::min(maxResults - output.candidates.size(),
                                   len == 1 ? size_t(12) : size_t(8));
      auto prefixMatches = matchSlice(pattern, 0, len, want, prevText, bigrams);
      for (const auto& m : prefixMatches) {
        pushUnique(m.entry->text, static_cast<int>(len), m.score);
      }
    }

    if (!output.candidates.empty()) {
      output.bestPreviewText = output.candidates[0].text;
    }
    return output;
  }

 private:
  enum class SymbolKind { None, Consonant, Medial, Vowel, Tone };

  struct ScoredEntry {
    const Entry* entry = nullptr;
    double score = -100.0;
    bool exactRhyme = true;
    bool hasBigram = false;
  };

  double userBoost(const std::string& text) const {
    auto it = userBoosts_.find(text);
    return it == userBoosts_.end() ? 0.0 : it->second;
  }

  double transitionScore(const std::string& prevText, double prevBackoff,
                         const Entry& curr, const BigramScoreSource* bigrams,
                         bool* usedBigram = nullptr) const {
    double score = curr.probability + prevBackoff;
    bool hit = false;
    if (bigrams && !prevText.empty()) {
      double bi = -1e9;
      if (bigrams->findScore(prevText, curr.qstring, curr.text, &bi)) {
        if (bi > score) {
          score = bi;
          hit = true;
        }
      }
    }
    if (usedBigram) *usedBigram = hit;
    return score + (curr.length > 1 ? kPhraseLengthBonus * (curr.length - 1) : 0.0) +
           userBoost(curr.text);
  }

  // Beam Viterbi DP across the whole syllable sequence using ChiaKey's unigram/bigram formula.
  bool decodeSentence(const std::vector<Syllable>& pattern, const std::string& prevText,
                      const BigramScoreSource* bigrams, std::string* outText,
                      double* outScore) const {
    const size_t n = pattern.size();
    constexpr size_t kBeam = 4;

    struct BeamState {
      std::string text;
      std::string lastWord;
      double lastBackoff = 0.0;
      double score = 0.0;
      bool exactRhyme = true;
    };

    std::vector<std::vector<BeamState>> dp(n + 1);
    dp[0].push_back(BeamState{"", prevText, 0.0, 0.0, true});

    for (size_t pos = 0; pos < n; ++pos) {
      if (dp[pos].empty()) continue;
      // Trim beam at current position
      auto& states = dp[pos];
      if (states.size() > kBeam) {
        std::sort(states.begin(), states.end(), [](const BeamState& a, const BeamState& b) {
          if (a.exactRhyme != b.exactRhyme) return a.exactRhyme > b.exactRhyme;
          return a.score > b.score;
        });
        states.resize(kBeam);
      }

      const size_t maxChunk = std::min(kMaxIndexedLen, n - pos);
      for (size_t chunk = 1; chunk <= maxChunk; ++chunk) {
        auto cands = matchSliceRaw(pattern, pos, chunk, 6);
        if (cands.empty()) continue;
        auto& nextStates = dp[pos + chunk];

        for (const BeamState& st : states) {
          for (const auto& ce : cands) {
            const double step = transitionScore(st.lastWord, st.lastBackoff, *ce.entry, bigrams);
            const double total = st.score + step;
            nextStates.push_back(BeamState{
                st.text + ce.entry->text,
                ce.entry->text,
                ce.entry->backoff,
                total,
                st.exactRhyme && ce.exactRhyme
            });
          }
        }
        // Keep dp[pos + chunk] bounded
        if (nextStates.size() > kBeam * 6) {
          std::sort(nextStates.begin(), nextStates.end(), [](const BeamState& a, const BeamState& b) {
            if (a.exactRhyme != b.exactRhyme) return a.exactRhyme > b.exactRhyme;
            return a.score > b.score;
          });
          nextStates.resize(kBeam * 2);
        }
      }
    }

    if (dp[n].empty()) return false;
    auto& finals = dp[n];
    std::sort(finals.begin(), finals.end(), [](const BeamState& a, const BeamState& b) {
      if (a.exactRhyme != b.exactRhyme) return a.exactRhyme > b.exactRhyme;
      return a.score > b.score;
    });
    if (outText) *outText = finals[0].text;
    if (outScore) *outScore = finals[0].score;
    return finals[0].exactRhyme;
  }

  std::vector<ScoredEntry> matchSliceRaw(const std::vector<Syllable>& pattern, size_t offset,
                                         size_t len, size_t limit) const {
    if (len == 0 || len > kMaxIndexedLen || offset + len > pattern.size() || limit == 0) {
      return {};
    }
    const uint8_t first = pattern[offset].firstSymbol();
    if (first == 0 || first >= kBucketCount) return {};

    const auto& bucket = buckets_[len][first];
    if (bucket.empty()) return {};

    const size_t poolCap = std::max<size_t>(limit * 4, 48);
    std::vector<ScoredEntry> matches;
    matches.reserve(std::min(bucket.size(), poolCap));

    size_t exactCount = 0;
    for (const Entry& entry : bucket) {
      bool exactRhyme = true;
      bool ok = true;
      for (size_t i = 0; i < len; ++i) {
        if (!MatchesSyllable(pattern[offset + i], entry.syllables[i], &exactRhyme)) {
          ok = false;
          break;
        }
      }
      if (!ok) continue;
      if (exactRhyme) ++exactCount;
      matches.push_back(ScoredEntry{&entry, entry.probability + userBoost(entry.text), exactRhyme,
                                    false});
      if (exactCount >= poolCap) break;
      if (matches.size() >= poolCap * 4 && exactCount >= limit) break;
    }

    std::sort(matches.begin(), matches.end(), [](const ScoredEntry& a, const ScoredEntry& b) {
      if (a.exactRhyme != b.exactRhyme) return a.exactRhyme > b.exactRhyme;
      return a.score > b.score;
    });

    if (matches.size() > limit) matches.resize(limit);
    return matches;
  }

  std::vector<ScoredEntry> matchSlice(const std::vector<Syllable>& pattern, size_t offset,
                                      size_t len, size_t limit, const std::string& prevText,
                                      const BigramScoreSource* bigrams) const {
    // Pull a wider pool when bigram context is active so a contextually relevant
    // lower-unigram word (like 天氣 after 今天) can rise straight to #1.
    const size_t fetchLimit = (bigrams && !prevText.empty()) ? std::max<size_t>(limit * 3, 36) : limit;
    auto pool = matchSliceRaw(pattern, offset, len, fetchLimit);
    if (pool.empty()) return pool;

    if (bigrams && !prevText.empty()) {
      for (auto& m : pool) {
        bool hit = false;
        const double s = transitionScore(prevText, 0.0, *m.entry, bigrams, &hit);
        m.hasBigram = hit;
        m.score = s;
      }
      std::sort(pool.begin(), pool.end(), [](const ScoredEntry& a, const ScoredEntry& b) {
        if (a.exactRhyme != b.exactRhyme) return a.exactRhyme > b.exactRhyme;
        return a.score > b.score;
      });
    }

    // Deduplicate surface text
    std::vector<ScoredEntry> unique;
    unique.reserve(std::min(limit, pool.size()));
    std::unordered_set<std::string> seen;
    for (auto& m : pool) {
      if (seen.insert(m.entry->text).second) {
        unique.push_back(m);
        if (unique.size() >= limit) break;
      }
    }
    return unique;
  }

  static bool MatchesSyllable(const Syllable& p, const Syllable& s, bool* exactRhyme) {
    if (p.consonant != 0 && s.consonant != p.consonant) return false;
    if (p.middleVowel != 0 && s.middleVowel != p.middleVowel) return false;
    if (p.vowel != 0 && s.vowel != p.vowel) return false;
    if (p.hasTone && s.tone != p.tone) return false;

    if (p.middleVowel != 0 || p.vowel != 0) {
      if (p.middleVowel != s.middleVowel || p.vowel != s.vowel) {
        *exactRhyme = false;
      }
    }
    return true;
  }

  static bool DecodeAbsoluteOrderPair(char lowCh, char highCh, Syllable* out) {
    const int low = static_cast<unsigned char>(lowCh) - 48;
    const int high = static_cast<unsigned char>(highCh) - 48;
    if (low < 0 || low >= 79 || high < 0 || high >= 79) return false;

    const int order = high * 79 + low;
    if (order <= 0 || order >= 22 * 4 * 14 * 5) return false;

    out->consonant = static_cast<uint8_t>(order % 22);
    out->middleVowel = static_cast<uint8_t>((order / 22) % 4);
    out->vowel = static_cast<uint8_t>((order / (22 * 4)) % 14);
    out->tone = static_cast<uint8_t>((order / (22 * 4 * 14)) % 5);
    out->hasTone = false;
    return true;
  }

  static uint32_t NextCodePoint(const std::string& s, size_t* index) {
    const size_t i = *index;
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
      *index = i + 1;
      return c;
    }
    if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
      *index = i + 2;
      return ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
    }
    if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
      *index = i + 3;
      return ((c & 0x0F) << 12) |
             ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
             (static_cast<unsigned char>(s[i + 2]) & 0x3F);
    }
    if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
      *index = i + 4;
      return ((c & 0x07) << 18) |
             ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
             ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) |
             (static_cast<unsigned char>(s[i + 3]) & 0x3F);
    }
    *index = i + 1;
    return 0xFFFD;
  }

  static void PopLastCodePoint(std::string* s) {
    if (s->empty()) return;
    size_t i = s->size() - 1;
    while (i > 0 && (static_cast<unsigned char>((*s)[i]) & 0xC0) == 0x80) --i;
    s->erase(i);
  }

  static SymbolKind ClassifySymbol(uint32_t cp, uint8_t* value) {
    if (cp >= 0x3105 && cp <= 0x3119) {
      *value = static_cast<uint8_t>(cp - 0x3105 + 1);
      return SymbolKind::Consonant;
    }
    if (cp >= 0x3127 && cp <= 0x3129) {
      *value = static_cast<uint8_t>(cp - 0x3127 + 1);
      return SymbolKind::Medial;
    }
    if (cp >= 0x311A && cp <= 0x3126) {
      *value = static_cast<uint8_t>(cp - 0x311A + 1);
      return SymbolKind::Vowel;
    }
    switch (cp) {
      case 0x02C9:
      case 0x0020:
        *value = 0;
        return SymbolKind::Tone;
      case 0x02CA:
        *value = 1;
        return SymbolKind::Tone;
      case 0x02C7:
        *value = 2;
        return SymbolKind::Tone;
      case 0x02CB:
        *value = 3;
        return SymbolKind::Tone;
      case 0x02D9:
        *value = 4;
        return SymbolKind::Tone;
      default:
        return SymbolKind::None;
    }
  }

  std::array<std::array<std::vector<Entry>, kBucketCount>, kMaxIndexedLen + 1> buckets_{};
  std::unordered_map<std::string, double> userBoosts_;
  size_t entryCount_ = 0;
};

}  // namespace ChiaKeyAndroid

#endif
