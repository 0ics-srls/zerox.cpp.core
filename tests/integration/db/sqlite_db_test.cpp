#include <gtest/gtest.h>

#include <SQLiteCpp/Statement.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#include <zerox/core/error.hpp>
#include <zerox/db/sqlite_db.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::core::Error;
using zerox::core::Error_code;
using zerox::db::Sqlite_db;
using zerox::testing::Temp_dir;

// Opens a db or fails the test with its error.
std::shared_ptr<Sqlite_db> open_or_fail(const std::filesystem::path& file) {
    auto opened = Sqlite_db::open(file);
    EXPECT_TRUE(opened.has_value());
    return opened.has_value() ? *opened : nullptr;
}

// The first column of the first row of a query, under the db's lock; no row → no value.
std::optional<std::string> read_first(const std::shared_ptr<Sqlite_db>& db, const std::string& query) {
    return db->locked([&](SQLite::Database& database) -> std::optional<std::string> {
        SQLite::Statement select(database, query);
        if (!select.executeStep()) return std::nullopt;
        return std::optional<std::string>{select.getColumn(0).getString()};
    });
}

TEST(SqliteDbTest, OpenOnNewPathCreatesTheFile) {
    Temp_dir dir{"open_creates"};
    const auto file = dir.path("created.db");
    const auto db = open_or_fail(file);
    ASSERT_NE(db, nullptr);
    EXPECT_TRUE(std::filesystem::exists(file));
}

TEST(SqliteDbTest, OpenInMissingFolderReturnsStorageErrorNamingThePath) {
    Temp_dir dir{"open_missing"};
    const auto file = dir.path("no_such_folder") / "missing.db";
    const auto opened = Sqlite_db::open(file);
    ASSERT_FALSE(opened.has_value());
    EXPECT_EQ(opened.error().code, Error_code::storage);
    EXPECT_NE(opened.error().detail.find(file.string()), std::string::npos);
}

TEST(SqliteDbTest, OpenSetsTheJournalModeToWal) {
    Temp_dir dir{"open_wal"};
    const auto file = dir.path("wal.db");
    const auto db = open_or_fail(file);
    ASSERT_NE(db, nullptr);

    // The journal mode is stored in the file: a second connection on it reads it. Read-write: a read-only
    // connection cannot open a WAL database whose first connection is still open.
    const auto flags = static_cast<unsigned>(SQLite::OPEN_READWRITE) | static_cast<unsigned>(SQLite::OPEN_CREATE);
    const SQLite::Database reader(file, static_cast<int>(flags));
    SQLite::Statement mode(reader, "PRAGMA journal_mode");
    ASSERT_TRUE(mode.executeStep());
    EXPECT_EQ(mode.getColumn(0).getString(), "wal");
}

TEST(SqliteDbTest, OpenSetsSynchronousToNormal) {
    Temp_dir dir{"open_synchronous"};
    const auto db = open_or_fail(dir.path("synchronous.db"));
    ASSERT_NE(db, nullptr);

    const auto sync = db->locked([&](SQLite::Database& database) -> std::optional<int> {
        SQLite::Statement statement(database, "PRAGMA synchronous");
        if (!statement.executeStep()) return std::nullopt;
        return std::optional<int>{statement.getColumn(0).getInt()};
    });
    ASSERT_TRUE(sync.has_value());
    EXPECT_EQ(sync.value(), 1);  // NORMAL; the default is 2 (FULL)
}

// A second connection to the file (another process, a tool) waits for a writer instead of failing at once:
// the timeout is read back from the connection, no wait is staged.
TEST(SqliteDbTest, OpenSetsTheBusyTimeoutTo5000Milliseconds) {
    Temp_dir dir{"open_busy_timeout"};
    const auto db = open_or_fail(dir.path("busy.db"));
    ASSERT_NE(db, nullptr);

    const auto timeout = db->locked([&](SQLite::Database& database) -> std::optional<int> {
        SQLite::Statement statement(database, "PRAGMA busy_timeout");
        if (!statement.executeStep()) return std::nullopt;
        return std::optional<int>{statement.getColumn(0).getInt()};
    });
    ASSERT_TRUE(timeout.has_value());
    EXPECT_EQ(timeout.value(), Sqlite_db::busy_timeout_ms);
    EXPECT_EQ(timeout.value(), 5000);
}

TEST(SqliteDbTest, RunThatInsertsCommitsTheRowAfterReopen) {
    Temp_dir dir{"run_commit"};
    const auto file = dir.path("commit.db");
    const auto db = open_or_fail(file);
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) { database.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, v TEXT)"); });

    const auto run = db->run([&]() -> std::expected<void, Error> {
        db->locked([&](SQLite::Database& database) {
            SQLite::Statement insert(database, "INSERT INTO t (v) VALUES (?1)");
            insert.bind(1, "x");
            (void)insert.exec();
        });
        return {};
    });
    ASSERT_TRUE(run.has_value());

    const auto reopened = open_or_fail(file);
    ASSERT_NE(reopened, nullptr);
    const auto value = read_first(reopened, "SELECT v FROM t");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), "x");
}

TEST(SqliteDbTest, RunThatFailsRollsBackTheRowAndReturnsTheError) {
    Temp_dir dir{"run_rollback"};
    const auto file = dir.path("rollback.db");
    const auto db = open_or_fail(file);
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) { database.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, v TEXT)"); });

    const Error work_failure{Error_code::invalid, "v", "the work decided to fail"};
    const auto run = db->run([&]() -> std::expected<void, Error> {
        db->locked([&](SQLite::Database& database) {
            SQLite::Statement insert(database, "INSERT INTO t (v) VALUES (?1)");
            insert.bind(1, "x");
            (void)insert.exec();
        });
        return std::unexpected(work_failure);
    });
    ASSERT_FALSE(run.has_value());
    EXPECT_EQ(run.error().detail, work_failure.detail);

    const auto reopened = open_or_fail(file);
    ASSERT_NE(reopened, nullptr);
    EXPECT_FALSE(read_first(reopened, "SELECT v FROM t").has_value());  // no row: rolled back
}

TEST(SqliteDbTest, RunBreakingAUniqueConstraintReturnsConflict) {
    Temp_dir dir{"run_unique"};
    const auto db = open_or_fail(dir.path("unique.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) {
        database.exec("CREATE TABLE t (v TEXT UNIQUE)");
        database.exec("INSERT INTO t (v) VALUES ('dup')");
    });

    const auto run = db->run([&]() -> std::expected<void, Error> {
        db->locked([&](SQLite::Database& database) { database.exec("INSERT INTO t (v) VALUES ('dup')"); });
        return {};
    });
    ASSERT_FALSE(run.has_value());
    EXPECT_EQ(run.error().code, Error_code::conflict);
}

TEST(SqliteDbTest, RunWhoseWorkThrowsRollsBackAndReturnsStorage) {
    Temp_dir dir{"run_throws"};
    const auto file = dir.path("throws.db");
    const auto db = open_or_fail(file);
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) { database.exec("CREATE TABLE t (v TEXT)"); });

    const auto run = db->run([&]() -> std::expected<void, Error> {
        db->locked([&](SQLite::Database& database) {
            database.exec("INSERT INTO t (v) VALUES ('x')");
            database.exec("INSERT INTO no_such_table (v) VALUES ('x')");
        });
        return {};
    });
    ASSERT_FALSE(run.has_value());
    EXPECT_EQ(run.error().code, Error_code::storage);

    EXPECT_FALSE(read_first(db, "SELECT v FROM t").has_value());  // the first insert was rolled back
}

TEST(SqliteDbTest, ANestedRunThatFailsUndoesOnlyItsOwnRowsAndTheOuterRunCommitsTheRest) {
    Temp_dir dir{"nested_partial"};
    const auto db = open_or_fail(dir.path("nested.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) { database.exec("CREATE TABLE t (v TEXT)"); });
    const auto insert = [&](const std::string& value) {
        db->locked([&](SQLite::Database& database) {
            SQLite::Statement statement(database, "INSERT INTO t (v) VALUES (?1)");
            statement.bind(1, value);
            (void)statement.exec();
        });
    };

    const Error failure{Error_code::invalid, "n", "the nested work failed"};
    const auto outer = db->run([&]() -> std::expected<void, Error> {
        insert("outer");
        const auto nested = db->run([&]() -> std::expected<void, Error> {
            insert("nested");
            return std::unexpected(failure);
        });
        EXPECT_FALSE(nested.has_value());  // its error comes back, the outer decides
        return {};
    });
    ASSERT_TRUE(outer.has_value());
    EXPECT_EQ(read_first(db, "SELECT v FROM t WHERE v = 'outer'").has_value(), true);
    EXPECT_FALSE(read_first(db, "SELECT v FROM t WHERE v = 'nested'").has_value());  // undone alone
}

TEST(SqliteDbTest, ANestedRunSucceedsAndAnOuterFailureUndoesItsRowsToo) {
    Temp_dir dir{"nested_outer_fails"};
    const auto db = open_or_fail(dir.path("nested.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) { database.exec("CREATE TABLE t (v TEXT)"); });
    const auto insert = [&](const std::string& value) {
        db->locked([&](SQLite::Database& database) {
            SQLite::Statement statement(database, "INSERT INTO t (v) VALUES (?1)");
            statement.bind(1, value);
            (void)statement.exec();
        });
    };

    const Error failure{Error_code::invalid, "o", "the outer work failed"};
    const auto outer = db->run([&]() -> std::expected<void, Error> {
        insert("outer");
        const auto nested = db->run([&]() -> std::expected<void, Error> {
            insert("nested");
            return {};
        });
        EXPECT_TRUE(nested.has_value());  // the nested run returned success...
        return std::unexpected(failure);  // ...and the outer failure undoes its rows too
    });
    ASSERT_FALSE(outer.has_value());
    EXPECT_FALSE(read_first(db, "SELECT v FROM t").has_value());  // no row remains
}

TEST(SqliteDbTest, ThreeNestedRunsCommitTogetherWithTheOutermost) {
    Temp_dir dir{"nested_three"};
    const auto db = open_or_fail(dir.path("nested.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) { database.exec("CREATE TABLE t (v TEXT)"); });
    const auto insert = [&](const std::string& value) {
        db->locked([&](SQLite::Database& database) {
            SQLite::Statement statement(database, "INSERT INTO t (v) VALUES (?1)");
            statement.bind(1, value);
            (void)statement.exec();
        });
    };

    const auto outer = db->run([&]() -> std::expected<void, Error> {
        insert("one");
        for (const auto& value : {"two", "three", "four"}) {
            const auto nested = db->run([&]() -> std::expected<void, Error> {
                insert(value);
                return {};
            });
            EXPECT_TRUE(nested.has_value());
        }
        return {};
    });
    ASSERT_TRUE(outer.has_value());
    EXPECT_EQ(read_first(db, "SELECT count(*) FROM t").value_or(""), "4");
}

// The action runs after the lock is released: a run on another thread, started and joined inside the action,
// completes. Deterministic: no timed wait — with the lock still held the join could never return.
TEST(SqliteDbTest, AnActionRunsOutsideTheLockSoARunOfAnotherThreadStartedFromItCompletes) {
    Temp_dir dir{"action_outside_lock"};
    const auto db = open_or_fail(dir.path("action.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) { database.exec("CREATE TABLE t (v TEXT)"); });

    std::optional<std::expected<void, Error>> inner;
    const auto outer = db->run([&]() -> std::expected<void, Error> {
        db->locked([&](SQLite::Database& database) {
            SQLite::Statement statement(database, "INSERT INTO t (v) VALUES (?1)");
            statement.bind(1, "outer");
            (void)statement.exec();
        });
        db->after_commit([&]() {
            std::jthread thread([&]() {
                inner = db->run([&]() -> std::expected<void, Error> {
                    db->locked([&](SQLite::Database& database) {
                        SQLite::Statement statement(database, "INSERT INTO t (v) VALUES (?1)");
                        statement.bind(1, "thread");
                        (void)statement.exec();
                    });
                    return {};
                });
            });
        });  // the jthread is joined when the action ends
        return {};
    });

    ASSERT_TRUE(outer.has_value());
    ASSERT_TRUE(inner.has_value());
    EXPECT_TRUE(inner->has_value());
    EXPECT_TRUE(read_first(db, "SELECT v FROM t WHERE v = 'outer'").has_value());
    EXPECT_TRUE(read_first(db, "SELECT v FROM t WHERE v = 'thread'").has_value());
}

}  // namespace