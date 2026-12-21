//
// ChiaKeyIBusEngine.cpp
//
// The IBusEngine subclass: IBus key events go to a Session, and the Session's
// Display becomes committed text, preedit, the lookup table and auxiliary
// text. One ChiaKey::Runtime per process, one Engine per IBus engine
// instance (input context), as ChiaKeyCore.h asks.
//

#include "ChiaKeyIBusEngine.h"

#include <ctime>
#include <memory>
#include <string>

#include "HostConfig.h"
#include "Session.h"

namespace {

using ChiaKeyLinux::Display;
using ChiaKeyLinux::HostConfig;
using ChiaKeyLinux::Session;

// --- the process's runtime --------------------------------------------------

struct Host {
  bool started = false;
  std::shared_ptr<ChiaKey::Runtime> runtime;
  std::string error;
  HostConfig config;
  std::time_t configTime = 0;
  // Chinese or English, shared by every input context like on macOS
  bool chinese = true;
};

Host& TheHost() {
  static Host host;
  return host;
}

void ApplyModuleSettings() {
  Host& host = TheHost();
  if (!host.runtime) return;
  if (!host.config.inputMethod.empty() &&
      host.config.inputMethod != host.runtime->primaryInputMethod()) {
    host.runtime->setPrimaryInputMethod(host.config.inputMethod);
  }
  if (host.runtime->associatedPhrasesEnabled() != host.config.associatedPhrases) {
    host.runtime->setAssociatedPhrasesEnabled(host.config.associatedPhrases);
  }
}

void StartHost() {
  Host& host = TheHost();
  if (host.started) return;
  host.started = true;
  host.config = HostConfig::Load();
  host.configTime = HostConfig::ModificationTime();
  host.chinese = host.config.startInChinese;

  ChiaKey::RuntimePaths paths;
  paths.lexiconDatabasePath = ChiaKeyLinux::LexiconDatabasePath();
  paths.resourcePath = ChiaKeyLinux::DataDirectory();
  paths.loadedPath = paths.resourcePath;
  paths.writablePath = ChiaKeyLinux::UserDataDirectory();
  if (!g_file_test(paths.lexiconDatabasePath.c_str(), G_FILE_TEST_EXISTS)) {
    host.error = "找不到詞庫 " + paths.lexiconDatabasePath;
  } else {
    try {
      host.runtime = ChiaKey::Runtime::Create(paths, host.config.engine, &host.error);
    } catch (const std::exception& exception) {
      host.error = exception.what();
    }
  }
  if (host.runtime) {
    ApplyModuleSettings();
  } else {
    if (host.error.empty()) host.error = "無法開啟詞庫";
    g_warning("ChiaKey: %s", host.error.c_str());
  }
}

void ReloadConfigIfChanged() {
  Host& host = TheHost();
  const std::time_t modified = HostConfig::ModificationTime();
  if (modified == host.configTime) return;
  host.configTime = modified;
  host.config = HostConfig::Load();
  if (host.runtime) {
    host.runtime->setConfig(host.config.engine);
    ApplyModuleSettings();
  }
}

void SaveConfig() {
  Host& host = TheHost();
  host.config.save();
  host.configTime = HostConfig::ModificationTime();
  if (host.runtime) {
    host.runtime->setConfig(host.config.engine);
    ApplyModuleSettings();
  }
}

void SaveLearning() {
  Host& host = TheHost();
  if (host.runtime && host.runtime->hasUnsavedLearning()) host.runtime->saveLearning();
}

}  // namespace

// --- the GObject ------------------------------------------------------------

struct _ChiaKeyIBusEngine {
  IBusEngine parent;
  Session* session;
  IBusLookupTable* table;
  IBusPropList* properties;
  IBusProperty* modeProperty;
  IBusProperty* learningProperty;
  IBusProperty* associatedProperty;
};

struct _ChiaKeyIBusEngineClass {
  IBusEngineClass parent;
};

G_DEFINE_TYPE(ChiaKeyIBusEngine, chiakey_ibus_engine, IBUS_TYPE_ENGINE)

namespace {

ChiaKeyIBusEngine* Self(IBusEngine* engine) {
  return reinterpret_cast<ChiaKeyIBusEngine*>(engine);
}

IBusText* Text(const std::string& string) { return ibus_text_new_from_string(string.c_str()); }

void UpdateProperties(ChiaKeyIBusEngine* self, bool notify) {
  Host& host = TheHost();
  const bool chinese = self->session->chineseMode();
  ibus_property_set_label(self->modeProperty, Text(chinese ? "中文" : "English"));
  ibus_property_set_symbol(self->modeProperty, Text(chinese ? "中" : "英"));
  ibus_property_set_state(self->learningProperty,
                          host.config.engine.learningPaused ? PROP_STATE_CHECKED : PROP_STATE_UNCHECKED);
  ibus_property_set_state(self->associatedProperty,
                          host.config.associatedPhrases ? PROP_STATE_CHECKED : PROP_STATE_UNCHECKED);
  if (notify) {
    IBusEngine* engine = IBUS_ENGINE(self);
    ibus_engine_update_property(engine, self->modeProperty);
    ibus_engine_update_property(engine, self->learningProperty);
    ibus_engine_update_property(engine, self->associatedProperty);
  }
}

// Shows what the engine's state asks for.
void Refresh(ChiaKeyIBusEngine* self) {
  IBusEngine* engine = IBUS_ENGINE(self);
  const Display display = self->session->display();

  if (!display.commit.empty()) ibus_engine_commit_text(engine, Text(display.commit));

  if (display.preedit.empty()) {
    ibus_engine_hide_preedit_text(engine);
  } else {
    IBusText* text = Text(display.preedit);
    const unsigned length = ChiaKeyLinux::CodePointCount(display.preedit);
    ibus_text_append_attribute(text, IBUS_ATTR_TYPE_UNDERLINE, IBUS_ATTR_UNDERLINE_SINGLE, 0, length);
    if (display.highlightLength > 0) {
      const unsigned start = display.highlightStart;
      const unsigned end = start + display.highlightLength;
      ibus_text_append_attribute(text, IBUS_ATTR_TYPE_BACKGROUND, 0xc8d8f8, start, end);
      ibus_text_append_attribute(text, IBUS_ATTR_TYPE_FOREGROUND, 0x000000, start, end);
    }
    // focus moving away commits what the app shows, as a KeyKey user expects
    ibus_engine_update_preedit_text_with_mode(engine, text, display.preeditCursor, TRUE,
                                              IBUS_ENGINE_PREEDIT_COMMIT);
  }

  if (display.candidatesVisible) {
    IBusLookupTable* table = self->table;
    ibus_lookup_table_clear(table);
    ibus_lookup_table_set_page_size(table, display.candidatesPerPage);
    ibus_lookup_table_set_orientation(
        table, display.horizontal ? IBUS_ORIENTATION_HORIZONTAL : IBUS_ORIENTATION_VERTICAL);
    for (const std::string& candidate : display.candidates)
      ibus_lookup_table_append_candidate(table, Text(candidate));
    // labels are the selection keys the engine reads
    const std::string& keys = TheHost().config.engine.candidateSelectionKeys;
    for (unsigned i = 0; i < display.candidatesPerPage && i < keys.size(); ++i)
      ibus_lookup_table_set_label(table, i, Text(std::string(1, keys[i])));
    ibus_lookup_table_set_cursor_pos(table, display.highlightedCandidate);
    ibus_engine_update_lookup_table(engine, table, TRUE);
  } else {
    ibus_engine_hide_lookup_table(engine);
  }

  std::string auxiliary = display.auxiliary;
  if (!self->session->hasEngine() && self->session->chineseMode() && !TheHost().error.empty())
    auxiliary = "千秋輸入法：" + TheHost().error;
  if (auxiliary.empty()) {
    ibus_engine_hide_auxiliary_text(engine);
  } else {
    ibus_engine_update_auxiliary_text(engine, Text(auxiliary), TRUE);
  }
}

void ApplySessionSettings(ChiaKeyIBusEngine* self) {
  const Host& host = TheHost();
  self->session->setShiftTogglesMode(host.config.shiftTogglesMode);
  self->session->setHorizontalCandidates(host.config.engine.horizontalCandidatePanel);
}

gboolean ProcessKeyEvent(IBusEngine* engine, guint keyval, guint /*keycode*/, guint modifiers) {
  ChiaKeyIBusEngine* self = Self(engine);
  const bool handled = self->session->processKey(keyval, modifiers);
  const bool modeChanged = self->session->takeModeChanged();
  if (modeChanged) {
    TheHost().chinese = self->session->chineseMode();
    UpdateProperties(self, true);
  }
  if (handled || modeChanged) Refresh(self);
  return handled;
}

void FocusIn(IBusEngine* engine) {
  ChiaKeyIBusEngine* self = Self(engine);
  ReloadConfigIfChanged();
  ApplySessionSettings(self);
  self->session->setChineseMode(TheHost().chinese);
  UpdateProperties(self, false);
  ibus_engine_register_properties(engine, self->properties);
  Refresh(self);
}

void FocusOut(IBusEngine* engine) {
  // the client commits the preedit itself (IBUS_ENGINE_PREEDIT_COMMIT)
  ChiaKeyIBusEngine* self = Self(engine);
  self->session->reset();
  ibus_engine_hide_lookup_table(engine);
  ibus_engine_hide_auxiliary_text(engine);
  SaveLearning();
}

void Reset(IBusEngine* engine) {
  ChiaKeyIBusEngine* self = Self(engine);
  self->session->reset();
  ibus_engine_hide_preedit_text(engine);
  ibus_engine_hide_lookup_table(engine);
  ibus_engine_hide_auxiliary_text(engine);
}

void Disable(IBusEngine* engine) {
  Reset(engine);
  SaveLearning();
}

void SendKey(IBusEngine* engine, int keyCode) {
  ChiaKeyIBusEngine* self = Self(engine);
  if (self->session->sendKeyCode(keyCode)) Refresh(self);
}

void PageUp(IBusEngine* engine) { SendKey(engine, 11); }
void PageDown(IBusEngine* engine) { SendKey(engine, 12); }
void CursorUp(IBusEngine* engine) { SendKey(engine, 30); }
void CursorDown(IBusEngine* engine) { SendKey(engine, 31); }

void CandidateClicked(IBusEngine* engine, guint index, guint /*button*/, guint /*state*/) {
  ChiaKeyIBusEngine* self = Self(engine);
  if (self->session->selectCandidateOnPage(index)) Refresh(self);
}

void PropertyActivate(IBusEngine* engine, const gchar* name, guint state) {
  ChiaKeyIBusEngine* self = Self(engine);
  Host& host = TheHost();
  const std::string property = name ? name : "";
  if (property == "InputMode") {
    self->session->setChineseMode(!self->session->chineseMode());
    host.chinese = self->session->chineseMode();
    Refresh(self);
  } else if (property == "LearningPaused") {
    host.config.engine.learningPaused = state == PROP_STATE_CHECKED;
    SaveConfig();
  } else if (property == "AssociatedPhrases") {
    host.config.associatedPhrases = state == PROP_STATE_CHECKED;
    SaveConfig();
  } else if (property == "Setup") {
    HostConfig::Load();  // writes the commented defaults if there is no file
    gchar* quoted = g_shell_quote(HostConfig::Path().c_str());
    gchar* command = g_strconcat("xdg-open ", quoted, nullptr);
    g_spawn_command_line_async(command, nullptr);
    g_free(command);
    g_free(quoted);
  }
  UpdateProperties(self, true);
}

IBusProperty* NewProperty(const char* key, IBusPropType type, const char* label, const char* tooltip) {
  return ibus_property_new(key, type, Text(label), nullptr, Text(tooltip), TRUE, TRUE,
                           PROP_STATE_UNCHECKED, nullptr);
}

void Destroy(IBusObject* object) {
  ChiaKeyIBusEngine* self = reinterpret_cast<ChiaKeyIBusEngine*>(object);
  SaveLearning();
  delete self->session;
  self->session = nullptr;
  g_clear_object(&self->table);
  g_clear_object(&self->properties);
  IBUS_OBJECT_CLASS(chiakey_ibus_engine_parent_class)->destroy(object);
}

}  // namespace

static void chiakey_ibus_engine_class_init(ChiaKeyIBusEngineClass* klass) {
  IBUS_OBJECT_CLASS(klass)->destroy = Destroy;
  IBusEngineClass* engine = IBUS_ENGINE_CLASS(klass);
  engine->process_key_event = ProcessKeyEvent;
  engine->focus_in = FocusIn;
  engine->focus_out = FocusOut;
  engine->reset = Reset;
  engine->disable = Disable;
  engine->page_up = PageUp;
  engine->page_down = PageDown;
  engine->cursor_up = CursorUp;
  engine->cursor_down = CursorDown;
  engine->candidate_clicked = CandidateClicked;
  engine->property_activate = PropertyActivate;
}

static void chiakey_ibus_engine_init(ChiaKeyIBusEngine* self) {
  StartHost();
  Host& host = TheHost();
  std::unique_ptr<ChiaKey::Engine> engine;
  if (host.runtime) {
    std::string error;
    engine = host.runtime->createEngine(&error);
    if (!engine) g_warning("ChiaKey: %s", error.c_str());
  }
  self->session = new Session(std::move(engine));
  self->session->setChineseMode(host.chinese);
  ApplySessionSettings(self);

  self->table = ibus_lookup_table_new(10, 0, TRUE, FALSE);
  g_object_ref_sink(self->table);

  self->properties = ibus_prop_list_new();
  g_object_ref_sink(self->properties);
  self->modeProperty = NewProperty("InputMode", PROP_TYPE_NORMAL, "中文", "切換中英（Shift）");
  self->learningProperty = NewProperty("LearningPaused", PROP_TYPE_TOGGLE, "暫停學習",
                                       "選字不再影響之後的排序");
  self->associatedProperty = NewProperty("AssociatedPhrases", PROP_TYPE_TOGGLE, "聯想詞",
                                         "送出文字後建議接下來的詞");
  ibus_prop_list_append(self->properties, self->modeProperty);
  ibus_prop_list_append(self->properties, self->learningProperty);
  ibus_prop_list_append(self->properties, self->associatedProperty);
  ibus_prop_list_append(self->properties,
                        NewProperty("Setup", PROP_TYPE_NORMAL, "設定檔…", "開啟 chiakey.conf"));
  UpdateProperties(self, false);
}

void chiakey_ibus_engine_save_learning() { SaveLearning(); }
