#include "games/common/screens/cockpit_layout_json.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

namespace {

using json = nlohmann::json;

/// The most units a cockpit's space may have each way.
constexpr int most_units = 4096;
/// The stars' field is kept in 64ths of a unit in 16 bits: at most this many units each way.
constexpr int most_star_field = 511;
constexpr int most_star_spread = 8; ///< the most times as far from the middle a star is drawn
constexpr int most_sky_stars = 4096,
              most_dust = 512; ///< the most stars of a sky and specks of dust
/// The most stars a view may have (the starfield's capacity), missiles to a row of the crosses, and
/// the farthest the radar may see.
constexpr int most_gun_wait = 32767,
              most_speed = 32767; ///< the largest `meter.full`, `slider.full`
constexpr int most_eye = 8192; ///< the farthest the eye may be from the ship's centre, each way
constexpr int starfield_capacity = 64, most_missiles_per_row = 16, most_radar_range = 32767;

/// Reads one file's values, keeping the first thing that is wrong.
class reader {
public:
    explicit reader(std::string_view file) : file_(file) {}

    /// Notes what is wrong at `where` (the first only); returns false.
    bool fail(const std::string& where, const std::string& why) {
        if (!error_)
            error_ = file_ + ": " + (where.empty() ? std::string() : where + ": ") + why;
        return false;
    }
    bool ok() const { return !error_; }
    const std::string& error() const { return *error_; }

    /// Whether `in` is an object with no keys but `known`.
    bool keys(const json& in, std::initializer_list<std::string_view> known,
              const std::string& where) {
        return keys(in, std::span<const std::string_view>(known.begin(), known.size()), where);
    }
    bool keys(const json& in, std::span<const std::string_view> known, const std::string& where) {
        if (!in.is_object())
            return fail(where, "must be an object");
        for (const auto& [key, value] : in.items())
            if (std::ranges::find(known, std::string_view(key)) == known.end())
                return fail(where, "there is nothing called '" + key + "'");
        return true;
    }
    /// A whole number from `low` to `high` at `key` into `out`, if the key is there.
    bool number(const json& in, std::string_view key, int low, int high, int& out,
                const std::string& where) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        if (!whole(*at, low, high))
            return fail(where, "'" + std::string(key) + "' must be a whole number from " +
                                   std::to_string(low) + " to " + std::to_string(high));
        out = at->get<int>();
        return true;
    }
    /// A palette entry at `key`.
    bool colour(const json& in, std::string_view key, std::uint8_t& out, const std::string& where) {
        int value = out;
        if (!number(in, key, 0, 255, value, where))
            return false;
        out = static_cast<std::uint8_t>(value);
        return true;
    }
    /// Two whole numbers at `key`, each from `low` to `high`.
    bool pair(const json& in, std::string_view key, int low, int high, int& a, int& b,
              const std::string& where) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        if (!at->is_array() || at->size() != 2 || !whole((*at)[0], low, high) ||
            !whole((*at)[1], low, high))
            return fail(where, "'" + std::string(key) + "' must be two whole numbers, each from " +
                                   std::to_string(low) + " to " + std::to_string(high));
        a = (*at)[0].get<int>(), b = (*at)[1].get<int>();
        return true;
    }
    /// A rectangle at `key`: `x`, `y`, `w` and `h`, each a whole number (sizes from 1). `more`
    /// are the other keys its object may have (the caller reads them).
    bool rect(const json& in, std::string_view key, cockpit_rect& out, const std::string& where,
              std::initializer_list<std::string_view> more = {}) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        const std::string here = where.empty() ? std::string(key) : where + "." + std::string(key);
        std::vector<std::string_view> known{"x", "y", "w", "h"};
        known.insert(known.end(), more.begin(), more.end());
        return keys(*at, known, here) && number(*at, "x", 0, most_units, out.x, here) &&
               number(*at, "y", 0, most_units, out.y, here) &&
               number(*at, "w", 1, most_units, out.w, here) &&
               number(*at, "h", 1, most_units, out.h, here);
    }
    /// A piece cut from a picture at `key`: `cut` (x and y) and `x`.
    bool cut(const json& in, std::string_view key, cockpit_cut& out, const std::string& where) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        const std::string here = where.empty() ? std::string(key) : where + "." + std::string(key);
        return keys(*at, {"cut", "x"}, here) &&
               pair(*at, "cut", 0, most_units, out.cut_x, out.cut_y, here) &&
               number(*at, "x", 0, most_units, out.x, here);
    }

private:
    static bool whole(const json& value, long long low, long long high) {
        if (value.is_number_unsigned())
            return value.get<unsigned long long>() <= static_cast<unsigned long long>(high) &&
                   (low <= 0 ||
                    value.get<unsigned long long>() >= static_cast<unsigned long long>(low));
        return value.is_number_integer() && value.get<long long>() >= low &&
               value.get<long long>() <= high;
    }

    std::string file_;
    std::optional<std::string> error_;
};

/// Whether `r` lies inside a space `w` x `h`.
bool inside(const cockpit_rect& r, int w, int h) {
    return r.x >= 0 && r.y >= 0 && r.w >= 1 && r.h >= 1 && r.x + r.w <= w && r.y + r.h <= h;
}

bool read_missile(reader& in, const json& at, cockpit_layout::missile_place& m) {
    const std::string w = "missile";
    if (!in.keys(at,
                 {"view_h", "radar", "flash_colour", "gauges", "gauges_max_y", "piece_base",
                  "piece", "filler", "filler_colour", "hull", "speed", "charge", "dark_bar",
                  "system_name", "name_colours"},
                 w))
        return false;
    if (!in.number(at, "view_h", 1, most_units, m.view_h, w) ||
        !in.pair(at, "radar", 0, most_units, m.radar_x, m.radar_y, w) ||
        !in.colour(at, "flash_colour", m.flash_colour, w) || !in.rect(at, "gauges", m.gauges, w) ||
        !in.number(at, "gauges_max_y", 0, most_units, m.gauges_max_y, w) ||
        !in.number(at, "piece_base", -most_units, most_units, m.piece_base, w) ||
        !in.pair(at, "piece", 1, most_units, m.piece_w, m.piece_h, w) ||
        !in.rect(at, "filler", m.filler, w) ||
        !in.colour(at, "filler_colour", m.filler_colour, w) || !in.cut(at, "hull", m.hull, w) ||
        !in.cut(at, "speed", m.speed, w) || !in.cut(at, "charge", m.charge, w) ||
        !in.rect(at, "system_name", m.system_name, w))
        return false;
    if (const auto bars = at.find("dark_bar"); bars != at.end()) {
        if (!bars->is_array() || bars->size() != m.dark_bar.size())
            return in.fail(w, "'dark_bar' must be two pairs of palette entries, each [from, to]");
        for (std::size_t i = 0; i < m.dark_bar.size(); ++i) {
            const json pair_of = json::object({{"p", (*bars)[i]}});
            int from = 0, to = 0;
            if (!in.pair(pair_of, "p", 0, 255, from, to,
                         w + ".dark_bar[" + std::to_string(i) + "]"))
                return false;
            m.dark_bar[i] = {static_cast<std::uint8_t>(from), static_cast<std::uint8_t>(to)};
        }
    }
    int name = m.name_colour, shadow = m.name_shadow;
    if (!in.pair(at, "name_colours", 0, 255, name, shadow, w))
        return false;
    m.name_colour = static_cast<std::uint8_t>(name),
    m.name_shadow = static_cast<std::uint8_t>(shadow);
    return true;
}

/// The names a bar's `source` may take, in the order of `bar_source`.
constexpr std::array<std::string_view, 8> bar_source_names{
    "gauge", "power", "shield_front", "shield_back", "drive", "plating", "fuel", "item"};

/// Whether `id` is a plain id of an item: letters, digits, '_' and '-', not empty.
bool plain_id(const std::string& id) {
    return !id.empty() && id.size() <= cockpit_bar::most_item &&
           std::ranges::all_of(id, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '_' || c == '-';
           });
}

/// Reads `lights`: how the panels' lights are painted.
bool read_lights(reader& in, const json& at, cockpit_layout::light_paint& out) {
    const std::string w = "lights";
    if (!in.keys(at, {"fill", "colours"}, w))
        return false;
    if (const auto fill = at.find("fill"); fill != at.end()) {
        if (!fill->is_boolean())
            return in.fail(w, "'fill' must be true or false");
        out.fill = fill->get<bool>();
    }
    if (const auto colours = at.find("colours"); colours != at.end()) {
        if (!colours->is_array() || colours->size() != 4)
            return in.fail(w, "'colours' must be four palette entries");
        std::array<std::uint8_t, 4> entries{};
        for (std::size_t i = 0; i < 4; ++i) {
            int value = 0;
            if (!in.number(json::object({{"c", (*colours)[i]}}), "c", 0, 255, value,
                           w + ".colours[" + std::to_string(i) + "]"))
                return false;
            entries[i] = static_cast<std::uint8_t>(value);
        }
        out.colours = entries;
    }
    return true;
}

/// Reads `bars`: the bars on the panel that show the ship's readings.
bool read_bars(reader& in, const json& at, cockpit_layout& l) {
    if (!at.is_array() || at.size() > cockpit_bar::most)
        return in.fail("", "'bars' must be a list of at most " + std::to_string(cockpit_bar::most) +
                               " bars");
    for (std::size_t i = 0; i < at.size(); ++i) {
        const std::string w = "bars[" + std::to_string(i) + "]";
        const auto& one = at[i];
        if (!in.keys(
                one,
                {"area", "grows", "source", "index", "item", "full", "colour", "back", "frame"}, w))
            return false;
        cockpit_bar bar;
        if (!one.contains("area") || !one.contains("source"))
            return in.fail(w, "'area' and 'source' are needed");
        if (!in.rect(one, "area", bar.area, w))
            return false;
        const auto& name = one["source"];
        const std::string wanted = name.is_string() ? name.get<std::string>() : std::string();
        const auto found = std::ranges::find(bar_source_names, std::string_view(wanted));
        if (found == bar_source_names.end())
            return in.fail(w, "'source' must be one of gauge, power, shield_front, shield_back, "
                              "drive, plating, fuel and item");
        bar.from = static_cast<bar_source>(found - bar_source_names.begin());
        if (const auto grows = one.find("grows"); grows != one.end()) {
            if (*grows == "up")
                bar.upright = true;
            else if (*grows != "right")
                return in.fail(w, "'grows' must be \"up\" or \"right\"");
        }
        for (const char* key : {"colour", "back"})
            if (!one.contains(key))
                return in.fail(w, std::string("'") + key +
                                      "' is needed: the palette entry of the " +
                                      (key[0] == 'c' ? "lit part" : "rest of the bar"));
        bar.full = bar.from == bar_source::fuel ? 500 : 0;
        if (!in.number(one, "index", 0, 63, bar.index, w) ||
            !in.number(one, "full", 1, 32767, bar.full, w) ||
            !in.colour(one, "colour", bar.colour, w) || !in.colour(one, "back", bar.back, w))
            return false;
        if (bar.full < 1)
            return in.fail(w, "'full' is needed: the reading at which the bar is full");
        if (const auto frame = one.find("frame"); frame != one.end()) {
            std::uint8_t entry = 0;
            if (!in.colour(one, "frame", entry, w))
                return false;
            bar.frame = entry;
        }
        if (bar.from == bar_source::item) {
            const auto item = one.find("item");
            if (item == one.end() || !item->is_string() || !plain_id(item->get<std::string>()))
                return in.fail(w, "'item' must be the plain id of an item (up to " +
                                      std::to_string(cockpit_bar::most_item) +
                                      " letters, digits, '_' and '-')");
            const auto id = item->get<std::string>();
            std::ranges::copy(id, bar.item.begin());
        } else if (one.contains("item")) {
            return in.fail(w, "'item' is for a bar whose source is item");
        }
        l.bars[i] = bar;
    }
    l.bar_count = static_cast<int>(at.size());
    return true;
}

/// The `colours` (palette entries) and `rgb` (a colour for each) of a layer at `at`.
bool read_layer_colours(reader& in, const json& at, layer_colours& out, const std::string& where) {
    if (const auto c = at.find("colours"); c != at.end()) {
        if (!c->is_array() || c->empty() ||
            c->size() > static_cast<std::size_t>(layer_colours::most))
            return in.fail(where, "'colours' must be from 1 to " +
                                      std::to_string(layer_colours::most) +
                                      " palette entries, as an array");
        out.count = 0;
        for (const auto& entry : *c) {
            if (!entry.is_number_integer() || entry.get<long long>() < 0 ||
                entry.get<long long>() > 255)
                return in.fail(where, "'colours' must be palette entries from 0 to 255");
            out.entries[static_cast<std::size_t>(out.count++)] = entry.get<std::uint8_t>();
        }
    }
    if (const auto c = at.find("rgb"); c != at.end()) {
        if (out.count == 0 || !c->is_array() || c->size() != static_cast<std::size_t>(out.count))
            return in.fail(where, "'rgb' must be one [red, green, blue] for each of 'colours'");
        for (std::size_t i = 0; i < c->size(); ++i) {
            const auto& one = (*c)[i];
            if (!one.is_array() || one.size() != 3)
                return in.fail(where, "'rgb' must be one [red, green, blue] for each of 'colours'");
            for (std::size_t k = 0; k < 3; ++k) {
                if (!one[k].is_number_integer() || one[k].get<long long>() < 0 ||
                    one[k].get<long long>() > 255)
                    return in.fail(where, "'rgb' values must be whole numbers from 0 to 255");
                out.rgb[i][k] = one[k].get<std::uint8_t>();
            }
        }
        out.has_rgb = true;
    }
    return true;
}

/// The sky and the dust, where the record has them.
bool read_sky_and_dust(reader& in, const json& at, cockpit_layout& l) {
    if (const auto sky = at.find("sky"); sky != at.end()) {
        auto& s = l.sky;
        if (!in.keys(*sky, {"stars", "seed", "bright", "band", "stretch", "colours", "rgb"},
                     "sky") ||
            !in.number(*sky, "stars", 0, most_sky_stars, s.stars, "sky") ||
            !in.number(*sky, "seed", 0, 65535, s.seed, "sky") ||
            !in.number(*sky, "bright", 0, 20, s.bright, "sky") ||
            !in.number(*sky, "band", 0, 100, s.band, "sky") ||
            !in.number(*sky, "stretch", 0, 100, s.stretch, "sky") ||
            !read_layer_colours(in, *sky, s.colours, "sky"))
            return false;
    }
    if (const auto dust = at.find("dust"); dust != at.end()) {
        auto& d = l.dust;
        if (!in.keys(*dust, {"count", "box", "near", "trail", "drive_speed", "colours", "rgb"},
                     "dust") ||
            !in.number(*dust, "count", 0, most_dust, d.count, "dust") ||
            !in.number(*dust, "box", 64, 4096, d.box, "dust") ||
            !in.number(*dust, "near", 8, 1024, d.near, "dust") ||
            !in.number(*dust, "trail", 0, 100, d.trail, "dust") ||
            !in.number(*dust, "drive_speed", 100, 2000, d.drive_speed, "dust") ||
            !read_layer_colours(in, *dust, d.colours, "dust"))
            return false;
    }
    // (The star tables' colours are the original games' own entries and mean nothing in a pack's
    // palette: a sky, or dust with no sky to take them from, must say which entries it draws in.)
    if (l.sky.stars > 0 && l.sky.colours.count == 0)
        return in.fail("sky",
                       "a sky with stars needs 'colours': the palette entries it is drawn in");
    if (l.dust.count > 0 && l.dust.colours.count == 0 && l.sky.colours.count == 0)
        return in.fail("dust", "dust needs 'colours' (or a sky with 'colours' to take them from)");
    return true;
}

bool read_all(reader& in, const json& at, cockpit_layout& l) {
    if (!in.keys(at, {"space",         "shape",
                      "window",        "star_field",
                      "radar",         "display",
                      "hull_bar",      "message",
                      "meter",         "crosses",
                      "slider",        "fuel",
                      "glow_first",    "sight_colour",
                      "glare_colour",  "doors",
                      "missile",       "plain",
                      "stars",         "radar_ranges",
                      "blink_entries", "missiles_per_row",
                      "star_spread",   "focal",
                      "lights",        "bars",
                      "streak",        "sky",
                      "dust",          "eye"},
                 ""))
        return false;
    if (!in.pair(at, "space", 16, most_units, l.space.width, l.space.height, ""))
        return false;
    if (const auto shape = at.find("shape"); shape != at.end()) {
        if (*shape == "tall")
            l.space.shape = core::layout_space::pixel_shape::tall;
        else if (*shape == "square")
            l.space.shape = core::layout_space::pixel_shape::square;
        else
            return in.fail("", "'shape' must be \"tall\" or \"square\"");
    }
    if (!in.rect(at, "window", l.window, "") ||
        !in.pair(at, "star_field", 1, most_star_field, l.star_field_w, l.star_field_h, "") ||
        !in.rect(at, "radar", l.radar, "") || !in.rect(at, "display", l.display, "") ||
        !in.rect(at, "meter", l.meter, "", {"full"}) || !in.rect(at, "crosses", l.crosses, "") ||
        !in.number(at, "glow_first", 0, 251, l.glow_first, "") ||
        !in.colour(at, "sight_colour", l.sight_colour, "") ||
        !in.colour(at, "glare_colour", l.glare_colour, "") ||
        !in.pair(at, "doors", -most_units, most_units, l.doors_x, l.doors_y, ""))
        return false;
    if (const auto m = at.find("meter");
        m != at.end() && !in.number(*m, "full", 0, most_gun_wait, l.meter_full, "meter"))
        return false;
    if (!in.number(at, "stars", 1, starfield_capacity, l.stars, "") ||
        !in.number(at, "star_spread", 1, most_star_spread, l.star_spread, "") ||
        !in.number(at, "focal", 64, 4096, l.focal, "") ||
        !in.number(at, "missiles_per_row", 1, most_missiles_per_row, l.missiles_per_row, ""))
        return false;
    if (const auto streak = at.find("streak"); streak != at.end()) {
        if (!in.keys(*streak, {"sublight", "light"}, "streak") ||
            !in.number(*streak, "sublight", 0, 100, l.streak_sublight, "streak") ||
            !in.number(*streak, "light", 0, 100, l.streak_light, "streak"))
            return false;
    }
    if (const auto eye = at.find("eye"); eye != at.end()) {
        if (!in.keys(*eye, {"x", "y", "z"}, "eye") ||
            !in.number(*eye, "x", -most_eye, most_eye, l.eye.x, "eye") ||
            !in.number(*eye, "y", -most_eye, most_eye, l.eye.y, "eye") ||
            !in.number(*eye, "z", -most_eye, most_eye, l.eye.z, "eye"))
            return false;
    }
    if (!read_sky_and_dust(in, at, l))
        return false;
    if (const auto r = at.find("radar_ranges"); r != at.end()) {
        std::array<int, 3> ranges{};
        if (!r->is_array() || r->size() != 3)
            return in.fail("", "'radar_ranges' must be three whole numbers, nearest first");
        for (std::size_t i = 0; i < 3; ++i) {
            const auto& value = (*r)[i];
            if (!value.is_number_integer() || value.get<long long>() < 1 ||
                value.get<long long>() > most_radar_range)
                return in.fail("", "'radar_ranges' must be three whole numbers from 1 to " +
                                       std::to_string(most_radar_range) +
                                       ", each further than the last");
            ranges[i] = value.get<int>();
        }
        l.radar_ranges = ranges;
    }
    if (const auto b = at.find("blink_entries"); b != at.end()) {
        if (!in.keys(*b, {"flash", "pulse", "amber", "blue"}, "blink_entries") ||
            !in.number(*b, "flash", 0, 255, l.blink[0], "blink_entries") ||
            !in.number(*b, "pulse", 0, 255, l.blink[1], "blink_entries") ||
            !in.number(*b, "amber", 0, 255, l.blink[2], "blink_entries") ||
            !in.number(*b, "blue", 0, 255, l.blink[3], "blink_entries"))
            return false;
    }
    if (const auto h = at.find("hull_bar"); h != at.end()) {
        auto& b = l.hull_bar;
        if (!in.keys(*h, {"y", "middle", "clear_from", "clear_to", "whole_colour", "left_colour"},
                     "hull_bar") ||
            !in.number(*h, "y", 0, most_units, b.y, "hull_bar") ||
            !in.number(*h, "middle", 0, most_units, b.middle, "hull_bar") ||
            !in.number(*h, "clear_from", 0, most_units, b.clear_from, "hull_bar") ||
            !in.number(*h, "clear_to", 0, most_units, b.clear_to, "hull_bar") ||
            !in.colour(*h, "whole_colour", b.whole_colour, "hull_bar") ||
            !in.colour(*h, "left_colour", b.left_colour, "hull_bar"))
            return false;
    }
    if (const auto m = at.find("message"); m != at.end()) {
        auto& b = l.message;
        if (!in.keys(*m, {"clear", "text", "colour"}, "message") ||
            !in.rect(*m, "clear", b.clear, "message") ||
            !in.pair(*m, "text", 0, most_units, b.text_x, b.text_y, "message") ||
            !in.colour(*m, "colour", b.colour, "message"))
            return false;
    }
    if (const auto s = at.find("slider"); s != at.end()) {
        auto& b = l.slider;
        if (!in.keys(*s, {"x", "top", "w", "h", "cut", "max_y", "travel", "full"}, "slider") ||
            !in.number(*s, "x", 0, most_units, b.x, "slider") ||
            !in.number(*s, "top", 0, most_units, b.top, "slider") ||
            !in.number(*s, "w", 1, most_units, b.w, "slider") ||
            !in.number(*s, "h", 1, most_units, b.h, "slider") ||
            !in.pair(*s, "cut", 0, most_units, b.cut_x, b.cut_y, "slider") ||
            !in.number(*s, "max_y", 0, most_units, b.max_y, "slider") ||
            !in.number(*s, "travel", 0, most_units, b.travel, "slider") ||
            !in.number(*s, "full", 0, most_speed, b.full, "slider"))
            return false;
    }
    if (const auto f = at.find("fuel"); f != at.end()) {
        auto& b = l.fuel;
        if (!in.keys(*f,
                     {"x", "w", "h", "cut_x", "cut_w", "line_x", "max_y", "travel", "line_colour"},
                     "fuel") ||
            !in.number(*f, "x", 0, most_units, b.x, "fuel") ||
            !in.number(*f, "w", 1, most_units, b.w, "fuel") ||
            !in.number(*f, "h", 1, most_units, b.h, "fuel") ||
            !in.number(*f, "cut_x", 0, most_units, b.cut_x, "fuel") ||
            !in.number(*f, "cut_w", 1, most_units, b.cut_w, "fuel") ||
            !in.number(*f, "line_x", 0, most_units, b.line_x, "fuel") ||
            !in.number(*f, "max_y", 0, most_units, b.max_y, "fuel") ||
            !in.number(*f, "travel", 0, most_units, b.travel, "fuel") ||
            !in.colour(*f, "line_colour", b.line_colour, "fuel"))
            return false;
    }
    if (const auto m = at.find("missile"); m != at.end() && !read_missile(in, *m, l.missile))
        return false;
    if (const auto v = at.find("lights"); v != at.end() && !read_lights(in, *v, l.lights))
        return false;
    if (const auto v = at.find("bars"); v != at.end() && !read_bars(in, *v, l))
        return false;
    if (const auto p = at.find("plain"); p != at.end()) {
        auto& b = l.plain;
        if (!in.keys(*p, {"view", "text_x", "banner_y", "lines"}, "plain") ||
            !in.pair(*p, "view", 1, most_units, b.view_w, b.view_h, "plain") ||
            !in.number(*p, "text_x", 0, most_units, b.text_x, "plain") ||
            !in.number(*p, "banner_y", 0, most_units, b.banner_y, "plain"))
            return false;
        if (const auto lines = p->find("lines"); lines != p->end()) {
            if (!lines->is_array() || lines->size() != 3)
                return in.fail("plain", "'lines' must be three whole numbers");
            for (std::size_t i = 0; i < 3; ++i) {
                const json one = json::object({{"n", (*lines)[i]}});
                if (!in.number(one, "n", 0, most_units, b.lines[i],
                               "plain.lines[" + std::to_string(i) + "]"))
                    return false;
            }
        }
    }
    return true;
}

} // namespace

std::string cockpit_layout_problem(const cockpit_layout& l) {
    const int w = l.space.width, h = l.space.height;
    const auto outside = [](const char* what) {
        return std::string(what) + " does not lie inside the space";
    };
    if (w < 16 || h < 16 || w > most_units || h > most_units)
        return "the space must be from 16 to " + std::to_string(most_units) + " units each way";
    if (!inside(l.window, w, h))
        return outside("'window'");
    if (l.star_field_w < 1 || l.star_field_h < 1 || l.star_field_w > most_star_field ||
        l.star_field_h > most_star_field)
        return "'star_field' must be from 1 to " + std::to_string(most_star_field) + " each way";
    if (!inside(l.radar, w, h))
        return outside("'radar'");
    if (!inside(l.display, w, h))
        return outside("'display'");
    const auto& hb = l.hull_bar;
    if (hb.y >= h || hb.clear_from > hb.clear_to || hb.clear_to >= w)
        return outside("'hull_bar'");
    if (!inside(l.message.clear, w, h))
        return outside("'message.clear'");
    if (!inside(l.meter, w, h))
        return outside("'meter'");
    // (The crosses are drawn four units to a missile, five to a row in the original games, in two
    // rows four high and six apart: their place holds that much.)
    if (l.crosses.w < 4 * l.missiles_per_row || l.crosses.h < 10)
        return "'crosses' must be at least " + std::to_string(4 * l.missiles_per_row) +
               " units wide and 10 high (two rows of " +
               (l.missiles_per_row == 5 ? "five" : std::to_string(l.missiles_per_row)) +
               " missiles)";
    if (l.star_spread < 1 || l.star_spread > most_star_spread)
        return "'star_spread' must be from 1 to " + std::to_string(most_star_spread);
    if (l.stars < 1 || l.stars > starfield_capacity)
        return "'stars' must be from 1 to " + std::to_string(starfield_capacity);
    if (l.dust.box < 64 || l.dust.box > 4096 || (l.dust.box & (l.dust.box - 1)) != 0)
        return "'dust.box' must be a power of two from 64 to 4096";
    if (l.dust.near >= l.dust.box)
        return "'dust.near' must be less than 'dust.box'";
    if (l.radar_ranges && !((*l.radar_ranges)[0] < (*l.radar_ranges)[1] &&
                            (*l.radar_ranges)[1] < (*l.radar_ranges)[2]))
        return "'radar_ranges' must each be further than the last";
    for (std::size_t i = 0; i < l.blink.size(); ++i)
        for (std::size_t j = i + 1; j < l.blink.size(); ++j)
            if (l.blink[i] == l.blink[j])
                return "'blink_entries' must be four different palette entries";
    if (!inside(l.crosses, w, h))
        return outside("'crosses'");
    const auto& s = l.slider;
    if (!inside({s.x, s.top, s.w, s.h}, w, h) || !inside({s.cut_x, s.cut_y, s.w, s.h}, w, h) ||
        s.max_y >= h)
        return outside("'slider'");
    const auto& f = l.fuel;
    if (!inside({f.x, s.top, f.w, f.h}, w, h) || !inside({f.x, s.top, f.cut_w, 1}, w, h) ||
        !inside({f.cut_x, s.cut_y, f.cut_w, f.h}, w, h) || f.line_x >= w || f.max_y >= h)
        return outside("'fuel'");
    const auto& m = l.missile;
    if (m.view_h > h)
        return outside("'missile.view_h'");
    if (!inside({m.radar_x, m.radar_y, l.radar.w, l.radar.h}, w, h))
        return outside("'missile.radar'");
    if (!inside(m.gauges, w, h) || !inside(m.filler, w, h) || m.gauges_max_y >= h)
        return outside("'missile.gauges'");
    for (const auto* c : {&m.hull, &m.speed, &m.charge})
        if (!inside({c->cut_x, c->cut_y, m.piece_w, m.piece_h}, w, h) ||
            !inside({c->x, 0, m.piece_w, 1}, w, h))
            return outside("a piece of 'missile'");
    if (l.plain.view_w > w || l.plain.view_h > h)
        return outside("'plain.view'");
    if (l.bar_count < 0 || l.bar_count > static_cast<int>(cockpit_bar::most))
        return "'bars' must hold at most " + std::to_string(cockpit_bar::most) + " bars";
    for (int i = 0; i < l.bar_count; ++i) {
        const auto& bar = l.bars[static_cast<std::size_t>(i)];
        const std::string here = "'bars' " + std::to_string(i);
        if (!inside(bar.area, w, h))
            return here + " does not lie inside the space";
        if (bar.frame && (bar.area.w < 3 || bar.area.h < 3))
            return here + " has a frame and must be at least 3 units each way";
    }
    return {};
}

core::result<cockpit_layout> read_cockpit_layout(std::string_view text, std::string_view file) {
    reader in(file);
    const auto parsed = json::parse(text, nullptr, false);
    if (parsed.is_discarded())
        return core::fail(core::errc::bad_format, std::string(file) + ": is not JSON");
    cockpit_layout layout = original_cockpit_layout();
    if (!read_all(in, parsed, layout))
        return core::fail(core::errc::invalid, in.error());
    if (const auto problem = cockpit_layout_problem(layout); !problem.empty())
        return core::fail(core::errc::invalid, std::string(file) + ": " + problem);
    return layout;
}

namespace {

json rect_json(const cockpit_rect& r) {
    return {{"x", r.x}, {"y", r.y}, {"w", r.w}, {"h", r.h}};
}

json cut_json(const cockpit_cut& c) {
    return {{"cut", {c.cut_x, c.cut_y}}, {"x", c.x}};
}

} // namespace

std::string write_cockpit_layout(const cockpit_layout& l) {
    const auto& m = l.missile;
    const json missile = {
        {"view_h", m.view_h},
        {"radar", {m.radar_x, m.radar_y}},
        {"flash_colour", m.flash_colour},
        {"gauges", rect_json(m.gauges)},
        {"gauges_max_y", m.gauges_max_y},
        {"piece_base", m.piece_base},
        {"piece", {m.piece_w, m.piece_h}},
        {"filler", rect_json(m.filler)},
        {"filler_colour", m.filler_colour},
        {"hull", cut_json(m.hull)},
        {"speed", cut_json(m.speed)},
        {"charge", cut_json(m.charge)},
        {"dark_bar",
         {{m.dark_bar[0].from, m.dark_bar[0].to}, {m.dark_bar[1].from, m.dark_bar[1].to}}},
        {"system_name", rect_json(m.system_name)},
        {"name_colours", {m.name_colour, m.name_shadow}}};
    json out;
    out["space"] = {l.space.width, l.space.height};
    out["shape"] = l.space.shape == core::layout_space::pixel_shape::square ? "square" : "tall";
    out["window"] = rect_json(l.window);
    out["star_field"] = {l.star_field_w, l.star_field_h};
    out["radar"] = rect_json(l.radar);
    out["display"] = rect_json(l.display);
    out["hull_bar"] = {{"y", l.hull_bar.y},
                       {"middle", l.hull_bar.middle},
                       {"clear_from", l.hull_bar.clear_from},
                       {"clear_to", l.hull_bar.clear_to},
                       {"whole_colour", l.hull_bar.whole_colour},
                       {"left_colour", l.hull_bar.left_colour}};
    out["message"] = {{"clear", rect_json(l.message.clear)},
                      {"text", {l.message.text_x, l.message.text_y}},
                      {"colour", l.message.colour}};
    out["meter"] = rect_json(l.meter);
    if (l.meter_full > 0)
        out["meter"]["full"] = l.meter_full;
    out["crosses"] = rect_json(l.crosses);
    out["missiles_per_row"] = l.missiles_per_row;
    out["stars"] = l.stars;
    out["star_spread"] = l.star_spread;
    if (l.streak_sublight != 100 || l.streak_light != 100)
        out["streak"] = {{"sublight", l.streak_sublight}, {"light", l.streak_light}};
    out["focal"] = l.focal;
    if (!(l.eye == cockpit_layout::eye_place{}))
        out["eye"] = {{"x", l.eye.x}, {"y", l.eye.y}, {"z", l.eye.z}};
    const auto layer_json = [](json& into, const layer_colours& c) {
        if (c.count == 0)
            return;
        json entries = json::array(), rgb = json::array();
        for (int i = 0; i < c.count; ++i) {
            const auto k = static_cast<std::size_t>(i);
            entries.push_back(c.entries[k]);
            rgb.push_back(json::array({c.rgb[k][0], c.rgb[k][1], c.rgb[k][2]}));
        }
        into["colours"] = entries;
        if (c.has_rgb)
            into["rgb"] = rgb;
    };
    if (!(l.sky == sky_layout{})) {
        out["sky"] = {{"stars", l.sky.stars},
                      {"seed", l.sky.seed},
                      {"bright", l.sky.bright},
                      {"band", l.sky.band},
                      {"stretch", l.sky.stretch}};
        layer_json(out["sky"], l.sky.colours);
    }
    if (!(l.dust == dust_layout{})) {
        out["dust"] = {{"count", l.dust.count},
                       {"box", l.dust.box},
                       {"near", l.dust.near},
                       {"trail", l.dust.trail},
                       {"drive_speed", l.dust.drive_speed}};
        layer_json(out["dust"], l.dust.colours);
    }
    if (l.radar_ranges)
        out["radar_ranges"] = *l.radar_ranges;
    out["blink_entries"] = {
        {"flash", l.blink[0]}, {"pulse", l.blink[1]}, {"amber", l.blink[2]}, {"blue", l.blink[3]}};
    out["slider"] = {{"x", l.slider.x},
                     {"top", l.slider.top},
                     {"w", l.slider.w},
                     {"h", l.slider.h},
                     {"cut", {l.slider.cut_x, l.slider.cut_y}},
                     {"max_y", l.slider.max_y},
                     {"travel", l.slider.travel}};
    if (l.slider.full > 0)
        out["slider"]["full"] = l.slider.full;
    out["fuel"] = {
        {"x", l.fuel.x},         {"w", l.fuel.w},           {"h", l.fuel.h},
        {"cut_x", l.fuel.cut_x}, {"cut_w", l.fuel.cut_w},   {"line_x", l.fuel.line_x},
        {"max_y", l.fuel.max_y}, {"travel", l.fuel.travel}, {"line_colour", l.fuel.line_colour}};
    // (Written only where the record has them: the original games' has neither.)
    if (l.lights != cockpit_layout::light_paint{}) {
        json lights = json::object();
        if (l.lights.fill)
            lights["fill"] = true;
        if (l.lights.colours)
            lights["colours"] = *l.lights.colours;
        out["lights"] = lights;
    }
    if (l.bar_count > 0) {
        json bars = json::array();
        for (int i = 0; i < l.bar_count; ++i) {
            const auto& bar = l.bars[static_cast<std::size_t>(i)];
            json one = {{"area", rect_json(bar.area)},
                        {"grows", bar.upright ? "up" : "right"},
                        {"source", bar_source_names[static_cast<std::size_t>(bar.from)]},
                        {"index", bar.index},
                        {"full", bar.full},
                        {"colour", bar.colour},
                        {"back", bar.back}};
            if (bar.frame)
                one["frame"] = *bar.frame;
            if (bar.from == bar_source::item)
                one["item"] = std::string(bar.item_id());
            bars.push_back(one);
        }
        out["bars"] = bars;
    }
    out["glow_first"] = l.glow_first;
    out["sight_colour"] = l.sight_colour;
    out["glare_colour"] = l.glare_colour;
    out["doors"] = {l.doors_x, l.doors_y};
    out["missile"] = missile;
    out["plain"] = {{"view", {l.plain.view_w, l.plain.view_h}},
                    {"text_x", l.plain.text_x},
                    {"banner_y", l.plain.banner_y},
                    {"lines", {l.plain.lines[0], l.plain.lines[1], l.plain.lines[2]}}};
    return out.dump(2);
}

} // namespace starspeed::games::screens
