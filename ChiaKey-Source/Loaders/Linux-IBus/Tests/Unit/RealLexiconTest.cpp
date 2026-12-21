// Against a release lexicon, when CHIAKEY_TEST_LEXICON_DB names its lexicon.db
// (CI sets it); skipped otherwise.
#include <stdlib.h>

#include <gtest/gtest.h>

#include "OVBase.h"
#include "OVKey.h"
#include "TestSupport.h"

using namespace ChiaKeyLinux;
using namespace ChiaKeyLinux::Testing;

namespace {

std::unique_ptr<Session> RealSession(std::shared_ptr<ChiaKey::Runtime>* keep) {
  const char* lexicon = getenv("CHIAKEY_TEST_LEXICON_DB");
  if (!lexicon || !*lexicon) return nullptr;
  ChiaKey::RuntimePaths paths;
  paths.lexiconDatabasePath = lexicon;
  paths.writablePath = TempDirectory("chiakey-real");
  ChiaKey::EngineConfig config;
  config.candidateSelectionKeys = "1234567890";
  std::string error;
  *keep = ChiaKey::Runtime::Create(paths, config, &error);
  EXPECT_NE(*keep, nullptr) << error;
  return *keep ? std::make_unique<Session>((*keep)->createEngine(&error)) : nullptr;
}

}  // namespace

TEST(RealLexicon, ComposesAndCommitsCommonPhrases) {
  std::shared_ptr<ChiaKey::Runtime> runtime;
  auto session = RealSession(&runtime);
  if (!session) GTEST_SKIP() << "CHIAKEY_TEST_LEXICON_DB is not set";
  Type(*session, "su3cl3");
  EXPECT_EQ(session->display().preedit, "你好");
  session->processKey(Keysym::Return, 0);
  EXPECT_EQ(session->display().commit, "你好");

  Type(*session, "5j/ eji6");  // ㄓㄨㄥ（空白鍵是一聲）ㄍㄨㄛˊ
  EXPECT_EQ(session->display().preedit, "中國");
}

TEST(RealLexicon, ListsManyCandidatesOverSeveralPages) {
  std::shared_ptr<ChiaKey::Runtime> runtime;
  auto session = RealSession(&runtime);
  if (!session) GTEST_SKIP() << "CHIAKEY_TEST_LEXICON_DB is not set";
  Type(*session, "2k7");  // ㄉㄜ˙
  session->processKey(' ', 0);
  const Display d = session->display();
  ASSERT_TRUE(d.candidatesVisible);
  EXPECT_EQ(d.candidates.front(), "的");
  EXPECT_GT(d.candidates.size(), d.candidatesPerPage) << "more than one page";

  // the panel's next-page button, then a pick from that page
  EXPECT_TRUE(session->sendKeyCode(OpenVanilla::OVKeyCode::PageDown));
  EXPECT_TRUE(session->selectCandidateOnPage(0));
  const std::string picked = session->display().preedit;
  EXPECT_EQ(picked, d.candidates[d.candidatesPerPage]) << "the first of the second page";
}
