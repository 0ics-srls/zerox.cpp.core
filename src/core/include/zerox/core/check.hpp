#pragma once

#include <boost/pfr.hpp>

#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>

namespace zerox::core {
namespace detail {

// One value against its field's limits: NaN or outside [minimum, maximum] is invalid.
[[nodiscard]] inline std::expected<void, Error> check_against(const Field& field, std::string_view name,
                                                              double value) {
    if (std::isnan(value) || value < field.minimum || value > field.maximum) {
        return std::unexpected(
            Error{Error_code::invalid, std::string(name),
                  std::format("{} outside [{}, {}]", value, field.minimum, field.maximum)});
    }
    return {};
}

// One member: a double or an integer — or an optional holding one — is checked against its field's
// limits; an empty optional holds nothing to check.
template <std::size_t I, class T>
[[nodiscard]] std::expected<void, Error> check_one(const T& row) {
    using Member = std::decay_t<decltype(boost::pfr::get<I>(row))>;
    if constexpr (std::is_same_v<Member, double> || std::is_same_v<Member, std::int64_t>) {
        const Field& field = Describe<T>::fields[I];
        const std::string_view name = boost::pfr::names_as_array<T>()[I];
        if (auto result = check_against(field, name, static_cast<double>(boost::pfr::get<I>(row)));
            !result.has_value()) {
            return result;
        }
    } else if constexpr (requires { typename Member::value_type; }) {
        if constexpr (std::is_same_v<typename Member::value_type, double> ||
                      std::is_same_v<typename Member::value_type, std::int64_t>) {
            if (const auto& held = boost::pfr::get<I>(row); held.has_value()) {
                const Field& field = Describe<T>::fields[I];
                const std::string_view name = boost::pfr::names_as_array<T>()[I];
                if (auto result =
                        check_against(field, name, static_cast<double>(*held)); !result.has_value()) {
                    return result;
                }
            }
        }
    }
    return {};
}

// Members in struct order; the first one out of range wins.
template <std::size_t I, class T>
[[nodiscard]] std::expected<void, Error> check_row(const T& row) {
    if constexpr (I < boost::pfr::tuple_size_v<T>) {
        if (auto result = check_one<I>(row); !result.has_value()) {
            return result;
        }
        return check_row<I + 1>(row);
    } else {
        return {};
    }
}

}  // namespace detail

template <Described T>
[[nodiscard]] std::expected<void, Error> check(const T& row) {
    return detail::check_row<0>(row);
}

}  // namespace zerox::core