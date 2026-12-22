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
#include "OVBase.h"
#include "OVKey.h"
#include "Session.h"

namespace {

using ChiaKeyLinux::Display;
using ChiaKeyLinux::HostConfig;
using ChiaKeyLinux::Session;

// --- the process's runtime --------------------------------------------------

// State shared by every input context of the process.
struct Host {
  bool started = false;
  // null when the lexicon is missing or will not open; error says why
  std::shared_ptr<ChiaKey::Runtime> runtime;
  std::string error;
  HostConfig config;
  // chiakey.conf's mtime when config was read, to notice an edit
  std::time_t configTime = 0;
  // Chinese or English, shared by every input context like on macOS
  bool chinese = true;
};

// Function-local, so it is built on first use in the engine's init.
Host& TheHost() {
  static Host host;
  return host;
}

// The settings the engine keeps in its modules rather than in EngineConfig.
// Changing either rebuilds every engine context, so only on a real change.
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

// Opens the runtime on first use. Without a lexicon the host still runs:
// keys pass through and the auxiliary text says what is missing.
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

// Rereads chiakey.conf when it changed since it was read (checked on focus
// in), so an edit applies without restarting IBus.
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

// Writes the panel's toggles to chiakey.conf and applies them; the mtime is
// taken so the write does not count as an edit to reload.
void SaveConfig() {
  Host& host = TheHost();
  host.config.save();
  host.configTime = HostConfig::ModificationTime();
  if (host.runtime) {
    host.runtime->setConfig(host.config.engine);
    ApplyModuleSettings();
  }
}

// Writes learning a busy database put off; normally the engine saves as it goes.
void SaveLearning() {
  Host& host = TheHost();
  if (host.runtime && host.runtime->hasUnsavedLearning()) host.runtime->saveLearning();
}

}  // namespace

// --- the GObject ------------------------------------------------------------

struct _ChiaKeyIBusEngine {
  IBusEngine parent;
  Session* session;
  // reused for every update of the candidate list
  IBusLookupTable* table;
  // the panel menu; the three below are owned by it
  IBusPropList* properties;
  IBusProperty* modeProperty;        // 中/英; also the indicator's symbol (icon_prop_key)
  IBusProperty* learningProperty;    // 暫停學習 toggle
  IBusProperty* associatedProperty;  // 聯想詞 toggle
};

struct _ChiaKeyIBusEngineClass {
  IBusEngineClass parent;
};

G_DEFINE_TYPE(ChiaKeyIBusEngine, chiakey_ibus_engine, IBUS_TYPE_ENGINE)

namespace {

ChiaKeyIBusEngine* Self(IBusEngine* engine) {
  return reinterpret_cast<ChiaKeyIBusEngine*>(engine);
}

// A floating IBusText: the IBus call it is passed to takes it.
IBusText* Text(const std::string& string) { return ibus_text_new_from_string(string.c_str()); }

// Brings the panel menu in line with the mode and the settings; notify sends
// the changes to the panel (not needed right before registering the list).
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

// Shows what the engine's state asks for: commits, then the preedit, the
// candidate list and the auxiliary text.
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
    // IBUS_ENGINE_PREEDIT_COMMIT: when focus moves away, the client commits
    // the preedit as shown instead of dropping it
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
    // IBus pages the table itself and shows the page holding the cursor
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

// The settings the Session itself reads.
void ApplySessionSettings(ChiaKeyIBusEngine* self) {
  const Host& host = TheHost();
  self->session->setShiftTogglesMode(host.config.shiftTogglesMode);
  self->session->setHorizontalCandidates(host.config.engine.horizontalCandidatePanel);
}

// Every key press and release. Refreshes only when something may have
// changed, so passing keys through costs no D-Bus traffic.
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

// Sends the panel this engine's menu. Done on focus in, enable and reset, as
// ibus-chewing does, so a panel that missed one registration gets another.
void RegisterProperties(ChiaKeyIBusEngine* self) {
  UpdateProperties(self, false);
  ibus_engine_register_properties(IBUS_ENGINE(self), self->properties);
}

// An input field got focus: pick up edited settings and the mode another
// context switched to, and give the panel this engine's menu.
void FocusIn(IBusEngine* engine) {
  ChiaKeyIBusEngine* self = Self(engine);
  ReloadConfigIfChanged();
  ApplySessionSettings(self);
  self->session->setChineseMode(TheHost().chinese);
  RegisterProperties(self);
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

// The app asked to start over (e.g. the cursor was moved by the mouse).
void Reset(IBusEngine* engine) {
  ChiaKeyIBusEngine* self = Self(engine);
  self->session->reset();
  ibus_engine_hide_preedit_text(engine);
  ibus_engine_hide_lookup_table(engine);
  ibus_engine_hide_auxiliary_text(engine);
  RegisterProperties(self);
}

// This input method was chosen.
void Enable(IBusEngine* engine) { RegisterProperties(Self(engine)); }

// What the focused field takes (IBusInputPurpose); a password or PIN field
// gets every key untouched.
void SetContentType(IBusEngine* engine, guint purpose, guint /*hints*/) {
  ChiaKeyIBusEngine* self = Self(engine);
  self->session->setPasswordField(purpose == IBUS_INPUT_PURPOSE_PASSWORD ||
                                  purpose == IBUS_INPUT_PURPOSE_PIN);
  Refresh(self);
}

// Another input method was chosen.
void Disable(IBusEngine* engine) {
  Reset(engine);
  SaveLearning();
}

// The panel's page and cursor buttons and the mouse wheel over the list.
void SendKey(IBusEngine* engine, int keyCode) {
  ChiaKeyIBusEngine* self = Self(engine);
  if (self->session->sendKeyCode(keyCode)) Refresh(self);
}

void PageUp(IBusEngine* engine) { SendKey(engine, OpenVanilla::OVKeyCode::PageUp); }
void PageDown(IBusEngine* engine) { SendKey(engine, OpenVanilla::OVKeyCode::PageDown); }
void CursorUp(IBusEngine* engine) { SendKey(engine, OpenVanilla::OVKeyCode::Up); }
void CursorDown(IBusEngine* engine) { SendKey(engine, OpenVanilla::OVKeyCode::Down); }

// A candidate clicked in the panel; index is within the page shown.
void CandidateClicked(IBusEngine* engine, guint index, guint /*button*/, guint /*state*/) {
  ChiaKeyIBusEngine* self = Self(engine);
  if (self->session->selectCandidateOnPage(index)) Refresh(self);
}

// A panel menu item; for a toggle, state is its new state.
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

// A visible, enabled menu item, unchecked until UpdateProperties.
IBusProperty* NewProperty(const char* key, IBusPropType type, const char* label, const char* tooltip) {
  return ibus_property_new(key, type, Text(label), nullptr, Text(tooltip), TRUE, TRUE,
                           PROP_STATE_UNCHECKED, nullptr);
}

// IBusObject's destroy, not GObject's finalize: IBus calls it when the input
// context goes away.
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
  engine->enable = Enable;
  engine->disable = Disable;
  engine->set_content_type = SetContentType;
  engine->page_up = PageUp;
  engine->page_down = PageDown;
  engine->cursor_up = CursorUp;
  engine->cursor_down = CursorDown;
  engine->candidate_clicked = CandidateClicked;
  engine->property_activate = PropertyActivate;
}

// A new input context: its own Engine on the shared runtime.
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
