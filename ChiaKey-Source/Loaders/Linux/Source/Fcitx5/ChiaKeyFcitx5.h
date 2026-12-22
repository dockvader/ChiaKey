//
// ChiaKeyFcitx5.h
//
// The Fcitx 5 input method addon. Like the IBus engine it is glue only: Fcitx
// key events go to a Session (Common/Session.h), one per input context, and
// the Session's Display becomes committed text, preedit, the candidate list
// and the auxiliary text. The runtime and settings are the Host's
// (Common/Host.h), shared with nothing else in the Fcitx process.
//

#ifndef CHIAKEY_LINUX_FCITX5_H_
#define CHIAKEY_LINUX_FCITX5_H_

#include <memory>

#include <fcitx/action.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>

#include "Session.h"

namespace ChiaKeyLinux {

// One input context's Session, kept as an input context property.
class Fcitx5State : public fcitx::InputContextProperty {
 public:
  Fcitx5State();
  Session& session() { return *session_; }

 private:
  std::unique_ptr<Session> session_;
};

class Fcitx5Engine : public fcitx::InputMethodEngineV2 {
 public:
  explicit Fcitx5Engine(fcitx::Instance* instance);
  ~Fcitx5Engine() override;

  void keyEvent(const fcitx::InputMethodEntry& entry, fcitx::KeyEvent& keyEvent) override;
  void activate(const fcitx::InputMethodEntry& entry, fcitx::InputContextEvent& event) override;
  void deactivate(const fcitx::InputMethodEntry& entry, fcitx::InputContextEvent& event) override;
  void reset(const fcitx::InputMethodEntry& entry, fcitx::InputContextEvent& event) override;
  // "中" or "英", shown beside or in place of the input method's icon
  std::string subModeLabelImpl(const fcitx::InputMethodEntry& entry,
                           fcitx::InputContext& inputContext) override;
  std::string subMode(const fcitx::InputMethodEntry& entry,
                      fcitx::InputContext& inputContext) override;

  // Shows what the input context's Session asks for (Display): commits, then
  // the preedit, the candidate list and the auxiliary text. Used by the
  // candidate list too, after a click or a page button.
  void refresh(fcitx::InputContext* inputContext);
  Session& session(fcitx::InputContext* inputContext);

 private:
  // the menu items' text and check marks, for the input context's panel
  void updateActions(fcitx::InputContext* inputContext);
  // a password field (capability flag) gets every key untouched
  void followPasswordField(fcitx::InputContext* inputContext);
  void switchMode(fcitx::InputContext* inputContext, bool chinese);

  fcitx::Instance* instance_;
  fcitx::FactoryFor<Fcitx5State> factory_;
  // the input method's menu in the panel (status area)
  fcitx::SimpleAction modeAction_;
  fcitx::SimpleAction learningAction_;
  fcitx::SimpleAction associatedAction_;
  fcitx::SimpleAction setupAction_;
};

class Fcitx5EngineFactory : public fcitx::AddonFactory {
 public:
  fcitx::AddonInstance* create(fcitx::AddonManager* manager) override;
};

}  // namespace ChiaKeyLinux

#endif  // CHIAKEY_LINUX_FCITX5_H_
