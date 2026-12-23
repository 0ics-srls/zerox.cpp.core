#pragma once

#include <boost/pfr.hpp>

#include <array>
#include <concepts>
#include <cstddef>
#include <limits>
#include <string_view>
#include <type_traits>
#include <utility>

#include <zerox/core/field_type.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/unit.hpp>

namespace zerox::core {
namespace detail {

template <class T, std::size_t... Is>
consteval bool every_member_has_a_field_type(std::index_sequence<Is...>) {
    return (Field_member<boost::pfr::tuple_element_t<Is, T>> && ...);
}

}  // namespace detail

struct Field {
    std::string_view description;
    Unit unit = Unit::none;
    double minimum = -std::numeric_limits<double>::infinity();
    double maximum = std::numeric_limits<double>::infinity();
    std::string_view source{};
    double step = 0;  // how finely the number is edited, in the field's unit; 0: none stated
};

// Specialized beside each entity, in its header.
template <class T>
struct Describe;

// A member without its Field does not satisfy Described: the field count must equal the member count,
// every member type must have a Field_type, and the first member is the id.
template <class T>
concept Described = requires {
    { Describe<T>::table } -> std::convertible_to<std::string_view>;
    { Describe<T>::standard() } -> std::same_as<T>;
} && (Describe<T>::fields.size() == boost::pfr::tuple_size_v<T>)
   && std::is_same_v<boost::pfr::tuple_element_t<0, T>, Id>
   && detail::every_member_has_a_field_type<T>(
       std::make_index_sequence<boost::pfr::tuple_size_v<T>>{});

}  // namespace zerox::core