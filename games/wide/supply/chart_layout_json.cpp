#include "games/wide/supply/chart_layout_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;
using screens::chart_layout;

constexpr int most = 4096; ///< the largest number of units a space has either way

/// Reads the parts of a chart's layout from its JSON, over what is there already.
class chart_reader {
public:
    chart_reader(const std::string& file, const ui::colour_names* names) : r_(file, names) {}

    sequence::json_reader& reader() { return r_; }

    /// `{"x", "y"}` at `key`, each from `low` to `high`.
    bool point(const json& in, std::string_view key, chart_layout::point& out,
               std::string_view where, int low = 0, int high = most - 1) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        const std::string here = join(where, key);
        return r_.keys(*at, {"x", "y"}, here) && r_.number(*at, "x", low, high, out.x, here) &&
               r_.number(*at, "y", low, high, out.y, here);
    }
    /// `{"x", "y", "width", "height"}` at `key`.
    bool area(const json& in, std::string_view key, chart_layout::area& out,
              std::string_view where) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        const std::string here = join(where, key);
        return r_.keys(*at, {"x", "y", "width", "height"}, here) && sides(*at, out, here);
    }
    /// The four sides of an area in `in`, which may hold other keys too.
    bool sides(const json& in, chart_layout::area& out, std::string_view where) {
        return r_.number(in, "x", 0, most - 1, out.x, where) &&
               r_.number(in, "y", 0, most - 1, out.y, where) &&
               r_.number(in, "width", 1, most, out.width, where) &&
               r_.number(in, "height", 1, most, out.height, where);
    }
    /// `{"x", "y", "colour"}` at `key`.
    bool label(const json& in, std::string_view key, chart_layout::label& out,
               std::string_view where) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        const std::string here = join(where, key);
        return r_.keys(*at, {"x", "y", "colour"}, here) &&
               r_.number(*at, "x", 0, most - 1, out.at.x, here) &&
               r_.number(*at, "y", 0, most - 1, out.at.y, here) &&
               colour(*at, "colour", out.colour, here);
    }
    /// `{"label": {"x", "y"}, "value": {"x", "y"}}` at `key`.
    bool row(const json& in, std::string_view key, chart_layout::row& out, std::string_view where) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        const std::string here = join(where, key);
        return r_.keys(*at, {"label", "value"}, here) && point(*at, "label", out.label, here) &&
               point(*at, "value", out.value, here);
    }
    /// A colour at `key`.
    bool colour(const json& in, std::string_view key, int& out, std::string_view where,
                bool needed = false) {
        return r_.colour(in, key, out, where, 0, needed);
    }
    /// The first of 32 palette entries at `key`.
    bool range(const json& in, std::string_view key, int& out, std::string_view where) {
        return r_.number(in, key, 0, 256 - 32, out, where);
    }
    /// `{"colours", "radius", "upper"}`.
    bool planet(const json& in, chart_layout::planet_look& out, std::string_view where) {
        if (!r_.keys(in, {"colours", "radius", "upper"}, where) ||
            !range(in, "colours", out.colours, where, true) ||
            !r_.number(in, "radius", 1, 255, out.radius, where, true))
            return false;
        out.upper.reset();
        if (in.contains("upper")) {
            int upper = 0;
            if (!range(in, "upper", upper, where))
                return false;
            out.upper = upper;
        }
        return true;
    }
    /// `[r, g, b]` at `key`, each from 0 to 255.
    bool rgb(const json& in, std::string_view key, std::array<std::uint8_t, 3>& out,
             std::string_view where) {
        const auto& v = in.at(key);
        if (!v.is_array() || v.size() != 3 || !std::ranges::all_of(v, [](const json& c) {
                return sequence::whole_between(c, 0, 255);
            }))
            return r_.fail(where, core::tr("chart_layout_json.must_three_whole_numbers_from",
                                           {std::string(key)}));
        for (std::size_t c = 0; c < 3; ++c)
            out[c] = static_cast<std::uint8_t>(v[c].get<int>());
        return true;
    }
    /// `{"from", "to", "middle"}`.
    bool star(const json& in, chart_layout::star_look& out, std::string_view where) {
        if (!r_.keys(in, {"from", "to", "middle"}, where))
            return false;
        for (const char* needed : {"from", "to"})
            if (!in.contains(needed))
                return r_.fail(where, core::tr("chart_layout_json.needed", {std::string(needed)}));
        out = {};
        if (!rgb(in, "from", out.from, where) || !rgb(in, "to", out.to, where))
            return false;
        if (in.contains("middle")) {
            std::array<std::uint8_t, 3> middle{};
            if (!rgb(in, "middle", middle, where))
                return false;
            out.middle = middle;
        }
        return true;
    }

    static std::string join(std::string_view where, std::string_view key) {
        return where.empty() ? std::string(key) : std::string(where) + "." + std::string(key);
    }

private:
    bool range(const json& in, std::string_view key, int& out, std::string_view where,
               bool needed) {
        return r_.number(in, key, 0, 256 - 32, out, where, needed);
    }

    sequence::json_reader r_;
};

/// Whether every place of `l` lies in its space (and each area wholly in it); the first that does
/// not is told to `r`.
bool check_places(const chart_layout& l, sequence::json_reader& r) {
    const int w = l.space.width, h = l.space.height;
    auto point_in = [&](const chart_layout::point& p, int across, int down, std::string_view name) {
        if (p.x >= 0 && p.x < across && p.y >= 0 && p.y < down)
            return true;
        return r.fail(name, core::tr("chart_layout_json.lies_outside",
                                     {std::to_string(across), std::to_string(down)}));
    };
    auto area_in = [&](const chart_layout::area& a, std::string_view name) {
        if (a.x >= 0 && a.y >= 0 && a.width > 0 && a.height > 0 && a.x + a.width <= w &&
            a.y + a.height <= h)
            return true;
        return r.fail(name, core::tr("chart_layout_json.does_not_lie_within_charts"));
    };
    const auto& i = l.information;
    const auto& p = l.plain;
    const std::initializer_list<std::pair<const chart_layout::point*, std::string_view>> places{
        {&l.cockpit, "cockpit"},
        {&l.bar, "bar"},
        {&l.fuel_required.at, "fuel_required"},
        {&l.fuel_onboard.at, "fuel_onboard"},
        {&i.picture, "information.picture"},
        {&i.star_kind.label, "information.star_kind.label"},
        {&i.star_kind.value, "information.star_kind.value"},
        {&i.base, "information.base"},
        {&i.planet_kind.label, "information.planet_kind.label"},
        {&i.planet_kind.value, "information.planet_kind.value"},
        {&i.temperature.label, "information.temperature.label"},
        {&i.temperature.value, "information.temperature.value"},
        {&i.atmosphere.label, "information.atmosphere.label"},
        {&i.atmosphere.value, "information.atmosphere.value"},
        {&i.deposit.label, "information.deposit.label"},
        {&i.deposit.value, "information.deposit.value"},
        {&p.title, "plain.title"},
        {&p.list, "plain.list"},
        {&p.help, "plain.help"}};
    for (const auto& [place, name] : places)
        if (!point_in(*place, w, h, name))
            return false;
    for (const auto& [place, name] : {std::pair{&p.fuel_required, "plain.fuel_required"},
                                      std::pair{&p.fuel_onboard, "plain.fuel_onboard"},
                                      std::pair{&p.distance, "plain.distance"}})
        if (*place && !point_in(**place, w, h, name))
            return false;
    if (l.map && !point_in(l.map->at, w, h, "map"))
        return false;
    if (!area_in(l.view, "view") || !area_in(l.below.at, "below"))
        return false;
    if (!point_in(l.centre, l.view.width, l.view.height, "centre"))
        return false;
    if (!point_in({l.below.middle, l.below.row_y}, l.below.at.width, l.below.at.height,
                  core::tr("chart_layout_json.below_middle_row_y")))
        return false;
    if (l.bar.x + l.bar_width > w)
        return r.fail("bar", core::tr("chart_layout_json.wider_than_charts_space"));
    if (p.list_bottom > h)
        return r.fail("plain.list", core::tr("chart_layout_json.bottom_lies_below_charts_space"));
    return true;
}

} // namespace

core::result<screens::chart_layout>
read_chart_layout(std::string_view text, const std::string& file, const ui::colour_names* names) {
    const auto in = json::parse(text, nullptr, false);
    chart_reader c(file, names);
    auto& r = c.reader();
    chart_layout l = screens::original_chart_layout();
    auto failed = [&]() -> core::result<chart_layout> { return std::unexpected(r.error()); };
    auto refuse = [&](std::string_view where, const std::string& why) {
        r.fail(where, why);
        return failed();
    };
    if (in.is_discarded())
        return core::fail(core::errc::invalid, core::tr("chart_layout_json.not_json",
                                                        {file, core::json_fault_note(text)}));
    if (!r.keys(in,
                {"space", "shape", "cockpit", "view", "centre", "bar", "fuel_required",
                 "fuel_onboard", "clear_colour", "marks", "below", "stars", "information", "plain",
                 "steps", "eye", "map", "mode"},
                ""))
        return failed();
    if (!r.space(in, l.space, "") || !c.point(in, "cockpit", l.cockpit, "") ||
        !c.area(in, "view", l.view, "") || !c.point(in, "centre", l.centre, "") ||
        !c.label(in, "fuel_required", l.fuel_required, "") ||
        !c.label(in, "fuel_onboard", l.fuel_onboard, "") ||
        !c.colour(in, "clear_colour", l.clear_colour, ""))
        return failed();
    if (const auto bar = in.find("bar"); bar != in.end()) {
        if (!r.keys(*bar, {"x", "y", "width", "colour"}, "bar") ||
            !r.number(*bar, "x", 0, most - 1, l.bar.x, "bar") ||
            !r.number(*bar, "y", 0, most - 1, l.bar.y, "bar") ||
            !r.number(*bar, "width", 1, most, l.bar_width, "bar") ||
            !c.colour(*bar, "colour", l.bar_colour, "bar"))
            return failed();
    }
    if (const auto marks = in.find("marks"); marks != in.end()) {
        if (!r.keys(*marks, {"course", "track", "ship", "start", "chosen", "adrift", "box_half"},
                    "marks") ||
            !c.colour(*marks, "course", l.course_colour, "marks") ||
            !c.colour(*marks, "track", l.track_colour, "marks") ||
            !c.colour(*marks, "ship", l.ship_box, "marks") ||
            !c.colour(*marks, "start", l.start_box, "marks") ||
            !c.colour(*marks, "chosen", l.chosen_box, "marks") ||
            !r.number(*marks, "box_half", 0, 64, l.box_half, "marks"))
            return failed();
        if (marks->contains("adrift")) {
            int colour = 0;
            if (!c.colour(*marks, "adrift", colour, "marks"))
                return failed();
            l.adrift_mark = colour;
        }
    }
    if (const auto below = in.find("below"); below != in.end()) {
        auto& b = l.below;
        const std::string w = "below";
        if (!r.keys(*below,
                    {"x", "y", "width", "height", "middle", "row_y", "span", "span_step",
                     "star_gap", "planet_step", "planet_offset", "star_radius", "star_colours",
                     "light", "planets", "other_planet"},
                    w))
            return failed();
        // (The piece's place is given whole, or not at all.)
        if (below->contains("x") || below->contains("y") || below->contains("width") ||
            below->contains("height")) {
            for (const char* side : {"x", "y", "width", "height"})
                if (!below->contains(side))
                    return refuse(w,
                                  core::tr("chart_layout_json.needed_others", {std::string(side)}));
            if (!c.sides(*below, b.at, w))
                return failed();
        }
        for (const auto& [key, into, low, high] :
             {std::tuple{"middle", &b.middle, 0, most - 1},
              std::tuple{"row_y", &b.row_y, 0, most - 1}, std::tuple{"span", &b.span, -most, most},
              std::tuple{"span_step", &b.span_step, -most, most},
              std::tuple{"star_gap", &b.star_gap, -most, most},
              std::tuple{"planet_step", &b.planet_step, -most, most},
              std::tuple{"planet_offset", &b.planet_offset, -most, most},
              std::tuple{"star_radius", &b.star_radius, 1, 255},
              std::tuple{"light", &b.light, 0, 65535}})
            if (!r.number(*below, key, low, high, *into, w))
                return failed();
        if (!c.range(*below, "star_colours", b.star_colours, w))
            return failed();
        if (const auto planets = below->find("planets"); planets != below->end()) {
            if (!planets->is_array() || planets->empty() || planets->size() > 256)
                return refuse(w, core::tr("chart_layout_json.planets_must_list_1_256"));
            b.planets.assign(planets->size(), {});
            for (std::size_t k = 0; k < planets->size(); ++k)
                if (!c.planet((*planets)[k], b.planets[k], w + ".planets." + std::to_string(k)))
                    return failed();
        }
        if (const auto other = below->find("other_planet"); other != below->end())
            if (!c.planet(*other, b.other_planet, w + ".other_planet"))
                return failed();
    }
    if (const auto stars = in.find("stars"); stars != in.end()) {
        if (!stars->is_array() || stars->empty() || stars->size() > 256)
            return refuse("", core::tr("chart_layout_json.stars_must_list_1_256"));
        l.stars.assign(stars->size(), {});
        for (std::size_t k = 0; k < stars->size(); ++k)
            if (!c.star((*stars)[k], l.stars[k], "stars." + std::to_string(k)))
                return failed();
    }
    if (const auto info = in.find("information"); info != in.end()) {
        auto& i = l.information;
        const std::string w = "information";
        if (!r.keys(*info,
                    {"clear_colour", "colour", "shadow_colour", "shadow", "picture", "star_kind",
                     "base", "planet_kind", "temperature", "atmosphere", "deposit"},
                    w) ||
            !c.colour(*info, "clear_colour", i.clear_colour, w) ||
            !c.colour(*info, "colour", i.colour, w) ||
            !c.colour(*info, "shadow_colour", i.shadow_colour, w) ||
            !c.point(*info, "shadow", i.shadow, w, -16, 16) ||
            !c.point(*info, "picture", i.picture, w) ||
            !c.row(*info, "star_kind", i.star_kind, w) || !c.point(*info, "base", i.base, w) ||
            !c.row(*info, "planet_kind", i.planet_kind, w) ||
            !c.row(*info, "temperature", i.temperature, w) ||
            !c.row(*info, "atmosphere", i.atmosphere, w) || !c.row(*info, "deposit", i.deposit, w))
            return failed();
    }
    if (const auto plain = in.find("plain"); plain != in.end()) {
        auto& p = l.plain;
        const std::string w = "plain";
        if (!r.keys(*plain,
                    {"title", "list", "help", "chosen_mark", "other_mark", "fuel_required",
                     "fuel_onboard", "distance", "warning_colour"},
                    w) ||
            !r.words(*plain, "chosen_mark", p.chosen_mark, w) ||
            !r.words(*plain, "other_mark", p.other_mark, w))
            return failed();
        // The journey's lines: each is told only where the layout places it, `x` and `y` both
        // given.
        for (const auto& [key, into] :
             {std::pair{"fuel_required", &p.fuel_required},
              std::pair{"fuel_onboard", &p.fuel_onboard}, std::pair{"distance", &p.distance}}) {
            const auto it = plain->find(key);
            if (it == plain->end())
                continue;
            const std::string here = w + "." + key;
            chart_layout::point at;
            if (!r.keys(*it, {"x", "y"}, here) ||
                !r.number(*it, "x", 0, most - 1, at.x, here, true) ||
                !r.number(*it, "y", 0, most - 1, at.y, here, true))
                return failed();
            *into = at;
        }
        if (plain->contains("warning_colour")) {
            int entry = 0;
            if (!c.colour(*plain, "warning_colour", entry, w))
                return failed();
            p.warning_colour = entry;
        }
        for (const auto& [key, at, words] : {std::tuple{"title", &p.title, &p.title_words},
                                             std::tuple{"help", &p.help, &p.help_words}}) {
            const auto it = plain->find(key);
            if (it == plain->end())
                continue;
            const std::string here = w + "." + key;
            if (!r.keys(*it, {"x", "y", "words"}, here) ||
                !r.number(*it, "x", 0, most - 1, at->x, here) ||
                !r.number(*it, "y", 0, most - 1, at->y, here) ||
                !r.words(*it, "words", *words, here))
                return failed();
        }
        if (const auto list = plain->find("list"); list != plain->end()) {
            const std::string here = w + ".list";
            if (!r.keys(*list, {"x", "y", "bottom", "step"}, here) ||
                !r.number(*list, "x", 0, most - 1, p.list.x, here) ||
                !r.number(*list, "y", 0, most - 1, p.list.y, here) ||
                !r.number(*list, "bottom", 0, most, p.list_bottom, here) ||
                !r.number(*list, "step", 0, most, p.list_step, here))
                return failed();
        }
    }
    if (const auto steps = in.find("steps"); steps != in.end()) {
        const std::string w = "steps";
        if (!r.keys(*steps, {"key_turn", "key_zoom", "pointer_turn", "body_motion", "spin"}, w) ||
            !r.number(*steps, "spin", 0, 65535, l.spin, w) ||
            !r.number(*steps, "key_turn", 0, 65535, l.key_turn, w) ||
            !r.number(*steps, "key_zoom", 0, 32767, l.key_zoom, w) ||
            !r.number(*steps, "pointer_turn", 0, 65535, l.pointer_turn, w) ||
            !r.number(*steps, "body_motion", 0, most, l.body_motion, w))
            return failed();
    }
    if (const auto eye = in.find("eye"); eye != in.end()) {
        const std::string w = "eye";
        if (!r.keys(*eye, {"yaw", "pitch", "zoom", "lens", "at"}, w) ||
            !r.number(*eye, "yaw", 0, 65535, l.eye.yaw, w) ||
            !r.number(*eye, "pitch", 0, 65535, l.eye.pitch, w) ||
            !r.number(*eye, "lens", 1, 1024, l.eye.lens, w))
            return failed();
        if (eye->contains("zoom")) {
            int zoom = 0;
            if (!r.number(*eye, "zoom", -32768, -1, zoom, w))
                return failed();
            l.eye.zoom = zoom;
        }
        if (const auto at = eye->find("at"); at != eye->end()) {
            if (!at->is_array() || at->size() != 3 || !std::ranges::all_of(*at, [](const json& v) {
                    return sequence::whole_between(v, -16384, 16383);
                }))
                return refuse(w, core::tr("chart_layout_json.must_three_whole_numbers_from_16384"));
            for (std::size_t k = 0; k < 3; ++k)
                l.eye.at[k] = (*at)[k].get<int>();
        }
    }
    if (const auto map = in.find("map"); map != in.end()) {
        const std::string w = "map";
        auto& m = l.map.emplace();
        if (!r.keys(*map,
                    {"picture", "full_colour", "x", "y", "names", "title_colour", "help_colour",
                     "pointer", "dots", "tide", "dim", "dial"},
                    w) ||
            !r.words(*map, "picture", m.picture, w, !map->contains("full_colour"), true) ||
            !r.words(*map, "full_colour", m.full_colour, w, false, true) ||
            !r.number(*map, "x", 0, most - 1, m.at.x, w) ||
            !r.number(*map, "y", 0, most - 1, m.at.y, w))
            return failed();
        // (One in full colour with nothing under it is the map's picture itself.)
        if (m.picture.empty())
            m.picture = std::exchange(m.full_colour, {});
        for (const auto& [key, into] :
             {std::pair{"title_colour", &m.title_colour}, std::pair{"help_colour", &m.help_colour}})
            if (map->contains(key)) {
                int entry = 0;
                if (!c.colour(*map, key, entry, w))
                    return failed();
                *into = entry;
            }
        if (const auto names = map->find("names"); names != map->end()) {
            const std::string here = w + ".names";
            m.names = decltype(m.names)::value_type{};
            auto& n = *m.names;
            if (!r.keys(*names, {"dx", "dy", "colour", "chosen_colour"}, here) ||
                !r.number(*names, "dx", -most, most, n.offset.x, here) ||
                !r.number(*names, "dy", -most, most, n.offset.y, here) ||
                !c.colour(*names, "colour", n.colour, here, true) ||
                !c.colour(*names, "chosen_colour", n.chosen_colour, here, true))
                return failed();
        }
        if (const auto pointer = map->find("pointer"); pointer != map->end()) {
            const std::string here = w + ".pointer";
            m.pointer = decltype(m.pointer)::value_type{};
            auto& p = *m.pointer;
            if (!r.keys(*pointer, {"colour", "reach", "size"}, here) ||
                !r.number(*pointer, "reach", 1, most, p.reach, here) ||
                !r.number(*pointer, "size", 1, most, p.size, here))
                return failed();
            if (pointer->contains("colour")) {
                int entry = 0;
                if (!c.colour(*pointer, "colour", entry, here))
                    return failed();
                p.colour = entry;
            }
        }
        if (const auto dots = map->find("dots"); dots != map->end()) {
            const std::string here = w + ".dots";
            m.dots = decltype(m.dots)::value_type{};
            auto& d = *m.dots;
            if (!r.keys(*dots, {"colour", "radius"}, here) ||
                !r.number(*dots, "radius", 1, 64, d.radius, here))
                return failed();
            if (dots->contains("colour")) {
                int entry = 0;
                if (!c.colour(*dots, "colour", entry, here))
                    return failed();
                d.colour = entry;
            }
        }
        if (const auto tide = map->find("tide"); tide != map->end()) {
            const std::string here = w + ".tide";
            m.tide = chart_layout::map_look::tide_look{};
            auto& t = *m.tide;
            if (!r.keys(*tide, {"colour", "spacing", "picture"}, here) ||
                !c.colour(*tide, "colour", t.colour, here, true) ||
                !r.number(*tide, "spacing", 2, 256, t.spacing, here) ||
                (tide->contains("picture") &&
                 !r.words(*tide, "picture", t.picture, here, true, true)))
                return failed();
        }
        if (const auto dim = map->find("dim"); dim != map->end()) {
            const std::string here = w + ".dim";
            m.dim = chart_layout::map_look::dim_look{};
            auto& d = *m.dim;
            if (!r.keys(*dim, {"picture", "full_colour", "reach"}, here) ||
                !r.words(*dim, "picture", d.picture, here, !dim->contains("full_colour"), true) ||
                !r.words(*dim, "full_colour", d.full_colour, here, false, true) ||
                !r.number(*dim, "reach", 1, most, d.reach, here))
                return failed();
            if (d.picture.empty())
                d.picture = std::exchange(d.full_colour, {});
        }
        if (const auto dial = map->find("dial"); dial != map->end()) {
            const std::string here = w + ".dial";
            m.dial = chart_layout::map_look::dial_look{};
            auto& d = *m.dial;
            if (!r.keys(*dial, {"x", "y", "sheet", "frame", "frames", "columns", "source", "full"},
                        here) ||
                !r.number(*dial, "x", 0, most - 1, d.at.x, here, true) ||
                !r.number(*dial, "y", 0, most - 1, d.at.y, here, true) ||
                !r.words(*dial, "sheet", d.sheet, here, true, true) ||
                !r.number(*dial, "frames", 2, 1024, d.frames, here, true) ||
                !r.number(*dial, "full", 1, 65535, d.full, here, true))
                return failed();
            const auto frame = dial->find("frame");
            if (frame == dial->end() || !frame->is_array() || frame->size() != 2 ||
                !std::ranges::all_of(
                    *frame, [](const json& v) { return sequence::whole_between(v, 1, 1024); }))
                return refuse(here, core::tr("chart_layout_json.frame_must_two_whole_numbers"));
            d.frame_w = (*frame)[0].get<int>(), d.frame_h = (*frame)[1].get<int>();
            d.columns = d.frames;
            if (dial->contains("columns") &&
                !r.number(*dial, "columns", 1, d.frames, d.columns, here))
                return failed();
            const auto source = dial->find("source");
            if (source == dial->end() || !source->is_string() ||
                source->get<std::string>() != "ebb_days")
                return refuse(here, core::tr("chart_layout_json.source_must_ebb_days_day"));
            d.source = chart_layout::map_look::dial_look::source_kind::ebb_days;
            if (d.at.x + d.frame_w > l.space.width || d.at.y + d.frame_h > l.space.height)
                return refuse(here, core::tr("chart_layout_json.does_not_lie_within_charts"));
        }
    }
    if (const auto mode = in.find("mode"); mode != in.end()) {
        const std::string name = mode->is_string() ? mode->get<std::string>() : std::string();
        if (name == "plain")
            l.mode = chart_layout::mode_kind::plain;
        else if (name == "map")
            l.mode = chart_layout::mode_kind::map;
        else if (name == "space")
            l.mode = chart_layout::mode_kind::space;
        else if (name == "cockpit")
            l.mode = chart_layout::mode_kind::cockpit;
        else
            return refuse("mode", core::tr("chart_layout_json.must_plain_map_space_cockpit"));
        if (*l.mode == chart_layout::mode_kind::map && !l.map)
            return refuse("mode", core::tr("chart_layout_json.map_layout_has_no_map"));
        if (*l.mode == chart_layout::mode_kind::space && !l.map)
            return refuse("mode", core::tr("chart_layout_json.space_layout_has_no_map"));
    }
    if (!check_places(l, r))
        return failed();
    return l;
}

} // namespace starspeed::games::supply
