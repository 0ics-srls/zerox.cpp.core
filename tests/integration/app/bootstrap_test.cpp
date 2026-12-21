#include <gtest/gtest.h>

#include <boost/nowide/cstdlib.hpp>
#include <platform_folders.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <zerox/app/bootstrap.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/settings.hpp>
#include <zerox/testing/sample_settings.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

// The app this test reads the settings of: its own name, as every app has its own.
constexpr std::string_view app_name = "bootstrap_test";

using zerox::app::process_sources;
using zerox::app::read_settings;
using zerox::core::Error_code;
using zerox::core::Log_level;
using zerox::testing::Sample_settings;
using zerox::testing::Temp_dir;

TEST(BootstrapTest, ProcessSourcesNameTheProcessAfterItsExecutable) {
    const std::vector<std::string> own{};
    const auto sources = process_sources(app_name, own);
    ASSERT_TRUE(sources.has_value());
    EXPECT_EQ(sources->process_name, "bootstrap_test");
    EXPECT_EQ(sources->file_name, "bootstrap_test-settings.json");
    EXPECT_EQ(sources->data_dir, (std::filesystem::path(sago::getDataHome()) / "bootstrap_test").string());
}

TEST(BootstrapTest, TheEnvironmentLayerReadsTheProcesssVariables) {
    boost::nowide::setenv("BOOTSTRAP_TEST_LOG__LEVEL", "debug", 1);
    const std::vector<std::string> own{};
    const auto sources = process_sources(app_name, own);
    ASSERT_TRUE(sources.has_value());
    EXPECT_NE(std::ranges::find(sources->environment, "BOOTSTRAP_TEST_LOG__LEVEL=debug"),
              sources->environment.end());
    const auto settings = read_settings(app_name, own);
    ASSERT_TRUE(settings.has_value());
    EXPECT_EQ(settings->log.level, Log_level::debug);
}

TEST(BootstrapTest, ProcessSourcesTakeOnlyTheAppsOwnArguments) {
    const std::vector<std::string> own{"--bootstrap_test:log:level=debug"};
    const auto sources = process_sources(app_name, own);
    ASSERT_TRUE(sources.has_value());
    EXPECT_EQ(sources->arguments, own);
}

TEST(BootstrapTest, ReadSettingsTakesTheDbAndLogFromTheAppsArguments) {
    Temp_dir dir{"bootstrap_read"};
    const std::vector<std::string> own{"--bootstrap_test:db:path=" + dir.path("a.db").string(),
                                       "--bootstrap_test:log:path=" + dir.path("a.jsonl").string(),
                                       "--bootstrap_test:log:level=debug"};
    const auto settings = read_settings(app_name, own);
    ASSERT_TRUE(settings.has_value());
    EXPECT_EQ(settings->db.path, dir.path("a.db").string());
    EXPECT_EQ(settings->log.path, dir.path("a.jsonl").string());
    EXPECT_EQ(settings->log.level, Log_level::debug);
}

TEST(BootstrapTest, ReadSettingsWithAnInvalidSettingReturnsTheSettingsError) {
    Temp_dir dir{"bootstrap_invalid"};
    const std::vector<std::string> own{"--bootstrap_test:db:path=" + dir.path("b.db").string(),
                                       "--bootstrap_test:log:level=loud"};
    const auto settings = read_settings(app_name, own);
    ASSERT_FALSE(settings.has_value());
    EXPECT_EQ(settings.error().code, Error_code::invalid);
    EXPECT_EQ(settings.error().field, "log.level");
}

TEST(BootstrapTest, ReadSettingsOfAnAppsShapeReadsItsOwnSectionFromItsArguments) {
    Temp_dir dir{"bootstrap_shape"};
    const std::vector<std::string> own{"--bootstrap_test:db:path=" + dir.path("a.db").string(),
                                       "--bootstrap_test:log:path=" + dir.path("a.jsonl").string(),
                                       "--bootstrap_test:sync:port=9000"};
    const auto settings = read_settings<Sample_settings>(app_name, own);
    ASSERT_TRUE(settings.has_value());
    EXPECT_EQ(settings->sync.port, 9000);
    EXPECT_EQ(settings->sync.server, "localhost");
    EXPECT_EQ(settings->db.path, dir.path("a.db").string());
}

TEST(BootstrapTest, ReadSettingsOfAnAppsShapeRefusesItsSectionsBadValue) {
    Temp_dir dir{"bootstrap_shape_bad"};
    const std::vector<std::string> own{"--bootstrap_test:db:path=" + dir.path("a.db").string(),
                                       "--bootstrap_test:log:path=" + dir.path("a.jsonl").string(),
                                       "--bootstrap_test:sync:port=abc"};
    const auto settings = read_settings<Sample_settings>(app_name, own);
    ASSERT_FALSE(settings.has_value());
    EXPECT_EQ(settings.error().code, Error_code::invalid);
    EXPECT_EQ(settings.error().field, "sync.port");
}

}  // namespace
