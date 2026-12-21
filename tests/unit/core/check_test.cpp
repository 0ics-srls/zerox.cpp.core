#include <gtest/gtest.h>

#include <limits>

#include <zerox/core/check.hpp>
#include <zerox/core/error.hpp>
#include <zerox/testing/sample_builders.hpp>
#include <zerox/testing/sample_records.hpp>

namespace {

using zerox::core::check;
using zerox::core::Error_code;
using zerox::core::Id;
using zerox::testing::a_cue;
using zerox::testing::a_player;
using zerox::testing::a_current_player;
using zerox::testing::a_session;

TEST(CheckTest, StandardPlayerPasses) {
    EXPECT_TRUE(check(a_player()).has_value());
}

TEST(CheckTest, StandardCuePasses) {
    EXPECT_TRUE(check(a_cue(Id{})).has_value());
}

TEST(CheckTest, StandardCurrentPlayerPasses) {
    EXPECT_TRUE(check(a_current_player(Id{}, Id{})).has_value());
}

TEST(CheckTest, MassBelowMinimumIsInvalid) {
    auto cue = a_cue(Id{});
    cue.mass = 0.39;
    const auto result = check(cue);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "mass");
}

TEST(CheckTest, MassAboveMaximumIsInvalid) {
    auto cue = a_cue(Id{});
    cue.mass = 0.71;
    const auto result = check(cue);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "mass");
}

TEST(CheckTest, MassOnTheInclusiveLimitsPasses) {
    auto at_minimum = a_cue(Id{});
    at_minimum.mass = 0.40;
    EXPECT_TRUE(check(at_minimum).has_value());
    auto at_maximum = a_cue(Id{});
    at_maximum.mass = 0.70;
    EXPECT_TRUE(check(at_maximum).has_value());
}

TEST(CheckTest, SkillNaNIsInvalid) {
    auto player = a_player();
    player.skill = std::numeric_limits<double>::quiet_NaN();
    const auto result = check(player);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "skill");
}

TEST(CheckTest, FirstOutOfRangeMemberInStructOrderWins) {
    auto cue = a_cue(Id{});
    cue.mass = 0.71;
    cue.tip_radius = 0.02;
    const auto result = check(cue);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().field, "mass");
}

TEST(CheckTest, StandardSessionPasses) {
    EXPECT_TRUE(check(a_session(Id{1})).has_value());
}

TEST(CheckTest, ShotsAboveMaximumIsInvalid) {
    auto session = a_session(Id{1});
    session.shots = 10001;
    const auto result = check(session);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "shots");
}

TEST(CheckTest, OptionalScoreHoldingOutsideTheLimitsIsInvalid) {
    auto session = a_session(Id{1});
    session.score = 1.5;
    const auto result = check(session);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "score");
}

TEST(CheckTest, EmptyOptionalsAreAccepted) {
    auto session = a_session(Id{1});
    session.score = std::nullopt;
    session.note = std::nullopt;
    session.tip = std::nullopt;
    EXPECT_TRUE(check(session).has_value());
}

}  // namespace