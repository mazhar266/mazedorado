#include "maze/core/jobs.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "maze/core/log.hpp"

namespace maze {

struct JobHandle::State {
    std::function<void()> job;
    std::atomic<bool> done{false};
};

bool JobHandle::done() const { return !state_ || state_->done.load(std::memory_order_acquire); }

namespace {

void run_logged(const std::function<void()>& work, const char* what) {
    try {
        work();
    } catch (const std::exception& e) { log::error("{} failed: {}", what, e.what()); } catch (...) {
        log::error("{} failed with an unknown exception", what);
    }
}

}  // namespace

struct JobSystem::Impl {
    using StatePtr = std::shared_ptr<JobHandle::State>;

    std::mutex mutex;
    std::condition_variable wake;  // a job was queued, a job is done, or stop
    std::deque<StatePtr> queue;
    bool stop = false;
    std::vector<std::thread> threads;

    std::mutex main_mutex;
    std::vector<std::function<void()>> main_tasks;

    void run(const StatePtr& state) {
        run_logged(state->job, "job");
        state->job = nullptr;  // free what the job captured before anyone sees it as done
        {
            // Under the lock, so a waiter cannot miss the change between its check and its sleep.
            std::lock_guard lock(mutex);
            state->done.store(true, std::memory_order_release);
        }
        wake.notify_all();
    }

    // The queue is not empty. Called with the lock held.
    void run_next(std::unique_lock<std::mutex>& lock) {
        StatePtr state = std::move(queue.front());
        queue.pop_front();
        lock.unlock();
        run(state);
        state.reset();
        lock.lock();
    }

    // Runs queued jobs until `finished` is true. Called with the lock held.
    template <class F> void work_until(std::unique_lock<std::mutex>& lock, F finished) {
        while (!finished()) {
            if (queue.empty())
                wake.wait(lock);
            else
                run_next(lock);
        }
    }

    void worker() {
        std::unique_lock lock(mutex);
        work_until(lock, [this] { return stop && queue.empty(); });
    }
};

JobSystem::JobSystem(unsigned threads) : impl_(std::make_unique<Impl>()) {
    if (threads == 0) {
        const unsigned hardware = std::thread::hardware_concurrency();
        threads = hardware > 1 ? hardware - 1 : 1;
    }
    impl_->threads.reserve(threads);
    for (unsigned i = 0; i < threads; ++i)
        impl_->threads.emplace_back([impl = impl_.get()] { impl->worker(); });
}

JobSystem::~JobSystem() {
    {
        std::lock_guard lock(impl_->mutex);
        impl_->stop = true;
    }
    impl_->wake.notify_all();
    for (std::thread& t : impl_->threads)
        t.join();
}

unsigned JobSystem::thread_count() const { return static_cast<unsigned>(impl_->threads.size()); }

JobHandle JobSystem::submit(std::function<void()> job) {
    JobHandle handle;
    handle.state_ = std::make_shared<JobHandle::State>();
    handle.state_->job = std::move(job);
    {
        std::lock_guard lock(impl_->mutex);
        impl_->queue.push_back(handle.state_);
    }
    // One condition variable serves workers and waiters, so all must look.
    impl_->wake.notify_all();
    return handle;
}

void JobSystem::wait(const JobHandle& job) {
    if (job.done()) return;
    std::unique_lock lock(impl_->mutex);
    impl_->work_until(lock, [&job] { return job.done(); });
}

bool JobSystem::wait_for(const JobHandle& job, double seconds) {
    if (job.done()) return true;
    using Clock = std::chrono::steady_clock;
    const Clock::time_point end =
        Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
    std::unique_lock lock(impl_->mutex);
    while (!job.done() && Clock::now() < end) {
        if (impl_->queue.empty())
            impl_->wake.wait_until(lock, end);
        else
            impl_->run_next(lock);
    }
    return job.done();
}

void JobSystem::parallel_for(std::size_t count, std::size_t grain,
                             const std::function<void(std::size_t, std::size_t)>& body) {
    if (count == 0) return;
    grain = std::max<std::size_t>(grain, 1);
    const std::size_t chunks = (count - 1) / grain + 1;

    // The caller works too. It waits for every helper, so references to locals are safe.
    std::atomic<std::size_t> next{0};
    const std::function<void()> take_chunks = [&] {
        for (std::size_t chunk; (chunk = next.fetch_add(1)) < chunks;) {
            const std::size_t begin = chunk * grain;
            run_logged([&] { body(begin, begin + std::min(grain, count - begin)); }, "parallel_for");
        }
    };
    std::vector<JobHandle> helpers(std::min<std::size_t>(chunks - 1, thread_count()));
    for (JobHandle& helper : helpers)
        helper = submit(take_chunks);
    take_chunks();
    for (const JobHandle& helper : helpers)
        wait(helper);
}

void JobSystem::run_on_main(std::function<void()> task) {
    std::lock_guard lock(impl_->main_mutex);
    impl_->main_tasks.push_back(std::move(task));
}

void JobSystem::pump_main() {
    std::vector<std::function<void()>> tasks;
    {
        std::lock_guard lock(impl_->main_mutex);
        tasks.swap(impl_->main_tasks);
    }
    for (const auto& task : tasks)
        run_logged(task, "main thread task");
}

}  // namespace maze
