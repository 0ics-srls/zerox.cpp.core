#pragma once

#include <nlohmann/json.hpp>

#include <boost/pfr.hpp>

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <zerox/core/error.hpp>
#include <zerox/core/field_type.hpp>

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
    bool console = false;  // also on standard error: standard output is the program's own
};

// A section is a member; its name (PFR) is the section's name in the file, the variable and the argument.
struct Settings {
    Db_settings db;
    Log_settings log;
};

// An app's settings: an aggregate with the sections db and log, every other member a section — an
// aggregate whose members are field types (Field_member), its defaults their initializers.
template <class S>
concept Settings_shape =
    std::is_aggregate_v<S> && std::same_as<decltype(std::declval<S&>().db), Db_settings> &&
    std::same_as<decltype(std::declval<S&>().log), Log_settings>;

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

namespace detail {

// One setting written as text: its section and key lower-cased, its value as written.
struct Setting_text {
    std::string section;
    std::string key;
    std::string value;
};

// "<APP>_<SECTION>__<KEY>=value" of this app → its setting; any other variable → nullopt (ignored).
[[nodiscard]] std::optional<Setting_text> environment_setting(std::string_view variable,
                                                              std::string_view app_name);

// "--<app>:<section>:<key>=value" → its setting; not this app's, or no ':' after the prefix → nullopt
// (ignored); this app's without '=' → invalid, field "<section>.", detail "<argument>: argument without a value".
[[nodiscard]] std::expected<std::optional<Setting_text>, Error> argument_setting(
    std::string_view argument, std::string_view app_name);

// The member's stored-form value from the file's JSON or from its text form: the source's own type
// decides (one function, no overload to resolve between two user-defined conversions).
template <class Member, class Source>
std::expected<Value, Error> read_value(std::string_view field, const Source& source) {
    if constexpr (std::is_same_v<std::remove_cvref_t<Source>, nlohmann::json>) {
        return Field_type<Member>::from_json(field, source);
    } else {
        return from_text<Member>(field, source);
    }
}

// The member at index I of the section: read its value (JSON or text) to a stored form, then store it
// into the member; a refusal is named "<section>.<key>" with the source first in its detail.
template <class Section, std::size_t I, class Source>
std::expected<void, Error> assign_key(Section& section, std::string_view field, const Source& source,
                                      std::string_view source_name) {
    using Member = boost::pfr::tuple_element_t<I, Section>;
    static_assert(Field_member<Member>, "a section's members must all be field types");
    auto parsed = read_value<Member>(field, source);
    if (!parsed.has_value()) {
        return std::unexpected(Error{Error_code::invalid, std::string(field),
                                     std::string(source_name) + ": " + parsed.error().detail});
    }
    auto stored = Field_type<Member>::from_stored(field, *parsed);
    if (!stored.has_value()) {
        return std::unexpected(Error{Error_code::invalid, std::string(field),
                                     std::string(source_name) + ": " + stored.error().detail});
    }
    boost::pfr::get<I>(section) = *stored;
    return {};
}

// The member index is known only at runtime; the fold answers for the one I equal to the key.
template <class Section, class Source, std::size_t... Is>
std::expected<void, Error> apply_key(Section& section, std::string_view key, std::string_view field,
                                     const Source& source, std::string_view source_name,
                                     std::index_sequence<Is...>) {
    const auto names = boost::pfr::names_as_array<Section>();
    std::expected<void, Error> result = std::unexpected(
        Error{Error_code::invalid, std::string(field), std::string(source_name) + ": unknown key"});
    [[maybe_unused]] const bool found =
        ((names[Is] == key && (result = assign_key<Section, Is>(section, field, source, source_name), true)) ||
         ...);
    return result;
}

template <class Settings, std::size_t I, class Source>
std::expected<void, Error> apply_to_section(Settings& settings, std::string_view key, std::string_view field,
                                            const Source& source, std::string_view source_name) {
    using Section = boost::pfr::tuple_element_t<I, Settings>;
    return apply_key(boost::pfr::get<I>(settings), key, field, source, source_name,
                     std::make_index_sequence<boost::pfr::tuple_size_v<Section>>{});
}

template <class Settings, class Source, std::size_t... Is>
std::expected<void, Error> apply_section(Settings& settings, std::string_view section, std::string_view key,
                                         const Source& source, std::string_view source_name,
                                         std::index_sequence<Is...>) {
    const std::string field = std::string(section) + "." + std::string(key);
    const auto names = boost::pfr::names_as_array<Settings>();
    std::expected<void, Error> result =
        std::unexpected(Error{Error_code::invalid, field, std::string(source_name) + ": unknown section"});
    [[maybe_unused]] const bool found =
        ((names[Is] == section &&
          (result = apply_to_section<Settings, Is>(settings, key, field, source, source_name), true)) ||
         ...);
    return result;
}

template <class Settings>
std::expected<Settings, Error> apply_file(Settings& settings, const std::string& file_text,
                                          const Settings_sources& sources) {
    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(file_text);
    } catch (const nlohmann::json::exception& error) {
        return std::unexpected(Error{Error_code::invalid, "", sources.file_name + ": " + error.what()});
    }
    if (!parsed.is_object()) {
        return std::unexpected(Error{Error_code::invalid, "", sources.file_name + ": not a JSON object"});
    }
    const auto sections = std::make_index_sequence<boost::pfr::tuple_size_v<Settings>>{};
    for (const auto& element : parsed.items()) {
        const std::string section = element.key();
        const nlohmann::json& section_value = element.value();
        if (!section_value.is_object()) {
            return std::unexpected(Error{Error_code::invalid, section + ".",
                                         sources.file_name + ": the section is not an object"});
        }
        for (const auto& entry : section_value.items()) {
            auto applied = apply_section<Settings>(settings, section, entry.key(), entry.value(),
                                                   sources.file_name, sections);
            if (!applied.has_value()) {
                return std::unexpected(applied.error());
            }
        }
    }
    return settings;
}

template <class Settings>
std::expected<void, Error> apply_environment(Settings& settings, const Settings_sources& sources) {
    const auto sections = std::make_index_sequence<boost::pfr::tuple_size_v<Settings>>{};
    for (const auto& variable : sources.environment) {
        auto setting = environment_setting(variable, sources.app_name);
        if (!setting.has_value()) {
            continue;
        }
        auto applied = apply_section<Settings>(settings, setting->section, setting->key, setting->value,
                                               variable, sections);
        if (!applied.has_value()) {
            return std::unexpected(applied.error());
        }
    }
    return {};
}

template <class Settings>
std::expected<void, Error> apply_arguments(Settings& settings, const Settings_sources& sources) {
    const auto sections = std::make_index_sequence<boost::pfr::tuple_size_v<Settings>>{};
    for (const auto& argument : sources.arguments) {
        auto setting = argument_setting(argument, sources.app_name);
        if (!setting.has_value()) {
            return std::unexpected(setting.error());
        }
        if (!setting->has_value()) {
            continue;  // not this app's argument: ignored
        }
        const detail::Setting_text& text = **setting;
        auto applied = apply_section<Settings>(settings, text.section, text.key, text.value, argument, sections);
        if (!applied.has_value()) {
            return std::unexpected(applied.error());
        }
    }
    return {};
}

}  // namespace detail

// Defaults (S{}; db.path = data_dir/process_name.db, log.path = data_dir/process_name-log.jsonl) < file <
// environment < arguments; the first refusal stops; an empty db.path or log.path after the layers is invalid.
template <Settings_shape S = Settings>
[[nodiscard]] std::expected<S, Error> parse_settings(const Settings_sources& sources) {
    S settings;
    settings.db.path = sources.data_dir + "/" + sources.process_name + ".db";
    settings.log.path = sources.data_dir + "/" + sources.process_name + "-log.jsonl";
    settings.log.level = Log_level::info;

    if (auto& file_text = sources.file_text; file_text.has_value()) {
        auto from_file = detail::apply_file<S>(settings, file_text.value_or(""), sources);
        if (!from_file.has_value()) {
            return std::unexpected(from_file.error());
        }
    }
    if (auto from_environment = detail::apply_environment<S>(settings, sources); !from_environment.has_value()) {
        return std::unexpected(from_environment.error());
    }
    if (auto from_arguments = detail::apply_arguments<S>(settings, sources); !from_arguments.has_value()) {
        return std::unexpected(from_arguments.error());
    }

    // An empty path is refused after the layers, whatever layer put it there.
    if (settings.db.path.empty()) {
        return std::unexpected(Error{Error_code::invalid, "db.path", "empty path"});
    }
    if (settings.log.path.empty()) {
        return std::unexpected(Error{Error_code::invalid, "log.path", "empty path"});
    }
    return settings;
}

}  // namespace zerox::core