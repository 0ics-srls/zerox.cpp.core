#include <gtest/gtest.h>

#include <SQLiteCpp/Database.h>

#include <cstdint>
#include <filesystem>
#include <format>
#include <string>

#include <zerox/core/error.hpp>
#include <zerox/db/db_version.hpp>
#include <zerox/db/sqlite_db.hpp>
#include <zerox/testing/sqlite.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::core::Error_code;
using zerox::db::set_older_aside;
using zerox::testing::open_db;
using zerox::testing::Temp_dir;

// A closed file at `version` whose one row holds `note`.
void write_file(const std::filesystem::path& file, int version, const std::string& note) {
    const auto db = open_db(file);
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) {
        database.exec("CREATE TABLE Note(text TEXT)");
        database.exec(std::format("INSERT INTO Note VALUES('{}')", note));
        database.exec(std::format("PRAGMA user_version = {}", version));
    });
}

std::string note_in(const std::filesystem::path& file) {
    SQLite::Database database(file, SQLite::OPEN_READWRITE);
    return database.execAndGet("SELECT text FROM Note").getString();
}

std::int64_t version_of(const std::filesystem::path& file) {
    SQLite::Database database(file, SQLite::OPEN_READWRITE);
    return database.execAndGet("PRAGMA user_version").getInt64();
}

TEST(DbVersionTest, AnOlderFileIsRenamedBesideWithItsRowsAndItsNameIsFree) {
    const Temp_dir dir{"aside_older"};
    const auto file = dir.path("app.db");
    write_file(file, 1, "old");

    const auto aside = set_older_aside(file, 2);

    ASSERT_TRUE(aside.has_value()) << aside.error().detail;
    EXPECT_EQ(*aside, dir.path("app-v1.db"));
    EXPECT_FALSE(std::filesystem::exists(file));
    EXPECT_EQ(note_in(dir.path("app-v1.db")), "old");
}

TEST(DbVersionTest, AFileAlreadyAsideIsKeptAndTheNewOneTakesTheNextName) {
    const Temp_dir dir{"aside_twice"};
    const auto file = dir.path("app.db");
    write_file(dir.path("app-v1.db"), 1, "first");
    write_file(file, 1, "second");

    const auto aside = set_older_aside(file, 2);

    ASSERT_TRUE(aside.has_value()) << aside.error().detail;
    EXPECT_EQ(*aside, dir.path("app-v1-2.db"));
    EXPECT_EQ(note_in(dir.path("app-v1.db")), "first");
    EXPECT_EQ(note_in(dir.path("app-v1-2.db")), "second");
}

TEST(DbVersionTest, RowsStillInTheWalAreInTheFilePutAside) {
    const Temp_dir dir{"aside_wal"};
    const auto running = dir.path("running.db");
    const auto file = dir.path("app.db");
    {
        // The two files as a process that was killed leaves them: copied while their connection is open.
        const auto db = open_db(running);
        ASSERT_NE(db, nullptr);
        db->locked([](SQLite::Database& database) {
            database.exec("PRAGMA user_version = 1");
            database.exec("CREATE TABLE Note(text TEXT)");
            database.exec("INSERT INTO Note VALUES('in the wal')");
        });
        std::filesystem::copy_file(running, file);
        std::filesystem::copy_file(dir.path("running.db-wal"), dir.path("app.db-wal"));
    }

    const auto aside = set_older_aside(file, 2);

    ASSERT_TRUE(aside.has_value()) << aside.error().detail;
    ASSERT_TRUE(aside->has_value());
    EXPECT_FALSE(std::filesystem::exists(dir.path("app.db-wal")));
    EXPECT_EQ(note_in(**aside), "in the wal");
}

TEST(DbVersionTest, NoFileANewFileAndACurrentFileStayWhereTheyAre) {
    const Temp_dir dir{"aside_none"};
    const auto missing = dir.path("missing.db");
    const auto fresh = dir.path("fresh.db");
    const auto current = dir.path("current.db");
    write_file(fresh, 0, "fresh");
    write_file(current, 2, "current");

    for (const auto& file : {missing, fresh, current}) {
        const auto aside = set_older_aside(file, 2);
        ASSERT_TRUE(aside.has_value()) << aside.error().detail;
        EXPECT_FALSE(aside->has_value()) << file;
    }
    EXPECT_FALSE(std::filesystem::exists(missing));
    EXPECT_EQ(note_in(fresh), "fresh");
    EXPECT_EQ(note_in(current), "current");
}

TEST(DbVersionTest, AFileOfANewerVersionIsRefusedAndNotTouched) {
    const Temp_dir dir{"aside_newer"};
    const auto file = dir.path("app.db");
    write_file(file, 3, "newer");

    const auto aside = set_older_aside(file, 2);

    ASSERT_FALSE(aside.has_value());
    EXPECT_EQ(aside.error().code, Error_code::conflict);
    EXPECT_EQ(version_of(file), 3);
    EXPECT_EQ(note_in(file), "newer");
}

TEST(DbVersionTest, AFileSomeoneElseHasOpenIsRefusedAndStays) {
    const Temp_dir dir{"aside_open"};
    const auto file = dir.path("app.db");
    write_file(file, 1, "in use");
    const auto other = open_db(file);
    ASSERT_NE(other, nullptr);
    other->locked([](SQLite::Database& database) { database.exec("UPDATE Note SET text = 'still in use'"); });

    const auto aside = set_older_aside(file, 2);

    ASSERT_FALSE(aside.has_value());
    EXPECT_EQ(aside.error().code, Error_code::conflict);
    EXPECT_TRUE(std::filesystem::exists(file));
    EXPECT_FALSE(std::filesystem::exists(dir.path("app-v1.db")));
}

}  // namespace
