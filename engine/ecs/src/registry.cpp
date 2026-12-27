#include "maze/ecs/registry.hpp"

#include <atomic>
#include <format>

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
    if (!children(e).empty()) {
        // From the bottom up, so that a handler still finds the parents of its entity.
        const std::vector<Entity> list = below(e);
        for (auto it = list.rbegin(); it != list.rend(); ++it)
            destroy_one(*it);
    }
    destroy_one(e);
}

void Registry::destroy_one(Entity e) {
    // All handlers first: they may look at the other components.
    for (std::size_t i = 0; i < pools_.size(); ++i)
        if (pools_[i] && pools_[i]->contains(e)) pools_[i]->notify(*this, e);
    for (const auto& pool : pools_)
        if (pool && pool->contains(e)) pool->erase(e);
    unlink(e);
    ++generations_[e.index];
    alive_[e.index] = false;
    queued_[e.index] = false;
    --size_;
    free_.push_back(e.index);
    std::push_heap(free_.begin(), free_.end(), std::greater<>());
}

void Registry::queue_destroy(Entity e) {
    if (!valid(e) || queued_[e.index]) return;
    const auto queue = [this](Entity entity) {
        if (queued_[entity.index]) return;
        queued_[entity.index] = true;
        destroy_queue_.push_back(entity);
    };
    queue(e);
    if (children(e).empty()) return;
    for (Entity child : below(e))
        queue(child);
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

// --- Hierarchy ---

Result<void> Registry::set_parent(Entity child, Entity parent) {
    if (!valid(child)) return Error{"the entity does not exist"};
    if (!parent) {
        unlink(child);
        return {};
    }
    if (!valid(parent)) return Error{"the parent does not exist"};
    for (Entity e = parent; e; e = this->parent(e)) {
        if (e != child) continue;
        return Error{parent == child ? "an entity cannot be its own parent"
                                     : "the new parent is below the entity, which would make a circle"};
    }
    unlink(child);
    if (links_.size() < generations_.size()) links_.resize(generations_.size());
    links_[child.index].parent = parent;
    std::vector<Entity>& siblings = links_[parent.index].children;
    siblings.insert(
        std::lower_bound(siblings.begin(), siblings.end(), child, [](Entity a, Entity b) { return a.index < b.index; }),
        child);
    ++parented_;
    return {};
}

void Registry::unlink(Entity e) {
    const Entity from = parent(e);
    if (!from) return;
    std::vector<Entity>& siblings = links_[from.index].children;
    siblings.erase(
        std::lower_bound(siblings.begin(), siblings.end(), e, [](Entity a, Entity b) { return a.index < b.index; }));
    links_[e.index].parent = kNullEntity;
    --parented_;
}

Entity Registry::parent(Entity e) const {
    return e.index < links_.size() && valid(e) ? links_[e.index].parent : kNullEntity;
}

const std::vector<Entity>& Registry::children(Entity e) const {
    static const std::vector<Entity> none;
    return e.index < links_.size() && valid(e) ? links_[e.index].children : none;
}

std::vector<Entity> Registry::below(Entity e) const {
    std::vector<Entity> result = children(e);
    for (std::size_t i = 0; i < result.size(); ++i) {  // `result` grows while it is walked
        const std::vector<Entity>& more = children(result[i]);
        result.insert(result.end(), more.begin(), more.end());
    }
    return result;
}

std::vector<Entity> Registry::hierarchy() const {
    std::vector<Entity> result;
    if (parented_ == 0) return result;
    result.reserve(parented_);
    for (const Links& links : links_)
        if (!links.parent) result.insert(result.end(), links.children.begin(), links.children.end());
    for (std::size_t i = 0; i < result.size(); ++i) {
        const std::vector<Entity>& more = children(result[i]);
        result.insert(result.end(), more.begin(), more.end());
    }
    return result;
}

}  // namespace maze
