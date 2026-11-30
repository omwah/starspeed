#pragma once
#include "games/common/hooks/campaign_view.h"
#include "games/common/screens/cockpit_menu.h"

#include <functional>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::hooks {

/// A line added to a cockpit menu: its words, and what choosing it does.
struct menu_line {
    screens::cockpit_menu_screen::item item;
    std::function<ui::screen_action()> choose;
};

/// The lines of the cockpit menus that are not the game's own: the program's, and any a mod adds.
/// Not settled yet.
class menu_lines {
public:
    virtual ~menu_lines() = default;

    /// The lines below a menu's own, top first; `menu` is the name its screen reports (`main_menu`,
    /// `pause_menu`).
    virtual std::vector<menu_line> below(campaign_view& view, std::string_view menu) = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the lines underneath.
class menu_lines_forward : public menu_lines {
public:
    /// `next` must not be null.
    explicit menu_lines_forward(std::unique_ptr<menu_lines> next) : next_(std::move(next)) {}

    std::vector<menu_line> below(campaign_view& view, std::string_view menu) override {
        return next_->below(view, menu);
    }

protected:
    /// The lines underneath.
    menu_lines& base() const { return *next_; }

private:
    std::unique_ptr<menu_lines> next_;
};

} // namespace starspeed::games::hooks
