#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

#include <zerox/testing/run_program.hpp>

namespace {

using zerox::testing::run_program;

const std::filesystem::path& program_echo() {
    static const std::filesystem::path path{ZEROX_PROGRAM_ECHO};
    return path;
}

TEST(RunProgramTest, RunsTheProgramWithItsArgumentsAndReadsItsOutput) {
    const auto result = run_program(program_echo(), {"0", "a", "b"});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.out, "a\nb\n");
    EXPECT_EQ(result.err, "");
}

TEST(RunProgramTest, PassesTheEnvironmentItIsGiven) {
    const auto result = run_program(program_echo(), {"0"}, {"ZEROX_ECHO_ERR=from-env"});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.out, "");
    EXPECT_EQ(result.err, "from-env");
}

TEST(RunProgramTest, ReturnsTheProgramsExitCode) {
    const auto result = run_program(program_echo(), {"3"});
    EXPECT_EQ(result.exit_code, 3);
    EXPECT_EQ(result.out, "");
    EXPECT_EQ(result.err, "");
}

}  // namespace