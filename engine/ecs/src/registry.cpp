#include "maze/ecs/registry.hpp"

#include <atomic>

namespace maze {

std::size_t detail::next_component_index() {
    static std::atomic<std::size_t> next{0};
    return next++;
}

Registry::Registry() = default;
Registry::~Registry() = default;

Entity Registry::create() {
    std::uint32_t index = 0;
    if (free_.empty()) {
        index = static_cast<std::uint32_t>(generations_.size());
        generations_.push_back(0);
        alive_.push_back(true);
        queued_.push_back(false);
    } else {
        std::pop_heap(free_.begin(), free_.end(), std::greater<>());
        index = free_.back();
        free_.pop_back();
        alive_[index] = true;
    }
    ++size_;
    return {index, generations_[index]};
}

bool Registry::valid(Entity e) const {
    return e.index < generations_.size() && alive_[e.index] && generations_[e.index] == e.generation;
}

std::size_t Registry::size() const { return size_; }

std::vector<Entity> Registry::entities() const {
    std::vector<Entity> result;
    result.reserve(size_);
    for (std::uint32_t i = 0; i < generations_.size(); ++i)
        if (alive_[i]) result.push_back({i, generations_[i]});
    return result;
}

void Registry::destroy(Entity e) {
    if (!valid(e)) return;
    // All handlers first: they may look at the other components.
    for (std::size_t i = 0; i < pools_.size(); ++i)
        if (pools_[i] && pools_[i]->contains(e)) pools_[i]->notify(*this, e);
    for (const auto& pool : pools_)
        if (pool && pool->contains(e)) pool->erase(e);
    ++generations_[e.index];
    alive_[e.index] = false;
    queued_[e.index] = false;
    --size_;
    free_.push_back(e.index);
    std::push_heap(free_.begin(), free_.end(), std::greater<>());
}

void Registry::queue_destroy(Entity e) {
    if (!valid(e) || queued_[e.index]) return;
    queued_[e.index] = true;
    destroy_queue_.push_back(e);
}

bool Registry::destroy_queued(Entity e) const { return valid(e) && queued_[e.index]; }

void Registry::flush_destroyed() {
    // By index: a handler may queue more.
    for (std::size_t i = 0; i < destroy_queue_.size(); ++i)
        destroy(Entity(destroy_queue_[i]));
    destroy_queue_.clear();
}

void Registry::clear() {
    for (Entity e : entities())
        destroy(e);
    destroy_queue_.clear();
}

}  // namespace maze
