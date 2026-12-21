#include <zerox/app/json_log.hpp>

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_sinks.h>

#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace zerox::app {
namespace {

// spdlog writes the braces and the level; the message is the rest of the object.
constexpr std::string_view line_pattern = R"({"level":"%l",%v})";

// The settings' level by its declared name: spdlog's names of the same name, error is spdlog's "err".
spdlog::level::level_enum level_of(zerox::core::Log_level level) {
    switch (level) {
        case zerox::core::Log_level::trace:
            return spdlog::level::trace;
        case zerox::core::Log_level::debug:
            return spdlog::level::debug;
        case zerox::core::Log_level::info:
            return spdlog::level::info;
        case zerox::core::Log_level::warn:
            return spdlog::level::warn;
        case zerox::core::Log_level::error:
            return spdlog::level::err;
    }
    return spdlog::level::info;
}

}  // namespace

std::expected<std::shared_ptr<spdlog::logger>, zerox::core::Error> open_json_log(
    const zerox::core::Log_settings& settings) {
    try {
        // Not registered in spdlog's global registry: every open owns its own logger. The file sink,
        // and the stderr sink too when the settings ask for the console (no colour: the line stays
        // JSON). One logger over both sinks, the pattern set on the logger so every sink has it.
        std::vector<spdlog::sink_ptr> sinks;
        sinks.push_back(std::make_shared<spdlog::sinks::basic_file_sink_mt>(settings.path));
        if (settings.console) {
            sinks.push_back(std::make_shared<spdlog::sinks::stderr_sink_mt>());
        }
        auto log = std::make_shared<spdlog::logger>("json_log", sinks.begin(), sinks.end());
        log->set_pattern(std::string(line_pattern));
        log->set_level(level_of(settings.level));
        log->flush_on(spdlog::level::trace);
        return log;
    } catch (const std::exception& error) {
        return std::unexpected(zerox::core::Error{zerox::core::Error_code::storage, "",
                                                  settings.path + ": " + error.what()});
    }
}

void log_event(spdlog::logger& log, spdlog::level::level_enum level, std::string_view event,
               const nlohmann::ordered_json& fields) {
    nlohmann::ordered_json line{{"event", event}};
    line.update(fields);
    // Invalid UTF-8 in a value is replaced, never thrown: a log line is never lost to its content.
    const std::string object = line.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    // The object without its braces: the pattern puts them around the level and this.
    log.log(level, std::string_view{object}.substr(1, object.size() - 2));
}

}  // namespace zerox::app
