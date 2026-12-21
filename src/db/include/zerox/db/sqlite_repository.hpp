#pragma once

#include <SQLiteCpp/Column.h>
#include <SQLiteCpp/Database.h>
#include <SQLiteCpp/Statement.h>
#include <boost/pfr.hpp>
#include <magic_enum/magic_enum.hpp>
#include <sqlite3.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/core/repository.hpp>
#include <zerox/db/schema.hpp>
#include <zerox/db/sqlite_db.hpp>

namespace zerox::db {
namespace detail {

template <class>
constexpr bool always_false = false;

// Every member a Schema<T> names is a member of T: the schema's names against PFR's names.
template <class T>
consteval bool schema_names_are_members() {
    const auto names = boost::pfr::names_as_array<T>();
    for (const auto& key : Schema<T>::foreign_keys) {
        bool found = false;
        for (const auto& name : names) {
            found = found || name == key.member;
        }
        if (!found) return false;
    }
    for (const auto& index : Schema<T>::unique_indexes) {
        for (const auto& member : index.members) {
            bool found = false;
            for (const auto& name : names) {
                found = found || name == member;
            }
            if (!found) return false;
        }
    }
    for (const auto& index : Schema<T>::indexes) {
        for (const auto& member : index.members) {
            bool found = false;
            for (const auto& name : names) {
                found = found || name == member;
            }
            if (!found) return false;
        }
    }
    return true;
}

template <class T, std::size_t I>
using member_t = std::remove_cvref_t<decltype(boost::pfr::get<I>(std::declval<T&>()))>;

// The column type of a member, from the table: the member's storage.
template <class M>
consteval std::string_view column_type() {
    if constexpr (zerox::core::Field_type<M>::storage == zerox::core::Storage::integer) {
        return "INTEGER";
    } else if constexpr (zerox::core::Field_type<M>::storage == zerox::core::Storage::real) {
        return "REAL";
    } else if constexpr (zerox::core::Field_type<M>::storage == zerox::core::Storage::blob) {
        return "BLOB";
    } else {
        return "TEXT";
    }
}

// A read that finds a value the struct cannot hold: the column is named.
class Unreadable_column : public std::runtime_error {
public:
    Unreadable_column(std::string_view column, const std::string& detail)
        : std::runtime_error(detail), m_column(column) {}
    [[nodiscard]] std::string_view column() const noexcept { return m_column; }

private:
    std::string_view m_column;
};

// Binds one stored value at a parameter: monostate as SQL NULL (a blob bound from a null pointer),
// everything else by bind's overload — text with a copy, because the stored Value is a temporary on
// the save path and does not outlive the statement's execution.
inline void bind_stored(SQLite::Statement& statement, int parameter, const zerox::core::Value& value) {
    std::visit(
        [&]<class V>(const V& v) {
            using Member = std::remove_cvref_t<V>;
            if constexpr (std::is_same_v<Member, std::monostate>) {
                statement.bind(parameter, nullptr, 0);
            } else if constexpr (std::is_same_v<Member, zerox::core::Bytes>) {
                // A blob binds as a pointer with its size; an empty blob binds a non-null pointer
                // with size 0, because SQLite binds a null pointer as NULL and an empty blob is
                // not NULL.
                const void* data = v.empty() ? static_cast<const void*>("")
                                             : static_cast<const void*>(v.data());
                statement.bind(parameter, data, static_cast<int>(v.size()));
            } else {
                statement.bind(parameter, v);
            }
        },
        value);
}

// Binds member I of the row at a parameter, through the table: the member's stored form.
template <class T, std::size_t I>
void bind_member(SQLite::Statement& statement, int parameter, const T& row) {
    bind_stored(statement, parameter,
                zerox::core::Field_type<member_t<T, I>>::stored(boost::pfr::get<I>(row)));
}

// Reads column I of the current result row into member I, through the table: the column as a stored
// value (NULL as monostate), then the member's from_stored. A refusal names the column.
template <class T, std::size_t I>
void read_member(const SQLite::Statement& statement, T& row) {
    using M = member_t<T, I>;
    auto& value = boost::pfr::get<I>(row);
    const SQLite::Column column = statement.getColumn(static_cast<int>(I));
    zerox::core::Value stored;
    if (column.isNull()) {
        stored = zerox::core::Value{std::monostate{}};
    } else if constexpr (zerox::core::Field_type<M>::storage == zerox::core::Storage::integer) {
        stored = zerox::core::Value{column.getInt64()};
    } else if constexpr (zerox::core::Field_type<M>::storage == zerox::core::Storage::real) {
        stored = zerox::core::Value{column.getDouble()};
    } else if constexpr (zerox::core::Field_type<M>::storage == zerox::core::Storage::blob) {
        // A zero-length blob may give a null pointer: then the empty Bytes.
        const std::size_t size = static_cast<std::size_t>(column.getBytes());
        zerox::core::Bytes bytes;
        bytes.reserve(size);
        const auto* const blob = static_cast<const std::uint8_t*>(column.getBlob());
        for (std::size_t i = 0; i < size; ++i) {
            bytes.push_back(static_cast<std::byte>(blob[i]));
        }
        stored = zerox::core::Value{std::move(bytes)};
    } else {
        const char* const text = column.getText();
        stored = zerox::core::Value{
            std::string{text, static_cast<std::size_t>(column.getBytes())}};
    }
    const std::string_view name = boost::pfr::names_as_array<T>()[I];
    auto read = zerox::core::Field_type<M>::from_stored(name, stored);
    if (!read.has_value()) {
        throw Unreadable_column(name, read.error().detail);
    }
    value = std::move(*read);
}

// Resets a cached statement when the call that uses it ends, however it ends: it holds no read
// transaction open and is ready for the next call.
class Reset_on_exit {
public:
    explicit Reset_on_exit(SQLite::Statement* statement) noexcept : m_statement(statement) {}
    Reset_on_exit(const Reset_on_exit&) = delete;
    Reset_on_exit& operator=(const Reset_on_exit&) = delete;
    Reset_on_exit(Reset_on_exit&&) = delete;
    Reset_on_exit& operator=(Reset_on_exit&&) = delete;
    ~Reset_on_exit() { (void)m_statement->tryReset(); }

private:
    SQLite::Statement* m_statement;
};

}  // namespace detail

// The ONE implementation of IRepository<T>. The table and its columns come from Describe<T> and PFR,
// the enum values from magic_enum; every value is bound, identifiers are quoted. The statements of
// save, remove and load-by-id are prepared once, when the repository is made, under the db's lock;
// the query's statement is prepared per call, its SQL varying with the query's shape. Every method
// runs its whole body inside the db's lock: binding, stepping, resetting a cached statement and
// reading getLastInsertRowid happen under one lock.
template <zerox::core::Described T>
class Sqlite_repository : public zerox::core::IRepository<T> {
public:
    // The four cached statements, prepared once under the db's lock.
    struct Statements {
        SQLite::Statement get;
        SQLite::Statement insert;
        SQLite::Statement upsert;
        SQLite::Statement remove;
    };

    // Creates the table if it is missing, refuses one whose columns differ, prepares the statements.
    // Throws on failure: create() is the door that turns it into an Error.
    explicit Sqlite_repository(std::shared_ptr<Sqlite_db> db)
        : m_db(not_null(std::move(db))),
          m_statements(m_db->locked([](SQLite::Database& database) {
              ensure_table(database);
              return Statements{SQLite::Statement(
                                   database,
                                   std::format("SELECT {} FROM \"{}\" WHERE \"id\" = ?1", column_list(), table)),
                               SQLite::Statement(database, insert_sql()),
                               SQLite::Statement(database, upsert_sql()),
                               SQLite::Statement(
                                   database, std::format("DELETE FROM \"{}\" WHERE \"id\" = ?1", table))};
          })) {}

    [[nodiscard]] static std::expected<std::shared_ptr<Sqlite_repository>, zerox::core::Error> create(
        std::shared_ptr<Sqlite_db> db) {
        if (!db) return std::unexpected(zerox::core::Error{zerox::core::Error_code::invalid, "", "null db"});
        try {
            return std::make_shared<Sqlite_repository>(std::move(db));
        } catch (...) {
            return std::unexpected(current_storage_error());
        }
    }

    [[nodiscard]] std::expected<std::optional<T>, zerox::core::Error> load(zerox::core::Id id) override {
        return m_db->locked([&](SQLite::Database&) -> std::expected<std::optional<T>, zerox::core::Error> {
            try {
                const detail::Reset_on_exit reset{&m_statements.get};
                m_statements.get.bind(1, static_cast<std::int64_t>(id.value));
                if (!m_statements.get.executeStep()) return std::nullopt;
                return read_row(m_statements.get);
            } catch (...) {
                return std::unexpected(read_error());
            }
        });
    }

    // The query becomes SQL with `?` parameters bound by SQLiteCpp: WHERE, ORDER BY and
    // LIMIT/OFFSET are built from the query's structure only, never from its values. The statement
    // is prepared per call, the SQL varies with the query's shape.
    [[nodiscard]] std::expected<zerox::core::Loaded<T>, zerox::core::Error> load(const zerox::core::Load_options& options) override {
        if (auto checked = zerox::core::validate<T>(options); !checked.has_value()) {
            return std::unexpected(checked.error());
        }
        return m_db->locked([&](SQLite::Database& database) -> std::expected<zerox::core::Loaded<T>, zerox::core::Error> {
            try {
                std::vector<zerox::core::Value> values;
                std::string where;
                if (options.filter.has_value()) {
                    where = std::format(" WHERE {}", filter_sql(*options.filter, values));
                }
                SQLite::Statement select(database,
                                         std::format("SELECT {} FROM \"{}\"{} ORDER BY {} LIMIT ? OFFSET ?",
                                                     column_list(), table, where, order_by_sql(options)));
                bind_values(select, values);
                select.bind(static_cast<int>(values.size()) + 1, zerox::core::page_of(options));
                select.bind(static_cast<int>(values.size()) + 2, options.skip);
                zerox::core::Loaded<T> loaded;
                while (select.executeStep()) {
                    loaded.rows.push_back(read_row(select));
                }
                if (options.require_total_count) {
                    SQLite::Statement count(database, std::format("SELECT count(*) FROM \"{}\"{}", table, where));
                    bind_values(count, values);
                    if (count.executeStep()) {
                        loaded.total = count.getColumn(0).getInt64();
                    }
                }
                return loaded;
            } catch (...) {
                return std::unexpected(read_error());
            }
        });
    }

    [[nodiscard]] std::expected<zerox::core::Id, zerox::core::Error> save(const T& row) override {
        return m_db->locked([&](SQLite::Database& database) -> std::expected<zerox::core::Id, zerox::core::Error> {
            try {
                const zerox::core::Id id = boost::pfr::get<0>(row);
                if (id.value == 0) {
                    const detail::Reset_on_exit reset{&m_statements.insert};
                    bind_members<1>(m_statements.insert, row, 0);
                    (void)m_statements.insert.exec();
                    return zerox::core::Id{database.getLastInsertRowid()};
                }
                const detail::Reset_on_exit reset{&m_statements.upsert};
                bind_members<0>(m_statements.upsert, row, 1);
                (void)m_statements.upsert.exec();
                return id;
            } catch (const SQLite::Exception& e) {
                return std::unexpected(save_error(e, database, row));
            } catch (...) {
                return std::unexpected(current_storage_error());
            }
        });
    }

    [[nodiscard]] std::expected<void, zerox::core::Error> remove(zerox::core::Id id) override {
        return m_db->locked([&](SQLite::Database& database) -> std::expected<void, zerox::core::Error> {
            try {
                const detail::Reset_on_exit reset{&m_statements.remove};
                m_statements.remove.bind(1, static_cast<std::int64_t>(id.value));
                if (m_statements.remove.exec() == 0) {
                    return std::unexpected(zerox::core::Error{zerox::core::Error_code::not_found, "id", "no row with this id"});
                }
                return {};
            } catch (const SQLite::Exception& e) {
                // SQLite reports a foreign key refusal during a DELETE with the TRIGGER code, because
                // the foreign key actions run as internal triggers; either way the refusal is the
                // remove's, and referenced_by names it or falls back to the storage's.
                const int extended = e.getExtendedErrorCode();
                if (extended == SQLITE_CONSTRAINT_FOREIGNKEY || extended == SQLITE_CONSTRAINT_TRIGGER) {
                    return std::unexpected(referenced_by(database, id));
                }
                return std::unexpected(current_storage_error());
            } catch (...) {
                return std::unexpected(current_storage_error());
            }
        });
    }

private:
    static_assert(detail::schema_names_are_members<T>(), "Schema<T> names a member T does not have");

    static constexpr std::string_view table = zerox::core::Describe<T>::table;
    static constexpr std::size_t member_count = boost::pfr::tuple_size_v<T>;
    static constexpr std::size_t primary_key_column = 5;  // PRAGMA table_info: cid, name, type, notnull, dflt, pk
    static constexpr std::size_t not_null_column = 3;     // PRAGMA table_info: cid, name, type, notnull, dflt, pk

    std::shared_ptr<Sqlite_db> m_db;
    Statements m_statements;

    static std::shared_ptr<Sqlite_db> not_null(std::shared_ptr<Sqlite_db> db) {
        if (!db) throw std::invalid_argument("null db");
        return db;
    }

    // The member's column as it is declared: "<name>" <type> NOT NULL on every member the table says
    // is not nullable, the id as the primary key.
    template <std::size_t I>
    static std::string column_definition() {
        const std::string_view name = boost::pfr::names_as_array<T>()[I];
        if constexpr (I == 0) {
            return std::format("\"{}\" INTEGER PRIMARY KEY", name);
        } else {
            using M = detail::member_t<T, I>;
            constexpr bool not_null = !zerox::core::Field_type<M>::nullable;
            return std::format("\"{}\" {}{}", name, detail::column_type<M>(),
                               not_null ? " NOT NULL" : "");
        }
    }

    template <std::size_t... I>
    static std::string create_sql(std::index_sequence<I...> /*members*/) {
        std::string columns;
        ((columns += (I == 0 ? "" : ", ") + column_definition<I>()), ...);
        for (const auto& key : Schema<T>::foreign_keys) {
            columns += std::format(", FOREIGN KEY(\"{}\") REFERENCES \"{}\"(\"id\") ON DELETE RESTRICT", key.member,
                                   key.table);
        }
        return std::format("CREATE TABLE \"{}\" ({})", table, columns);
    }

    // An index per foreign key, one per unique index and one per plain index, as Schema<T> declares them.
    struct Declared_index {
        std::string name;
        bool unique = false;
        std::vector<std::string> columns;
    };

    static std::vector<Declared_index> declared_indexes() {
        std::vector<Declared_index> declared;
        for (const auto& key : Schema<T>::foreign_keys) {
            declared.push_back({std::format("{}_{}_fk", table, key.member), false, {std::string(key.member)}});
        }
        for (const auto& index : Schema<T>::unique_indexes) {
            Declared_index made{};
            made.unique = true;
            made.name = std::string(table);
            for (const auto& member : index.members) {
                made.name += std::format("_{}", member);
                made.columns.push_back(std::string(member));
            }
            made.name += "_unique";
            declared.push_back(made);
        }
        for (const auto& index : Schema<T>::indexes) {
            Declared_index made{};
            made.name = std::string(table);
            for (const auto& member : index.members) {
                made.name += std::format("_{}", member);
                made.columns.push_back(std::string(member));
            }
            made.name += "_index";
            declared.push_back(made);
        }
        return declared;
    }

    // The table as Describe<T>, PFR and Schema<T> declare it; one that exists must match all of it —
    // the columns in order with types and NOT NULL, the id as its only primary key, the foreign keys
    // and the indexes. Any difference is refused, naming the table and what differs.
    static SQLite::Database& ensure_table(SQLite::Database& database) {
        if (!database.tableExists(std::string(table))) {
            database.exec(create_sql(std::make_index_sequence<member_count>{}));
            for (const auto& index : declared_indexes()) {
                std::string columns;
                for (const auto& column : index.columns) {
                    columns += std::format("{}\"{}\"", columns.empty() ? "" : ", ", column);
                }
                database.exec(std::format("CREATE {}INDEX \"{}\" ON \"{}\"({})", index.unique ? "UNIQUE " : "",
                                          index.name, table, columns));
            }
            return database;
        }
        check_columns(database);
        check_foreign_keys(database);
        check_indexes(database);
        return database;
    }

    // The columns: name, type and NOT NULL in member order, the id the only primary key.
    static void check_columns(SQLite::Database& database) {
        SQLite::Statement columns(database, std::format("PRAGMA table_info(\"{}\")", table));
        const auto names = boost::pfr::names_as_array<T>();
        std::size_t index = 0;
        bool same = true;
        std::string found;
        while (columns.executeStep()) {
            const std::string name = columns.getColumn(1).getString();
            const std::string type = columns.getColumn(2).getString();
            const bool primary = columns.getColumn(static_cast<int>(primary_key_column)).getInt() != 0;
            const bool not_null = columns.getColumn(static_cast<int>(not_null_column)).getInt() != 0;
            found += (index == 0 ? "" : ", ") + name;
            same = same && index < member_count && name == names.at(index) && type == expected_type(index) &&
                   primary == (index == 0) && not_null == expected_not_null(index);
            ++index;
        }
        if (!same || index != member_count) {
            throw std::runtime_error(std::format("table \"{}\" has columns {}", table, found));
        }
    }

    // The foreign keys, as a set: every declared one is there (member, table, "id", RESTRICT) and no
    // other.
    static void check_foreign_keys(SQLite::Database& database) {
        std::vector<std::array<std::string, 4>> declared;
        for (const auto& key : Schema<T>::foreign_keys) {
            declared.push_back({std::string(key.member), std::string(key.table), std::string("id"),
                                std::string("RESTRICT")});
        }
        std::vector<std::array<std::string, 4>> found;
        SQLite::Statement pragma(database, std::format("PRAGMA foreign_key_list(\"{}\")", table));
        while (pragma.executeStep()) {
            found.push_back({pragma.getColumn(3).getString(), pragma.getColumn(2).getString(),
                             pragma.getColumn(4).getString(), pragma.getColumn(6).getString()});
        }
        for (const auto& key : declared) {
            bool present = false;
            for (const auto& row : found) {
                present = present || row == key;
            }
            if (!present) {
                throw std::runtime_error(
                    std::format("table \"{}\" lacks the foreign key {} -> {}.{}", table, key.at(0), key.at(1),
                                key.at(2)));
            }
        }
        if (found.size() != declared.size()) {
            throw std::runtime_error(std::format("table \"{}\" has foreign keys it does not declare", table));
        }
    }

    // The indexes: exactly the declared names, unique as declared, each with the declared columns.
    static void check_indexes(SQLite::Database& database) {
        const auto declared = declared_indexes();
        std::vector<Declared_index> found;
        SQLite::Statement pragma(database, std::format("PRAGMA index_list(\"{}\")", table));
        while (pragma.executeStep()) {
            Declared_index made{};
            made.name = pragma.getColumn(1).getString();
            made.unique = pragma.getColumn(2).getInt() != 0;
            SQLite::Statement info(database, std::format("PRAGMA index_info(\"{}\")", made.name));
            while (info.executeStep()) {
                made.columns.push_back(info.getColumn(2).getString());
            }
            found.push_back(made);
        }
        for (const auto& index : declared) {
            bool matching = false;
            for (const auto& made : found) {
                matching = matching || (made.name == index.name && made.unique == index.unique &&
                                        made.columns == index.columns);
            }
            if (!matching) {
                throw std::runtime_error(std::format("table \"{}\" lacks the index \"{}\"", table, index.name));
            }
        }
        if (found.size() != declared.size()) {
            throw std::runtime_error(std::format("table \"{}\" has indexes it does not declare", table));
        }
    }

    // The declared column types and NOT NULL flags, in member order, made at compile time: the id is
    // never NOT NULL here (it is the primary key), every other member as the table says.
    template <std::size_t... I>
    static consteval std::array<std::string_view, member_count> column_types(std::index_sequence<I...> /*members*/) {
        return {detail::column_type<detail::member_t<T, I>>()...};
    }

    template <std::size_t... I>
    static consteval std::array<bool, member_count> not_nulls(std::index_sequence<I...> /*members*/) {
        return {((I == 0) ? false : !zerox::core::Field_type<detail::member_t<T, I>>::nullable)...};
    }

    static std::string_view expected_type(std::size_t index) {
        static constexpr auto types = column_types(std::make_index_sequence<member_count>{});
        return types.at(index);
    }

    static bool expected_not_null(std::size_t index) {
        static constexpr auto flags = not_nulls(std::make_index_sequence<member_count>{});
        return flags.at(index);
    }

    static std::string column_list() {
        const auto names = boost::pfr::names_as_array<T>();
        std::string list;
        for (std::size_t i = 0; i < names.size(); ++i) {
            list += std::format("{}\"{}\"", i == 0 ? "" : ", ", names.at(i));
        }
        return list;
    }

    // From the member `first` on; parameter ?n is member n-1+first.
    static std::string value_list(std::size_t first) {
        const auto names = boost::pfr::names_as_array<T>();
        std::string columns;
        std::string parameters;
        for (std::size_t i = first; i < names.size(); ++i) {
            const char* const separator = i == first ? "" : ", ";
            columns += std::format("{}\"{}\"", separator, names.at(i));
            parameters += std::format("{}?{}", separator, i - first + 1);
        }
        return std::format("({}) VALUES ({})", columns, parameters);
    }

    // id 0: the id is left to SQLite. Any other id: the row with that id is updated (UPSERT) —
    // INSERT OR REPLACE would delete the old row first, which a foreign key pointing at it refuses.
    static std::string insert_sql() { return std::format("INSERT INTO \"{}\" {}", table, value_list(1)); }
    static std::string upsert_sql() {
        const auto names = boost::pfr::names_as_array<T>();
        std::string updates;
        for (std::size_t i = 1; i < names.size(); ++i) {
            updates +=
                std::format("{}\"{}\" = excluded.\"{}\"", updates.empty() ? "" : ", ", names.at(i), names.at(i));
        }
        return std::format("INSERT INTO \"{}\" {} ON CONFLICT(\"id\") DO UPDATE SET {}", table, value_list(0),
                           updates);
    }

    // One condition's SQL: the column from PFR's name, the operator from the fixed table, the value
    // always bound. starts_with / ends_with bind the value twice, once per parameter; no LIKE, so
    // `%` and `_` are plain characters and the match is byte-wise as in apply.
    static std::string condition_sql(const zerox::core::Condition& condition,
                                     std::vector<zerox::core::Value>& values) {
        const std::string quoted =
            std::format("\"{}\"", boost::pfr::names_as_array<T>()[condition.member]);
        // A monostate value is the member's own null: SQL's IS NULL / IS NOT NULL, no parameter.
        if (std::holds_alternative<std::monostate>(condition.value)) {
            if (condition.op == zerox::core::Operator::equal) {
                return std::format("{} IS NULL", quoted);
            }
            if (condition.op == zerox::core::Operator::not_equal) {
                return std::format("{} IS NOT NULL", quoted);
            }
            return "0";  // unreachable: parse refuses null with any other operator
        }
        switch (condition.op) {
            case zerox::core::Operator::equal:
                values.push_back(condition.value);
                return std::format("{} = ?", quoted);
            case zerox::core::Operator::not_equal:
                values.push_back(condition.value);
                return std::format("{} <> ?", quoted);
            case zerox::core::Operator::less:
                values.push_back(condition.value);
                return std::format("{} < ?", quoted);
            case zerox::core::Operator::less_or_equal:
                values.push_back(condition.value);
                return std::format("{} <= ?", quoted);
            case zerox::core::Operator::greater:
                values.push_back(condition.value);
                return std::format("{} > ?", quoted);
            case zerox::core::Operator::greater_or_equal:
                values.push_back(condition.value);
                return std::format("{} >= ?", quoted);
            case zerox::core::Operator::contains:
                values.push_back(condition.value);
                return std::format("instr({}, ?) > 0", quoted);
            case zerox::core::Operator::starts_with:
                values.push_back(condition.value);
                values.push_back(condition.value);
                return std::format("substr({}, 1, length(?)) = ?", quoted);
            case zerox::core::Operator::ends_with:
                // From position length(col) - length(value) + 1: an empty value is a suffix of every
                // text (substr from length + 1 is ''), as std::string_view::ends_with says.
                values.push_back(condition.value);
                values.push_back(condition.value);
                return std::format("substr({0}, length({0}) - length(?) + 1) = ?", quoted);
        }
    }

    // WHERE from the filter's structure only: groups in parentheses, junctions joined, a negated
    // group under NOT. Values are appended in parameter order.
    static std::string filter_sql(const zerox::core::Filter& filter, std::vector<zerox::core::Value>& values) {
        if (filter.condition.has_value()) {
            return condition_sql(*filter.condition, values);
        }
        if (filter.children.empty()) {
            return "1";
        }
        std::string sql = "(";
        for (std::size_t i = 0; i < filter.children.size(); ++i) {
            sql += i == 0 ? "" : (filter.junction == zerox::core::Junction::all_of ? " AND " : " OR ");
            sql += filter_sql(filter.children[i], values);
        }
        sql += ")";
        return filter.negated ? "NOT " + sql : sql;
    }

    // ORDER BY from the query's keys, always ending with the id so the order is total.
    static std::string order_by_sql(const zerox::core::Load_options& options) {
        const auto names = boost::pfr::names_as_array<T>();
        std::string order;
        for (const auto& key : options.sort) {
            order += std::format("{}\"{}\" {}", order.empty() ? "" : ", ", names.at(key.member),
                                 key.descending ? "DESC" : "ASC");
        }
        order += std::format("{}\"{}\"", order.empty() ? "" : ", ", names.at(0));
        return order;
    }

    // Binds the query's values in parameter order, one bind_stored each.
    static void bind_values(SQLite::Statement& statement, const std::vector<zerox::core::Value>& values) {
        for (std::size_t i = 0; i < values.size(); ++i) {
            detail::bind_stored(statement, static_cast<int>(i + 1), values.at(i));
        }
    }

    // Binds the members from First on; member I goes to parameter I + offset.
    template <std::size_t First>
    static void bind_members(SQLite::Statement& statement, const T& row, int offset) {
        [&]<std::size_t... I>(std::index_sequence<I...> /*members*/) {
            (detail::bind_member<T, First + I>(statement, static_cast<int>(First + I) + offset, row), ...);
        }(std::make_index_sequence<member_count - First>{});
    }

    static T read_row(const SQLite::Statement& statement) {
        T row{};
        [&]<std::size_t... I>(std::index_sequence<I...> /*members*/) {
            (detail::read_member<T, I>(statement, row), ...);
        }(std::make_index_sequence<member_count>{});
        return row;
    }

    // A column the struct cannot hold names its column; any other failure is the storage's.
    static zerox::core::Error read_error() {
        try {
            throw;
        } catch (const detail::Unreadable_column& error) {
            return zerox::core::Error{zerox::core::Error_code::storage, std::string(error.column()), error.what()};
        } catch (...) {
            return current_storage_error();
        }
    }

    // The integrity refusal the write got, as the decisions name it: a broken foreign key names its
    // member and the missing id, a broken unique index its members; anything else is the storage's.
    static zerox::core::Error save_error(const SQLite::Exception& e, SQLite::Database& database, const T& row) {
        switch (e.getExtendedErrorCode()) {
            case SQLITE_CONSTRAINT_FOREIGNKEY:
                return missing_foreign_key(database, row);
            case SQLITE_CONSTRAINT_UNIQUE:
                return unique_index_error(e.what());
            default:
                return current_storage_error();
        }
    }

    // Member J's id bound into the statement's first parameter, when J is the member named; the
    // value is left for the error's detail.
    template <std::size_t J>
    static void bind_if_member(SQLite::Statement& statement, const T& row, std::string_view member,
                               std::int64_t& value) {
        if (boost::pfr::names_as_array<T>()[J] != member) {
            return;
        }
        if constexpr (std::is_same_v<detail::member_t<T, J>, zerox::core::Id>) {
            value = boost::pfr::get<J>(row).value;
            detail::bind_member<T, J>(statement, 1, row);
        }
    }

    // The first foreign key whose referenced id the row names and the referenced table does not hold:
    // the row's member value is bound, the look-up runs in the same transaction as the failed write.
    // Called inside the write's catch: a look-up that fails leaves the refusal the storage's own (the
    // exception being handled), it never escapes the repository.
    static zerox::core::Error missing_foreign_key(SQLite::Database& database, const T& row) {
        // The refusal as the storage gave it: the answer when no member can be named.
        zerox::core::Error refusal = current_storage_error();
        try {
            for (const auto& key : Schema<T>::foreign_keys) {
                SQLite::Statement check(database,
                                        std::format("SELECT 1 FROM \"{}\" WHERE \"id\" = ?1", key.table));
                std::int64_t value = 0;
                [&]<std::size_t... I>(std::index_sequence<I...>) {
                    (bind_if_member<I>(check, row, key.member, value), ...);
                }(std::make_index_sequence<member_count>{});
                if (!check.executeStep()) {
                    return zerox::core::Error{zerox::core::Error_code::invalid, std::string(key.member),
                                       std::format("no {} with id {}", key.table, value)};
                }
            }
        } catch (...) {
            return refusal;  // the look-up failed: the storage's own refusal, never an escaping exception
        }
        return refusal;
    }

    // "UNIQUE constraint failed: T.m1, T.m2" names the members of the broken unique index; the
    // declared index holding those members gives the field. A primary-key or unknown case is the
    // storage's.
    static zerox::core::Error unique_index_error(const std::string& message) {
        const std::string marker = "UNIQUE constraint failed: ";
        const auto start = message.find(marker);
        if (start == std::string::npos) {
            return current_storage_error();
        }
        std::vector<std::string> named;
        std::size_t pos = start + marker.size();
        while (pos < message.size()) {
            std::size_t comma = message.find(',', pos);
            if (comma == std::string::npos) {
                comma = message.size();
            }
            const std::string item = message.substr(pos, comma - pos);
            const std::size_t dot = item.find_last_of('.');
            if (dot != std::string::npos) {
                named.push_back(item.substr(dot + 1));
            }
            pos = comma + 1;
        }
        for (const auto& index : Schema<T>::unique_indexes) {
            if (index.members.size() != named.size()) {
                continue;
            }
            bool same = true;
            for (const auto& member : index.members) {
                bool found = false;
                for (const auto& name : named) {
                    found = found || name == member;
                }
                same = same && found;
            }
            if (same) {
                std::string field;
                for (const auto& member : index.members) {
                    field += std::format("{}{}", field.empty() ? "" : ",", member);
                }
                return zerox::core::Error{zerox::core::Error_code::conflict, field, "already used"};
            }
        }
        return current_storage_error();
    }

    // The row of another table that points at the id being removed: the db's catalogue names the
    // table, its PRAGMA the column, the id is bound.
    static zerox::core::Error referenced_by(SQLite::Database& database, zerox::core::Id id) {
        // The refusal as the storage gave it: the answer when no member can be named.
        zerox::core::Error refusal = current_storage_error();
        // Called inside the remove's catch: a look-up that fails leaves the refusal the storage's own.
        try {
            std::vector<std::string> children;
            SQLite::Statement tables(database, "SELECT name FROM sqlite_master WHERE type = 'table'");
            while (tables.executeStep()) {
                children.push_back(tables.getColumn(0).getString());
            }
            for (const auto& child : children) {
                std::vector<std::string> columns;
                SQLite::Statement pragma(database, std::format("PRAGMA foreign_key_list(\"{}\")", child));
                while (pragma.executeStep()) {
                    if (pragma.getColumn(2).getString() == std::string(table)) {
                        columns.push_back(pragma.getColumn(3).getString());
                    }
                }
                for (const auto& column : columns) {
                    SQLite::Statement check(database,
                                            std::format("SELECT 1 FROM \"{}\" WHERE \"{}\" = ?1 LIMIT 1", child, column));
                    check.bind(1, static_cast<std::int64_t>(id.value));
                    if (check.executeStep()) {
                        return zerox::core::Error{zerox::core::Error_code::conflict, "id",
                                           std::format("referenced by {}.{}", child, column)};
                    }
                }
            }
        } catch (...) {
            return refusal;  // the look-up failed: the storage's own refusal, never an escaping exception
        }
        return refusal;
    }
};

}  // namespace zerox::db
