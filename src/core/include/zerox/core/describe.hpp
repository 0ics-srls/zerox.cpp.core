#pragma once

#include <boost/pfr.hpp>

#include <array>
#include <concepts>
#include <limits>
#include <string_view>

#include <zerox/core/unit.hpp>

namespace zerox::core {

struct Field {
    std::string_view description;
    Unit unit = Unit::none;
    double minimum = -std::numeric_limits<double>::infinity();
    double maximum = std::numeric_limits<double>::infinity();
    std::string_view source{};
};

// Specialized beside each entity, in its header.
template <class T>
struct Describe;

// A member without its Field does not satisfy Described: the field count must equal the member count.
template <class T>
concept Described = requires {
    { Describe<T>::table } -> std::convertible_to<std::string_view>;
    { Describe<T>::standard() } -> std::same_as<T>;
} && (Describe<T>::fields.size() == boost::pfr::tuple_size_v<T>);

}  // namespace zerox::core