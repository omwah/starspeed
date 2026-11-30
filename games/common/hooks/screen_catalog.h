#pragma once
#include "games/common/hooks/host_view.h"
#include "games/common/ui/screen.h"

#include <entt/entt.hpp>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::hooks {

/// What a screen is asked for with: numbers (`species`, `level`, `cluster`, `kind`) and words
/// (`table`) by name, and a system of the loaded world. What a screen does not use is ignored; what
/// is left out has its usual value.
struct screen_args {
    std::map<std::string, int, std::less<>> numbers;
    std::map<std::string, std::string, std::less<>> texts;
    entt::entity system = entt::null;

    int number(std::string_view name, int otherwise) const {
        const auto at = numbers.find(name);
        return at == numbers.end() ? otherwise : at->second;
    }
};

/// The game's screens by the names they report (`ui::screen::name`). A screen made by name does
/// what it does when the game opens it, and starts no expedition: those of an expedition work on
/// whatever the world holds. Making one may change the game (a talk begins as it is made, a trade
/// page tells the ship the species' values, a practice fight takes a new ship) and draws from the
/// random stream, so a caller picks what is fit to open where it is. Not settled yet.
class screen_catalog {
public:
    virtual ~screen_catalog() = default;

    /// The screen of that name, or null: a name this catalogue does not have, arguments it cannot
    /// serve, or a copy of the game that lacks what the screen is made from.
    virtual std::unique_ptr<ui::screen> make(host_view& host, std::string_view name,
                                             const screen_args& args) = 0;
    /// The names this catalogue makes.
    virtual std::vector<std::string> names() const = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the catalogue underneath.
class screen_catalog_forward : public screen_catalog {
public:
    /// `next` must not be null.
    explicit screen_catalog_forward(std::unique_ptr<screen_catalog> next)
        : next_(std::move(next)) {}

    std::unique_ptr<ui::screen> make(host_view& host, std::string_view name,
                                     const screen_args& args) override {
        return next_->make(host, name, args);
    }
    std::vector<std::string> names() const override { return next_->names(); }

protected:
    /// The catalogue underneath.
    screen_catalog& base() const { return *next_; }

private:
    std::unique_ptr<screen_catalog> next_;
};

} // namespace starspeed::games::hooks
