#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <numeric>
#include <stdexcept>
#include <thread>
#include <vector>

#include "maze/core/jobs.hpp"
#include "maze/core/log.hpp"

using namespace maze;

TEST_CASE("jobs run and can be waited for") {
    JobSystem jobs;
    CHECK(jobs.thread_count() >= 1);
    int value = 0;
    const JobHandle job = jobs.submit([&] { value = 42; });
    jobs.wait(job);
    CHECK(job.done());
    CHECK(value == 42);
    CHECK(JobHandle().done());
    jobs.wait({});
}

TEST_CASE("many small jobs from many threads") {
    JobSystem jobs(4);
    std::atomic<int> count{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&] {
            std::vector<JobHandle> handles;
            for (int i = 0; i < 2500; ++i)
                handles.push_back(jobs.submit([&] { ++count; }));
            for (const JobHandle& h : handles)
                jobs.wait(h);
        });
    }
    for (std::thread& t : threads)
        t.join();
    CHECK(count == 10000);
}

TEST_CASE("nested waiting does not deadlock, even with one worker") {
    JobSystem jobs(1);
    std::function<int(int)> fibonacci = [&](int n) {
        if (n < 2) return n;
        int a = 0;
        const JobHandle job = jobs.submit([&] { a = fibonacci(n - 1); });
        const int b = fibonacci(n - 2);
        jobs.wait(job);
        return a + b;
    };
    int result = 0;
    jobs.wait(jobs.submit([&] { result = fibonacci(12); }));
    CHECK(result == 144);
}

TEST_CASE("parallel_for covers every index once") {
    JobSystem jobs(3);
    for (std::size_t count : {0u, 1u, 7u, 1000u, 100003u}) {
        for (std::size_t grain : {0u, 1u, 64u, 200000u}) {
            if (count > 1000 && grain < 64) continue;
            std::vector<int> hits(count, 0);
            jobs.parallel_for(count, grain, [&](std::size_t begin, std::size_t end) {
                for (std::size_t i = begin; i < end; ++i)
                    ++hits[i];
            });
            CHECK(std::accumulate(hits.begin(), hits.end(), std::size_t{0}) == count);
            CHECK(std::all_of(hits.begin(), hits.end(), [](int h) { return h == 1; }));
        }
    }
}

TEST_CASE("nested parallel_for") {
    JobSystem jobs(2);
    std::atomic<int> count{0};
    jobs.parallel_for(20, 1, [&](std::size_t, std::size_t) {
        jobs.parallel_for(50, 5, [&](std::size_t begin, std::size_t end) { count += static_cast<int>(end - begin); });
    });
    CHECK(count == 1000);
}

TEST_CASE("a job that throws is logged and counts as done") {
    REQUIRE(log::configure({.console = false}).ok());
    const auto old = log::recent();
    JobSystem jobs(1);
    const JobHandle job = jobs.submit([] { throw std::runtime_error("broken job"); });
    jobs.wait(job);
    CHECK(job.done());
    const auto messages = log::recent(old.empty() ? 0 : old.back().sequence);
    REQUIRE(messages.size() == 1);
    CHECK(messages[0].level == log::Level::Error);
    CHECK(messages[0].text.find("broken job") != std::string::npos);
    int after = 0;
    jobs.wait(jobs.submit([&] { after = 1; }));
    CHECK(after == 1);
    REQUIRE(log::configure({}).ok());
}

TEST_CASE("the destructor finishes all jobs, also those made by jobs") {
    std::atomic<int> count{0};
    {
        JobSystem jobs(2);
        for (int i = 0; i < 100; ++i)
            jobs.submit([&] {
                ++count;
                jobs.submit([&] { ++count; });
            });
    }
    CHECK(count == 200);
}

TEST_CASE("main thread tasks run in pump_main") {
    JobSystem jobs(2);
    const std::thread::id main = std::this_thread::get_id();
    int runs = 0;
    bool on_main = true;
    jobs.parallel_for(10, 1, [&](std::size_t, std::size_t) {
        jobs.run_on_main([&] {
            ++runs;
            on_main = on_main && std::this_thread::get_id() == main;
            if (runs == 1) jobs.run_on_main([&] { runs += 100; });  // belongs to the next pump
        });
    });
    CHECK(runs == 0);
    jobs.pump_main();
    CHECK(runs == 10);
    CHECK(on_main);
    jobs.pump_main();
    CHECK(runs == 110);
}

TEST_CASE("waiting for a limited time") {
    JobSystem jobs(1);
    std::atomic<bool> begun{false}, go_on{false};
    const JobHandle slow = jobs.submit([&] {
        begun = true;
        while (!go_on)
            std::this_thread::yield();
    });
    while (!begun)
        std::this_thread::yield();
    CHECK_FALSE(jobs.wait_for(slow, 0));
    CHECK_FALSE(jobs.wait_for(slow, 0.001));
    // Unlike wait() it does not run the others, although the only worker is busy.
    const JobHandle other = jobs.submit([] {});
    CHECK_FALSE(jobs.wait_for(slow, 0.05));
    CHECK_FALSE(other.done());
    go_on = true;
    CHECK(jobs.wait_for(slow, 60));
    CHECK(jobs.wait_for(slow, 0));
    CHECK(jobs.wait_for({}, 0));
}

TEST_CASE("parallel_for does not run other jobs while it waits") {
    JobSystem jobs(2);
    std::atomic<bool> go{false};
    std::atomic<int> busy{0}, others{0};
    std::vector<JobHandle> handles;
    for (int i = 0; i < 2; ++i)
        handles.push_back(jobs.submit([&] {
            ++busy;
            while (!go)
                std::this_thread::yield();
        }));
    while (busy < 2)
        std::this_thread::yield();
    for (int i = 0; i < 20; ++i)
        handles.push_back(jobs.submit([&] { ++others; }));
    // Every worker is busy, so this thread does all of it, and nothing else.
    std::atomic<int> sum{0};
    for (int k = 0; k < 50; ++k)
        jobs.parallel_for(100, 3, [&](std::size_t begin, std::size_t end) { sum += static_cast<int>(end - begin); });
    CHECK(sum == 5000);
    CHECK(others == 0);
    go = true;
    for (const JobHandle& handle : handles)
        jobs.wait(handle);
    CHECK(others == 20);
}

TEST_CASE("many short loops while long jobs run, with loops inside of these") {
    JobSystem jobs(3);
    std::atomic<int> inside{0}, running{0};
    std::vector<JobHandle> loading;
    for (int i = 0; i < 12; ++i)
        loading.push_back(jobs.submit([&] {
            ++running;
            for (int k = 0; k < 20; ++k)
                jobs.parallel_for(16, 2, [&](std::size_t begin, std::size_t end) {
                    for (std::size_t row = begin; row < end; ++row)
                        jobs.parallel_for(
                            5, 1, [&](std::size_t from, std::size_t to) { inside += static_cast<int>(to - from); });
                });
        }));
    while (running == 0)
        std::this_thread::yield();
    int wrong = 0;
    for (int k = 0; k < 3000; ++k) {
        std::vector<int> seen(18, 0);  // is gone after each loop: no helper may come later
        jobs.parallel_for(seen.size(), 2, [&seen](std::size_t begin, std::size_t end) {
            for (std::size_t i = begin; i < end; ++i)
                ++seen[i];
        });
        for (const int times : seen)
            wrong += times == 1 ? 0 : 1;
    }
    CHECK(wrong == 0);
    for (const JobHandle& handle : loading)
        jobs.wait(handle);
    CHECK(inside == 12 * 20 * 16 * 5);
}
