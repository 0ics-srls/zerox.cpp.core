#pragma once

// The one place C ⇄ record: the conversions are derived by member name from PFR, never written per
// type. By member: Id ⇄ int64_t; int64_t ⇄ int64_t; bool ⇄ bool; double ⇄ double; std::string ⇄ any
// C struct with a char text[N] member; Utc_time ⇄ int64_t microseconds since 1970 UTC; enum ⇄ the C
// enum by position; optional<M> ⇄ a C struct with has_value and the inner member's C type;
// duration ⇄ its count (int64_t for an integral Rep, double for a floating one); Bytes ⇄ a C struct
// with an unsigned char data[N] buffer and a size. The shape is checked at compile time: same member
// count, same names in order, and every C enumerator's name ends with the core enumerator's name
// upper-cased.

#include <boost/pfr.hpp>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <zerox/core/bytes.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/utc_time.hpp>

namespace zerox::facade {

// A C struct that carries a name as a fixed char buffer: its text member is the buffer, its size the
// capacity.
template <class C>
concept C_name = std::is_array_v<std::remove_cvref_t<decltype(std::declval<C&>().text)>> &&
                 std::is_same_v<std::remove_cv_t<std::remove_extent_t<std::remove_cvref_t<decltype(std::declval<C&>().text)>>>,
                                char>;

// A C struct that carries an optional member: has_value says whether value holds one.
template <class C>
concept C_optional = requires(C c) {
    { c.has_value } -> std::convertible_to<bool>;
    c.value;
};

// A C struct that carries bytes in a fixed buffer: data is the buffer, its size the capacity; size
// the count.
template <class C>
concept C_bytes =
    std::is_array_v<std::remove_cvref_t<decltype(std::declval<C&>().data)>> &&
    std::is_same_v<std::remove_cv_t<std::remove_extent_t<std::remove_cvref_t<decltype(std::declval<C&>().data)>>>,
                   unsigned char> &&
    requires(C c) {
        { c.size } -> std::convertible_to<std::size_t>;
    };

// A C caller may put any integer in a C enum, and loading one that holds a value outside its declared set
// is undefined: its bytes are read as the integer they are, and the caller checks the range.
template <class C>
    requires std::is_enum_v<C>
[[nodiscard]] std::underlying_type_t<C> raw_value(const C& value) noexcept {
    std::underlying_type_t<C> raw{};
    static_assert(sizeof(raw) == sizeof(C));
    std::memcpy(&raw, &value, sizeof(raw));
    return raw;
}

namespace detail {

template <class T, std::size_t I>
using member_of = std::remove_cvref_t<decltype(boost::pfr::get<I>(std::declval<T&>()))>;

template <class>
struct is_optional : std::false_type {};
template <class T>
struct is_optional<std::optional<T>> : std::true_type {};

template <class>
struct is_duration : std::false_type {};
template <class Rep, class Period>
struct is_duration<std::chrono::duration<Rep, Period>> : std::true_type {};

consteval std::string uppercased(std::string_view name) {
    std::string made;
    for (const char c : name) {
        made += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
    }
    return made;
}

// Every C enumerator's name ends with the core enumerator's name upper-cased: MY_HAND_RIGHT ⇄ right.
template <class E, class C_enum>
consteval bool enum_names_match() {
    constexpr auto core_names = magic_enum::enum_names<E>();
    constexpr auto c_names = magic_enum::enum_names<C_enum>();
    if constexpr (core_names.size() != c_names.size()) {
        return false;
    } else {
        bool match = true;
        for (std::size_t i = 0; i < core_names.size(); ++i) {
            const std::string expected = uppercased(core_names[i]);
            const std::string_view c_name = c_names[i];
            match = match && c_name.size() >= expected.size() &&
                    c_name.substr(c_name.size() - expected.size()) == expected;
        }
        return match;
    }
}

// The C struct carries the record's members: same count, same names, in order.
template <class Record, class C_row>
consteval bool shape_matches() {
    constexpr auto record_names = boost::pfr::names_as_array<Record>();
    constexpr auto c_names = boost::pfr::names_as_array<C_row>();
    if constexpr (record_names.size() != c_names.size()) {
        return false;
    } else {
        for (std::size_t i = 0; i < record_names.size(); ++i) {
            if (record_names[i] != c_names[i]) {
                return false;
            }
        }
        return true;
    }
}

// Id ⇄ int64_t, int64_t ⇄ int64_t, bool ⇄ bool, double ⇄ double, std::string ⇄ the C name struct
// (truncated, its end inside the buffer), Utc_time ⇄ int64_t microseconds since 1970 UTC, enum ⇄ the
// C enum by position, optional<M> ⇄ the C optional (has_value, then the inner member), duration ⇄ its
// count, Bytes ⇄ the C blob struct (at most N bytes copied, size the whole count — snprintf's rule).
template <class M, class C>
[[nodiscard]] C to_c_member(const M& value) {
    if constexpr (std::is_same_v<M, zerox::core::Id>) {
        return static_cast<C>(value.value);
    } else if constexpr (std::is_same_v<M, std::int64_t> || std::is_same_v<M, bool> ||
                         std::is_same_v<M, double>) {
        return static_cast<C>(value);
    } else if constexpr (std::is_same_v<M, std::string>) {
        static_assert(C_name<C>, "the C name member is a struct with a char text[N] member");
        constexpr std::size_t buffer = sizeof(std::remove_reference_t<decltype(std::declval<C&>().text)>);
        C name{};
        const std::size_t shown = std::min(value.size(), buffer - 1);
        std::memcpy(name.text, value.data(), shown);
        name.text[shown] = '\0';
        return name;
    } else if constexpr (std::is_same_v<M, zerox::core::Utc_time>) {
        return static_cast<C>(value.time_since_epoch().count());
    } else if constexpr (std::is_enum_v<M>) {
        static_assert(enum_names_match<M, C>(), "the C enum's names must end with the core's, upper-cased");
        return static_cast<C>(magic_enum::enum_index(value).value_or(0));
    } else if constexpr (is_duration<M>::value) {
        return static_cast<C>(value.count());
    } else if constexpr (std::is_same_v<M, zerox::core::Bytes>) {
        static_assert(C_bytes<C>, "the C blob member is a struct with an unsigned char data[N] buffer and a size");
        constexpr std::size_t buffer =
            sizeof(std::remove_reference_t<decltype(std::declval<C&>().data)>);
        C made{};
        const std::size_t shown = std::min(value.size(), buffer);
        for (std::size_t i = 0; i < shown; ++i) {
            made.data[i] = static_cast<unsigned char>(value[i]);
        }
        made.size = value.size();
        return made;
    } else if constexpr (is_optional<M>::value) {
        static_assert(C_optional<C>, "the C optional member is a struct with has_value and value");
        using Inner = typename M::value_type;
        using C_inner = std::remove_cvref_t<decltype(std::declval<C&>().value)>;
        C made{};
        if (value.has_value()) {
            made.has_value = true;
            made.value = to_c_member<Inner, C_inner>(*value);
        }
        return made;
    } else {
        static_assert(sizeof(M) == 0, "unsupported member type");
    }
}

// The reverse, with the refusals: a name without its end inside the buffer, an enum member holding a
// value outside the declared set (a C caller may put any integer there); an optional whose has_value
// is false reads as nullopt and ignores its value.
template <class M, class C>
[[nodiscard]] std::expected<M, zerox::core::Error> from_c_member(std::string_view field, const C& value) {
    if constexpr (std::is_same_v<M, zerox::core::Id>) {
        return zerox::core::Id{static_cast<std::int64_t>(value)};
    } else if constexpr (std::is_same_v<M, std::int64_t>) {
        return static_cast<std::int64_t>(value);
    } else if constexpr (std::is_same_v<M, bool>) {
        return static_cast<bool>(value);
    } else if constexpr (std::is_same_v<M, double>) {
        return static_cast<double>(value);
    } else if constexpr (std::is_same_v<M, std::string>) {
        static_assert(C_name<C>, "the C name member is a struct with a char text[N] member");
        constexpr std::size_t buffer = sizeof(std::remove_reference_t<decltype(std::declval<C&>().text)>);
        const void* const end = std::memchr(value.text, '\0', buffer);
        if (end == nullptr) {
            return std::unexpected(
                zerox::core::Error{zerox::core::Error_code::invalid, std::string(field), "no end inside the buffer"});
        }
        return std::string(value.text,
                           static_cast<std::size_t>(static_cast<const char*>(end) - value.text));
    } else if constexpr (std::is_same_v<M, zerox::core::Utc_time>) {
        return zerox::core::Utc_time{
            std::chrono::microseconds{static_cast<std::int64_t>(value)}};
    } else if constexpr (std::is_enum_v<M>) {
        static_assert(enum_names_match<M, C>(), "the C enum's names must end with the core's, upper-cased");
        const auto raw = raw_value(value);
        if (raw < 0 ||
            raw >= static_cast<std::underlying_type_t<C>>(magic_enum::enum_count<M>())) {
            return std::unexpected(
                zerox::core::Error{zerox::core::Error_code::invalid, std::string(field), "outside the declared set"});
        }
        return static_cast<M>(raw);
    } else if constexpr (is_duration<M>::value) {
        return M{static_cast<typename M::rep>(value)};
    } else if constexpr (std::is_same_v<M, zerox::core::Bytes>) {
        static_assert(C_bytes<C>, "the C blob member is a struct with an unsigned char data[N] buffer and a size");
        constexpr std::size_t buffer =
            sizeof(std::remove_reference_t<decltype(std::declval<C&>().data)>);
        if (value.size > buffer) {
            return std::unexpected(zerox::core::Error{zerox::core::Error_code::invalid, std::string(field),
                                                      "size beyond the buffer"});
        }
        zerox::core::Bytes bytes;
        bytes.reserve(value.size);
        for (std::size_t i = 0; i < value.size; ++i) {
            bytes.push_back(static_cast<std::byte>(value.data[i]));
        }
        return bytes;
    } else if constexpr (is_optional<M>::value) {
        static_assert(C_optional<C>, "the C optional member is a struct with has_value and value");
        if (!value.has_value) {
            return std::nullopt;
        }
        using Inner = typename M::value_type;
        using C_inner = std::remove_cvref_t<decltype(std::declval<C&>().value)>;
        return from_c_member<Inner, C_inner>(field, value.value);
    } else {
        static_assert(sizeof(M) == 0, "unsupported member type");
    }
}

template <class Record, class C_row, std::size_t... Is>
void to_c_row(const Record& record, C_row& row, std::index_sequence<Is...> /*members*/) {
    ((boost::pfr::get<Is>(row) =
          to_c_member<member_of<Record, Is>, member_of<C_row, Is>>(boost::pfr::get<Is>(record))),
     ...);
}

// One member: read the C value into the record's member, or the first refusal stops the row.
template <class Record, class C_row, std::size_t I>
std::expected<void, zerox::core::Error> convert_one(const C_row& row, Record& record) {
    auto value = from_c_member<member_of<Record, I>, member_of<C_row, I>>(
        boost::pfr::names_as_array<Record>().at(I), boost::pfr::get<I>(row));
    if (!value.has_value()) return std::unexpected(value.error());
    boost::pfr::get<I>(record) = *value;
    return {};
}

// Members in struct order; the first refusal stops the row, the ones before it are in.
template <class Record, class C_row, std::size_t I>
std::expected<Record, zerox::core::Error> from_c_row(const C_row& row, Record& record) {
    if constexpr (I < boost::pfr::tuple_size_v<Record>) {
        if (auto checked = convert_one<Record, C_row, I>(row, record); !checked.has_value()) {
            return std::unexpected(checked.error());
        }
        return from_c_row<Record, C_row, I + 1>(row, record);
    } else {
        return record;
    }
}

}  // namespace detail

template <class Record, class C_row>
[[nodiscard]] C_row to_c(const Record& record) {
    static_assert(detail::shape_matches<Record, C_row>(),
                  "the C struct must carry the record's members, by name and order");
    C_row row{};
    detail::to_c_row<Record, C_row>(record, row, std::make_index_sequence<boost::pfr::tuple_size_v<Record>>{});
    return row;
}

template <class Record, class C_row>
[[nodiscard]] std::expected<Record, zerox::core::Error> from_c(const C_row& row) {
    static_assert(detail::shape_matches<Record, C_row>(),
                  "the C struct must carry the record's members, by name and order");
    Record record{};
    return detail::from_c_row<Record, C_row, 0>(row, record);
}

}  // namespace zerox::facade