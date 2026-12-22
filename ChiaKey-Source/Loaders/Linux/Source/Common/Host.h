//
// Host.h
//
// What every input context of one input method process shares, whichever
// framework runs it (IBus or Fcitx 5): the ChiaKey::Runtime opened on the
// installed lexicon, the settings from chiakey.conf, and the Chinese/English
// mode, which follows the user from field to field as on macOS.
//

#ifndef CHIAKEY_LINUX_HOST_H_
#define CHIAKEY_LINUX_HOST_H_

#include <ctime>
#include <memory>
#include <string>

#include <ChiaKeyCore/ChiaKeyCore.h>

#include "HostConfig.h"
#include "Session.h"

namespace ChiaKeyLinux {

class Host {
 public:
  // The process's one Host, started on first use.
  static Host& Get();
  // The Host if an input context has started it, else null (for exit-time
  // saving, which must not open the lexicon just to find nothing to save).
  static Host* Running();

  // A Session for a new input context: its own Engine on the shared runtime
  // (none without a lexicon: keys then pass through), in the shared mode,
  // with the settings applied.
  std::unique_ptr<Session> newSession();
  // The settings the Session itself reads (Shift toggling, list direction).
  void applySessionSettings(Session& session) const;

  // Rereads chiakey.conf if it was edited since it was read, so an edit
  // applies on the next focus without restarting the input method.
  void reloadConfigIfChanged();
  // Writes the menu's toggles to chiakey.conf and applies them.
  void saveConfig();
  // Writes learning a busy database put off; the engine normally saves as it goes.
  void saveLearning();
  // Opens chiakey.conf in the desktop's editor, writing the commented
  // defaults first if there is no file.
  static void openConfigFile();

  HostConfig& config() { return config_; }
  const HostConfig& config() const { return config_; }

  // Chinese or English, shared by every input context.
  bool chinese() const { return chinese_; }
  void setChinese(bool chinese) { chinese_ = chinese; }

  // Why there is no runtime (missing or unreadable lexicon); empty when there is one.
  const std::string& error() const { return error_; }
  // The note to show in place of the engine's own for a session without an
  // engine, or the engine's note otherwise.
  std::string auxiliaryText(const Session& session, const std::string& engineText) const;

 private:
  Host();
  // The settings the engine keeps in its modules rather than in EngineConfig.
  // Changing either rebuilds every engine context, so only on a real change.
  void applyModuleSettings();

  std::shared_ptr<ChiaKey::Runtime> runtime_;
  std::string error_;
  HostConfig config_;
  // chiakey.conf's modification time when config_ was read
  std::time_t configTime_ = 0;
  bool chinese_ = true;
};

}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_HOST_H_
