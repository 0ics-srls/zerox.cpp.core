#include <gtest/gtest.h>

#include <SQLiteCpp/Statement.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <zerox/testing/sample_records.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/core/utc_time.hpp>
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
using zerox::testing::Recording;
using zerox::testing::Session;
using zerox::testing::Tip_shape;
using zerox::testing::current_player_id;
using zerox::db::Sqlite_db;
using zerox::db::Sqlite_repository;
using zerox::testing::a_cue;
using zerox::testing::a_player;
using zerox::testing::a_recording;
using zerox::testing::a_session;
using zerox::testing::open_db;
using zerox::testing::Temp_dir;
// A player row for the cue's foreign key: the cue's player must exist.
Id seed_player(const std::shared_ptr<Sqlite_db>& db) {
    auto created = Sqlite_repository<Player>::create(db);
    EXPECT_TRUE(created.has_value());
    if (!created.has_value()) return Id{0};
    auto saved = (*created)->save(a_player());
    EXPECT_TRUE(saved.has_value());
    return saved.has_value() ? *saved : Id{0};
}
// A cue of the seeded player: the session's cue foreign key needs it when the session holds one.
Id seed_cue(const std::shared_ptr<Sqlite_db>& db, Id player) {
    auto cues_created = Sqlite_repository<Cue>::create(db);
    EXPECT_TRUE(cues_created.has_value());
    if (!cues_created.has_value()) return Id{0};
    auto saved = (*cues_created)->save(a_cue(player));
    EXPECT_TRUE(saved.has_value());
    return saved.has_value() ? *saved : Id{0};
}

struct Column {
    std::string name;
    std::string type;
    std::int64_t pk;
    bool notnull;
};

std::vector<Column> table_info(Sqlite_db& db, const std::string& table) {
    std::vector<Column> columns;
    db.locked([&](SQLite::Database& database) {
        SQLite::Statement pragma(database, "PRAGMA table_info(\"" + table + "\")");
        while (pragma.executeStep()) {
            columns.push_back(
                {pragma.getColumn(1).getString(), pragma.getColumn(2).getString(),
                 pragma.getColumn(5).getInt64(), pragma.getColumn(3).getInt64() != 0});
        }
    });
    return columns;
}

TEST(SqliteRepositoryTest, CreateMakesTheTableWithTheDeclaredColumnsAndTypes) {
    Temp_dir dir{"repo_create"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    seed_player(db);  // The Cue table's foreign key needs the Player table.
    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(created.has_value());

    const auto columns = table_info(*db, "Cue");
    ASSERT_EQ(columns.size(), 6u);
    EXPECT_EQ(columns[0].name, "id");
    EXPECT_EQ(columns[0].type, "INTEGER");
    EXPECT_EQ(columns[0].pk, 1);
    EXPECT_EQ(columns[1].name, "player");
    EXPECT_EQ(columns[1].type, "INTEGER");
    EXPECT_EQ(columns[1].pk, 0);
    EXPECT_EQ(columns[2].name, "name");
    EXPECT_EQ(columns[2].type, "TEXT");
    EXPECT_EQ(columns[3].name, "mass");
    EXPECT_EQ(columns[3].type, "REAL");
    EXPECT_EQ(columns[4].name, "tip_radius");
    EXPECT_EQ(columns[4].type, "REAL");
    EXPECT_EQ(columns[5].name, "tip");
    EXPECT_EQ(columns[5].type, "TEXT");
}

TEST(SqliteRepositoryTest, SaveNewCueReturnsANewIdAndLoadByIdReturnsItMemberByMember) {
    Temp_dir dir{"repo_save"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    const Id player = seed_player(db);
    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(created.has_value());
    auto repo = *created;

    const Cue cue = a_cue(player);
    auto saved = repo->save(cue);
    ASSERT_TRUE(saved.has_value());
    EXPECT_GT(saved->value, 0);

    auto found = repo->load(*saved);
    ASSERT_TRUE(found.has_value());
    ASSERT_TRUE(found->has_value());
    const Cue& got = **found;
    EXPECT_EQ(got.id.value, saved->value);
    EXPECT_EQ(got.player.value, cue.player.value);
    EXPECT_EQ(got.name, cue.name);
    EXPECT_DOUBLE_EQ(got.mass, cue.mass);
    EXPECT_DOUBLE_EQ(got.tip_radius, cue.tip_radius);
    EXPECT_EQ(got.tip, cue.tip);
}

TEST(SqliteRepositoryTest, SaveWithAnExistingIdReplacesTheRow) {
    Temp_dir dir{"repo_replace"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    const Id player = seed_player(db);
    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(created.has_value());
    auto repo = *created;

    const auto saved = repo->save(a_cue(player));
    ASSERT_TRUE(saved.has_value());

    Cue replacement = a_cue(player);
    replacement.id = *saved;
    replacement.name = "Nuova";
    const auto saved_again = repo->save(replacement);
    ASSERT_TRUE(saved_again.has_value());
    EXPECT_EQ(saved_again->value, saved->value);

    auto all = repo->load(Load_options{});
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(all->rows.size(), 1u);
    EXPECT_EQ(all->rows[0].name, "Nuova");
}

TEST(SqliteRepositoryTest, EnumIsStoredAsItsDeclaredName) {
    Temp_dir dir{"repo_enum"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    const Id player = seed_player(db);
    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(created.has_value());
    auto repo = *created;

    Cue cue = a_cue(player);
    cue.tip = Tip_shape::nickel;
    const auto saved = repo->save(cue);
    ASSERT_TRUE(saved.has_value());

    db->locked([&](SQLite::Database& database) {
        SQLite::Statement select(database, "SELECT tip FROM Cue WHERE id = ?1");
        select.bind(1, saved->value);
        ASSERT_TRUE(select.executeStep());
        EXPECT_EQ(select.getColumn(0).getString(), "nickel");
    });
}

TEST(SqliteRepositoryTest, UnknownEnumNameReadsAsStorageErrorNamingTheColumn) {
    Temp_dir dir{"repo_bad_enum"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    const Id player = seed_player(db);
    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(created.has_value());
    auto repo = *created;

    const auto saved = repo->save(a_cue(player));
    ASSERT_TRUE(saved.has_value());

    db->locked([&](SQLite::Database& database) {
        SQLite::Statement update(database, "UPDATE Cue SET tip = ?1 WHERE id = ?2");
        update.bind(1, "spercuno");
        update.bind(2, saved->value);
        EXPECT_EQ(update.exec(), 1);
    });

    auto found = repo->load(*saved);
    ASSERT_FALSE(found.has_value());
    EXPECT_EQ(found.error().code, Error_code::storage);
    EXPECT_EQ(found.error().field, "tip");
}

TEST(SqliteRepositoryTest, LoadByIdOfAnUnknownIdReturnsEmptyOptional) {
    Temp_dir dir{"repo_get_unknown"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    seed_player(db);  // The Cue table's foreign key needs the Player table.
    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(created.has_value());
    auto repo = *created;

    auto found = repo->load(Id{999});
    ASSERT_TRUE(found.has_value());
    EXPECT_FALSE(found->has_value());
}

TEST(SqliteRepositoryTest, RemoveDeletesTheRow) {
    Temp_dir dir{"repo_remove"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    const Id player = seed_player(db);
    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(created.has_value());
    auto repo = *created;

    const auto saved = repo->save(a_cue(player));
    ASSERT_TRUE(saved.has_value());
    EXPECT_TRUE(repo->remove(*saved).has_value());

    auto all = repo->load(Load_options{});
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(all->rows.size(), 0u);
}

TEST(SqliteRepositoryTest, RemoveUnknownIdReturnsNotFound) {
    Temp_dir dir{"repo_remove_unknown"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    seed_player(db);  // The Cue table's foreign key needs the Player table.
    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(created.has_value());
    auto repo = *created;

    auto removed = repo->remove(Id{999});
    ASSERT_FALSE(removed.has_value());
    EXPECT_EQ(removed.error().code, Error_code::not_found);
}

TEST(SqliteRepositoryTest, CreateOnATableWithOtherColumnsReturnsStorageError) {
    Temp_dir dir{"repo_mismatch"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) {
        database.exec("CREATE TABLE Cue (id INTEGER PRIMARY KEY, player INTEGER, name TEXT, mass REAL, "
                      "tip_radius REAL, tip TEXT, extra TEXT)");
    });

    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_FALSE(created.has_value());
    EXPECT_EQ(created.error().code, Error_code::storage);
    EXPECT_NE(created.error().detail.find("Cue"), std::string::npos);
}

TEST(SqliteRepositoryTest, CreateOnATableWhoseIdIsNotThePrimaryKeyReturnsStorageError) {
    Temp_dir dir{"repo_no_pk"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    db->locked([&](SQLite::Database& database) {
        database.exec("CREATE TABLE Cue (id INTEGER, player INTEGER, name TEXT, mass REAL, "
                      "tip_radius REAL, tip TEXT)");
    });

    auto created = Sqlite_repository<Cue>::create(db);
    ASSERT_FALSE(created.has_value());
    EXPECT_EQ(created.error().code, Error_code::storage);
}

TEST(SqliteRepositoryTest, PlayerAndCurrentPlayerRoundTrip) {
    Temp_dir dir{"repo_roundtrip"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);

    auto players_created = Sqlite_repository<Player>::create(db);
    ASSERT_TRUE(players_created.has_value());
    auto players = *players_created;
    auto cues_created = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(cues_created.has_value());
    auto cues = *cues_created;
    auto current_players_created = Sqlite_repository<Current_player>::create(db);
    ASSERT_TRUE(current_players_created.has_value());
    auto current_players = *current_players_created;

    const auto saved_player = players->save(a_player());
    ASSERT_TRUE(saved_player.has_value());
    auto got_player = players->load(*saved_player);
    ASSERT_TRUE(got_player.has_value());
    ASSERT_TRUE(got_player->has_value());
    EXPECT_EQ((*got_player)->name, a_player().name);

    const auto saved_cue = cues->save(a_cue(*saved_player));
    ASSERT_TRUE(saved_cue.has_value());
    auto got_cue = cues->load(*saved_cue);
    ASSERT_TRUE(got_cue.has_value());
    ASSERT_TRUE(got_cue->has_value());
    EXPECT_EQ((*got_cue)->player.value, saved_player->value);

    const Current_player current_player{current_player_id, *saved_player, *saved_cue};
    const auto saved_current_player = current_players->save(current_player);
    ASSERT_TRUE(saved_current_player.has_value());
    auto got_current_player = current_players->load(current_player_id);
    ASSERT_TRUE(got_current_player.has_value());
    ASSERT_TRUE(got_current_player->has_value());
    EXPECT_EQ((*got_current_player)->player.value, saved_player->value);
    EXPECT_EQ((*got_current_player)->cue.value, saved_cue->value);
}

TEST(SqliteRepositoryTest, SessionWithEveryMemberSetRoundTrips) {
    Temp_dir dir{"repo_session_full"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    const Id player = seed_player(db);
    const Id cue = seed_cue(db, player);
    auto created = Sqlite_repository<Session>::create(db);
    ASSERT_TRUE(created.has_value()) << (created.has_value() ? "" : created.error().detail);
    auto repo = *created;

    Session session = a_session(player);
    session.cue = cue;
    session.shots = 42;
    session.finished = true;
    session.started = zerox::core::Utc_time{std::chrono::microseconds{1797811200000000 + 1800000000}};
    session.ended = zerox::core::Utc_time{std::chrono::microseconds{1797811200000000 + 2700000000}};
    session.score = 0.25;
    session.note = "nota";
    session.tip = Tip_shape::nickel;
    const auto saved = repo->save(session);
    ASSERT_TRUE(saved.has_value());

    auto found = repo->load(*saved);
    ASSERT_TRUE(found.has_value());
    ASSERT_TRUE(found->has_value());
    const Session& got = **found;
    EXPECT_EQ(got.id.value, saved->value);
    EXPECT_EQ(got.player.value, player.value);
    EXPECT_EQ(got.cue, cue);
    EXPECT_EQ(got.shots, 42);
    EXPECT_EQ(got.finished, true);
    EXPECT_EQ(got.started, session.started);
    EXPECT_EQ(got.ended, session.ended);
    EXPECT_EQ(got.score, 0.25);
    EXPECT_EQ(got.note, "nota");
    EXPECT_EQ(got.tip, Tip_shape::nickel);
}

TEST(SqliteRepositoryTest, SessionWithEveryOptionalEmptyRoundTrips) {
    Temp_dir dir{"repo_session_empty"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    const Id player = seed_player(db);
    seed_cue(db, player);
    auto created = Sqlite_repository<Session>::create(db);
    ASSERT_TRUE(created.has_value()) << (created.has_value() ? "" : created.error().detail);
    auto repo = *created;

    Session session = a_session(player);  // every optional empty, the standard row
    const auto saved = repo->save(session);
    ASSERT_TRUE(saved.has_value());

    auto found = repo->load(*saved);
    ASSERT_TRUE(found.has_value());
    ASSERT_TRUE(found->has_value());
    const Session& got = **found;
    EXPECT_FALSE(got.cue.has_value());
    EXPECT_FALSE(got.ended.has_value());
    EXPECT_FALSE(got.score.has_value());
    EXPECT_FALSE(got.note.has_value());
    EXPECT_FALSE(got.tip.has_value());
    EXPECT_EQ(got.shots, 0);
    EXPECT_EQ(got.finished, false);
}

TEST(SqliteRepositoryTest, UnreadableBoolAndEnumTextReadAsStorageErrorNamingTheColumn) {
    Temp_dir dir{"repo_session_bad_values"};
    auto db = open_db(dir.path("repo.db"));
    ASSERT_NE(db, nullptr);
    const Id player = seed_player(db);
    seed_cue(db, player);
    auto created = Sqlite_repository<Session>::create(db);
    ASSERT_TRUE(created.has_value()) << (created.has_value() ? "" : created.error().detail);
    auto repo = *created;

    const auto saved = repo->save(a_session(player));
    ASSERT_TRUE(saved.has_value());

    db->locked([&](SQLite::Database& database) {
        SQLite::Statement update(database, "UPDATE Session SET finished = ?1 WHERE id = ?2");
        update.bind(1, static_cast<std::int64_t>(2));
        update.bind(2, saved->value);
        EXPECT_EQ(update.exec(), 1);
    });
    auto found = repo->load(*saved);
    ASSERT_FALSE(found.has_value());
    EXPECT_EQ(found.error().code, Error_code::storage);
    EXPECT_EQ(found.error().field, "finished");

    db->locked([&](SQLite::Database& database) {
        // The bool is read before the tip: put it back to a valid value so the tip is the refusal.
        SQLite::Statement update(database, "UPDATE Session SET finished = ?1, tip = ?2 WHERE id = ?3");
        update.bind(1, static_cast<std::int64_t>(1));
        update.bind(2, "spercuno");
        update.bind(3, saved->value);
        EXPECT_EQ(update.exec(), 1);
    });
    auto bad_tip = repo->load(*saved);
    ASSERT_FALSE(bad_tip.has_value());
    EXPECT_EQ(bad_tip.error().code, Error_code::storage);
    EXPECT_EQ(bad_tip.error().field, "tip");
}

TEST(SqliteRepositoryTest, CreateMakesTheRecordingTableWithBlobAndIntegerColumns) {
    Temp_dir dir{"repo_recording_create"};
    auto db = open_db(dir.path("recording.db"));
    ASSERT_NE(db, nullptr);
    auto created = Sqlite_repository<Recording>::create(db);
    ASSERT_TRUE(created.has_value());

    const auto columns = table_info(*db, "Recording");
    ASSERT_EQ(columns.size(), 5u);
    EXPECT_EQ(columns[0].name, "id");
    EXPECT_EQ(columns[0].type, "INTEGER");
    EXPECT_EQ(columns[1].name, "length");
    EXPECT_EQ(columns[1].type, "INTEGER");
    EXPECT_TRUE(columns[1].notnull);
    EXPECT_EQ(columns[2].name, "data");
    EXPECT_EQ(columns[2].type, "BLOB");
    EXPECT_TRUE(columns[2].notnull);
    EXPECT_EQ(columns[3].name, "pause");
    EXPECT_EQ(columns[3].type, "INTEGER");
    EXPECT_FALSE(columns[3].notnull);
    EXPECT_EQ(columns[4].name, "thumbnail");
    EXPECT_EQ(columns[4].type, "BLOB");
    EXPECT_FALSE(columns[4].notnull);
}

TEST(SqliteRepositoryTest, RecordingWithEveryMemberSetRoundTrips) {
    Temp_dir dir{"repo_recording_roundtrip"};
    auto db = open_db(dir.path("recording.db"));
    ASSERT_NE(db, nullptr);
    auto created = Sqlite_repository<Recording>::create(db);
    ASSERT_TRUE(created.has_value());

    auto saved = (*created)->save(a_recording());
    ASSERT_TRUE(saved.has_value());
    auto found = (*created)->load(*saved);
    ASSERT_TRUE(found.has_value());
    ASSERT_TRUE(found->has_value());
    const Recording& loaded = found->value();
    EXPECT_EQ(loaded.id, *saved);
    EXPECT_EQ(loaded.length, std::chrono::milliseconds{1500});
    EXPECT_EQ(loaded.data, (zerox::core::Bytes{std::byte{0x00}, std::byte{0xFF}}));
    EXPECT_EQ(loaded.pause, std::chrono::milliseconds{250});
    EXPECT_EQ(loaded.thumbnail, (zerox::core::Bytes{std::byte{0x89}, std::byte{0x50}}));
}

TEST(SqliteRepositoryTest, RecordingWithEveryOptionalEmptyRoundTrips) {
    Temp_dir dir{"repo_recording_empty"};
    auto db = open_db(dir.path("recording.db"));
    ASSERT_NE(db, nullptr);
    auto created = Sqlite_repository<Recording>::create(db);
    ASSERT_TRUE(created.has_value());

    auto saved = (*created)->save(zerox::core::Describe<Recording>::standard());
    ASSERT_TRUE(saved.has_value());
    auto found = (*created)->load(*saved);
    ASSERT_TRUE(found.has_value());
    ASSERT_TRUE(found->has_value());
    const Recording& loaded = found->value();
    EXPECT_EQ(loaded.id, *saved);
    EXPECT_EQ(loaded.length, std::chrono::milliseconds{0});
    EXPECT_TRUE(loaded.data.empty());
    EXPECT_FALSE(loaded.pause.has_value());
    EXPECT_FALSE(loaded.thumbnail.has_value());
}

TEST(SqliteRepositoryTest, AnEmptyBlobIsStoredAsAZeroLengthBlobNotNull) {
    Temp_dir dir{"repo_recording_empty_blob"};
    auto db = open_db(dir.path("recording.db"));
    ASSERT_NE(db, nullptr);
    auto created = Sqlite_repository<Recording>::create(db);
    ASSERT_TRUE(created.has_value());

    auto saved = (*created)->save(zerox::core::Describe<Recording>::standard());
    ASSERT_TRUE(saved.has_value());
    db->locked([&](SQLite::Database& database) {
        SQLite::Statement select(database, "SELECT typeof(data), length(data) FROM Recording");
        EXPECT_TRUE(select.executeStep());
        EXPECT_EQ(select.getColumn(0).getString(), "blob");
        EXPECT_EQ(select.getColumn(1).getInt64(), 0);
    });
    auto found = (*created)->load(*saved);
    ASSERT_TRUE(found.has_value());
    ASSERT_TRUE(found->has_value());
    EXPECT_TRUE(found->value().data.empty());
}

}  // namespace