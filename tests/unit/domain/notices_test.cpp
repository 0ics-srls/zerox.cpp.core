#include <gtest/gtest.h>

#include <atomic>
#include <latch>
#include <string>
#include <thread>
#include <vector>

#include <zerox/core/changes.hpp>
#include <zerox/domain/notices.hpp>

namespace {

using zerox::core::Subscription;
using zerox::domain::Notices;

TEST(NoticesTest, EveryListenerReceivesTheNoticeInTheOrderOfTheSubscriptions) {
    Notices<int> notices;
    std::vector<std::string> received;
    (void)notices.subscribe([&](int value) { received.push_back("first " + std::to_string(value)); });
    (void)notices.subscribe([&](int value) { received.push_back("second " + std::to_string(value)); });
    notices.notify(7);
    EXPECT_EQ(received, (std::vector<std::string>{"first 7", "second 7"}));
}

TEST(NoticesTest, AnUnsubscribedListenerReceivesNothingAndAnUnknownTokenIsIgnored) {
    Notices<int> notices;
    int kept = 0;
    int gone = 0;
    (void)notices.subscribe([&](int) { ++kept; });
    const Subscription token = notices.subscribe([&](int) { ++gone; });
    notices.unsubscribe(token);
    notices.unsubscribe(token);
    notices.unsubscribe(99);
    notices.notify(1);
    EXPECT_EQ(kept, 1);
    EXPECT_EQ(gone, 0);
}

TEST(NoticesTest, AListenerMayUnsubscribeItselfWhileItIsCalled) {
    Notices<> notices;
    int count = 0;
    Subscription token = 0;
    token = notices.subscribe([&] {
        ++count;
        notices.unsubscribe(token);
    });
    notices.notify();
    notices.notify();
    EXPECT_EQ(count, 1);
}

TEST(NoticesTest, AListenerMayCauseAnotherNotice) {
    Notices<int> notices;
    std::vector<int> received;
    (void)notices.subscribe([&](int value) {
        received.push_back(value);
        if (value > 0) notices.notify(value - 1);
    });
    notices.notify(2);
    EXPECT_EQ(received, (std::vector<int>{2, 1, 0}));
}

TEST(NoticesTest, UnsubscribeReturnsOnlyWhenTheRunningCallHasEnded) {
    Notices<> notices;
    std::latch started{1};
    std::latch release{1};
    std::atomic<bool> has_ended{false};
    const Subscription token = notices.subscribe([&] {
        started.count_down();
        release.wait();
        has_ended = true;
    });
    std::jthread caller([&] { notices.notify(); });
    started.wait();
    std::jthread releaser([&] { release.count_down(); });
    notices.unsubscribe(token);
    EXPECT_TRUE(has_ended);
}

}  // namespace
