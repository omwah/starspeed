#pragma once
// A page of the interface's controls as a pack describes it: `layouts/controls/<name>.json`, the
// table a script gives `starspeed.controls`, or both, the script's keys over the file's
// (docs/modding/experimental/controls.md). Reading one checks everything that can be known before
// it is shown, so that a page that is read is a page that can be laid out.

#include "core/error.h"
#include "core/layout.h"
#include "games/common/screens/control_skin_json.h"
#include "games/common/sequence/sequence_screen.h"
#include "games/common/ui/controls.h"

#include <cstddef>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// The technical ceilings of a page.
namespace page_ceilings {
inline constexpr int controls = 500, depth = 16, rows = 1000, columns = 12, choices = 100;
inline constexpr std::size_t text_bytes = 2000;
inline constexpr int letters = 200; ///< of a text field
} // namespace page_ceilings

enum class page_part {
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
/// The kind as a file writes it ("text_field").
std::string_view page_part_name(page_part part);

struct page_row {
    std::vector<std::string> cells;
    bool enabled = true;
    std::string why, tip;
};

struct page_control {
    page_part part = page_part::words;
    std::string text;            ///< its words, label or title
    ui::control_options options; ///< (`options.id` is its id)
    bool shown = true;
    int value = 0; ///< a switch: 0 or 1; a slider's value; a choice's or tab's place, from 0
    int low = 0, high = 100, step = 1;
    int count = 0; ///< a grid's columns, a list's lines, a text field's letters
    std::string typed;
    std::vector<std::string> names; ///< what a choice offers, the tabs' titles
    std::vector<std::string> titles; ///< a table's
    std::vector<int> shares;         ///< and how its columns share its width
    std::vector<page_row> rows;
    std::shared_ptr<const content::image> image;
    std::vector<page_control> children; ///< of the tabs: a column for each
};

struct control_page_setup {
    core::layout_space space{640, 360, core::layout_space::pixel_shape::square};
    render::rect area{};
    std::shared_ptr<const content::image> palette;
    std::string scheme; ///< the one asked for (empty: the skin's own, or the default)
    screens::controls_look look;
    page_control root; ///< a column of all of them
};

/// Where the page `name` of a pack has its file.
std::string control_page_path(std::string_view name);
/// Whether `id` can name a page or a control: 1 to 24 lower case letters, digits and '_',
/// starting with a letter.
bool control_id(std::string_view id);
/// `text` in the letters a page has: plain ASCII, each other character a '?'.
std::string page_letters(std::string_view text);

/// Reads that file as JSON.
core::result<nlohmann::json> read_control_page_file(const screens::control_files& files,
                                                    std::string_view name);
/// Reads a page. `what` names it in what is said to be wrong: the file's path, or the script's
/// call.
core::result<control_page_setup> read_control_page(const nlohmann::json& page,
                                                   const std::string& what,
                                                   const screens::control_files& files,
                                                   const sequence::picture_source& pictures);
/// The look of a page read before, in the scheme `scheme`.
core::result<screens::controls_look> read_control_page_look(const nlohmann::json& page,
                                                            const std::string& what,
                                                            const screens::control_files& files,
                                                            const sequence::picture_source& pictures,
                                                            const std::string& scheme);
/// The rows of a list of `columns` columns.
core::result<std::vector<page_row>> read_page_rows(const nlohmann::json& rows, std::size_t columns,
                                                   const std::string& what);
/// What a choice offers.
core::result<std::vector<std::string>> read_page_choices(const nlohmann::json& choices,
                                                         const std::string& what);

} // namespace starspeed::games::supply
