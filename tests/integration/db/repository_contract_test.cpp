#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <zerox/testing/sample_records.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/core/repository.hpp>
#include <zerox/testing/sample_schemas.hpp>
#include <zerox/db/sqlite_db.hpp>
#include <zerox/db/sqlite_repository.hpp>
#include <zerox/testing/sample_builders.hpp>
#include <zerox/testing/fakes.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::core::apply;
using zerox::core::Condition;
using zerox::testing::Cue;
using zerox::core::Error;
using zerox::core::Error_code;
using zerox::core::Filter;
using zerox::core::Id;
using zerox::core::IRepository;
using zerox::core::Load_options;
using zerox::core::Operator;
using zerox::core::parse_load_options;
using zerox::testing::Player;
using zerox::testing::Session;
using zerox::core::Sort_key;
using zerox::testing::Tip_shape;
using zerox::db::Sqlite_db;
using zerox::db::Sqlite_repository;
using zerox::testing::a_cue;
using zerox::testing::a_player;
using zerox::testing::cues_for_queries;
using zerox::testing::sessions_for_queries;
using zerox::testing::Memory_repository;
using zerox::testing::Temp_dir;

// A fresh repository over Cue: the in-memory fake, and the real SQLite file at `path`.
class Memory_maker {
public:
    static std::shared_ptr<IRepository<Cue>> make(const std::filesystem::path& path) {
        (void)path;
        return std::make_shared<Memory_repository<Cue>>();
    }
};

class Sqlite_maker {
public:
    static std::shared_ptr<IRepository<Cue>> make(const std::filesystem::path& path) {
        auto opened = Sqlite_db::open(path);
        EXPECT_TRUE(opened.has_value());
        if (!opened.has_value()) return nullptr;
        // The rows' player must exist: the cue table's foreign key.
        auto players = Sqlite_repository<Player>::create(*opened);
        EXPECT_TRUE(players.has_value());
        if (players.has_value()) {
            Player player = a_player();
            player.id = Id{7};
            auto saved_player = (*players)->save(player);
            EXPECT_TRUE(saved_player.has_value());
        }
        auto created = Sqlite_repository<Cue>::create(*opened);
        EXPECT_TRUE(created.has_value());
        if (!created.has_value()) return nullptr;
        return *created;
    }
};

using RepositoryTypes = ::testing::Types<Memory_maker, Sqlite_maker>;

// The contract, proved once for both implementations: the same body runs on the fake and on SQLite.
template <typename RepositoryMaker>
class RepositoryContract : public ::testing::Test {};

TYPED_TEST_SUITE(RepositoryContract, RepositoryTypes);

TYPED_TEST(RepositoryContract, SaveOfANewRowThenLoadByIdReturnsItWithTheAssignedId) {
    Temp_dir dir{"contract_save"};
    auto repo = TypeParam::make(dir.path("repo.db"));
    ASSERT_NE(repo, nullptr);

    Cue cue = a_cue(Id{7});  // id 0: new
    const auto saved = repo->save(cue);
    ASSERT_TRUE(saved.has_value());
    EXPECT_NE(saved->value, 0);

    const auto found = repo->load(*saved);
    ASSERT_TRUE(found.has_value());
    ASSERT_TRUE(found->has_value());
    EXPECT_EQ(found->value().id, *saved);
    EXPECT_EQ(found->value().name, cue.name);
    EXPECT_EQ(found->value().player, cue.player);
}

TYPED_TEST(RepositoryContract, LoadWithQueryReturnsTheFilteredSortedPagedRowsAndTheTotal) {
    Temp_dir dir{"contract_query"};
    auto repo = TypeParam::make(dir.path("repo.db"));
    ASSERT_NE(repo, nullptr);
    for (const auto& cue : cues_for_queries()) {
        const auto saved = repo->save(cue);
        EXPECT_TRUE(saved.has_value());
    }

    // tip = dime (member 5, its declared name), by name (member 2), skip 1, take 2, total.
    const Load_options options{
        .filter =
            Filter{.condition = Condition{.member = 5, .op = Operator::equal, .value = std::string{"dime"}}},
        .sort = std::vector<Sort_key>{Sort_key{.member = 2}},
        .skip = 1,
        .take = 2,
        .require_total_count = true};
    const auto result = repo->load(options);
    ASSERT_TRUE(result.has_value());

    // The dime rows are 1 "Gara", 3 "Gara long", 5 "Alpha"; by name: 5, 1, 3; skip 1, take 2: 1, 3.
    std::vector<std::int64_t> ids;
    for (const auto& cue : result->rows) {
        ids.push_back(cue.id.value);
    }
    EXPECT_EQ(ids, (std::vector<std::int64_t>{1, 3}));
    ASSERT_TRUE(result->total.has_value());
    EXPECT_EQ(result->total.value(), 3);
}

TYPED_TEST(RepositoryContract, AQueryWithoutTakeReturnsTheSamePageOnBothRepositories) {
    Temp_dir dir{"contract_page"};
    auto repo = TypeParam::make(dir.path("repo.db"));
    ASSERT_NE(repo, nullptr);
    for (std::int64_t id = 1; id <= zerox::core::max_page_size + 1; ++id) {
        Cue cue = a_cue(Id{7});
        cue.id = Id{id};
        const auto saved = repo->save(cue);
        EXPECT_TRUE(saved.has_value());
    }

    const auto result = repo->load(Load_options{});
    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->rows.size(), static_cast<std::size_t>(zerox::core::max_page_size));
    EXPECT_EQ(result->rows.front().id, Id{1});
    EXPECT_EQ(result->rows.back().id, Id{zerox::core::max_page_size});
}

TYPED_TEST(RepositoryContract, RemoveOfAnUnknownIdIsNotFound) {
    Temp_dir dir{"contract_remove"};
    auto repo = TypeParam::make(dir.path("repo.db"));
    ASSERT_NE(repo, nullptr);

    const auto result = repo->remove(Id{999});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::not_found);
}

TYPED_TEST(RepositoryContract, FilterNamingAMemberOutOfRangeOfTheRecordIsInvalid) {
    Temp_dir dir{"contract_out_of_range"};
    auto repo = TypeParam::make(dir.path("repo.db"));
    ASSERT_NE(repo, nullptr);

    const Load_options options{
        .filter = Filter{.condition = Condition{.member = 99, .op = Operator::equal, .value = std::int64_t{1}}}};
    const auto result = repo->load(options);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
}

// The fake's settable failure reaches both reads.
TEST(MemoryRepositoryLoadTest, SetFailureIsReturnedFromLoadByIdAndFromLoadByQuery) {
    Memory_repository<Cue> repo;
    repo.set_failure(Error{Error_code::storage, "db", "set failure"});

    const auto by_id = repo.load(Id{1});
    ASSERT_FALSE(by_id.has_value());
    EXPECT_EQ(by_id.error().code, Error_code::storage);

    const auto by_query = repo.load(Load_options{});
    ASSERT_FALSE(by_query.has_value());
    EXPECT_EQ(by_query.error().code, Error_code::storage);
}

// A fresh repository over Session: the in-memory fake, and the real SQLite file at `path`.
class Memory_session_maker {
public:
    static std::shared_ptr<IRepository<Session>> make(const std::filesystem::path& path) {
        (void)path;
        return std::make_shared<Memory_repository<Session>>();
    }
};

class Sqlite_session_maker {
public:
    static std::shared_ptr<IRepository<Session>> make(const std::filesystem::path& path) {
        auto opened = Sqlite_db::open(path);
        EXPECT_TRUE(opened.has_value());
        if (!opened.has_value()) return nullptr;
        // The rows' player must exist: the session table's foreign key. The cue table must exist
        // too: with foreign keys on, SQLite checks the parent tables at CREATE TABLE.
        auto players = Sqlite_repository<Player>::create(*opened);
        EXPECT_TRUE(players.has_value());
        if (players.has_value()) {
            Player player = a_player();
            player.id = Id{7};
            auto saved_player = (*players)->save(player);
            EXPECT_TRUE(saved_player.has_value());
        }
        auto cues_created = Sqlite_repository<Cue>::create(*opened);
        EXPECT_TRUE(cues_created.has_value());
        auto created = Sqlite_repository<Session>::create(*opened);
        EXPECT_TRUE(created.has_value());
        if (!created.has_value()) return nullptr;
        return *created;
    }
};

using SessionRepositoryTypes = ::testing::Types<Memory_session_maker, Sqlite_session_maker>;

// The same contract on Session: every member type stored, read and queried the same way.
template <typename RepositoryMaker>
class SessionContract : public ::testing::Test {};

TYPED_TEST_SUITE(SessionContract, SessionRepositoryTypes);

TYPED_TEST(SessionContract, TheSameSessionRowsAndQueriesReturnTheSameIdsOnBothRepositories) {
    Temp_dir dir{"contract_session"};
    auto repo = TypeParam::make(dir.path("repo.db"));
    ASSERT_NE(repo, nullptr);
    const std::vector<Session> rows = sessions_for_queries();
    for (const auto& session : rows) {
        const auto saved = repo->save(session);
        EXPECT_TRUE(saved.has_value());
    }

    for (const auto* query : {R"({"filter":["ended","=",null]})",
                              R"({"filter":["ended","<>",null]})",
                              R"({"filter":["finished","=",true]})",
                              R"({"filter":["started",">=","2026-12-21T00:00:00Z"]})",
                              R"({"filter":["note","contains","x"]})",
                              R"({"filter":["score","<>",0.5]})",
                              R"({"sort":[{"selector":"ended"}]})"}) {
        auto options = parse_load_options<Session>(query);
        ASSERT_TRUE(options.has_value()) << query;
        const auto expected = apply<Session>(rows, options.value());
        ASSERT_TRUE(expected.has_value()) << query;
        const auto result = repo->load(options.value());
        ASSERT_TRUE(result.has_value()) << query;
        std::vector<std::int64_t> expected_ids;
        for (const auto& session : expected->rows) {
            expected_ids.push_back(session.id.value);
        }
        std::vector<std::int64_t> ids;
        for (const auto& session : result->rows) {
            ids.push_back(session.id.value);
        }
        EXPECT_EQ(ids, expected_ids) << query;
    }
}

}  // namespace