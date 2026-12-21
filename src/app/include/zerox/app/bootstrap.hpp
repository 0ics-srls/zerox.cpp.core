#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>

#include <zerox/core/error.hpp>
#include <zerox/core/settings.hpp>

namespace zerox::app {

// This process's layers, as data: the executable's name and folder, its settings file next to it (read when it
// exists), its environment, then `own_arguments` — the arguments the host passes, the strongest layer. The nucleus
// never reads the process's argv: the host gives its arguments. data_dir = <data home>/<process-name> through
// PlatformFolders: macOS ~/Library/Application Support, Linux $XDG_DATA_HOME or ~/.local/share, Windows %APPDATA%.
[[nodiscard]] std::expected<zerox::core::Settings_sources, zerox::core::Error> process_sources(
    std::string_view app_name, std::span<const std::string> own_arguments);

// The settings of the app named `app_name` from its arguments: the layers < file < environment < arguments, then
// the data dir created when the db file is meant to be in it.
[[nodiscard]] std::expected<zerox::core::Settings, zerox::core::Error> read_settings(
    std::string_view app_name, std::span<const std::string> own_arguments);

}  // namespace zerox::app