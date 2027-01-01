#pragma once

#include "content/content.h"
#include "core/error.h"
#include "input/input.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::ui {

/// Colours the toolkit draws with (palette indices). The default palette in
/// `ui_palette` puts them at the top of the 256-colour range.
struct theme {
    render::ink text = 250;
    render::ink dim = 247;
    render::ink highlight = 252;
    render::ink highlight_text = 240;
    render::ink frame = 246;
    render::ink background = 241;
    render::ink panel = 242;   ///< the fill of a panel (the default pages)
    render::ink button = 243;  ///< the fill of a button that is not chosen (the default pages)
    render::ink warning = 251; ///< what is wrong and will not do (a journey that cannot be paid)
};

/// The bindings the toolkit's actions use by default: arrows and Enter/Escape on the keyboard,
/// the d-pad and face buttons on a gamepad.
input::bindings default_bindings();

/// `binding_entry::where` of what a room uses.
inline constexpr int used_in_rooms = 16;
/// And of what is used only in a room whose keys play the player's actor ("arrows": "play").
inline constexpr int used_where_keys_play = 256;

/// One of the actions the game asks the player's input for: its name, the codes it has by default
/// and what it does. `where` says which screens use it (1 a fight, 2 the menus and trading, 3
/// both, 4 the chart, 8 the trading page's own reading of the menu keys, 16 a room, 128 the star
/// map in three dimensions, which has its own keys and not the chart's), which is what makes two
/// actions on one code a clash.
struct binding_entry {
    std::string action;
    std::vector<input::input_code> codes;
    std::string what;
    int where;
    /// The action opens a mod's page: it does nothing with Alt held, and may be used in a fight and
    /// on the chart at once (`where` 5).
    bool opens_page = false;
    /// The game has no use for the action: it has no keys, and the Keys page has no line for it.
    bool unused = false;
    /// What the Keys page calls it in this game (empty: `binding_label`).
    std::string label = {};
};
const std::vector<binding_entry>& binding_table();

/// What of a game's fights the Keys page needs to know to offer only the keys that do something.
struct keys_offer {
    bool windows = false;   ///< the cockpit has windows to look out of
    bool cinematic = false; ///< the game has cinematic views (cameras outside the ship)
    bool hold = false;      ///< the fights have an attitude hold
    bool thrust = false;    ///< the fights have thrust to set
    bool thrusters = false; ///< the ship or a craft has thrusters
    bool meetings = false;  ///< fleets are met on a journey in the drive, and hailed by radio
    bool undock = false;    ///< a docking port can hold the ship
    bool board = false;     ///< a docking port can be boarded through
    bool hoist = false;     ///< the cockpit has a hoist to leave the helm by
    bool played_rooms = false; ///< a room has the keys play the player's actor
};
/// The actions of `table` that start with `group` and that a game offers on its Keys page: not the
/// window, hold, assist or thruster keys where it has none of them, and the Ctrl (`flight.ctrl`)
/// only where two actions of `bound` share a code that it tells apart.
std::vector<std::string> keys_page_actions(const std::vector<binding_entry>& table,
                                           const input::bindings& bound, const std::string& group,
                                           const keys_offer& offer);

/// The codes a game means several of its actions to have, with those actions.
using meant_sharing = std::map<input::input_code, std::vector<std::string>>;

/// The actions of a run: the program's own (`binding_table`) and, after them, those registered
/// since.
class action_registry {
public:
    action_registry();
    /// Adds an action registered by `owner` (a module or a mod). A name that is taken is refused,
    /// naming who has it, as are a code that is not "key:", "pad:" or "mouse:" and a name, and a
    /// `where` other than 1 to 4 and `used_in_rooms`.
    core::result<void> add(std::string_view owner, binding_entry entry);
    /// Gives one of the program's own actions the codes it has by default in this run (a game's own
    /// keys, where it differs from the original games'); refused for a name that is not one of them
    /// or the codes of `add`'s kind.
    core::result<void> set_defaults(std::string_view owner, const std::string& action,
                                    std::vector<input::input_code> codes);
    /// The game has no use for one of the program's own actions: it has no keys by default, no key
    /// is told of as shared with it, and the Keys page does not offer it.
    void leave_out(std::string_view action);
    /// What the Keys page calls one of the program's own actions in this game.
    void set_label(std::string_view action, std::string label);
    /// What the Keys page calls the action.
    std::string label_of(const std::string& action) const;
    /// What the game says it means its actions to share.
    void set_shared(meant_sharing shared) { shared_ = std::move(shared); }
    const meant_sharing& shared() const { return shared_; }
    const std::vector<binding_entry>& table() const { return table_; }
    /// The codes every action has until the settings say otherwise.
    input::bindings defaults() const;

private:
    std::vector<binding_entry> table_;
    meant_sharing shared_;
    std::map<std::string, std::string, std::less<>> owners_; ///< of the actions registered, by name
};

/// A short name for an action, for the pages where its keys are chosen (it names what the key does with Shift or
/// Alt held, which moves with it).
std::string binding_label(const std::string& action);
/// A code as a person would say it: "Return", "Left Alt", "Left button", "Pad south".
std::string code_words(const input::input_code& code);
/// The actions used on the same screens as `action` that have one of its codes.
std::vector<std::string> actions_sharing(const input::bindings& b, const std::string& action,
                                         const std::vector<binding_entry>& table = binding_table());
/// Whether `code` always works `action`, whatever keys the player or a game chooses: the left click
/// that chooses (`ui.select`), and the right click and Escape that back out (`ui.back`).
bool always_bound(std::string_view action, std::string_view code);
/// `codes` with `code` in place of those of its kind (keyboard, mouse or gamepad). The mouse's buttons on choosing
/// and backing out, and Escape on backing out, stay whatever is chosen: the menus can always be worked and left.
std::vector<input::input_code> rebound(const std::string& action, const std::vector<input::input_code>& codes,
                                       const input::input_code& code);

/// The codes that two actions used on the same screen share (one line each), for warning about a
/// settings file that binds them so. What the game means them to share (`shared`) is left out.
std::vector<std::string>
binding_conflicts(const input::bindings& b,
                  const std::vector<binding_entry>& table = binding_table(),
                  const meant_sharing& shared = {});

/// The table of actions as Markdown (the body of docs/controls.md).
std::string controls_markdown();

/// Installs the colours an image defines (its palette range) into the renderer's palette.
void install_image_palette(render::renderer& r, const content::image& img);

/// The palette `r` has once `img` (null: none) and then the toolkit's own colours are installed.
content::palette palette_under(const render::renderer& r, const content::image* img);

/// The toolkit's colours for palette entries 240..255 (index 0 is entry 240).
std::array<content::rgb, 16> toolkit_colours();

/// Sets palette entries 240..255 to the toolkit colours (and matches `theme`'s defaults).
void install_ui_palette(render::renderer& r);

/// Breaks `text` into lines no wider than `max_width` pixels in `font`. Lines break at spaces;
/// a word wider than the line is split by character; '\n' forces a break. Colour codes
/// (bytes with the high bit set) take no width.
std::vector<std::string> wrap_text(const render::renderer& r, const content::font& font,
                                   std::string_view text, int max_width);

/// The texts `wrap_text` has broken into lines on this thread, all told. Counted always; nothing
/// drawn reads it. (What a test counts to see that words are not wrapped again at each picture.)
std::uint64_t texts_wrapped();

/// How many letters wrap_text() has measured on this thread, one measured again counted again: the
/// work of wrapping, for a test to bound without a clock.
std::uint64_t letters_measured();

/// A vertical list of choices.
///
/// Actions it reads from the input state: "ui.up", "ui.down", "ui.select", "ui.back".
/// Disabled items are skipped by the cursor and cannot be chosen.
class menu {
public:
    struct item {
        std::string label;
        bool enabled = true;
    };
    enum class result { none, chosen, back };

    void set_items(std::vector<item> items);
    const std::vector<item>& items() const { return items_; }
    int selected() const { return selected_; }
    void select(int index);

    /// Processes this tick's input. After `result::chosen`, `selected()` is the choice.
    result handle(const input::input_state& in);

    /// Draws the items from (x, y), one per `line_height`, within `width`. The chosen item's bar
    /// is `bar_height` rows high (0: `line_height`), from `bar_top` rows below the item's top,
    /// two columns left of its words. Of the items only those from `first` are drawn, `rows` of
    /// them (0: all). `centred`: the words of each stand in the middle of the bar's width (words
    /// wider than it still start at `x`).
    void draw(render::renderer& r, const render::view& v, const content::font& font, const theme& t,
              int x, int y, int width, int line_height, int bar_top = -1, int bar_height = 0,
              int first = 0, int rows = 0, bool centred = false) const;

private:
    void move(int direction);
    std::vector<item> items_;
    int selected_ = 0;
};

/// Draws a one-pixel frame.
void draw_frame(render::renderer& r, const render::view& v, const render::rect& area,
                render::ink color);

} // namespace starspeed::games::ui
