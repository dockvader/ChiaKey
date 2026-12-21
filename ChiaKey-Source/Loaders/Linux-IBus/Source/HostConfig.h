//
// HostConfig.h
//
// The IBus host's settings, in $XDG_CONFIG_HOME/chiakey/chiakey.conf (a
// GKeyFile). ChiaKeyCore reapplies the EngineConfig it is given, so the host
// keeps them (ChiaKeyCore.h).
//

#ifndef CHIAKEY_LINUX_HOST_CONFIG_H_
#define CHIAKEY_LINUX_HOST_CONFIG_H_

#include <ctime>
#include <string>

#include <ChiaKeyCore/ChiaKeyCore.h>

namespace ChiaKeyLinux {

struct HostConfig {
  ChiaKey::EngineConfig engine;
  // empty keeps the engine's own (Smart Mandarin)
  std::string inputMethod;
  bool associatedPhrases = false;
  bool shiftTogglesMode = true;
  // start each session in Chinese (true) or English
  bool startInChinese = true;

  static std::string Path();
  // Missing keys keep their defaults; a missing file is written with them.
  static HostConfig Load();
  bool save() const;
  // the file's mtime, to reload when it is edited
  static std::time_t ModificationTime();
};

// Where the bundled lexicon and the user's data live.
std::string LexiconDatabasePath();
std::string DataDirectory();
std::string UserDataDirectory();

}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_HOST_CONFIG_H_
