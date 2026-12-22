//
// Session.cpp
//

#include "Session.h"

#include "KeyMapping.h"

#include <algorithm>

#include "OVBase.h"
#include "OVKey.h"

namespace ChiaKeyLinux {

using OpenVanilla::OVKeyCode;


// Counts lead bytes: every byte that is not a UTF-8 continuation (10xxxxxx).
unsigned CodePointCount(const std::string& utf8) {
  unsigned count = 0;
  for (unsigned char c : utf8)
    if ((c & 0xC0) != 0x80) ++count;
  return count;
}

// Walks the code point boundaries (and the end of the string) to find the
// byte offsets of start and start + length.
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
  // a password never reaches the engine: not shown as Bopomofo, not learned
  if (password_) {
    shiftAlone_ = false;
    return false;
  }
  const bool release = state & kReleaseMask;
  const bool isShift = keyval == Keysym::Shift_L || keyval == Keysym::Shift_R;
  const uint32_t chords = kControlMask | kMod1Mask | kSuperMask | kMetaMask;

  if (release) {
    if (!isShift) return false;
    // a Shift+Tab completion gesture ends on the Shift release
    if (engine_ && chinese_ && engine_->wantsShiftRelease()) {
      shiftAlone_ = false;
      ChiaKey::KeyModifiers modifiers = ModifiersFrom(state);
      modifiers.shift = false;
      return handle(keyval == Keysym::Shift_R ? OVKeyCode::RightShift : OVKeyCode::LeftShift, "",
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
  // Super/Meta shortcuts (window management, launchers) are the desktop's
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

  // printable ASCII: keysyms 0x20-0x7e equal their characters
  if (keyval >= 0x20 && keyval <= 0x7e) {
    // Ctrl+C and the like are the app's; while composing they go to the
    // engine, which has its own Ctrl shortcuts (e.g. adding a phrase)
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
  // a function key, or a keysym of a non-Latin layout: not the engine's
  return false;
}

bool Session::selectCandidateOnPage(unsigned indexInPage) {
  if (!engine_ || password_) return false;
  const ChiaKey::EngineState state = engine_->snapshot();
  const ChiaKey::CandidateState& panel = state.candidateState;
  if (!panel.visible || panel.candidatesPerPage == 0) return false;
  // the panel numbers candidates within the page it shows, which is the
  // engine's current page: IBus pages the lookup table the same way, and the Fcitx host shows that page
  const size_t index = panel.currentPage * panel.candidatesPerPage + indexInPage;
  if (index >= panel.candidates.size()) return false;
  return engine_->selectCandidate(index);
}

bool Session::sendKeyCode(int keyCode) {
  if (!engine_ || password_ || !composing()) return false;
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
  // Esc closes an open list without picking; the first Return may only turn
  // a pending reading into a character, so a few tries are allowed.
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

void Session::setPasswordField(bool password) {
  if (password == password_) return;
  if (password) commitComposition();
  password_ = password;
  shiftAlone_ = false;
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

  // The engine reports the composing text and the reading apart; the reading
  // is shown at the cursor (as on macOS and Windows), so offsets at or after
  // the cursor move right by its length.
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
