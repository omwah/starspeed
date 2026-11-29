#pragma once
#include "ext/context.h"
#include "games/common/controls/catalog.h"

#include <functional>
#include <memory>
#include <string_view>
#include <utility>

namespace starspeed::games::hooks {

/// What a module is given while it loads: the one way to register anything. What is registered is put to the
/// module's name. Do not keep a reference to it; registering draws no random number.
class mod_host {
public:
    virtual ~mod_host() = default;

    /// The module now loading.
    virtual std::string_view id() const = 0;
    virtual ext::context& context() = 0;

    /// Adds a flight control layer; one of the same name replaces what was there.
    virtual void register_flight_layer(controls::flight_layer_spec layer) = 0;

    /// Installs a behaviour's default.
    template <class T> void provide(std::unique_ptr<T> impl) { context().provide<T>(std::move(impl)); }

    /// Wraps a behaviour in `Forward`, made from the behaviour so far and then `args`.
    template <class Forward, class T, class... Args> void decorate(Args... args) {
        context().decorate<T>([... args = std::move(args)](std::unique_ptr<T> next) mutable -> std::unique_ptr<T> {
            return std::make_unique<Forward>(std::move(next), std::move(args)...);
        });
    }

    template <class Event>
    ext::event_bus::token on(std::function<void(Event&)> handler, int prio = ext::event_bus::normal) {
        return context().on<Event>(std::move(handler), prio);
    }
};

} // namespace starspeed::games::hooks
