#pragma once

// Valid sample rows from standard(); the test overrides the one value it cares about on the returned row.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <zerox/testing/sample_records.hpp>

namespace zerox::testing {

using zerox::core::Id;

inline Player a_player() { return zerox::core::Describe<Player>::standard(); }

inline Cue a_cue(Id player) {
    auto cue = zerox::core::Describe<Cue>::standard();
    cue.player = player;
    return cue;
}

inline Current_player a_current_player(Id player, Id cue_id) {
    auto current_player = zerox::core::Describe<Current_player>::standard();
    current_player.player = player;
    current_player.cue = cue_id;
    return current_player;
}

inline Session a_session(Id player) {
    auto session = zerox::core::Describe<Session>::standard();
    session.player = player;
    return session;
}

inline Recording a_recording() {
    auto recording = zerox::core::Describe<Recording>::standard();
    recording.length = std::chrono::milliseconds{1500};
    recording.data = zerox::core::Bytes{std::byte{0x00}, std::byte{0xFF}};
    recording.pause = std::chrono::milliseconds{250};
    recording.thumbnail = zerox::core::Bytes{std::byte{0x89}, std::byte{0x50}};
    return recording;
}

// The four recordings the blob query and sort tests compare against: ids 1-4 with data {0x02},
// {0x01, 0x00}, {0x00, 0xFF}, {0x01} — every order of three bytes tells them apart.
[[nodiscard]] inline std::vector<Recording> recordings_for_queries() {
    const auto row = [](Id id, zerox::core::Bytes data) {
        Recording recording = a_recording();
        recording.id = id;
        recording.data = std::move(data);
        return recording;
    };
    return {row(Id{1}, zerox::core::Bytes{std::byte{0x02}}),
            row(Id{2}, zerox::core::Bytes{std::byte{0x01}, std::byte{0x00}}),
            row(Id{3}, zerox::core::Bytes{std::byte{0x00}, std::byte{0xFF}}),
            row(Id{4}, zerox::core::Bytes{std::byte{0x01}})};
}

// The four sessions the query tests compare against: ids 1-4 of player 7, over one day
// (2026-12-21T00:00:00Z, one hour per id): finished on 1 and 3, ended empty on 2 and 4, score
// empty on 2, notes "mix" and "fix" on 1 and 3.
[[nodiscard]] inline std::vector<Session> sessions_for_queries() {
    constexpr std::int64_t day = 1797811200000000;
    constexpr std::int64_t hour = 3600000000;
    const auto at = [](std::int64_t micros) {
        return zerox::core::Utc_time{std::chrono::microseconds{micros}};
    };
    const auto row = [&](Id id, bool finished, std::int64_t started,
                         std::optional<zerox::core::Utc_time> ended, std::optional<double> score,
                         std::optional<std::string> note) {
        Session session = a_session(Id{7});
        session.id = id;
        session.finished = finished;
        session.started = at(started);
        session.ended = ended;
        session.score = score;
        session.note = note;
        return session;
    };
    return {row(Id{1}, true, day, at(day + hour), 0.3, std::string{"mix"}),
            row(Id{2}, false, day + hour, std::nullopt, std::nullopt, std::nullopt),
            row(Id{3}, true, day + 2 * hour, at(day + 2 * hour), 0.7, std::string{"fix"}),
            row(Id{4}, false, day + 3 * hour, std::nullopt, 0.5, std::nullopt)};
}

// The five cues the query tests compare against: ids 1-5 of player 7, with varied names, masses and
// tips, so a filter, a sort and a second sort key all tell rows apart.
[[nodiscard]] inline std::vector<Cue> cues_for_queries() {
    const auto row = [](Id id, std::string name, double mass, Tip_shape tip) {
        Cue cue = a_cue(Id{7});
        cue.id = id;
        cue.name = std::move(name);
        cue.mass = mass;
        cue.tip = tip;
        return cue;
    };
    return {row(Id{1}, "Gara", 0.50, Tip_shape::dime),
            row(Id{2}, "Trial", 0.60, Tip_shape::nickel),
            row(Id{3}, "Gara long", 0.70, Tip_shape::dime),
            row(Id{4}, "Studio", 0.45, Tip_shape::nickel),
            row(Id{5}, "Alpha", 0.60, Tip_shape::dime)};
}

}  // namespace zerox::testing