//
// Session.cpp
//

#include "Session.h"

#include <algorithm>

#include "OVBase.h"
#include "OVKey.h"

namespace ChiaKeyLinux {

using OpenVanilla::OVKeyCode;

namespace {

// X keysyms (X11/keysymdef.h), named here so this file needs no X or IBus headers.
constexpr uint32_t XK_BackSpace = 0xff08;
constexpr uint32_t XK_Tab = 0xff09;
constexpr uint32_t XK_Return = 0xff0d;
constexpr uint32_t XK_Escape = 0xff1b;
constexpr uint32_t XK_Home = 0xff50;
constexpr uint32_t XK_Left = 0xff51;
constexpr uint32_t XK_Up = 0xff52;
constexpr uint32_t XK_Right = 0xff53;
constexpr uint32_t XK_Down = 0xff54;
constexpr uint32_t XK_Page_Up = 0xff55;
constexpr uint32_t XK_Page_Down = 0xff56;
constexpr uint32_t XK_End = 0xff57;
constexpr uint32_t XK_KP_Enter = 0xff8d;
constexpr uint32_t XK_KP_Home = 0xff95;
constexpr uint32_t XK_KP_Left = 0xff96;
constexpr uint32_t XK_KP_Up = 0xff97;
constexpr uint32_t XK_KP_Right = 0xff98;
constexpr uint32_t XK_KP_Down = 0xff99;
constexpr uint32_t XK_KP_Page_Up = 0xff9a;
constexpr uint32_t XK_KP_Page_Down = 0xff9b;
constexpr uint32_t XK_KP_End = 0xff9c;
constexpr uint32_t XK_KP_Delete = 0xff9f;
constexpr uint32_t XK_KP_Multiply = 0xffaa;
constexpr uint32_t XK_KP_Add = 0xffab;
constexpr uint32_t XK_KP_Subtract = 0xffad;
constexpr uint32_t XK_KP_Decimal = 0xffae;
constexpr uint32_t XK_KP_Divide = 0xffaf;
constexpr uint32_t XK_KP_0 = 0xffb0;
constexpr uint32_t XK_KP_9 = 0xffb9;
constexpr uint32_t XK_Shift_L = 0xffe1;
constexpr uint32_t XK_Shift_R = 0xffe2;
constexpr uint32_t XK_Delete = 0xffff;
constexpr uint32_t XK_ISO_Left_Tab = 0xfe20;

int SpecialKeyCode(uint32_t keyval) {
  switch (keyval) {
    case XK_BackSpace: return OVKeyCode::Backspace;
    case XK_Tab:
    case XK_ISO_Left_Tab: return OVKeyCode::Tab;
    case XK_Return:
    case XK_KP_Enter: return OVKeyCode::Return;
    case XK_Escape: return OVKeyCode::Esc;
    case XK_Home:
    case XK_KP_Home: return OVKeyCode::Home;
    case XK_End:
    case XK_KP_End: return OVKeyCode::End;
    case XK_Left:
    case XK_KP_Left: return OVKeyCode::Left;
    case XK_Right:
    case XK_KP_Right: return OVKeyCode::Right;
    case XK_Up:
    case XK_KP_Up: return OVKeyCode::Up;
    case XK_Down:
    case XK_KP_Down: return OVKeyCode::Down;
    case XK_Page_Up:
    case XK_KP_Page_Up: return OVKeyCode::PageUp;
    case XK_Page_Down:
    case XK_KP_Page_Down: return OVKeyCode::PageDown;
    case XK_Delete:
    case XK_KP_Delete: return OVKeyCode::Delete;
    default: return 0;
  }
}

char KeypadCharacter(uint32_t keyval) {
  if (keyval >= XK_KP_0 && keyval <= XK_KP_9) return static_cast<char>('0' + (keyval - XK_KP_0));
  switch (keyval) {
    case XK_KP_Multiply: return '*';
    case XK_KP_Add: return '+';
    case XK_KP_Subtract: return '-';
    case XK_KP_Decimal: return '.';
    case XK_KP_Divide: return '/';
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

}  // namespace

unsigned CodePointCount(const std::string& utf8) {
  unsigned count = 0;
  for (unsigned char c : utf8)
    if ((c & 0xC0) != 0x80) ++count;
  return count;
}

std::string SubstringByCodePoints(const std::string& utf8, unsigned start, unsigned length) {
  size_t begin = utf8.size();
  size_t end = utf8.size();
  unsigned index = 0;
  for (size_t i = 0; i <= utf8.size(); ++i) {
    const bool boundary = i == utf8.size() ||
                          (static_cast<unsigned char>(utf8[i]) & 0xC0) != 0x80;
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

Session::Session(std::unique_ptr<ChiaKey::Engine> engine) : engine_(std::move(engine)) {}

bool Session::composing() const { return engine_ && engine_->isComposing(); }

bool Session::handle(int keyCode, const std::string& text,
                     const ChiaKey::KeyModifiers& modifiers) {
  ChiaKey::KeyEvent event;
  event.keyCode = keyCode;
  event.receivedString = text;
  event.modifiers = modifiers;
  return engine_->handleKey(event);
}

bool Session::processKey(uint32_t keyval, uint32_t state) {
  const bool release = state & kReleaseMask;
  const bool isShift = keyval == XK_Shift_L || keyval == XK_Shift_R;
  const uint32_t chords = kControlMask | kMod1Mask | kSuperMask | kMetaMask;

  if (release) {
    if (!isShift) return false;
    // a Shift+Tab completion gesture ends on the Shift release
    if (engine_ && chinese_ && engine_->wantsShiftRelease()) {
      shiftAlone_ = false;
      ChiaKey::KeyModifiers modifiers = ModifiersFrom(state);
      modifiers.shift = false;
      return handle(keyval == XK_Shift_R ? OVKeyCode::RightShift : OVKeyCode::LeftShift, "",
                    modifiers);
    }
    if (shiftAlone_ && shiftToggles_ && engine_ && !(state & chords)) {
      shiftAlone_ = false;
      setChineseMode(!chinese_);
      modeChanged_ = true;
    }
    shiftAlone_ = false;
    // the app still sees the release, so its own Shift state stays right
    return false;
  }

  if (isShift) {
    shiftAlone_ = !(state & chords);
    return false;
  }
  shiftAlone_ = false;
  if (!engine_ || !chinese_) return false;

  const bool isComposing = composing();
  const ChiaKey::KeyModifiers modifiers = ModifiersFrom(state);
  if ((state & (kSuperMask | kMetaMask)) && !isComposing) return false;

  if (const int keyCode = SpecialKeyCode(keyval)) {
    // with nothing composed, editing keys belong to the app
    if (!isComposing) return false;
    return handle(keyCode, "", modifiers);
  }

  if (const char character = KeypadCharacter(keyval)) {
    if (!isComposing) return false;
    ChiaKey::KeyModifiers keypad = modifiers;
    // the module types keypad keys as themselves, not as Bopomofo
    keypad.numLock = true;
    return handle(character, std::string(1, character), keypad);
  }

  if (keyval >= 0x20 && keyval <= 0x7e) {
    if ((modifiers.ctrl || modifiers.alt) && !isComposing) return false;
    const char character = static_cast<char>(keyval);
    const std::string text(1, character);
    if (handle(character, text, modifiers)) return true;
    if (isComposing && !modifiers.ctrl && !modifiers.alt) {
      // a key the engine refuses mid-composition must land after it,
      // not inside it
      commitComposition();
      pendingCommit_ += text;
      return true;
    }
    return false;
  }
  return false;
}

bool Session::selectCandidateOnPage(unsigned indexInPage) {
  if (!engine_) return false;
  const ChiaKey::EngineState state = engine_->snapshot();
  const ChiaKey::CandidateState& panel = state.candidateState;
  if (!panel.visible || panel.candidatesPerPage == 0) return false;
  const size_t index = panel.currentPage * panel.candidatesPerPage + indexInPage;
  if (index >= panel.candidates.size()) return false;
  return engine_->selectCandidate(index);
}

bool Session::sendKeyCode(int keyCode) {
  if (!engine_ || !composing()) return false;
  return handle(keyCode, "", ChiaKey::KeyModifiers());
}

void Session::collectCommit() {
  if (!engine_) return;
  const ChiaKey::EngineState state = engine_->snapshot();
  if (!state.committedText.empty()) {
    pendingCommit_ += state.committedText;
    engine_->acknowledgeCommit();
  }
}

void Session::commitComposition() {
  if (!engine_) return;
  for (int attempt = 0; attempt < 3 && engine_->isComposing(); ++attempt) {
    if (engine_->snapshot().candidateState.visible) handle(OVKeyCode::Esc, "", {});
    handle(OVKeyCode::Return, "", {});
    collectCommit();
  }
  if (engine_->isComposing()) {
    // nothing would take it: keep the text, drop the reading
    pendingCommit_ += engine_->snapshot().composingText;
    engine_->reset();
  }
}

void Session::reset() {
  if (engine_) engine_->reset();
  pendingCommit_.clear();
  shiftAlone_ = false;
}

void Session::setChineseMode(bool chinese) {
  if (chinese == chinese_) return;
  commitComposition();
  chinese_ = chinese;
}

bool Session::takeModeChanged() {
  const bool changed = modeChanged_;
  modeChanged_ = false;
  return changed;
}

Display Session::display() {
  collectCommit();
  Display display;
  display.commit.swap(pendingCommit_);
  if (!engine_) return display;

  const ChiaKey::EngineState state = engine_->snapshot();
  const unsigned composingLength = CodePointCount(state.composingText);
  const unsigned cursor = std::min<unsigned>(state.cursorPosition, composingLength);
  const unsigned readingLength = CodePointCount(state.readingText);
  display.preedit = SubstringByCodePoints(state.composingText, 0, cursor) + state.readingText +
                    SubstringByCodePoints(state.composingText, cursor, composingLength - cursor);
  display.preeditCursor = cursor + readingLength;
  display.readingStart = cursor;
  display.readingLength = readingLength;
  if (state.highlight.length > 0) {
    unsigned start = static_cast<unsigned>(state.highlight.location);
    if (start >= cursor) start += readingLength;
    display.highlightStart = start;
    display.highlightLength = static_cast<unsigned>(state.highlight.length);
  }

  const ChiaKey::CandidateState& panel = state.candidateState;
  if (panel.visible && !panel.candidates.empty()) {
    display.candidatesVisible = true;
    display.candidates = panel.candidates;
    display.candidatesPerPage = static_cast<unsigned>(std::max<size_t>(panel.candidatesPerPage, 1));
    display.highlightedCandidate = static_cast<unsigned>(panel.highlightedCandidateIndex);
    display.horizontal = horizontal_;
  }

  display.auxiliary = state.tooltip;
  for (const std::string& notification : state.notifications) {
    if (!display.auxiliary.empty()) display.auxiliary += "  ";
    display.auxiliary += notification;
  }
  return display;
}

}  // namespace ChiaKeyLinux
