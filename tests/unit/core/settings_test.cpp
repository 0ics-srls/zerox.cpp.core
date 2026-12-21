#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include <zerox/core/error.hpp>
#include <zerox/core/settings.hpp>
#include <zerox/testing/sample_records.hpp>
#include <zerox/testing/sample_settings.hpp>

namespace {

using zerox::core::Error_code;
using zerox::core::Log_level;
using zerox::core::Settings;
using zerox::core::Settings_shape;
using zerox::core::Settings_sources;
using zerox::core::parse_settings;
using zerox::testing::Hand;
using zerox::testing::Sample_settings;
using zerox::testing::Sync_settings;

static_assert(Settings_shape<Settings>);
static_assert(Settings_shape<Sample_settings>);
static_assert(!Settings_shape<Sync_settings>);

Settings_sources make_sources() {
    Settings_sources sources{};
    sources.app_name = "sample";
    sources.process_name = "sample";
    sources.data_dir = "/data/sample";
    sources.file_name = "sample-settings.json";
    return sources;
}

TEST(SettingsTest, WithNoFileNoVariableNoArgumentEverySettingIsItsDefault) {
    const auto parsed = parse_settings(make_sources());
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->db.path, "/data/sample/sample.db");
    EXPECT_EQ(parsed->log.path, "/data/sample/sample-log.jsonl");
    EXPECT_EQ(parsed->log.level, Log_level::info);
}

TEST(SettingsTest, TheFileOverridesADefault) {
    auto sources = make_sources();
    sources.file_text = R"({"log":{"level":"debug"}})";
    const auto parsed = parse_settings(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->log.level, Log_level::debug);
    EXPECT_EQ(parsed->db.path, "/data/sample/sample.db");
    EXPECT_EQ(parsed->log.path, "/data/sample/sample-log.jsonl");
}

TEST(SettingsTest, AnEnvironmentVariableOverridesTheFile) {
    auto sources = make_sources();
    sources.file_text = R"({"log":{"level":"debug"}})";
    sources.environment = {"SAMPLE_LOG__LEVEL=warn"};
    const auto parsed = parse_settings(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->log.level, Log_level::warn);
}

TEST(SettingsTest, AnArgumentOverridesTheEnvironment) {
    auto sources = make_sources();
    sources.environment = {"SAMPLE_LOG__LEVEL=warn"};
    sources.arguments = {"--sample:log:level=error"};
    const auto parsed = parse_settings(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->log.level, Log_level::error);
}

TEST(SettingsTest, AnArgumentMadeWithTheSettingsArgumentPrefixSetsItsSetting) {
    auto sources = make_sources();
    sources.arguments = {zerox::core::argument_prefix("sample") + "log:level=warn"};
    const auto parsed = parse_settings(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->log.level, Log_level::warn);
}

TEST(SettingsTest, VariablesWithoutTheAppsSectionKeyFormAreIgnored) {
    auto sources = make_sources();
    sources.environment = {"PATH=/bin", "SAMPLE_HOME=/x", "HOME=/h"};
    const auto parsed = parse_settings(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->db.path, "/data/sample/sample.db");
    EXPECT_EQ(parsed->log.path, "/data/sample/sample-log.jsonl");
    EXPECT_EQ(parsed->log.level, Log_level::info);
}

TEST(SettingsTest, ArgumentsThatAreNotTheAppsSettingsAreIgnored) {
    auto sources = make_sources();
    sources.arguments = {"players", "--verbose", "--db=/x"};
    const auto parsed = parse_settings(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->db.path, "/data/sample/sample.db");
    EXPECT_EQ(parsed->log.path, "/data/sample/sample-log.jsonl");
    EXPECT_EQ(parsed->log.level, Log_level::info);
}

TEST(SettingsTest, AnUnknownKeyInTheFileIsInvalidNamingTheKeyAndTheFile) {
    auto sources = make_sources();
    sources.file_text = R"({"log":{"colour":"red"}})";
    const auto parsed = parse_settings(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_EQ(parsed.error().field, "log.colour");
    EXPECT_NE(parsed.error().detail.find("sample-settings.json"), std::string::npos);
}

TEST(SettingsTest, AnUnknownSectionInAVariableIsInvalidNamingTheVariable) {
    auto sources = make_sources();
    sources.environment = {"SAMPLE_SOUND__VOLUME=3"};
    const auto parsed = parse_settings(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_EQ(parsed.error().field, "sound.volume");
    EXPECT_NE(parsed.error().detail.find("SAMPLE_SOUND__VOLUME"), std::string::npos);
}

TEST(SettingsTest, ALevelThatIsNotADeclaredNameIsInvalidNamingTheArgument) {
    auto sources = make_sources();
    sources.arguments = {"--sample:log:level=loud"};
    const auto parsed = parse_settings(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_EQ(parsed.error().field, "log.level");
    EXPECT_NE(parsed.error().detail.find("--sample:log:level=loud"), std::string::npos);
}

TEST(SettingsTest, AFileValueOfTheWrongTypeIsInvalid) {
    auto sources = make_sources();
    sources.file_text = R"({"log":{"level":3}})";
    const auto parsed = parse_settings(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_EQ(parsed.error().field, "log.level");
}

TEST(SettingsTest, AFileThatIsNotJsonIsInvalidNamingTheFile) {
    auto sources = make_sources();
    sources.file_text = R"({"log":)";
    const auto parsed = parse_settings(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_NE(parsed.error().detail.find("sample-settings.json"), std::string::npos);
}

TEST(SettingsTest, AnEmptyPathIsInvalid) {
    auto sources = make_sources();
    sources.arguments = {"--sample:db:path="};
    const auto parsed = parse_settings(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_EQ(parsed.error().field, "db.path");
}

TEST(SettingsTest, ThePrefixesComeFromTheAppsName) {
    auto sources = make_sources();
    sources.app_name = "other";
    sources.environment = {"OTHER_LOG__LEVEL=warn", "SAMPLE_LOG__LEVEL=error"};
    sources.arguments = {"--other:db:path=/x.db"};
    const auto parsed = parse_settings(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->log.level, Log_level::warn);
    EXPECT_EQ(parsed->db.path, "/x.db");
}

TEST(SettingsTest, AnArgumentWithoutAValueIsInvalidNamingIt) {
    auto sources = make_sources();
    sources.arguments = {"--sample:db:path"};
    const auto parsed = parse_settings(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_NE(parsed.error().detail.find("--sample:db:path"), std::string::npos);
}

TEST(SettingsTest, AnAppsOwnSectionStartsFromItsMembersDefaults) {
    const auto parsed = parse_settings<Sample_settings>(make_sources());
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->sync.server, "localhost");
    EXPECT_EQ(parsed->sync.port, 8080);
    EXPECT_FALSE(parsed->sync.enabled);
    EXPECT_DOUBLE_EQ(parsed->sync.ratio, 0.5);
    EXPECT_EQ(parsed->sync.timeout, std::chrono::milliseconds{250});
    EXPECT_EQ(parsed->sync.hand, Hand::right);
    EXPECT_FALSE(parsed->sync.label.has_value());
    EXPECT_EQ(parsed->db.path, "/data/sample/sample.db");
    EXPECT_EQ(parsed->log.path, "/data/sample/sample-log.jsonl");
}

TEST(SettingsTest, TheFileSetsEveryTypeOfAnAppsSection) {
    auto sources = make_sources();
    sources.file_text =
        R"({"sync":{"server":"s","port":9000,"enabled":true,"ratio":0.75,"timeout":1000,"hand":"left","label":"x"}})";
    const auto parsed = parse_settings<Sample_settings>(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->sync.server, "s");
    EXPECT_EQ(parsed->sync.port, 9000);
    EXPECT_TRUE(parsed->sync.enabled);
    EXPECT_DOUBLE_EQ(parsed->sync.ratio, 0.75);
    EXPECT_EQ(parsed->sync.timeout, std::chrono::milliseconds{1000});
    EXPECT_EQ(parsed->sync.hand, Hand::left);
    EXPECT_EQ(parsed->sync.label, std::string{"x"});
}

TEST(SettingsTest, VariablesAndArgumentsSetAnAppsSectionFromText) {
    auto sources = make_sources();
    sources.environment = {"SAMPLE_SYNC__PORT=9001", "SAMPLE_SYNC__ENABLED=true", "SAMPLE_SYNC__RATIO=0.25",
                           "SAMPLE_SYNC__TIMEOUT=1111"};
    sources.arguments = {"--sample:sync:timeout=2000"};
    const auto parsed = parse_settings<Sample_settings>(sources);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->sync.port, 9001);
    EXPECT_TRUE(parsed->sync.enabled);
    EXPECT_DOUBLE_EQ(parsed->sync.ratio, 0.25);
    EXPECT_EQ(parsed->sync.timeout, std::chrono::milliseconds{2000});
}

TEST(SettingsTest, AVariableWhoseTextIsNotTheMembersFormIsInvalidNamingIt) {
    auto sources = make_sources();
    sources.environment = {"SAMPLE_SYNC__PORT=abc"};
    const auto parsed = parse_settings<Sample_settings>(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_EQ(parsed.error().field, "sync.port");
    EXPECT_NE(parsed.error().detail.find("SAMPLE_SYNC__PORT"), std::string::npos);
}

TEST(SettingsTest, AFileValueOfTheWrongTypeInAnAppsSectionIsInvalidNamingTheFile) {
    auto sources = make_sources();
    sources.file_text = R"({"sync":{"port":"9000"}})";
    const auto parsed = parse_settings<Sample_settings>(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_EQ(parsed.error().field, "sync.port");
    EXPECT_NE(parsed.error().detail.find("sample-settings.json"), std::string::npos);
}

TEST(SettingsTest, AnOptionalMemberTakesAValueOrNullFromTheFileAndItsTextFromAnArgument) {
    {
        auto sources = make_sources();
        sources.file_text = R"({"sync":{"label":"x"}})";
        const auto parsed = parse_settings<Sample_settings>(sources);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->sync.label, std::string{"x"});
    }
    {
        auto sources = make_sources();
        sources.file_text = R"({"sync":{"label":null}})";
        const auto parsed = parse_settings<Sample_settings>(sources);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_FALSE(parsed->sync.label.has_value());
    }
    {
        auto sources = make_sources();
        sources.file_text = R"({"sync":{"label":"x"}})";
        sources.arguments = {"--sample:sync:label=null"};
        const auto parsed = parse_settings<Sample_settings>(sources);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->sync.label, std::string{"null"});
    }
}

TEST(SettingsTest, AnUnknownKeyOfAnAppsSectionIsInvalid) {
    auto sources = make_sources();
    sources.file_text = R"({"sync":{"colour":"red"}})";
    const auto parsed = parse_settings<Sample_settings>(sources);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, Error_code::invalid);
    EXPECT_EQ(parsed.error().field, "sync.colour");
}

TEST(SettingsTest, TheLogIsOnTheConsoleOnlyWhenAsked) {
    {
        const auto parsed = parse_settings(make_sources());
        ASSERT_TRUE(parsed.has_value());
        EXPECT_FALSE(parsed->log.console);
    }
    {
        auto sources = make_sources();
        sources.environment = {"SAMPLE_LOG__CONSOLE=true"};
        const auto parsed = parse_settings(sources);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_TRUE(parsed->log.console);
    }
    {
        auto sources = make_sources();
        sources.file_text = R"({"log":{"console":true}})";
        const auto parsed = parse_settings(sources);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_TRUE(parsed->log.console);
    }
}

}  // namespace