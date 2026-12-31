#pragma once
// A page of a game's menus on display: its pictures and words, and its lines, chosen with the
// keys, a pad or the pointer.

#include "games/common/screens/page_draw.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence_screen.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/controls.h"
#include "games/common/ui/prompt_layout.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::sequence {

/// A line of a page on display: its words, whether it can be chosen, and what choosing it does.
struct live_line {
    ui::menu::item item;
    std::function<ui::screen_action()> choose;
};

/// A page of the menus. Its lines are asked for as the page opens and again whenever something
/// it opened has gone (so that a line that depends on the game, such as loading, is up to date).
class menu_screen final : public ui::screen {
public:
    /// `lines` gives the page's lines; `pictures` its background; `scheme` the colours of its
    /// buttons, where it has them (`menu_page::buttons`).
    menu_screen(menu_page page, std::function<std::vector<live_line>()> lines,
                const picture_source& pictures, ui::page_scheme scheme = {},
                std::optional<content::palette> colours = {});

    std::string_view name() const override { return page_.name; }
    core::layout_space layout() const override { return page_.space; }
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    /// The lines as they are now.
    const std::vector<ui::menu::item>& items() const { return menu_.items(); }
    int selected() const { return menu_.selected(); }
    /// The line under a place of the page (none: no line is there).
    std::optional<int> line_at(int x, int y) const;
    /// The page as its file describes it.
    const menu_page& page() const { return page_; }
    /// Where the question before the game ends goes, and how it looks (the original games', if not
    /// told).
    void set_prompt(ui::prompt_layout prompt) { prompt_ = prompt; }

private:
    void refresh();
    ui::screen_action choose(std::size_t line);
    ui::screen_action back();
    /// Puts the page's colours in entries of its palette, once.
    void place_colours(const render::renderer& r);
    /// The lines as buttons: their colours, found once, and where they are.
    void dress(const render::renderer& r, const content::font& font);
    void lay_out(const render::renderer& r, const content::font& font);
    ui::screen_action update_buttons(ui::screen_context& ctx);

    menu_page page_;
    ui::prompt_layout prompt_;
    std::function<std::vector<live_line>()> make_lines_;
    std::vector<std::function<ui::screen_action()>> does_;
    std::shared_ptr<const content::image> background_;
    std::shared_ptr<const content::image> view_; ///< the page's picture in full colour, if any
    screens::kept_pictures kept_;
    ui::menu_list menu_;
    ui::page_scheme scheme_;
    std::optional<content::palette> colours_; ///< the game's, for a page with no other picture
    ui::control_set set_;
    ui::control_skin skin_;
    std::vector<std::pair<int, content::rgb>> put_; ///< the entries that hold the scheme's colours
    std::optional<ui::colour_places> places_;       ///< and the page's own
    bool dressed_ = false, ticked_ = false;
    bool stale_ = false; ///< something was opened over the page: its lines are asked for again
};

} // namespace starspeed::games::sequence
