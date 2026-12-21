#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <zerox/core/error.hpp>

namespace zerox::core {

// The start of an argument that sets one of the app's settings: --<name>:<section>:<key>=<value>.
[[nodiscard]] constexpr std::string argument_prefix(std::string_view app_name) {
    std::string prefix{"--"};
    prefix += app_name;
    prefix += ':';
    return prefix;
}

// The start of an environment variable that sets one of the app's settings: <NAME>_<SECTION>__<KEY>.
[[nodiscard]] constexpr std::string environment_prefix(std::string_view app_name) {
    std::string prefix{};
    prefix.reserve(app_name.size() + 1);
    for (const char letter : app_name) {
        prefix.push_back((letter >= 'a' && letter <= 'z') ? static_cast<char>(letter - ('a' - 'A')) : letter);
    }
    prefix.push_back('_');
    return prefix;
}

enum class Log_level { trace, debug, info, warn, error };

struct Db_settings {
    std::string path;
};

struct Log_settings {
    std::string path;
    Log_level level{Log_level::info};
};

// A section is a member; its name (PFR) is the section's name in the file, the variable and the argument.
struct Settings {
    Db_settings db;
    Log_settings log;
};

// The layers, as data. The bootstrap (app) fills them from the process; a test writes them.
struct Settings_sources {
    std::string app_name;                 // the app's name: its prefixes <APP>_ and --<app>: derive from it
    std::string process_name;             // the executable's file name
    std::string data_dir;                 // where the defaults put the db and the log
    std::string file_name;                // for messages: "<process-name>-settings.json"
    std::optional<std::string> file_text; // the file's content; nullopt when there is no file
    std::vector<std::string> environment; // "NAME=value", every variable of the process
    std::vector<std::string> arguments;   // every argument after the program's name, then the app's own
};

// Defaults (from process_name and data_dir) < file < environment < arguments; the first refusal stops.
[[nodiscard]] std::expected<Settings, Error> parse_settings(const Settings_sources& sources);

}  // namespace zerox::core