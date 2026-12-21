#include <zerox/core/settings.hpp>

#include <cctype>
#include <string>
#include <string_view>
#include <utility>

namespace zerox::core::detail {
namespace {

std::string lower(std::string_view text) {
    std::string out{text};
    for (char& letter : out) {
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    }
    return out;
}

}  // namespace

std::optional<Setting_text> environment_setting(std::string_view variable, std::string_view app_name) {
    const std::string prefix = environment_prefix(app_name);
    if (!variable.starts_with(prefix)) {
        return std::nullopt;
    }
    const std::string rest{variable.substr(prefix.size())};
    const auto separator = rest.find("__");
    if (separator == std::string::npos) {
        return std::nullopt;
    }
    const auto equals = rest.find('=', separator);
    Setting_text setting;
    setting.section = lower(rest.substr(0, separator));
    setting.key = lower(rest.substr(
        separator + 2, equals == std::string::npos ? std::string::npos : equals - separator - 2));
    setting.value = equals == std::string::npos ? std::string{} : rest.substr(equals + 1);
    return setting;
}

std::expected<std::optional<Setting_text>, Error> argument_setting(std::string_view argument,
                                                                   std::string_view app_name) {
    const std::string prefix = argument_prefix(app_name);
    if (!argument.starts_with(prefix)) {
        return std::nullopt;
    }
    const std::string rest{argument.substr(prefix.size())};
    const auto colon = rest.find(':');
    if (colon == std::string::npos) {
        return std::nullopt;
    }
    const std::string section = lower(rest.substr(0, colon));
    const std::string key_value = rest.substr(colon + 1);
    const auto equals = key_value.find('=');
    if (equals == std::string::npos) {
        return std::unexpected(
            Error{Error_code::invalid, section + ".", std::string(argument) + ": argument without a value"});
    }
    Setting_text setting;
    setting.section = section;
    setting.key = lower(key_value.substr(0, equals));
    setting.value = key_value.substr(equals + 1);
    return setting;
}

}  // namespace zerox::core::detail