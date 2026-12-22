// X keysyms and IBus modifier bits to the engine's key codes and modifiers.
#include <gtest/gtest.h>

#include "KeyMapping.h"
#include "OVBase.h"
#include "OVKey.h"

using namespace ChiaKeyLinux;
using OpenVanilla::OVKeyCode;

TEST(KeyMapping, EditingAndNavigationKeys) {
  EXPECT_EQ(SpecialKeyCode(Keysym::BackSpace), OVKeyCode::Backspace);
  EXPECT_EQ(SpecialKeyCode(Keysym::Return), OVKeyCode::Return);
  EXPECT_EQ(SpecialKeyCode(Keysym::Escape), OVKeyCode::Esc);
  EXPECT_EQ(SpecialKeyCode(Keysym::Tab), OVKeyCode::Tab);
  EXPECT_EQ(SpecialKeyCode(Keysym::Left), OVKeyCode::Left);
  EXPECT_EQ(SpecialKeyCode(Keysym::Right), OVKeyCode::Right);
  EXPECT_EQ(SpecialKeyCode(Keysym::Up), OVKeyCode::Up);
  EXPECT_EQ(SpecialKeyCode(Keysym::Down), OVKeyCode::Down);
  EXPECT_EQ(SpecialKeyCode(Keysym::Home), OVKeyCode::Home);
  EXPECT_EQ(SpecialKeyCode(Keysym::End), OVKeyCode::End);
  EXPECT_EQ(SpecialKeyCode(Keysym::Page_Up), OVKeyCode::PageUp);
  EXPECT_EQ(SpecialKeyCode(Keysym::Page_Down), OVKeyCode::PageDown);
  EXPECT_EQ(SpecialKeyCode(Keysym::Delete), OVKeyCode::Delete);
}

TEST(KeyMapping, KeypadNavigationAndShiftTabMapLikeTheMainKeys) {
  EXPECT_EQ(SpecialKeyCode(Keysym::KP_Enter), OVKeyCode::Return);
  EXPECT_EQ(SpecialKeyCode(Keysym::KP_Left), OVKeyCode::Left);
  EXPECT_EQ(SpecialKeyCode(Keysym::KP_Page_Down), OVKeyCode::PageDown);
  EXPECT_EQ(SpecialKeyCode(Keysym::KP_Delete), OVKeyCode::Delete);
  EXPECT_EQ(SpecialKeyCode(Keysym::ISO_Left_Tab), OVKeyCode::Tab);
}

TEST(KeyMapping, PrintableAndModifierKeysAreNotSpecial) {
  EXPECT_EQ(SpecialKeyCode('a'), 0);
  EXPECT_EQ(SpecialKeyCode(' '), 0);
  EXPECT_EQ(SpecialKeyCode(Keysym::Shift_L), 0);
  EXPECT_EQ(SpecialKeyCode(Keysym::KP_0), 0);
}

TEST(KeyMapping, KeypadCharacters) {
  EXPECT_EQ(KeypadCharacter(Keysym::KP_0), '0');
  EXPECT_EQ(KeypadCharacter(Keysym::KP_9), '9');
  EXPECT_EQ(KeypadCharacter(Keysym::KP_Add), '+');
  EXPECT_EQ(KeypadCharacter(Keysym::KP_Subtract), '-');
  EXPECT_EQ(KeypadCharacter(Keysym::KP_Multiply), '*');
  EXPECT_EQ(KeypadCharacter(Keysym::KP_Divide), '/');
  EXPECT_EQ(KeypadCharacter(Keysym::KP_Decimal), '.');
  EXPECT_EQ(KeypadCharacter('1'), 0);
  EXPECT_EQ(KeypadCharacter(Keysym::Return), 0);
}

TEST(KeyMapping, Modifiers) {
  const ChiaKey::KeyModifiers none = ModifiersFrom(0);
  EXPECT_FALSE(none.shift || none.ctrl || none.alt || none.capsLock);

  const ChiaKey::KeyModifiers all = ModifiersFrom(kShiftMask | kControlMask | kMod1Mask | kLockMask);
  EXPECT_TRUE(all.shift);
  EXPECT_TRUE(all.ctrl);
  EXPECT_TRUE(all.alt);
  EXPECT_TRUE(all.capsLock);

  // NumLock and Super are not engine modifiers
  const ChiaKey::KeyModifiers other = ModifiersFrom(kMod2Mask | kSuperMask);
  EXPECT_FALSE(other.shift || other.ctrl || other.alt || other.capsLock || other.numLock);
}
