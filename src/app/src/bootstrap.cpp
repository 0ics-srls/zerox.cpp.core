#include <zerox/app/bootstrap.hpp>

#include <boost/dll/runtime_symbol_info.hpp>
#include <boost/process/v2/environment.hpp>
#include <platform_folders.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace zerox::app {
namespace {

std::expected<std::filesystem::path, zerox::core::Error> executable_path() {
    std::error_code error;
    const std::filesystem::path location = boost::dll::program_location(error);
    if (error) {
        return std::unexpected(zerox::core::Error{zerox::core::Error_code::storage, "",
                                                  "executable path unreadable: " + error.message()});
    }
    return location;
}

}  // namespace

std::expected<zerox::core::Settings_sources, zerox::core::Error> process_sources(std::string_view app_name,
                                                                  std::span<const std::string> own_arguments) {
    auto executable = executable_path();
    if (!executable.has_value()) {
        return std::unexpected(executable.error());
    }

    zerox::core::Settings_sources sources;
    sources.app_name = std::string(app_name);
    sources.process_name = executable->filename().string();
    sources.file_name = sources.process_name + "-settings.json";
    sources.data_dir = (std::filesystem::path(sago::getDataHome()) / sources.process_name).string();

    // The file next to the executable, read when it exists; a missing file is not an error.
    const std::filesystem::path file = executable->parent_path() / sources.file_name;
    if (std::filesystem::exists(file)) {
        std::ifstream stream(file);
        sources.file_text = std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }

    for (const auto& entry : boost::process::v2::environment::current()) {
        sources.environment.emplace_back(entry.string());
    }

    // The nucleus never reads the process's argv: the host gives its arguments, the strongest layer.
    sources.arguments.insert(sources.arguments.end(), own_arguments.begin(), own_arguments.end());
    return sources;
}

std::expected<zerox::core::Settings, zerox::core::Error> read_settings(std::string_view app_name,
                                                        std::span<const std::string> own_arguments) {
    auto sources = process_sources(app_name, own_arguments);
    if (!sources.has_value()) {
        return std::unexpected(sources.error());
    }
    auto settings = zerox::core::parse_settings(*sources);
    if (!settings.has_value()) {
        return std::unexpected(settings.error());
    }

    // The data dir is created when the db file is meant to be in it; any other folder must exist.
    const std::filesystem::path db_path(settings->db.path);
    if (db_path.parent_path() == std::filesystem::path(sources->data_dir)) {
        std::error_code error;
        std::filesystem::create_directories(db_path.parent_path(), error);
        if (error) {
            return std::unexpected(zerox::core::Error{zerox::core::Error_code::storage, "db.path",
                                               db_path.parent_path().string() + ": " + error.message()});
        }
    }
    return *settings;
}

}  // namespace zerox::app