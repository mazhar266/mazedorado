#pragma once
// A fixed pool of worker threads. Used for asset decoding and data-parallel loops.
#include <cstddef>
#include <functional>
#include <memory>

namespace maze {

// Copyable reference to a submitted job. A default constructed handle counts as done.
class JobHandle {
public:
    JobHandle() = default;
    bool done() const;

private:
    friend class JobSystem;
    struct State;
    std::shared_ptr<State> state_;
};

class JobSystem {
public:
    // 0 threads: one less than the number of hardware threads, at least 1.
    explicit JobSystem(unsigned threads = 0);
    ~JobSystem();                       // finishes all submitted jobs first
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    unsigned thread_count() const;

    // Any thread. A job that throws is logged as an error and counts as done.
    JobHandle submit(std::function<void()> job);
    // Any thread, also inside a job: runs other queued jobs while waiting, so nesting cannot deadlock.
    void wait(const JobHandle& job);
    // Gives up after so many seconds. True: the job is done. Not inside a job: it runs no other jobs meanwhile, because
    // one of them could take much longer.
    bool wait_for(const JobHandle& job, double seconds);
    // Calls body(begin, end) for ranges of at most `grain` items covering [0, count). Returns when all are done.
    void parallel_for(std::size_t count, std::size_t grain, const std::function<void(std::size_t, std::size_t)>& body);

    // Any thread: queue work that must run on the main thread (GPU textures, Lua, the registry).
    void run_on_main(std::function<void()> task);
    // Main thread, once per frame: runs the tasks that were queued when the call began.
    void pump_main();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace maze
