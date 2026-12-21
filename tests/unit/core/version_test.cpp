#include <gtest/gtest.h>

#include <format>
#include <string_view>

#include <zerox/core/version.hpp>

TEST(VersionTest, TheVersionIsTheProjectsVersion) {
    EXPECT_EQ(zerox::core::version, ZEROX_EXPECTED_VERSION);
}

TEST(VersionTest, ThePartsMakeTheVersion) {
    EXPECT_EQ(std::format("{}.{}.{}", zerox::core::version_major, zerox::core::version_minor,
                          zerox::core::version_patch),
              zerox::core::version);
}