#pragma once
// Entities and their components. One sparse set per component type. Main thread only, except that
// JobSystem::parallel_for may read, or write different entities, while nothing is added or removed.
//
// A component is any movable type. References and pointers to a component are valid only until a component of
// the same type is added or removed: get it again after calling code that may create entities (such as Lua).
//
// Function bodies: core puts them in registry.inl, included at the end of this file. Private parts are core's.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "maze/core/event_bus.hpp"
#include "maze/core/result.hpp"
#include "maze/ecs/entity.hpp"

namespace maze {

class Registry;

// All entities that have every one of Ts. Cheap to make; do not store it.
template <class... Ts> class View {
public:
    // Calls fn(Entity, Ts&...) or fn(Ts&...) in unspecified order. While it runs, fn may change components,
    // but must not add or remove components of the types Ts or destroy entities that have them.
    template <class F> void each(F&& fn) const;

    // A copy of the matching entities sorted by index. Use it when the loop body creates or destroys things;
    // check Registry::valid and has for each one.
    std::vector<Entity> entities() const;
    std::size_t count() const;
    Entity first() const;              // lowest index, kNullEntity when there is none

private:
    friend class Registry;
    explicit View(const Registry* registry) : registry_(registry) {}
    const Registry* registry_;
};

class Registry {
public:
    Registry();
    ~Registry();
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    Entity create();                       // takes the lowest free index, so load order is index order
    bool valid(Entity e) const;            // alive; true for entities waiting in queue_destroy
    std::size_t size() const;
    std::vector<Entity> entities() const;  // sorted by index

    // Destroying an entity destroys everything below it too, children before their parent.
    void destroy(Entity e);                // at once; ignored when not valid. Not for use inside a step
    void queue_destroy(Entity e);          // at the next flush_destroyed; used by scripts and systems
    bool destroy_queued(Entity e) const;
    void flush_destroyed();                // called by the runtime at fixed points of a step
    void clear();                          // destroys everything; old handles stay invalid

    // Hierarchy. An entity's Transform is relative to its parent; hierarchy.hpp has the functions for that.
    // Fails, and changes nothing, when an entity is not valid or `parent` is below `child`. kNullEntity: no parent.
    // Only the relation changes, not the Transform.
    Result<void> set_parent(Entity child, Entity parent);
    Entity parent(Entity e) const;  // kNullEntity when there is none
    const std::vector<Entity>& children(Entity e) const;  // sorted by index; valid until the hierarchy changes
    bool has_hierarchy() const { return parented_ > 0; }  // does any entity have a parent?
    std::vector<Entity> hierarchy() const;  // all entities with a parent, each one after its parent

    template <class T> T& add(Entity e, T value = {});  // replaces an existing component without calling on_remove
    template <class T> void remove(Entity e);  // ignored when missing
    template <class T> bool has(Entity e) const;  // false when e is not valid
    template <class T> T& get(Entity e);  // must exist (asserted)
    template <class T> const T& get(Entity e) const;
    template <class T> T* try_get(Entity e);  // nullptr when missing or e is not valid
    template <class T> const T* try_get(Entity e) const;

    template <class... Ts> View<Ts...> view();
    template <class... Ts> View<const Ts...> view() const;

    // Runs just before a T is removed, by remove, destroy or clear; the entity and its other components are
    // still there. Handlers must not create, destroy, add or remove.
    template <class T> [[nodiscard]] Subscription on_remove(std::function<void(Registry&, Entity)> handler);

private:
    template <class... Ts> friend class View;

    struct PoolBase;
    template <class T> struct Pool;

    struct Links {
        Entity parent;
        std::vector<Entity> children;
    };
    void destroy_one(Entity e);
    void unlink(Entity e);
    std::vector<Entity> below(Entity e) const;  // everything below e, each one after its parent

    // The pool of T, or nullptr when no T was ever added and nothing listens to its removal.
    template <class T> Pool<T>* find_pool() const;
    template <class T> Pool<T>& ensure_pool();

    std::vector<std::unique_ptr<PoolBase>> pools_;  // by component type index
    std::vector<std::uint32_t> generations_;  // by entity index; raised when an entity is destroyed
    std::vector<bool> alive_;
    std::vector<bool> queued_;
    std::vector<std::uint32_t> free_;  // min-heap, so the lowest index is reused first
    std::vector<Entity> destroy_queue_;
    std::size_t size_ = 0;
    std::vector<Links> links_;  // by entity index; empty as long as nothing ever had a parent
    std::size_t parented_ = 0;
};

}  // namespace maze

#include "maze/ecs/registry.inl"
