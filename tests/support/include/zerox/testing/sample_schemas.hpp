#pragma once

// The sample records' referential integrity: a cue belongs to a player, the current player names a
// player and one of that player's cues, and a player's name is unique.

#include <array>
#include <span>
#include <string_view>

#include <zerox/db/schema.hpp>
#include <zerox/testing/sample_records.hpp>

namespace zerox::db {

template <>
struct Schema<testing::Player> {
    static constexpr std::array<std::string_view, 1> player_name{std::string_view{"name"}};
    static constexpr std::array<Foreign_key, 0> foreign_keys{};
    static constexpr std::array<Unique_index, 1> unique_indexes{
        Unique_index{std::span<const std::string_view>{player_name}}};
    static constexpr std::array<Index, 0> indexes{};
};

template <>
struct Schema<testing::Cue> {
    static constexpr std::array<Foreign_key, 1> foreign_keys{
        Foreign_key{std::string_view{"player"}, core::Describe<testing::Player>::table}};
    static constexpr std::array<Unique_index, 0> unique_indexes{};
    // A player's cues by mass: the query tests' filter and sort.
    static constexpr std::array<std::string_view, 2> player_and_mass{
        std::string_view{"player"}, std::string_view{"mass"}};
    static constexpr std::array<Index, 1> indexes{
        Index{std::span<const std::string_view>{player_and_mass}}};
};

template <>
struct Schema<testing::Current_player> {
    static constexpr std::array<Foreign_key, 2> foreign_keys{
        Foreign_key{std::string_view{"player"}, core::Describe<testing::Player>::table},
        Foreign_key{std::string_view{"cue"}, core::Describe<testing::Cue>::table}};
    static constexpr std::array<Unique_index, 0> unique_indexes{};
    static constexpr std::array<Index, 0> indexes{};
};

template <>
struct Schema<testing::Session> {
    static constexpr std::array<Foreign_key, 2> foreign_keys{
        Foreign_key{std::string_view{"player"}, core::Describe<testing::Player>::table},
        // A NULL cue has no parent, as SQL says: the foreign key covers the rows that hold one.
        Foreign_key{std::string_view{"cue"}, core::Describe<testing::Cue>::table}};
    static constexpr std::array<Unique_index, 0> unique_indexes{};
    // A player's sessions by when they started: the field-type tests' index.
    static constexpr std::array<std::string_view, 2> player_and_started{
        std::string_view{"player"}, std::string_view{"started"}};
    static constexpr std::array<Index, 1> indexes{
        Index{std::span<const std::string_view>{player_and_started}}};
};

}  // namespace zerox::db