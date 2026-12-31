#pragma once

#include "games/common/audio/cue_names.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/screens/window_layout.h"
#include "games/common/ui/control_skin.h"
#include "games/common/ui/controls.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/scroll_bar.h"

#include <bitset>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::screens {

using ui::screen;
using ui::screen_action;
using ui::screen_context;

/// The original's menus: the cockpit with its view dark and a few stars still in it, a title with
/// a line under it and the choices below, centred, the one chosen in white and the others in green.
/// Up and down choose and Return takes the choice; the system's pointer, which the menu leaves
/// free, chooses the line it is over, and a click on a line takes it. A menu of more lines than its
/// page holds has a scroll bar at the right of them: the wheel and a click on its arrows move the
/// lines three at a time, Page Up and Page Down and a click beside its thumb a page.
class cockpit_menu_screen final : public screen {
public:
    std::string_view name() const override { return name_; }
    struct item {
        std::string label;
        bool enabled = true;
        bool dim = false; ///< shown faintly: choosing it does no more than say why
    };
    struct assets {
        cockpit_panel::assets cockpit;
        content::palette palette;
        content::font font;
        flight::starfield::tables star_tables;
        instrument_readings instruments; ///< what the panels show
        window_pages_layout layout;      ///< where everything is (the original's by default)
        std::shared_ptr<const content::image>
            backdrop; ///< the layout's backdrop, when not the cockpit
        std::shared_ptr<const content::image> view; ///< the layout's picture in full colour, if any
        std::bitset<256> drawn_over{}; ///< entries of what is drawn over the view, such as doors
    };
    using chosen = std::function<screen_action(std::size_t index)>;
    cockpit_menu_screen(std::string name, assets a, std::string title, std::vector<item> items, chosen on_choose,
                        core::shared_rng chance = {});

    /// The line (from 1) under the pointer at (x, y) when `count` lines are shown, 0 for none.
    int line_at(int x, int y, int count) const;

    core::layout_space layout() const override { return assets_.layout.space; }
    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    /// The line said below the choices.
    const std::string& note() const { return note_; }
    /// The lines the menu shows now.
    const std::vector<item>& items() const { return items_; }
    /// The font the lines are drawn in.
    const content::font& font() const { return assets_.font; }
    /// The menu's layout.
    const window_pages_layout& page_layout() const { return assets_.layout; }
    bool uses_escape() const override { return has_back_; }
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
    /// The bay's doors over the view, as they are `tick` ticks after they appear (null: none), and
    /// the same in full colour, for a display that draws it.
    void set_doors(std::shared_ptr<const content::image> doors, int tick,
                   std::shared_ptr<const content::image> full = nullptr) {
        doors_ = std::move(doors);
        doors_full_ = std::move(full);
        door_tick_ = tick;
    }
    /// How the menu is left for a game: the sound heard, and whether the stars first rush past the
    /// empty view (they are fast for a while, then slow to a stop).
    struct departure {
        cues::name cue = cues::stop;
        bool star_rush = false;
        const flight::flight_math* math = nullptr;
    };
    void set_departure(departure d) { departure_ = d; }
    /// Does `action`, which starts a game, once the menu has been left.
    screen_action leave_for(screen_action action);
    /// What is done with a screen the menu leaves for (without it, it is put over the menu).
    using arrival = std::function<screen_action(std::unique_ptr<screen>)>;
    /// Leaves for the screen that appears in `sink` (a saved game, taken in a dialog over the menu).
    void leave_for_what_comes(std::shared_ptr<std::unique_ptr<screen>> sink,
                              arrival how = nullptr) {
        sink_ = std::move(sink);
        arrival_ = std::move(how);
    }
    /// Whether the menu is on its way to a game (one chosen, or one just read from a saved game).
    bool leaving() const { return departing_ || (sink_ && *sink_); }
    /// The stars in the view, which the cockpit of a new game goes on with (as they are by then).
    std::shared_ptr<const flight::starfield> stars() const { return stars_; }
    /// The bar beside the lines (there is one only while they are more than a page).
    ui::scroll_bar bar() const;
    /// How wide a line may be in a menu of `count` lines laid out by `layout`: the whole text area,
    /// or, where there is a bar, what is clear of it.
    static int line_width(const window_pages_layout& layout, std::size_t count);
    /// How many lines the view holds: a longer menu shows this many at a time, turning as the
    /// choice moves.
    std::size_t lines_a_page() const {
        return static_cast<std::size_t>(assets_.layout.menu.lines_a_page);
    }
    /// Makes room for a seventh line on a page: the title and the lines stand a little higher.
    void set_seven_lines() {
        page_ = static_cast<std::size_t>(assets_.layout.menu.lines_a_page) + 1;
        raised_ = assets_.layout.menu.raised;
    }
    /// A line said below the choices.
    void set_note(std::string note) { note_ = std::move(note); }
    /// Marks the menu as the pause over a cockpit.
    void set_pause() { pause_ = true; }
    bool is_pause() const { return pause_; }
    /// The pause puts the pointer in the middle of its lines.
    std::optional<std::pair<int, int>> take_pointer_place() override;
    /// Words that may change while the menu is up: asked for in every tick.
    void set_live_items(std::function<std::vector<item>()> items) { live_ = std::move(items); }
    /// What the left and right keys do on the line chosen (`way` -1 or 1).
    void set_adjust(std::function<void(std::size_t index, int way)> adjust) { adjust_ = std::move(adjust); }
    /// Shows `title` and waits for a key or button, which goes to `taken`; Escape gives it up.
    void capture(std::string title, std::function<void(const input::input_code&)> taken) {
        capture_title_ = std::move(title);
        capture_ = std::move(taken);
        capture_fresh_ = true;
    }
    bool capturing() const { return static_cast<bool>(capture_); }
    /// Adds a line the original's menu has not, below its own, which answer the pointer as before.
    void add_line(item line, std::function<screen_action()> on_choose);
    /// The lines as controls (ui/controls.h) on a page that fills the view, in place of the words:
    /// a pack game's new pages, in the layout's colours (`menu_controls`). Everything else of the
    /// menu stays (what a line does, the title, the note, the way back, the taking of a key).
    struct controls_form {
        /// Adds the control of line `i` under `id` (none, or nothing added by it: a button with
        /// the line's words).
        std::function<bool(std::size_t i, ui::control_page& page, const std::string& id,
                           const render::renderer& r, const content::font& font)>
            describe;
        /// The control of line `i` has a new value.
        std::function<void(std::size_t i, int value)> changed;
        bool full_height = false; ///< the lines stand as close as on a full page, however few
        bool stops = false;       ///< Up and Down stop at the ends
    };
    void use_controls(controls_form form) { form_ = std::move(form); }
    /// The controls on display (nothing laid out in a menu of words).
    const ui::control_set& controls() const { return set_; }
    /// What Escape does (nothing by default: the original's menus have no way back).
    void set_back(screen_action action) { back_ = std::move(action); has_back_ = true; }

private:
    std::string name_;
    assets assets_;
    std::string title_;
    std::vector<item> items_;
    chosen on_choose_;
    std::unique_ptr<cockpit_panel> panel_;
    window_places placed_; ///< where the layout's colours are that were given as no entries
    std::shared_ptr<flight::starfield> stars_ = std::make_shared<flight::starfield>();
    std::size_t selected_ = 0;
    screen_action back_;
    bool has_back_ = false;
    bool plain_ = false;     ///< a page of words: every line is green and nothing is chosen
    bool pause_ = false;
    bool pointer_placed_ = false;
    std::size_t page_ =
        static_cast<std::size_t>(assets_.layout.menu.lines_a_page); ///< lines shown at once
    int raised_ = 0;                  ///< how much higher than usual they stand
    std::string note_;
    int green_level_ = -1;
    std::shared_ptr<const content::image> doors_, doors_full_;
    kept_pictures doors_kept_;
    int door_tick_ = 0;
    departure departure_;
    std::function<std::vector<item>()> live_;
    std::function<void(std::size_t, int)> adjust_;
    std::string capture_title_;
    std::function<void(const input::input_code&)> capture_;
    bool capture_fresh_ = false; ///< the tick of the choice that began the capture is not looked at again
    std::size_t first_ = 0;      ///< the first line shown
    /// Turns to the page the choice is on, where it is not shown.
    void follow_choice();
    /// Which page the title counts, from 1: the one the lines shown are on.
    std::size_t page_shown() const;
    /// Moves the lines shown by `by` (up where negative), the choice staying among them.
    void scroll(int by);
    std::vector<std::function<screen_action()>> added_; ///< what the added lines do, which are the last
    std::shared_ptr<std::unique_ptr<screen>> sink_;
    arrival arrival_;
    screen_action after_;    ///< what to do once the stars have stopped
    bool departing_ = false; ///< `after_` waits to be started
    int rush_frame_ = -1;    ///< frames of the rush so far, or -1
    int rush_ticks_ = 0;
    core::shared_rng rng_;

    // (The controls, where the menu has them; see cockpit_menu_controls.cpp.)
    std::optional<controls_form> form_;
    ui::control_set set_;
    ui::control_set waiting_; ///< what says a key is waited for (`set_` keeps its place meanwhile)
    ui::control_skin skin_;
    bool dressed_ = false; ///< the skin's colours are in the palette
    bool ticked_ = false;  ///< the controls have been laid out by a tick
    void dress();
    /// The theme in entries of the palette, with the scheme's colours put where there is room.
    ui::control_theme theme_in_entries();
    /// Where the parts of a page of controls stand in the view, which it fills.
    struct controls_places {
        render::rect title, rule, lines;
        int shown = 1;        ///< the lines shown at once
        int row = 0, gap = 1; ///< how high each is, and what is between them
        int note_y = 0;
    };
    controls_places places(const render::renderer* r) const;
    /// The middle of the first line.
    std::pair<int, int> first_line_place() const;
    void lay_out(const render::renderer& r);
    screen_action update_controls(screen_context& ctx);
    screen_action take(screen_context& ctx, std::size_t line);
};

} // namespace starspeed::games::screens
