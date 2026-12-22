#ifndef CHIAKEY_ANDROID_FAST_ZHUYIN_INDEX_H
#define CHIAKEY_ANDROID_FAST_ZHUYIN_INDEX_H

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ChiaKeyAndroid {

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

  struct Entry {
    std::string text;
    double probability = -99.0;
    std::array<Syllable, kMaxIndexedLen> syllables{};
    uint8_t length = 0;
  };

  void clear() {
    for (auto& lenBuckets : buckets_) {
      for (auto& bucket : lenBuckets) {
        bucket.clear();
      }
    }
    entryCount_ = 0;
  }

  size_t entryCount() const { return entryCount_; }

  bool addEntry(const std::string& qstring, const std::string& text, double probability) {
    if (qstring.empty() || text.empty() || (qstring.size() % 2) != 0) return false;
    // Skip special lexicon rows (_punctuation_*, _passthru_*, _ctrl_*, !, $, *)
    const unsigned char lead = static_cast<unsigned char>(qstring[0]);
    if (lead < 48 || lead >= 48 + 79) return false;
    if (text[0] == '_' || text == "!" || text == "$" || text == "*") return false;

    const size_t len = qstring.size() / 2;
    if (len == 0 || len > kMaxIndexedLen) return false;

    Entry entry;
    entry.text = text;
    entry.probability = probability;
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
    if (sqlite3_prepare_v2(db, "SELECT qstring, current, probability FROM unigrams", -1, &stmt,
                           nullptr) != SQLITE_OK) {
      return false;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
      const unsigned char* q = sqlite3_column_text(stmt, 0);
      const int qLen = sqlite3_column_bytes(stmt, 0);
      const unsigned char* cur = sqlite3_column_text(stmt, 1);
      const int curLen = sqlite3_column_bytes(stmt, 1);
      if (!q || !cur || qLen <= 0 || curLen <= 0) continue;
      // Ignore special keys containing spaces or underscores at start.
      if (q[0] == '_' || q[0] == '!' || q[0] == '$' || q[0] == '*') continue;
      const double prob = sqlite3_column_double(stmt, 2);
      addEntry(std::string(reinterpret_cast<const char*>(q), static_cast<size_t>(qLen)),
               std::string(reinterpret_cast<const char*>(cur), static_cast<size_t>(curLen)),
               prob);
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
          if (current.empty()) {
            // Ignore orphan tone mark without any base symbol
            break;
          }
          if (current.hasTone) {
            // Replace tone on current syllable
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

  // Queries fast-Zhuyin candidates for a raw Bopomofo string (with or without tone marks).
  FastQueryResult query(const std::string& rawZhuyin, size_t maxResults = 32) const {
    FastQueryResult output;
    if (maxResults == 0) return output;

    const std::vector<Syllable> pattern = SegmentZhuyin(rawZhuyin, &output.syllableTexts);
    if (pattern.empty()) return output;

    std::unordered_set<std::string> seen;

    // 1. Exact-length matches for the full syllable sequence (highest priority).
    const size_t fullLen = std::min(pattern.size(), kMaxIndexedLen);
    if (fullLen == pattern.size()) {
      std::vector<FastCandidate> fullMatches = matchSlice(pattern, 0, fullLen, maxResults);
      for (auto& c : fullMatches) {
        if (seen.insert(c.text).second) {
          output.candidates.push_back(std::move(c));
          if (output.candidates.size() >= maxResults) break;
        }
      }
    }

    // 2. If full length is >= 2 and has few/no exact matches, try a greedy multi-phrase preview
    //    (e.g., ㄋㄧˇㄏㄠˇㄇㄚ -> 你好嗎) so typing longer strings still shows a useful top chip.
    if (pattern.size() >= 2 && output.candidates.empty()) {
      std::string composed;
      size_t pos = 0;
      while (pos < pattern.size()) {
        size_t maxChunk = std::min(pattern.size() - pos, kMaxIndexedLen);
        bool matchedChunk = false;
        for (size_t chunk = maxChunk; chunk >= 1; --chunk) {
          auto part = matchSlice(pattern, pos, chunk, 1);
          if (!part.empty()) {
            composed += part[0].text;
            pos += chunk;
            matchedChunk = true;
            break;
          }
        }
        if (!matchedChunk) break;
      }
      if (pos == pattern.size() && !composed.empty() && seen.insert(composed).second) {
        output.candidates.push_back(FastCandidate{composed, static_cast<int>(pattern.size()), 0.0});
      }
    }

    // 3. Alternate 2-syllable split for single 2-symbol inputs like ㄊㄨ ([ㄊㄨ] vs [ㄊ][ㄨ]).
    if (pattern.size() == 1 && pattern[0].consonant != 0 &&
        (pattern[0].middleVowel != 0 || pattern[0].vowel != 0) &&
        !pattern[0].hasTone && output.candidates.size() < maxResults) {
      std::vector<Syllable> split(2);
      split[0].consonant = pattern[0].consonant;
      split[1].middleVowel = pattern[0].middleVowel;
      split[1].vowel = pattern[0].vowel;
      auto splitMatches = matchSlice(split, 0, 2, 6);
      for (auto& c : splitMatches) {
        c.consumedSyllables = 1;  // consumes the single raw token [ㄊㄨ]
        if (seen.insert(c.text).second) {
          output.candidates.push_back(std::move(c));
          if (output.candidates.size() >= maxResults) break;
        }
      }
    }

    // 4. Shorter prefix matches (consumedSyllables = len - 1 down to 1) so the user can always
    //    pick a single character or shorter word and keep typing the remaining syllables.
    for (size_t len = std::min(pattern.size(), kMaxIndexedLen); len >= 1; --len) {
      if (len == pattern.size()) continue;  // already collected in step 1
      if (output.candidates.size() >= maxResults) break;
      const size_t want = std::min(maxResults - output.candidates.size(),
                                   len == 1 ? size_t(12) : size_t(8));
      auto prefixMatches = matchSlice(pattern, 0, len, want);
      for (auto& c : prefixMatches) {
        if (seen.insert(c.text).second) {
          output.candidates.push_back(std::move(c));
          if (output.candidates.size() >= maxResults) break;
        }
      }
    }

    if (!output.candidates.empty()) {
      output.bestPreviewText = output.candidates[0].text;
    }
    return output;
  }

 private:
  enum class SymbolKind { None, Consonant, Medial, Vowel, Tone };

  std::vector<FastCandidate> matchSlice(const std::vector<Syllable>& pattern, size_t offset,
                                        size_t len, size_t limit) const {
    if (len == 0 || len > kMaxIndexedLen || offset + len > pattern.size() || limit == 0) {
      return {};
    }
    const uint8_t first = pattern[offset].firstSymbol();
    if (first == 0 || first >= kBucketCount) return {};

    const auto& bucket = buckets_[len][first];
    if (bucket.empty()) return {};

    struct ScoredMatch {
      FastCandidate candidate;
      bool exactRhyme = true;
    };
    const size_t poolCap = std::max<size_t>(limit * 4, 48);
    std::vector<ScoredMatch> matches;
    matches.reserve(std::min(bucket.size(), poolCap));

    size_t exactCount = 0;
    for (const Entry& entry : bucket) {
      bool exactRhyme = true;
      bool ok = true;
      for (size_t i = 0; i < len; ++i) {
        const Syllable& p = pattern[offset + i];
        const Syllable& s = entry.syllables[i];
        if (!MatchesSyllable(p, s, &exactRhyme)) {
          ok = false;
          break;
        }
      }
      if (!ok) continue;
      if (exactRhyme) ++exactCount;
      matches.push_back(
          ScoredMatch{FastCandidate{entry.text, static_cast<int>(len), entry.probability},
                      exactRhyme});
      if (exactCount >= poolCap) break;
      if (matches.size() >= poolCap * 4 && exactCount >= limit) break;
    }

    std::sort(matches.begin(), matches.end(), [](const ScoredMatch& a, const ScoredMatch& b) {
      if (a.exactRhyme != b.exactRhyme) return a.exactRhyme > b.exactRhyme;
      return a.candidate.score > b.candidate.score;
    });

    // Deduplicate same surface text (e.g., heteronyms)
    std::vector<FastCandidate> unique;
    unique.reserve(std::min(limit, matches.size()));
    std::unordered_set<std::string> seen;
    for (auto& m : matches) {
      if (seen.insert(m.candidate.text).second) {
        unique.push_back(std::move(m.candidate));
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

    // When the user has already typed a medial or vowel, prefer exact rhyme matches
    // (e.g., ㄋㄧ -> 你/呢 before 年/念; ㄧ -> 一/已 before 有/要).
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
    // Consonants ㄅ(0x3105) .. ㄙ(0x3119) -> 1..21
    if (cp >= 0x3105 && cp <= 0x3119) {
      *value = static_cast<uint8_t>(cp - 0x3105 + 1);
      return SymbolKind::Consonant;
    }
    // Medials ㄧ(0x3127), ㄨ(0x3128), ㄩ(0x3129) -> 1..3
    if (cp >= 0x3127 && cp <= 0x3129) {
      *value = static_cast<uint8_t>(cp - 0x3127 + 1);
      return SymbolKind::Medial;
    }
    // Vowels ㄚ(0x311A) .. ㄦ(0x3126) -> 1..13
    if (cp >= 0x311A && cp <= 0x3126) {
      *value = static_cast<uint8_t>(cp - 0x311A + 1);
      return SymbolKind::Vowel;
    }
    // Tones matching Formosa tone indices: ˉ=0, ˊ=1, ˇ=2, ˋ=3, ˙=4
    switch (cp) {
      case 0x02C9:  // ˉ
      case 0x0020:  // space as 1st tone
        *value = 0;
        return SymbolKind::Tone;
      case 0x02CA:  // ˊ
        *value = 1;
        return SymbolKind::Tone;
      case 0x02C7:  // ˇ
        *value = 2;
        return SymbolKind::Tone;
      case 0x02CB:  // ˋ
        *value = 3;
        return SymbolKind::Tone;
      case 0x02D9:  // ˙
        *value = 4;
        return SymbolKind::Tone;
      default:
        return SymbolKind::None;
    }
  }

  std::array<std::array<std::vector<Entry>, kBucketCount>, kMaxIndexedLen + 1> buckets_{};
  size_t entryCount_ = 0;
};

}  // namespace ChiaKeyAndroid

#endif
