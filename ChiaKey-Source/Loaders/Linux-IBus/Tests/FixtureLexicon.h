//
// FixtureLexicon.h
//
// A tiny V2 lexicon (lexicon.db + bigrams.ckb, paired): ㄋㄧˇ 你 妳 擬 𠇍,
// ㄏㄠˇ 好 郝, ㄏㄠˋ 號, 你好, ㄕˋ 是 事, so the host is tested without a
// release lexicon.
//

#ifndef CHIAKEY_LINUX_FIXTURE_LEXICON_H_
#define CHIAKEY_LINUX_FIXTURE_LEXICON_H_

#include <string>

namespace ChiaKeyLinux {

// Writes the package into the existing directory dir.
bool WriteFixtureLexicon(const std::string& dir, std::string* error);

}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_FIXTURE_LEXICON_H_
