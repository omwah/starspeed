#include "games/common/screens/engine_room_layout.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

namespace {

using nlohmann::json;
using layout = engine_room_layout;

/// How far outside its space a place may be, and the most pictures a sheet may be cut into.
constexpr int lowest = -4096, highest = 8191, most_pictures = 1024, most_frames = 256,
              most_lists = 64, most_places = 256, most_keepsakes = 16;

/// Reads the record's parts, remembering the first thing that is wrong.
class reader {
public:
    reader(const std::string& file, const ui::colour_names* names) : r_(file, names) {}

    sequence::json_reader& base() { return r_; }

    /// Whole numbers from `low` to `high`, `count` of them (any number up to `most` when `count` is
    /// 0), as a list at `key`.
    bool numbers(const json& in, std::string_view key, std::size_t count, int low, int high,
                 std::vector<int>& out, std::string_view where, bool needed = true,
                 std::size_t most = 0) {
        const auto at = in.find(key);
        if (at == in.end())
            return needed
                       ? r_.fail(where, core::tr("engine_room_layout.needed", {std::string(key)}))
                       : true;
        const bool sized = at->is_array() && (count ? at->size() == count : at->size() <= most);
        if (!sized || !std::ranges::all_of(*at, [&](const json& v) {
                return sequence::whole_between(v, low, high);
            }))
            return r_.fail(
                where,
                core::tr("engine_room_layout.must_whole_numbers_from",
                         {std::string(key),
                          (count ? std::to_string(count)
                                 : core::tr("engine_room_layout.most", {std::to_string(most)})),
                          std::to_string(low), std::to_string(high)}));
        out.clear();
        for (const auto& v : *at)
            out.push_back(v.get<int>());
        return true;
    }
    /// A place: `[x, y]`.
    bool point(const json& in, std::string_view key, layout::point& out, std::string_view where,
               bool needed = true) {
        std::vector<int> v;
        if (!numbers(in, key, 2, lowest, highest, v, where, needed))
            return false;
        if (v.size() == 2)
            out = {v[0], v[1]};
        return true;
    }
    /// A box: `[x0, y0, x1, y1]`, the second corner not before the first.
    bool box(const json& in, std::string_view key, layout::box& out, std::string_view where) {
        std::vector<int> v;
        if (!numbers(in, key, 4, lowest, highest, v, where))
            return false;
        if (v[2] < v[0] || v[3] < v[1])
            return r_.fail(where, core::tr("engine_room_layout.must_not_end_before_starts",
                                           {std::string(key)}));
        out = {v[0], v[1], v[2], v[3]};
        return true;
    }
    /// A list at `key` of at most `most` items, each read by `item` with its place named.
    template <typename F>
    bool list(const json& in, std::string_view key, std::size_t most, std::string_view where,
              bool needed, F&& item) {
        const auto at = in.find(key);
        if (at == in.end())
            return needed
                       ? r_.fail(where, core::tr("engine_room_layout.needed", {std::string(key)}))
                       : true;
        if (!at->is_array() || at->size() > most)
            return r_.fail(where, core::tr("engine_room_layout.must_list_most",
                                           {std::string(key), std::to_string(most)}));
        for (std::size_t i = 0; i < at->size(); ++i)
            if (!item((*at)[i], std::string(key) + " " + std::to_string(i)))
                return false;
        return true;
    }
    /// The pictures of a sheet: a list of `[x, y, width, height]`.
    bool cuts(const json& in, std::string_view key, std::vector<layout::cut>& out,
              std::string_view where) {
        return list(in, key, most_pictures, where, true, [&](const json& c, const std::string& at) {
            if (!c.is_array() || c.size() != 4 || !std::ranges::all_of(c, [](const json& v) {
                    return sequence::whole_between(v, 0, highest);
                }))
                return r_.fail(at, core::tr("engine_room_layout.picture_four_whole_numbers_from",
                                            {std::to_string(highest)}));
            out.push_back({c[0].get<int>(), c[1].get<int>(), c[2].get<int>(), c[3].get<int>()});
            return true;
        });
    }

private:
    sequence::json_reader r_;
};

/// Whether `n` is one of the `count` pictures (or -1, none, where `none` is allowed).
bool picture_of(int n, std::size_t count) {
    return n >= 0 && static_cast<std::size_t>(n) < count;
}

core::result<layout> read(const json& in, const std::string& file, bool own_ship,
                          const ui::colour_names* names) {
    reader rd(file, names);
    auto& r = rd.base();
    layout out;
    const auto failed = [&]() -> core::result<layout> { return std::unexpected(r.error()); };
    if (!r.keys(in, {"space",         "shape",         "pictures",       "font",      "clear",
                     "backdrop_at",   "cuts_a",        "cuts_b",         "offset_a",  "offset_b",
                     "lists",         "board",         "flash_pictures", "lights",    "columns",
                     "picks",         "pick_order",    "zones",          "zone_name", "listing",
                     "key_step",      "pointer_start", "rows",           "tip",       "keepsakes",
                     "leave_actions", "spare_count",   "rack",           "refit",     "fans",
                     "hull",          "unpictured"},
                "") ||
        !r.space(in, out.space, ""))
        return failed();
    // The pictures and the font, by name.
    const auto object = [&](std::string_view key,
                            std::initializer_list<std::string_view> known) -> const json* {
        const auto at = in.find(key);
        if (at == in.end()) {
            r.fail("", core::tr("engine_room_layout.needed", {std::string(key)}));
            return nullptr;
        }
        return r.keys(*at, known, key) ? &*at : nullptr;
    };
    const auto* pictures =
        object("pictures", {"backdrop", "full_colour", "sheet_a", "sheet_b", "fans"});
    if (!pictures ||
        !r.words(*pictures, "backdrop", out.pictures.backdrop, "pictures",
                 !pictures->contains("full_colour"), true) ||
        !r.words(*pictures, "sheet_a", out.pictures.sheet_a, "pictures", true, true) ||
        !r.words(*pictures, "sheet_b", out.pictures.sheet_b, "pictures", true, true) ||
        !r.words(*pictures, "fans", out.pictures.fans, "pictures", false, true) ||
        !r.words(*pictures, "full_colour", out.pictures.full_colour, "pictures", false, true))
        return failed();
    // (One in full colour with nothing under it is the backdrop itself.)
    if (out.pictures.backdrop.empty())
        out.pictures.backdrop = std::exchange(out.pictures.full_colour, {});
    const auto* font = object("font", {"name", "index"});
    if (!font || !r.words(*font, "name", out.text_font.name, "font", true, true) ||
        !r.number(*font, "index", 0, 15, out.text_font.index, "font"))
        return failed();
    if (!r.colour(in, "clear", out.clear, "") ||
        !rd.point(in, "backdrop_at", out.backdrop_at, "", false) ||
        !rd.cuts(in, "cuts_a", out.cuts_a, "") || !rd.cuts(in, "cuts_b", out.cuts_b, "") ||
        !rd.point(in, "offset_a", out.offset_a, "", false) ||
        !rd.point(in, "offset_b", out.offset_b, "", false))
        return failed();
    const auto a_count = out.cuts_a.size(), b_count = out.cuts_b.size();
    // The frame lists.
    if (!rd.list(in, "lists", most_lists, "", true, [&](const json& l, const std::string& at) {
            layout::frame_list made;
            std::vector<int> frames;
            if (!r.keys(l, {"still", "start", "frames"}, at) ||
                !r.number(l, "still", 0, most_pictures - 1, made.still, at, true) ||
                !rd.numbers(l, "frames", 0, 0, most_pictures - 1, frames, at, true, most_frames))
                return false;
            if (frames.empty())
                return r.fail(at, core::tr("engine_room_layout.frames_must_have_least_one"));
            if (!r.number(l, "start", 0, static_cast<int>(frames.size()) - 1, made.start, at))
                return false;
            if (!picture_of(made.still, a_count) ||
                !std::ranges::all_of(frames, [&](int f) { return picture_of(f, a_count); }))
                return r.fail(at, core::tr("engine_room_layout.frame_must_one_pictures_cuts"));
            made.frames = std::move(frames);
            out.lists.push_back(std::move(made));
            return true;
        }))
        return failed();
    // The board.
    if (!rd.list(in, "board", most_places, "", true, [&](const json& p, const std::string& at) {
            layout::place made;
            std::string how;
            std::vector<int> lists, broken;
            if (!r.keys(p,
                        {"group", "slot", "at", "ghost", "broken", "style", "checked", "only_one",
                         "flash", "lists", "parts", "picture", "line", "empty", "empty_about",
                         "outline"},
                        at) ||
                !r.number(p, "group", 0, (own_ship ? layout::most_groups : layout::groups) - 1,
                          made.group, at, true))
                return false;
            const int slots =
                own_ship ? layout::most_slots
                         : combat::ship_systems::group_size[static_cast<std::size_t>(made.group)];
            if (!r.number(p, "slot", 0, slots - 1, made.slot, at, true) ||
                !rd.point(p, "at", made.at, at) ||
                !r.number(p, "ghost", -1, most_pictures - 1, made.ghost, at) ||
                !r.words(p, "style", how, at, true) || !r.flag(p, "checked", made.checked, at) ||
                !r.flag(p, "only_one", made.only_one, at) ||
                !r.number(p, "flash", -1, layout::flash_places - 1, made.flash, at) ||
                !rd.numbers(p, "lists", 0, -1, most_lists - 1, lists, at, false, 3) ||
                !rd.numbers(p, "broken", 0, -1, most_pictures - 1, broken, at, false, 3) ||
                !r.number(p, "picture", -1, most_pictures - 1, made.fixed, at) ||
                !r.number(p, "empty", -1, most_pictures - 1, made.empty, at) ||
                !r.words(p, "empty_about", made.empty_about, at, false))
                return false;
            if (made.empty >= 0 && !picture_of(made.empty, b_count))
                return r.fail(at, core::tr("engine_room_layout.empty_must_one_pictures_cuts"));
            if (p.contains("ghost") && made.ghost >= 0 && !picture_of(made.ghost, b_count))
                return r.fail(at, core::tr("engine_room_layout.ghost_must_one_pictures_cuts"));
            if (p.contains("picture") && made.fixed >= 0 && !picture_of(made.fixed, a_count))
                return r.fail(at, core::tr("engine_room_layout.picture_must_one_pictures_cuts"));
            for (std::size_t i = 0; i < broken.size(); ++i) {
                if (broken[i] >= 0 && !picture_of(broken[i], a_count))
                    return r.fail(at, core::tr("engine_room_layout.broken_must_pictures_cuts"));
                made.broken[i] = broken[i];
            }
            if (!p.contains("ghost"))
                made.ghost = -1;
            if (!p.contains("picture"))
                made.fixed = -1;
            if (how == "animated")
                made.how = layout::style::animated;
            else if (how == "kinds")
                made.how = layout::style::kinds;
            else if (how == "fixed")
                made.how = layout::style::fixed;
            else
                return r.fail(at, core::tr("engine_room_layout.style_must_animated_kinds_fixed"));
            for (std::size_t i = 0; i < lists.size(); ++i) {
                if (lists[i] >= static_cast<int>(out.lists.size()))
                    return r.fail(at, core::tr("engine_room_layout.lists_names_list_there_not"));
                made.lists[i] = lists[i];
            }
            if (const auto parts = p.find("parts"); parts != p.end()) {
                if (!own_ship || made.how != layout::style::kinds)
                    return r.fail(at, core::tr("engine_room_layout.parts_place_style_kinds_room"));
                if (!parts->is_array() || parts->empty() || parts->size() != lists.size() ||
                    !std::ranges::all_of(*parts, [](const json& v) { return v.is_string(); }))
                    return r.fail(at, core::tr("engine_room_layout.parts_must_have_id_one"));
                made.parts = parts->get<std::vector<std::string>>();
            }
            if (made.how == layout::style::animated && made.lists[0] < 0)
                return r.fail(at, core::tr("engine_room_layout.animated_place_needs_list_lists"));
            if (made.how == layout::style::fixed && made.fixed < 0)
                return r.fail(at, core::tr("engine_room_layout.fixed_place_needs_picture"));
            if (const auto line = p.find("line"); line != p.end()) {
                layout::line rule;
                if (!r.keys(*line, {"from", "to", "y", "colour"}, at + " line") ||
                    !r.number(*line, "from", lowest, highest, rule.x0, at + " line", true) ||
                    !r.number(*line, "to", lowest, highest, rule.x1, at + " line", true) ||
                    !r.number(*line, "y", lowest, highest, rule.y, at + " line", true) ||
                    !r.colour(*line, "colour", rule.colour, at + " line", 0, true))
                    return false;
                made.rule = rule;
            }
            if (const auto outline = p.find("outline"); outline != p.end()) {
                if (!r.keys(*outline, {"picture", "at"}, at + " outline") ||
                    !r.number(*outline, "picture", 0, most_pictures - 1, made.outline,
                              at + " outline", true) ||
                    !rd.point(*outline, "at", made.outline_at, at + " outline"))
                    return false;
                if (!picture_of(made.outline, b_count))
                    return r.fail(core::tr("engine_room_layout.outline", {at}),
                                  core::tr("engine_room_layout.picture_must_one_pictures_cuts_b"));
            }
            out.board.push_back(made);
            return true;
        }))
        return failed();
    // The places that can be lit up, and the lights.
    const auto* flash = object("flash_pictures", {"lit", "hit"});
    if (!flash ||
        !r.number(*flash, "lit", 0, most_pictures - 1, out.flash_lit, "flash_pictures", true) ||
        !r.number(*flash, "hit", 0, most_pictures - 1, out.flash_hit, "flash_pictures", true))
        return failed();
    if (!picture_of(out.flash_lit, b_count) || !picture_of(out.flash_hit, b_count))
        return r.fail("flash_pictures", core::tr("engine_room_layout.each_must_one_pictures_cuts")),
               failed();
    const auto* lights = object("lights", {"places", "lit", "off", "on", "cycle"});
    const auto points = [&](const json& from, std::string_view key,
                            std::vector<layout::point>& into, const std::string& where) {
        return rd.list(
            from, key, most_places, where, true, [&](const json& p, const std::string& at) {
                if (!p.is_array() || p.size() != 2 || !std::ranges::all_of(p, [](const json& v) {
                        return sequence::whole_between(v, lowest, highest);
                    }))
                    return r.fail(at, core::tr("engine_room_layout.place_two_whole_numbers_from",
                                               {std::to_string(lowest), std::to_string(highest)}));
                into.push_back({p[0].get<int>(), p[1].get<int>()});
                return true;
            });
    };
    if (!lights || !points(*lights, "places", out.lights.places, "lights") ||
        !points(*lights, "lit", out.lights.lit, "lights") ||
        !r.number(*lights, "off", 0, most_pictures - 1, out.lights.off, "lights", true) ||
        !r.number(*lights, "on", 0, most_pictures - 1, out.lights.on, "lights", true) ||
        !r.number(*lights, "cycle", 1, 1000, out.lights.cycle, "lights", true))
        return failed();
    if (!picture_of(out.lights.off, a_count) || !picture_of(out.lights.on, a_count))
        return r.fail("lights", core::tr("engine_room_layout.off_on_must_pictures_cuts")), failed();
    // The columns of spares (the original games' room has eleven, of three rows).
    out.rows = own_ship ? 1 : layout::spare_rows;
    if (!r.number(in, "rows", own_ship ? 1 : layout::spare_rows, layout::spare_rows, out.rows, ""))
        return failed();
    // The rack, when the record has one: it places what stands in it, so the columns and the
    // keepsakes give no places of their own.
    if (const auto rack = in.find("rack"); rack != in.end()) {
        auto& made = out.rack;
        if (out.rows != 1)
            return r.fail("rack", core::tr("engine_room_layout.rack_record_whose_rows_1")),
                   failed();
        if (!r.keys(*rack, {"cells", "up", "down", "arrow", "dim", "choose"}, "rack"))
            return failed();
        const auto cells = rack->find("cells");
        const auto most = static_cast<std::size_t>(layout::most_rack_cells);
        if (cells == rack->end() || !cells->is_array() || cells->empty() || cells->size() > most)
            return r.fail("rack", core::tr("engine_room_layout.cells_must_list_1_boxes",
                                           {std::to_string(layout::most_rack_cells)})),
                   failed();
        for (std::size_t i = 0; i < cells->size(); ++i) {
            const json holder{{"cell", (*cells)[i]}};
            layout::box cell;
            if (!rd.box(holder, "cell", cell,
                        core::tr("engine_room_layout.rack_cells", {std::to_string(i)})))
                return failed();
            made.cells.push_back(cell);
        }
        if (!rd.box(*rack, "up", made.up, "rack") || !rd.box(*rack, "down", made.down, "rack") ||
            !r.colour(*rack, "arrow", made.arrow, "rack", 0, true) ||
            !r.colour(*rack, "dim", made.dim, "rack", 0, true) ||
            !r.colour(*rack, "choose", made.choose, "rack"))
            return failed();
    }
    const bool racked = !out.rack.cells.empty();
    const auto no_place = [&](const json& from, std::string_view key, const std::string& at) {
        if (!racked || !from.contains(key))
            return true;
        return r.fail(at,
                      core::tr("engine_room_layout.has_no_place_here_rack", {std::string(key)}));
    };
    // What stands for a part without a picture of its own.
    if (const auto plain = in.find("unpictured"); plain != in.end()) {
        auto& u = out.unpictured;
        u.present = true;
        if (!own_ship)
            return r.fail("unpictured", core::tr("engine_room_layout.only_room_ship_games_own")),
                   failed();
        const auto pictures_in = [&](const json& from, auto& into, const std::string& at) {
            if (!r.number(from, "fitted", 0, most_pictures - 1, into.fitted, at, true) ||
                !r.number(from, "spare", 0, most_pictures - 1, into.spare, at, true) ||
                !r.number(from, "broken", 0, most_pictures - 1, into.broken, at, true))
                return false;
            return (picture_of(into.fitted, a_count) && picture_of(into.spare, a_count) &&
                    picture_of(into.broken, a_count)) ||
                   r.fail(at, core::tr("engine_room_layout.each_must_one_pictures_cuts_2"));
        };
        if (!r.keys(*plain, {"fitted", "spare", "broken", "outlines"}, "unpictured") ||
            !pictures_in(*plain, u, "unpictured"))
            return failed();
        if (const auto outlines = plain->find("outlines"); outlines != plain->end()) {
            if (!outlines->is_object() || outlines->empty() || outlines->size() > 16)
                return r.fail("unpictured",
                              core::tr("engine_room_layout.outlines_must_1_16_outlines")),
                       failed();
            for (const auto& [name, entry] : outlines->items()) {
                const std::string at = core::tr("engine_room_layout.unpictured_outline", {name});
                layout::unpictured_parts::outline made{name};
                if (!r.keys(entry, {"fitted", "spare", "broken", "bays"}, at) ||
                    !pictures_in(entry, made, at) ||
                    !rd.numbers(entry, "bays", 0, 0, layout::most_groups - 1, made.bays, at, false,
                                static_cast<std::size_t>(layout::most_groups)))
                    return failed();
                u.outlines.push_back(std::move(made));
            }
        }
    }
    const auto columns = in.find("columns");
    const std::size_t most_columns =
        static_cast<std::size_t>(own_ship ? layout::most_columns : layout::spare_columns);
    if (columns == in.end() || !columns->is_array() || columns->size() > most_columns ||
        columns->empty() || (!own_ship && columns->size() != most_columns))
        return r.fail("", own_ship ? core::tr("engine_room_layout.columns_must_list_1",
                                              {std::to_string(layout::most_columns)})
                                   : core::tr("engine_room_layout.columns_must_list",
                                              {std::to_string(layout::spare_columns)})),
               failed();
    out.columns.assign(columns->size(), {});
    for (auto& column : out.columns)
        column.cells.assign(static_cast<std::size_t>(out.rows), std::nullopt);
    for (std::size_t c = 0; c < columns->size(); ++c) {
        const auto& in_column = (*columns)[c];
        const std::string at = "columns " + std::to_string(c);
        auto& column = out.columns[c];
        if (!r.keys(in_column, {"area", "cells", "tiers", "follows_row", "about"}, at) ||
            !no_place(in_column, "area", at))
            return failed();
        if (in_column.contains("area")) {
            layout::box area;
            if (!rd.box(in_column, "area", area, at))
                return failed();
            column.area = area;
        }
        if (const auto cells = in_column.find("cells"); cells != in_column.end()) {
            if (!cells->is_array() || cells->size() != static_cast<std::size_t>(out.rows))
                return r.fail(at, core::tr("engine_room_layout.cells_must_list_null_row",
                                           {std::to_string(out.rows)})),
                       failed();
            for (std::size_t row = 0; row < cells->size(); ++row) {
                const auto& cell = (*cells)[row];
                if (cell.is_null())
                    continue;
                const std::string cell_at = at + " cell " + std::to_string(row);
                layout::cell made;
                if (!r.keys(cell, {"at", "picture"}, cell_at) || !no_place(cell, "at", cell_at) ||
                    !rd.point(cell, "at", made.at, cell_at, !racked) ||
                    !r.number(cell, "picture", 0, most_pictures - 1, made.picture, cell_at, true))
                    return failed();
                if (!picture_of(made.picture, a_count))
                    return r.fail(cell_at,
                                  core::tr("engine_room_layout.picture_must_one_pictures_cuts")),
                           failed();
                column.cells[row] = made;
            }
        }
        if (!rd.list(in_column, "tiers", static_cast<std::size_t>(out.rows), at, false,
                     [&](const json& t, const std::string& tier_at) {
                         layout::tier made;
                         if (!r.keys(t, {"one", "many"}, at + " " + tier_at) ||
                             !r.words(t, "one", made.one, at + " " + tier_at, true) ||
                             !r.words(t, "many", made.many, at + " " + tier_at, true))
                             return false;
                         column.tiers.push_back(std::move(made));
                         return true;
                     }) ||
            !r.flag(in_column, "follows_row", column.follows_row, at) ||
            !r.words(in_column, "about", column.about, at))
            return failed();
        // (In a rack a part that is named and has no picture of its own stands as the plain one.)
        if (racked && out.unpictured.present && !column.tiers.empty() && !column.cells.front()) {
            column.cells.front() = layout::cell{.at = {}, .picture = out.unpictured.spare};
            column.plain = true;
        }
        if (column.follows_row && column.tiers.size() != 1)
            return r.fail(at, core::tr("engine_room_layout.column_follows_row_has_one")), failed();
    }
    // Where the fittings are picked, and in which order the groups are tried.
    const auto picks = in.find("picks");
    if (picks == in.end() || !picks->is_array() ||
        (own_ship ? picks->empty() || picks->size() > static_cast<std::size_t>(layout::most_groups)
                  : picks->size() != static_cast<std::size_t>(layout::groups)))
        return r.fail("", own_ship ? core::tr("engine_room_layout.picks_must_list_1_lists",
                                              {std::to_string(layout::most_groups)})
                                   : core::tr("engine_room_layout.picks_must_list_lists_one",
                                              {std::to_string(layout::groups)})),
               failed();
    out.picks.assign(picks->size(), {});
    for (std::size_t g = 0; g < picks->size(); ++g) {
        const int slots = own_ship ? layout::most_slots : combat::ship_systems::group_size[g];
        const auto& group = (*picks)[g];
        const std::string at = "picks " + std::to_string(g);
        if (!group.is_array() || group.size() > static_cast<std::size_t>(slots))
            return r.fail(at, core::tr("engine_room_layout.must_list_most_picks",
                                       {std::to_string(slots)})),
                   failed();
        for (std::size_t i = 0; i < group.size(); ++i) {
            const std::string pick_at = at + " " + std::to_string(i);
            layout::pick made;
            if (!r.keys(group[i], {"area", "slot", "column"}, pick_at) ||
                !rd.box(group[i], "area", made.area, pick_at) ||
                !r.number(group[i], "slot", 0, slots - 1, made.slot, pick_at, true) ||
                !r.number(group[i], "column", own_ship ? -1 : 0,
                          static_cast<int>(out.columns.size()) - 1, made.column, pick_at, true))
                return failed();
            out.picks[g].push_back(made);
        }
    }
    const int group_total = static_cast<int>(out.picks.size());
    out.pick_order.resize(out.picks.size());
    for (int g = 0; g < group_total; ++g)
        out.pick_order[static_cast<std::size_t>(g)] = g;
    if (!own_ship)
        out.pick_order = {0, 1, 2, 3, 4};
    if (in.contains("pick_order")) {
        std::vector<int> order;
        if (!rd.numbers(in, "pick_order", static_cast<std::size_t>(group_total), 0, group_total - 1,
                        order, ""))
            return failed();
        auto sorted = order;
        std::ranges::sort(sorted);
        if (std::ranges::adjacent_find(sorted) != sorted.end())
            return r.fail("", core::tr("engine_room_layout.pick_order_must_name_each")), failed();
        out.pick_order = order;
    }
    // The words: the named parts of the board, and the listing of a column.
    if (!rd.list(in, "zones", most_places, "", false, [&](const json& z, const std::string& at) {
            layout::zone made;
            if (!r.keys(z, {"area", "name"}, at) || !rd.box(z, "area", made.area, at) ||
                !r.words(z, "name", made.name, at, true))
                return false;
            out.zones.push_back(std::move(made));
            return true;
        }))
        return failed();
    const auto* zone_name = object("zone_name", {"x", "width", "y", "colour"});
    if (!zone_name ||
        !r.number(*zone_name, "x", lowest, highest, out.zone_name.x, "zone_name", true) ||
        !r.number(*zone_name, "width", 0, highest, out.zone_name.width, "zone_name", true) ||
        !r.number(*zone_name, "y", lowest, highest, out.zone_name.y, "zone_name", true) ||
        !r.colour(*zone_name, "colour", out.zone_name.colour, "zone_name", 0, true))
        return failed();
    const auto* listing = object("listing", {"at", "step", "colour", "shown_colour", "separator"});
    if (!listing || !rd.point(*listing, "at", out.listing.at, "listing") ||
        !r.number(*listing, "step", 0, highest, out.listing.step, "listing", true) ||
        !r.colour(*listing, "colour", out.listing.colour, "listing", 0, true) ||
        !r.colour(*listing, "shown_colour", out.listing.shown_colour, "listing", 0, true) ||
        !r.words(*listing, "separator", out.listing.separator, "listing"))
        return failed();
    // The tip, when the record has one.
    if (const auto tip = in.find("tip"); tip != in.end()) {
        auto& t = out.tip;
        t.present = true;
        if (!r.keys(*tip,
                    {"x", "y", "width", "step", "lines", "name_colour", "colour", "joiner", "empty",
                     "empty_about", "also_takes", "takes"},
                    "tip") ||
            !r.number(*tip, "x", lowest, highest, t.x, "tip", true) ||
            !r.number(*tip, "y", lowest, highest, t.y, "tip", true) ||
            !r.number(*tip, "width", 1, highest, t.width, "tip", true) ||
            !r.number(*tip, "step", 1, highest, t.step, "tip", true) ||
            !r.number(*tip, "lines", 0, 16, t.lines, "tip", true) ||
            !r.colour(*tip, "name_colour", t.name_colour, "tip", 0, true) ||
            !r.colour(*tip, "colour", t.colour, "tip", 0, true) ||
            !r.words(*tip, "joiner", t.joiner, "tip") || !r.words(*tip, "empty", t.empty, "tip") ||
            !r.words(*tip, "empty_about", t.empty_about, "tip") ||
            !r.words(*tip, "also_takes", t.also_takes, "tip") ||
            !r.words(*tip, "takes", t.takes, "tip"))
            return failed();
        if (!t.takes.empty() && t.takes.find("{}") == std::string::npos)
            return r.fail("tip", core::tr("engine_room_layout.takes_must_have_where_parts")),
                   failed();
        if (!t.also_takes.empty() && t.also_takes.find("{}") == std::string::npos)
            return r.fail("tip", core::tr("engine_room_layout.also_takes_must_have_where")),
                   failed();
    }
    // The keepsakes: what the ship holds that is no part, shown while it is held.
    if (const auto kept = in.find("keepsakes"); kept != in.end()) {
        auto& k = out.keepsakes;
        if (!r.keys(*kept, {"frame", "fill", "glyph", "text", "slots"}, "keepsakes") ||
            !r.colour(*kept, "frame", k.frame, "keepsakes", 0, true) ||
            !r.colour(*kept, "fill", k.fill, "keepsakes", 0, true) ||
            !r.colour(*kept, "glyph", k.glyph, "keepsakes", 0, true) ||
            !r.colour(*kept, "text", k.text, "keepsakes", 0, true) ||
            !rd.list(
                *kept, "slots", most_keepsakes, "keepsakes", true,
                [&](const json& s, const std::string& at) {
                    layout::keepsake made;
                    if (!r.keys(s, {"item", "area", "picture", "glyph", "name", "about", "count"},
                                at) ||
                        !r.flag(s, "count", made.count, at) ||
                        !r.words(s, "item", made.item, at, true, true) ||
                        !no_place(s, "area", at) ||
                        (!racked && !rd.box(s, "area", made.area, at)) ||
                        !r.number(s, "picture", -1, most_pictures - 1, made.picture, at) ||
                        !r.words(s, "glyph", made.glyph, at) ||
                        !r.words(s, "name", made.name, at, true) ||
                        !r.words(s, "about", made.about, at))
                        return false;
                    if (!s.contains("picture"))
                        made.picture = -1;
                    if (made.picture >= 0 && !picture_of(made.picture, a_count))
                        return r.fail(
                            at, core::tr("engine_room_layout.picture_must_one_pictures_cuts"));
                    if (!made.glyph.empty() && made.glyph != "plain" && made.glyph != "chart" &&
                        made.glyph != "weld" && made.glyph != "line" && made.glyph != "ice")
                        return r.fail(at,
                                      core::tr("engine_room_layout.glyph_must_plain_chart_weld"));
                    if (racked && out.unpictured.present && made.picture < 0 &&
                        (made.glyph.empty() || made.glyph == "plain")) {
                        made.picture = out.unpictured.spare;
                        made.plain = true;
                    }
                    for (const auto& other : k.slots)
                        if (other.item == made.item)
                            return r.fail(at, core::tr("engine_room_layout.item_shown_once"));
                    k.slots.push_back(std::move(made));
                    return true;
                }))
            return failed();
    }
    // The counts on the cells of spares, when the record has them.
    if (const auto counted = in.find("spare_count"); counted != in.end()) {
        auto& n = out.spare_count;
        n.present = true;
        if (!r.keys(*counted, {"colour", "fill"}, "spare_count") ||
            !r.colour(*counted, "colour", n.colour, "spare_count", 0, true) ||
            !r.colour(*counted, "fill", n.fill, "spare_count", 0, true))
            return failed();
    }
    // The button that fits the ship as new, when the record has one.
    if (const auto button = in.find("refit"); button != in.end()) {
        auto& n = out.refit;
        n.present = true;
        if (!r.keys(*button, {"area", "label", "about", "colour", "fill", "frame"}, "refit") ||
            !rd.box(*button, "area", n.area, "refit") ||
            !r.words(*button, "label", n.label, "refit", true) ||
            !r.words(*button, "about", n.about, "refit") ||
            !r.colour(*button, "colour", n.colour, "refit", 0, true) ||
            !r.colour(*button, "fill", n.fill, "refit", 0, true) ||
            !r.colour(*button, "frame", n.frame, "refit", 0, true))
            return failed();
    }
    // The hull's gauge, when the record has one.
    if (const auto gauge = in.find("hull"); gauge != in.end()) {
        auto& h = out.hull;
        h.present = true;
        if (!r.keys(*gauge,
                    {"area", "bar", "segments", "gap", "low", "number", "label", "about", "fill",
                     "warn", "dim", "frame", "point", "armed", "text"},
                    "hull") ||
            !rd.box(*gauge, "area", h.area, "hull") || !rd.box(*gauge, "bar", h.bar, "hull") ||
            !r.number(*gauge, "segments", 1, 100, h.segments, "hull") ||
            !r.number(*gauge, "gap", 0, 64, h.gap, "hull") ||
            !r.number(*gauge, "low", 0, 100, h.low, "hull") ||
            !r.words(*gauge, "label", h.label, "hull", true) ||
            !r.words(*gauge, "about", h.about, "hull") ||
            !r.colour(*gauge, "fill", h.fill, "hull", 0, true) ||
            !r.colour(*gauge, "warn", h.warn, "hull", 0, true) ||
            !r.colour(*gauge, "dim", h.dim, "hull", 0, true) ||
            !r.colour(*gauge, "frame", h.frame, "hull", 0, true) ||
            !r.colour(*gauge, "point", h.point, "hull", 0, true) ||
            !r.colour(*gauge, "armed", h.armed, "hull", 0, true) ||
            !r.colour(*gauge, "text", h.number.colour, "hull", 0, true))
            return failed();
        const auto number = gauge->find("number");
        if (number == gauge->end())
            return r.fail("hull", core::tr("engine_room_layout.number_needed")), failed();
        if (!r.keys(*number, {"x", "width", "y"}, core::tr("engine_room_layout.hull_number")) ||
            !r.number(*number, "x", lowest, highest, h.number.x,
                      core::tr("engine_room_layout.hull_number"), true) ||
            !r.number(*number, "width", 0, highest, h.number.width,
                      core::tr("engine_room_layout.hull_number"), true) ||
            !r.number(*number, "y", lowest, highest, h.number.y,
                      core::tr("engine_room_layout.hull_number"), true))
            return failed();
        if ((h.bar.x1 - h.bar.x0 + 1 - h.gap * (h.segments - 1)) < h.segments)
            return r.fail("hull", core::tr("engine_room_layout.bar_too_short_segments_gaps")),
                   failed();
    }
    // The fans, when the record has them: their frames are cut from a picture of their own.
    if (in.contains("fans") != pictures->contains("fans"))
        return r.fail("", core::tr("engine_room_layout.fans_picture_fans_pictures_go")), failed();
    if (!rd.list(in, "fans", layout::most_fans, "", false,
                 [&](const json& f, const std::string& at) {
                     layout::fan made;
                     if (!r.keys(f, {"at", "frames", "hold", "start"}, at) ||
                         !rd.point(f, "at", made.at, at) || !rd.cuts(f, "frames", made.frames, at))
                         return false;
                     const auto count = made.frames.size();
                     if (count == 0 || count > static_cast<std::size_t>(layout::most_fan_frames))
                         return r.fail(at, core::tr("engine_room_layout.frames_must_1_pictures",
                                                    {std::to_string(layout::most_fan_frames)}));
                     if (!r.number(f, "hold", 1, 1000, made.hold, at) ||
                         !r.number(f, "start", 0, static_cast<int>(count) - 1, made.start, at))
                         return false;
                     out.fans.push_back(std::move(made));
                     return true;
                 }))
        return failed();
    // The actions that leave the room as the back key does.
    if (const auto leave = in.find("leave_actions"); leave != in.end()) {
        if (!leave->is_array() || leave->size() > 4)
            return r.fail("", core::tr("engine_room_layout.leave_actions_must_list_most")),
                   failed();
        for (std::size_t i = 0; i < leave->size(); ++i) {
            std::string name;
            const json holder{{"name", (*leave)[i]}};
            if (!r.words(holder, "name", name, "leave_actions[" + std::to_string(i) + "]", true,
                         true))
                return failed();
            out.leave_actions.push_back(std::move(name));
        }
    }
    // The pointer.
    out.pointer_start = {out.space.width / 2, out.space.height / 2};
    if (!r.number(in, "key_step", 1, std::max(out.space.width, out.space.height), out.key_step,
                  "") ||
        !rd.point(in, "pointer_start", out.pointer_start, "", false))
        return failed();
    if (out.pointer_start.x < 0 || out.pointer_start.y < 0 ||
        out.pointer_start.x >= out.space.width || out.pointer_start.y >= out.space.height)
        return r.fail("", core::tr("engine_room_layout.pointer_start_must_inside_space")), failed();
    return out;
}

} // namespace

core::result<engine_room_layout> read_engine_room_layout(std::string_view text,
                                                         const std::string& file, bool own_ship,
                                                         const ui::colour_names* names) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return core::fail(core::errc::invalid, core::tr("engine_room_layout.not_json",
                                                        {file, core::json_fault_note(text)}));
    return read(in, file, own_ship, names);
}

std::string engine_room_layout::take_items(const trade::item_table& items,
                                           const combat::ship_layout& ship) {
    for (auto& place : board) {
        place.part_columns.clear();
        for (const auto& id : place.parts) {
            const auto at = std::ranges::find(ship.parts, items.find(id));
            if (at == ship.parts.end())
                return core::tr("engine_room_layout.place_board_slot_group_names",
                                {std::to_string(place.slot), std::to_string(place.group), id});
            place.part_columns.push_back(static_cast<int>(at - ship.parts.begin()));
        }
    }
    const auto& known = unpictured.outlines;
    if (known.empty())
        return {};
    const auto outline_of = [&](int item) {
        const auto at = items.valid(item) ? std::ranges::find(known, items.at(item).outline,
                                                              &unpictured_parts::outline::name)
                                          : known.end();
        return at == known.end() ? -1 : static_cast<int>(at - known.begin());
    };
    for (int i = 0; i < static_cast<int>(items.size()); ++i)
        if (const auto& name = items.at(i).outline; !name.empty() && outline_of(i) < 0) {
            std::string names;
            for (const auto& one : known)
                names += (names.empty() ? "" : ", ") + one.name;
            return core::tr("engine_room_layout.item_has_outline_rules_items",
                            {items.at(i).id, name, names});
        }
    unpictured.outline_of.clear();
    for (const int part : ship.parts)
        unpictured.outline_of.push_back(outline_of(part));
    for (std::size_t c = 0; c < columns.size() && c < unpictured.outline_of.size(); ++c)
        if (const int which = unpictured.outline_of[c]; columns[c].plain && which >= 0)
            columns[c].cells.front()->picture = known[static_cast<std::size_t>(which)].spare;
    for (auto& slot : keepsakes.slots)
        if (const int which = outline_of(items.find(slot.item)); slot.plain && which >= 0)
            slot.picture = known[static_cast<std::size_t>(which)].spare;
    return {};
}

std::string engine_room_layout::fits(const combat::ship_layout& ship) const {
    const int bays = static_cast<int>(ship.bays.size());
    for (const auto& outline : unpictured.outlines)
        for (const int bay : outline.bays)
            if (bay >= bays)
                return core::tr("engine_room_layout.outline_unpictured_said_shape_bay",
                                {outline.name, std::to_string(bay), std::to_string(bays)});
    if (rows != 1)
        return core::tr("engine_room_layout.ships_parts_have_one_row", {std::to_string(rows)});
    if (columns.size() > ship.parts.size())
        return core::tr("engine_room_layout.there_columns_spares_ship_fits",
                        {std::to_string(columns.size()), std::to_string(ship.parts.size())});
    if (static_cast<int>(picks.size()) != bays)
        return core::tr("engine_room_layout.there_picks_groups_ship_has",
                        {std::to_string(picks.size()), std::to_string(bays)});
    for (std::size_t g = 0; g < picks.size(); ++g)
        for (const auto& p : picks[g]) {
            const auto& sockets = ship.bays[g].sockets;
            if (p.slot >= static_cast<int>(sockets.size()))
                return core::tr("engine_room_layout.pick_group_slot_bay_has",
                                {std::to_string(g), std::to_string(p.slot), ship.bays[g].name,
                                 std::to_string(sockets.size())});
        }
    for (const auto& place : board) {
        if (place.group >= bays)
            return core::tr("engine_room_layout.place_board_group_ship_has",
                            {std::to_string(place.group), std::to_string(bays)});
        if (place.slot >= ship.socket_count(place.group))
            return core::tr("engine_room_layout.place_board_slot_group_which",
                            {std::to_string(place.slot), std::to_string(place.group),
                             std::to_string(ship.socket_count(place.group))});
    }
    return {};
}

} // namespace starspeed::games::screens
