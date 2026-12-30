#include "games/wide/supply/talk_layout_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;
using layout = screens::talk_layout;

constexpr int far = 4096;    ///< how far a place may be from the corner, either way
constexpr int colours = 255; ///< the last palette entry

/// The place of `key` within `where` (the file's top when `where` is empty).
std::string place_of(std::string_view where, std::string_view key) {
    const std::string named = "'" + std::string(key) + "'";
    return where.empty() ? named : std::string(where) + ": " + named;
}

json point_json(const layout::point& p) {
    return json::array({p.x, p.y});
}
/// A colour as it is read: its entry, or its red, green and blue.
json colour_json(int colour) {
    if (!ui::is_own_colour(colour))
        return colour;
    const auto c = ui::rgb_of_own(colour);
    return json::array({c.r, c.g, c.b});
}
json rect_json(const render::rect& r) {
    return json::array({r.x, r.y, r.w, r.h});
}

/// Reads the parts of a layout, noting the first that is wrong in the reader.
class layout_reader {
public:
    layout_reader(const std::string& file, const ui::colour_names* names) : in_(file, names) {}

    sequence::json_reader& base() { return in_; }

    /// Reads whole numbers in a list at `key`: exactly `count`, each from `low` to `high`.
    bool numbers(const json& in, std::string_view key, std::size_t count, int low, int high,
                 int* out, std::string_view where) {
        const auto at = in.find(key);
        if (at == in.end())
            return in_.fail(where, core::tr("talk_layout_json.needed", {std::string(key)}));
        return list(*at, count, low, high, out, place_of(where, key));
    }
    /// Reads `value` as exactly `count` whole numbers from `low` to `high`.
    bool list(const json& value, std::size_t count, int low, int high, int* out,
              const std::string& where) {
        if (!value.is_array() || value.size() != count)
            return in_.fail(where, core::tr("talk_layout_json.must_list_whole_numbers",
                                            {std::to_string(count)}));
        for (std::size_t i = 0; i < count; ++i) {
            if (!sequence::whole_between(value[i], low, high))
                return in_.fail(where, core::tr("talk_layout_json.each_must_whole_number_from",
                                                {std::to_string(low), std::to_string(high)}));
            out[i] = value[i].get<int>();
        }
        return true;
    }
    /// Reads `[x, y]` at `key`.
    bool point(const json& in, std::string_view key, layout::point& out, std::string_view where) {
        std::array<int, 2> v{};
        if (!numbers(in, key, 2, -far, far, v.data(), where))
            return false;
        out = {v[0], v[1]};
        return true;
    }
    /// Reads `[x, y, width, height]` at `key`.
    bool rect(const json& in, std::string_view key, render::rect& out, std::string_view where) {
        std::array<int, 4> v{};
        if (!numbers(in, key, 4, -far, far, v.data(), where))
            return false;
        if (v[2] < 0 || v[3] < 0)
            return in_.fail(place_of(where, key),
                            core::tr("talk_layout_json.must_not_negative_size"));
        out = {v[0], v[1], v[2], v[3]};
        return true;
    }
    /// Reads a whole number that must be there.
    bool needed(const json& in, std::string_view key, int low, int high, int& out,
                std::string_view where) {
        return in_.number(in, key, low, high, out, where, true);
    }
    /// Reads a colour at `key`, which must be there.
    bool colour(const json& in, std::string_view key, int& out, std::string_view where) {
        return in_.colour(in, key, out, where, 0, true);
    }
    /// Reads `{"area": [...], "colour": n}` at `key`.
    bool fill(const json& in, std::string_view key, layout::fill& out, std::string_view where) {
        const std::string place = place_of(where, key);
        const auto at = in.find(key);
        if (at == in.end())
            return in_.fail(where, core::tr("talk_layout_json.needed", {std::string(key)}));
        return in_.keys(*at, {"area", "colour"}, place) && rect(*at, "area", out.area, place) &&
               colour(*at, "colour", out.colour, place);
    }
    /// Reads `{"area": [...], "from": n, "to": n}` at `key`.
    bool swap(const json& in, std::string_view key, layout::swap& out, std::string_view where) {
        const std::string place = place_of(where, key);
        const auto at = in.find(key);
        if (at == in.end())
            return in_.fail(where, core::tr("talk_layout_json.needed", {std::string(key)}));
        return in_.keys(*at, {"area", "from", "to"}, place) && rect(*at, "area", out.area, place) &&
               colour(*at, "from", out.from, place) && colour(*at, "to", out.to, place);
    }

private:
    sequence::json_reader in_;
};

bool read_terrains(layout_reader& r, const json& in, layout& out) {
    const auto at = in.find("terrains");
    if (at == in.end())
        return true;
    if (!at->is_array() || at->size() > 256)
        return r.base().fail("'terrains'",
                             core::tr("talk_layout_json.must_list_most_256_terrains"));
    for (std::size_t i = 0; i < at->size(); ++i) {
        const auto& t = (*at)[i];
        const std::string where = "terrain " + std::to_string(i);
        layout::terrain_colours made;
        if (!r.base().keys(t, {"terrain", "flickers", "turns"}, where) ||
            !r.needed(t, "terrain", 0, 255, made.terrain, where) ||
            !r.base().flag(t, "flickers", made.flickers, where))
            return false;
        for (const auto& other : out.terrains)
            if (other.terrain == made.terrain)
                return r.base().fail(where, core::tr("talk_layout_json.terrain_given_twice",
                                                     {std::to_string(made.terrain)}));
        const auto turns = t.find("turns");
        if (turns == t.end() || !turns->is_array() || turns->size() > 16)
            return r.base().fail(where, core::tr("talk_layout_json.turns_must_list_most_16"));
        for (std::size_t k = 0; k < turns->size(); ++k) {
            const std::string run = where + ": run " + std::to_string(k);
            layout::colour_turn turn;
            if (!r.base().keys((*turns)[k], {"first", "count", "way"}, run) ||
                !r.needed((*turns)[k], "first", 0, colours, turn.first, run) ||
                !r.needed((*turns)[k], "count", 1, 256, turn.count, run) ||
                !r.needed((*turns)[k], "way", -1, 1, turn.way, run))
                return false;
            if (turn.way == 0)
                return r.base().fail(run, core::tr("talk_layout_json.way_must_1_1"));
            if (turn.first + turn.count > 256)
                return r.base().fail(run, core::tr("talk_layout_json.run_goes_past_last_colour"));
            made.turns.push_back(turn);
        }
        out.terrains.push_back(std::move(made));
    }
    return true;
}

bool read_places(layout_reader& r, const json& in, layout& out) {
    const auto at = in.find("places");
    const auto total = static_cast<std::size_t>(out.total_places());
    if (at == in.end() || !at->is_array() || at->size() != total)
        return r.base().fail("'places'", core::tr("talk_layout_json.must_list_places_two_scrolls",
                                                  {std::to_string(total)}));
    out.places.assign(total, {});
    for (std::size_t i = 0; i < out.places.size(); ++i) {
        const std::string where = "place " + std::to_string(i + 1);
        auto& p = out.places[i];
        const auto& v = (*at)[i];
        if (!r.base().keys(v, {"left", "right", "top", "bottom", "corner"}, where) ||
            !r.needed(v, "left", -far, far, p.left, where) ||
            !r.needed(v, "right", -far, far, p.right, where) ||
            !r.needed(v, "top", -far, far, p.top, where) ||
            !r.needed(v, "bottom", -far, far, p.bottom, where) ||
            !r.point(v, "corner", p.corner, where))
            return false;
    }
    return true;
}

bool read_moves(layout_reader& r, const json& in, layout& out) {
    const auto moves = in.find("moves");
    if (moves == in.end() || !moves->is_array() || moves->empty() || moves->size() > 64)
        return r.base().fail("'moves'", core::tr("talk_layout_json.must_list_1_64_arrangements"));
    const auto places = static_cast<std::size_t>(out.total_places());
    out.moves.resize(moves->size());
    for (std::size_t a = 0; a < moves->size(); ++a) {
        const std::string where = "arrangement " + std::to_string(a);
        const auto& list = (*moves)[a];
        if (!list.is_array() || list.size() != places)
            return r.base().fail(where, core::tr("talk_layout_json.must_list_moves_from_each",
                                                 {std::to_string(places)}));
        out.moves[a].assign(places, {});
        for (std::size_t p = 0; p < places; ++p)
            if (!r.list(list[p], 4, 0, static_cast<int>(places), out.moves[a][p].data(),
                        where + ": place " + std::to_string(p + 1)))
                return false;
    }
    const auto at = in.find("arrangements");
    // (a node has up to the choices on the left and up to the buttons on the right)
    const auto counts = static_cast<std::size_t>((out.choice_count + 1) * (out.button_count + 1));
    if (at == in.end() || !at->is_array() || at->empty() || at->size() > counts)
        return r.base().fail("'arrangements'",
                             core::tr("talk_layout_json.must_list_1_arrangements_numbers",
                                      {std::to_string(counts)}));
    out.arrangements.resize(at->size());
    return r.list(*at, at->size(), 0, static_cast<int>(out.moves.size()) - 1,
                  out.arrangements.data(), "'arrangements'");
}

/// Reads `right_label_dx`, if given.
bool read_right_label_dx(layout_reader& r, const json& in, layout& out) {
    if (!in.contains("right_label_dx"))
        return true;
    int dx = 0;
    if (!r.needed(in, "right_label_dx", -far, far, dx, ""))
        return false;
    out.right_label_dx = dx;
    return true;
}

bool read_sprites(layout_reader& r, const json& in, layout& out) {
    const auto at = in.find("sprites");
    if (at == in.end())
        return r.base().fail("", core::tr("talk_layout_json.sprites_needed"));
    const std::string where = "'sprites'";
    // (The right-hand buttons' own cuts are given together, or not at all.)
    if (at->contains("right_button") != at->contains("right_button_lit"))
        return r.base().fail(where, core::tr("talk_layout_json.right_button_right_button_lit"));
    const auto cuts_ok = [&] {
        if (!at->contains("right_button"))
            return true;
        render::rect cut, lit;
        if (!r.rect(*at, "right_button", cut, where) ||
            !r.rect(*at, "right_button_lit", lit, where))
            return false;
        out.right_button_cut = cut;
        out.right_button_lit_cut = lit;
        return true;
    };
    return r.base().keys(*at,
                         {"scroll_up", "scroll_down", "button", "scroll_up_lit", "scroll_down_lit",
                          "button_lit", "right_button", "right_button_lit"},
                         where) &&
           cuts_ok() && r.rect(*at, "scroll_up", out.scroll_up_cut, where) &&
           r.rect(*at, "scroll_down", out.scroll_down_cut, where) &&
           r.rect(*at, "button", out.button_cut, where) &&
           r.rect(*at, "scroll_up_lit", out.scroll_up_lit_cut, where) &&
           r.rect(*at, "scroll_down_lit", out.scroll_down_lit_cut, where) &&
           r.rect(*at, "button_lit", out.button_lit_cut, where);
}

/// Reads `captions`, if given.
bool read_captions(layout_reader& r, const json& in, layout& out) {
    const auto at = in.find("captions");
    if (at == in.end())
        return true;
    const std::string where = "'captions'";
    auto& base = r.base();
    layout::captions_look c;
    const auto needed = [&](const char* key, int low, int high, int& to) {
        return r.needed(*at, key, low, high, to, where);
    };
    const auto colour = [&](const char* key, int& to) { return r.colour(*at, key, to, where); };
    const auto keys = [&] {
        const auto list = at->find("review_keys");
        if (list == at->end() || !list->is_array() || list->size() > 8)
            return base.fail(where, core::tr("talk_layout_json.review_keys_must_list_most"));
        for (const auto& code : *list) {
            if (!code.is_string())
                return base.fail(where, core::tr("talk_layout_json.review_keys_must_list_most"));
            c.review_keys.push_back(code.get<std::string>());
        }
        return true;
    };
    const bool ok =
        base.keys(*at, {"bezel_top",    "bezel_edge",    "bezel_colour",  "bezel_line",
                        "name_colour",  "light_colour",  "scene",         "width",
                        "bottom",       "line",          "colour",        "marks_colour",
                        "shade_top",    "shade_bottom",  "shade_alpha",   "choices_top",
                        "choice_step",  "choice_colour", "chosen_colour", "review_label",
                        "choice_rows",  "review_button", "review_keys",   "review_area",
                        "review_panel", "review_line"},
                  where) &&
        needed("bezel_top", 0, far, c.bezel_top) && needed("bezel_edge", 0, far, c.bezel_edge) &&
        colour("bezel_colour", c.bezel_colour) && colour("bezel_line", c.bezel_line) &&
        colour("name_colour", c.name_colour) && colour("light_colour", c.light_colour) &&
        r.point(*at, "scene", c.scene, where) && needed("width", 1, far, c.width) &&
        needed("bottom", 0, far, c.bottom) && needed("line", 1, far, c.line) &&
        colour("colour", c.colour) && colour("marks_colour", c.marks_colour) &&
        needed("shade_top", 0, far, c.shade_top) &&
        needed("shade_bottom", 0, far, c.shade_bottom) &&
        needed("shade_alpha", 0, 255, c.shade_alpha) &&
        needed("choices_top", 0, far, c.choices_top) &&
        needed("choice_step", 1, far, c.choice_step) && colour("choice_colour", c.choice_colour) &&
        colour("chosen_colour", c.chosen_colour) &&
        (!at->contains("choice_rows") || needed("choice_rows", 0, far, c.choice_rows)) &&
        base.words(*at, "review_label", c.review_label, where) &&
        r.rect(*at, "review_button", c.review_button, where) && keys() &&
        r.rect(*at, "review_area", c.review_area, where) &&
        colour("review_panel", c.review_panel) && colour("review_line", c.review_line);
    if (ok &&
        (2 * c.bezel_edge >= out.space.width || c.bezel_top + c.bezel_edge >= out.space.height))
        return base.fail(where, core::tr("talk_layout_json.bezel_takes_up_whole_screen"));
    if (ok)
        out.captions = std::move(c);
    return ok;
}

/// Reads `live_call`, if given: a layout with it needs `captions`, which the full screen shows the
/// talk by.
bool read_live_call(layout_reader& r, const json& in, layout& out) {
    const auto at = in.find("live_call");
    if (at == in.end())
        return true;
    const std::string where = "'live_call'";
    auto& base = r.base();
    if (!out.captions)
        return base.fail(where, core::tr("talk_layout_json.call_over_cockpit_writes_talk"));
    layout::live_call_look c;
    const std::string_view example = core::tr("talk_layout_json.live_call_hold_ticks_35");
    const auto wrong = [&](const std::string& why) {
        return base.fail(where, why + std::string(example));
    };
    if (!at->is_object())
        return wrong(core::tr("talk_layout_json.must_object_written"));
    struct number_key {
        const char* name;
        int low, high;
        int* to;
    };
    const number_key numbers[] = {{"captions_bottom", 0, far, &c.captions_bottom},
                                  {"letters_per_second", 1, 100, &c.letters_per_second},
                                  {"connect_ticks", 0, 700, &c.connect_ticks},
                                  {"grow_ticks", 0, 700, &c.grow_ticks},
                                  {"hold_ticks", 1, 700, &c.hold_ticks},
                                  {"wait_ticks", 0, 42000, &c.wait_ticks},
                                  {"live_ticks", 0, 42000, &c.live_ticks},
                                  {"ring_every_ticks", 35, 42000, &c.ring_every_ticks}};
    const std::pair<const char*, std::string*> texts[] = {{"answer_words", &c.answer_words},
                                                          {"seat_words", &c.seat_words},
                                                          {"hang_up_words", &c.hang_up_words},
                                                          {"pause_words", &c.pause_words},
                                                          {"tap_words", &c.tap_words},
                                                          {"holding_words", &c.holding_words},
                                                          {"waiting_words", &c.waiting_words},
                                                          {"ringing_words", &c.ringing_words},
                                                          {"ringing_light", &c.ringing_light},
                                                          {"hull_words", &c.hull_words},
                                                          {"hit_words", &c.hit_words},
                                                          {"fight_words", &c.fight_words},
                                                          {"collision_words", &c.collision_words},
                                                          {"no_trade_words", &c.no_trade_words}};
    std::string known;
    for (const auto& k : numbers)
        known += (known.empty() ? "'" : ", '") + std::string(k.name) + "'";
    for (const auto& [name, to] : texts)
        known += ", '" + std::string(name) + "'";
    for (const auto& [key, value] : at->items()) {
        bool found = false;
        for (const auto& k : numbers)
            if (key == k.name) {
                if (!sequence::whole_between(value, k.low, k.high))
                    return wrong(core::tr("talk_layout_json.must_whole_number_from",
                                          {key, std::to_string(k.low), std::to_string(k.high)}));
                *k.to = value.get<int>();
                found = true;
            }
        for (const auto& [name, to] : texts)
            if (key == name) {
                if (!value.is_string() || value.get<std::string>().size() > 1000)
                    return wrong(core::tr("talk_layout_json.must_text_most_1000_bytes", {key}));
                *to = value.get<std::string>();
                found = true;
            }
        if (!found)
            return wrong(core::tr("talk_layout_json.there_no_key_here_keys", {key, known}));
    }
    out.call = std::move(c);
    return true;
}

/// What lies more than the space's size outside the space (a place may lie as far off as that
/// on any side, and no further): its name, or nothing.
std::string far_off_place(const layout& l) {
    const int w = l.space.width, h = l.space.height;
    const auto across = [&](int x) { return x < -w || x > 2 * w; };
    const auto down = [&](int y) { return y < -h || y > 2 * h; };
    const auto point = [&](const layout::point& p) { return across(p.x) || down(p.y); };
    const auto area = [&](const render::rect& r) {
        return across(r.x) || down(r.y) || across(r.x + r.w) || down(r.y + r.h);
    };
    if (point(l.scene))
        return "'scene'";
    for (std::size_t i = 0; i < l.places.size(); ++i) {
        const auto& p = l.places[i];
        if (across(p.left) || across(p.right) || down(p.top) || down(p.bottom) || point(p.corner))
            return "place " + std::to_string(i + 1);
    }
    const std::pair<const char*, const render::rect*> areas[] = {
        {"'bar'", &l.bar.area},
        {"'button_area'", &l.button_area.area},
        {"'window'", &l.window},
        {"'more_above'", &l.more_above.area},
        {"'more_below'", &l.more_below.area}};
    for (const auto& [name, r] : areas)
        if (area(*r))
            return name;
    const std::pair<const char*, const layout::point*> points[] = {
        {"'scroll_up_at'", &l.scroll_up_at},
        {"'scroll_down_at'", &l.scroll_down_at},
        {"'left_label'", &l.left_label}};
    for (const auto& [name, p] : points)
        if (point(*p))
            return name;
    if (across(l.text_x))
        return "'text_x'";
    if (across(l.right_label_x))
        return "'right_label_x'";
    return {};
}

} // namespace

json talk_layout_to_json(const layout& l) {
    json out;
    out["space"] = json::array({l.space.width, l.space.height});
    out["shape"] = l.space.shape == core::layout_space::pixel_shape::square ? "square" : "tall";
    out["scene"] = point_json(l.scene);
    out["clear_colour"] = colour_json(l.clear_colour);
    out["scene_colours"] = l.scene_colours;
    out["terrains"] = json::array();
    for (const auto& t : l.terrains) {
        json turns = json::array();
        for (const auto& turn : t.turns)
            turns.push_back({{"first", turn.first}, {"count", turn.count}, {"way", turn.way}});
        out["terrains"].push_back(
            {{"terrain", t.terrain}, {"flickers", t.flickers}, {"turns", turns}});
    }
    // (the original panel's counts are left out, as a record that does not give them has them)
    if (l.choice_count != layout::original_choices)
        out["choices"] = l.choice_count;
    if (l.button_count != layout::original_buttons)
        out["buttons"] = l.button_count;
    if (l.buttons_picture != layout{}.buttons_picture)
        out["buttons_picture"] = l.buttons_picture;
    if (l.label_font != layout{}.label_font)
        out["label_font"] = l.label_font;
    out["places"] = json::array();
    for (const auto& p : l.places)
        out["places"].push_back({{"left", p.left},
                                 {"right", p.right},
                                 {"top", p.top},
                                 {"bottom", p.bottom},
                                 {"corner", point_json(p.corner)}});
    out["probe"] = point_json(l.probe);
    out["arrangements"] = l.arrangements;
    out["moves"] = json::array();
    for (const auto& a : l.moves) {
        json places = json::array();
        for (const auto& p : a)
            places.push_back(json::array({p[0], p[1], p[2], p[3]}));
        out["moves"].push_back(places);
    }
    out["sprites"] = {{"scroll_up", rect_json(l.scroll_up_cut)},
                      {"scroll_down", rect_json(l.scroll_down_cut)},
                      {"button", rect_json(l.button_cut)},
                      {"scroll_up_lit", rect_json(l.scroll_up_lit_cut)},
                      {"scroll_down_lit", rect_json(l.scroll_down_lit_cut)},
                      {"button_lit", rect_json(l.button_lit_cut)}};
    if (l.right_button_cut && l.right_button_lit_cut) {
        out["sprites"]["right_button"] = rect_json(*l.right_button_cut);
        out["sprites"]["right_button_lit"] = rect_json(*l.right_button_lit_cut);
    }
    out["bar"] = {{"area", rect_json(l.bar.area)}, {"colour", colour_json(l.bar.colour)}};
    out["button_area"] = {{"area", rect_json(l.button_area.area)},
                          {"colour", colour_json(l.button_area.colour)}};
    out["scroll_up_at"] = point_json(l.scroll_up_at);
    out["scroll_down_at"] = point_json(l.scroll_down_at);
    out["window"] = rect_json(l.window);
    out["window_colour"] = colour_json(l.window_colour);
    out["text_x"] = l.text_x;
    out["text_depth"] = l.text_depth;
    out["centred_width"] = l.centred_width;
    out["text_colour"] = colour_json(l.text_colour);
    out["left_label"] = point_json(l.left_label);
    out["right_label_x"] = l.right_label_x;
    out["right_label_dy"] = l.right_label_dy;
    if (l.right_label_dx)
        out["right_label_dx"] = *l.right_label_dx;
    out["shadow"] = point_json(l.shadow);
    out["label_colour"] = colour_json(l.label_colour);
    out["label_shadow"] = colour_json(l.label_shadow);
    out["lit_inset"] = point_json(l.lit_inset);
    if (l.label_over_lit)
        out["label_over_lit"] = true;
    out["choice_colour"] = colour_json(l.choice_colour);
    out["choice_flash"] = colour_json(l.choice_flash);
    out["arrow_colour"] = colour_json(l.arrow_colour);
    out["arrow_flash"] = colour_json(l.arrow_flash);
    out["more_above"] = {{"area", rect_json(l.more_above.area)},
                         {"from", colour_json(l.more_above.from)},
                         {"to", colour_json(l.more_above.to)}};
    out["more_below"] = {{"area", rect_json(l.more_below.area)},
                         {"from", colour_json(l.more_below.from)},
                         {"to", colour_json(l.more_below.to)}};
    if (const auto& c = l.captions)
        out["captions"] = {{"bezel_top", c->bezel_top},
                           {"bezel_edge", c->bezel_edge},
                           {"bezel_colour", colour_json(c->bezel_colour)},
                           {"bezel_line", colour_json(c->bezel_line)},
                           {"name_colour", colour_json(c->name_colour)},
                           {"light_colour", colour_json(c->light_colour)},
                           {"scene", point_json(c->scene)},
                           {"width", c->width},
                           {"bottom", c->bottom},
                           {"line", c->line},
                           {"colour", colour_json(c->colour)},
                           {"marks_colour", colour_json(c->marks_colour)},
                           {"shade_top", c->shade_top},
                           {"shade_bottom", c->shade_bottom},
                           {"shade_alpha", c->shade_alpha},
                           {"choices_top", c->choices_top},
                           {"choice_step", c->choice_step},
                           {"choice_rows", c->choice_rows},
                           {"choice_colour", colour_json(c->choice_colour)},
                           {"chosen_colour", colour_json(c->chosen_colour)},
                           {"review_label", c->review_label},
                           {"review_button", rect_json(c->review_button)},
                           {"review_keys", c->review_keys},
                           {"review_area", rect_json(c->review_area)},
                           {"review_panel", colour_json(c->review_panel)},
                           {"review_line", colour_json(c->review_line)}};
    if (const auto& c = l.call)
        out["live_call"] = {{"captions_bottom", c->captions_bottom},
                            {"letters_per_second", c->letters_per_second},
                            {"connect_ticks", c->connect_ticks},
                            {"grow_ticks", c->grow_ticks},
                            {"hold_ticks", c->hold_ticks},
                            {"answer_words", c->answer_words},
                            {"wait_ticks", c->wait_ticks},
                            {"live_ticks", c->live_ticks},
                            {"ring_every_ticks", c->ring_every_ticks},
                            {"waiting_words", c->waiting_words},
                            {"ringing_words", c->ringing_words},
                            {"ringing_light", c->ringing_light},
                            {"hull_words", c->hull_words},
                            {"hit_words", c->hit_words},
                            {"fight_words", c->fight_words},
                            {"collision_words", c->collision_words},
                            {"no_trade_words", c->no_trade_words},
                            {"seat_words", c->seat_words},
                            {"hang_up_words", c->hang_up_words},
                            {"pause_words", c->pause_words},
                            {"tap_words", c->tap_words},
                            {"holding_words", c->holding_words}};
    return out;
}

core::result<layout> talk_layout_from_json(const json& in, const std::string& file,
                                           const ui::colour_names* names) {
    layout_reader r(file, names);
    auto& base = r.base();
    layout out;
    const bool ok =
        base.keys(in, {"space",           "shape",
                       "scene",           "clear_colour",
                       "scene_colours",   "terrains",
                       "places",          "probe",
                       "arrangements",    "moves",
                       "sprites",         "choices",
                       "buttons",         "bar",
                       "button_area",     "scroll_up_at",
                       "scroll_down_at",  "window",
                       "window_colour",   "text_x",
                       "text_depth",      "centred_width",
                       "text_colour",     "left_label",
                       "right_label_x",   "right_label_dy",
                       "shadow",          "label_colour",
                       "label_shadow",    "lit_inset",
                       "choice_colour",   "choice_flash",
                       "arrow_colour",    "arrow_flash",
                       "more_above",      "more_below",
                       "buttons_picture", "label_font",
                       "right_label_dx",  "label_over_lit",
                       "captions",        "live_call"},
                  "") &&
        base.space(in, out.space, "") && r.point(in, "scene", out.scene, "") &&
        base.colour(in, "clear_colour", out.clear_colour, "") &&
        base.number(in, "scene_colours", 0, 256, out.scene_colours, "") &&
        base.number(in, "choices", 1, layout::most_choices, out.choice_count, "") &&
        base.number(in, "buttons", 1, layout::most_buttons, out.button_count, "") &&
        base.words(in, "buttons_picture", out.buttons_picture, "", false, true) &&
        base.number(in, "label_font", 0, 1, out.label_font, "") &&
        base.flag(in, "label_over_lit", out.label_over_lit, "") &&
        read_right_label_dx(r, in, out) && read_terrains(r, in, out) && read_places(r, in, out) &&
        r.point(in, "probe", out.probe, "") && read_moves(r, in, out) && read_sprites(r, in, out) &&
        r.fill(in, "bar", out.bar, "") && r.fill(in, "button_area", out.button_area, "") &&
        r.point(in, "scroll_up_at", out.scroll_up_at, "") &&
        r.point(in, "scroll_down_at", out.scroll_down_at, "") &&
        r.rect(in, "window", out.window, "") &&
        base.colour(in, "window_colour", out.window_colour, "") &&
        r.needed(in, "text_x", -far, far, out.text_x, "") &&
        r.needed(in, "text_depth", 0, far, out.text_depth, "") &&
        r.needed(in, "centred_width", 0, far, out.centred_width, "") &&
        r.colour(in, "text_colour", out.text_colour, "") &&
        r.point(in, "left_label", out.left_label, "") &&
        r.needed(in, "right_label_x", -far, far, out.right_label_x, "") &&
        r.needed(in, "right_label_dy", -far, far, out.right_label_dy, "") &&
        r.point(in, "shadow", out.shadow, "") &&
        r.colour(in, "label_colour", out.label_colour, "") &&
        r.colour(in, "label_shadow", out.label_shadow, "") &&
        r.point(in, "lit_inset", out.lit_inset, "") &&
        r.colour(in, "choice_colour", out.choice_colour, "") &&
        r.colour(in, "choice_flash", out.choice_flash, "") &&
        r.colour(in, "arrow_colour", out.arrow_colour, "") &&
        r.colour(in, "arrow_flash", out.arrow_flash, "") &&
        r.swap(in, "more_above", out.more_above, "") &&
        r.swap(in, "more_below", out.more_below, "") && read_captions(r, in, out) &&
        read_live_call(r, in, out);
    if (!ok)
        return std::unexpected(base.error());
    if (const auto place = far_off_place(out); !place.empty())
        return core::fail(core::errc::invalid,
                          core::tr("talk_layout_json.lies_more_than_spaces_size", {file, place}));
    return out;
}

core::result<std::optional<layout>> read_talk_layout(const vfs::vfs& files,
                                                     const ui::colour_names* names) {
    if (!files.exists(talk_layout_path))
        return std::optional<layout>{};
    const auto bytes = files.read(talk_layout_path);
    if (!bytes)
        return core::fail(bytes.error().code,
                          std::string(talk_layout_path) + ": " + bytes.error().message);
    const auto in = json::parse(bytes->begin(), bytes->end(), nullptr, false);
    if (in.is_discarded())
        return core::fail(
            core::errc::invalid,
            core::tr("talk_layout_json.not_json",
                     {std::string(talk_layout_path),
                      core::json_fault_note(std::string_view(
                          reinterpret_cast<const char*>(bytes->data()), bytes->size()))}));
    auto made = talk_layout_from_json(in, talk_layout_path, names);
    if (!made)
        return std::unexpected(made.error());
    return std::optional<layout>(std::move(*made));
}

} // namespace starspeed::games::supply
