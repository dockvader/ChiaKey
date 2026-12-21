// Drives ChiaKeyLinux::Session with X keysyms the way the IBus engine does.
// Usage: chiakey_session_tests LEXICON_DB WRITABLE_DIR [fixture]
#include <cstdio>
#include <cstring>
#include <string>

#include "Session.h"

using ChiaKeyLinux::Display;
using ChiaKeyLinux::Session;

namespace {

int failures = 0;

void Check(bool ok, const std::string& what) {
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++failures;
}

constexpr uint32_t kReturn = 0xff0d, kBackSpace = 0xff08, kLeft = 0xff51, kShiftL = 0xffe1,
                   kKP1 = 0xffb1, kEscape = 0xff1b;
constexpr uint32_t kShift = ChiaKeyLinux::kShiftMask, kRelease = ChiaKeyLinux::kReleaseMask,
                   kControl = ChiaKeyLinux::kControlMask;

void Type(Session& session, const char* keys) {
  for (const char* p = keys; *p; ++p) session.processKey(static_cast<unsigned char>(*p), 0);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s LEXICON_DB WRITABLE_DIR [fixture]\n", argv[0]);
    return 2;
  }
  const bool fixture = argc > 3 && std::strcmp(argv[3], "fixture") == 0;
  ChiaKey::RuntimePaths paths;
  paths.lexiconDatabasePath = argv[1];
  paths.writablePath = argv[2];
  ChiaKey::EngineConfig config;
  config.candidateSelectionKeys = "1234567890";
  std::string error;
  auto runtime = ChiaKey::Runtime::Create(paths, config, &error);
  Check(runtime != nullptr, "runtime " + error);
  if (!runtime) return 1;
  Session session(runtime->createEngine(&error));
  Check(session.hasEngine(), "engine " + error);

  Type(session, "su");
  Display d = session.display();
  Check(d.preedit == "ㄋㄧ" && d.preeditCursor == 2 && d.readingLength == 2,
        "reading shows in the preedit: '" + d.preedit + "'");
  Type(session, "3cl3");
  d = session.display();
  Check(d.preedit == "你好" && d.preeditCursor == 2 && d.commit.empty(),
        "composes 你好: '" + d.preedit + "'");

  Check(session.processKey(kLeft, 0), "Left is taken while composing");
  Type(session, "e");
  d = session.display();
  Check(d.preedit == "你ㄍ好" && d.preeditCursor == 2 && d.readingStart == 1,
        "the reading sits at the cursor: '" + d.preedit + "'");
  Check(session.processKey(kBackSpace, 0), "Backspace removes the reading");
  d = session.display();
  Check(d.preedit == "你好", "back to 你好: '" + d.preedit + "'");

  Check(session.processKey(kReturn, 0), "Return is taken while composing");
  d = session.display();
  Check(d.commit == "你好" && d.preedit.empty(), "Return commits: '" + d.commit + "'");

  Check(!session.processKey(kReturn, 0), "Return with nothing composed goes to the app");
  Check(!session.processKey(kBackSpace, 0), "Backspace with nothing composed goes to the app");
  Check(!session.processKey(kLeft, 0), "arrows with nothing composed go to the app");
  Check(!session.processKey(' ', 0), "Space with nothing composed goes to the app");
  Check(!session.processKey('c', kControl), "Ctrl+C goes to the app");
  Check(!session.processKey(kKP1, 0), "keypad digits go to the app");
  Check(!session.processKey('s', kRelease), "key releases go to the app");

  Type(session, "su3");
  Check(session.processKey(' ', 0), "Space opens the candidates");
  d = session.display();
  Check(d.candidatesVisible && d.candidatesPerPage == 10 && !d.candidates.empty() &&
            d.candidates[0] == "你",
        "candidates: " + std::to_string(d.candidates.size()));
  if (fixture) {
    unsigned index = 0;
    while (index < d.candidates.size() && d.candidates[index] != "𠇍") ++index;
    Check(index < d.candidates.size(), "the non-BMP candidate is listed");
    Check(session.selectCandidateOnPage(index), "pick it from the page");
    d = session.display();
    Check(d.preedit == "𠇍" && !d.candidatesVisible, "the pick composes: '" + d.preedit + "'");
  } else {
    Check(session.selectCandidateOnPage(1), "pick the second");
    d = session.display();
    Check(!d.candidatesVisible && !d.preedit.empty(), "the pick composes: '" + d.preedit + "'");
  }
  session.processKey(kReturn, 0);
  d = session.display();
  Check(!d.commit.empty() && d.preedit.empty(), "commits the pick: '" + d.commit + "'");

  // Smart Mandarin learns picks, so what su3 composes now depends on the
  // lexicon and the pick above: compare with what it composed, not 你
  Type(session, "su3");
  const std::string composed = session.display().preedit;
  session.processKey(' ', 0);
  Check(session.processKey(kEscape, 0), "Esc closes the candidates");
  d = session.display();
  Check(!d.candidatesVisible && d.preedit == composed && !composed.empty(),
        "the composition stays: '" + d.preedit + "'");
  session.reset();
  Check(!session.composing(), "reset clears it");

  // a lone Shift toggles the mode on its release
  Check(!session.processKey(kShiftL, 0), "Shift press goes to the app");
  Check(!session.processKey(kShiftL, kShift | kRelease), "Shift release goes to the app");
  Check(!session.chineseMode() && session.takeModeChanged(), "a lone Shift switches to English");
  Check(!session.processKey('s', 0), "English letters go to the app");
  session.processKey(kShiftL, 0);
  session.processKey(kShiftL, kShift | kRelease);
  Check(session.chineseMode(), "and back to Chinese");
  session.takeModeChanged();

  session.processKey(kShiftL, 0);
  session.processKey('S', kShift);
  session.processKey(kShiftL, kShift | kRelease);
  Check(session.chineseMode() && !session.takeModeChanged(), "Shift used as a modifier toggles nothing");
  session.reset();

  Type(session, "su3");
  const std::string beforeSwitch = session.display().preedit;
  session.processKey(kShiftL, 0);
  session.processKey(kShiftL, kShift | kRelease);
  d = session.display();
  Check(!session.chineseMode() && d.commit == beforeSwitch && !d.commit.empty() && d.preedit.empty(),
        "switching mode commits the composition: '" + d.commit + "'");
  session.setChineseMode(true);

  Session empty(nullptr);
  Check(!empty.processKey('s', 0) && empty.display().preedit.empty(), "no engine: keys pass through");

  runtime->saveLearning();
  std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
