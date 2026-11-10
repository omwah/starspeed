#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "ext/event_bus.h"
#include "ext/registry.h"

namespace starspeed::ext {

/// What a mod receives while it is being loaded: the registry to provide or
/// decorate behaviours in, and the event bus to subscribe to. The context
/// remembers which mod is loading, so registrations are attributed to it.
class context {
public:
    context(registry& services, event_bus& events) : services_(&services), events_(&events) {}

    registry& services() { return *services_; }
    event_bus& events() { return *events_; }
    std::string_view current_mod() const { return current_; }

    template <class T>
    void provide(std::unique_ptr<T> impl) {
        services_->provide<T>(current_, std::move(impl));
    }

    template <class T>
    void decorate(std::function<std::unique_ptr<T>(std::unique_ptr<T>)> wrap) {
        services_->decorate<T>(current_, std::move(wrap));
    }

    template <class Event>
    event_bus::token on(std::function<void(Event&)> handler, int prio = event_bus::normal) {
        return events_->subscribe<Event>(std::move(handler), prio);
    }

    /// Runs `fn` with registrations attributed to `mod_id`.
    template <class Fn>
    void as_mod(std::string mod_id, Fn&& fn) {
        std::swap(current_, mod_id);
        try {
            fn(*this);
        } catch (...) {
            std::swap(current_, mod_id);
            throw;
        }
        std::swap(current_, mod_id);
    }

private:
    registry* services_;
    event_bus* events_;
    std::string current_;
};

/// A static (compiled-in) module's entry point. The base games are written
/// as static modules too.
using module_fn = std::function<void(context&)>;

}  // namespace starspeed::ext
