#pragma once

#include "games/common/screens/cockpit_menu.h"

#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// The credits in the cockpit's dark view: a page at a time, its words fading in, staying and
/// fading out, as the original's docking bay does before the first menu. A key skips them.
class credits_screen final : public screen {
public:
    struct page {
        std::string title;
        std::vector<std::string> lines;
    };
    credits_screen(cockpit_menu_screen::assets a, std::vector<page> pages, std::uint32_t seed = 1);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    /// Which page is up (the pages are over at `pages().size()`).
    std::size_t current() const { return current_; }

private:
    void show();
    int level() const;

    std::vector<page> pages_;
    std::unique_ptr<cockpit_menu_screen> view_;
    std::size_t current_ = 0;
    int clock_ = 0; ///< updates into the page
};

} // namespace starspeed::games::screens
