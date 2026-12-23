#include <gtest/gtest.h>

#include <array>

#include <boost/pfr.hpp>
#include <string_view>

#include <zerox/core/describe.hpp>
#include <zerox/testing/sample_records.hpp>

namespace {

using zerox::testing::Cue;
using zerox::core::Describe;
using zerox::core::Described;
using zerox::core::Field;
using zerox::core::Id;
using zerox::testing::Player;
using zerox::testing::Current_player;

TEST(DescribeTest, PlayerIsDescribedAsTablePlayer) {
    static_assert(Described<Player>);
    EXPECT_EQ(Describe<Player>::table, "Player");
}

TEST(DescribeTest, CueIsDescribedAsTableCue) {
    static_assert(Described<Cue>);
    EXPECT_EQ(Describe<Cue>::table, "Cue");
}

TEST(DescribeTest, CurrentPlayerIsDescribedAsTableCurrentPlayer) {
    static_assert(Described<Current_player>);
    EXPECT_EQ(Describe<Current_player>::table, "Current_player");
}

TEST(DescribeTest, PlayerFieldsPairWithMembersInStructOrder) {
    static_assert(Describe<Player>::fields.size() == boost::pfr::tuple_size_v<Player>);
    const auto names = boost::pfr::names_as_array<Player>();
    EXPECT_EQ(names[0], "id");
    EXPECT_EQ(names[1], "name");
    EXPECT_EQ(names[2], "skill");
    EXPECT_EQ(names[3], "hand");
}

TEST(DescribeTest, CueFieldsPairWithMembersInStructOrder) {
    static_assert(Describe<Cue>::fields.size() == boost::pfr::tuple_size_v<Cue>);
    const auto names = boost::pfr::names_as_array<Cue>();
    EXPECT_EQ(names[0], "id");
    EXPECT_EQ(names[1], "player");
    EXPECT_EQ(names[2], "name");
    EXPECT_EQ(names[3], "mass");
    EXPECT_EQ(names[4], "tip_radius");
    EXPECT_EQ(names[5], "tip");
}

TEST(DescribeTest, CurrentPlayerFieldsPairWithMembersInStructOrder) {
    static_assert(Describe<Current_player>::fields.size() == boost::pfr::tuple_size_v<Current_player>);
    const auto names = boost::pfr::names_as_array<Current_player>();
    EXPECT_EQ(names[0], "id");
    EXPECT_EQ(names[1], "player");
    EXPECT_EQ(names[2], "cue");
}

}  // namespace

// A member without its Field cannot reach the repository: the aggregate has three members,
// the Describe only two fields, so Described is not satisfied. An explicit specialization must
// sit in a namespace enclosing the primary template, so this test-only type lives in zerox::core.
namespace zerox::core {

struct Mismatched {
    Id first{};
    double second{};
    int third{};
};

template <>
struct Describe<Mismatched> {
    static constexpr std::string_view table = "Mismatched";
    static constexpr std::array<Field, 2> fields{Field{"First"}, Field{"Second"}};
    static Mismatched standard() { return {Id{}, 0.0, 0}; }
};

static_assert(!Described<Mismatched>);

TEST(DescribeTest, AFieldSaysTheStepItIsEditedWith) {
    constexpr Field length{"Length", zerox::core::Unit::metre, 1.5, 3.2, "measured", 0.001};
    EXPECT_DOUBLE_EQ(length.step, 0.001);
}

TEST(DescribeTest, AFieldWithNoStepStatedHasNone) {
    constexpr Field name{"Name"};
    constexpr Field length{"Length", zerox::core::Unit::metre, 1.5, 3.2, "measured"};
    EXPECT_DOUBLE_EQ(name.step, 0.0);
    EXPECT_DOUBLE_EQ(length.step, 0.0);
}

}  // namespace zerox::core