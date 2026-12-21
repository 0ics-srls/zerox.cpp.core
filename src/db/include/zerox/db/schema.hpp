#pragma once

#include <array>
#include <span>
#include <string_view>

namespace zerox::db {

// A member that references another record type's id: ON DELETE RESTRICT, with a plain index on the
// member's column.
struct Foreign_key {
    std::string_view member;
    std::string_view table;
};

// Members whose values, together, are unique in the table.
struct Unique_index {
    std::span<const std::string_view> members;
};

// Members whose columns lists sort or filter on, together: a plain index.
struct Index {
    std::span<const std::string_view> members;
};

// A record type's referential integrity, enforced by SQLite. The default declares none; a record type
// with constraints specializes it in record_schemas.hpp. Every member named here must be a member of T
// (checked at compile time against PFR's names, where the schema is used).
template <class T>
struct Schema {
    static constexpr std::array<Foreign_key, 0> foreign_keys{};
    static constexpr std::array<Unique_index, 0> unique_indexes{};
    static constexpr std::array<Index, 0> indexes{};
};

}  // namespace zerox::db