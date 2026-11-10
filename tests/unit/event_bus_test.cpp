#include "ext/event_bus.h"

#include <gtest/gtest.h>
#include <string>

using starspeed::ext::event_bus;

namespace {
struct trade_completed {
    int units;
};
struct before_trade {
    int units;
    bool cancelled = false;
};
} // namespace

TEST(event_bus, delivers_to_subscribers) {
    event_bus bus;
    int seen = 0;
    bus.subscribe<trade_completed>([&](trade_completed& e) { seen += e.units; });
    bus.publish(trade_completed{3});
    bus.publish(trade_completed{4});
    EXPECT_EQ(seen, 7);
}

TEST(event_bus, events_of_other_types_are_not_delivered) {
    event_bus bus;
    int seen = 0;
    bus.subscribe<trade_completed>([&](trade_completed&) { ++seen; });
    bus.publish(before_trade{1});
    EXPECT_EQ(seen, 0);
}

TEST(event_bus, runs_by_priority_then_subscription_order) {
    event_bus bus;
    std::string order;
    bus.subscribe<trade_completed>([&](auto&) { order += 'c'; }, event_bus::last);
    bus.subscribe<trade_completed>([&](auto&) { order += 'a'; });
    bus.subscribe<trade_completed>([&](auto&) { order += 'b'; });
    bus.subscribe<trade_completed>([&](auto&) { order += '0'; }, event_bus::first);
    bus.publish(trade_completed{});
    EXPECT_EQ(order, "0abc");
}

TEST(event_bus, cancellation_stops_delivery) {
    event_bus bus;
    int later = 0;
    bus.subscribe<before_trade>([](before_trade& e) { e.cancelled = e.units > 5; });
    bus.subscribe<before_trade>([&](before_trade&) { ++later; });
    EXPECT_FALSE(bus.publish(before_trade{10}));
    EXPECT_EQ(later, 0);
    EXPECT_TRUE(bus.publish(before_trade{1}));
    EXPECT_EQ(later, 1);
}

TEST(event_bus, handlers_can_modify_the_event) {
    event_bus bus;
    bus.subscribe<trade_completed>([](trade_completed& e) { e.units *= 2; });
    trade_completed e{21};
    bus.publish(e);
    EXPECT_EQ(e.units, 42);
}

TEST(event_bus, unsubscribe_removes_handler) {
    event_bus bus;
    int seen = 0;
    auto t = bus.subscribe<trade_completed>([&](auto&) { ++seen; });
    bus.publish(trade_completed{});
    bus.unsubscribe<trade_completed>(t);
    bus.publish(trade_completed{});
    EXPECT_EQ(seen, 1);
}

TEST(event_bus, handlers_may_subscribe_during_dispatch) {
    event_bus bus;
    int inner = 0;
    bus.subscribe<trade_completed>(
        [&](auto&) { bus.subscribe<trade_completed>([&](auto&) { ++inner; }); });
    bus.publish(trade_completed{}); // new handler is not called for this publish
    EXPECT_EQ(inner, 0);
    bus.publish(trade_completed{});
    EXPECT_EQ(inner, 1);
}
