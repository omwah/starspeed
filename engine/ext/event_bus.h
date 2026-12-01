#pragma once

#include <algorithm>
#include <any>
#include <functional>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace starspeed::ext {

/// Typed, synchronous publish/subscribe for extensions that want to react to
/// the game without replacing anything.
///
/// Events are plain structs, e.g. `struct trade_completed { int units; };`.
/// A *cancellable* event additionally has a `bool cancelled` member; by
/// convention such events are named `before_*`. Subscribers run in order of
/// ascending priority, and subscribers with equal priority run in the order
/// they subscribed (which is the extension load order). Dispatch happens
/// immediately on the caller's thread, so a run stays deterministic.
class event_bus {
public:
    /// Lower numbers run first. Use `normal` unless ordering matters.
    enum priority : int { first = -100, normal = 0, last = 100 };

    /// Identifies a subscription for `unsubscribe`.
    using token = std::size_t;

    template <class Event> token subscribe(std::function<void(Event&)> handler, int prio = normal) {
        auto& list = handlers<Event>();
        const token t = next_token_++;
        // Insert after existing entries of the same or lower priority (stable).
        auto pos = std::upper_bound(list.begin(), list.end(), prio,
                                    [](int p, const entry<Event>& e) { return p < e.prio; });
        list.insert(pos, entry<Event>{t, prio, std::move(handler)});
        return t;
    }

    template <class Event> void unsubscribe(token t) {
        auto& list = handlers<Event>();
        std::erase_if(list, [t](const entry<Event>& e) { return e.id == t; });
    }

    /// Whether anyone is subscribed to `Event`: for an event that costs something to put together.
    template <class Event> bool heard() { return !handlers<Event>().empty(); }

    /// Delivers `event` to every subscriber. If `Event` has a `cancelled`
    /// member, delivery stops as soon as a subscriber sets it.
    /// @return false if the event was cancelled, true otherwise.
    template <class Event> bool publish(Event& event) {
        // Copy so handlers may (un)subscribe while being called.
        const auto list = handlers<Event>();
        for (const auto& e : list) {
            e.fn(event);
            if constexpr (requires { event.cancelled; }) {
                if (event.cancelled)
                    return false;
            }
        }
        return true;
    }

    template <class Event> bool publish(Event&& event) { return publish(event); }

private:
    template <class Event> struct entry {
        token id;
        int prio;
        std::function<void(Event&)> fn;
    };

    template <class Event> std::vector<entry<Event>>& handlers() {
        auto& slot = lists_[std::type_index(typeid(Event))];
        if (!slot.has_value())
            slot = std::vector<entry<Event>>{};
        return *std::any_cast<std::vector<entry<Event>>>(&slot);
    }

    std::unordered_map<std::type_index, std::any> lists_;
    token next_token_ = 1;
};

} // namespace starspeed::ext
