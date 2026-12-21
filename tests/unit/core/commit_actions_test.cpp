#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <vector>

#include <zerox/core/commit_actions.hpp>
#include <zerox/core/error.hpp>

namespace {

using zerox::core::Commit_actions;
using zerox::core::Error_code;

TEST(CommitActionsTest, AddedActionsAreTakenInOrderAndTheListIsEmptyAfter) {
    Commit_actions actions;
    std::vector<std::string> order;
    actions.add([&] { order.push_back("first"); });
    actions.add([&] { order.push_back("second"); });

    const auto taken = actions.take();
    ASSERT_EQ(taken.size(), 2u);
    for (auto& action : taken) {
        action();
    }
    EXPECT_EQ(order, (std::vector<std::string>{"first", "second"}));
    EXPECT_TRUE(actions.take().empty());  // the list is empty after
}

TEST(CommitActionsTest, DiscardFromAMarkDropsOnlyTheActionsAddedAfterIt) {
    Commit_actions actions;
    std::vector<std::string> order;
    actions.add([&] { order.push_back("before"); });
    const auto mark = actions.mark();
    actions.add([&] { order.push_back("after"); });
    actions.discard_from(mark);

    const auto taken = actions.take();
    ASSERT_EQ(taken.size(), 1u);
    for (auto& action : taken) {
        action();
    }
    EXPECT_EQ(order, std::vector<std::string>{"before"});
}

TEST(CommitActionsTest, RunAllRunsEveryActionInOrderAndReturnsSuccess) {
    std::vector<std::string> order;
    const auto result = Commit_actions::run_all({[&] { order.push_back("first"); },
                                                 [&] { order.push_back("second"); }});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(order, (std::vector<std::string>{"first", "second"}));
}

TEST(CommitActionsTest, RunAllWithAThrowingActionStillRunsTheOthersAndReturnsStorageAfterCommitWithTheFirstMessage) {
    std::vector<std::string> order;
    const auto result = Commit_actions::run_all({[]() -> void { throw std::runtime_error("primo"); },
                                                 []() -> void { throw std::runtime_error("secondo"); },
                                                 [&] { order.push_back("third"); }});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::storage);
    EXPECT_EQ(result.error().field, "after_commit");
    EXPECT_EQ(result.error().detail, "primo");  // the first exception's message
    EXPECT_EQ(order, std::vector<std::string>{"third"});
}

}  // namespace