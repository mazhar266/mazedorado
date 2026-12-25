#include "maze/core/event_bus.hpp"

#include <algorithm>
#include <unordered_map>
#include <vector>

namespace maze {

struct EventBus::Impl {
    struct Handler {
        std::function<void(const void*)> call;
        bool active = true;
    };
    struct List {
        std::vector<std::shared_ptr<Handler>> handlers;
        int emitting = 0;  // nesting depth; handlers are only erased when it is 0
        bool has_dead = false;

        void sweep() {
            std::erase_if(handlers, [](const auto& h) { return !h->active; });
            has_dead = false;
        }
    };
    std::unordered_map<std::type_index, List> lists;
};

EventBus::EventBus() : impl_(std::make_shared<Impl>()) {}
EventBus::~EventBus() = default;

Subscription EventBus::subscribe_raw(std::type_index type, std::function<void(const void*)> handler) {
    auto entry = std::make_shared<Impl::Handler>(Impl::Handler{std::move(handler)});
    impl_->lists[type].handlers.push_back(entry);
    return Subscription([weak = std::weak_ptr<Impl>(impl_), type, entry = std::move(entry)] {
        entry->active = false;
        if (auto impl = weak.lock()) {
            Impl::List& list = impl->lists[type];
            list.has_dead = true;
            if (list.emitting == 0) list.sweep();
        }
    });
}

void EventBus::emit_raw(std::type_index type, const void* event) {
    const std::shared_ptr<Impl> impl = impl_;
    auto it = impl->lists.find(type);
    if (it == impl->lists.end()) return;
    Impl::List& list = it->second;  // stays valid: elements of an unordered_map do not move

    struct Guard {
        Impl::List& list;
        explicit Guard(Impl::List& l) : list(l) { ++list.emitting; }
        ~Guard() {
            if (--list.emitting == 0 && list.has_dead) list.sweep();
        }
    } guard(list);

    const std::size_t count = list.handlers.size();
    for (std::size_t i = 0; i < count; ++i) {
        const std::shared_ptr<Impl::Handler> handler = list.handlers[i];
        if (handler->active) handler->call(event);
    }
}

}  // namespace maze
