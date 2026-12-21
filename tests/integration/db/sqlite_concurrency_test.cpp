// Robustness test of one connection under many threads at once — label DEV (race): a development test, run by
// the dev-race preset under ThreadSanitizer, never by a plan or the gate.

#include <gtest/gtest.h>

#include <cstddef>
#include <expected>
#include <filesystem>
#include <format>
#include <latch>
#include <memory>
#include <set>
#include <string>
#include <thread>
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
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::testing::Cue;
using zerox::core::Error;
using zerox::core::Id;
using zerox::testing::Player;
using zerox::core::parse_load_options;
using zerox::db::Sqlite_db;
using zerox::db::Sqlite_repository;
using zerox::testing::a_cue;
using zerox::testing::a_player;
using zerox::testing::Temp_dir;

// Opens a db or fails the test with its error.
std::shared_ptr<Sqlite_db> open_or_fail(const std::filesystem::path& file) {
    auto opened = Sqlite_db::open(file);
    EXPECT_TRUE(opened.has_value());
    return opened.has_value() ? *opened : nullptr;
}

// Two cues are the same row when every member agrees.
bool same_cue(const Cue& left, const Cue& right) {
    return left.id == right.id && left.player == right.player && left.name == right.name &&
           left.mass == right.mass && left.tip_radius == right.tip_radius && left.tip == right.tip;
}

TEST(SqliteConcurrencyTest, ThreadsSavingAndLoadingThroughOneConnectionAllSucceedAndEveryRowReadsBackAsSaved) {
    Temp_dir dir{"concurrency"};
    const auto file = dir.path("concurrent.db");
    const auto db = open_or_fail(file);
    ASSERT_NE(db, nullptr);
    const auto players = Sqlite_repository<Player>::create(db);
    ASSERT_TRUE(players.has_value());
    const auto cues = Sqlite_repository<Cue>::create(db);
    ASSERT_TRUE(cues.has_value());

    const auto player_saved = (*players)->save(a_player());
    ASSERT_TRUE(player_saved.has_value());
    const Id player = *player_saved;

    auto query = parse_load_options<Cue>(std::format(R"({{"filter":["player","=",{}]}})", player.value));
    ASSERT_TRUE(query.has_value());

    constexpr std::size_t writer_count = 8;
    constexpr std::size_t writes_per_writer = 100;
    constexpr std::size_t reader_count = 2;
    constexpr std::size_t reads_per_reader = 200;

    // Each thread records its results in its own slot; the assertions run after the join.
    std::vector<std::vector<std::expected<Cue, Error>>> saved(writer_count);
    std::vector<std::vector<std::pair<bool, bool>>> read_ok(reader_count);
    for (auto& slot : saved) slot.reserve(writes_per_writer);
    for (auto& slot : read_ok) slot.resize(reads_per_reader);

    std::latch start{static_cast<std::ptrdiff_t>(writer_count + reader_count)};
    std::vector<std::jthread> threads;

    for (std::size_t t = 0; t < writer_count; ++t) {
        threads.emplace_back([&, t] {
            start.arrive_and_wait();
            for (std::size_t i = 0; i < writes_per_writer; ++i) {
                Cue cue = a_cue(player);
                cue.name = std::format("w{}-{}", t, i);
                Id id{};
                const auto ran = db->run([&]() -> std::expected<void, Error> {
                    const auto row = (*cues)->save(cue);
                    if (!row.has_value()) return std::unexpected(row.error());
                    id = *row;
                    return {};
                });
                saved[t].push_back(ran.has_value() ? std::expected<Cue, Error>{[&] {
                                       auto written = cue;
                                       written.id = id;
                                       return written;
                                   }()}
                                                   : std::unexpected(ran.error()));
            }
        });
    }

    for (std::size_t r = 0; r < reader_count; ++r) {
        threads.emplace_back([&, r] {
            start.arrive_and_wait();
            for (std::size_t i = 0; i < reads_per_reader; ++i) {
                const auto row = (*players)->load(player);
                const bool player_ok = row.has_value() && row->has_value() && row->value().id == player;
                const auto rows = (*cues)->load(*query);
                read_ok[r][i] = {player_ok, rows.has_value()};
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    std::set<Id> ids;
    for (const auto& slot : saved) {
        ASSERT_EQ(slot.size(), writes_per_writer);
        for (const auto& row : slot) {
            ASSERT_TRUE(row.has_value()) << (row.has_value() ? "" : row.error().detail);
            ids.insert(row->id);
        }
    }
    for (const auto& slot : read_ok) {
        for (const auto& [by_id, by_query] : slot) {
            EXPECT_TRUE(by_id);
            EXPECT_TRUE(by_query);
        }
    }
    ASSERT_EQ(ids.size(), writer_count * writes_per_writer);  // the 800 new ids are distinct

    auto counted = parse_load_options<Cue>(
        std::format(R"({{"filter":["player","=",{}],"requireTotalCount":true}})", player.value));
    ASSERT_TRUE(counted.has_value());
    const auto total = (*cues)->load(*counted);
    ASSERT_TRUE(total.has_value());
    EXPECT_EQ(total->total.value_or(-1), static_cast<std::int64_t>(writer_count * writes_per_writer));

    for (const auto& slot : saved) {
        for (const auto& row : slot) {
            const auto back = (*cues)->load(row->id);
            if (!back.has_value()) {
                ADD_FAILURE() << back.error().detail;
                continue;
            }
            if (!back->has_value()) {
                ADD_FAILURE() << "no row with id " << row->id.value;
                continue;
            }
            EXPECT_TRUE(same_cue(back->value(), *row));
        }
    }
}

}  // namespace