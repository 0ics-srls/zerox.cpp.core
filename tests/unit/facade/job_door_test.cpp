#include <gtest/gtest.h>

#include <stop_token>

#include <zerox/core/job.hpp>
#include <zerox/facade/job_door.hpp>

namespace {

// The handle an app declares: its C header names it, its door derives it from the kit's Cancel.
struct Sample_cancel : zerox::facade::Cancel {};

struct Recorder {
    void* seen_context = nullptr;
    double seen_percent = -1.0;
};

void record(void* context, double percent) {
    auto* recorder = static_cast<Recorder*>(context);
    recorder->seen_context = context;
    recorder->seen_percent = percent;
}

TEST(JobDoorTest, ANewHandleIsNotRequestedUntilRequested) {
    auto* handle = zerox::facade::new_cancel<Sample_cancel>();
    ASSERT_NE(handle, nullptr);
    EXPECT_FALSE(zerox::facade::requested(handle));
    zerox::facade::request(handle);
    EXPECT_TRUE(zerox::facade::requested(handle));
    EXPECT_TRUE(zerox::facade::token_of(handle).stop_requested());
    zerox::facade::free_cancel(handle);
}

TEST(JobDoorTest, RequestingRunsTheStopCallbacksOfItsToken) {
    auto* handle = zerox::facade::new_cancel<Sample_cancel>();
    ASSERT_NE(handle, nullptr);
    int calls = 0;
    {
        std::stop_callback callback{zerox::facade::token_of(handle), [&calls] { ++calls; }};
        zerox::facade::request(handle);
        EXPECT_EQ(calls, 1);
    }
    zerox::facade::free_cancel(handle);
}

TEST(JobDoorTest, ANullHandleIsATokenNeverRequested) {
    zerox::facade::request(nullptr);
    zerox::facade::free_cancel<Sample_cancel>(nullptr);
    EXPECT_FALSE(zerox::facade::requested(nullptr));
    EXPECT_FALSE(zerox::facade::token_of(nullptr).stop_possible());
}

TEST(JobDoorTest, ProgressOfForwardsThePercentAndTheContext) {
    Recorder recorder;
    const zerox::core::Progress progress = zerox::facade::progress_of(&record, &recorder);
    progress(42.5);
    EXPECT_EQ(recorder.seen_context, static_cast<void*>(&recorder));
    EXPECT_DOUBLE_EQ(recorder.seen_percent, 42.5);
}

TEST(JobDoorTest, ProgressOfANullCallbackDoesNothing) {
    const zerox::core::Progress progress = zerox::facade::progress_of(nullptr, nullptr);
    EXPECT_NO_THROW(progress(10.0));
}

}  // namespace