// Session: the key and display logic of the Linux hosts, driven with X keysyms
// on the fixture lexicon (FixtureLexicon.h). Each test gets a new engine on a
// shared runtime with learning paused, so no test's picks affect another.
#include <sqlite3.h>

#include <algorithm>

#include <gtest/gtest.h>

#include "OVBase.h"
#include "OVKey.h"
#include "TestSupport.h"

using namespace ChiaKeyLinux;
using namespace ChiaKeyLinux::Testing;

namespace {

class SessionTest : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    // learning paused so no test's picks change what another composes
    runtime_ = FixtureRuntime(/*learningPaused=*/true);
  }
  static void TearDownTestSuite() { runtime_.reset(); }

  void SetUp() override {
    ASSERT_NE(runtime_, nullptr);
    std::string error;
    session_ = std::make_unique<Session>(runtime_->createEngine(&error));
    ASSERT_TRUE(session_->hasEngine()) << error;
  }

  Session& session() { return *session_; }
  bool Key(uint32_t keyval, uint32_t state = 0) { return session_->processKey(keyval, state); }

  static std::shared_ptr<ChiaKey::Runtime> runtime_;
  std::unique_ptr<Session> session_;
};

std::shared_ptr<ChiaKey::Runtime> SessionTest::runtime_;

}  // namespace

// --- composing -------------------------------------------------------------------

TEST_F(SessionTest, ReadingShowsInThePreedit) {
  Type(session(), "su");
  const Display d = session().display();
  EXPECT_EQ(d.preedit, "ㄋㄧ");
  EXPECT_EQ(d.preeditCursor, 2u);
  EXPECT_EQ(d.readingStart, 0u);
  EXPECT_EQ(d.readingLength, 2u);
  EXPECT_TRUE(d.commit.empty());
}

TEST_F(SessionTest, ComposesAPhrase) {
  Type(session(), "su3cl3");
  const Display d = session().display();
  EXPECT_EQ(d.preedit, "你好");
  EXPECT_EQ(d.preeditCursor, 2u);
  EXPECT_EQ(d.readingLength, 0u);
  EXPECT_TRUE(session().composing());
}

TEST_F(SessionTest, TheReadingSitsAtTheCursor) {
  Type(session(), "su3cl3");
  EXPECT_TRUE(Key(Keysym::Left));
  Type(session(), "e");
  const Display d = session().display();
  EXPECT_EQ(d.preedit, "你ㄍ好");
  EXPECT_EQ(d.readingStart, 1u);
  EXPECT_EQ(d.preeditCursor, 2u);
}

TEST_F(SessionTest, BackspaceRemovesTheReadingThenTheSyllable) {
  Type(session(), "su3c");
  EXPECT_TRUE(Key(Keysym::BackSpace));
  EXPECT_EQ(session().display().preedit, "你");
  EXPECT_TRUE(Key(Keysym::BackSpace));
  EXPECT_EQ(session().display().preedit, "");
  EXPECT_FALSE(session().composing());
}

TEST_F(SessionTest, ReturnCommits) {
  Type(session(), "su3cl3");
  EXPECT_TRUE(Key(Keysym::Return));
  const Display d = session().display();
  EXPECT_EQ(d.commit, "你好");
  EXPECT_TRUE(d.preedit.empty());
  EXPECT_FALSE(session().composing());
  // a commit is reported once
  EXPECT_TRUE(session().display().commit.empty());
}

TEST_F(SessionTest, KeypadEnterCommitsLikeReturn) {
  Type(session(), "su3");
  EXPECT_TRUE(Key(Keysym::KP_Enter));
  EXPECT_EQ(session().display().commit, "你");
}

// --- what goes to the app ------------------------------------------------------------

TEST_F(SessionTest, EditingKeysGoToTheAppWithNothingComposed) {
  EXPECT_FALSE(Key(Keysym::Return));
  EXPECT_FALSE(Key(Keysym::BackSpace));
  EXPECT_FALSE(Key(Keysym::Delete));
  EXPECT_FALSE(Key(Keysym::Left));
  EXPECT_FALSE(Key(Keysym::Down));
  EXPECT_FALSE(Key(Keysym::Escape));
  EXPECT_FALSE(Key(Keysym::Tab));
  EXPECT_FALSE(Key(' '));
}

TEST_F(SessionTest, ShortcutsGoToTheAppWithNothingComposed) {
  EXPECT_FALSE(Key('c', kControlMask));
  EXPECT_FALSE(Key('v', kControlMask));
  EXPECT_FALSE(Key('f', kMod1Mask));
  EXPECT_FALSE(Key('s', kSuperMask));
  EXPECT_FALSE(session().composing());
}

TEST_F(SessionTest, KeypadKeysGoToTheAppWithNothingComposed) {
  EXPECT_FALSE(Key(Keysym::KP_0 + 1));
  EXPECT_FALSE(Key(Keysym::KP_Add));
  EXPECT_FALSE(session().composing());
}

TEST_F(SessionTest, KeyReleasesGoToTheApp) {
  EXPECT_FALSE(Key('s', kReleaseMask));
  Type(session(), "su");
  EXPECT_FALSE(Key('3', kReleaseMask));
  EXPECT_EQ(session().display().preedit, "ㄋㄧ");
}

TEST_F(SessionTest, NonAsciiKeysymsGoToTheApp) {
  EXPECT_FALSE(Key(0x00e9));     // é
  EXPECT_FALSE(Key(0x1000300));  // a Unicode keysym
}

// --- candidates ---------------------------------------------------------------------

TEST_F(SessionTest, SpaceOpensTheCandidates) {
  Type(session(), "su3");
  EXPECT_TRUE(Key(' '));
  const Display d = session().display();
  ASSERT_TRUE(d.candidatesVisible);
  EXPECT_EQ(d.candidatesPerPage, 10u);  // one per selection key
  ASSERT_FALSE(d.candidates.empty());
  EXPECT_EQ(d.candidates.front(), "你");
  EXPECT_EQ(d.highlightedCandidate, 0u);
}

TEST_F(SessionTest, DownOpensTheCandidatesToo) {
  Type(session(), "su3");
  EXPECT_TRUE(Key(Keysym::Down));
  EXPECT_TRUE(session().display().candidatesVisible);
}

TEST_F(SessionTest, PickingFromThePageComposesThePick) {
  Type(session(), "su3");
  Key(' ');
  const Display d = session().display();
  const auto found = std::find(d.candidates.begin(), d.candidates.end(), "𠇍");
  ASSERT_NE(found, d.candidates.end()) << "the character outside the BMP is listed";
  EXPECT_TRUE(session().selectCandidateOnPage(static_cast<unsigned>(found - d.candidates.begin())));
  const Display after = session().display();
  EXPECT_EQ(after.preedit, "𠇍");
  EXPECT_FALSE(after.candidatesVisible);
}

TEST_F(SessionTest, ASelectionKeyPicks) {
  Type(session(), "su3");
  Key(' ');
  EXPECT_TRUE(Key('2'));
  const Display d = session().display();
  EXPECT_FALSE(d.candidatesVisible);
  EXPECT_EQ(d.preedit, "妳");
}

TEST_F(SessionTest, PickingOutsideTheListFails) {
  EXPECT_FALSE(session().selectCandidateOnPage(0)) << "no list open";
  Type(session(), "su3");
  Key(' ');
  EXPECT_FALSE(session().selectCandidateOnPage(9)) << "past the last candidate";
  EXPECT_TRUE(session().display().candidatesVisible);
}

TEST_F(SessionTest, EscClosesTheCandidatesAndKeepsTheComposition) {
  Type(session(), "su3");
  Key(' ');
  EXPECT_TRUE(Key(Keysym::Escape));
  const Display d = session().display();
  EXPECT_FALSE(d.candidatesVisible);
  EXPECT_EQ(d.preedit, "你");
}

TEST_F(SessionTest, PanelButtonsDoNothingWithNothingComposed) {
  EXPECT_FALSE(session().sendKeyCode(OpenVanilla::OVKeyCode::PageDown));
  EXPECT_FALSE(session().sendKeyCode(OpenVanilla::OVKeyCode::Down));
}

TEST_F(SessionTest, CandidatesFollowTheOrientationSetting) {
  session().setHorizontalCandidates(true);
  Type(session(), "su3");
  Key(' ');
  EXPECT_TRUE(session().display().horizontal);
  session().setHorizontalCandidates(false);
  EXPECT_FALSE(session().display().horizontal);
}

// --- Chinese and English -------------------------------------------------------------

TEST_F(SessionTest, ALoneShiftSwitchesToEnglishAndBack) {
  EXPECT_FALSE(Key(Keysym::Shift_L)) << "the app sees the press";
  EXPECT_FALSE(Key(Keysym::Shift_L, kShiftMask | kReleaseMask)) << "and the release";
  EXPECT_FALSE(session().chineseMode());
  EXPECT_TRUE(session().takeModeChanged());
  EXPECT_FALSE(session().takeModeChanged()) << "reported once";

  TapShift(session());
  EXPECT_TRUE(session().chineseMode());
}

TEST_F(SessionTest, TheRightShiftSwitchesToo) {
  Key(Keysym::Shift_R);
  Key(Keysym::Shift_R, kShiftMask | kReleaseMask);
  EXPECT_FALSE(session().chineseMode());
}

TEST_F(SessionTest, ShiftUsedAsAModifierSwitchesNothing) {
  Key(Keysym::Shift_L);
  Key('S', kShiftMask);
  Key(Keysym::Shift_L, kShiftMask | kReleaseMask);
  EXPECT_TRUE(session().chineseMode());
  EXPECT_FALSE(session().takeModeChanged());
}

TEST_F(SessionTest, CtrlShiftSwitchesNothing) {
  Key(Keysym::Shift_L, kControlMask);
  Key(Keysym::Shift_L, kControlMask | kShiftMask | kReleaseMask);
  EXPECT_TRUE(session().chineseMode());
}

TEST_F(SessionTest, ShiftSwitchingCanBeTurnedOff) {
  session().setShiftTogglesMode(false);
  TapShift(session());
  EXPECT_TRUE(session().chineseMode());
  EXPECT_FALSE(session().takeModeChanged());
}

TEST_F(SessionTest, EnglishModePassesEveryKeyThrough) {
  session().setChineseMode(false);
  EXPECT_FALSE(Key('s'));
  EXPECT_FALSE(Key('3'));
  EXPECT_FALSE(Key(' '));
  EXPECT_FALSE(Key(Keysym::Return));
  EXPECT_FALSE(session().composing());
}

TEST_F(SessionTest, SwitchingModeCommitsTheComposition) {
  Type(session(), "su3cl3");
  TapShift(session());
  const Display d = session().display();
  EXPECT_FALSE(session().chineseMode());
  EXPECT_EQ(d.commit, "你好");
  EXPECT_TRUE(d.preedit.empty());
}

TEST_F(SessionTest, SwitchingModeWithTheCandidatesOpenCommitsTheComposition) {
  Type(session(), "su3");
  Key(' ');
  session().setChineseMode(false);
  const Display d = session().display();
  EXPECT_EQ(d.commit, "你");
  EXPECT_FALSE(d.candidatesVisible);
}

// --- password and PIN fields ------------------------------------------------------------

TEST_F(SessionTest, APasswordFieldGetsEveryKeyUntouched) {
  session().setPasswordField(true);
  EXPECT_FALSE(Key('s'));
  EXPECT_FALSE(Key('u'));
  EXPECT_FALSE(Key('3'));
  EXPECT_FALSE(Key(' '));
  EXPECT_FALSE(Key(Keysym::Return));
  EXPECT_FALSE(Key(Keysym::BackSpace));
  EXPECT_FALSE(session().composing()) << "nothing reached the engine";
  const Display d = session().display();
  EXPECT_TRUE(d.preedit.empty()) << "no Bopomofo on screen";
  EXPECT_TRUE(d.commit.empty());
}

TEST_F(SessionTest, EnteringAPasswordFieldCommitsTheComposition) {
  Type(session(), "su3cl3");
  session().setPasswordField(true);
  const Display d = session().display();
  EXPECT_EQ(d.commit, "你好");
  EXPECT_TRUE(d.preedit.empty());
}

TEST_F(SessionTest, EnteringAPasswordFieldClosesTheCandidates) {
  Type(session(), "su3");
  Key(' ');
  session().setPasswordField(true);
  const Display d = session().display();
  EXPECT_FALSE(d.candidatesVisible);
  EXPECT_EQ(d.commit, "你");
  EXPECT_FALSE(session().selectCandidateOnPage(0));
  EXPECT_FALSE(session().sendKeyCode(OpenVanilla::OVKeyCode::Down));
}

TEST_F(SessionTest, ShiftSwitchesNothingInAPasswordField) {
  session().setPasswordField(true);
  TapShift(session());
  EXPECT_TRUE(session().chineseMode());
  EXPECT_FALSE(session().takeModeChanged());
}

TEST_F(SessionTest, LeavingAPasswordFieldTypesChineseAgain) {
  session().setPasswordField(true);
  EXPECT_TRUE(session().passwordField());
  session().setPasswordField(false);
  EXPECT_FALSE(session().passwordField());
  Type(session(), "su3");
  EXPECT_EQ(session().display().preedit, "你");
}

// --- commit and reset ------------------------------------------------------------------

TEST_F(SessionTest, CommitCompositionLeavesNothingComposed) {
  Type(session(), "su3c");
  session().commitComposition();
  EXPECT_FALSE(session().composing());
  const Display d = session().display();
  EXPECT_TRUE(d.preedit.empty());
  EXPECT_EQ(d.commit.rfind("你", 0), 0u) << "starts with what was composed: " << d.commit;
}

TEST_F(SessionTest, ResetDropsEverything) {
  Type(session(), "su3c");
  session().reset();
  EXPECT_FALSE(session().composing());
  const Display d = session().display();
  EXPECT_TRUE(d.preedit.empty());
  EXPECT_TRUE(d.commit.empty());
}

// --- without an engine --------------------------------------------------------------------

TEST(SessionWithoutEngine, PassesEveryKeyThrough) {
  Session session(nullptr);
  EXPECT_FALSE(session.hasEngine());
  EXPECT_FALSE(session.processKey('s', 0));
  EXPECT_FALSE(session.processKey(Keysym::Return, 0));
  EXPECT_FALSE(session.composing());
  EXPECT_FALSE(session.selectCandidateOnPage(0));
  const Display d = session.display();
  EXPECT_TRUE(d.preedit.empty());
  EXPECT_TRUE(d.commit.empty());
}

TEST(SessionWithoutEngine, ALoneShiftDoesNotSwitch) {
  Session session(nullptr);
  TapShift(session);
  EXPECT_FALSE(session.takeModeChanged());
}

// --- learning --------------------------------------------------------------------------------
// Which pick wins next is the engine's ranking; what the host controls is
// whether a pick is learned at all (EngineConfig::learningPaused, set from
// the settings file and the panel's 暫停學習).

namespace {

// Picks 妳 for ㄋㄧˇ, commits it and saves; returns how many picks the
// learning database holds.
int LearnedPicksAfterAPick(bool learningPaused) {
  const std::string dir = TempDirectory("chiakey-learning");
  std::string error;
  if (!WriteFixtureLexicon(dir, &error)) {
    ADD_FAILURE() << error;
    return -1;
  }
  ChiaKey::RuntimePaths paths;
  paths.lexiconDatabasePath = dir + "/lexicon.db";
  paths.writablePath = dir;
  ChiaKey::EngineConfig config;
  config.candidateSelectionKeys = "1234567890";
  config.learningPaused = learningPaused;
  {
    auto runtime = ChiaKey::Runtime::Create(paths, config, &error);
    if (!runtime) {
      ADD_FAILURE() << error;
      return -1;
    }
    Session session(runtime->createEngine(nullptr));
    Type(session, "su3 2");  // ㄋㄧˇ, open the list, pick the second: 妳
    session.processKey(Keysym::Return, 0);
    EXPECT_EQ(session.display().commit, "妳");
    runtime->saveLearning();
  }
  sqlite3* db = nullptr;
  int count = -1;
  if (sqlite3_open_v2((dir + "/SmartMandarinUserData.db").c_str(), &db, SQLITE_OPEN_READONLY,
                      nullptr) == SQLITE_OK) {
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM user_candidate_override_cache", -1,
                           &statement, nullptr) == SQLITE_OK &&
        sqlite3_step(statement) == SQLITE_ROW) {
      count = sqlite3_column_int(statement, 0);
    } else {
      count = 0;  // no table: nothing was learned
    }
    sqlite3_finalize(statement);
  }
  sqlite3_close(db);
  return count;
}

}  // namespace

TEST(SessionLearning, APickIsSavedToTheLearningDatabase) {
  EXPECT_GE(LearnedPicksAfterAPick(/*learningPaused=*/false), 1);
}

TEST(SessionLearning, PausedLearningSavesNoPick) {
  EXPECT_EQ(LearnedPicksAfterAPick(/*learningPaused=*/true), 0);
}
