//
// HostConfig.h
//
// The Linux hosts' settings (IBus and Fcitx 5 share them), in $XDG_CONFIG_HOME/chiakey/chiakey.conf (a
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
  // passed to Runtime::Create and Runtime::setConfig
  ChiaKey::EngineConfig engine;
  // empty keeps the engine's own (Smart Mandarin)
  std::string inputMethod;
  // suggest the next words after a commit (an engine module setting)
  bool associatedPhrases = false;
  // a lone Shift switches between Chinese and English
  bool shiftTogglesMode = true;
  // start each session in Chinese (true) or English
  bool startInChinese = true;

  // $XDG_CONFIG_HOME/chiakey/chiakey.conf
  static std::string Path();
  // Missing keys keep their defaults; a missing file is written with them.
  static HostConfig Load();
  // Writes the settings the panel menu changes (LearningPaused,
  // AssociatedPhrases, InputMethod), keeping the user's comments and other keys.
  bool save() const;
  // the file's mtime, to reload when it is edited
  static std::time_t ModificationTime();
};

// Where the bundled lexicon and the user's data live.
// The package's data directory, /usr/share/chiakey; CHIAKEY_DATA_DIR overrides it.
std::string DataDirectory();
// DataDirectory()/LexiconV2/lexicon.db; CHIAKEY_LEXICON_DB overrides it
// (a build tree, the tests).
std::string LexiconDatabasePath();
// $XDG_DATA_HOME/chiakey, created private (0700): learning and user phrases.
std::string UserDataDirectory();

}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_HOST_CONFIG_H_
