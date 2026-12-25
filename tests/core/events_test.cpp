#include <doctest/doctest.h>

#include <memory>
#include <vector>

#include "maze/core/event_bus.hpp"

using namespace maze;

namespace {
struct Ping {
    int value;
};
struct Pong {};
}  // namespace

TEST_CASE("events reach handlers of their type, in order") {
    EventBus bus;
    std::vector<int> seen;
    const Subscription a = bus.subscribe<Ping>([&](const Ping& p) { seen.push_back(p.value); });
    const Subscription b = bus.subscribe<Ping>([&](const Ping& p) { seen.push_back(p.value * 10); });
    const Subscription c = bus.subscribe<Pong>([&](const Pong&) { seen.push_back(-1); });
    bus.emit(Ping{2});
    CHECK(seen == std::vector{2, 20});
}

TEST_CASE("a subscription ends with its object") {
    EventBus bus;
    int count = 0;
    {
        const Subscription s = bus.subscribe<Ping>([&](const Ping&) { ++count; });
        bus.emit(Ping{});
    }
    bus.emit(Ping{});
    CHECK(count == 1);

    Subscription moved;
    moved = bus.subscribe<Ping>([&](const Ping&) { ++count; });
    Subscription other = std::move(moved);
    moved.reset();
    bus.emit(Ping{});
    CHECK(count == 2);
}

TEST_CASE("subscribing and unsubscribing inside a handler") {
    EventBus bus;
    int first = 0, second = 0, added = 0;
    Subscription a, b, late;
    a = bus.subscribe<Ping>([&](const Ping&) {
        ++first;
        b.reset();  // must not be called any more, not even for this event
        a.reset();
        late = bus.subscribe<Ping>([&](const Ping&) { ++added; });
    });
    b = bus.subscribe<Ping>([&](const Ping&) { ++second; });
    bus.emit(Ping{});
    CHECK(first == 1);
    CHECK(second == 0);
    CHECK(added == 0);  // sees the next event
    bus.emit(Ping{});
    CHECK(first == 1);
    CHECK(added == 1);
}

TEST_CASE("nested emit") {
    EventBus bus;
    int pings = 0;
    const Subscription a = bus.subscribe<Ping>([&](const Ping& p) {
        ++pings;
        if (p.value > 0) bus.emit(Ping{p.value - 1});
    });
    bus.emit(Ping{3});
    CHECK(pings == 4);
}

TEST_CASE("a subscription may outlive the bus") {
    auto bus = std::make_unique<EventBus>();
    Subscription s = bus->subscribe<Ping>([](const Ping&) {});
    bus.reset();
    s.reset();
}
