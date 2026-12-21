#pragma once

// The sample records the library's tests are built on: one described entity with a plain value, one
// that references it, and the row that names the current pair. Their standard rows are inline.

#include <string>

#include <zerox/core/describe.hpp>
#include <zerox/core/id.hpp>

namespace zerox::testing {

enum class Hand { right, left };

struct Player {
    zerox::core::Id id;
    std::string name;
    double skill = 0.5;
    Hand hand = Hand::right;
};

enum class Tip_shape { dime, nickel };

struct Cue {
    zerox::core::Id id;
    zerox::core::Id player;
    std::string name;
    double mass = 0.54;
    double tip_radius = 0.0065;
    Tip_shape tip = Tip_shape::dime;
};

// The person using the app and the cue they play with, chosen among their cues. One row: its id is always 1.
struct Current_player {
    zerox::core::Id id;
    zerox::core::Id player;
    zerox::core::Id cue;
};

inline constexpr zerox::core::Id current_player_id{1};

}  // namespace zerox::testing

// An explicit specialization sits in a namespace enclosing the primary template: global scope.
template <>
struct zerox::core::Describe<zerox::testing::Player> {
    static constexpr std::string_view table = "Player";
    static constexpr std::array fields{
        zerox::core::Field{"Identificativo"},
        zerox::core::Field{"Nome"},
        zerox::core::Field{"Abilita", zerox::core::Unit::fraction, 0.0, 1.0, "stima del giocatore"},
        zerox::core::Field{"Mano"},
    };
    static zerox::testing::Player standard() {
        return zerox::testing::Player{zerox::core::Id{}, "Giocatore", 0.5, zerox::testing::Hand::right};
    }
};

template <>
struct zerox::core::Describe<zerox::testing::Cue> {
    static constexpr std::string_view table = "Cue";
    static constexpr std::array fields{
        zerox::core::Field{"Identificativo"},
        zerox::core::Field{"Giocatore"},
        zerox::core::Field{"Nome"},
        zerox::core::Field{"Massa", zerox::core::Unit::kilogram, 0.40, 0.70, "stecca standard da gara"},
        zerox::core::Field{"Raggio punta", zerox::core::Unit::metre, 0.005, 0.007, "stecca standard da gara"},
        zerox::core::Field{"Punta"},
    };
    static zerox::testing::Cue standard() {
        return zerox::testing::Cue{zerox::core::Id{}, zerox::core::Id{}, "Stecca", 0.54, 0.0065,
                                   zerox::testing::Tip_shape::dime};
    }
};

template <>
struct zerox::core::Describe<zerox::testing::Current_player> {
    static constexpr std::string_view table = "Current_player";
    static constexpr std::array fields{
        zerox::core::Field{"Identificativo"},
        zerox::core::Field{"Giocatore"},
        zerox::core::Field{"Stecca"},
    };
    static zerox::testing::Current_player standard() {
        return zerox::testing::Current_player{zerox::testing::current_player_id, zerox::core::Id{},
                                              zerox::core::Id{}};
    }
};