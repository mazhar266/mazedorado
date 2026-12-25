#include <doctest/doctest.h>

#include <algorithm>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "maze/core/jobs.hpp"
#include "maze/ecs/registry.hpp"

using namespace maze;

namespace {
struct A {
    int value = 0;
};
struct B {
    std::string text;
};
struct Tag {};
struct MoveOnly {
    std::unique_ptr<int> data;
};
}  // namespace

TEST_CASE("handles of destroyed entities stay invalid") {
    Registry r;
    CHECK_FALSE(r.valid(kNullEntity));
    CHECK_FALSE(static_cast<bool>(kNullEntity));
    const Entity a = r.create();
    r.add(a, A{1});
    CHECK(r.valid(a));
    r.destroy(a);
    CHECK_FALSE(r.valid(a));
    const Entity b = r.create();
    CHECK(b.index == a.index);
    CHECK(b != a);
    CHECK_FALSE(r.valid(a));
    CHECK_FALSE(r.has<A>(a));
    CHECK_FALSE(r.has<A>(b));
    r.add(b, A{2});
    CHECK(r.try_get<A>(a) == nullptr);
    r.destroy(a);  // ignored
    r.remove<A>(a);
    CHECK(r.get<A>(b).value == 2);
}

TEST_CASE("the lowest free index is used first, also after clear") {
    Registry r;
    std::vector<Entity> e;
    for (int i = 0; i < 6; ++i)
        e.push_back(r.create());
    r.destroy(e[4]);
    r.destroy(e[1]);
    r.destroy(e[3]);
    CHECK(r.create().index == 1);
    CHECK(r.create().index == 3);
    CHECK(r.create().index == 4);
    CHECK(r.create().index == 6);
    r.clear();
    CHECK(r.size() == 0);
    for (std::uint32_t i = 0; i < 9; ++i)
        CHECK(r.create().index == i);
    for (Entity old : e)
        CHECK_FALSE(r.valid(old));
}

TEST_CASE("add, replace, get and remove") {
    Registry r;
    const Entity e = r.create();
    CHECK(r.try_get<A>(e) == nullptr);
    r.add<A>(e).value = 5;
    CHECK(r.get<A>(e).value == 5);
    r.add(e, A{6});
    CHECK(std::as_const(r).get<A>(e).value == 6);
    CHECK(r.view<A>().count() == 1);
    r.add<Tag>(e);
    CHECK(r.has<Tag>(e));
    r.remove<A>(e);
    r.remove<A>(e);
    CHECK_FALSE(r.has<A>(e));
    CHECK(r.has<Tag>(e));
    r.add(e, MoveOnly{std::make_unique<int>(3)});
    CHECK(*r.get<MoveOnly>(e).data == 3);
}

TEST_CASE("the sparse set behaves like a map") {
    Registry r;
    std::map<std::uint32_t, std::pair<Entity, int>> expected;
    std::mt19937 random(7);
    std::vector<Entity> entities;
    for (int i = 0; i < 200; ++i)
        entities.push_back(r.create());
    for (int i = 0; i < 20000; ++i) {
        const Entity e = entities[random() % entities.size()];
        if (random() % 2) {
            r.add(e, A{i});
            expected[e.index] = {e, i};
        } else {
            r.remove<A>(e);
            expected.erase(e.index);
        }
    }
    const std::vector<Entity> found = r.view<A>().entities();
    REQUIRE(found.size() == expected.size());
    std::size_t i = 0;
    for (const auto& [index, entry] : expected) {
        CHECK(found[i++] == entry.first);
        CHECK(r.get<A>(entry.first).value == entry.second);
    }
}

TEST_CASE("queue_destroy waits for flush_destroyed") {
    Registry r;
    const Entity e = r.create(), other = r.create();
    r.add(e, A{1});
    r.queue_destroy(e);
    r.queue_destroy(e);
    CHECK(r.valid(e));
    CHECK(r.has<A>(e));
    CHECK(r.destroy_queued(e));
    CHECK_FALSE(r.destroy_queued(other));
    r.flush_destroyed();
    CHECK_FALSE(r.valid(e));
    CHECK_FALSE(r.destroy_queued(e));
    CHECK(r.valid(other));
    // The index is used again; the old request must not hit the new entity.
    const Entity reused = r.create();
    CHECK(reused.index == e.index);
    CHECK_FALSE(r.destroy_queued(reused));
    r.flush_destroyed();
    CHECK(r.valid(reused));

    r.queue_destroy(reused);
    r.destroy(reused);
    const Entity again = r.create();
    r.flush_destroyed();
    CHECK(r.valid(again));
    r.queue_destroy(again);
    r.clear();
    const Entity fresh = r.create();
    r.flush_destroyed();
    CHECK(r.valid(fresh));
}

TEST_CASE("views") {
    Registry r;
    std::vector<Entity> e;
    for (int i = 0; i < 10; ++i) {
        e.push_back(r.create());
        if (i % 2 == 0) r.add(e.back(), A{i});
        if (i % 3 == 0) r.add(e.back(), B{std::to_string(i)});
    }
    CHECK(r.view<A, B>().entities() == std::vector{e[0], e[6]});
    CHECK(r.view<B, A>().entities() == std::vector{e[0], e[6]});
    CHECK(r.view<A>().count() == 5);
    CHECK(r.view<B>().first() == e[0]);
    CHECK(r.view<Tag>().first() == kNullEntity);
    CHECK(r.view<A, Tag>().count() == 0);
    CHECK(r.entities() == e);

    r.view<A>().each([](A& a) { a.value += 100; });
    r.view<A, B>().each([](Entity, A& a, B& b) { b.text = std::to_string(a.value); });
    CHECK(r.get<B>(e[6]).text == "106");
    int sum = 0;
    std::as_const(r).view<A>().each([&](const A& a) { sum += a.value; });
    CHECK(sum == 520);

    // Destroying while walking over a copy of the list.
    for (Entity x : r.view<A>().entities())
        r.destroy(x);
    CHECK(r.view<A>().count() == 0);
    CHECK(r.size() == 5);
}

TEST_CASE("other components may be added inside each") {
    Registry r;
    for (int i = 0; i < 50; ++i)
        r.add(r.create(), A{i});
    r.view<A>().each([&](Entity e, A& a) { r.add(e, B{std::to_string(a.value)}); });
    CHECK(r.view<A, B>().count() == 50);
}

TEST_CASE("on_remove handlers") {
    Registry r;
    std::vector<std::string> calls;
    Subscription a = r.on_remove<A>([&](Registry& reg, Entity e) {
        // Everything is still there, whatever the order of the component types is.
        calls.push_back("A" + std::to_string(reg.get<A>(e).value) + (reg.has<B>(e) ? "+B" : ""));
    });
    Subscription b = r.on_remove<B>([&](Registry& reg, Entity e) { calls.push_back(reg.has<A>(e) ? "B+A" : "B"); });
    const Entity e = r.create(), f = r.create(), g = r.create();
    r.add(e, A{1});
    r.add(e, A{2});  // replacing does not call it
    CHECK(calls.empty());
    r.remove<A>(e);
    CHECK(calls == std::vector<std::string>{"A2"});

    calls.clear();
    r.add(f, A{3});
    r.add(f, B{});
    r.destroy(f);
    std::sort(calls.begin(), calls.end());
    CHECK(calls == std::vector<std::string>{"A3+B", "B+A"});

    calls.clear();
    r.add(g, A{4});
    b.reset();
    r.add(g, B{});
    r.clear();
    CHECK(calls == std::vector<std::string>{"A4+B"});
    a.reset();
    r.add(r.create(), A{});
    r.clear();
    CHECK(calls.size() == 1);
}

TEST_CASE("an on_remove subscription may outlive the registry") {
    Subscription s;
    {
        Registry r;
        s = r.on_remove<A>([](Registry&, Entity) {});
    }
    s.reset();
}

TEST_CASE("components of different entities can be written in parallel") {
    Registry r;
    JobSystem jobs(3);
    for (int i = 0; i < 5000; ++i)
        r.add(r.create(), A{i});
    const std::vector<Entity> entities = r.view<A>().entities();
    jobs.parallel_for(entities.size(), 100, [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i)
            r.get<A>(entities[i]).value *= 2;
    });
    for (std::size_t i = 0; i < entities.size(); ++i)
        REQUIRE(r.get<A>(entities[i]).value == static_cast<int>(i) * 2);
}
