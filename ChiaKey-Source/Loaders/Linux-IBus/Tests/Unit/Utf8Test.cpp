// CodePointCount and SubstringByCodePoints: IBus counts preedit offsets in
// code points, and the lexicon has characters outside the BMP (4 UTF-8 bytes).
#include <gtest/gtest.h>

#include "Session.h"

using ChiaKeyLinux::CodePointCount;
using ChiaKeyLinux::SubstringByCodePoints;

TEST(Utf8, CountsCodePointsNotBytes) {
  EXPECT_EQ(CodePointCount(""), 0u);
  EXPECT_EQ(CodePointCount("abc"), 3u);
  EXPECT_EQ(CodePointCount("你好"), 2u);
  EXPECT_EQ(CodePointCount("ㄋㄧˇ"), 3u);
  EXPECT_EQ(CodePointCount("𠇍a"), 2u);  // a 4-byte character outside the BMP
}

TEST(Utf8, SubstringsByCodePoints) {
  EXPECT_EQ(SubstringByCodePoints("你好嗎", 0, 1), "你");
  EXPECT_EQ(SubstringByCodePoints("你好嗎", 1, 2), "好嗎");
  EXPECT_EQ(SubstringByCodePoints("a𠇍b", 1, 1), "𠇍");
  EXPECT_EQ(SubstringByCodePoints("a𠇍b", 2, 1), "b");
}

TEST(Utf8, SubstringsPastTheEndAreClipped) {
  EXPECT_EQ(SubstringByCodePoints("你好", 1, 5), "好");
  EXPECT_EQ(SubstringByCodePoints("你好", 2, 1), "");
  EXPECT_EQ(SubstringByCodePoints("你好", 7, 1), "");
  EXPECT_EQ(SubstringByCodePoints("你好", 0, 0), "");
}
