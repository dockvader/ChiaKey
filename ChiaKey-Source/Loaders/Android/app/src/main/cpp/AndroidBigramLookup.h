#ifndef CHIAKEY_ANDROID_BIGRAM_LOOKUP_H
#define CHIAKEY_ANDROID_BIGRAM_LOOKUP_H

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "BigramStore.h"

namespace ChiaKeyAndroid {

// Extends Manjusri::BigramStore with direct score lookup and top next-word
// prediction queries for mobile fast-Zhuyin decoding and Gboard-style associations.
class AndroidBigramLookup : public Manjusri::BigramStore {
 public:
  struct NextWord {
    std::string text;
    std::string qstring;
    double score = -99.0;
  };

  bool openAndIndex(const std::string& path, std::string* error = nullptr) {
    textToEntries_.clear();
    if (!open(path, error)) return false;

    // Build a lightweight text -> entry index map so we can look up next words
    // given just the previously committed Chinese text (e.g. "今天" -> "天氣").
    textToEntries_.reserve(m_entryCount / 2 + 16);
    const char* strEnd = reinterpret_cast<const char*>(m_strings) + m_stringsLength;
    for (uint32_t i = 0; i < m_entryCount; ++i) {
      const char* reading = entryAt(i);
      if (!reading || !*reading || reading[0] == '_' || reading[0] == '!' ||
          reading[0] == '$' || reading[0] == '*') {
        continue;
      }
      // Only index entries that actually have outgoing bigram rows.
      if (u32(m_rowOffsets, i) >= u32(m_rowOffsets, i + 1)) continue;
      const size_t readingLen = strnlen(reading, static_cast<size_t>(strEnd - reading));
      const char* text = reading + readingLen + 1;
      if (text >= strEnd || !*text || text[0] == '_') continue;
      const size_t textLen = strnlen(text, static_cast<size_t>(strEnd - text));
      auto& vec = textToEntries_[std::string(text, textLen)];
      if (vec.size() < 4) vec.push_back(i);
    }
    return true;
  }

  void closeAndClear() {
    textToEntries_.clear();
    close();
  }

  // Returns true and writes the highest stored bigram score P(curr | prev) into *outScore.
  bool findScore(const std::string& prevText, const std::string& currReading,
                 const std::string& currText, double* outScore) const {
    if (!m_data || prevText.empty() || currReading.empty() || currText.empty()) return false;
    auto it = textToEntries_.find(prevText);
    if (it == textToEntries_.end()) return false;

    uint32_t currIndex = 0;
    if (!findExactEntry(currReading, currText, &currIndex)) return false;

    bool found = false;
    double best = -1e9;
    const uint32_t key = currIndex << m_scoreBits;
    const uint32_t scoreMask = (1u << m_scoreBits) - 1u;

    for (uint32_t p : it->second) {
      uint32_t lo = u32(m_rowOffsets, p);
      uint32_t hi = u32(m_rowOffsets, p + 1);
      if (hi > m_rowCount) hi = m_rowCount;
      while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2;
        if (u32(m_rows, mid) < key)
          lo = mid + 1;
        else
          hi = mid;
      }
      if (lo < u32(m_rowOffsets, p + 1) && lo < m_rowCount) {
        const uint32_t packed = u32(m_rows, lo);
        if ((packed >> m_scoreBits) == currIndex) {
          const double score = m_scoreMin + m_scoreStep * static_cast<double>(packed & scoreMask);
          if (!found || score > best) {
            best = score;
            found = true;
          }
        }
      }
    }

    if (found && outScore) *outScore = best;
    return found;
  }

  // Returns top next words following previousText (or its trailing character if no exact match).
  std::vector<NextWord> topNextWords(const std::string& previousText, size_t limit = 16) const {
    if (!m_data || previousText.empty() || limit == 0) return {};

    auto it = textToEntries_.find(previousText);
    if (it == textToEntries_.end()) return {};

    std::vector<NextWord> candidates;
    const uint32_t scoreMask = (1u << m_scoreBits) - 1u;
    const char* strEnd = reinterpret_cast<const char*>(m_strings) + m_stringsLength;

    for (uint32_t p : it->second) {
      uint32_t begin = u32(m_rowOffsets, p);
      uint32_t end = u32(m_rowOffsets, p + 1);
      if (end > m_rowCount) end = m_rowCount;
      if (begin >= end) continue;

      // Scan outgoing rows for this word; keep only strong top scores.
      struct RawRow {
        uint32_t curr;
        uint32_t q;
      };
      std::vector<RawRow> bestRows;
      bestRows.reserve(std::min<size_t>(end - begin, limit * 3));
      uint32_t minQ = 0;

      for (uint32_t r = begin; r < end; ++r) {
        const uint32_t packed = u32(m_rows, r);
        const uint32_t q = packed & scoreMask;
        if (bestRows.size() >= limit * 2 && q <= minQ) continue;
        bestRows.push_back(RawRow{packed >> m_scoreBits, q});
        if (bestRows.size() > limit * 3) {
          std::sort(bestRows.begin(), bestRows.end(),
                    [](const RawRow& a, const RawRow& b) { return a.q > b.q; });
          bestRows.resize(limit * 2);
          minQ = bestRows.back().q;
        }
      }

      std::sort(bestRows.begin(), bestRows.end(),
                [](const RawRow& a, const RawRow& b) { return a.q > b.q; });

      for (const RawRow& rr : bestRows) {
        if (rr.curr >= m_entryCount) continue;
        const char* reading = entryAt(rr.curr);
        if (!reading || !*reading || reading[0] == '_' || reading[0] == '!' ||
            reading[0] == '$' || reading[0] == '*') {
          continue;
        }
        const char* text = reading + strlen(reading) + 1;
        if (text >= strEnd || !*text || text[0] == '_' || text[0] == '$' || text[0] == '!') {
          continue;
        }
        const double score = m_scoreMin + m_scoreStep * static_cast<double>(rr.q);
        candidates.push_back(NextWord{std::string(text), std::string(reading), score});
      }
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const NextWord& a, const NextWord& b) { return a.score > b.score; });

    std::vector<NextWord> unique;
    unique.reserve(std::min(limit, candidates.size()));
    std::unordered_set<std::string> seen;
    for (auto& w : candidates) {
      if (seen.insert(w.text).second) {
        unique.push_back(std::move(w));
        if (unique.size() >= limit) break;
      }
    }
    return unique;
  }

 private:
  bool findExactEntry(const std::string& reading, const std::string& text,
                      uint32_t* outIndex) const {
    uint32_t begin = 0, end = 0;
    readingRange(reading, begin, end);
    if (begin >= end) return false;
    const char* strEnd = reinterpret_cast<const char*>(m_strings) + m_stringsLength;
    for (uint32_t i = begin; i < end; ++i) {
      const char* r = entryAt(i);
      const char* t = r + strlen(r) + 1;
      if (t < strEnd && text == t) {
        if (outIndex) *outIndex = i;
        return true;
      }
    }
    return false;
  }

  std::unordered_map<std::string, std::vector<uint32_t>> textToEntries_;
};

}  // namespace ChiaKeyAndroid

#endif
