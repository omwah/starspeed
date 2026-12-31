#include "games/wide/pack/window_layout_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/control_skin.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace starspeed::games::pack {

namespace {

using screens::layout_level;
using screens::layout_point;
using screens::layout_rule;

constexpr int far = 4096;                      ///< the farthest a place may be, either way
constexpr std::array<int, 2> place{-far, far}; ///< a place in the pages' space
constexpr std::array<int, 2> size{1, far};     ///< a width or a height
constexpr std::array<int, 2> colour{0, 255};   ///< a palette entry
constexpr std::array<int, 2> level{0, 63};     ///< a VGA level
/// The range of a colour that is drawn in: an entry, or red, green and blue, or a name.
constexpr std::array<int, 2> drawn_colour{0, 1 << 24};
/// The same of one that may be -1, for what is not drawn.
constexpr std::array<int, 2> colour_or_none{-1, 1 << 24};

/// A value of a part of the record, and the range of its numbers.
struct field {
    std::string_view key;
    std::variant<int*, layout_point*, layout_rule*, layout_level*, std::array<int, 3>*,
                 std::span<layout_point>, std::span<int>, std::span<layout_level>>
        to;
    std::array<int, 2> range = place;
};

/// Reads a list of `count` whole numbers in `range`.
bool numbers(sequence::json_reader& read, const nlohmann::json& value, std::size_t count,
             std::array<int, 2> range, std::string_view key, std::string_view where,
             std::vector<int>& out) {
    if (!value.is_array() || value.size() != count)
        return read.fail(where, core::tr("window_layout_json.must_list_whole_numbers",
                                         {std::string(key), std::to_string(count)}));
    for (const auto& n : value) {
        if (!sequence::whole_between(n, range[0], range[1]))
            return read.fail(where, core::tr("window_layout_json.must_hold_whole_numbers_from",
                                             {std::string(key), std::to_string(range[0]),
                                              std::to_string(range[1])}));
        out.push_back(n.get<int>());
    }
    return true;
}

/// Reads `value`, at `key` of the part `where`, into what `f` names.
bool read_value(sequence::json_reader& read, const nlohmann::json& value, const field& f,
                const std::string& key, std::string_view where) {
    std::vector<int> got;
    const auto list_of = [&](std::size_t count, std::size_t each, std::string_view what) {
        if (!value.is_array() || value.size() != count)
            return read.fail(where, core::tr("window_layout_json.must_list",
                                             {key, std::to_string(count), std::string(what)}));
        for (const auto& item : value)
            if (!numbers(read, item, each, f.range, key, where, got))
                return false;
        return true;
    };
    if (auto* const* n = std::get_if<int*>(&f.to)) {
        if (f.range == drawn_colour || f.range == colour_or_none) {
            std::string why;
            const auto read_as =
                sequence::colour_of(value, key, f.range[0], read.colour_names(), why);
            if (!read_as)
                return read.fail(where, why);
            **n = *read_as;
            return true;
        }
        if (!sequence::whole_between(value, f.range[0], f.range[1]))
            return read.fail(
                where, core::tr("window_layout_json.must_whole_number_from",
                                {key, std::to_string(f.range[0]), std::to_string(f.range[1])}));
        **n = value.get<int>();
    } else if (auto* const* p = std::get_if<layout_point*>(&f.to)) {
        if (!numbers(read, value, 2, f.range, key, where, got))
            return false;
        **p = {got[0], got[1]};
    } else if (auto* const* r = std::get_if<layout_rule*>(&f.to)) {
        if (!numbers(read, value, 3, f.range, key, where, got))
            return false;
        **r = {got[0], got[1], got[2]};
    } else if (auto* const* l = std::get_if<layout_level*>(&f.to)) {
        if (!numbers(read, value, 3, f.range, key, where, got))
            return false;
        **l = {got[0], got[1], got[2]};
    } else if (auto* const* a = std::get_if<std::array<int, 3>*>(&f.to)) {
        if (!numbers(read, value, 3, f.range, key, where, got))
            return false;
        **a = {got[0], got[1], got[2]};
    } else if (const auto* places = std::get_if<std::span<layout_point>>(&f.to)) {
        if (!list_of(places->size(), 2, "places"))
            return false;
        for (std::size_t i = 0; i < places->size(); ++i)
            (*places)[i] = {got[2 * i], got[2 * i + 1]};
    } else if (const auto* ints = std::get_if<std::span<int>>(&f.to)) {
        if (!numbers(read, value, ints->size(), f.range, key, where, got))
            return false;
        std::ranges::copy(got, ints->begin());
    } else if (const auto* levels = std::get_if<std::span<layout_level>>(&f.to)) {
        if (!list_of(levels->size(), 3, "colours"))
            return false;
        for (std::size_t i = 0; i < levels->size(); ++i)
            (*levels)[i] = {got[3 * i], got[3 * i + 1], got[3 * i + 2]};
    }
    return true;
}

/// Reads the part `name` of `in` (if it is there) into `fields`.
bool read_part(sequence::json_reader& read, const nlohmann::json& in, std::string_view name,
               const std::vector<field>& fields) {
    const auto at = in.find(name);
    if (at == in.end())
        return true;
    const std::string where(name);
    if (!at->is_object())
        return read.fail(where, core::tr("window_layout_json.must_object"));
    for (const auto& [key, value] : at->items()) {
        const field* known = nullptr;
        for (const auto& f : fields)
            if (f.key == key)
                known = &f;
        if (!known)
            return read.fail(where, core::tr("window_layout_json.there_nothing_called", {key}));
        if (!read_value(read, value, *known, key, where))
            return false;
    }
    return true;
}

std::vector<field> menu_fields(screens::menu_layout& m) {
    return {{"text_x", &m.text_x},
            {"text_w", &m.text_w, size},
            {"title_y", &m.title_y},
            {"rule_y", &m.rule_y},
            {"rule_centre", &m.rule_centre},
            {"rule_letter", &m.rule_letter, {0, 64}},
            {"rule_extra", &m.rule_extra, {-64, 64}},
            {"first_y", &m.first_y},
            {"line_step", &m.line_step, {1, 256}},
            {"lines_a_page", &m.lines_a_page, {1, 64}},
            {"raised", &m.raised, {-256, 256}},
            {"capture_line", &m.capture_line, {-64, 64}},
            {"capture_escape_line", &m.capture_escape_line, {-64, 64}},
            {"line_room", &m.line_room, {8, 512}},
            {"green", &m.green, drawn_colour},
            {"white", &m.white, drawn_colour},
            {"faint", &m.faint, level},
            {"faint_from", &m.faint_from, colour}};
}

std::vector<field> dialog_fields(screens::dialog_layout& d) {
    return {{"title_y", &d.title_y},
            {"title_w", &d.title_w, size},
            {"prompt", &d.prompt},
            {"typed_x", &d.typed_x},
            {"list", &d.list},
            {"rows", &d.rows, {1, 64}},
            {"columns", &d.columns, {1, 64}},
            {"column_step", &d.column_step, size},
            {"row_step", &d.row_step, size},
            {"error", &d.error},
            {"longest_name", &d.longest_name, {1, 255}},
            {"case_names", &d.case_names, {0, 1}},
            {"fill", &d.fill, drawn_colour},
            {"green", &d.green, drawn_colour},
            {"white", &d.white, drawn_colour},
            {"red", &d.red, drawn_colour}};
}

std::vector<field> status_fields(screens::status_layout& s) {
    return {{"fill", &s.fill, drawn_colour},
            {"shadow", &s.shadow, drawn_colour},
            {"fore", &s.fore, drawn_colour},
            {"shadow_offset", &s.shadow_offset, {-64, 64}},
            {"planet", &s.planet},
            {"planet_radius", &s.planet_radius, {1, 2048}},
            {"empty_offset", &s.empty_offset, {-64, 64}},
            {"planet_light", &s.planet_light, {0, 0xFFFF}},
            {"planet_colour", &s.planet_colour, {0, 224}},
            {"ramp_from", &s.ramp_from, colour},
            {"ramp_to", &s.ramp_to, colour},
            {"empty_words", std::span<layout_point>(s.empty_words)},
            {"colonies_words", &s.colonies_words},
            {"icons", std::span<layout_point>(s.icons)},
            {"found_words", std::span<layout_point>(s.found_words)},
            {"icon_step", &s.icon_step, {-64, 64}},
            {"icons_most", &s.icons_most, {1, 64}},
            {"treaties", &s.treaties},
            {"treaties_rule", &s.treaties_rule},
            {"treaties_x", &s.treaties_x},
            {"treaties_w", &s.treaties_w, size},
            {"eliminated", &s.eliminated},
            {"eliminated_rule", &s.eliminated_rule},
            {"eliminated_x", &s.eliminated_x},
            {"eliminated_w", &s.eliminated_w, size},
            {"names_y", &s.names_y},
            {"names_step", &s.names_step, {1, 256}},
            {"second_column_x", &s.second_column_x},
            {"column_w", &s.column_w, size},
            {"column_rows", &s.column_rows, {1, 64}},
            {"time", &s.time},
            {"time_rule", &s.time_rule},
            {"months", &s.months},
            {"months_long_x", &s.months_long_x},
            {"cargo", &s.cargo},
            {"cargo_rule", &s.cargo_rule},
            {"pods", &s.pods},
            {"carried", &s.carried},
            {"carried_step", &s.carried_step, {1, 256}},
            {"rating", &s.rating},
            {"rating_value", &s.rating_value},
            {"congratulation_y", std::span<int>(s.congratulation_y)}};
}

std::vector<field> page_fields(screens::page_layout& p) {
    return {{"view_x", &p.view_x},
            {"title_y", &p.title_y},
            {"rule_y", &p.rule_y},
            {"first_y", &p.first_y},
            {"rule_extra", &p.rule_extra, {-64, 64}},
            {"cell_width", &p.cell_width, {1, 64}},
            {"row_height", &p.row_height, {1, 256}},
            {"columns", &p.columns, {1, 512}},
            {"rows", &p.rows, {2, 256}},
            {"arrow_gap", &p.arrow_gap, {-256, 256}},
            {"arrow_reach", &p.arrow_reach, {0, 64}},
            {"green", &p.green, drawn_colour},
            {"white", &p.white, drawn_colour},
            {"shades", std::span<layout_level>(p.shades), level},
            {"shades_from", &p.shades_from, colour}};
}

std::vector<field> prompt_fields(ui::prompt_layout& q) {
    return {{"margin", &q.margin, {0, 256}},
            {"side", &q.side, {0, 256}},
            {"window", std::span<int>(q.window), {0, far}},
            {"line_step", &q.line_step, {0, far}},
            {"fill", &q.fill, colour_or_none},
            {"frame", &q.frame, colour_or_none},
            {"text", &q.text, drawn_colour},
            {"text_below", &q.text_below, drawn_colour}};
}

/// Reads `lines` of `menu_controls` (`in`): where the lines stand under the title.
bool read_menu_lines(sequence::json_reader& read, const nlohmann::json& in,
                     screens::lines_place& out, const std::string& where) {
    std::string name = "top";
    if (!read.words(in, "lines", name, where))
        return false;
    if (name != "top" && name != "middle")
        return read.fail(where, core::tr("window_layout_json.lines_top_or_middle", {name}));
    out = name == "middle" ? screens::lines_place::middle : screens::lines_place::top;
    return true;
}

/// Reads `menu_controls`: a scheme by name or the pack's own, and single colours over it.
bool read_menu_controls(sequence::json_reader& read, const nlohmann::json& in,
                        screens::menu_controls_layout& out) {
    const auto at = in.find("menu_controls");
    if (at == in.end())
        return true;
    const std::string where = "menu_controls";
    if (!read.keys(*at, {"scheme", "colours", "theme", "toggles", "lines"}, where) ||
        !read.words(*at, "scheme", out.scheme, where))
        return false;
    if (ui::scheme_index(out.scheme) < 0)
        return read.fail(where, ui::no_such_scheme(out.scheme));
    if (at->contains("toggles")) {
        std::string name;
        if (!read.words(*at, "toggles", name, where))
            return false;
        const auto style = ui::toggle_style_of(name);
        if (!style)
            return read.fail(
                where, core::tr("window_layout_json.toggles", {ui::no_such_toggle_style(name)}));
        out.toggles = *style;
    }
    if (!read_menu_lines(read, *at, out.lines, where))
        return false;
    if (const auto own = at->find("colours"); own != at->end()) {
        const auto inside = where + ".colours";
        if (at->contains("scheme"))
            return read.fail(where,
                             core::tr("window_layout_json.scheme_colours_cannot_both_given"));
        std::string all;
        for (const auto& c : ui::scheme_colour_names)
            all += (all.empty() ? "" : ", ") + std::string(c.name);
        if (!own->is_object())
            return read.fail(inside,
                             core::tr("window_layout_json.must_object_colours_each_red", {all}));
        auto& colours = out.colours.emplace();
        for (const auto& c : ui::scheme_colour_names) {
            std::vector<int> got;
            if (!own->contains(c.name))
                return read.fail(inside,
                                 core::tr("window_layout_json.missing_scheme_has_all_colours",
                                          {std::string(c.name), all}));
            const auto& given = own->at(std::string(c.name));
            if (given.is_string()) {
                int named = 0;
                if (!read.colour(*own, c.name, named, inside))
                    return false;
                colours.*c.colour = ui::rgb_of_own(named);
                continue;
            }
            if (!given.is_array() || given.size() != 3 ||
                !std::ranges::all_of(given, [](const nlohmann::json& n) {
                    return sequence::whole_between(n, colour[0], colour[1]);
                }))
                return read.fail(inside,
                                 core::tr("window_layout_json.must_colour_written_red_green",
                                          {std::string(c.name)}));
            if (!numbers(read, given, 3, colour, c.name, inside, got))
                return false;
            colours.*c.colour = {static_cast<std::uint8_t>(got[0]),
                                 static_cast<std::uint8_t>(got[1]),
                                 static_cast<std::uint8_t>(got[2])};
        }
        for (auto given = own->begin(); given != own->end(); ++given)
            if (std::ranges::find(ui::scheme_colour_names, given.key(),
                                  &ui::scheme_colour_name::name) ==
                std::end(ui::scheme_colour_names))
                return read.fail(inside,
                                 core::tr("window_layout_json.there_no_colour_called_schemes",
                                          {given.key(), all}));
    }
    const auto theme = at->find("theme");
    if (theme == at->end())
        return true;
    const auto inside = where + ".theme";
    if (!theme->is_object())
        return read.fail(inside, core::tr("window_layout_json.must_object_colours_their_names"));
    for (const auto& [name, value] : theme->items()) {
        if (!ui::default_theme().contains(name))
            return read.fail(inside,
                             core::tr("window_layout_json.there_no_colour_called_name", {name}));
        const int least = ui::always_drawn(name) ? 0 : -1;
        if (!read.colour(*theme, name, out.theme[name], inside, least))
            return false;
    }
    return true;
}

} // namespace

std::vector<std::pair<std::string, std::vector<std::string>>> window_pages_keys() {
    screens::window_pages_layout l;
    std::vector<std::pair<std::string, std::vector<std::string>>> out;
    const auto add = [&out](std::string name, const std::vector<field>& fields) {
        std::vector<std::string> keys;
        for (const auto& f : fields)
            keys.emplace_back(f.key);
        out.emplace_back(std::move(name), std::move(keys));
    };
    add("menu", menu_fields(l.menu));
    add("file_dialog", dialog_fields(l.dialog));
    add("status_page", status_fields(l.status));
    add("mod_page", page_fields(l.page));
    add("quit_prompt", prompt_fields(l.prompt));
    return out;
}

core::result<screens::window_pages_layout> read_window_pages_layout(std::string_view text,
                                                                    const std::string& file,
                                                                    const ui::colour_names* names) {
    sequence::json_reader read(file, names);
    const auto in = nlohmann::json::parse(text, nullptr, false);
    if (in.is_discarded())
        return core::fail(core::errc::invalid, core::tr("window_layout_json.not_json",
                                                        {file, core::json_fault_note(text)}));
    screens::window_pages_layout out;
    if (!read.keys(in,
                   {"space", "shape", "window", "backdrop", "full_colour", "clear", "menu",
                    "menu_controls", "file_dialog", "status_page", "mod_page", "quit_prompt"},
                   ""))
        return std::unexpected(read.error());
    if (!read.space(in, out.space, ""))
        return std::unexpected(read.error());
    if (const auto at = in.find("window"); at != in.end()) {
        std::vector<int> got;
        if (!numbers(read, *at, 4, {0, far}, "window", "", got))
            return std::unexpected(read.error());
        out.window = {got[0], got[1], got[2], got[3]};
    }
    if (out.window.w < 1 || out.window.h < 1 || out.window.x + out.window.w > out.space.width ||
        out.window.y + out.window.h > out.space.height) {
        read.fail("",
                  core::tr("window_layout_json.window_must_inside_space_room",
                           {std::to_string(out.space.width), std::to_string(out.space.height)}));
        return std::unexpected(read.error());
    }
    if (!read.words(in, "backdrop", out.backdrop, ""))
        return std::unexpected(read.error());
    if (in.contains("backdrop") && !out.over_cockpit() && !out.backdrop.empty() &&
        !sequence::plain_name(out.backdrop)) {
        read.fail("", core::tr("window_layout_json.backdrop_must_cockpit_plain_name"));
        return std::unexpected(read.error());
    }
    if (!read.words(in, "full_colour", out.full_colour, ""))
        return std::unexpected(read.error());
    if (!out.full_colour.empty() &&
        (out.over_cockpit() || !sequence::plain_name(out.full_colour))) {
        read.fail("", out.over_cockpit()
                          ? core::tr("window_layout_json.full_colour_drawn_over_backdrop")
                          : core::tr("window_layout_json.full_colour_must_plain_name"));
        return std::unexpected(read.error());
    }
    // (One in full colour with nothing under it is the backdrop itself.)
    if (out.backdrop.empty())
        out.backdrop = std::exchange(out.full_colour, {});
    if (out.over_cockpit() && (out.space.width != 320 || out.space.height != 200)) {
        read.fail("", core::tr("window_layout_json.cockpit_320_200_layout_over"));
        return std::unexpected(read.error());
    }
    if (!read.colour(in, "clear", out.clear, ""))
        return std::unexpected(read.error());
    if (!read_part(read, in, "menu", menu_fields(out.menu)) ||
        !read_menu_controls(read, in, out.menu_controls) ||
        !read_part(read, in, "file_dialog", dialog_fields(out.dialog)) ||
        !read_part(read, in, "status_page", status_fields(out.status)) ||
        !read_part(read, in, "mod_page", page_fields(out.page)) ||
        !read_part(read, in, "quit_prompt", prompt_fields(out.prompt)))
        return std::unexpected(read.error());
    // (The question is drawn over other pages too, which may have another space.)
    out.prompt.space = {out.space.width, out.space.height};
    if (const auto asked = in.find("quit_prompt"); asked != in.end() && asked->contains("window")) {
        const auto& w = out.prompt.window;
        if (!out.prompt.has_window() || w[0] + w[2] > out.space.width ||
            w[1] + w[3] > out.space.height) {
            read.fail("quit_prompt", core::tr("window_layout_json.prompt_window_must_inside_space",
                                              {std::to_string(out.space.width),
                                               std::to_string(out.space.height)}));
            return std::unexpected(read.error());
        }
    }
    return out;
}

} // namespace starspeed::games::pack
