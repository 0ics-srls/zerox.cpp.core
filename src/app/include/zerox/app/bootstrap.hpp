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

namespace detail {

// The data dir is created when the db file is meant to be in it; any other folder must exist.
[[nodiscard]] std::expected<void, zerox::core::Error> prepare_data_dir(const zerox::core::Db_settings& db,
                                                                       const zerox::core::Settings_sources& sources);

}  // namespace detail

// The settings of the app named `app_name` in the shape `S` from its arguments: process_sources →
// parse_settings<S> → detail::prepare_data_dir(settings.db, sources) → the settings. The layers stay
// < file < environment < arguments; the data dir is created when the db file is meant to be in it.
template <zerox::core::Settings_shape S = zerox::core::Settings>
[[nodiscard]] std::expected<S, zerox::core::Error> read_settings(std::string_view app_name,
                                                                 std::span<const std::string> own_arguments) {
    auto sources = process_sources(app_name, own_arguments);
    if (!sources.has_value()) {
        return std::unexpected(sources.error());
    }
    auto settings = zerox::core::parse_settings<S>(*sources);
    if (!settings.has_value()) {
        return std::unexpected(settings.error());
    }
    if (auto prepared = detail::prepare_data_dir(settings->db, *sources); !prepared.has_value()) {
        return std::unexpected(prepared.error());
    }
    return *settings;
}

}  // namespace zerox::app