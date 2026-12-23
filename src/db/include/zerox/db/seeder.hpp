#pragma once

#include <SQLiteCpp/Database.h>

#include <array>
#include <cstddef>
#include <expected>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <zerox/core/check.hpp>
#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/core/repository.hpp>
#include <zerox/core/seed_rows.hpp>
#include <zerox/db/schema.hpp>
#include <zerox/db/sqlite_db.hpp>

namespace zerox::db {

// The value of PRAGMA user_version once a db holds its first rows, unless its app gives another; a new SQLite file
// has 0.
inline constexpr int seeded_user_version = 1;

namespace detail {

// True when every table a type's Schema<T>::foreign_keys names is the table of a type before it.
template <std::size_t I, class... T>
[[nodiscard]] consteval bool parents_first_at() {
    if constexpr (I == sizeof...(T)) {
        return true;
    } else {
        using Current_type = std::tuple_element_t<I, std::tuple<T...>>;
        // The tables of the list, in its order: the loop below reads them by index, never as a template argument.
        constexpr std::array<std::string_view, sizeof...(T)> tables = [] {
            std::array<std::string_view, sizeof...(T)> result{};
            std::size_t next = 0;
            ((result[next++] = zerox::core::Describe<T>::table), ...);
            return result;
        }();
        for (const auto& key : Schema<Current_type>::foreign_keys) {
            bool named_earlier = false;
            for (std::size_t before = 0; before < I; ++before) {
                if (tables[before] == key.table) {
                    named_earlier = true;
                    break;
                }
            }
            if (!named_earlier) return false;
        }
        return parents_first_at<I + 1, T...>();
    }
}

// zerox::core::check on every row of every type; the first refusal wins.
template <std::size_t I = 0, class... T>
[[nodiscard]] std::expected<void, zerox::core::Error> check_rows(const zerox::core::Seed_rows<T...>& rows) {
    if constexpr (I < sizeof...(T)) {
        for (const auto& row : std::get<I>(rows.rows)) {
            if (auto checked = zerox::core::check(row); !checked.has_value()) {
                return std::unexpected(checked.error());
            }
        }
        return check_rows<I + 1, T...>(rows);
    } else {
        return {};
    }
}

// A type whose table already holds a row: the engine never overwrites a row.
template <std::size_t I = 0, class... T>
[[nodiscard]] std::expected<void, zerox::core::Error> refuse_seeded_tables(
    const std::tuple<std::shared_ptr<zerox::core::IRepository<T>>...>& repositories) {
    if constexpr (I < sizeof...(T)) {
        using Row_type = std::tuple_element_t<I, std::tuple<T...>>;
        auto loaded = std::get<I>(repositories)->load(zerox::core::Load_options{.take = 1});
        if (!loaded.has_value()) return std::unexpected(loaded.error());
        if (!loaded->rows.empty()) {
            return std::unexpected(zerox::core::Error{zerox::core::Error_code::conflict,
                                               std::string(zerox::core::Describe<Row_type>::table),
                                               "holds rows but was never seeded"});
        }
        return refuse_seeded_tables<I + 1, T...>(repositories);
    } else {
        return {};
    }
}

// Save every row, types in order; the first Error is returned and the run rolls it back.
template <std::size_t I = 0, class... T>
[[nodiscard]] std::expected<void, zerox::core::Error> save_rows(
    const zerox::core::Seed_rows<T...>& rows,
    const std::tuple<std::shared_ptr<zerox::core::IRepository<T>>...>& repositories) {
    if constexpr (I < sizeof...(T)) {
        for (const auto& row : std::get<I>(rows.rows)) {
            auto saved = std::get<I>(repositories)->save(row);
            if (!saved.has_value()) return std::unexpected(saved.error());
        }
        return save_rows<I + 1, T...>(rows, repositories);
    } else {
        return {};
    }
}

}  // namespace detail

// True when every table a type's Schema<T>::foreign_keys names is the table (Describe<U>::table) of a type U
// before it in the list. A list whose child references a table not in it, or after it, is false.
template <class... T>
[[nodiscard]] consteval bool parents_first() {
    return detail::parents_first_at<0, T...>();
}

// Writes the rows a new db starts with, once in the db's life. Generic: any list of record types, parents first.
template <class... T>
class Seeder {
    static_assert(parents_first<T...>(), "a seeded type's parent table must come before it in the list");

public:
    // Null db or repository → std::invalid_argument.
    Seeder(std::shared_ptr<Sqlite_db> db, std::shared_ptr<zerox::core::IRepository<T>>... repositories)
        : m_db(std::move(db)), m_repositories(std::move(repositories)...) {
        if (!m_db) throw std::invalid_argument("null db");
        bool null_repository = false;
        std::apply(
            [&null_repository](const auto&... repository) {
                ((null_repository = null_repository || repository == nullptr), ...);
            },
            m_repositories);
        if (null_repository) throw std::invalid_argument("null repository");
    }

    // ONE db->run, in this order:
    //   1. PRAGMA user_version through locked() → ≠ 0: Ok, nothing written (read inside the run: two openers
    //      cannot both seed);
    //   2. zerox::core::check on every row of every type → the first refusal is returned, nothing written;
    //   3. per type in order, a table that already holds a row (load{take = 1}) →
    //      Error{conflict, "<Describe<T>::table>", "holds rows but was never seeded"};
    //   4. save every row, types in order → the first Error is returned and the run rolls back;
    //   5. PRAGMA user_version = version through locked() (rolled back with the run on a failure).
    [[nodiscard]] std::expected<void, zerox::core::Error> seed_new_db(const zerox::core::Seed_rows<T...>& rows,
                                                                      int version = seeded_user_version) {
        if (version == 0) throw std::invalid_argument("version 0 is the one of a new file");
        return m_db->run([this, &rows, version]() -> std::expected<void, zerox::core::Error> {
            const auto found =
                m_db->locked([](SQLite::Database& database) { return database.execAndGet("PRAGMA user_version").getInt64(); });
            if (found != 0) return {};
            if (auto checked = detail::check_rows(rows); !checked.has_value()) return checked;
            if (auto refused = detail::refuse_seeded_tables(m_repositories); !refused.has_value()) return refused;
            if (auto saved = detail::save_rows(rows, m_repositories); !saved.has_value()) return saved;
            m_db->locked(
                [version](SQLite::Database& database) { database.exec(std::format("PRAGMA user_version = {}", version)); });
            return {};
        });
    }

private:
    std::shared_ptr<Sqlite_db> m_db;
    std::tuple<std::shared_ptr<zerox::core::IRepository<T>>...> m_repositories;
};

}  // namespace zerox::db