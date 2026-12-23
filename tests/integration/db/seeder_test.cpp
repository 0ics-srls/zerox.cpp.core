#include <gtest/gtest.h>

#include <SQLiteCpp/Database.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <vector>

#include <zerox/testing/sample_records.hpp>
#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/core/seed_rows.hpp>
#include <zerox/testing/sample_schemas.hpp>
#include <zerox/db/seeder.hpp>
#include <zerox/db/sqlite_db.hpp>
#include <zerox/db/sqlite_repository.hpp>
#include <zerox/testing/sample_builders.hpp>
#include <zerox/testing/sqlite.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::testing::Cue;
using zerox::testing::Current_player;
using zerox::core::Describe;
using zerox::core::Error_code;
using zerox::core::Id;
using zerox::core::Load_options;
using zerox::testing::Player;
using zerox::core::Seed_rows;
using zerox::testing::current_player_id;
using zerox::db::parents_first;
using zerox::db::Seeder;
using zerox::db::Sqlite_db;
using zerox::db::Sqlite_repository;
using zerox::testing::a_cue;
using zerox::testing::a_player;
using zerox::testing::open_db;
using zerox::testing::Temp_dir;
// The three real repositories of the same file.
struct Repos {
    std::shared_ptr<Sqlite_repository<Player>> players;
    std::shared_ptr<Sqlite_repository<Cue>> cues;
    std::shared_ptr<Sqlite_repository<Current_player>> current_players;
};

Repos make_repos(const std::shared_ptr<Sqlite_db>& db) {
    Repos repos;
    auto players = Sqlite_repository<Player>::create(db);
    EXPECT_TRUE(players.has_value());
    if (players.has_value()) repos.players = *players;
    auto cues = Sqlite_repository<Cue>::create(db);
    EXPECT_TRUE(cues.has_value());
    if (cues.has_value()) repos.cues = *cues;
    auto current_players = Sqlite_repository<Current_player>::create(db);
    EXPECT_TRUE(current_players.has_value());
    if (current_players.has_value()) repos.current_players = *current_players;
    return repos;
}

void assert_repos_open(const Repos& repos) {
    ASSERT_NE(repos.players, nullptr);
    ASSERT_NE(repos.cues, nullptr);
    ASSERT_NE(repos.current_players, nullptr);
}

std::int64_t user_version(const std::shared_ptr<Sqlite_db>& db) {
    return db->locked([](SQLite::Database& database) {
        return database.execAndGet("PRAGMA user_version").getInt64();
    });
}

Seed_rows<Player, Cue, Current_player> rows_with(Player player, Cue cue, Current_player current) {
    return Seed_rows<Player, Cue, Current_player>{
        {std::vector<Player>{player}, std::vector<Cue>{cue}, std::vector<Current_player>{current}}};
}

// The seed rows of the trial types: the player id 1, its cue id 1, that player with that cue as current.
Seed_rows<Player, Cue, Current_player> standard_first_rows() {
    Player player = a_player();
    player.id = Id{1};
    Cue cue = a_cue(Id{1});
    cue.id = Id{1};
    return rows_with(player, cue, Current_player{current_player_id, Id{1}, Id{1}});
}

TEST(SeederTest, ANewDbGetsEveryRowWithItsId) {
    Temp_dir dir{"seed_new"};
    auto db = open_db(dir.path("seed.db"));
    ASSERT_NE(db, nullptr);
    auto repos = make_repos(db);
    assert_repos_open(repos);

    Seeder<Player, Cue, Current_player> seeder(db, repos.players, repos.cues, repos.current_players);
    ASSERT_TRUE(seeder.seed_new_db(standard_first_rows()).has_value());

    const auto all_players = repos.players->load(Load_options{});
    ASSERT_TRUE(all_players.has_value());
    ASSERT_EQ(all_players->rows.size(), 1u);
    const Player standard_player = Describe<Player>::standard();
    const Player& player = all_players->rows[0];
    EXPECT_EQ(player.id, Id{1});
    EXPECT_EQ(player.name, standard_player.name);
    EXPECT_DOUBLE_EQ(player.skill, standard_player.skill);
    EXPECT_EQ(player.hand, standard_player.hand);

    const auto all_cues = repos.cues->load(Load_options{});
    ASSERT_TRUE(all_cues.has_value());
    ASSERT_EQ(all_cues->rows.size(), 1u);
    const Cue standard_cue = Describe<Cue>::standard();
    const Cue& cue = all_cues->rows[0];
    EXPECT_EQ(cue.id, Id{1});
    EXPECT_EQ(cue.player, Id{1});
    EXPECT_EQ(cue.name, standard_cue.name);
    EXPECT_DOUBLE_EQ(cue.mass, standard_cue.mass);
    EXPECT_DOUBLE_EQ(cue.tip_radius, standard_cue.tip_radius);
    EXPECT_EQ(cue.tip, standard_cue.tip);

    const auto current = repos.current_players->load(current_player_id);
    ASSERT_TRUE(current.has_value());
    ASSERT_TRUE(current->has_value());
    EXPECT_EQ((*current)->id, current_player_id);
    EXPECT_EQ((*current)->player, Id{1});
    EXPECT_EQ((*current)->cue, Id{1});
}

TEST(SeederTest, ASeededDbIsMarkedInItsUserVersion) {
    Temp_dir dir{"seed_marked"};
    auto db = open_db(dir.path("seed.db"));
    ASSERT_NE(db, nullptr);
    auto repos = make_repos(db);
    assert_repos_open(repos);
    EXPECT_EQ(user_version(db), 0);

    Seeder<Player, Cue, Current_player> seeder(db, repos.players, repos.cues, repos.current_players);
    ASSERT_TRUE(seeder.seed_new_db(standard_first_rows()).has_value());
    EXPECT_EQ(user_version(db), 1);
}

TEST(SeederTest, ADbSeededAtAVersionIsMarkedWithItAndSeededOnce) {
    Temp_dir dir{"seed_version"};
    auto db = open_db(dir.path("seed.db"));
    ASSERT_NE(db, nullptr);
    auto repos = make_repos(db);
    assert_repos_open(repos);

    Seeder<Player, Cue, Current_player> seeder(db, repos.players, repos.cues, repos.current_players);
    ASSERT_TRUE(seeder.seed_new_db(standard_first_rows(), 2).has_value());
    EXPECT_EQ(user_version(db), 2);

    ASSERT_TRUE(repos.current_players->remove(current_player_id).has_value());
    ASSERT_TRUE(seeder.seed_new_db(standard_first_rows(), 2).has_value());
    const auto current = repos.current_players->load(current_player_id);
    ASSERT_TRUE(current.has_value());
    EXPECT_FALSE(current->has_value());
}

TEST(SeederTest, ASeededDbIsNeverSeededAgainAlsoWhenItsRowsWereRemoved) {
    Temp_dir dir{"seed_removed"};
    auto db = open_db(dir.path("seed.db"));
    ASSERT_NE(db, nullptr);
    auto repos = make_repos(db);
    assert_repos_open(repos);

    Seeder<Player, Cue, Current_player> seeder(db, repos.players, repos.cues, repos.current_players);
    ASSERT_TRUE(seeder.seed_new_db(standard_first_rows()).has_value());

    ASSERT_TRUE(repos.current_players->remove(current_player_id).has_value());
    ASSERT_TRUE(repos.cues->remove(Id{1}).has_value());
    ASSERT_TRUE(repos.players->remove(Id{1}).has_value());

    ASSERT_TRUE(seeder.seed_new_db(standard_first_rows()).has_value());

    const auto all_players = repos.players->load(Load_options{});
    ASSERT_TRUE(all_players.has_value());
    EXPECT_EQ(all_players->rows.size(), 0u);
    const auto all_cues = repos.cues->load(Load_options{});
    ASSERT_TRUE(all_cues.has_value());
    EXPECT_EQ(all_cues->rows.size(), 0u);
    const auto current = repos.current_players->load(current_player_id);
    ASSERT_TRUE(current.has_value());
    EXPECT_FALSE(current->has_value());
}

TEST(SeederTest, ARowThatBreaksAForeignKeyLeavesTheDbEmptyAndNew) {
    Temp_dir dir{"seed_broken_fk"};
    auto db = open_db(dir.path("seed.db"));
    ASSERT_NE(db, nullptr);
    auto repos = make_repos(db);
    assert_repos_open(repos);

    Player player = a_player();
    player.id = Id{1};
    Cue cue = a_cue(Id{99});
    cue.id = Id{1};

    Seeder<Player, Cue, Current_player> seeder(db, repos.players, repos.cues, repos.current_players);
    const auto result = seeder.seed_new_db(rows_with(player, cue, Current_player{current_player_id, Id{1}, Id{1}}));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "player");

    const auto all_players = repos.players->load(Load_options{});
    ASSERT_TRUE(all_players.has_value());
    EXPECT_EQ(all_players->rows.size(), 0u);
    const auto all_cues = repos.cues->load(Load_options{});
    ASSERT_TRUE(all_cues.has_value());
    EXPECT_EQ(all_cues->rows.size(), 0u);
    EXPECT_EQ(user_version(db), 0);
}

TEST(SeederTest, ARowOutsideItsLimitsIsRefusedAndNothingIsWritten) {
    Temp_dir dir{"seed_out_of_limits"};
    auto db = open_db(dir.path("seed.db"));
    ASSERT_NE(db, nullptr);
    auto repos = make_repos(db);
    assert_repos_open(repos);

    Player player = a_player();
    player.id = Id{1};
    player.skill = 2.0;

    Seeder<Player, Cue, Current_player> seeder(db, repos.players, repos.cues, repos.current_players);
    const auto result = seeder.seed_new_db(rows_with(player, a_cue(Id{1}), Current_player{current_player_id, Id{1}, Id{1}}));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "skill");

    const auto all_players = repos.players->load(Load_options{});
    ASSERT_TRUE(all_players.has_value());
    EXPECT_EQ(all_players->rows.size(), 0u);
    EXPECT_EQ(user_version(db), 0);
}

TEST(SeederTest, ADbWithRowsThatWasNeverSeededIsRefusedNamingTheTable) {
    Temp_dir dir{"seed_unseeded_rows"};
    auto db = open_db(dir.path("seed.db"));
    ASSERT_NE(db, nullptr);
    auto repos = make_repos(db);
    assert_repos_open(repos);

    Player other = a_player();
    other.name = "Altro";
    const auto saved = repos.players->save(other);
    ASSERT_TRUE(saved.has_value());

    Seeder<Player, Cue, Current_player> seeder(db, repos.players, repos.cues, repos.current_players);
    const auto result = seeder.seed_new_db(standard_first_rows());
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::conflict);
    EXPECT_EQ(result.error().field, "Player");

    const auto all_players = repos.players->load(Load_options{});
    ASSERT_TRUE(all_players.has_value());
    ASSERT_EQ(all_players->rows.size(), 1u);
    EXPECT_EQ(all_players->rows[0].name, "Altro");
    EXPECT_EQ(user_version(db), 0);
}

TEST(SeederTest, ParentsMustComeBeforeTheirChildren) {
    constexpr bool ordered = parents_first<Player, Cue, Current_player>();
    constexpr bool alone = parents_first<Player>();
    constexpr bool child_first = parents_first<Cue, Player>();
    constexpr bool child_alone = parents_first<Cue>();
    EXPECT_TRUE(ordered);
    EXPECT_TRUE(alone);
    EXPECT_FALSE(child_first);
    EXPECT_FALSE(child_alone);
}

TEST(SeederTest, ANullRepositoryOrDbIsRefusedAtConstruction) {
    Temp_dir dir{"seed_null"};
    auto db = open_db(dir.path("seed.db"));
    ASSERT_NE(db, nullptr);
    auto repos = make_repos(db);
    assert_repos_open(repos);

    EXPECT_THROW(
        (Seeder<Player, Cue, Current_player>(nullptr, repos.players, repos.cues, repos.current_players)),
        std::invalid_argument);
    EXPECT_THROW(
        (Seeder<Player, Cue, Current_player>(db, nullptr, repos.cues, repos.current_players)),
        std::invalid_argument);
}

}  // namespace