#pragma once

#include <nlohmann/json.hpp>
#include <spdlog/common.h>
#include <spdlog/logger.h>

#include <expected>
#include <filesystem>
#include <memory>
#include <string_view>

#include <zerox/core/error.hpp>
#include <zerox/core/settings.hpp>

namespace zerox::app {

// The log of the nucleus: spdlog's logger on its file sink, one JSON object per line, appended:
// {"level":"info","event":"app_opened","version":"0.16.0",...}. spdlog writes the line and its
// level; nlohmann/json writes the event and its fields (escaping included). The level is the one
// the settings ask for; every line is flushed as it is written. When the settings ask for the
// console, the same logger also has spdlog's stderr sink, so the line goes to standard error too
// (standard output is the program's own).
[[nodiscard]] std::expected<std::shared_ptr<spdlog::logger>, zerox::core::Error> open_json_log(
    const zerox::core::Log_settings& settings);

// One event: a constant name and its named fields, as one line of the log.
void log_event(spdlog::logger& log, spdlog::level::level_enum level, std::string_view event,
               const nlohmann::ordered_json& fields);

}  // namespace zerox::app
