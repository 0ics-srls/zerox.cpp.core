#include <gtest/gtest.h>

#include <SQLiteCpp/Statement.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <zerox/testing/sample_records.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/testing/sample_schemas.hpp>
#include <zerox/db/sqlite_db.hpp>
#include <zerox/db/sqlite_repository.hpp>
#include <zerox/testing/sample_builders.hpp>
#include <zerox/testing/sqlite.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::testing::Cue;
using zerox::core::Error_code;
using zerox::core::Id;
using zerox::core::Load_options;
using zerox::testing::Player;
using zerox::testing::Current_player;
using zerox::testing::Session;
using zerox::testing::current_player_id;
using zerox::db::Sqlite_db;
using zerox::db::Sqlite_repository;
using zerox::testing::a_cue;
using zerox::testing::a_player;
using zerox::testing::a_session;
using zerox::testing::open_db;
using zerox::testing::Temp_dir;

struct ForeignKey {
    std::string table;
    std::string from;
    std::string to;
    std::string on_delete;
};

std::vector<ForeignKey> foreign_keys(Sqlite_db& db, const std::string& table) {
    std::vector<ForeignKey> keys;
    db.locked([&](SQLite::Database& database) {
        SQLite::Statement pragma(database, "PRAGMA foreign_key_list(\"" + table + "\")");
        while (pragma.executeStep()) {
            keys.push_back({pragma.getColumn(2).getString(), pragma.getColumn(3).getString(),
                            pragma.getColumn(4).getString(), pragma.getColumn(6).getString()});
        }
    });
    return keys;
}

struct Index {
    std::string name;
    bool unique = false;
    std::vector<std::string> columns;
};

std::vector<Index> indexes(Sqlite_db& db, const std::string& table) {
    std::vector<Index> result;
    db.locked([&](SQLite::Database& database) {
        std::vector<std::pair<std::string, bool>> listed;
        SQLite::Statement pragma(database, "PRAGMA index_list(\"" + table + "\")");
        while (pragma.executeStep()) {
            listed.emplace_back(pragma.getColumn(1).getString(), pragma.getColumn(2).getInt() != 0);
        }
        for (const auto& [name, unique] : listed) {
            Index index;
            index.name = name;
            index.unique = unique;
            SQLite::Statement info(database, "PRAGMA index_info(\"" + name + "\")");
            while (info.executeStep()) {
                index.columns.push_back(info.getColumn(2).getString());
            }
            result.push_back(index);
        }
    });
    return result;
}

struct Column {
    std::string name;
    std::string type;
    int notnull = 0;
};

std::vector<Column> table_info(Sqlite_db& db, const std::string& table) {
    std::vector<Column> columns;
    db.locked([&](SQLite::Database& database) {
        SQLite::Statement pragma(database, "PRAGMA table_info(\"" + table + "\")");
        while (pragma.executeStep()) {
            columns.push_back({pragma.getColumn(1).getString(), pragma.getColumn(2).getString(),
                               pragma.getColumn(3).getInt()});
        }
    });
    return columns;
}

std::shared_ptr<Sqlite_repository<Player>> create_players(const std::shared_ptr<Sqlite_db>& db) {
    auto created = Sqlite_repository<Player>::create(db);
    EXPECT_TRUE(created.has_value());
    return created.has_value() ? *created : nullptr;
}

TEST(SqliteSchemaTest, CueTableDeclaresItsPlayerForeignKeyWithRestrict) {
    Temp_dir dir{"schema_cue_fk"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    ASSERT_TRUE(create_players(db) != nullptr);
    ASSERT_TRUE(Sqlite_repository<Cue>::create(db).has_value());

    const auto keys = foreign_keys(*db, "Cue");
    ASSERT_EQ(keys.size(), 1u);
    EXPECT_EQ(keys[0].table, "Player");
    EXPECT_EQ(keys[0].from, "player");
    EXPECT_EQ(keys[0].to, "id");
    EXPECT_EQ(keys[0].on_delete, "RESTRICT");
}

TEST(SqliteSchemaTest, CurrentPlayerTableDeclaresBothForeignKeys) {
    Temp_dir dir{"schema_current_player_fks"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);
    ASSERT_TRUE(Sqlite_repository<Cue>::create(db).has_value());
    ASSERT_TRUE(Sqlite_repository<Current_player>::create(db).has_value());

    const auto keys = foreign_keys(*db, "Current_player");
    ASSERT_EQ(keys.size(), 2u);
    bool has_player = false;
    bool has_cue = false;
    for (const auto& key : keys) {
        if (key.from == "player") {
            has_player = key.table == "Player" && key.to == "id";
        }
        if (key.from == "cue") {
            has_cue = key.table == "Cue" && key.to == "id";
        }
    }
    EXPECT_TRUE(has_player);
    EXPECT_TRUE(has_cue);
}

TEST(SqliteSchemaTest, EveryForeignKeyColumnHasAnIndex) {
    Temp_dir dir{"schema_fk_index"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    ASSERT_TRUE(create_players(db) != nullptr);
    ASSERT_TRUE(Sqlite_repository<Cue>::create(db).has_value());

    bool found = false;
    for (const auto& index : indexes(*db, "Cue")) {
        found = found || (index.columns.size() == 1 && index.columns[0] == "player");
    }
    EXPECT_TRUE(found);
}

TEST(SqliteSchemaTest, PlayerNameHasAUniqueIndex) {
    Temp_dir dir{"schema_player_unique"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    ASSERT_TRUE(Sqlite_repository<Player>::create(db).has_value());

    bool found = false;
    for (const auto& index : indexes(*db, "Player")) {
        found = found || (index.unique && index.columns.size() == 1 && index.columns[0] == "name");
    }
    EXPECT_TRUE(found);
}

TEST(SqliteSchemaTest, EveryColumnButTheIdIsNotNull) {
    Temp_dir dir{"schema_not_null"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    ASSERT_TRUE(create_players(db) != nullptr);
    ASSERT_TRUE(Sqlite_repository<Cue>::create(db).has_value());

    const auto columns = table_info(*db, "Cue");
    ASSERT_EQ(columns.size(), 6u);
    for (const auto& column : columns) {
        if (column.name == "id") {
            continue;
        }
        EXPECT_EQ(column.notnull, 1) << column.name;
    }
}

TEST(SqliteSchemaTest, SavingACueOfAPlayerThatDoesNotExistIsRefusedByTheDb) {
    Temp_dir dir{"schema_save_bad_fk"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);
    auto cues_created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(cues_created.has_value());
    auto cues = *cues_created;

    auto saved = cues->save(a_cue(Id{999}));
    EXPECT_FALSE(saved.has_value());

    auto all = cues->load(Load_options{});
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(all->rows.size(), 0u);
}

TEST(SqliteSchemaTest, RemovingAPlayerThatACueReferencesIsRefusedByTheDb) {
    Temp_dir dir{"schema_remove_referenced"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);
    auto cues_created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(cues_created.has_value());
    auto cues = *cues_created;

    const auto saved_player = players->save(a_player());
    ASSERT_TRUE(saved_player.has_value());
    const auto saved_cue = cues->save(a_cue(*saved_player));
    ASSERT_TRUE(saved_cue.has_value());

    auto removed = players->remove(*saved_player);
    EXPECT_FALSE(removed.has_value());

    auto still_there = players->load(*saved_player);
    ASSERT_TRUE(still_there.has_value());
    EXPECT_TRUE(still_there->has_value());
}

TEST(SqliteSchemaTest, SavingASecondPlayerWithTheSameNameIsRefusedByTheDb) {
    Temp_dir dir{"schema_duplicate_name"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);

    const auto first = players->save(a_player());
    ASSERT_TRUE(first.has_value());

    auto second = players->save(a_player());
    EXPECT_FALSE(second.has_value());
}

TEST(SqliteSchemaTest, CueTableHasItsDeclaredIndexOnPlayerAndMass) {
    Temp_dir dir{"schema_cue_index"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    ASSERT_TRUE(create_players(db) != nullptr);
    ASSERT_TRUE(Sqlite_repository<Cue>::create(db).has_value());

    bool found = false;
    for (const auto& index : indexes(*db, "Cue")) {
        if (index.name == "Cue_player_mass_index") {
            found = true;
            EXPECT_FALSE(index.unique);
            EXPECT_EQ(index.columns, (std::vector<std::string>{"player", "mass"}));
        }
    }
    EXPECT_TRUE(found);
}

TEST(SqliteSchemaTest, AnExistingCueTableWithoutItsDeclaredIndexIsRefusedNamingTheIndex) {
    Temp_dir dir{"schema_existing_table_without_index"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    ASSERT_TRUE(create_players(db) != nullptr);
    db->locked([&](SQLite::Database& database) {
        database.exec("CREATE TABLE Cue (id INTEGER PRIMARY KEY, player INTEGER NOT NULL, name TEXT NOT NULL, "
                      "mass REAL NOT NULL, tip_radius REAL NOT NULL, tip TEXT NOT NULL, "
                      "FOREIGN KEY (player) REFERENCES Player(id) ON DELETE RESTRICT)");
        database.exec("CREATE INDEX Cue_player_fk ON Cue (player)");
    });

    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_FALSE(created.has_value());
    EXPECT_EQ(created.error().code, Error_code::storage);
    EXPECT_NE(created.error().detail.find("Cue_player_mass_index"), std::string::npos);
}

TEST(SqliteSchemaTest, AnExistingCueTableWithoutItsForeignKeyIsRefusedNamingTheTable) {
    Temp_dir dir{"schema_existing_table_without_fk"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) {
        database.exec("CREATE TABLE Cue (id INTEGER PRIMARY KEY, player INTEGER NOT NULL, name TEXT NOT NULL, "
                      "mass REAL NOT NULL, tip_radius REAL NOT NULL, tip TEXT NOT NULL)");
    });

    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_FALSE(created.has_value());
    EXPECT_EQ(created.error().code, Error_code::storage);
    EXPECT_NE(created.error().detail.find("Cue"), std::string::npos);
}

TEST(SqliteSchemaTest, ACueOfAnUnknownPlayerIsInvalidNamingPlayer) {
    Temp_dir dir{"schema_error_unknown_player"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    ASSERT_TRUE(create_players(db) != nullptr);
    auto cues_created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(cues_created.has_value());
    auto cues = *cues_created;

    auto saved = cues->save(a_cue(Id{999}));
    ASSERT_FALSE(saved.has_value());
    EXPECT_EQ(saved.error().code, Error_code::invalid);
    EXPECT_EQ(saved.error().field, "player");
    EXPECT_NE(saved.error().detail.find("Player"), std::string::npos);
    EXPECT_NE(saved.error().detail.find("999"), std::string::npos);
}

TEST(SqliteSchemaTest, ACurrentPlayerWithAnUnknownCueIsInvalidNamingCue) {
    Temp_dir dir{"schema_error_unknown_cue"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);
    const auto saved_player = players->save(a_player());
    ASSERT_TRUE(saved_player.has_value());
    auto cues_created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(cues_created.has_value());
    auto current_players_created = Sqlite_repository<Current_player>::create(db);
    ASSERT_TRUE(current_players_created.has_value());
    auto current_players = *current_players_created;

    auto saved = current_players->save(Current_player{current_player_id, *saved_player, Id{999}});
    ASSERT_FALSE(saved.has_value());
    EXPECT_EQ(saved.error().code, Error_code::invalid);
    EXPECT_EQ(saved.error().field, "cue");
}

TEST(SqliteSchemaTest, ASecondPlayerWithTheSameNameIsAConflictNamingName) {
    Temp_dir dir{"schema_error_duplicate_name"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);

    const auto first = players->save(a_player());
    ASSERT_TRUE(first.has_value());

    auto second = players->save(a_player());
    ASSERT_FALSE(second.has_value());
    EXPECT_EQ(second.error().code, Error_code::conflict);
    EXPECT_EQ(second.error().field, "name");
}

TEST(SqliteSchemaTest, RemovingAReferencedPlayerIsAConflictNamingTheReferencingMember) {
    Temp_dir dir{"schema_error_remove_referenced_player"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);
    auto cues_created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(cues_created.has_value());
    auto cues = *cues_created;

    const auto saved_player = players->save(a_player());
    ASSERT_TRUE(saved_player.has_value());
    const auto saved_cue = cues->save(a_cue(*saved_player));
    ASSERT_TRUE(saved_cue.has_value());

    auto removed = players->remove(*saved_player);
    ASSERT_FALSE(removed.has_value());
    EXPECT_EQ(removed.error().code, Error_code::conflict);
    EXPECT_EQ(removed.error().field, "id");
    EXPECT_NE(removed.error().detail.find("Cue.player"), std::string::npos);
}

TEST(SqliteSchemaTest, RemovingTheCueOfTheCurrentPlayerIsAConflictNamingCurrentPlayerCue) {
    Temp_dir dir{"schema_error_remove_referenced_cue"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);
    auto cues_created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(cues_created.has_value());
    auto cues = *cues_created;
    auto current_players_created = Sqlite_repository<Current_player>::create(db);
    ASSERT_TRUE(current_players_created.has_value());
    auto current_players = *current_players_created;

    const auto saved_player = players->save(a_player());
    ASSERT_TRUE(saved_player.has_value());
    const auto saved_cue = cues->save(a_cue(*saved_player));
    ASSERT_TRUE(saved_cue.has_value());
    const Current_player current_player{current_player_id, *saved_player, *saved_cue};
    const auto saved_current = current_players->save(current_player);
    ASSERT_TRUE(saved_current.has_value());

    auto removed = cues->remove(*saved_cue);
    ASSERT_FALSE(removed.has_value());
    EXPECT_EQ(removed.error().code, Error_code::conflict);
    EXPECT_EQ(removed.error().field, "id");
    EXPECT_NE(removed.error().detail.find("Current_player.cue"), std::string::npos);
}

TEST(SqliteSchemaTest, SessionTableDeclaresItsColumnTypesAndNotNullOnlyOnNonOptionals) {
    Temp_dir dir{"schema_session_columns"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    // The Session table's foreign keys need their parent tables to exist.
    ASSERT_TRUE(create_players(db) != nullptr);
    ASSERT_TRUE(Sqlite_repository<Cue>::create(db).has_value());
    ASSERT_TRUE(Sqlite_repository<Session>::create(db).has_value());

    const auto columns = table_info(*db, "Session");
    ASSERT_EQ(columns.size(), 10u);
    const std::pair<std::string_view, std::pair<std::string_view, int>> expected[]{
        {"id", {"INTEGER", 0}},         {"player", {"INTEGER", 1}},
        {"cue", {"INTEGER", 0}},        {"shots", {"INTEGER", 1}},
        {"finished", {"INTEGER", 1}},   {"started", {"INTEGER", 1}},
        {"ended", {"INTEGER", 0}},      {"score", {"REAL", 0}},
        {"note", {"TEXT", 0}},          {"tip", {"TEXT", 0}},
    };
    for (std::size_t i = 0; i < 10; ++i) {
        EXPECT_EQ(columns[i].name, expected[i].first) << columns[i].name;
        EXPECT_EQ(columns[i].type, expected[i].second.first) << columns[i].name;
        EXPECT_EQ(columns[i].notnull, expected[i].second.second) << columns[i].name;
    }
}

TEST(SqliteSchemaTest, ASessionTableWithEndedNotNullIsRefusedNamingTheTable) {
    Temp_dir dir{"schema_session_ended_not_null"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) {
        database.exec("CREATE TABLE Session (id INTEGER PRIMARY KEY, player INTEGER NOT NULL, "
                      "cue INTEGER, shots INTEGER NOT NULL, finished INTEGER NOT NULL, "
                      "started INTEGER NOT NULL, ended INTEGER NOT NULL, score REAL, note TEXT, tip TEXT)");
    });

    auto created = Sqlite_repository<Session>::create(db);
    ASSERT_FALSE(created.has_value());
    EXPECT_EQ(created.error().code, Error_code::storage);
    EXPECT_NE(created.error().detail.find("Session"), std::string::npos);
}

TEST(SqliteSchemaTest, ASessionWithAnEmptyCueSavesAndOneWithAnUnknownCueIsInvalidNamingCue) {
    Temp_dir dir{"schema_session_cue_fk"};
    auto db = open_db(dir.path("schema.db"));
    ASSERT_NE(db, nullptr);
    auto players = create_players(db);
    ASSERT_NE(players, nullptr);
    // The Session table's cue foreign key needs the Cue table to exist.
    ASSERT_TRUE(Sqlite_repository<Cue>::create(db).has_value());
    auto sessions_created = Sqlite_repository<Session>::create(db);
    ASSERT_TRUE(sessions_created.has_value());
    auto sessions = *sessions_created;

    // The standard session's player is 1 and its cue is empty: no parent to find.
    Player player = a_player();
    player.id = Id{1};
    ASSERT_TRUE(players->save(player).has_value());
    auto saved = sessions->save(a_session(Id{1}));
    ASSERT_TRUE(saved.has_value()) << (saved.has_value() ? "" : saved.error().detail);

    Session with_unknown_cue = a_session(Id{1});
    with_unknown_cue.cue = Id{999};
    auto refused = sessions->save(with_unknown_cue);
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().code, Error_code::invalid);
    EXPECT_EQ(refused.error().field, "cue");
}

}  // namespace