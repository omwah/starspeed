#pragma once
// A form: a page of the interface's controls as a script's page function describes it
// (`starspeed.page`, `kind = "form"`; docs/modding/experimental/controls.md), its table read as
// JSON with each function in it as a number. How it looks may be a file's,
// `layouts/controls/<name>.json`, under the table's own keys. Reading one checks everything that
// can be known before it is shown, so that a form that is read is one that can be laid out.

#include "core/error.h"
#include "core/layout.h"
#include "games/common/screens/control_skin_json.h"
#include "games/common/sequence/sequence_screen.h"
#include "games/common/ui/controls.h"

#include <bitset>
#include <cstddef>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// The technical ceilings of a form.
namespace form_ceilings {
inline constexpr int items = 500, depth = 16, rows = 1000, columns = 12, choices = 100, tabs = 12;
inline constexpr std::size_t text_bytes = 2000;
inline constexpr int letters = 200; ///< of a text field
} // namespace form_ceilings

/// The key a function in a form's table is written under: `{"#function": <its number>}` (no key of
/// the script's own reads so, see script/lua_store.h).
inline constexpr const char* form_function = "#function";

enum class form_part {
    words,
    button,
    toggle,
    slider,
    choice,
    text_field,
    picture,
    tabs,
    list, ///< lines to choose among, in columns where it has any (a table)
    column,
    row,
    grid,
    panel
};
/// The kind as a script writes it ("text_field").
std::string_view form_part_name(form_part part);

struct form_row {
    std::vector<std::string> cells;
    int colour = -1;               ///< of its words (-1: the list's)
    std::vector<int> cell_colours; ///< of each cell's (-1, or none: the row's)
    bool enabled = true;
    std::string why, tip;
};

struct form_item {
    form_part part = form_part::words;
    std::string text; ///< its words, label or title
    ui::control_options
        options; ///< (`options.id` is the one it is kept by, its own or made of its words)
    /// A switch: 0 or 1; a slider's value; a choice's or tab's place, from 0; a list's row that is
    /// marked as chosen, from 1 (0: none).
    int value = 0;
    std::string typed;
    bool value_given = false; ///< the script says the value; else the page keeps the player's
    int function = -1;        ///< what to run as it is worked, by its number (-1: nothing)
    int low = 0, high = 100, step = 1;
    int count = 0;                   ///< a grid's columns, a list's lines, a text field's letters
    std::vector<std::string> names;  ///< what a choice offers, the tabs' titles
    std::vector<std::string> titles; ///< a table's
    std::vector<int> shares;         ///< and how its columns share its width
    /// The colours of a table's columns or of the tabs' titles (-1: the item's own).
    std::vector<int> part_colours;
    std::vector<form_row> rows;
    /// A picture's: with a palette, the part of it that is shown; in full colour, all of it, of
    /// which `cut` is shown.
    std::shared_ptr<const content::image> image;
    render::rect cut{};
    std::vector<form_item> children; ///< of the tabs: a column for each
    bool hold = false; ///< of the form itself: Escape opens the Pause menu, and does not leave it
};

/// Where a form is laid out, and in what colours and pictures.
struct form_look {
    core::layout_space space{640, 360, core::layout_space::pixel_shape::square};
    render::rect area{};
    std::shared_ptr<const content::image> palette;
    controls_look look;
    /// The entries of `palette` that hold colours the look was given as none of its entries, which
    /// nothing else on the page may be drawn in, and those of the colours no entry was left for.
    std::bitset<256> placed;
    std::vector<content::rgb> left_out;
    bool own_colours = false; ///< it was given colours that are no entries, wherever they are drawn
};

/// What a form is read from.
struct form_sources {
    control_files files;
    sequence::picture_source pictures;
    /// The palette and the space of a form that names none: those of the game's own pages.
    std::shared_ptr<const content::image> palette;
    core::layout_space space{640, 360, core::layout_space::pixel_shape::square};
    /// The colours the pack gives names to (null: none).
    std::shared_ptr<const ui::colour_names> names;
    /// The display draws a look's colours as they are, and its scheme's: none is put in the
    /// palette.
    bool in_full_colour = false;
};

/// Where the look `name` of a form has its file: `layouts/controls/<name>.json`.
std::string form_look_path(std::string_view name);
/// Whether `id` can name an item: 1 to 24 lower case letters, digits and '_', starting with a
/// letter.
bool form_id(std::string_view id);
/// `text` in the letters a page has: plain ASCII, each other character a '?'.
std::string form_letters(std::string_view text);
/// The same for what stands in one line: a line's end is a space.
std::string one_line(std::string_view text);

/// The look a form's table asks for: the keys of its look, over those of the file its `layout`
/// names. The first is all of them; the second, what to call them where one is wrong.
struct form_look_asked {
    nlohmann::json keys = nlohmann::json::object();
    std::string what = "its look";
};
core::result<form_look_asked> form_look_of(const nlohmann::json& form, const form_sources& from);
/// Reads that look. (Where the look or an item names a picture that cannot be shown, the error is a
/// `picture_fault`; so it is of the items below.) `kept` are the entries the pictures of the page's
/// items are drawn in.
core::result<form_look> read_form_look(const form_look_asked& asked, const form_sources& from,
                                       const std::bitset<256>& kept = {});
/// Reads what is on a form laid out in `space`: a column of all of it. `names` are the colours the
/// pack gives names to (null: any name is taken).
core::result<form_item> read_form_items(const nlohmann::json& form, const core::layout_space& space,
                                        const sequence::picture_source& pictures,
                                        const ui::colour_names* names = nullptr);

} // namespace starspeed::games::screens
