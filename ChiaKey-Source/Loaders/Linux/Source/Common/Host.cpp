//
// Host.cpp
//

#include "Host.h"

#include <exception>

#include <glib.h>

namespace ChiaKeyLinux {

namespace {
// never destroyed: the frameworks may still call in while the process exits
Host* g_host = nullptr;
}  // namespace

Host& Host::Get() {
  if (!g_host) g_host = new Host();
  return *g_host;
}

Host* Host::Running() { return g_host; }

// Opens the runtime. Without a lexicon the host still runs: keys pass
// through and auxiliaryText() says what is missing.
Host::Host() {
  config_ = HostConfig::Load();
  configTime_ = HostConfig::ModificationTime();
  chinese_ = config_.startInChinese;

  ChiaKey::RuntimePaths paths;
  paths.lexiconDatabasePath = LexiconDatabasePath();
  paths.resourcePath = DataDirectory();
  paths.loadedPath = paths.resourcePath;
  paths.writablePath = UserDataDirectory();
  if (!g_file_test(paths.lexiconDatabasePath.c_str(), G_FILE_TEST_EXISTS)) {
    error_ = "找不到詞庫 " + paths.lexiconDatabasePath;
  } else {
    try {
      runtime_ = ChiaKey::Runtime::Create(paths, config_.engine, &error_);
    } catch (const std::exception& exception) {
      error_ = exception.what();
    }
  }
  if (runtime_) {
    error_.clear();
    applyModuleSettings();
  } else {
    if (error_.empty()) error_ = "無法開啟詞庫";
    g_warning("ChiaKey: %s", error_.c_str());
  }
}

std::unique_ptr<Session> Host::newSession() {
  std::unique_ptr<ChiaKey::Engine> engine;
  if (runtime_) {
    std::string error;
    engine = runtime_->createEngine(&error);
    if (!engine) g_warning("ChiaKey: %s", error.c_str());
  }
  auto session = std::make_unique<Session>(std::move(engine));
  session->setChineseMode(chinese_);
  applySessionSettings(*session);
  return session;
}

void Host::applySessionSettings(Session& session) const {
  session.setShiftTogglesMode(config_.shiftTogglesMode);
  session.setHorizontalCandidates(config_.engine.horizontalCandidatePanel);
}

void Host::applyModuleSettings() {
  if (!runtime_) return;
  if (!config_.inputMethod.empty() && config_.inputMethod != runtime_->primaryInputMethod()) {
    runtime_->setPrimaryInputMethod(config_.inputMethod);
  }
  if (runtime_->associatedPhrasesEnabled() != config_.associatedPhrases) {
    runtime_->setAssociatedPhrasesEnabled(config_.associatedPhrases);
  }
}

void Host::reloadConfigIfChanged() {
  const std::time_t modified = HostConfig::ModificationTime();
  if (modified == configTime_) return;
  configTime_ = modified;
  config_ = HostConfig::Load();
  if (runtime_) {
    runtime_->setConfig(config_.engine);
    applyModuleSettings();
  }
}

void Host::saveConfig() {
  config_.save();
  // so the write does not count as an edit to reload
  configTime_ = HostConfig::ModificationTime();
  if (runtime_) {
    runtime_->setConfig(config_.engine);
    applyModuleSettings();
  }
}

void Host::saveLearning() {
  if (runtime_ && runtime_->hasUnsavedLearning()) runtime_->saveLearning();
}

void Host::openConfigFile() {
  HostConfig::Load();  // writes the commented defaults if there is no file
  gchar* quoted = g_shell_quote(HostConfig::Path().c_str());
  gchar* command = g_strconcat("xdg-open ", quoted, nullptr);
  g_spawn_command_line_async(command, nullptr);
  g_free(command);
  g_free(quoted);
}

std::string Host::auxiliaryText(const Session& session, const std::string& engineText) const {
  if (!session.hasEngine() && session.chineseMode() && !error_.empty()) return "千秋輸入法：" + error_;
  return engineText;
}

}  // namespace ChiaKeyLinux
