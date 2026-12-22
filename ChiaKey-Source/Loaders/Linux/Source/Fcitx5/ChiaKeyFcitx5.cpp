//
// ChiaKeyFcitx5.cpp
//

#include "ChiaKeyFcitx5.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/i18n.h>
#include <fcitx-utils/textformatflags.h>
#include <fcitx/candidatelist.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/statusarea.h>
#include <fcitx/text.h>
#include <fcitx/userinterfacemanager.h>

#include "Host.h"
#include "KeyMapping.h"
#include "OVBase.h"
#include "OVKey.h"

namespace ChiaKeyLinux {

namespace {

using fcitx::CapabilityFlag;
using fcitx::InputContext;
using fcitx::KeyState;
using fcitx::Text;
using fcitx::TextFormatFlag;

// Fcitx's key state in the X/IBus bits Session reads: Super is Mod4 (1 << 6)
// or GTK's virtual Super; releases are a flag of the event, not a state bit.
uint32_t SessionState(const fcitx::KeyEvent& event) {
  const auto states = event.rawKey().states();
  uint32_t state = static_cast<uint32_t>(states) &
                   (kShiftMask | kLockMask | kControlMask | kMod1Mask | kMod2Mask | kMetaMask);
  if (states.testAny(fcitx::KeyStates{KeyState::Super, KeyState::Super2})) state |= kSuperMask;
  if (event.isRelease()) state |= kReleaseMask;
  return state;
}

// Byte offset of a code point offset: Fcitx's Text cursor counts bytes.
int ByteOffset(const std::string& utf8, unsigned codePoints) {
  return static_cast<int>(SubstringByCodePoints(utf8, 0, codePoints).size());
}

// The preedit with the candidate list's segment highlighted, the caret after
// the reading.
Text PreeditText(const Display& display) {
  Text text;
  const std::string& preedit = display.preedit;
  const unsigned length = CodePointCount(preedit);
  const unsigned start = display.highlightLength > 0 ? display.highlightStart : length;
  const unsigned end = display.highlightLength > 0 ? start + display.highlightLength : length;
  text.append(SubstringByCodePoints(preedit, 0, start), TextFormatFlag::Underline);
  if (end > start) {
    text.append(SubstringByCodePoints(preedit, start, end - start),
                fcitx::TextFormatFlags{TextFormatFlag::Underline, TextFormatFlag::HighLight});
  }
  if (length > end) text.append(SubstringByCodePoints(preedit, end, length - end), TextFormatFlag::Underline);
  text.setCursor(ByteOffset(preedit, display.preeditCursor));
  return text;
}

// One candidate: selecting it picks its index within the page.
class Candidate : public fcitx::CandidateWord {
 public:
  Candidate(Fcitx5Engine* engine, std::string text, unsigned indexInPage)
      : fcitx::CandidateWord(Text(std::move(text))), engine_(engine), index_(indexInPage) {}

  void select(InputContext* inputContext) const override {
    // the refresh replaces the list that owns this word: touch nothing after
    Fcitx5Engine* engine = engine_;
    if (engine->session(inputContext).selectCandidateOnPage(index_)) engine->refresh(inputContext);
  }

 private:
  Fcitx5Engine* engine_;
  unsigned index_;
};

// The page of the engine's candidate list that holds the highlighted one.
// The engine keeps the list and the page; the panel's page buttons and
// cursor moves send it the same keys the keyboard would.
class CandidatePage : public fcitx::CandidateList,
                      public fcitx::PageableCandidateList,
                      public fcitx::CursorMovableCandidateList {
 public:
  CandidatePage(Fcitx5Engine* engine, InputContext* inputContext, const Display& display,
                const std::string& selectionKeys)
      : engine_(engine), inputContext_(inputContext) {
    setPageable(this);
    setCursorMovable(this);
    const unsigned perPage = display.candidatesPerPage ? display.candidatesPerPage : 1;
    const unsigned total = static_cast<unsigned>(display.candidates.size());
    const unsigned page = display.highlightedCandidate / perPage;
    const unsigned first = page * perPage;
    for (unsigned i = first; i < total && i < first + perPage; ++i) {
      const unsigned inPage = i - first;
      words_.push_back(std::make_unique<Candidate>(engine, display.candidates[i], inPage));
      // labels are the selection keys the engine reads
      std::string label = inPage < selectionKeys.size() ? std::string(1, selectionKeys[inPage]) : "";
      labels_.emplace_back(label.empty() ? label : label + ".");
    }
    cursor_ = static_cast<int>(display.highlightedCandidate - first);
    hasPrev_ = page > 0;
    hasNext_ = first + perPage < total;
    totalPages_ = static_cast<int>((total + perPage - 1) / perPage);
    page_ = static_cast<int>(page);
    layout_ = display.horizontal ? fcitx::CandidateLayoutHint::Horizontal
                                 : fcitx::CandidateLayoutHint::Vertical;
  }

  const Text& label(int index) const override { return labels_.at(index); }
  const fcitx::CandidateWord& candidate(int index) const override { return *words_.at(index); }
  int size() const override { return static_cast<int>(words_.size()); }
  int cursorIndex() const override { return cursor_; }
  fcitx::CandidateLayoutHint layoutHint() const override { return layout_; }

  bool hasPrev() const override { return hasPrev_; }
  bool hasNext() const override { return hasNext_; }
  void prev() override { send(OpenVanilla::OVKeyCode::PageUp); }
  void next() override { send(OpenVanilla::OVKeyCode::PageDown); }
  bool usedNextBefore() const override { return true; }
  int totalPages() const override { return totalPages_; }
  int currentPage() const override { return page_; }

  void prevCandidate() override { send(OpenVanilla::OVKeyCode::Up); }
  void nextCandidate() override { send(OpenVanilla::OVKeyCode::Down); }

 private:
  // the refresh replaces this list: touch nothing after
  void send(int keyCode) {
    Fcitx5Engine* engine = engine_;
    InputContext* inputContext = inputContext_;
    if (engine->session(inputContext).sendKeyCode(keyCode)) engine->refresh(inputContext);
  }

  Fcitx5Engine* engine_;
  InputContext* inputContext_;
  std::vector<std::unique_ptr<Candidate>> words_;
  std::vector<Text> labels_;
  int cursor_ = 0;
  bool hasPrev_ = false;
  bool hasNext_ = false;
  int totalPages_ = 1;
  int page_ = 0;
  fcitx::CandidateLayoutHint layout_ = fcitx::CandidateLayoutHint::Vertical;
};

}  // namespace

// --- the input context's state ---------------------------------------------

Fcitx5State::Fcitx5State() : session_(Host::Get().newSession()) {}

// --- the engine --------------------------------------------------------------

Fcitx5Engine::Fcitx5Engine(fcitx::Instance* instance)
    : instance_(instance), factory_([](InputContext&) { return new Fcitx5State; }) {
  instance_->inputContextManager().registerProperty("chiakeyState", &factory_);

  auto& ui = instance_->userInterfaceManager();
  modeAction_.setShortText("中文");
  modeAction_.setLongText("切換中英（Shift）");
  modeAction_.connect<fcitx::SimpleAction::Activated>([this](InputContext* inputContext) {
    switchMode(inputContext, !session(inputContext).chineseMode());
  });
  ui.registerAction("chiakey-mode", &modeAction_);

  learningAction_.setShortText("暫停學習");
  learningAction_.setLongText("選字不再影響之後的排序");
  learningAction_.setCheckable(true);
  learningAction_.connect<fcitx::SimpleAction::Activated>([this](InputContext* inputContext) {
    Host& host = Host::Get();
    host.config().engine.learningPaused = !host.config().engine.learningPaused;
    host.saveConfig();
    updateActions(inputContext);
  });
  ui.registerAction("chiakey-learning-paused", &learningAction_);

  associatedAction_.setShortText("聯想詞");
  associatedAction_.setLongText("送出文字後建議接下來的詞");
  associatedAction_.setCheckable(true);
  associatedAction_.connect<fcitx::SimpleAction::Activated>([this](InputContext* inputContext) {
    Host& host = Host::Get();
    host.config().associatedPhrases = !host.config().associatedPhrases;
    host.saveConfig();
    updateActions(inputContext);
  });
  ui.registerAction("chiakey-associated-phrases", &associatedAction_);

  setupAction_.setShortText("設定檔…");
  setupAction_.setLongText("開啟 chiakey.conf");
  setupAction_.connect<fcitx::SimpleAction::Activated>(
      [](InputContext*) { Host::openConfigFile(); });
  ui.registerAction("chiakey-setup", &setupAction_);
}

Fcitx5Engine::~Fcitx5Engine() {
  if (Host* host = Host::Running()) host->saveLearning();
}

Session& Fcitx5Engine::session(InputContext* inputContext) {
  return inputContext->propertyFor(&factory_)->session();
}

void Fcitx5Engine::updateActions(InputContext* inputContext) {
  const Host& host = Host::Get();
  const bool chinese = session(inputContext).chineseMode();
  modeAction_.setShortText(chinese ? "中文" : "English");
  learningAction_.setChecked(host.config().engine.learningPaused);
  associatedAction_.setChecked(host.config().associatedPhrases);
  modeAction_.update(inputContext);
  learningAction_.update(inputContext);
  associatedAction_.update(inputContext);
  // the sub mode label (中/英) beside the input method's icon
  inputContext->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
}

void Fcitx5Engine::switchMode(InputContext* inputContext, bool chinese) {
  session(inputContext).setChineseMode(chinese);
  Host::Get().setChinese(chinese);
  refresh(inputContext);
  updateActions(inputContext);
}

void Fcitx5Engine::followPasswordField(InputContext* inputContext) {
  Session& current = session(inputContext);
  const bool password = inputContext->capabilityFlags().test(CapabilityFlag::Password);
  if (password == current.passwordField()) return;
  current.setPasswordField(password);
  // entering one commits what was being composed
  refresh(inputContext);
}

void Fcitx5Engine::keyEvent(const fcitx::InputMethodEntry&, fcitx::KeyEvent& keyEvent) {
  InputContext* inputContext = keyEvent.inputContext();
  followPasswordField(inputContext);
  Session& current = session(inputContext);
  const bool handled =
      current.processKey(static_cast<uint32_t>(keyEvent.rawKey().sym()), SessionState(keyEvent));
  const bool modeChanged = current.takeModeChanged();
  if (modeChanged) Host::Get().setChinese(current.chineseMode());
  if (handled || modeChanged) refresh(inputContext);
  if (modeChanged) updateActions(inputContext);
  if (handled) keyEvent.filterAndAccept();
}

void Fcitx5Engine::activate(const fcitx::InputMethodEntry&, fcitx::InputContextEvent& event) {
  InputContext* inputContext = event.inputContext();
  Host& host = Host::Get();
  // pick up an edited chiakey.conf and the mode another field switched to
  host.reloadConfigIfChanged();
  Session& current = session(inputContext);
  host.applySessionSettings(current);
  current.setChineseMode(host.chinese());
  auto& status = inputContext->statusArea();
  status.addAction(fcitx::StatusGroup::InputMethod, &modeAction_);
  status.addAction(fcitx::StatusGroup::InputMethod, &learningAction_);
  status.addAction(fcitx::StatusGroup::InputMethod, &associatedAction_);
  status.addAction(fcitx::StatusGroup::InputMethod, &setupAction_);
  followPasswordField(inputContext);
  updateActions(inputContext);
  refresh(inputContext);
}

// Another input method was chosen: what was being composed is committed, not lost.
void Fcitx5Engine::deactivate(const fcitx::InputMethodEntry&, fcitx::InputContextEvent& event) {
  InputContext* inputContext = event.inputContext();
  Session& current = session(inputContext);
  if (current.composing()) {
    current.commitComposition();
    const Display display = current.display();
    if (!display.commit.empty()) inputContext->commitString(display.commit);
  }
  current.reset();
  inputContext->inputPanel().reset();
  inputContext->updatePreedit();
  inputContext->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
  Host::Get().saveLearning();
}

// Focus left the field, or the app asked to start over (the caret was moved
// with the mouse). On focus out a client that commits the preedit itself
// (ClientUnfocusCommit) gets it dropped here, as IBus clients do; any other
// gets it committed so the text is not lost.
void Fcitx5Engine::reset(const fcitx::InputMethodEntry&, fcitx::InputContextEvent& event) {
  InputContext* inputContext = event.inputContext();
  Session& current = session(inputContext);
  if (event.type() == fcitx::EventType::InputContextFocusOut &&
      !inputContext->capabilityFlags().test(CapabilityFlag::ClientUnfocusCommit) &&
      current.composing()) {
    current.commitComposition();
    const Display display = current.display();
    if (!display.commit.empty()) inputContext->commitString(display.commit);
  }
  current.reset();
  inputContext->inputPanel().reset();
  inputContext->updatePreedit();
  inputContext->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
  if (event.type() == fcitx::EventType::InputContextFocusOut) Host::Get().saveLearning();
}

std::string Fcitx5Engine::subModeLabelImpl(const fcitx::InputMethodEntry&, InputContext& inputContext) {
  return session(&inputContext).chineseMode() ? "中" : "英";
}

std::string Fcitx5Engine::subMode(const fcitx::InputMethodEntry&, InputContext& inputContext) {
  return session(&inputContext).chineseMode() ? "中文" : "English";
}

void Fcitx5Engine::refresh(InputContext* inputContext) {
  Session& current = session(inputContext);
  const Display display = current.display();
  auto& panel = inputContext->inputPanel();

  if (!display.commit.empty()) inputContext->commitString(display.commit);

  panel.reset();
  if (!display.preedit.empty()) {
    // in the app when it draws a preedit, else in Fcitx's own window
    if (inputContext->capabilityFlags().test(CapabilityFlag::Preedit)) {
      panel.setClientPreedit(PreeditText(display));
    } else {
      panel.setPreedit(PreeditText(display));
    }
  }
  if (display.candidatesVisible && !display.candidates.empty()) {
    panel.setCandidateList(std::make_unique<CandidatePage>(
        this, inputContext, display, Host::Get().config().engine.candidateSelectionKeys));
  }
  const std::string auxiliary = Host::Get().auxiliaryText(current, display.auxiliary);
  if (!auxiliary.empty()) panel.setAuxUp(Text(auxiliary));

  inputContext->updatePreedit();
  inputContext->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

fcitx::AddonInstance* Fcitx5EngineFactory::create(fcitx::AddonManager* manager) {
  return new Fcitx5Engine(manager->instance());
}

}  // namespace ChiaKeyLinux

FCITX_ADDON_FACTORY(ChiaKeyLinux::Fcitx5EngineFactory);
