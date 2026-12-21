//
// KeyMapping.cpp
//

#include "KeyMapping.h"

#include "OVBase.h"
#include "OVKey.h"

namespace ChiaKeyLinux {

using OpenVanilla::OVKeyCode;

int SpecialKeyCode(uint32_t keyval) {
  switch (keyval) {
    case Keysym::BackSpace: return OVKeyCode::Backspace;
    case Keysym::Tab:
    case Keysym::ISO_Left_Tab: return OVKeyCode::Tab;
    case Keysym::Return:
    case Keysym::KP_Enter: return OVKeyCode::Return;
    case Keysym::Escape: return OVKeyCode::Esc;
    case Keysym::Home:
    case Keysym::KP_Home: return OVKeyCode::Home;
    case Keysym::End:
    case Keysym::KP_End: return OVKeyCode::End;
    case Keysym::Left:
    case Keysym::KP_Left: return OVKeyCode::Left;
    case Keysym::Right:
    case Keysym::KP_Right: return OVKeyCode::Right;
    case Keysym::Up:
    case Keysym::KP_Up: return OVKeyCode::Up;
    case Keysym::Down:
    case Keysym::KP_Down: return OVKeyCode::Down;
    case Keysym::Page_Up:
    case Keysym::KP_Page_Up: return OVKeyCode::PageUp;
    case Keysym::Page_Down:
    case Keysym::KP_Page_Down: return OVKeyCode::PageDown;
    case Keysym::Delete:
    case Keysym::KP_Delete: return OVKeyCode::Delete;
    default: return 0;
  }
}

char KeypadCharacter(uint32_t keyval) {
  if (keyval >= Keysym::KP_0 && keyval <= Keysym::KP_9) return static_cast<char>('0' + (keyval - Keysym::KP_0));
  switch (keyval) {
    case Keysym::KP_Multiply: return '*';
    case Keysym::KP_Add: return '+';
    case Keysym::KP_Subtract: return '-';
    case Keysym::KP_Decimal: return '.';
    case Keysym::KP_Divide: return '/';
    default: return 0;
  }
}

ChiaKey::KeyModifiers ModifiersFrom(uint32_t state) {
  ChiaKey::KeyModifiers modifiers;
  modifiers.shift = state & kShiftMask;
  modifiers.ctrl = state & kControlMask;
  modifiers.alt = state & kMod1Mask;
  modifiers.capsLock = state & kLockMask;
  return modifiers;
}

}  // namespace ChiaKeyLinux
