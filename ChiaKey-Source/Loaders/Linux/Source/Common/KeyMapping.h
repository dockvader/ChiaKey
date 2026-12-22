//
// KeyMapping.h
//
// X keysyms and X/IBus modifier state to ChiaKey's key codes and modifiers.
// Fcitx 5 uses the same keysyms and bits (its adapter converts Super and
// releases). Free of X, IBus and Fcitx headers so the unit tests can use it.
//

#ifndef CHIAKEY_LINUX_KEY_MAPPING_H_
#define CHIAKEY_LINUX_KEY_MAPPING_H_

#include <cstdint>

#include <ChiaKeyCore/ChiaKeyCore.h>

namespace ChiaKeyLinux {

// X keysyms (X11/keysymdef.h)
namespace Keysym {
constexpr uint32_t BackSpace = 0xff08;
constexpr uint32_t Tab = 0xff09;
constexpr uint32_t Return = 0xff0d;
constexpr uint32_t Escape = 0xff1b;
constexpr uint32_t Home = 0xff50;
constexpr uint32_t Left = 0xff51;
constexpr uint32_t Up = 0xff52;
constexpr uint32_t Right = 0xff53;
constexpr uint32_t Down = 0xff54;
constexpr uint32_t Page_Up = 0xff55;
constexpr uint32_t Page_Down = 0xff56;
constexpr uint32_t End = 0xff57;
constexpr uint32_t KP_Enter = 0xff8d;
constexpr uint32_t KP_Home = 0xff95;
constexpr uint32_t KP_Left = 0xff96;
constexpr uint32_t KP_Up = 0xff97;
constexpr uint32_t KP_Right = 0xff98;
constexpr uint32_t KP_Down = 0xff99;
constexpr uint32_t KP_Page_Up = 0xff9a;
constexpr uint32_t KP_Page_Down = 0xff9b;
constexpr uint32_t KP_End = 0xff9c;
constexpr uint32_t KP_Delete = 0xff9f;
constexpr uint32_t KP_Multiply = 0xffaa;
constexpr uint32_t KP_Add = 0xffab;
constexpr uint32_t KP_Subtract = 0xffad;
constexpr uint32_t KP_Decimal = 0xffae;
constexpr uint32_t KP_Divide = 0xffaf;
constexpr uint32_t KP_0 = 0xffb0;
constexpr uint32_t KP_9 = 0xffb9;
constexpr uint32_t Shift_L = 0xffe1;
constexpr uint32_t Shift_R = 0xffe2;
constexpr uint32_t Delete = 0xffff;
constexpr uint32_t ISO_Left_Tab = 0xfe20;
}  // namespace Keysym

// IBus modifier bits (IBusModifierType), which follow X11's.
enum Modifier : uint32_t {
  kShiftMask = 1u << 0,
  kLockMask = 1u << 1,
  kControlMask = 1u << 2,
  kMod1Mask = 1u << 3,  // Alt
  kMod2Mask = 1u << 4,  // NumLock
  kSuperMask = 1u << 26,
  kMetaMask = 1u << 28,
  kReleaseMask = 1u << 30,
};

// OVKeyCode for an editing or navigation key (keypad ones included); 0 for any other.
int SpecialKeyCode(uint32_t keyval);
// The character a keypad digit or operator types; 0 for any other key.
char KeypadCharacter(uint32_t keyval);
ChiaKey::KeyModifiers ModifiersFrom(uint32_t state);

}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_KEY_MAPPING_H_
