#include <gtest/gtest.h>

#include <boost/asio.hpp>

#include <expected>
#include <functional>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <vector>

#include <zerox/app/job_runner.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/job.hpp>

namespace {

using zerox::app::Job_runner;
using zerox::core::Error;
using zerox::core::Error_code;
using zerox::core::Progress;
using Work = std::function<std::expected<int, Error>(std::stop_token)>;
using Done = std::function<void(std::expected<int, Error>)>;

TEST(JobRunnerTest, AStartedJobRunsOnlyWhenTheExecutorRunsAndDoneGetsItsValue) {
    boost::asio::io_context io;
    Job_runner runner{io.get_executor()};
    bool ran = false;
    std::optional<std::expected<int, Error>> got;
    const Work work = [&ran](std::stop_token) -> std::expected<int, Error> {
        ran = true;
        return 42;
    };
    const Done done = [&](std::expected<int, Error> result) { got = result; };
    runner.start({}, work, done);

    // The work runs when the executor runs, not at start.
    EXPECT_FALSE(ran);
    EXPECT_EQ(runner.running(), 1u);

    io.run();

    EXPECT_TRUE(ran);
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(**got, 42);
    EXPECT_EQ(runner.running(), 0u);
}

TEST(JobRunnerTest, TheCallersCancelBeforeTheRunReachesTheWorkAsAStopRequest) {
    boost::asio::io_context io;
    Job_runner runner{io.get_executor()};
    std::stop_source source;
    std::optional<Error_code> got;
    const Work work = [](std::stop_token cancel) -> std::expected<int, Error> {
        if (cancel.stop_requested()) {
            return std::unexpected(Error{Error_code::cancelled, "", "cancelled"});
        }
        return 1;
    };
    const Done done = [&](std::expected<int, Error> result) {
        if (!result.has_value()) {
            got = result.error().code;
        }
    };
    runner.start(source.get_token(), work, done);

    source.request_stop();
    io.run();

    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(*got, Error_code::cancelled);
}

TEST(JobRunnerTest, StopAllReachesEveryRunningJobAsAStopRequest) {
    boost::asio::io_context io;
    Job_runner runner{io.get_executor()};
    int stopped = 0;
    const Work work = [&stopped](std::stop_token cancel) -> std::expected<int, Error> {
        if (cancel.stop_requested()) {
            ++stopped;
            return std::unexpected(Error{Error_code::cancelled, "", "cancelled"});
        }
        return 1;
    };
    const Done done = [](std::expected<int, Error>) {};
    runner.start({}, work, done);
    runner.start({}, work, done);

    runner.stop_all();
    io.run();

    EXPECT_EQ(stopped, 2);
}

TEST(JobRunnerTest, ProgressReportedByTheWorkReachesTheCallersCallbackInOrder) {
    boost::asio::io_context io;
    Job_runner runner{io.get_executor()};
    std::vector<double> reported;
    const Progress progress{[&reported](double percent) { reported.push_back(percent); }};
    const Work work = [&progress](std::stop_token) -> std::expected<int, Error> {
        progress(0);
        progress(50);
        progress(100);
        return 7;
    };
    const Done done = [](std::expected<int, Error>) {};
    runner.start({}, work, done);

    io.run();

    const std::vector<double> expected{0, 50, 100};
    EXPECT_EQ(reported, expected);
}

TEST(JobRunnerTest, AWorkThatThrowsGivesDoneAStorageErrorAndNothingEscapesTheExecutor) {
    boost::asio::io_context io;
    Job_runner runner{io.get_executor()};
    std::optional<std::expected<int, Error>> got;
    const Work work = [](std::stop_token) -> std::expected<int, Error> {
        throw std::runtime_error("work broke");
    };
    const Done done = [&](std::expected<int, Error> result) { got = result; };
    runner.start({}, work, done);

    // io.run() returns normally: the exception became an Error for done.
    io.run();

    ASSERT_TRUE(got.has_value());
    ASSERT_FALSE(got->has_value());
    EXPECT_EQ(got->error().code, Error_code::storage);
    EXPECT_NE(got->error().detail.find("work broke"), std::string::npos);
}

}  // namespace