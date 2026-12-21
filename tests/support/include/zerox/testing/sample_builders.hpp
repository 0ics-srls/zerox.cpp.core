#pragma once

// Valid sample rows from standard(); the test overrides the one value it cares about on the returned row.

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