#pragma once

#include <nlohmann/json.hpp>

#include <magic_enum/magic_enum.hpp>

#include <chrono>
#include <concepts>
#include <cstdint>
#include <expected>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

#include <date/date.h>

#include <boost/algorithm/hex.hpp>

#include <zerox/core/bytes.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/utc_time.hpp>

namespace zerox::core {

// The operator of a condition, as JSON spells it ("=" … "endswith").
enum class Operator {
    equal,
    not_equal,
    less,
    less_or_equal,
    greater,
    greater_or_equal,
    contains,
    starts_with,
    ends_with
};

// Where a member's value lives in the database: SQLite's four storage classes; its NULL is Value's
// monostate. A closed set is an enum, never strings.
enum class Storage { integer, real, text, blob };

// The stored form of a member: SQLite's own (NULL, INTEGER, REAL, TEXT, BLOB). Every member type
// stores as one of them, so the in-memory apply and the SQL compare the same rows.
using Value = std::variant<std::monostate, std::int64_t, double, std::string, Bytes>;

namespace detail {

[[nodiscard]] inline Error invalid(std::string_view field, std::string_view message) {
    return Error{Error_code::invalid, std::string(field), std::string(message)};
}

// SQLite's ordering of storage classes: NULL first, then numbers, then text, then blobs.
[[nodiscard]] inline int storage_rank(const Value& value) {
    return std::visit(
        [](const auto& v) -> int {
            using V = std::remove_cvref_t<decltype(v)>;
            if constexpr (std::is_same_v<V, std::monostate>) {
                return 0;
            } else if constexpr (std::is_same_v<V, std::string>) {
                return 2;
            } else if constexpr (std::is_same_v<V, Bytes>) {
                return 3;
            } else {
                return 1;
            }
        },
        value);
}

}  // namespace detail

// The one table of member types: a member type's storage, nullability and the three crossings between
// a value and its stored form live here, once. A type without a specialization does not satisfy
// Field_member, and Described<T> requires every member to satisfy it.
template <class M>
struct Field_type;

template <>
struct Field_type<Id> {
    static constexpr Storage storage = Storage::integer;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = false;
    [[nodiscard]] static Value stored(const Id& member) { return Value{std::int64_t{member.value}}; }
    [[nodiscard]] static std::expected<Id, Error> from_stored(std::string_view field,
                                                              const Value& stored) {
        const auto* value = std::get_if<std::int64_t>(&stored);
        if (value == nullptr) {
            return std::unexpected(detail::invalid(field, "not an integer"));
        }
        return Id{*value};
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (!json.is_number_integer()) {
            return std::unexpected(detail::invalid(field, "expected an integer"));
        }
        return Value{json.get<std::int64_t>()};
    }
};

template <>
struct Field_type<std::int64_t> {
    static constexpr Storage storage = Storage::integer;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = false;
    [[nodiscard]] static Value stored(const std::int64_t& member) { return Value{member}; }
    [[nodiscard]] static std::expected<std::int64_t, Error> from_stored(std::string_view field,
                                                                        const Value& stored) {
        const auto* value = std::get_if<std::int64_t>(&stored);
        if (value == nullptr) {
            return std::unexpected(detail::invalid(field, "not an integer"));
        }
        return *value;
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (!json.is_number_integer()) {
            return std::unexpected(detail::invalid(field, "expected an integer"));
        }
        return Value{json.get<std::int64_t>()};
    }
};

template <>
struct Field_type<bool> {
    static constexpr Storage storage = Storage::integer;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = false;
    [[nodiscard]] static Value stored(const bool& member) {
        return Value{std::int64_t{member ? 1 : 0}};
    }
    [[nodiscard]] static std::expected<bool, Error> from_stored(std::string_view field,
                                                                const Value& stored) {
        const auto* value = std::get_if<std::int64_t>(&stored);
        if (value == nullptr || *value < 0 || *value > 1) {
            return std::unexpected(detail::invalid(field, "not a boolean stored as 0 or 1"));
        }
        return *value != 0;
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (!json.is_boolean()) {
            return std::unexpected(detail::invalid(field, "expected a boolean"));
        }
        return Value{std::int64_t{json.get<bool>() ? 1 : 0}};
    }
};

template <>
struct Field_type<double> {
    static constexpr Storage storage = Storage::real;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = false;
    [[nodiscard]] static Value stored(const double& member) { return Value{member}; }
    [[nodiscard]] static std::expected<double, Error> from_stored(std::string_view field,
                                                                  const Value& stored) {
        const auto* value = std::get_if<double>(&stored);
        if (value == nullptr) {
            return std::unexpected(detail::invalid(field, "not a number"));
        }
        return *value;
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (!json.is_number()) {
            return std::unexpected(detail::invalid(field, "expected a number"));
        }
        return Value{json.get<double>()};
    }
};

template <>
struct Field_type<std::string> {
    static constexpr Storage storage = Storage::text;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = true;
    [[nodiscard]] static Value stored(const std::string& member) { return Value{member}; }
    [[nodiscard]] static std::expected<std::string, Error> from_stored(std::string_view field,
                                                                       const Value& stored) {
        const auto* value = std::get_if<std::string>(&stored);
        if (value == nullptr) {
            return std::unexpected(detail::invalid(field, "not a string"));
        }
        return *value;
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (!json.is_string()) {
            return std::unexpected(detail::invalid(field, "expected a string"));
        }
        return Value{json.get<std::string>()};
    }
};

// An enum member's value is held as its declared name.
template <class E>
    requires std::is_enum_v<E>
struct Field_type<E> {
    static constexpr Storage storage = Storage::text;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = true;
    [[nodiscard]] static Value stored(const E& member) {
        return Value{std::string{magic_enum::enum_name(member)}};
    }
    [[nodiscard]] static std::expected<E, Error> from_stored(std::string_view field,
                                                             const Value& stored) {
        const auto* name = std::get_if<std::string>(&stored);
        if (name == nullptr) {
            return std::unexpected(detail::invalid(field, "not the enum's name"));
        }
        const auto value = magic_enum::enum_cast<E>(*name);
        if (!value.has_value()) {
            return std::unexpected(detail::invalid(field, "not a declared name of the enum"));
        }
        return *value;
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (!json.is_string()) {
            return std::unexpected(detail::invalid(field, "expected the enum's name"));
        }
        const std::string name = json.get<std::string>();
        if (!magic_enum::enum_cast<E>(name).has_value()) {
            return std::unexpected(detail::invalid(field, "not a declared name of the enum"));
        }
        return Value{std::move(name)};
    }
};

template <>
struct Field_type<Utc_time> {
    static constexpr Storage storage = Storage::integer;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = true;
    [[nodiscard]] static Value stored(const Utc_time& member) {
        return Value{std::int64_t{member.time_since_epoch().count()}};
    }
    [[nodiscard]] static std::expected<Utc_time, Error> from_stored(std::string_view field,
                                                                    const Value& stored) {
        const auto* micros = std::get_if<std::int64_t>(&stored);
        if (micros == nullptr) {
            return std::unexpected(detail::invalid(field, "not an integer"));
        }
        return Utc_time{std::chrono::microseconds{*micros}};
    }
    // An ISO 8601 UTC instant "YYYY-MM-DDTHH:MM:SS[.ffffff]Z", parsed whole: a format mismatch or
    // anything left after the instant is not an ISO 8601 UTC time.
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (!json.is_string()) {
            return std::unexpected(detail::invalid(field, "expected an ISO 8601 UTC time"));
        }
        std::istringstream stream(json.get<std::string>());
        Utc_time parsed{};
        stream >> date::parse("%FT%TZ", parsed);
        if (!stream) {
            return std::unexpected(detail::invalid(field, "expected an ISO 8601 UTC time"));
        }
        stream >> std::ws;
        if (!stream.eof()) {
            return std::unexpected(detail::invalid(field, "expected an ISO 8601 UTC time"));
        }
        return Value{std::int64_t{parsed.time_since_epoch().count()}};
    }
};

// A duration is held as its count, in the unit its type declares: an integral count is SQLite's
// INTEGER, a floating one its REAL.
template <class Rep, class Period>
    requires(std::is_arithmetic_v<Rep> && !std::is_same_v<Rep, bool>)
struct Field_type<std::chrono::duration<Rep, Period>> {
    static constexpr Storage storage = std::is_floating_point_v<Rep> ? Storage::real : Storage::integer;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = false;
    [[nodiscard]] static Value stored(const std::chrono::duration<Rep, Period>& member) {
        if constexpr (std::is_floating_point_v<Rep>) {
            return Value{static_cast<double>(member.count())};
        } else {
            return Value{static_cast<std::int64_t>(member.count())};
        }
    }
    [[nodiscard]] static std::expected<std::chrono::duration<Rep, Period>, Error> from_stored(
        std::string_view field, const Value& stored) {
        if constexpr (std::is_floating_point_v<Rep>) {
            const auto* number = std::get_if<double>(&stored);
            if (number == nullptr) {
                return std::unexpected(detail::invalid(field, "not a number"));
            }
            return std::chrono::duration<Rep, Period>{static_cast<Rep>(*number)};
        } else {
            const auto* count = std::get_if<std::int64_t>(&stored);
            if (count == nullptr) {
                return std::unexpected(detail::invalid(field, "not an integer"));
            }
            const bool in_range =
                *count >= 0
                    ? static_cast<std::uint64_t>(*count) <=
                          static_cast<std::uint64_t>(std::numeric_limits<Rep>::max())
                    : *count >= static_cast<std::int64_t>(std::numeric_limits<Rep>::lowest());
            if (!in_range) {
                return std::unexpected(detail::invalid(field, "out of range"));
            }
            return std::chrono::duration<Rep, Period>{static_cast<Rep>(*count)};
        }
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if constexpr (std::is_floating_point_v<Rep>) {
            if (!json.is_number()) {
                return std::unexpected(detail::invalid(field, "expected a number"));
            }
            return Value{json.get<double>()};
        } else {
            if (!json.is_number_integer()) {
                return std::unexpected(detail::invalid(field, "expected an integer"));
            }
            return Value{json.get<std::int64_t>()};
        }
    }
};

// Raw bytes: SQLite's BLOB. Their JSON and text form is a string of hex digits, two per byte,
// either case, "" the empty blob — SQLite's own text form of a blob (hex(), X'…').
template <>
struct Field_type<Bytes> {
    static constexpr Storage storage = Storage::blob;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = true;
    [[nodiscard]] static Value stored(const Bytes& member) { return Value{member}; }
    [[nodiscard]] static std::expected<Bytes, Error> from_stored(std::string_view field,
                                                                 const Value& stored) {
        const auto* blob = std::get_if<Bytes>(&stored);
        if (blob == nullptr) {
            return std::unexpected(detail::invalid(field, "not a blob"));
        }
        return *blob;
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (!json.is_string()) {
            return std::unexpected(detail::invalid(field, "expected hex digits"));
        }
        try {
            const std::string decoded = boost::algorithm::unhex(json.get<std::string>());
            Bytes bytes;
            bytes.reserve(decoded.size());
            for (const char c : decoded) {
                bytes.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
            }
            return Value{std::move(bytes)};
        } catch (const boost::algorithm::hex_decode_error&) {
            return std::unexpected(detail::invalid(field, "expected hex digits"));
        }
    }
};

template <class M>
struct Field_type<std::optional<M>> {
    static constexpr Storage storage = Field_type<M>::storage;
    static constexpr bool nullable = true;
    static constexpr bool json_is_string = Field_type<M>::json_is_string;
    [[nodiscard]] static Value stored(const std::optional<M>& member) {
        if (!member.has_value()) {
            return Value{std::monostate{}};
        }
        return Field_type<M>::stored(*member);
    }
    [[nodiscard]] static std::expected<std::optional<M>, Error> from_stored(std::string_view field,
                                                                            const Value& stored) {
        if (std::holds_alternative<std::monostate>(stored)) {
            return std::nullopt;
        }
        auto inner = Field_type<M>::from_stored(field, stored);
        if (!inner.has_value()) {
            return std::unexpected(inner.error());
        }
        return std::optional<M>{std::move(*inner)};
    }
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field,
                                                               const nlohmann::json& json) {
        if (json.is_null()) {
            return Value{std::monostate{}};
        }
        return Field_type<M>::from_json(field, json);
    }
};

template <class M>
concept Field_member = requires {
    Field_type<M>::storage;
    Field_type<M>::nullable;
};

// A member's value from its text form (an environment variable, an argument): a type whose JSON form
// is a string reads the text as that string; every other type reads the text as JSON (parse without
// exceptions: a discarded parse is a JSON value from_json refuses). The type's from_json decides; its
// refusal is returned as it is.
template <Field_member M>
[[nodiscard]] std::expected<Value, Error> from_text(std::string_view field, std::string_view text) {
    if constexpr (Field_type<M>::json_is_string) {
        return Field_type<M>::from_json(field, nlohmann::json(std::string(text)));
    } else {
        return Field_type<M>::from_json(field, nlohmann::json::parse(text, nullptr, false));
    }
}

// Ascending order of two stored values, SQLite's: NULL first, then numbers numerically (an integer
// and a real together), then text by bytes. -1, 0 or 1.
[[nodiscard]] inline int order_stored(const Value& left, const Value& right) {
    const int left_rank = detail::storage_rank(left);
    const int right_rank = detail::storage_rank(right);
    if (left_rank != right_rank) {
        return left_rank < right_rank ? -1 : 1;
    }
    // visit instantiates the body for every pair of alternatives; the rank check above keeps the
    // pairs of different classes from ever meeting, and the closing return answers for them.
    return std::visit(
        [](const auto& l, const auto& r) -> int {
            using L = std::remove_cvref_t<decltype(l)>;
            using R = std::remove_cvref_t<decltype(r)>;
            if constexpr (std::is_same_v<L, std::string> && std::is_same_v<R, std::string>) {
                const int order = l.compare(r);
                return order < 0 ? -1 : (order == 0 ? 0 : 1);
            }
            if constexpr (std::is_same_v<L, std::int64_t> && std::is_same_v<R, std::int64_t>) {
                return l < r ? -1 : (r < l ? 1 : 0);
            }
            if constexpr ((std::is_integral_v<L> || std::is_floating_point_v<L>) &&
                          (std::is_integral_v<R> || std::is_floating_point_v<R>)) {
                const double l_number = static_cast<double>(l);
                const double r_number = static_cast<double>(r);
                return l_number < r_number ? -1 : (r_number < l_number ? 1 : 0);
            }
            if constexpr (std::is_same_v<L, Bytes> && std::is_same_v<R, Bytes>) {
                // SQLite's blob order: byte by byte as unsigned values, and a blob that is the
                // start of a longer one comes first (memcmp, then length) — the vector's own
                // three-way comparison over std::byte, which compares unsigned.
                const auto order = l <=> r;
                return order < 0 ? -1 : (order == 0 ? 0 : 1);
            }
            // Two monostates, and the pairs of different classes the rank check keeps apart: equal.
            return 0;
        },
        left,
        right);
}

// The SQL comparison of a column against a condition value for one operator. A monostate condition
// value means IS NULL (equal) / IS NOT NULL (not_equal); a NULL column compared with a value is
// false for every operator. Text operators compare two texts, byte-wise and case-sensitive.
[[nodiscard]] inline bool compare_stored(const Value& column, Operator op, const Value& condition) {
    const bool column_null = std::holds_alternative<std::monostate>(column);
    const bool condition_null = std::holds_alternative<std::monostate>(condition);
    if (condition_null) {
        switch (op) {
            case Operator::equal:
                return column_null;
            case Operator::not_equal:
                return !column_null;
            default:
                return false;
        }
    }
    if (column_null) {
        return false;
    }
    switch (op) {
        case Operator::equal:
            return order_stored(column, condition) == 0;
        case Operator::not_equal:
            return order_stored(column, condition) != 0;
        case Operator::less:
            return order_stored(column, condition) < 0;
        case Operator::less_or_equal:
            return order_stored(column, condition) <= 0;
        case Operator::greater:
            return order_stored(column, condition) > 0;
        case Operator::greater_or_equal:
            return order_stored(column, condition) >= 0;
        case Operator::contains:
        case Operator::starts_with:
        case Operator::ends_with: {
            const auto* left = std::get_if<std::string>(&column);
            const auto* right = std::get_if<std::string>(&condition);
            if (left == nullptr || right == nullptr) {
                return false;
            }
            const std::string_view l{*left};
            const std::string_view r{*right};
            switch (op) {
                case Operator::contains:
                    return l.find(r) != std::string_view::npos;
                case Operator::starts_with:
                    return l.starts_with(r);
                case Operator::ends_with:
                    return l.ends_with(r);
                default:
                    return false;
            }
        }
    }
}

}  // namespace zerox::core