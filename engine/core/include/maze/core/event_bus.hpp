#pragma once
// Typed events between engine modules. Main thread only. Handlers run immediately inside emit().
// Subscribing or unsubscribing from inside a handler is allowed; a new handler first sees the next emit.
// Game events in Lua are separate (maze.events).
#include <functional>
#include <memory>
#include <typeindex>
#include <typeinfo>
#include <utility>

namespace maze {

// Ends the subscription when destroyed. May outlive the source it came from.
class Subscription {
public:
    Subscription() = default;
    explicit Subscription(std::function<void()> cancel) : cancel_(std::move(cancel)) {}
    ~Subscription() { reset(); }
    Subscription(Subscription&& o) noexcept : cancel_(std::exchange(o.cancel_, nullptr)) {}
    Subscription& operator=(Subscription&& o) noexcept {
        if (this != &o) {
            reset();
            cancel_ = std::exchange(o.cancel_, nullptr);
        }
        return *this;
    }
    void reset() {
        if (auto cancel = std::exchange(cancel_, nullptr)) cancel();
    }

private:
    std::function<void()> cancel_;
};

class EventBus {
public:
    EventBus();
    ~EventBus();
    EventBus(const EventBus&) = delete;
    EventBus& operator=(const EventBus&) = delete;

    template <class E> [[nodiscard]] Subscription subscribe(std::function<void(const E&)> handler) {
        return subscribe_raw(typeid(E), [h = std::move(handler)](const void* e) { h(*static_cast<const E*>(e)); });
    }
    template <class E> void emit(const E& event) { emit_raw(typeid(E), &event); }

private:
    Subscription subscribe_raw(std::type_index type, std::function<void(const void*)> handler);
    void emit_raw(std::type_index type, const void* event);

    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}  // namespace maze
