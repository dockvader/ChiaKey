//
// Session.h
//
// One input context's ChiaKey::Engine and the key and display logic of the
// IBus host, kept free of IBus and GLib so Tests/SessionTests.cpp can drive it.
//

#ifndef CHIAKEY_LINUX_SESSION_H_
#define CHIAKEY_LINUX_SESSION_H_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <ChiaKeyCore/ChiaKeyCore.h>

namespace ChiaKeyLinux {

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

// What the engine's state asks the host to show.
struct Display {
  std::string commit;
  // composing text with the reading at the cursor; offsets in code points
  std::string preedit;
  unsigned preeditCursor = 0;
  unsigned highlightStart = 0;
  unsigned highlightLength = 0;
  unsigned readingStart = 0;
  unsigned readingLength = 0;
  bool candidatesVisible = false;
  std::vector<std::string> candidates;
  unsigned candidatesPerPage = 0;
  unsigned highlightedCandidate = 0;
  bool horizontal = false;
  std::string auxiliary;
};

class Session {
 public:
  // engine may be null (no lexicon): every key then passes through
  explicit Session(std::unique_ptr<ChiaKey::Engine> engine);

  // An X keysym and IBus modifier state, as IBusEngine::process_key_event
  // gets them. True when the key was used and must not reach the app.
  bool processKey(uint32_t keyval, uint32_t state);

  // Index within the page the panel shows, as candidate_clicked reports it.
  bool selectCandidateOnPage(unsigned indexInPage);
  // OVKeyCode values from the panel's page and cursor buttons.
  bool sendKeyCode(int keyCode);

  // Commits what is being composed as Return would.
  void commitComposition();
  void reset();

  bool hasEngine() const { return engine_ != nullptr; }
  bool composing() const;

  // Chinese (keys go to the engine) or English (keys pass through).
  bool chineseMode() const { return chinese_; }
  void setChineseMode(bool chinese);
  // set when a lone Shift toggled the mode, until taken
  bool takeModeChanged();

  void setShiftTogglesMode(bool value) { shiftToggles_ = value; }
  void setHorizontalCandidates(bool value) { horizontal_ = value; }

  // The current state; acknowledges the engine's commit.
  Display display();

 private:
  bool handle(int keyCode, const std::string& text, const ChiaKey::KeyModifiers& modifiers);
  void collectCommit();

  std::unique_ptr<ChiaKey::Engine> engine_;
  std::string pendingCommit_;
  bool chinese_ = true;
  bool shiftToggles_ = true;
  bool horizontal_ = false;
  bool modeChanged_ = false;
  // a Shift went down with nothing else since
  bool shiftAlone_ = false;
};

// UTF-8 helpers shared with the IBus glue.
unsigned CodePointCount(const std::string& utf8);
std::string SubstringByCodePoints(const std::string& utf8, unsigned start, unsigned length);

}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_SESSION_H_
