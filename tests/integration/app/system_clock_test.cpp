#include <gtest/gtest.h>

#include <zerox/app/system_clock.hpp>

namespace {

using zerox::app::System_clock;

TEST(SystemClockTest, TwoTimestampsOfTheSystemClockNeverGoBackwards) {
    const System_clock clock;
    const auto first = clock.timestamp();
    const auto second = clock.timestamp();
    EXPECT_GE(second, first);
}

}  // namespace