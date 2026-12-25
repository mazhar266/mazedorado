// Function bodies of registry.hpp. Included there; do not include it directly.
#pragma once
#include <algorithm>
#include <cassert>
#include <tuple>
#include <type_traits>
#include <utility>

#include "maze/ecs/registry.hpp"

namespace maze {

namespace detail {
std::size_t next_component_index();

// Small number for each component type, the same in the whole program.
template <class T> std::size_t component_index() {
    static const std::size_t index = next_component_index();
    return index;
}
}  // namespace detail

struct Registry::PoolBase {
    using Handler = std::function<void(Registry&, Entity)>;
    static constexpr std::uint32_t kNone = 0xFFFFFFFFu;

    std::vector<std::uint32_t> sparse;  // entity index -> position in dense, or kNone
    std::vector<Entity> dense;
    std::shared_ptr<std::vector<std::shared_ptr<Handler>>> handlers =
        std::make_shared<std::vector<std::shared_ptr<Handler>>>();

    virtual ~PoolBase() = default;
    virtual void erase(Entity e) = 0;  // the entity must have the component; does not call handlers

    // Only the index is compared: a destroyed entity has no components, so a stored entity is always alive.
    std::uint32_t find(std::uint32_t index) const { return index < sparse.size() ? sparse[index] : kNone; }
    bool contains(Entity e) const {
        const std::uint32_t position = find(e.index);
        return position != kNone && dense[position] == e;
    }
    void notify(Registry& registry, Entity e) const {
        for (std::size_t i = 0; i < handlers->size(); ++i) {
            const std::shared_ptr<Handler> handler = (*handlers)[i];
            (*handler)(registry, e);
        }
    }
};

template <class T> struct Registry::Pool final : Registry::PoolBase {
    std::vector<T> data;  // same order as dense

    T& insert(Entity e, T&& value) {
        if (const std::uint32_t position = find(e.index); position != kNone) {
            data[position] = std::move(value);
            return data[position];
        }
        if (e.index >= sparse.size()) sparse.resize(std::size_t{e.index} + 1, kNone);
        sparse[e.index] = static_cast<std::uint32_t>(dense.size());
        dense.push_back(e);
        data.push_back(std::move(value));
        return data.back();
    }

    void erase(Entity e) override {
        const std::uint32_t position = sparse[e.index];
        const Entity last = dense.back();
        if (last != e) {
            dense[position] = last;
            data[position] = std::move(data.back());
            sparse[last.index] = position;
        }
        dense.pop_back();
        data.pop_back();
        sparse[e.index] = kNone;
    }
};

template <class T> Registry::Pool<T>* Registry::find_pool() const {
    const std::size_t index = detail::component_index<T>();
    return index < pools_.size() ? static_cast<Pool<T>*>(pools_[index].get()) : nullptr;
}

template <class T> Registry::Pool<T>& Registry::ensure_pool() {
    static_assert(std::is_same_v<T, std::remove_cvref_t<T>>, "a component type is not const and not a reference");
    static_assert(!std::is_same_v<T, bool>, "use a struct as component");
    const std::size_t index = detail::component_index<T>();
    if (index >= pools_.size()) pools_.resize(index + 1);
    if (!pools_[index]) pools_[index] = std::make_unique<Pool<T>>();
    return static_cast<Pool<T>&>(*pools_[index]);
}

template <class T> T& Registry::add(Entity e, T value) {
    assert(valid(e));
    return ensure_pool<T>().insert(e, std::move(value));
}

template <class T> void Registry::remove(Entity e) {
    Pool<T>* pool = find_pool<T>();
    if (!pool || !pool->contains(e)) return;
    pool->notify(*this, e);
    pool->erase(e);
}

template <class T> bool Registry::has(Entity e) const {
    const Pool<T>* pool = find_pool<T>();
    return pool && pool->contains(e);
}

template <class T> T& Registry::get(Entity e) {
    T* component = try_get<T>(e);
    assert(component && "the entity does not have this component");
    return *component;
}

template <class T> const T& Registry::get(Entity e) const {
    const T* component = try_get<T>(e);
    assert(component && "the entity does not have this component");
    return *component;
}

template <class T> T* Registry::try_get(Entity e) {
    return const_cast<T*>(std::as_const(*this).template try_get<T>(e));
}

template <class T> const T* Registry::try_get(Entity e) const {
    const Pool<T>* pool = find_pool<T>();
    return pool && pool->contains(e) ? &pool->data[pool->sparse[e.index]] : nullptr;
}

template <class... Ts> View<Ts...> Registry::view() { return View<Ts...>(this); }

template <class... Ts> View<const Ts...> Registry::view() const { return View<const Ts...>(this); }

template <class T> Subscription Registry::on_remove(std::function<void(Registry&, Entity)> handler) {
    PoolBase& pool = ensure_pool<T>();
    auto entry = std::make_shared<PoolBase::Handler>(std::move(handler));
    pool.handlers->push_back(entry);
    return Subscription([weak = std::weak_ptr(pool.handlers), entry = std::move(entry)] {
        if (auto handlers = weak.lock()) std::erase(*handlers, entry);
    });
}

template <class... Ts> template <class F> void View<Ts...>::each(F&& fn) const {
    static_assert(sizeof...(Ts) > 0, "a view needs at least one component type");
    const std::tuple pools(registry_->template find_pool<std::remove_const_t<Ts>>()...);
    std::apply(
        [&fn](auto*... pool) {
            if (!(pool && ...)) return;
            // Walk the smallest pool and look the others up.
            const Registry::PoolBase* smallest = nullptr;
            ((smallest = !smallest || pool->dense.size() < smallest->dense.size() ? pool : smallest), ...);
            for (std::size_t i = 0; i < smallest->dense.size(); ++i) {
                const Entity e = smallest->dense[i];
                if (!((pool->find(e.index) != Registry::PoolBase::kNone) && ...)) continue;
                if constexpr (std::is_invocable_v<F&, Entity, Ts&...>) {
                    fn(e, static_cast<Ts&>(pool->data[pool->sparse[e.index]])...);
                } else {
                    fn(static_cast<Ts&>(pool->data[pool->sparse[e.index]])...);
                }
            }
        },
        pools);
}

template <class... Ts> std::vector<Entity> View<Ts...>::entities() const {
    std::vector<Entity> result;
    each([&result](Entity e, Ts&...) { result.push_back(e); });
    std::sort(result.begin(), result.end(), [](Entity a, Entity b) { return a.index < b.index; });
    return result;
}

template <class... Ts> std::size_t View<Ts...>::count() const {
    std::size_t result = 0;
    each([&result](Entity, Ts&...) { ++result; });
    return result;
}

template <class... Ts> Entity View<Ts...>::first() const {
    Entity result = kNullEntity;
    each([&result](Entity e, Ts&...) {
        if (e.index < result.index) result = e;
    });
    return result;
}

}  // namespace maze
