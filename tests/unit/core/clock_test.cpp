#include <gtest/gtest.h>

#include <chrono>

#include <zerox/core/clock.hpp>
#include <zerox/testing/manual_clock.hpp>

namespace {

using zerox::testing::Manual_clock;

TEST(ClockTest, AManualClockReturnsTheTimesItWasCreatedWith) {
    const std::chrono::system_clock::time_point created_utc{std::chrono::hours{1}};
    const std::chrono::steady_clock::time_point created_stamp{std::chrono::seconds{3600}};
    Manual_clock clock{created_utc, created_stamp};

    EXPECT_EQ(clock.utc_now(), created_utc);
    EXPECT_EQ(clock.timestamp(), created_stamp);
}

TEST(ClockTest, AdvancingAManualClockMovesUtcNowAndTimestampByTheSameDuration) {
    const std::chrono::system_clock::time_point created_utc{std::chrono::hours{1}};
    const std::chrono::steady_clock::time_point created_stamp{std::chrono::seconds{3600}};
    Manual_clock clock{created_utc, created_stamp};

    const std::chrono::nanoseconds by{std::chrono::seconds{90}};
    clock.advance(by);

    const auto moved_utc = created_utc + std::chrono::duration_cast<std::chrono::system_clock::duration>(by);
    const auto moved_stamp = created_stamp + std::chrono::duration_cast<std::chrono::steady_clock::duration>(by);
    EXPECT_EQ(clock.utc_now(), moved_utc);
    EXPECT_EQ(clock.timestamp(), moved_stamp);
}

TEST(ClockTest, AManualClockDoesNotMoveByItself) {
    const std::chrono::system_clock::time_point created_utc{std::chrono::hours{1}};
    const std::chrono::steady_clock::time_point created_stamp{std::chrono::seconds{3600}};
    Manual_clock clock{created_utc, created_stamp};

    const auto first_utc = clock.utc_now();
    const auto first_stamp = clock.timestamp();
    const auto second_utc = clock.utc_now();
    const auto second_stamp = clock.timestamp();

    EXPECT_EQ(second_utc, first_utc);
    EXPECT_EQ(second_stamp, first_stamp);
}

}  // namespace