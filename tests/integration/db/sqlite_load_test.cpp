#include <gtest/gtest.h>

#include <algorithm>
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
#include <zerox/testing/sample_schemas.hpp>
#include <zerox/db/sqlite_db.hpp>
#include <zerox/db/sqlite_repository.hpp>
#include <zerox/testing/sample_builders.hpp>
#include <zerox/testing/sqlite.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::core::Condition;
using zerox::testing::Cue;
using zerox::core::Error_code;
using zerox::core::Filter;
using zerox::core::Id;
using zerox::core::Load_options;
using zerox::core::Operator;
using zerox::testing::Player;
using zerox::testing::Recording;
using zerox::testing::Session;
using zerox::testing::Tip_shape;
using zerox::core::apply;
using zerox::core::parse_load_options;
using zerox::db::Sqlite_db;
using zerox::db::Sqlite_repository;
using zerox::testing::a_cue;
using zerox::testing::cues_for_queries;
using zerox::testing::recordings_for_queries;
using zerox::testing::sessions_for_queries;
using zerox::testing::open_db;
using zerox::testing::Temp_dir;

std::shared_ptr<Sqlite_repository<Cue>> saved_repo(Temp_dir& dir, const std::vector<Cue>& rows) {
    auto db = open_db(dir.path("load.db"));
    if (db == nullptr) {
        return nullptr;
    }
    // The rows' player must exist: the cue table's foreign key.
    auto players = Sqlite_repository<Player>::create(db);
    EXPECT_TRUE(players.has_value());
    if (players.has_value()) {
        Player player = zerox::testing::a_player();
        player.id = Id{7};
        auto saved_player = (*players)->save(player);
        EXPECT_TRUE(saved_player.has_value());
    }
    auto created = Sqlite_repository<Cue>::create(db);
    EXPECT_TRUE(created.has_value());
    if (!created.has_value()) {
        return nullptr;
    }
    const std::shared_ptr<Sqlite_repository<Cue>> repo = *created;
    for (const auto& cue : rows) {
        auto saved = repo->save(cue);
        EXPECT_TRUE(saved.has_value());
    }
    return repo;
}

std::vector<std::int64_t> ids_of(const std::vector<Cue>& rows) {
    std::vector<std::int64_t> ids;
    for (const auto& cue : rows) {
        ids.push_back(cue.id.value);
    }
    return ids;
}

// The ids `load` returns for the query, read from the real SQLite file.
std::vector<std::int64_t> db_ids(const std::shared_ptr<Sqlite_repository<Cue>>& repo,
                                 std::string_view query) {
    auto options = parse_load_options<Cue>(query);
    EXPECT_TRUE(options.has_value()) << query;
    if (!options.has_value()) {
        return {};
    }
    auto result = repo->load(*options);
    EXPECT_TRUE(result.has_value()) << query;
    if (!result.has_value()) {
        return {};
    }
    return ids_of(result->rows);
}

// The ids `apply` returns for the query, on the same rows in memory — the reference semantics.
std::vector<std::int64_t> expected_ids(const std::vector<Cue>& rows, std::string_view query) {
    auto options = parse_load_options<Cue>(query);
    EXPECT_TRUE(options.has_value()) << query;
    if (!options.has_value()) {
        return {};
    }
    auto result = apply<Cue>(rows, *options);
    EXPECT_TRUE(result.has_value()) << query;
    if (!result.has_value()) {
        return {};
    }
    return ids_of(result->rows);
}

TEST(SqliteLoadTest, LoadByIdReturnsTheSavedCueAndUnknownIdReturnsNone) {
    Temp_dir dir{"load_by_id"};
    const auto rows = cues_for_queries();
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    auto found = repo->load(Id{3});
    ASSERT_TRUE(found.has_value());
    ASSERT_TRUE(found->has_value());
    const Cue& cue = found->value();
    EXPECT_EQ(cue.id, Id{3});
    EXPECT_EQ(cue.name, "Gara long");
    EXPECT_EQ(cue.mass, 0.70);
    EXPECT_EQ(cue.tip, Tip_shape::dime);

    auto missing = repo->load(Id{99});
    ASSERT_TRUE(missing.has_value());
    EXPECT_FALSE(missing->has_value());
}

TEST(SqliteLoadTest, LoadWithEmptyOptionsReturnsEveryRowByIdAscendingWithNoTotal) {
    Temp_dir dir{"load_empty_options"};
    auto rows = cues_for_queries();
    std::reverse(rows.begin(), rows.end());  // saved out of order; the read must order by id
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    auto result = repo->load(Load_options{});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(ids_of(result->rows), (std::vector<std::int64_t>{1, 2, 3, 4, 5}));
    EXPECT_FALSE(result->total.has_value());
}

TEST(SqliteLoadTest, LoadMatchesApplyForEachOperator) {
    Temp_dir dir{"load_operators"};
    const auto rows = cues_for_queries();
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    for (const auto* filter : {R"(["name","=","Gara"])",
                               R"(["tip","<>","nickel"])",
                               R"(["mass","<",0.5])",
                               R"(["mass","<=",0.5])",
                               R"(["mass",">",0.6])",
                               R"(["mass",">=",0.6])",
                               R"(["name","contains","ara"])",
                               R"(["name","startswith","Ga"])",
                               R"(["name","endswith","ong"])",
                               R"(["name","contains",""])",
                               R"(["name","startswith",""])",
                               R"(["name","endswith",""])",
                               R"(["name","startswith","Gara long and more"])",
                               R"(["name","endswith","more than Gara long"])",
         }) {
        const std::string query = std::string(R"({"filter":)") + filter + "}";
        EXPECT_EQ(db_ids(repo, query), expected_ids(rows, query)) << query;
    }
}

TEST(SqliteLoadTest, LoadMatchesApplyForAndOrNotAndNestedGroups) {
    Temp_dir dir{"load_groups"};
    const auto rows = cues_for_queries();
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    for (const auto* filter : {R"([["mass",">=",0.5],"and",["tip","=","nickel"]])",
                               R"([["mass","<",0.46],"or",["tip","=","nickel"]])",
                               R"(["!",["tip","=","dime"]])",
                               R"([["mass","<",0.5],"or",[["tip","=","dime"],"and",["name","contains","gara"]]])",
         }) {
        const std::string query = std::string(R"({"filter":)") + filter + "}";
        EXPECT_EQ(db_ids(repo, query), expected_ids(rows, query)) << query;
    }
}

TEST(SqliteLoadTest, FilterOnEnumMatchesByDeclaredName) {
    Temp_dir dir{"load_enum"};
    const auto rows = cues_for_queries();
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    const std::string query = R"({"filter":["tip","=","nickel"]})";
    EXPECT_EQ(db_ids(repo, query), expected_ids(rows, query));
    EXPECT_EQ(db_ids(repo, query), (std::vector<std::int64_t>{2, 4}));
}

TEST(SqliteLoadTest, SortByMassDescendingThenNameMatchesApply) {
    Temp_dir dir{"load_sort"};
    const auto rows = cues_for_queries();
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    const std::string query = R"({"sort":[{"selector":"mass","desc":true},{"selector":"name"}]})";
    EXPECT_EQ(db_ids(repo, query), expected_ids(rows, query));
    EXPECT_EQ(db_ids(repo, query), (std::vector<std::int64_t>{3, 5, 2, 1, 4}));
}

TEST(SqliteLoadTest, SkipTakeWithRequireTotalCountMatchesApply) {
    Temp_dir dir{"load_skip_take"};
    const auto rows = cues_for_queries();
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    const std::string query = R"({"filter":["tip","=","dime"],"skip":1,"take":2,"requireTotalCount":true})";
    auto options = parse_load_options<Cue>(query);
    ASSERT_TRUE(options.has_value());
    auto expected = apply<Cue>(rows, options.value());
    ASSERT_TRUE(expected.has_value());
    auto actual = repo->load(options.value());
    ASSERT_TRUE(actual.has_value());
    EXPECT_EQ(ids_of(actual->rows), ids_of(expected->rows));
    ASSERT_TRUE(actual->total.has_value());
    ASSERT_TRUE(expected->total.has_value());
    EXPECT_EQ(actual->total.value(), expected->total.value());
}

TEST(SqliteLoadTest, ContainsMatchesPercentUnderscoreAndQuoteLiterally) {
    Temp_dir dir{"load_literal"};
    const auto row = [](Id id, std::string name) {
        Cue cue = a_cue(Id{7});
        cue.id = id;
        cue.name = std::move(name);
        return cue;
    };
    const auto rows = std::vector<Cue>{row(Id{1}, "10% off"), row(Id{2}, "a_b"), row(Id{3}, "it's")};
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    EXPECT_EQ(db_ids(repo, R"({"filter":["name","contains","%"]})"), (std::vector<std::int64_t>{1}));
    EXPECT_EQ(db_ids(repo, R"({"filter":["name","contains","_"]})"), (std::vector<std::int64_t>{2}));
    EXPECT_EQ(db_ids(repo, R"({"filter":["name","contains","'"]})"), (std::vector<std::int64_t>{3}));
}

TEST(SqliteLoadTest, InjectionStringMatchesNothingAndLeavesTheTableIntact) {
    Temp_dir dir{"load_injection"};
    const auto rows = cues_for_queries();
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    EXPECT_TRUE(
        db_ids(repo, R"raw({"filter":["name","=","x'); DROP TABLE \"Cue\"; --"]})raw").empty());
    EXPECT_EQ(db_ids(repo, "{}"), (std::vector<std::int64_t>{1, 2, 3, 4, 5}));
}

TEST(SqliteLoadTest, ALoadWithoutTakeReadsOnePageOfMaxPageSizeRows) {
    Temp_dir dir{"load_page"};
    std::vector<Cue> rows;
    for (std::int64_t id = 1; id <= zerox::core::max_page_size + 5; ++id) {
        Cue cue = a_cue(Id{7});
        cue.id = Id{id};
        rows.push_back(cue);
    }
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    auto result = repo->load(Load_options{});
    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->rows.size(), static_cast<std::size_t>(zerox::core::max_page_size));
    EXPECT_EQ(result->rows.front().id, Id{1});
    EXPECT_EQ(result->rows.back().id, Id{zerox::core::max_page_size});
}

TEST(SqliteLoadTest, MemberIndexOutOfRangeIsInvalidAndRunsNoSql) {
    Temp_dir dir{"load_out_of_range"};
    const auto rows = cues_for_queries();
    auto repo = saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    const Load_options bad{
        .filter = Filter{.condition = Condition{.member = 99, .op = Operator::equal, .value = std::int64_t{1}}}};
    auto result = repo->load(bad);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(db_ids(repo, "{}"), (std::vector<std::int64_t>{1, 2, 3, 4, 5}));
}

std::shared_ptr<Sqlite_repository<Session>> session_saved_repo(Temp_dir& dir,
                                                               const std::vector<Session>& rows) {
    auto db = open_db(dir.path("load_session.db"));
    if (db == nullptr) {
        return nullptr;
    }
    // The rows' player must exist: the session table's foreign key. The cue table must exist too:
    // with foreign keys on, SQLite checks the parent tables at CREATE TABLE.
    auto players = Sqlite_repository<Player>::create(db);
    EXPECT_TRUE(players.has_value());
    if (players.has_value()) {
        Player player = zerox::testing::a_player();
        player.id = Id{7};
        auto saved_player = (*players)->save(player);
        EXPECT_TRUE(saved_player.has_value());
    }
    auto cues_created = Sqlite_repository<Cue>::create(db);
    EXPECT_TRUE(cues_created.has_value());
    auto created = Sqlite_repository<Session>::create(db);
    EXPECT_TRUE(created.has_value());
    if (!created.has_value()) {
        return nullptr;
    }
    const std::shared_ptr<Sqlite_repository<Session>> repo = *created;
    for (const auto& session : rows) {
        auto saved = repo->save(session);
        EXPECT_TRUE(saved.has_value());
    }
    return repo;
}

std::vector<std::int64_t> session_ids_of(const std::vector<Session>& rows) {
    std::vector<std::int64_t> ids;
    for (const auto& session : rows) {
        ids.push_back(session.id.value);
    }
    return ids;
}

std::vector<std::int64_t> session_db_ids(const std::shared_ptr<Sqlite_repository<Session>>& repo,
                                         std::string_view query) {
    auto options = parse_load_options<Session>(query);
    EXPECT_TRUE(options.has_value()) << query;
    if (!options.has_value()) {
        return {};
    }
    auto result = repo->load(*options);
    EXPECT_TRUE(result.has_value()) << query;
    if (!result.has_value()) {
        return {};
    }
    return session_ids_of(result->rows);
}

std::vector<std::int64_t> session_expected_ids(const std::vector<Session>& rows,
                                               std::string_view query) {
    auto options = parse_load_options<Session>(query);
    EXPECT_TRUE(options.has_value()) << query;
    if (!options.has_value()) {
        return {};
    }
    auto result = apply<Session>(rows, *options);
    EXPECT_TRUE(result.has_value()) << query;
    if (!result.has_value()) {
        return {};
    }
    return session_ids_of(result->rows);
}

TEST(SqliteLoadTest, SessionLoadMatchesApplyForNullsBooleansInstantsAndText) {
    Temp_dir dir{"load_session_types"};
    const auto rows = sessions_for_queries();
    auto repo = session_saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    for (const auto* filter : {R"({"filter":["ended","=",null]})",
                               R"({"filter":["ended","<>",null]})",
                               R"({"filter":["finished","=",true]})",
                               R"({"filter":["started",">=","2026-12-21T00:00:00Z"]})",
                               R"({"filter":["note","contains","x"]})"}) {
        EXPECT_EQ(session_db_ids(repo, filter), session_expected_ids(rows, filter)) << filter;
    }
    EXPECT_EQ(session_db_ids(repo, R"({"filter":["ended","=",null]})"),
              (std::vector<std::int64_t>{2, 4}));
    EXPECT_EQ(session_db_ids(repo, R"({"filter":["finished","=",true]})"),
              (std::vector<std::int64_t>{1, 3}));
}

TEST(SqliteLoadTest, SessionSortByEndedPutsNullsFirst) {
    Temp_dir dir{"load_session_sort"};
    const auto rows = sessions_for_queries();
    auto repo = session_saved_repo(dir, rows);
    ASSERT_NE(repo, nullptr);

    const std::string query = R"({"sort":[{"selector":"ended"}]})";
    EXPECT_EQ(session_db_ids(repo, query), session_expected_ids(rows, query));
    EXPECT_EQ(session_db_ids(repo, query), (std::vector<std::int64_t>{2, 4, 1, 3}));
}

std::shared_ptr<Sqlite_repository<Recording>> saved_recordings(Temp_dir& dir,
                                                               const std::vector<Recording>& rows) {
    auto db = open_db(dir.path("recordings.db"));
    if (db == nullptr) {
        return nullptr;
    }
    auto created = Sqlite_repository<Recording>::create(db);
    if (!created.has_value()) {
        return nullptr;
    }
    const std::shared_ptr<Sqlite_repository<Recording>> repo = *created;
    for (const auto& recording : rows) {
        auto saved = repo->save(recording);
        EXPECT_TRUE(saved.has_value());
    }
    return repo;
}

std::vector<std::int64_t> recording_ids_of(const std::vector<Recording>& rows) {
    std::vector<std::int64_t> ids;
    for (const auto& recording : rows) {
        ids.push_back(recording.id.value);
    }
    return ids;
}

TEST(SqliteLoadTest, BlobConditionsAndOrderGiveTheRowsApplyGives) {
    Temp_dir dir{"blob_conditions"};
    const auto rows = recordings_for_queries();
    auto repo = saved_recordings(dir, rows);
    ASSERT_NE(repo, nullptr);
    for (const std::string query :
         {R"({"filter":["data",">=","0100"],"sort":[{"selector":"data"}]})",
          R"({"filter":["length",">",1000]})"}) {
        auto options = parse_load_options<Recording>(query);
        ASSERT_TRUE(options.has_value()) << query;
        auto from_db = repo->load(*options);
        ASSERT_TRUE(from_db.has_value()) << query;
        auto in_memory = apply<Recording>(rows, *options);
        ASSERT_TRUE(in_memory.has_value()) << query;
        EXPECT_EQ(recording_ids_of(from_db->rows), recording_ids_of(in_memory->rows)) << query;
    }
}

}  // namespace