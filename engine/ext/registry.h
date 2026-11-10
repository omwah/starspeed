#pragma once

#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace starspeed::ext {

/// Thrown for registry misuse: a missing, duplicated or mistyped service.
class registry_error : public std::logic_error {
public:
    using std::logic_error::logic_error;
};

/// Holds the game's overridable behaviours ("services" and the smaller
/// "policies" inside them; both are just interfaces to the registry).
///
/// Every behaviour is an abstract interface `T`. The game provides a default
/// implementation, and any extension can then *decorate* it: it receives the
/// current implementation, and returns a new one that wraps it. A decorator
/// that calls the wrapped implementation adjusts behaviour; one that never
/// does replaces it. Decorators are applied in the order extensions are
/// registered, which is the resolved load order, so later extensions wrap
/// earlier ones.
///
/// Game code never holds a `T&` directly. It holds a `service_ref<T>`, which
/// always resolves to the head of the chain, so decorations made after the
/// reference was taken are still seen.
class registry {
public:
    registry() = default;
    registry(const registry&) = delete;
    registry& operator=(const registry&) = delete;

    /// Installs the default implementation of `T`.
    /// @throws registry_error if `T` already has one.
    template <class T> void provide(std::string_view owner, std::unique_ptr<T> impl) {
        auto& s = slot_for<T>();
        if (s.head)
            throw registry_error(name<T>("already provided: "));
        s.head = std::move(impl);
        s.chain.emplace_back(owner);
    }

    /// Wraps the current implementation of `T`. `wrap` is called once, now,
    /// with ownership of the current head, and returns the new head.
    /// @throws registry_error if `T` has no implementation yet.
    template <class T>
    void decorate(std::string_view owner,
                  std::function<std::unique_ptr<T>(std::unique_ptr<T>)> wrap) {
        auto& s = slot_for<T>();
        if (!s.head)
            throw registry_error(name<T>("cannot decorate, not provided: "));
        auto next = wrap(std::move(s.head));
        if (!next)
            throw registry_error(name<T>("decorator returned null: "));
        s.head = std::move(next);
        s.chain.emplace_back(owner);
    }

    /// True if `T` has an implementation.
    template <class T> bool has() const {
        auto it = slots_.find(std::type_index(typeid(T)));
        return it != slots_.end() && static_cast<const slot<T>&>(*it->second).head != nullptr;
    }

    /// The owners that shaped `T`, base first (for diagnostics and tests).
    template <class T> const std::vector<std::string>& chain() const {
        return find_slot<T>().chain;
    }

private:
    template <class T> friend class service_ref;

    struct slot_base {
        virtual ~slot_base() = default;
    };
    template <class T> struct slot : slot_base {
        std::unique_ptr<T> head;
        std::vector<std::string> chain;
    };

    template <class T> static std::string name(const char* what) {
        return std::string(what) + typeid(T).name();
    }

    template <class T> slot<T>& slot_for() {
        auto& p = slots_[std::type_index(typeid(T))];
        if (!p)
            p = std::make_unique<slot<T>>();
        return static_cast<slot<T>&>(*p);
    }

    template <class T> const slot<T>& find_slot() const {
        auto it = slots_.find(std::type_index(typeid(T)));
        if (it == slots_.end())
            throw registry_error(name<T>("not provided: "));
        return static_cast<const slot<T>&>(*it->second);
    }

    std::unordered_map<std::type_index, std::unique_ptr<slot_base>> slots_;
};

/// A handle to a behaviour that always resolves to the current head of its
/// decorator chain. Cheap to copy; valid as long as the registry lives.
template <class T> class service_ref {
public:
    /// @throws registry_error if `T` has not been provided.
    explicit service_ref(registry& r) : slot_(&r.slot_for<T>()) {
        if (!slot_->head)
            throw registry_error(registry::name<T>("not provided: "));
    }

    T& operator*() const { return *slot_->head; }
    T* operator->() const { return slot_->head.get(); }

private:
    registry::slot<T>* slot_;
};

} // namespace starspeed::ext
