// The probe json_log_test runs: argv[1] the log file, argv[2] "true" | "false" the console. It opens
// the log as told and writes one event, then exits; it writes nothing itself on standard output or
// standard error — only the logger does.
#include <zerox/app/json_log.hpp>

#include <string_view>

int main(int argc, char* argv[]) {
    if (argc < 3) {
        return 1;
    }
    try {
        const zerox::core::Log_settings settings{argv[1], zerox::core::Log_level::info,
                                                 std::string_view{argv[2]} == "true"};
        auto opened = zerox::app::open_json_log(settings);
        if (!opened.has_value()) {
            return 1;
        }
        zerox::app::log_event(**opened, spdlog::level::info, "probe", nlohmann::ordered_json::object());
        return 0;
    } catch (...) {
        return 1;
    }
}