#include <gtest/gtest.h>

#include <zerox/core/changes.hpp>
#include <zerox/testing/sample_records.hpp>
#include <zerox/core/id.hpp>
#include <zerox/domain/change_hub.hpp>

namespace {

using zerox::core::Change;
using zerox::testing::Cue;
using zerox::core::Describe;
using zerox::core::Id;
using zerox::domain::Change_hub;

TEST(ChangeHubTest, SubscriberReceivesPublishedChange) {
    Change_hub hub;
    Change received{};
    int count = 0;
    (void)hub.subscribe([&](const Change& change) {
        received = change;
        ++count;
    });
    hub.publish(Change{Describe<Cue>::table, Id{3}});
    EXPECT_EQ(count, 1);
    EXPECT_EQ(received.table, Describe<Cue>::table);
    EXPECT_EQ(received.id.value, 3);
}

TEST(ChangeHubTest, TwoSubscribersEachReceiveTheChangeOnce) {
    Change_hub hub;
    int first = 0;
    int second = 0;
    (void)hub.subscribe([&](const Change&) { ++first; });
    (void)hub.subscribe([&](const Change&) { ++second; });
    hub.publish(Change{Describe<Cue>::table, Id{1}});
    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 1);
}

TEST(ChangeHubTest, UnsubscribedSubscriberReceivesNothing) {
    Change_hub hub;
    int count = 0;
    const auto token = hub.subscribe([&](const Change&) { ++count; });
    hub.unsubscribe(token);
    hub.publish(Change{Describe<Cue>::table, Id{1}});
    EXPECT_EQ(count, 0);
}

TEST(ChangeHubTest, ListenerThatUnsubscribesItselfWhileCalledStopsReceiving) {
    Change_hub hub;
    int count = 0;
    zerox::core::Subscription token = 0;
    token = hub.subscribe([&](const Change&) {
        ++count;
        hub.unsubscribe(token);
    });
    hub.publish(Change{Describe<Cue>::table, Id{1}});
    hub.publish(Change{Describe<Cue>::table, Id{2}});
    EXPECT_EQ(count, 1);
}

TEST(ChangeHubTest, UnsubscribeOfAnUnknownTokenChangesNothing) {
    Change_hub hub;
    int count = 0;
    (void)hub.subscribe([&](const Change&) { ++count; });
    hub.unsubscribe(999);
    hub.publish(Change{Describe<Cue>::table, Id{1}});
    EXPECT_EQ(count, 1);
}

}  // namespace