#include "maze/core/profiler.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>

namespace maze {
namespace {

using SteadyClock = std::chrono::steady_clock;
constexpr std::size_t kHistory = 240;

double milliseconds(SteadyClock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }

// True between begin_frame and end_frame on the thread that called them. Other threads never see true.
thread_local bool t_recording = false;

}  // namespace

struct Profiler::Impl {
    struct Node {
        const char* name = "";
        int parent = -1;
        std::vector<int> children;
        int calls = 0;
        SteadyClock::duration total{};
    };
    struct Open {
        int node = 0;
        SteadyClock::time_point start;
    };

    bool enabled = true;
    std::uint64_t frames = 0;
    SteadyClock::time_point frame_start;
    std::vector<Node> nodes;  // node 0 is the frame itself
    std::vector<Open> open;
    ProfileFrame last;
    std::deque<float> history;

    void collect(int index, int depth) {
        for (int child : nodes[static_cast<std::size_t>(index)].children) {
            const Node& node = nodes[static_cast<std::size_t>(child)];
            last.entries.push_back({node.name, depth, node.calls, milliseconds(node.total)});
            collect(child, depth + 1);
        }
    }
};

Profiler& Profiler::instance() {
    static Profiler profiler;
    return profiler;
}

Profiler::Profiler() : impl_(new Impl) {}
Profiler::~Profiler() { delete impl_; }

void Profiler::set_enabled(bool enabled) { impl_->enabled = enabled; }
bool Profiler::enabled() const { return impl_->enabled; }

void Profiler::begin_frame() {
    // set_enabled takes effect here, so begin and end of a scope always match.
    t_recording = impl_->enabled;
    if (!t_recording) return;
    impl_->nodes.assign(1, {});
    impl_->open.clear();
    impl_->frame_start = SteadyClock::now();
}

void Profiler::end_frame() {
    if (!t_recording) return;
    t_recording = false;
    Impl& p = *impl_;
    p.last.index = p.frames++;
    p.last.milliseconds = milliseconds(SteadyClock::now() - p.frame_start);
    p.last.entries.clear();
    p.collect(0, 0);
    if (p.history.size() == kHistory) p.history.pop_front();
    p.history.push_back(static_cast<float>(p.last.milliseconds));
}

const ProfileFrame& Profiler::last_frame() const { return impl_->last; }

std::vector<float> Profiler::frame_history() const { return {impl_->history.begin(), impl_->history.end()}; }

double Profiler::average_fps() const {
    double total = 0.0;
    for (float ms : impl_->history)
        total += ms;
    return total > 0.0 ? 1000.0 * static_cast<double>(impl_->history.size()) / total : 0.0;
}

void Profiler::begin_scope(const char* name) {
    if (!t_recording) return;
    Impl& p = *impl_;
    const int parent = p.open.empty() ? 0 : p.open.back().node;
    int index = -1;
    for (int child : p.nodes[static_cast<std::size_t>(parent)].children) {
        if (std::strcmp(p.nodes[static_cast<std::size_t>(child)].name, name) == 0) index = child;
    }
    if (index < 0) {
        index = static_cast<int>(p.nodes.size());
        Impl::Node node;
        node.name = name;
        node.parent = parent;
        p.nodes.push_back(std::move(node));
        p.nodes[static_cast<std::size_t>(parent)].children.push_back(index);
    }
    p.open.push_back({index, SteadyClock::now()});
}

void Profiler::end_scope() {
    if (!t_recording || impl_->open.empty()) return;
    const Impl::Open scope = impl_->open.back();
    impl_->open.pop_back();
    Impl::Node& node = impl_->nodes[static_cast<std::size_t>(scope.node)];
    node.total += SteadyClock::now() - scope.start;
    ++node.calls;
}

}  // namespace maze
