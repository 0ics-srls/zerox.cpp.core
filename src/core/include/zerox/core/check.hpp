#pragma once

#include <boost/pfr.hpp>

#include <cmath>
#include <concepts>
#include <cstddef>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>

namespace zerox::core {
namespace detail {

// One member: only a double is checked; NaN or outside [minimum, maximum] is invalid.
template <std::size_t I, class T>
[[nodiscard]] std::expected<void, Error> check_one(const T& row) {
    using Member = std::decay_t<decltype(boost::pfr::get<I>(row))>;
    if constexpr (std::is_same_v<Member, double>) {
        const double value = boost::pfr::get<I>(row);
        const Field& field = Describe<T>::fields[I];
        const std::string_view name = boost::pfr::names_as_array<T>()[I];
        if (std::isnan(value) || value < field.minimum || value > field.maximum) {
            return std::unexpected(
                Error{Error_code::invalid, std::string(name),
                      std::format("{} outside [{}, {}]", value, field.minimum, field.maximum)});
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