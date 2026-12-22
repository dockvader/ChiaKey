//
// Session.h
//
// One input context's ChiaKey::Engine and the key and display logic of the
// Linux hosts (IBus and Fcitx 5), kept free of both and of GLib so the unit
// tests (Tests/Unit/SessionTest.cpp) can drive it.
//

#ifndef CHIAKEY_LINUX_SESSION_H_
#define CHIAKEY_LINUX_SESSION_H_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <ChiaKeyCore/ChiaKeyCore.h>

#include "KeyMapping.h"

namespace ChiaKeyLinux {

// What the engine's state asks the host to show, from Session::display().
// Offsets and lengths count Unicode code points of preedit, as IBusText does (the Fcitx host converts them to bytes).
struct Display {
  // text to commit to the app now; empty when there is none
  std::string commit;
  // the composing text with the reading (the Bopomofo being typed) at the cursor
  std::string preedit;
  // where the caret goes in preedit: after the reading
  unsigned preeditCursor = 0;
  // the segment the candidate list would replace; length 0 when none
  unsigned highlightStart = 0;
  unsigned highlightLength = 0;
  // where the reading sits in preedit; length 0 when nothing is being typed
  unsigned readingStart = 0;
  unsigned readingLength = 0;

  // the candidate list: every candidate, not only the current page
  bool candidatesVisible = false;
  std::vector<std::string> candidates;
  // one per selection key; the panel shows the page holding highlightedCandidate
  unsigned candidatesPerPage = 0;
  // index into candidates
  unsigned highlightedCandidate = 0;
  // laid out in a row (settings: HorizontalCandidates) rather than a column
  bool horizontal = false;

  // a tooltip or notification from the engine, for the auxiliary text
  std::string auxiliary;
};

// One input context's ChiaKey::Engine, with the rules of the Linux hosts:
//
// - In Chinese mode keys go to the engine. With nothing composed, editing
//   keys (Return, Backspace, arrows...), Ctrl/Alt/Super shortcuts and keypad
//   keys go to the app instead, as on Windows.
// - A key the engine refuses in the middle of a composition commits the
//   composition first, then is typed itself, so it never lands inside it.
// - A lone Shift (pressed and released with nothing in between) switches
//   between Chinese and English; in English every key goes to the app.
// - Key releases always reach the app, so its own Shift state stays right.
// - In a password or PIN field every key goes to the app untouched, as
//   ibus-chewing and ibus-libpinyin do: nothing is shown and nothing learned.
//
// After any call that may change what is shown, the host calls display().
class Session {
 public:
  // engine may be null (no lexicon): every key then passes through
  explicit Session(std::unique_ptr<ChiaKey::Engine> engine);

  // An X keysym and X/IBus modifier state, as IBusEngine::process_key_event
  // gets them (the Fcitx host converts its state to these bits). True when the key was used and must not reach the app.
  bool processKey(uint32_t keyval, uint32_t state);

  // Picks a candidate by its index within the page the panel shows, as
  // candidate_clicked reports it. False when no list is open or the index is
  // past the last candidate.
  bool selectCandidateOnPage(unsigned indexInPage);
  // Sends an OVKeyCode from the panel's page and cursor buttons. Does nothing
  // (false) with nothing composed.
  bool sendKeyCode(int keyCode);

  // Commits what is being composed, as Return would: the text is learned
  // from and reported by the next display(). Falls back to committing the
  // composing text without the reading if the engine will not take it.
  void commitComposition();
  // Drops what is being composed without committing it (focus out, a reset from the app).
  void reset();

  bool hasEngine() const { return engine_ != nullptr; }
  // something is composed, being typed, or listed
  bool composing() const;

  // Chinese (keys go to the engine) or English (keys pass through).
  bool chineseMode() const { return chinese_; }
  // Switching commits what is being composed first.
  void setChineseMode(bool chinese);
  // True once after a lone Shift switched the mode, so the host can update
  // its mode indicator and share the mode with other input contexts.
  bool takeModeChanged();

  // The app says the focused field takes a password or PIN (IBus content
  // type, Fcitx capability flag). Entering one commits what is being composed.
  void setPasswordField(bool password);
  bool passwordField() const { return password_; }

  // settings: ShiftTogglesMode, HorizontalCandidates
  void setShiftTogglesMode(bool value) { shiftToggles_ = value; }
  void setHorizontalCandidates(bool value) { horizontal_ = value; }

  // What to show now. Takes any committed text: each commit is reported once.
  Display display();

 private:
  bool handle(int keyCode, const std::string& text, const ChiaKey::KeyModifiers& modifiers);
  // moves the engine's committed text to pendingCommit_ and acknowledges it
  void collectCommit();

  std::unique_ptr<ChiaKey::Engine> engine_;
  // committed text not yet reported by display()
  std::string pendingCommit_;
  bool chinese_ = true;
  bool shiftToggles_ = true;
  bool horizontal_ = false;
  bool modeChanged_ = false;
  bool password_ = false;
  // a Shift went down with nothing else since
  bool shiftAlone_ = false;
};

// UTF-8 helpers shared with the host glue. Positions count code points;
// SubstringByCodePoints clips a range that runs past the end.
unsigned CodePointCount(const std::string& utf8);
std::string SubstringByCodePoints(const std::string& utf8, unsigned start, unsigned length);

}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_SESSION_H_
