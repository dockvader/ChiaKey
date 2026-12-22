// HostConfig: ~/.config/chiakey/chiakey.conf and the data paths.
#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include "HostConfig.h"
#include "TestSupport.h"

using namespace ChiaKeyLinux;

namespace {

std::string g_home;

// GLib reads XDG_CONFIG_HOME and XDG_DATA_HOME once, at the first call that
// needs them, so they are set before any test runs.
class XdgEnvironment : public ::testing::Environment {
 public:
  void SetUp() override {
    g_home = Testing::TempDirectory("chiakey-config");
    ASSERT_FALSE(g_home.empty());
    g_setenv("XDG_CONFIG_HOME", (g_home + "/config").c_str(), TRUE);
    g_setenv("XDG_DATA_HOME", (g_home + "/data").c_str(), TRUE);
    g_unsetenv("CHIAKEY_LEXICON_DB");
    g_unsetenv("CHIAKEY_DATA_DIR");
  }
};

const ::testing::Environment* const kEnvironment =
    ::testing::AddGlobalTestEnvironment(new XdgEnvironment);

std::string Read(const std::string& path) {
  std::ifstream file(path);
  std::stringstream text;
  text << file.rdbuf();
  return text.str();
}

void Write(const std::string& path, const std::string& text) {
  std::ofstream(path) << text;
}

class HostConfigTest : public ::testing::Test {
 protected:
  void SetUp() override { g_remove(HostConfig::Path().c_str()); }
};

}  // namespace

TEST_F(HostConfigTest, LivesUnderXdgConfigHome) {
  EXPECT_EQ(HostConfig::Path(), g_home + "/config/chiakey/chiakey.conf");
}

TEST_F(HostConfigTest, AMissingFileIsWrittenWithCommentedDefaults) {
  const HostConfig config = HostConfig::Load();
  const std::string text = Read(HostConfig::Path());
  EXPECT_NE(text.find("[ChiaKey]"), std::string::npos);
  EXPECT_NE(text.find("# 注音鍵盤排列"), std::string::npos);
  EXPECT_NE(text.find("KeyboardLayout=Standard"), std::string::npos);

  EXPECT_EQ(config.engine.keyboardLayout, "Standard");
  EXPECT_EQ(config.engine.candidateSelectionKeys, "1234567890");
  EXPECT_FALSE(config.engine.horizontalCandidatePanel);
  EXPECT_FALSE(config.engine.expandableCandidatePanel) << "the Linux hosts show one list only";
  EXPECT_TRUE(config.engine.showCandidateListWithSpace);
  EXPECT_FALSE(config.engine.learningPaused);
  EXPECT_EQ(config.engine.punctuationWidth, "Lexicon");
  EXPECT_TRUE(config.inputMethod.empty());
  EXPECT_FALSE(config.associatedPhrases);
  EXPECT_TRUE(config.shiftTogglesMode);
  EXPECT_TRUE(config.startInChinese);
}

TEST_F(HostConfigTest, ItsDirectoryIsPrivate) {
  HostConfig::Load();
  gchar* directory = g_path_get_dirname(HostConfig::Path().c_str());
  GStatBuf info;
  ASSERT_EQ(g_stat(directory, &info), 0);
  g_free(directory);
  EXPECT_EQ(info.st_mode & 0777, 0700u);
}

TEST_F(HostConfigTest, ReadsEverySetting) {
  HostConfig::Load();  // creates the directory
  Write(HostConfig::Path(),
        "[ChiaKey]\n"
        "KeyboardLayout=ETen\n"
        "SelectionKeys=asdfghjkl\n"
        "HorizontalCandidates=true\n"
        "ShowCandidateListWithSpace=false\n"
        "CandidateCursorAtEndOfTargetBlock=true\n"
        "ClearComposingTextWithEsc=true\n"
        "ShiftAlwaysCommitsUppercase=true\n"
        "BacktickPunctuationPrefix=true\n"
        "ToneKeyReplacesPreviousTone=false\n"
        "PunctuationWidth=FullWidth\n"
        "LearningPaused=true\n"
        "ComposingTextBufferSize=30\n"
        "InputMethod=TraditionalMandarin\n"
        "AssociatedPhrases=true\n"
        "ShiftTogglesMode=false\n"
        "StartInChinese=false\n");
  const HostConfig config = HostConfig::Load();
  const ChiaKey::EngineConfig& e = config.engine;
  EXPECT_EQ(e.keyboardLayout, "ETen");
  EXPECT_EQ(e.candidateSelectionKeys, "asdfghjkl");
  EXPECT_TRUE(e.horizontalCandidatePanel);
  EXPECT_FALSE(e.expandableCandidatePanel) << "the Linux hosts show one list only";
  EXPECT_FALSE(e.showCandidateListWithSpace);
  EXPECT_TRUE(e.candidateCursorAtEndOfTargetBlock);
  EXPECT_TRUE(e.clearComposingTextWithEsc);
  EXPECT_TRUE(e.shiftKeyAlwaysCommitUppercaseCharacters);
  EXPECT_TRUE(e.backtickPunctuationPrefix);
  EXPECT_FALSE(e.toneKeyReplacesPreviousTone);
  EXPECT_EQ(e.punctuationWidth, "FullWidth");
  EXPECT_TRUE(e.learningPaused);
  EXPECT_EQ(e.composingTextBufferSize, 30u);
  EXPECT_EQ(config.inputMethod, "TraditionalMandarin");
  EXPECT_TRUE(config.associatedPhrases);
  EXPECT_FALSE(config.shiftTogglesMode);
  EXPECT_FALSE(config.startInChinese);
}

TEST_F(HostConfigTest, BadValuesKeepTheDefaults) {
  const size_t defaultBuffer = ChiaKey::EngineConfig().composingTextBufferSize;
  HostConfig::Load();
  Write(HostConfig::Path(),
        "[ChiaKey]\n"
        "KeyboardLayout=   \n"
        "SelectionKeys=\n"
        "PunctuationWidth=\n"
        "ComposingTextBufferSize=500\n"
        "LearningPaused=maybe\n"
        "StartInChinese=\n");
  const HostConfig config = HostConfig::Load();
  EXPECT_EQ(config.engine.keyboardLayout, "Standard");
  EXPECT_EQ(config.engine.candidateSelectionKeys, "1234567890");
  EXPECT_EQ(config.engine.punctuationWidth, "Lexicon");
  EXPECT_EQ(config.engine.composingTextBufferSize, defaultBuffer);
  EXPECT_FALSE(config.engine.learningPaused);
  EXPECT_TRUE(config.startInChinese);
}

TEST_F(HostConfigTest, ValuesAreTrimmed) {
  HostConfig::Load();
  Write(HostConfig::Path(), "[ChiaKey]\nKeyboardLayout=  Hsu  \nInputMethod= SmartMandarin \n");
  const HostConfig config = HostConfig::Load();
  EXPECT_EQ(config.engine.keyboardLayout, "Hsu");
  EXPECT_EQ(config.inputMethod, "SmartMandarin");
}

TEST_F(HostConfigTest, AnUnreadableFileKeepsTheDefaults) {
  HostConfig::Load();
  Write(HostConfig::Path(), "this is not a key file\n[ChiaKey\n");
  const HostConfig config = HostConfig::Load();
  EXPECT_EQ(config.engine.keyboardLayout, "Standard");
  EXPECT_TRUE(config.startInChinese);
}

TEST_F(HostConfigTest, SavingKeepsTheUsersCommentsAndOtherSettings) {
  HostConfig::Load();
  std::string text = Read(HostConfig::Path());
  const std::string from = "KeyboardLayout=Standard";
  text.replace(text.find(from), from.size(), "# 我的設定\nKeyboardLayout=ETen");
  Write(HostConfig::Path(), text);

  HostConfig config = HostConfig::Load();
  config.engine.learningPaused = true;
  config.associatedPhrases = true;
  ASSERT_TRUE(config.save());

  const std::string saved = Read(HostConfig::Path());
  EXPECT_NE(saved.find("# 我的設定"), std::string::npos);
  EXPECT_NE(saved.find("# 注音鍵盤排列"), std::string::npos);
  EXPECT_NE(saved.find("KeyboardLayout=ETen"), std::string::npos);
  const HostConfig reloaded = HostConfig::Load();
  EXPECT_TRUE(reloaded.engine.learningPaused);
  EXPECT_TRUE(reloaded.associatedPhrases);
  EXPECT_EQ(reloaded.engine.keyboardLayout, "ETen");
}

TEST_F(HostConfigTest, ModificationTimeTracksTheFile) {
  EXPECT_EQ(HostConfig::ModificationTime(), 0) << "no file";
  HostConfig::Load();
  const std::time_t created = HostConfig::ModificationTime();
  EXPECT_GT(created, 0);
  g_utime(HostConfig::Path().c_str(), nullptr);
  EXPECT_GE(HostConfig::ModificationTime(), created);
}

TEST(HostPaths, TheLexiconDefaultsToTheDataDirectory) {
  g_unsetenv("CHIAKEY_LEXICON_DB");
  g_unsetenv("CHIAKEY_DATA_DIR");
  EXPECT_EQ(LexiconDatabasePath(), DataDirectory() + "/LexiconV2/lexicon.db");
  EXPECT_EQ(DataDirectory().front(), '/');
}

TEST(HostPaths, EnvironmentOverridesForBuildTreesAndTests) {
  g_setenv("CHIAKEY_DATA_DIR", "/opt/chiakey-test", TRUE);
  EXPECT_EQ(DataDirectory(), "/opt/chiakey-test");
  EXPECT_EQ(LexiconDatabasePath(), "/opt/chiakey-test/LexiconV2/lexicon.db");
  g_setenv("CHIAKEY_LEXICON_DB", "/tmp/elsewhere/lexicon.db", TRUE);
  EXPECT_EQ(LexiconDatabasePath(), "/tmp/elsewhere/lexicon.db");
  g_unsetenv("CHIAKEY_LEXICON_DB");
  g_unsetenv("CHIAKEY_DATA_DIR");
}

TEST(HostPaths, UserDataIsAPrivateDirectoryUnderXdgDataHome) {
  const std::string directory = UserDataDirectory();
  EXPECT_EQ(directory, g_home + "/data/chiakey");
  GStatBuf info;
  ASSERT_EQ(g_stat(directory.c_str(), &info), 0);
  EXPECT_TRUE(S_ISDIR(info.st_mode));
  EXPECT_EQ(info.st_mode & 0777, 0700u);
}
