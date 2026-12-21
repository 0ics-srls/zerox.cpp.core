#pragma once

#include <nlohmann/json.hpp>

#include <boost/pfr.hpp>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>

namespace zerox::core {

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

// An enum member's value is held as its declared name (a string).
using Value = std::variant<Id, double, std::string>;

// member is the member's index in T (PFR), never a name from input.
struct Condition {
    std::size_t member;
    Operator op;
    Value value;
};

enum class Junction { all_of, any_of };

// A node: one condition, or a group of filters joined by the junction, optionally negated (["!", group]).
struct Filter {
    std::optional<Condition> condition{};
    Junction junction = Junction::all_of;
    bool negated = false;
    std::vector<Filter> children{};
};

struct Sort_key {
    std::size_t member;
    bool descending = false;
};

// The query of a read: filter, sort, skip, take, total.
struct Load_options {
    std::optional<Filter> filter{};
    std::vector<Sort_key> sort{};
    std::int64_t skip = 0;
    std::optional<std::int64_t> take{};
    bool require_total_count = false;
};

// The most rows one read by query returns: a list is read in pages (branches/data.md 7).
inline constexpr std::int64_t max_page_size = 1000;

// The rows a query reads: its take, or one page of max_page_size when it has none.
[[nodiscard]] constexpr std::int64_t page_of(const Load_options& options) noexcept {
    return options.take.value_or(max_page_size);
}

template <class T>
struct Loaded {
    std::vector<T> rows;
    std::optional<std::int64_t> total;
};

namespace detail {

inline std::optional<Operator> operator_from_json(std::string_view name) {
    static constexpr std::pair<std::string_view, Operator> table[] = {
        {"=", Operator::equal},           {"<>", Operator::not_equal},
        {"<", Operator::less},            {"<=", Operator::less_or_equal},
        {">", Operator::greater},         {">=", Operator::greater_or_equal},
        {"contains", Operator::contains}, {"startswith", Operator::starts_with},
        {"endswith", Operator::ends_with},
    };
    for (const auto& [json_name, op] : table) {
        if (json_name == name) {
            return op;
        }
    }
    return std::nullopt;
}

inline bool is_text_operator(Operator op) {
    return op == Operator::contains || op == Operator::starts_with || op == Operator::ends_with;
}

// The member's index by name, from PFR's names; nothing else names a member.
template <class T>
std::optional<std::size_t> member_index(std::string_view name) {
    const auto names = boost::pfr::names_as_array<T>();
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == name) {
            return i;
        }
    }
    return std::nullopt;
}

// A JSON value read for the member's type: Id <- integer, double <- number, string <- string,
// enum <- a string magic_enum accepts, kept as its declared name.
template <class Member>
std::expected<Value, Error> parse_value(std::string_view field, const nlohmann::json& json) {
    if constexpr (std::is_same_v<Member, Id>) {
        if (!json.is_number_integer()) {
            return std::unexpected(Error{Error_code::invalid, std::string(field), "expected an integer"});
        }
        return Value{Id{json.get<std::int64_t>()}};
    } else if constexpr (std::is_same_v<Member, double>) {
        if (!json.is_number()) {
            return std::unexpected(Error{Error_code::invalid, std::string(field), "expected a number"});
        }
        return Value{json.get<double>()};
    } else if constexpr (std::is_same_v<Member, std::string>) {
        if (!json.is_string()) {
            return std::unexpected(Error{Error_code::invalid, std::string(field), "expected a string"});
        }
        return Value{json.get<std::string>()};
    } else if constexpr (std::is_enum_v<Member>) {
        if (!json.is_string()) {
            return std::unexpected(Error{Error_code::invalid, std::string(field), "expected the enum's name"});
        }
        const std::string name = json.get<std::string>();
        if (!magic_enum::enum_cast<Member>(name).has_value()) {
            return std::unexpected(Error{Error_code::invalid, std::string(field), "not a declared name of the enum"});
        }
        return Value{name};
    } else {
        return std::unexpected(Error{Error_code::invalid, std::string(field), "unsupported member type"});
    }
}

template <class T>
std::expected<Filter, Error> parse_node(const nlohmann::json& node);

// ["field", "op", value] for member I: the field is known here, the operator and the value are not.
template <std::size_t I, class T>
std::expected<Filter, Error> parse_condition_for(std::string_view field, std::string_view op_name,
                                                 const nlohmann::json& value_json) {
    using Member = boost::pfr::tuple_element_t<I, T>;
    const auto op = operator_from_json(op_name);
    if (!op.has_value()) {
        return std::unexpected(Error{Error_code::invalid, std::string(field), "not an operator"});
    }
    if (is_text_operator(*op) && !std::is_same_v<Member, std::string>) {
        return std::unexpected(
            Error{Error_code::invalid, std::string(field), "a text operator needs a string member"});
    }
    auto value = parse_value<Member>(field, value_json);
    if (!value.has_value()) {
        return std::unexpected(value.error());
    }
    Filter filter;
    filter.condition = Condition{I, *op, std::move(*value)};
    return filter;
}

// The member index is known only at runtime; the fold answers for the one I equal to it.
template <class T, std::size_t... Is>
std::expected<Filter, Error> parse_condition(std::string_view field, std::string_view op_name,
                                             const nlohmann::json& value_json, std::size_t member,
                                             std::index_sequence<Is...>) {
    std::expected<Filter, Error> result =
        std::unexpected(Error{Error_code::invalid, std::string(field), "not a member of the record"});
    [[maybe_unused]] const bool found =
        ((member == Is && (result = parse_condition_for<Is, T>(field, op_name, value_json), true)) || ...);
    return result;
}

template <class T>
std::expected<Filter, Error> parse_group(const nlohmann::json& node) {
    // Odd positions are junction strings; a group whose odd positions are not all strings is a plain
    // list of filters, an and (DevExtreme's default).
    bool alternating = !node.empty();
    for (std::size_t position = 1; position < node.size(); position += 2) {
        if (!node[position].is_string()) {
            alternating = false;
            break;
        }
    }
    Filter group;
    if (!alternating) {
        for (std::size_t position = 0; position < node.size(); ++position) {
            auto child = parse_node<T>(node[position]);
            if (!child.has_value()) {
                return std::unexpected(child.error());
            }
            group.children.push_back(std::move(*child));
        }
        return group;
    }
    bool junction_seen = false;
    for (std::size_t position = 0; position < node.size(); position += 2) {
        auto child = parse_node<T>(node[position]);
        if (!child.has_value()) {
            return std::unexpected(child.error());
        }
        group.children.push_back(std::move(*child));
        if (position + 1 >= node.size()) {
            break;
        }
        const std::string junction_name = node[position + 1].get<std::string>();
        Junction junction = Junction::all_of;
        if (junction_name == "and") {
            junction = Junction::all_of;
        } else if (junction_name == "or") {
            junction = Junction::any_of;
        } else {
            return std::unexpected(Error{Error_code::invalid, "filter", "unknown junction"});
        }
        if (junction_seen && group.junction != junction) {
            return std::unexpected(Error{Error_code::invalid, "filter", "mixed junctions in one group"});
        }
        group.junction = junction;
        junction_seen = true;
    }
    return group;
}

template <class T>
std::expected<Filter, Error> parse_node(const nlohmann::json& node) {
    if (!node.is_array()) {
        return std::unexpected(Error{Error_code::invalid, "filter", "a filter node is not an array"});
    }
    if (node.size() == 2 && node[0].is_string() && node[0].get<std::string>() == "!") {
        auto child = parse_node<T>(node[1]);
        if (!child.has_value()) {
            return std::unexpected(child.error());
        }
        Filter filter;
        filter.negated = true;
        filter.children.push_back(std::move(*child));
        return filter;
    }
    if (node.size() == 3 && node[0].is_string() && node[1].is_string()) {
        const std::string field = node[0].get<std::string>();
        const auto member = member_index<T>(field);
        if (!member.has_value()) {
            return std::unexpected(Error{Error_code::invalid, field, "not a member of the record"});
        }
        return parse_condition<T>(field, node[1].get<std::string>(), node[2], *member,
                                  std::make_index_sequence<boost::pfr::tuple_size_v<T>>{});
    }
    return parse_group<T>(node);
}

template <class T>
std::expected<std::vector<Sort_key>, Error> parse_sort(const nlohmann::json& json) {
    if (!json.is_array()) {
        return std::unexpected(Error{Error_code::invalid, "sort", "sort is not an array"});
    }
    std::vector<Sort_key> keys;
    for (const auto& entry : json) {
        if (!entry.is_object()) {
            return std::unexpected(Error{Error_code::invalid, "sort", "a sort entry is not an object"});
        }
        if (!entry.contains("selector") || !entry["selector"].is_string()) {
            return std::unexpected(Error{Error_code::invalid, "sort", "a sort entry has no selector"});
        }
        const std::string selector = entry["selector"].get<std::string>();
        const auto member = member_index<T>(selector);
        if (!member.has_value()) {
            return std::unexpected(Error{Error_code::invalid, selector, "not a member of the record"});
        }
        bool descending = false;
        if (entry.contains("desc")) {
            if (!entry["desc"].is_boolean()) {
                return std::unexpected(Error{Error_code::invalid, "sort", "desc is not a boolean"});
            }
            descending = entry["desc"].get<bool>();
        }
        keys.push_back(Sort_key{.member = *member, .descending = descending});
    }
    return keys;
}

// The value's alternative against the member's type: Id <-> Id, double <-> double, string <-> string,
// enum <-> a string holding a declared name.
template <class Member>
bool value_matches_member(const Value& value) {
    if constexpr (std::is_same_v<Member, Id>) {
        return std::holds_alternative<Id>(value);
    } else if constexpr (std::is_same_v<Member, double>) {
        return std::holds_alternative<double>(value);
    } else if constexpr (std::is_same_v<Member, std::string>) {
        return std::holds_alternative<std::string>(value);
    } else if constexpr (std::is_enum_v<Member>) {
        if (!std::holds_alternative<std::string>(value)) {
            return false;
        }
        return magic_enum::enum_cast<Member>(std::get<std::string>(value)).has_value();
    } else {
        return false;
    }
}

template <std::size_t I, class T>
bool condition_is_valid(const Condition& condition) {
    using Member = boost::pfr::tuple_element_t<I, T>;
    if (!value_matches_member<Member>(condition.value)) {
        return false;
    }
    return !is_text_operator(condition.op) || std::is_same_v<Member, std::string>;
}

template <class T, std::size_t... Is>
bool condition_index_is_valid(const Condition& condition, std::index_sequence<Is...>) {
    if (condition.member >= boost::pfr::tuple_size_v<T>) {
        return false;
    }
    bool valid = false;
    [[maybe_unused]] const bool found =
        ((condition.member == Is && (valid = condition_is_valid<Is, T>(condition), true)) || ...);
    return valid;
}

template <class T>
std::expected<void, Error> validate_filter(const Filter& filter) {
    if (filter.condition.has_value() &&
        !condition_index_is_valid<T>(*filter.condition,
                                     std::make_index_sequence<boost::pfr::tuple_size_v<T>>{})) {
        return std::unexpected(Error{Error_code::invalid, "filter",
                                     "the condition does not match a member of the record"});
    }
    for (const auto& child : filter.children) {
        if (auto result = validate_filter<T>(child); !result.has_value()) {
            return result;
        }
    }
    return {};
}

// Comparisons, the way SQLite compares them: numbers and ids numerically, strings and enum names by
// bytes (BINARY); contains / starts_with / ends_with byte-wise and case-sensitive.
template <class N>
bool compare_numbers(const N& left, const N& right, Operator op) {
    switch (op) {
        case Operator::equal:
            return left == right;
        case Operator::not_equal:
            return left != right;
        case Operator::less:
            return left < right;
        case Operator::less_or_equal:
            return left <= right;
        case Operator::greater:
            return left > right;
        case Operator::greater_or_equal:
            return left >= right;
        case Operator::contains:
        case Operator::starts_with:
        case Operator::ends_with:
            return false;
    }
}

inline bool compare_text(std::string_view left, std::string_view right, Operator op) {
    switch (op) {
        case Operator::equal:
            return left == right;
        case Operator::not_equal:
            return left != right;
        case Operator::less:
            return left < right;
        case Operator::less_or_equal:
            return left <= right;
        case Operator::greater:
            return left > right;
        case Operator::greater_or_equal:
            return left >= right;
        case Operator::contains:
            return left.find(right) != std::string_view::npos;
        case Operator::starts_with:
            return left.starts_with(right);
        case Operator::ends_with:
            return left.ends_with(right);
    }
}

template <class Member>
bool matches_member(const Member& member, const Condition& condition) {
    if constexpr (std::is_same_v<Member, Id>) {
        return compare_numbers(member.value, std::get<Id>(condition.value).value, condition.op);
    } else if constexpr (std::is_same_v<Member, double>) {
        return compare_numbers(member, std::get<double>(condition.value), condition.op);
    } else if constexpr (std::is_same_v<Member, std::string>) {
        return compare_text(member, std::get<std::string>(condition.value), condition.op);
    } else if constexpr (std::is_enum_v<Member>) {
        return compare_text(magic_enum::enum_name(member), std::get<std::string>(condition.value),
                            condition.op);
    } else {
        return false;
    }
}

template <class T, std::size_t... Is>
bool matches_member_at(const T& row, const Condition& condition, std::index_sequence<Is...>) {
    bool matched = false;
    [[maybe_unused]] const bool found = ((condition.member == Is &&
                                          (matched = matches_member(boost::pfr::get<Is>(row), condition),
                                           true)) || ...);
    return matched;
}

template <class T>
bool node_matches(const T& row, const Filter& filter);

template <class T>
bool group_matches(const T& row, const Filter& filter) {
    if (filter.children.empty()) {
        return filter.junction == Junction::all_of;
    }
    if (filter.junction == Junction::all_of) {
        for (const auto& child : filter.children) {
            if (!node_matches(row, child)) {
                return false;
            }
        }
        return true;
    }
    for (const auto& child : filter.children) {
        if (node_matches(row, child)) {
            return true;
        }
    }
    return false;
}

template <class T>
bool node_matches(const T& row, const Filter& filter) {
    const bool matched = filter.condition.has_value()
                             ? matches_member_at(row, *filter.condition,
                                                  std::make_index_sequence<boost::pfr::tuple_size_v<T>>{})
                             : group_matches(row, filter);
    return filter.negated ? !matched : matched;
}

template <class N>
int order_of(const N& left, const N& right) {
    if (left < right) {
        return -1;
    }
    if (right < left) {
        return 1;
    }
    return 0;
}

inline int compare_text_order(std::string_view left, std::string_view right) {
    const int order = left.compare(right);
    return order < 0 ? -1 : (order == 0 ? 0 : 1);
}

template <class Member>
int compare_members(const Member& left, const Member& right) {
    if constexpr (std::is_same_v<Member, Id>) {
        return order_of(left.value, right.value);
    } else if constexpr (std::is_same_v<Member, double>) {
        return order_of(left, right);
    } else if constexpr (std::is_same_v<Member, std::string>) {
        return compare_text_order(left, right);
    } else if constexpr (std::is_enum_v<Member>) {
        return compare_text_order(magic_enum::enum_name(left), magic_enum::enum_name(right));
    } else {
        return 0;
    }
}

template <class T, std::size_t... Is>
int compare_members_at(const T& left, const T& right, std::size_t index, std::index_sequence<Is...>) {
    int order = 0;
    [[maybe_unused]] const bool found = ((index == Is && (order = compare_members(
                                                              boost::pfr::get<Is>(left),
                                                              boost::pfr::get<Is>(right)),
                                                          true)) || ...);
    return order;
}

}  // namespace detail

template <Described T>
[[nodiscard]] std::expected<Load_options, Error> parse_load_options(std::string_view json) {
    const nlohmann::json parsed = nlohmann::json::parse(json, nullptr, false);
    if (parsed.is_discarded()) {
        return std::unexpected(Error{Error_code::invalid, "", "the query is not JSON"});
    }
    if (!parsed.is_object()) {
        return std::unexpected(Error{Error_code::invalid, "", "the query is not an object"});
    }
    Load_options options;
    if (parsed.contains("filter")) {
        auto filter = detail::parse_node<T>(parsed["filter"]);
        if (!filter.has_value()) {
            return std::unexpected(filter.error());
        }
        options.filter = std::move(*filter);
    }
    if (parsed.contains("sort")) {
        auto sort = detail::parse_sort<T>(parsed["sort"]);
        if (!sort.has_value()) {
            return std::unexpected(sort.error());
        }
        options.sort = std::move(*sort);
    }
    if (parsed.contains("skip")) {
        const nlohmann::json& skip = parsed["skip"];
        if (!skip.is_number_integer()) {
            return std::unexpected(Error{Error_code::invalid, "skip", "skip is not an integer"});
        }
        options.skip = skip.get<std::int64_t>();
        if (options.skip < 0) {
            return std::unexpected(Error{Error_code::invalid, "skip", "skip is negative"});
        }
    }
    if (parsed.contains("take")) {
        const nlohmann::json& take = parsed["take"];
        if (!take.is_number_integer()) {
            return std::unexpected(Error{Error_code::invalid, "take", "take is not an integer"});
        }
        options.take = take.get<std::int64_t>();
        if (*options.take <= 0) {
            return std::unexpected(Error{Error_code::invalid, "take", "take is not positive"});
        }
    }
    if (parsed.contains("requireTotalCount")) {
        const nlohmann::json& total = parsed["requireTotalCount"];
        if (!total.is_boolean()) {
            return std::unexpected(
                Error{Error_code::invalid, "requireTotalCount", "requireTotalCount is not a boolean"});
        }
        options.require_total_count = total.get<bool>();
    }
    return options;
}

template <Described T>
[[nodiscard]] std::expected<void, Error> validate(const Load_options& options) {
    if (options.skip < 0) {
        return std::unexpected(Error{Error_code::invalid, "skip", "skip is negative"});
    }
    if (options.take.has_value() && *options.take <= 0) {
        return std::unexpected(Error{Error_code::invalid, "take", "take is not positive"});
    }
    if (options.take.has_value() && *options.take > max_page_size) {
        return std::unexpected(
            Error{Error_code::invalid, "take", std::format("more than {} rows", max_page_size)});
    }
    if (options.filter.has_value()) {
        if (auto result = detail::validate_filter<T>(*options.filter); !result.has_value()) {
            return result;
        }
    }
    for (const auto& key : options.sort) {
        if (key.member >= boost::pfr::tuple_size_v<T>) {
            return std::unexpected(Error{Error_code::invalid, "sort", "the sort member is out of range"});
        }
    }
    return {};
}

template <Described T>
[[nodiscard]] std::expected<Loaded<T>, Error> apply(std::vector<T> rows, const Load_options& options) {
    if (auto checked = validate<T>(options); !checked.has_value()) {
        return std::unexpected(checked.error());
    }
    if (options.filter.has_value()) {
        std::erase_if(rows, [&](const T& row) { return !detail::node_matches(row, *options.filter); });
    }
    Loaded<T> loaded;
    if (options.require_total_count) {
        loaded.total = static_cast<std::int64_t>(rows.size());
    }
    const std::vector<Sort_key> keys = options.sort;
    std::stable_sort(rows.begin(), rows.end(), [&](const T& left, const T& right) {
        for (const auto& key : keys) {
            const int order = detail::compare_members_at(left, right, key.member,
                                                         std::make_index_sequence<boost::pfr::tuple_size_v<T>>{});
            if (order != 0) {
                return key.descending ? order > 0 : order < 0;
            }
        }
        // No key left: by id ascending (every record's first member is its id).
        return boost::pfr::get<0>(left).value < boost::pfr::get<0>(right).value;
    });
    std::size_t first = std::min(static_cast<std::size_t>(options.skip), rows.size());
    const std::size_t last = std::min(rows.size(), first + static_cast<std::size_t>(page_of(options)));
    loaded.rows.assign(rows.begin() + static_cast<std::ptrdiff_t>(first),
                       rows.begin() + static_cast<std::ptrdiff_t>(last));
    return loaded;
}

}  // namespace zerox::core