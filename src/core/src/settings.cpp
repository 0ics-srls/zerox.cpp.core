#include <zerox/core/settings.hpp>

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

#include <boost/pfr.hpp>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

namespace zerox::core {
namespace {

std::string lower(std::string_view text) {
    std::string out{text};
    for (char& letter : out) {
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    }
    return out;
}

// The member's value from a JSON value: a string as is, an enum by its declared name.
template <class Member>
std::expected<void, Error> assign_member(Member& member, std::string_view field, const nlohmann::json& value,
                                         std::string_view source) {
    if constexpr (std::is_same_v<Member, std::string>) {
        if (!value.is_string()) {
            return std::unexpected(Error{Error_code::invalid, std::string(field),
                                         std::string(source) + ": expected a string"});
        }
        member = value.get<std::string>();
        return {};
    } else if constexpr (std::is_enum_v<Member>) {
        if (!value.is_string()) {
            return std::unexpected(Error{Error_code::invalid, std::string(field),
                                         std::string(source) + ": expected the enum's name"});
        }
        const auto parsed = magic_enum::enum_cast<Member>(value.get<std::string>());
        if (!parsed.has_value()) {
            return std::unexpected(Error{Error_code::invalid, std::string(field),
                                         std::string(source) + ": not a declared name of the enum"});
        }
        member = *parsed;
        return {};
    } else {
        return std::unexpected(Error{Error_code::invalid, std::string(field), "unsupported member type"});
    }
}

// The member index is known only at runtime; the fold answers for the one I equal to it.
template <class Section, std::size_t I>
std::expected<void, Error> assign_key(Section& section, std::string_view field, const nlohmann::json& value,
                                      std::string_view source) {
    return assign_member(boost::pfr::get<I>(section), field, value, source);
}

template <class Section, std::size_t... Is>
std::expected<void, Error> apply_key(Section& section, std::string_view key, std::string_view field,
                                     const nlohmann::json& value, std::string_view source,
                                     std::index_sequence<Is...>) {
    const auto names = boost::pfr::names_as_array<Section>();
    std::expected<void, Error> result =
        std::unexpected(Error{Error_code::invalid, std::string(field), std::string(source) + ": unknown key"});
    [[maybe_unused]] const bool found =
        ((names[Is] == key && (result = assign_key<Section, Is>(section, field, value, source), true)) || ...);
    return result;
}

template <class Settings, std::size_t I>
std::expected<void, Error> apply_to_section(Settings& settings, std::string_view key, std::string_view field,
                                            const nlohmann::json& value, std::string_view source) {
    using Section = boost::pfr::tuple_element_t<I, Settings>;
    return apply_key(boost::pfr::get<I>(settings), key, field, value, source,
                     std::make_index_sequence<boost::pfr::tuple_size_v<Section>>{});
}

template <class Settings, std::size_t... Is>
std::expected<void, Error> apply_section(Settings& settings, std::string_view section, std::string_view key,
                                         const nlohmann::json& value, std::string_view source,
                                         std::index_sequence<Is...>) {
    const std::string field = std::string(section) + "." + std::string(key);
    const auto names = boost::pfr::names_as_array<Settings>();
    std::expected<void, Error> result =
        std::unexpected(Error{Error_code::invalid, field, std::string(source) + ": unknown section"});
    [[maybe_unused]] const bool found =
        ((names[Is] == section &&
          (result = apply_to_section<Settings, Is>(settings, key, field, value, source), true)) ||
         ...);
    return result;
}

std::expected<Settings, Error> apply_file(Settings& settings, const std::string& file_text,
                                          const Settings_sources& sources) {
    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(file_text);
    } catch (const nlohmann::json::exception& error) {
        return std::unexpected(
            Error{Error_code::invalid, "", sources.file_name + ": " + error.what()});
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

std::expected<void, Error> apply_environment(Settings& settings, const Settings_sources& sources) {
    const auto sections = std::make_index_sequence<boost::pfr::tuple_size_v<Settings>>{};
    const std::string prefix = environment_prefix(sources.app_name);
    for (const auto& variable : sources.environment) {
        if (!variable.starts_with(prefix)) {
            continue;
        }
        const std::string rest = variable.substr(prefix.size());
        const auto separator = rest.find("__");
        if (separator == std::string::npos) {
            continue;
        }
        const auto equals = rest.find('=', separator);
        const std::string section = lower(rest.substr(0, separator));
        const std::string key = lower(rest.substr(
            separator + 2, equals == std::string::npos ? std::string::npos : equals - separator - 2));
        const std::string value =
            equals == std::string::npos ? std::string{} : rest.substr(equals + 1);
        auto applied = apply_section<Settings>(settings, section, key, nlohmann::json(value), variable, sections);
        if (!applied.has_value()) {
            return std::unexpected(applied.error());
        }
    }
    return {};
}

std::expected<void, Error> apply_arguments(Settings& settings, const Settings_sources& sources) {
    const auto sections = std::make_index_sequence<boost::pfr::tuple_size_v<Settings>>{};
    const std::string prefix = argument_prefix(sources.app_name);
    for (const auto& argument : sources.arguments) {
        if (!argument.starts_with(prefix)) {
            continue;
        }
        const std::string rest = argument.substr(prefix.size());
        const auto colon = rest.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        const std::string section = lower(rest.substr(0, colon));
        const std::string key_value = rest.substr(colon + 1);
        const auto equals = key_value.find('=');
        if (equals == std::string::npos) {
            return std::unexpected(Error{Error_code::invalid, section + ".",
                                         argument + ": argument without a value"});
        }
        const std::string key = lower(key_value.substr(0, equals));
        const std::string value = key_value.substr(equals + 1);
        auto applied = apply_section<Settings>(settings, section, key, nlohmann::json(value), argument, sections);
        if (!applied.has_value()) {
            return std::unexpected(applied.error());
        }
    }
    return {};
}

}  // namespace

std::expected<Settings, Error> parse_settings(const Settings_sources& sources) {
    Settings settings;
    settings.db.path = sources.data_dir + "/" + sources.process_name + ".db";
    settings.log.path = sources.data_dir + "/" + sources.process_name + "-log.jsonl";
    settings.log.level = Log_level::info;

    if (auto& file_text = sources.file_text; file_text.has_value()) {
        auto from_file = apply_file(settings, file_text.value_or(""), sources);
        if (!from_file.has_value()) {
            return std::unexpected(from_file.error());
        }
    }
    if (auto from_environment = apply_environment(settings, sources); !from_environment.has_value()) {
        return std::unexpected(from_environment.error());
    }
    if (auto from_arguments = apply_arguments(settings, sources); !from_arguments.has_value()) {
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