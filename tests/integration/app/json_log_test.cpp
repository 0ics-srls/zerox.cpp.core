#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <zerox/app/json_log.hpp>
#include <zerox/core/settings.hpp>
#include <zerox/testing/run_program.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::app::log_event;
using zerox::app::open_json_log;
using zerox::testing::read_file;
using zerox::testing::Temp_dir;
TEST(JsonLogTest, LogEventAppendsTheJsonLine) {
    Temp_dir dir{"json_log_line"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(zerox::core::Log_settings{file.string(), zerox::core::Log_level::info});
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "app_opened", {{"version", "0.16.0"}});

    EXPECT_EQ(read_file(file), "{\"level\":\"info\",\"event\":\"app_opened\",\"version\":\"0.16.0\"}\n");
}

TEST(JsonLogTest, EscapesQuoteBackslashAndNewline) {
    Temp_dir dir{"json_log_escape"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(zerox::core::Log_settings{file.string(), zerox::core::Log_level::info});
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "e", {{"v", "a\"b\\c\nd"}});

    // The value's quote, backslash and newline are escaped as \", \\ and \n.
    EXPECT_NE(read_file(file).find("a\\\"b\\\\c\\nd"), std::string::npos);
}

TEST(JsonLogTest, TwoEventsGiveTwoLinesInOrder) {
    Temp_dir dir{"json_log_two"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(zerox::core::Log_settings{file.string(), zerox::core::Log_level::info});
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "first", nlohmann::ordered_json::object());
    log_event(**opened, spdlog::level::err, "second", nlohmann::ordered_json::object());

    EXPECT_EQ(read_file(file),
              "{\"level\":\"info\",\"event\":\"first\"}\n{\"level\":\"error\",\"event\":\"second\"}\n");
}

TEST(JsonLogTest, OpenCreatesTheMissingFoldersOfTheFile) {
    Temp_dir dir{"json_log_folders"};
    const auto file = dir.path("logs") / "today" / "log.jsonl";
    auto opened = open_json_log(zerox::core::Log_settings{file.string(), zerox::core::Log_level::info});
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "e", nlohmann::ordered_json::object());

    EXPECT_TRUE(std::filesystem::exists(file));
}

TEST(JsonLogTest, ALogOpenedAtWarnDropsInfoEvents) {
    Temp_dir dir{"json_log_warn"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(zerox::core::Log_settings{file.string(), zerox::core::Log_level::warn});
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "dropped", nlohmann::ordered_json::object());
    log_event(**opened, spdlog::level::warn, "kept", nlohmann::ordered_json::object());

    const std::string content = read_file(file);
    EXPECT_EQ(content.find("dropped"), std::string::npos);
    EXPECT_NE(content.find("kept"), std::string::npos);
}

TEST(JsonLogTest, OpenWhereAFolderIsAFileReturnsStorage) {
    Temp_dir dir{"json_log_blocked"};
    std::ofstream{dir.path("blocker")} << "a file, not a folder";
    const auto opened = open_json_log(
        zerox::core::Log_settings{(dir.path("blocker") / "log.jsonl").string(), zerox::core::Log_level::info});
    ASSERT_FALSE(opened.has_value());
    EXPECT_EQ(opened.error().code, zerox::core::Error_code::storage);
}

TEST(JsonLogTest, WithConsoleTheLineGoesAlsoToStandardError) {
    Temp_dir dir{"json_log_console"};
    const auto file = dir.path("log.jsonl");
    const auto result = zerox::testing::run_program(ZEROX_JSON_LOG_PROBE, {file.string(), "true"});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.err, read_file(file));
    EXPECT_EQ(result.err, "{\"level\":\"info\",\"event\":\"probe\"}\n");
    EXPECT_TRUE(result.out.empty());
}

TEST(JsonLogTest, WithoutConsoleStandardErrorStaysEmpty) {
    Temp_dir dir{"json_log_no_console"};
    const auto file = dir.path("log.jsonl");
    const auto result = zerox::testing::run_program(ZEROX_JSON_LOG_PROBE, {file.string(), "false"});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_TRUE(result.err.empty());
    EXPECT_EQ(read_file(file), "{\"level\":\"info\",\"event\":\"probe\"}\n");
}

TEST(JsonLogTest, OpenJsonLogTakesTheLogsSettings) {
    Temp_dir dir{"json_log_settings"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(zerox::core::Log_settings{file.string(), zerox::core::Log_level::warn});
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "dropped", nlohmann::ordered_json::object());
    log_event(**opened, spdlog::level::warn, "kept", nlohmann::ordered_json::object());

    const std::string content = read_file(file);
    EXPECT_EQ(content.find("dropped"), std::string::npos);
    EXPECT_NE(content.find("kept"), std::string::npos);
}

}  // namespace
