#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

#include <zerox/app/bootstrap.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/settings.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

// The app this test reads the settings of: its own name, as every app has its own.
constexpr std::string_view app_name = "bootstrap_test";

using zerox::app::process_sources;
using zerox::app::read_settings;
using zerox::core::Error_code;
using zerox::core::Log_level;
using zerox::testing::Temp_dir;

TEST(BootstrapTest, ProcessSourcesNameTheProcessAfterItsExecutable) {
    const std::vector<std::string> own{};
    const auto sources = process_sources(app_name, own);
    ASSERT_TRUE(sources.has_value());
    EXPECT_EQ(sources->process_name, "bootstrap_test");
    EXPECT_EQ(sources->file_name, "bootstrap_test-settings.json");
    EXPECT_TRUE(sources->data_dir.ends_with("Library/Application Support/bootstrap_test"));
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

}  // namespace
