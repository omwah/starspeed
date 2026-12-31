#pragma once

#include "games/common/audio/cue_names.h"
#include "games/common/screens/cockpit_menu.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// The credits in the cockpit's dark view: a page at a time, its words fading in, staying and
/// fading out, as the original's docking bay does before the first menu. A key skips them: at once, or, where
/// the bay's doors open before them, as the next page comes up.
class credits_screen final : public screen {
public:
    std::string_view name() const override { return "credits"; }
    struct page {
        std::string title;
        std::vector<std::string> lines;
    };
    /// The doors that open before the first page, and the sounds of it all.
    struct lead_in {
        std::shared_ptr<const content::image> doors;
        std::shared_ptr<const content::image> doors_full; ///< the same in full colour (null: none)
        std::vector<cues::name> start; ///< as the doors appear
        cues::name page = cues::stop;  ///< as each page comes up
        cues::name end = cues::stop;   ///< as the credits are left
    };
    credits_screen(cockpit_menu_screen::assets a, std::vector<page> pages, core::shared_rng chance = {});
    /// Puts the doors before the pages.
    void open_with(lead_in lead);
    /// A key was pressed before the credits began (see `open_with`): they end as their first page comes up.
    void leave_at_next_page() { leaving_ = true; }

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    /// Which page is up (the pages are over at `pages().size()`).
    std::size_t current() const { return current_; }
    /// Whether the doors are still opening.
    bool opening_doors() const { return doors_up_; }

private:
    void show();
    int level() const;
    screen_action leave(screen_context& ctx);

    std::vector<page> pages_;
    std::unique_ptr<cockpit_menu_screen> view_;
    std::size_t current_ = 0;
    int clock_ = 0; ///< updates into the page, or since the doors appeared
    lead_in lead_;
    bool doors_up_ = false;
    bool leaving_ = false;
};

/// The pages of words the original draws in the cockpit's view: `words` is their run of strings and `table`
/// says for each page how many it has and where each is (a word, then ten pointers: 0x16 bytes a page; the
/// first page's first pointer is where the run begins). Each page is its title, a blank where the rule goes,
/// and its lines; pages stop at the first the run does not hold.
std::vector<std::vector<std::string>> word_pages(std::span<const std::uint8_t> words,
                                                 std::span<const std::uint8_t> table);

} // namespace starspeed::games::screens
