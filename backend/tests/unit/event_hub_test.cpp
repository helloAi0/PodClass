#include "services/event_hub.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <thread>

using namespace podclass::services;
using namespace std::chrono_literals;

TEST(EventHub, AssignsSequentialIdsAndReturnsOnlyNewerEvents) {
    EventHub hub;
    hub.open("a");
    hub.publish("a", "x", "1");
    hub.publish("a", "y", "2");
    const auto all = hub.wait_after("a", 0, 10ms, {});
    ASSERT_EQ(all.events.size(), 2U);
    EXPECT_EQ(all.events[0].id, 1);
    EXPECT_EQ(all.events[1].id, 2);
    const auto rest = hub.wait_after("a", 1, 10ms, {});
    ASSERT_EQ(rest.events.size(), 1U);
    EXPECT_EQ(rest.events[0].type, "y");
    EXPECT_TRUE(rest.known);
    EXPECT_FALSE(rest.closed);
}

TEST(EventHub, TimesOutQuietlyWhenNothingArrives) {
    EventHub hub;
    hub.open("a");
    const auto start = std::chrono::steady_clock::now();
    const auto batch = hub.wait_after("a", 0, 30ms, {});
    EXPECT_GE(std::chrono::steady_clock::now() - start, 25ms);
    EXPECT_TRUE(batch.events.empty());
    EXPECT_TRUE(batch.known);
}

TEST(EventHub, AWaitingReaderWakesWhenAnEventIsPublished) {
    EventHub hub;
    hub.open("a");
    std::jthread writer([&] {
        std::this_thread::sleep_for(20ms);
        hub.publish("a", "x", "1");
    });
    const auto start = std::chrono::steady_clock::now();
    const auto batch = hub.wait_after("a", 0, 5s, {});
    EXPECT_LT(std::chrono::steady_clock::now() - start, 2s);
    ASSERT_EQ(batch.events.size(), 1U);
}

TEST(EventHub, StopTokenReleasesAWaitingReader) {
    EventHub hub;
    hub.open("a");
    std::stop_source stop;
    std::jthread stopper([&] {
        std::this_thread::sleep_for(20ms);
        stop.request_stop();
    });
    const auto start = std::chrono::steady_clock::now();
    const auto batch = hub.wait_after("a", 0, 5s, stop.get_token());
    EXPECT_LT(std::chrono::steady_clock::now() - start, 2s);
    EXPECT_TRUE(batch.events.empty());
}

TEST(EventHub, UnknownStreamIsReportedNotInvented) {
    EventHub hub;
    const auto batch = hub.wait_after("nope", 0, 10ms, {});
    EXPECT_FALSE(batch.known);
}

TEST(EventHub, TerminalEventClosesTheStreamAndLaterPublishesAreIgnored) {
    EventHub hub;
    hub.open("a");
    hub.publish("a", "done", "{}", true);
    hub.publish("a", "late", "{}");
    const auto batch = hub.wait_after("a", 0, 10ms, {});
    ASSERT_EQ(batch.events.size(), 1U);
    EXPECT_TRUE(batch.closed);
    EXPECT_TRUE(batch.events[0].terminal);
}

TEST(EventHub, OnlyTheNewestFinishedStreamsAreRetained) {
    EventHub hub(2);
    for (const char* id : {"a", "b", "c"}) {
        hub.open(id);
        hub.publish(id, "done", "{}", true);
    }
    EXPECT_FALSE(hub.wait_after("a", 0, 1ms, {}).known);  // evicted: DB replay takes over
    EXPECT_TRUE(hub.wait_after("b", 0, 1ms, {}).known);
    EXPECT_TRUE(hub.wait_after("c", 0, 1ms, {}).known);
}

TEST(EventHub, ForgetRemovesAStreamThatNeverStarted) {
    EventHub hub;
    hub.open("a");
    hub.forget("a");
    EXPECT_FALSE(hub.wait_after("a", 0, 1ms, {}).known);
}
