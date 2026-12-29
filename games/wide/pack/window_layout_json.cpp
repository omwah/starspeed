#include "games/wide/pack/window_layout_json.h"

#include "core/json_fault.h"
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
        return read.fail(where, "'" + std::string(key) + "' must be a list of " +
                                    std::to_string(count) + " whole numbers");
    for (const auto& n : value) {
        if (!sequence::whole_between(n, range[0], range[1]))
            return read.fail(where, "'" + std::string(key) + "' must hold whole numbers from " +
                                        std::to_string(range[0]) + " to " +
                                        std::to_string(range[1]));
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
            return read.fail(where, "'" + key + "' must be a list of " + std::to_string(count) +
                                        " " + std::string(what));
        for (const auto& item : value)
            if (!numbers(read, item, each, f.range, key, where, got))
                return false;
        return true;
    };
    if (auto* const* n = std::get_if<int*>(&f.to)) {
        if (!sequence::whole_between(value, f.range[0], f.range[1]))
            return read.fail(where, "'" + key + "' must be a whole number from " +
                                        std::to_string(f.range[0]) + " to " +
                                        std::to_string(f.range[1]));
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
        return read.fail(where, "must be an object");
    for (const auto& [key, value] : at->items()) {
        const field* known = nullptr;
        for (const auto& f : fields)
            if (f.key == key)
                known = &f;
        if (!known)
            return read.fail(where, "there is nothing called '" + key + "'");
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
            {"green", &m.green, colour},
            {"white", &m.white, colour},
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
            {"fill", &d.fill, colour},
            {"green", &d.green, colour},
            {"white", &d.white, colour},
            {"red", &d.red, colour}};
}

std::vector<field> status_fields(screens::status_layout& s) {
    return {{"fill", &s.fill, colour},
            {"shadow", &s.shadow, colour},
            {"fore", &s.fore, colour},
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
            {"green", &p.green, colour},
            {"white", &p.white, colour},
            {"shades", std::span<layout_level>(p.shades), level},
            {"shades_from", &p.shades_from, colour}};
}

std::vector<field> prompt_fields(ui::prompt_layout& q) {
    return {{"margin", &q.margin, {0, 256}}, {"side", &q.side, {0, 256}}};
}

/// Reads `menu_controls`: a scheme by name or the pack's own, and single colours over it.
bool read_menu_controls(sequence::json_reader& read, const nlohmann::json& in,
                        screens::menu_controls_layout& out) {
    const auto at = in.find("menu_controls");
    if (at == in.end())
        return true;
    const std::string where = "menu_controls";
    if (!read.keys(*at, {"scheme", "colours", "theme", "toggles"}, where) ||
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
            return read.fail(where, "'toggles': " + ui::no_such_toggle_style(name));
        out.toggles = *style;
    }
    if (const auto own = at->find("colours"); own != at->end()) {
        const auto inside = where + ".colours";
        if (at->contains("scheme"))
            return read.fail(where, "'scheme' and 'colours' cannot both be given: name a "
                                    "ready-made scheme, or write one's colours");
        std::string all;
        for (const auto& c : ui::scheme_colour_names)
            all += (all.empty() ? "" : ", ") + std::string(c.name);
        if (!own->is_object())
            return read.fail(inside, "must be an object of the colours " + all +
                                         ", each [red, green, blue] from 0 to 255");
        auto& colours = out.colours.emplace();
        for (const auto& c : ui::scheme_colour_names) {
            std::vector<int> got;
            if (!own->contains(c.name))
                return read.fail(inside, "'" + std::string(c.name) +
                                             "' is missing: a scheme has all the colours " + all +
                                             ", each [red, green, blue] from 0 to 255");
            const auto& given = own->at(std::string(c.name));
            if (!given.is_array() || given.size() != 3 ||
                !std::ranges::all_of(given, [](const nlohmann::json& n) {
                    return sequence::whole_between(n, colour[0], colour[1]);
                }))
                return read.fail(inside, "'" + std::string(c.name) +
                                             "' must be a colour written as [red, green, blue], "
                                             "three whole numbers from 0 to 255, for example "
                                             "[220, 180, 90].");
            if (!numbers(read, given, 3, colour, c.name, inside, got))
                return false;
            colours.*c.colour = {static_cast<std::uint8_t>(got[0]),
                                 static_cast<std::uint8_t>(got[1]),
                                 static_cast<std::uint8_t>(got[2])};
        }
        for (const auto& [key, value] : own->items())
            if (std::ranges::find(ui::scheme_colour_names, key, &ui::scheme_colour_name::name) ==
                std::end(ui::scheme_colour_names))
                return read.fail(inside, "there is no colour called '" + key +
                                             "': a scheme's colours are " + all);
    }
    const auto theme = at->find("theme");
    if (theme == at->end())
        return true;
    const auto inside = where + ".theme";
    if (!theme->is_object())
        return read.fail(inside, "must be an object of colours by their names, for example "
                                 "{\"panel_edge\": -1}");
    for (const auto& [name, value] : theme->items()) {
        if (!ui::default_theme().contains(name))
            return read.fail(inside, "there is no colour called '" + name +
                                         "': a name is one such as \"button\", \"panel_edge\" or "
                                         "\"text\"");
        const int least = ui::always_drawn(name) ? 0 : -1;
        if (!read.number(*theme, name, least, 255, out.theme[name], inside))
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
                                                                    const std::string& file) {
    sequence::json_reader read(file);
    const auto in = nlohmann::json::parse(text, nullptr, false);
    if (in.is_discarded())
        return core::fail(core::errc::invalid,
                          file + ": is not JSON" + core::json_fault_note(text));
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
        read.fail("", "'window' must be inside the space (" + std::to_string(out.space.width) +
                          " by " + std::to_string(out.space.height) + "), with room in it");
        return std::unexpected(read.error());
    }
    if (!read.words(in, "backdrop", out.backdrop, ""))
        return std::unexpected(read.error());
    if (in.contains("backdrop") && !out.over_cockpit() && !out.backdrop.empty() &&
        !sequence::plain_name(out.backdrop)) {
        read.fail("", "'backdrop' must be \"cockpit\", or the plain name of a picture");
        return std::unexpected(read.error());
    }
    if (!read.words(in, "full_colour", out.full_colour, ""))
        return std::unexpected(read.error());
    if (!out.full_colour.empty() &&
        (out.over_cockpit() || !sequence::plain_name(out.full_colour))) {
        read.fail("", out.over_cockpit()
                          ? "'full_colour' is drawn over a backdrop that is a picture, and this "
                            "layout is over the cockpit: name a picture as the backdrop too, for "
                            "example \"backdrop\": \"title\""
                          : "'full_colour' must be the plain name of a picture, for example "
                            "\"title_full\" for pictures/title_full.png");
        return std::unexpected(read.error());
    }
    if (out.over_cockpit() && (out.space.width != 320 || out.space.height != 200)) {
        read.fail("", "the cockpit is 320 by 200: a layout over it has that space");
        return std::unexpected(read.error());
    }
    if (!read.number(in, "clear", colour[0], colour[1], out.clear, ""))
        return std::unexpected(read.error());
    if (!read_part(read, in, "menu", menu_fields(out.menu)) ||
        !read_menu_controls(read, in, out.menu_controls) ||
        !read_part(read, in, "file_dialog", dialog_fields(out.dialog)) ||
        !read_part(read, in, "status_page", status_fields(out.status)) ||
        !read_part(read, in, "mod_page", page_fields(out.page)) ||
        !read_part(read, in, "quit_prompt", prompt_fields(out.prompt)))
        return std::unexpected(read.error());
    return out;
}

} // namespace starspeed::games::pack
