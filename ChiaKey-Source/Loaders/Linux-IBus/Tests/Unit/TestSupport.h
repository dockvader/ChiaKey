//
// TestSupport.h -- shared by the unit tests
//

#ifndef CHIAKEY_LINUX_TEST_SUPPORT_H_
#define CHIAKEY_LINUX_TEST_SUPPORT_H_

#include <stdlib.h>

#include <memory>
#include <string>

#include <ChiaKeyCore/ChiaKeyCore.h>
#include <gtest/gtest.h>

#include "FixtureLexicon.h"
#include "Session.h"

namespace ChiaKeyLinux {
namespace Testing {

// A new directory under $TMPDIR; left behind for a failed test to be looked at.
inline std::string TempDirectory(const char* name) {
  const char* base = getenv("TMPDIR");
  std::string pattern = std::string(base && *base ? base : "/tmp") + "/" + name + ".XXXXXX";
  if (!mkdtemp(pattern.data())) return std::string();
  return pattern;
}

// A runtime on the fixture lexicon, in a fresh directory.
inline std::shared_ptr<ChiaKey::Runtime> FixtureRuntime(bool learningPaused) {
  const std::string dir = TempDirectory("chiakey-unit");
  std::string error;
  if (dir.empty() || !WriteFixtureLexicon(dir, &error)) {
    ADD_FAILURE() << "fixture lexicon: " << error;
    return nullptr;
  }
  ChiaKey::RuntimePaths paths;
  paths.lexiconDatabasePath = dir + "/lexicon.db";
  paths.writablePath = dir;
  // the IBus host's settings (HostConfig::Load) where they differ from the core's
  ChiaKey::EngineConfig config;
  config.candidateSelectionKeys = "1234567890";
  config.expandableCandidatePanel = false;
  config.learningPaused = learningPaused;
  auto runtime = ChiaKey::Runtime::Create(paths, config, &error);
  if (!runtime) ADD_FAILURE() << "runtime: " << error;
  return runtime;
}

// Types printable keys as X keysyms, which equal their ASCII codes.
inline void Type(Session& session, const char* keys) {
  for (const char* p = keys; *p; ++p) session.processKey(static_cast<unsigned char>(*p), 0);
}

// A lone Shift: pressed, then released with nothing in between.
inline void TapShift(Session& session) {
  session.processKey(Keysym::Shift_L, 0);
  session.processKey(Keysym::Shift_L, kShiftMask | kReleaseMask);
}

}  // namespace Testing
}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_TEST_SUPPORT_H_
