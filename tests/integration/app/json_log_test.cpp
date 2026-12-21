#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <zerox/app/json_log.hpp>
#include <zerox/core/settings.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::app::log_event;
using zerox::app::open_json_log;
using zerox::testing::read_file;
using zerox::testing::Temp_dir;
TEST(JsonLogTest, LogEventAppendsTheJsonLine) {
    Temp_dir dir{"json_log_line"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(file, zerox::core::Log_level::info);
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "app_opened", {{"version", "0.16.0"}});

    EXPECT_EQ(read_file(file), "{\"level\":\"info\",\"event\":\"app_opened\",\"version\":\"0.16.0\"}\n");
}

TEST(JsonLogTest, EscapesQuoteBackslashAndNewline) {
    Temp_dir dir{"json_log_escape"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(file, zerox::core::Log_level::info);
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "e", {{"v", "a\"b\\c\nd"}});

    // The value's quote, backslash and newline are escaped as \", \\ and \n.
    EXPECT_NE(read_file(file).find("a\\\"b\\\\c\\nd"), std::string::npos);
}

TEST(JsonLogTest, TwoEventsGiveTwoLinesInOrder) {
    Temp_dir dir{"json_log_two"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(file, zerox::core::Log_level::info);
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "first", nlohmann::ordered_json::object());
    log_event(**opened, spdlog::level::err, "second", nlohmann::ordered_json::object());

    EXPECT_EQ(read_file(file),
              "{\"level\":\"info\",\"event\":\"first\"}\n{\"level\":\"error\",\"event\":\"second\"}\n");
}

TEST(JsonLogTest, OpenCreatesTheMissingFoldersOfTheFile) {
    Temp_dir dir{"json_log_folders"};
    const auto file = dir.path("logs") / "today" / "log.jsonl";
    auto opened = open_json_log(file, zerox::core::Log_level::info);
    ASSERT_TRUE(opened.has_value());

    log_event(**opened, spdlog::level::info, "e", nlohmann::ordered_json::object());

    EXPECT_TRUE(std::filesystem::exists(file));
}

TEST(JsonLogTest, ALogOpenedAtWarnDropsInfoEvents) {
    Temp_dir dir{"json_log_warn"};
    const auto file = dir.path("log.jsonl");
    auto opened = open_json_log(file, zerox::core::Log_level::warn);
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
    const auto opened = open_json_log(dir.path("blocker") / "log.jsonl", zerox::core::Log_level::info);
    ASSERT_FALSE(opened.has_value());
    EXPECT_EQ(opened.error().code, zerox::core::Error_code::storage);
}

}  // namespace
