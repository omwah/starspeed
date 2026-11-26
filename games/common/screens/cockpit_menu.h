#pragma once

#include "games/common/flight/starfield.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/screens.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// The original's menus: the cockpit with its view dark and a few stars still in it, a title with
/// a line under it and the choices below, centred, the one chosen in white and the others in green.
/// Up and down choose, Return (or a click) takes it, and the pointer chooses what it is over.
class cockpit_menu_screen final : public screen {
public:
    struct item {
        std::string label;
        bool enabled = true;
    };
    struct assets {
        cockpit_panel::assets cockpit;
        content::palette palette;
        content::font font;
        flight::starfield::tables star_tables;
        const combat::ship_systems* ship = nullptr; ///< what the panels' lights show
        int fuel = 500, missiles = 10; ///< what the panels' gauges show
        int choose_effect = 0x1A;       ///< the sound a choice makes
    };
    using chosen = std::function<screen_action(std::size_t index)>;
    cockpit_menu_screen(assets a, std::string title, std::vector<item> items, chosen on_choose,
                        std::uint32_t seed = 1);

    /// The line (from 1) the pointer at (x, y) chooses in a menu of `count` lines, 0 for none.
    static int line_at(int x, int y, int count);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    bool captures_mouse() const override { return true; }
    std::size_t selected() const { return selected_; }
    /// Shows other words (a page of the credits, say) in place of the title and choices.
    void set_page(std::string title, std::vector<item> items) {
        title_ = std::move(title);
        items_ = std::move(items);
        plain_ = true;
    }
    /// The brightness (0..63, the DAC's six bits) of the green the words are in: they fade in
    /// and out by it. Negative: the colour is the palette's own.
    void set_green_level(int level) { green_level_ = level; }
    /// The bay's doors over the view, as they are `tick` ticks after they appear (null: none).
    void set_doors(std::shared_ptr<const content::image> doors, int tick) {
        doors_ = std::move(doors);
        door_tick_ = tick;
    }
    /// What Escape does (nothing by default: the original's menus have no way back).
    void set_back(screen_action action) { back_ = std::move(action); has_back_ = true; }

private:
    assets assets_;
    std::string title_;
    std::vector<item> items_;
    chosen on_choose_;
    std::unique_ptr<cockpit_panel> panel_;
    flight::starfield stars_;
    std::size_t selected_ = 0;
    screen_action back_;
    bool has_back_ = false;
    bool plain_ = false;     ///< a page of words: every line is green and nothing is chosen
    int green_level_ = -1;
    std::shared_ptr<const content::image> doors_;
    int door_tick_ = 0;
};

} // namespace starspeed::games::screens
