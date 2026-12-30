#include "games/wide/screens/cockpit_layout_json.h"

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
constexpr int most_gun_wait = 32767,
              most_speed = 32767; ///< the largest `meter.full`, `slider.full`
constexpr int most_frame = 256, most_needles = 256,
              most_elevations = 33; ///< a dial's largest sizes
constexpr int most_eye = 8192; ///< the farthest the eye may be from the ship's centre, each way
/// The most stars a view may have (the starfield's capacity), missiles to a row of the crosses, and
/// the farthest the radar may see.
constexpr int starfield_capacity = 64, most_missiles_per_row = 16, most_radar_range = 32767;

/// Reads one file's values, keeping the first thing that is wrong.
class reader {
public:
    reader(std::string_view file, const ui::own_colours& own) : file_(file), own_(own) {}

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
        if (!in.is_object()) {
            std::string all;
            for (const auto key : known)
                all += (all.empty() ? "'" : ", '") + std::string(key) + "'";
            return fail(where,
                        core::tr("cockpit_layout_json.must_object_written_between_which", {all}));
        }
        for (const auto& [key, value] : in.items())
            if (std::ranges::find(known, std::string_view(key)) == known.end())
                return fail(where, core::tr("cockpit_layout_json.there_nothing_called", {key}));
        return true;
    }
    /// A whole number from `low` to `high` at `key` into `out`, if the key is there.
    bool number(const json& in, std::string_view key, int low, int high, int& out,
                const std::string& where) {
        const auto at = in.find(key);
        if (at == in.end())
            return true;
        if (!whole(*at, low, high))
            return fail(where,
                        core::tr("cockpit_layout_json.must_whole_number_from",
                                 {std::string(key), std::to_string(low), std::to_string(high)}));
        out = at->get<int>();
        return true;
    }
    /// A colour at `key`: a palette entry, or one that is put in one.
    bool colour(const json& in, std::string_view key, std::uint8_t& out, const std::string& where) {
        const auto at = in.find(key);
        return at == in.end() || colour_of(*at, key, out, where);
    }
    /// The same into a colour that may be left out (-1).
    bool colour(const json& in, std::string_view key, int& out, const std::string& where) {
        std::uint8_t entry = 0;
        if (!in.contains(key))
            return true;
        if (!colour(in, key, entry, where))
            return false;
        out = entry;
        return true;
    }
    /// The same of the value `given`, for the key `key`.
    bool colour_of(const json& given, std::string_view key, std::uint8_t& out,
                   const std::string& where) {
        std::string why;
        const auto read = sequence::colour_of(given, key, 0, own_.names, why);
        if (!read)
            return fail(where, why);
        // (Where nothing says what entries are free, the record is only read over: any will do.)
        const int entry = !ui::is_own_colour(*read) ? *read : (own_.entry ? own_.entry(*read) : 0);
        out = static_cast<std::uint8_t>(entry);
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
            return fail(where,
                        core::tr("cockpit_layout_json.must_two_whole_numbers_each",
                                 {std::string(key), std::to_string(low), std::to_string(high)}));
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
    const ui::own_colours& own_;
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
                  "system_name", "name_colours", "radar_size", "piece_rise", "speed_full", "show"},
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
            return in.fail(w, core::tr("cockpit_layout_json.dark_bar_must_two_pairs"));
        for (std::size_t i = 0; i < m.dark_bar.size(); ++i) {
            const json pair_of = json::object({{"p", (*bars)[i]}});
            int from = 0, to = 0;
            if (!in.pair(pair_of, "p", 0, 255, from, to,
                         w + ".dark_bar[" + std::to_string(i) + "]"))
                return false;
            m.dark_bar[i] = {static_cast<std::uint8_t>(from), static_cast<std::uint8_t>(to)};
        }
    }
    if (const auto both = at.find("name_colours"); both != at.end()) {
        if (!both->is_array() || both->size() != 2)
            return in.fail(w, core::tr("cockpit_layout_json.name_colours_two"));
        if (!in.colour_of((*both)[0], "name_colours", m.name_colour, w) ||
            !in.colour_of((*both)[1], "name_colours", m.name_shadow, w))
            return false;
    }
    if (!in.pair(at, "radar_size", 0, most_units, m.radar_w, m.radar_h, w))
        return false;
    if (!in.number(at, "piece_rise", 1, most_units, m.piece_rise, w) ||
        !in.number(at, "speed_full", 0, most_units, m.speed_full, w))
        return false;
    if ((m.radar_w == 0) != (m.radar_h == 0))
        return in.fail(w, core::tr("cockpit_layout_json.radar_size_must_give_both"));
    if (const auto shown = at.find("show"); shown != at.end()) {
        const std::string here = w + ".show";
        if (!in.keys(*shown, {"radar", "hull", "speed", "charge", "bars", "name"}, here))
            return false;
        const std::pair<const char*, bool*> flags[] = {
            {"radar", &m.show_radar},   {"hull", &m.show_hull}, {"speed", &m.show_speed},
            {"charge", &m.show_charge}, {"bars", &m.show_bars}, {"name", &m.show_name}};
        for (const auto& [key, flag] : flags)
            if (const auto one = shown->find(key); one != shown->end()) {
                if (!one->is_boolean())
                    return in.fail(here, core::tr("cockpit_layout_json.must_true_false", {key}));
                *flag = one->get<bool>();
            }
    }
    return true;
}

/// Whether `name` is a plain name of a picture: letters, digits, '_' and '-', 1 to 31 of them.
bool plain_picture_name(const std::string& name) {
    return !name.empty() && name.size() <= 31 && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '_' || c == '-';
    });
}

/// Reads `crafts`: the places a craft of a kind is flown from, each over the layout's `missile`.
bool read_crafts(reader& in, const json& at, cockpit_layout& l) {
    const std::string w = "crafts";
    if (!at.is_array() || at.size() > cockpit_layout::most_crafts)
        return in.fail(w, core::tr("cockpit_layout_json.must_list_most_craft",
                                   {std::to_string(cockpit_layout::most_crafts)}));
    for (std::size_t i = 0; i < at.size(); ++i) {
        const std::string here = w + "[" + std::to_string(i) + "]";
        const auto& one = at[i];
        if (!in.keys(one, {"craft", "missile", "panel", "frame"}, here))
            return false;
        cockpit_layout::craft_place made;
        made.place = l.missile;
        if (!one.contains("craft") || !in.number(one, "craft", 0, 255, made.craft, here))
            return in.fail(here, core::tr("cockpit_layout_json.needs_craft_number_kind_craft"));
        for (const auto& before : l.crafts)
            if (before.craft == made.craft)
                return in.fail(here, core::tr("cockpit_layout_json.names_kind_craft_earlier_one"));
        if (const auto m = one.find("missile"); m != one.end() && !read_missile(in, *m, made.place))
            return false;
        for (const char* key : {"panel", "frame"}) {
            const auto name = one.find(key);
            if (name == one.end())
                continue;
            if (!name->is_string() || !plain_picture_name(name->get<std::string>()))
                return in.fail(here,
                               core::tr("cockpit_layout_json.must_plain_name_picture", {key}));
            (std::string_view(key) == "panel" ? made.panel : made.frame) = name->get<std::string>();
        }
        l.crafts.push_back(std::move(made));
    }
    return true;
}

/// The names a glow's `light` may take, in the order of `cockpit_glow::kind`.
constexpr std::array<std::string_view, 5> glow_light_names{"run", "flash", "pulse", "amber",
                                                           "blue"};

/// Reads `glows`: the lights in full colour that glow and blink.
bool read_glows(reader& in, const json& at, cockpit_layout& l) {
    if (!at.is_array())
        return in.fail("glows", core::tr("cockpit_layout_json.glows_must_list"));
    for (std::size_t i = 0; i < at.size(); ++i) {
        const std::string w = "glows[" + std::to_string(i) + "]";
        const auto& one = at[i];
        if (!in.keys(one, {"picture", "at", "size", "light", "step"}, w))
            return false;
        cockpit_glow made;
        const auto name = one.find("picture");
        if (name == one.end() || !name->is_string() ||
            !plain_picture_name(name->get<std::string>()))
            return in.fail(w, core::tr("cockpit_layout_json.must_plain_name_picture", {"picture"}));
        made.picture = name->get<std::string>();
        if (!one.contains("at"))
            return in.fail(w, core::tr("cockpit_layout_json.glow_needs_at"));
        if (!in.pair(one, "at", 0, most_units, made.at.x, made.at.y, w) ||
            !in.pair(one, "size", 1, most_units, made.at.w, made.at.h, w))
            return false;
        if (const auto light = one.find("light"); light != one.end()) {
            const auto found =
                light->is_string()
                    ? std::ranges::find(glow_light_names,
                                        std::string_view(light->get_ref<const std::string&>()))
                    : glow_light_names.end();
            if (found == glow_light_names.end())
                return in.fail(w, core::tr("cockpit_layout_json.glow_light"));
            made.light = static_cast<cockpit_glow::kind>(found - glow_light_names.begin());
        }
        if (!in.number(one, "step", 0, 4, made.step, w))
            return false;
        l.glows.push_back(std::move(made));
    }
    return true;
}

/// The names a bar's `source` may take, in the order of `bar_source`.
constexpr std::array<std::string_view, 14> bar_source_names{
    "gauge", "power", "shield_front", "shield_back", "drive",     "plating", "fuel",
    "item",  "speed", "integrity",    "ebb_days",    "thrusters", "hull",    "variable"};

/// Whether `id` is a plain id of an item: letters, digits, '_' and '-', not empty.
bool plain_id(const std::string& id) {
    return !id.empty() && id.size() <= cockpit_bar::most_item &&
           std::ranges::all_of(id, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '_' || c == '-';
           });
}

/// Reads the `variable` of a bar or a dial `one` that reads `source`: needed for that source, and
/// for no other.
bool read_variable(reader& in, const json& one, bar_source source,
                   std::array<char, cockpit_bar::most_variable + 1>& out, const std::string& w) {
    const auto at = one.find("variable");
    if (source != bar_source::variable)
        return at == one.end() || in.fail(w, core::tr("cockpit_layout_json.variable_other_source"));
    const auto name = at != one.end() && at->is_string() ? at->get<std::string>() : std::string();
    if (name.empty() || name.size() > cockpit_bar::most_variable ||
        !std::ranges::all_of(name, [](char c) { return c > ' ' && c < 0x7F; }))
        return in.fail(w, core::tr("cockpit_layout_json.variable_needed",
                                   {std::to_string(cockpit_bar::most_variable)}));
    std::ranges::copy(name, out.begin());
    return true;
}

/// Reads `lights`: how the panels' lights are painted.
bool read_lights(reader& in, const json& at, cockpit_layout::light_paint& out) {
    const std::string w = "lights";
    if (!in.keys(at, {"fill", "colours"}, w))
        return false;
    if (const auto fill = at.find("fill"); fill != at.end()) {
        if (!fill->is_boolean())
            return in.fail(w, core::tr("cockpit_layout_json.fill_must_true_false"));
        out.fill = fill->get<bool>();
    }
    if (const auto colours = at.find("colours"); colours != at.end()) {
        if (!colours->is_array() || colours->size() != 4)
            return in.fail(w, core::tr("cockpit_layout_json.colours_must_four_palette_entries"));
        std::array<std::uint8_t, 4> entries{};
        for (std::size_t i = 0; i < 4; ++i) {
            if (!in.colour_of((*colours)[i], "colours", entries[i],
                              w + ".colours[" + std::to_string(i) + "]"))
                return false;
        }
        out.colours = entries;
    }
    return true;
}

/// Reads `bars`: the bars on the panel that show the ship's readings.
bool read_bars(reader& in, const json& at, cockpit_layout& l) {
    if (!at.is_array() || at.size() > cockpit_bar::most)
        return in.fail("", core::tr("cockpit_layout_json.bars_must_list_most_bars",
                                    {std::to_string(cockpit_bar::most)}));
    for (std::size_t i = 0; i < at.size(); ++i) {
        const std::string w = "bars[" + std::to_string(i) + "]";
        const auto& one = at[i];
        if (!in.keys(one,
                     {"area", "grows", "source", "index", "item", "full", "colour", "back", "frame",
                      "over", "variable"},
                     w))
            return false;
        cockpit_bar bar;
        if (!one.contains("area") || !one.contains("source"))
            return in.fail(w, core::tr("cockpit_layout_json.area_source_needed"));
        if (!in.rect(one, "area", bar.area, w))
            return false;
        const auto& name = one["source"];
        const std::string wanted = name.is_string() ? name.get<std::string>() : std::string();
        const auto found = std::ranges::find(bar_source_names, std::string_view(wanted));
        if (found == bar_source_names.end())
            return in.fail(w, core::tr("cockpit_layout_json.source_must_one_gauge_power"));
        bar.from = static_cast<bar_source>(found - bar_source_names.begin());
        if (const auto grows = one.find("grows"); grows != one.end()) {
            if (*grows == "up")
                bar.upright = true;
            else if (*grows != "right")
                return in.fail(w, core::tr("cockpit_layout_json.grows_must_up_right"));
        }
        for (const char* key : {"colour", "back"})
            if (!one.contains(key))
                return in.fail(
                    w, core::tr("cockpit_layout_json.needed_palette_entry",
                                {key, (key[0] == 'c' ? core::tr("cockpit_layout_json.lit_part")
                                                     : core::tr("cockpit_layout_json.rest_bar"))}));
        bar.full = bar.from == bar_source::fuel ? 500 : 0;
        if (!in.number(one, "index", 0, 63, bar.index, w) ||
            !in.number(one, "full", 1, 32767, bar.full, w) ||
            !in.colour(one, "colour", bar.colour, w) || !in.colour(one, "back", bar.back, w))
            return false;
        if (bar.full < 1)
            return in.fail(w, core::tr("cockpit_layout_json.full_needed_reading_which_bar"));
        if (const auto frame = one.find("frame"); frame != one.end()) {
            std::uint8_t entry = 0;
            if (!in.colour(one, "frame", entry, w))
                return false;
            bar.frame = entry;
        }
        if (bar.from == bar_source::item) {
            const auto item = one.find("item");
            if (item == one.end() || !item->is_string() || !plain_id(item->get<std::string>()))
                return in.fail(w, core::tr("cockpit_layout_json.item_must_plain_id_item",
                                           {std::to_string(cockpit_bar::most_item)}));
            const auto id = item->get<std::string>();
            std::ranges::copy(id, bar.item.begin());
        } else if (one.contains("item")) {
            return in.fail(w, core::tr("cockpit_layout_json.item_bar_whose_source_item"));
        }
        if (!read_variable(in, one, bar.from, bar.variable, w))
            return false;
        if (const auto over = one.find("over"); over != one.end()) {
            if (bar.from != bar_source::shield_front && bar.from != bar_source::shield_back)
                return in.fail(w, core::tr("cockpit_layout_json.over_bar_whose_source_shield"));
            if (!in.keys(*over, {"full", "colour"}, w + ".over"))
                return false;
            if (!over->contains("full") || !over->contains("colour"))
                return in.fail(w + ".over", core::tr("cockpit_layout_json.full_colour_needed"));
            if (!in.number(*over, "full", 1, 32767, bar.over_full, w + ".over") ||
                !in.colour(*over, "colour", bar.over_colour, w + ".over"))
                return false;
        }
        l.bars[i] = bar;
    }
    l.bar_count = static_cast<int>(at.size());
    return true;
}

/// Reads `windows`: the windows of the ship the view may look out of.
bool read_windows(reader& in, const json& at, cockpit_layout& l) {
    if (!at.is_array() || at.size() > cockpit_window::most)
        return in.fail("", core::tr("cockpit_layout_json.windows_must_list_most_windows",
                                    {std::to_string(cockpit_window::most)}));
    for (std::size_t i = 0; i < at.size(); ++i) {
        const std::string w = "windows[" + std::to_string(i) + "]";
        const auto& one = at[i];
        if (!in.keys(one, {"x", "y", "z", "yaw", "pitch"}, w))
            return false;
        cockpit_window window;
        if (!in.number(one, "x", -most_eye, most_eye, window.x, w) ||
            !in.number(one, "y", -most_eye, most_eye, window.y, w) ||
            !in.number(one, "z", -most_eye, most_eye, window.z, w) ||
            !in.number(one, "yaw", 0, 65535, window.yaw, w) ||
            !in.number(one, "pitch", -16384, 16384, window.pitch, w))
            return false;
        l.windows[i] = window;
    }
    l.window_count = static_cast<int>(at.size());
    return true;
}

/// Reads `indicators`: the lamps of the picture that show how the ship is.
bool read_indicators(reader& in, const json& at, cockpit_layout& l) {
    if (!at.is_array() || at.size() > cockpit_indicator::most)
        return in.fail("", core::tr("cockpit_layout_json.indicators_must_list_most_lamps",
                                    {std::to_string(cockpit_indicator::most)}));
    for (std::size_t i = 0; i < at.size(); ++i) {
        const std::string w = "indicators[" + std::to_string(i) + "]";
        const auto& one = at[i];
        if (!in.keys(one, {"area", "off", "on", "source", "index"}, w))
            return false;
        for (const char* key : {"area", "off", "on"})
            if (!one.contains(key))
                return in.fail(w, core::tr("cockpit_layout_json.needed", {key}));
        cockpit_indicator lamp;
        if (!in.rect(one, "area", lamp.area, w) || !in.colour(one, "off", lamp.off, w) ||
            !in.colour(one, "on", lamp.on, w) ||
            !in.number(one, "index", 0, static_cast<int>(cockpit_window::most) - 1, lamp.index, w))
            return false;
        if (const auto source = one.find("source"); source != one.end() && *source != "view_window")
            return in.fail(w, core::tr("cockpit_layout_json.source_must_view_window"));
        l.indicators[i] = lamp;
    }
    l.indicator_count = static_cast<int>(at.size());
    return true;
}

/// Two whole numbers at `key` (a place in a picture) into `out`, if the key is there.
bool read_point(reader& in, const json& at, std::string_view key, std::optional<cockpit_point>& out,
                const std::string& where) {
    if (!at.contains(key))
        return true;
    cockpit_point p;
    if (!in.pair(at, key, 0, most_units, p.x, p.y, where))
        return false;
    out = p;
    return true;
}

/// Reads one dial of `dials`.
bool read_dial(reader& in, const json& one, cockpit_dial& dial, const std::string& w) {
    if (!in.keys(one,
                 {"kind", "at", "picture", "frame", "needles", "face", "face_dim", "stowed", "pip",
                  "socket", "elevations", "item", "plate", "source", "index", "full", "variable"},
                 w))
        return false;
    const auto kind = one.find("kind");
    if (kind == one.end() || !kind->is_string() ||
        (*kind != "compass" && *kind != "gauge" && *kind != "plate"))
        return in.fail(w, core::tr("cockpit_layout_json.kind_must_compass_gauge_plate"));
    dial.what = *kind == "gauge"   ? cockpit_dial::kind::gauge
                : *kind == "plate" ? cockpit_dial::kind::plate
                                   : cockpit_dial::kind::compass;
    // (A plate is words alone: it has no dial, so none of a dial's frames.)
    const bool words_only = dial.what == cockpit_dial::kind::plate;
    if (words_only) {
        for (const char* key : {"at", "frame", "needles", "face", "face_dim", "stowed", "pip",
                                "socket", "elevations"})
            if (one.contains(key))
                return in.fail(w, core::tr("cockpit_layout_json.not_plate", {key}));
        for (const char* key : {"picture", "plate"})
            if (!one.contains(key))
                return in.fail(w, core::tr("cockpit_layout_json.needed", {key}));
    } else {
        for (const char* key : {"at", "picture", "needles", "face"})
            if (!one.contains(key))
                return in.fail(w, core::tr("cockpit_layout_json.needed", {key}));
        if (!in.pair(one, "at", 0, most_units, dial.at.x, dial.at.y, w))
            return false;
    }
    const auto picture = one["picture"];
    if (!picture.is_string() || !plain_id(picture.get<std::string>()))
        return in.fail(w, core::tr("cockpit_layout_json.picture_must_plain_name_picture",
                                   {std::to_string(cockpit_dial::most_name)}));
    std::ranges::copy(picture.get<std::string>(), dial.sheet.begin());
    if (!words_only) {
        if (!in.pair(one, "frame", 1, most_frame, dial.frame_w, dial.frame_h, w))
            return false;
        const auto& needles = one["needles"];
        if (!in.keys(needles, {"count", "columns", "cut"}, w + ".needles") ||
            !in.number(needles, "count", 1, most_needles, dial.needles, w + ".needles") ||
            !in.number(needles, "columns", 1, most_needles, dial.needle_columns, w + ".needles") ||
            !in.pair(needles, "cut", 0, most_units, dial.needle_cut.x, dial.needle_cut.y,
                     w + ".needles"))
            return false;
        dial.needle_columns = std::min(dial.needle_columns, dial.needles);
        if (!in.pair(one, "face", 0, most_units, dial.face.x, dial.face.y, w) ||
            !read_point(in, one, "face_dim", dial.face_dim, w) ||
            !read_point(in, one, "stowed", dial.stowed, w) ||
            !read_point(in, one, "pip", dial.pip, w) ||
            !read_point(in, one, "socket", dial.socket, w))
            return false;
    }
    // (A gauge and a plate both show a reading; only a compass points somewhere.)
    const bool gauge = dial.what != cockpit_dial::kind::compass;
    if (gauge) {
        for (const char* key : {"face_dim", "stowed", "elevations"})
            if (one.contains(key))
                return in.fail(w, core::tr("cockpit_layout_json.compass", {key}));
        if (!one.contains("source") || !one.contains("full"))
            return in.fail(w, core::tr("cockpit_layout_json.source_full_needed_what_reads"));
        const auto& name = one["source"];
        const std::string wanted = name.is_string() ? name.get<std::string>() : std::string();
        const auto found = std::ranges::find(bar_source_names, std::string_view(wanted));
        if (found == bar_source_names.end())
            return in.fail(w, core::tr("cockpit_layout_json.source_must_one_gauge_power"));
        dial.source = static_cast<bar_source>(found - bar_source_names.begin());
        if (dial.source == bar_source::item)
            return in.fail(w, core::tr("cockpit_layout_json.source_item_bar_dial_reads"));
        dial.index = 0;
        if (!in.number(one, "index", 0, 63, dial.index, w) ||
            !in.number(one, "full", 1, 32767, dial.full, w) ||
            !read_variable(in, one, dial.source, dial.variable, w))
            return false;
    } else {
        for (const char* key : {"source", "index", "full", "variable"})
            if (one.contains(key))
                return in.fail(w, core::tr("cockpit_layout_json.gauge", {key}));
        if (!dial.face_dim || !dial.stowed || !dial.pip)
            return in.fail(w, core::tr("cockpit_layout_json.face_dim_stowed_pip_needed"));
    }
    if (const auto e = one.find("elevations"); e != one.end()) {
        if (!in.keys(*e, {"count", "cut", "step"}, w + ".elevations") ||
            !in.number(*e, "count", 1, most_elevations, dial.elevations, w + ".elevations") ||
            !in.number(*e, "step", 1, 16384, dial.elevation_step, w + ".elevations") ||
            !in.pair(*e, "cut", 0, most_units, dial.elevation_cut.x, dial.elevation_cut.y,
                     w + ".elevations"))
            return false;
        if (dial.elevations % 2 == 0)
            return in.fail(w + ".elevations",
                           core::tr("cockpit_layout_json.count_must_odd_middle_one"));
    }
    if (const auto item = one.find("item"); item != one.end()) {
        if (!item->is_string() || !plain_id(item->get<std::string>()))
            return in.fail(w, core::tr("cockpit_layout_json.item_must_plain_id_item",
                                       {std::to_string(cockpit_bar::most_item)}));
        std::ranges::copy(item->get<std::string>(), dial.item.begin());
    }
    if (const auto p = one.find("plate"); p != one.end()) {
        const std::string pw = w + ".plate";
        auto& plate = dial.plate;
        plate.has = true;
        if (!in.keys(*p,
                     {"at", "cut", "cut_dim", "size", "text", "colour", "dim_colour", "idle",
                      "format", "warn_at", "warn_colour", "centred"},
                     pw))
            return false;
        for (const char* key : {"at", "size"})
            if (!p->contains(key))
                return in.fail(pw, core::tr("cockpit_layout_json.needed", {key}));
        // (A plate with neither frame lays nothing: its window is painted in the cockpit's
        // picture.)
        if (p->contains("cut") != p->contains("cut_dim"))
            return in.fail(pw, core::tr("cockpit_layout_json.cut_cut_dim_given_together"));
        plate.laid = p->contains("cut");
        if (const auto centred = p->find("centred"); centred != p->end()) {
            if (!centred->is_boolean())
                return in.fail(pw, core::tr("cockpit_layout_json.centred_must_true_false"));
            plate.centred = centred->get<bool>();
        }
        if (!in.pair(*p, "at", 0, most_units, plate.at.x, plate.at.y, pw) ||
            !in.pair(*p, "cut", 0, most_units, plate.cut.x, plate.cut.y, pw) ||
            !in.pair(*p, "cut_dim", 0, most_units, plate.cut_dim.x, plate.cut_dim.y, pw) ||
            !in.pair(*p, "size", 1, most_frame, plate.w, plate.h, pw) ||
            !in.pair(*p, "text", 0, most_units, plate.text.x, plate.text.y, pw) ||
            !in.colour(*p, "colour", plate.colour, pw) ||
            !in.colour(*p, "dim_colour", plate.dim_colour, pw))
            return false;
        if (const auto idle = p->find("idle"); idle != p->end()) {
            if (!idle->is_string() || idle->get<std::string>().size() >= plate.idle.size())
                return in.fail(pw, core::tr("cockpit_layout_json.idle_must_words_most_characters",
                                            {std::to_string(plate.idle.size() - 1)}));
            std::ranges::copy(idle->get<std::string>(), plate.idle.begin());
        }
        if (const auto format = p->find("format"); format != p->end()) {
            if (!gauge)
                return in.fail(pw, core::tr("cockpit_layout_json.format_plate_gauge"));
            if (!format->is_string() || format->get<std::string>().size() >= plate.format.size())
                return in.fail(pw, core::tr("cockpit_layout_json.format_must_words_most_characters",
                                            {std::to_string(plate.format.size() - 1)}));
            std::ranges::copy(format->get<std::string>(), plate.format.begin());
        }
        if (p->contains("warn_at") != p->contains("warn_colour"))
            return in.fail(pw, core::tr("cockpit_layout_json.warn_warn_colour_given_together"));
        if (p->contains("warn_at") &&
            (!gauge || !in.number(*p, "warn_at", 0, 32767, plate.warn_at, pw) ||
             !in.colour(*p, "warn_colour", plate.warn_colour, pw)))
            return gauge ? false : in.fail(pw, core::tr("cockpit_layout_json.warn_readings_plate"));
    }
    return true;
}

/// Reads `dials`: the dials on the panel.
bool read_dials(reader& in, const json& at, cockpit_layout& l) {
    if (!at.is_array() || at.size() > cockpit_dial::most)
        return in.fail("", core::tr("cockpit_layout_json.dials_must_list_most_dials",
                                    {std::to_string(cockpit_dial::most)}));
    for (std::size_t i = 0; i < at.size(); ++i) {
        cockpit_dial dial;
        if (!read_dial(in, at[i], dial, "dials[" + std::to_string(i) + "]"))
            return false;
        l.dials[i] = dial;
    }
    l.dial_count = static_cast<int>(at.size());
    return true;
}

/// The `colours` (palette entries) and `rgb` (a colour for each) of a layer at `at`.
bool read_layer_colours(reader& in, const json& at, layer_colours& out, const std::string& where) {
    if (const auto c = at.find("colours"); c != at.end()) {
        if (!c->is_array() || c->empty() ||
            c->size() > static_cast<std::size_t>(layer_colours::most))
            return in.fail(where, core::tr("cockpit_layout_json.colours_must_from_1_palette",
                                           {std::to_string(layer_colours::most)}));
        out.count = 0;
        for (const auto& entry : *c) {
            if (!in.colour_of(entry, "colours", out.entries[static_cast<std::size_t>(out.count)],
                              where))
                return false;
            ++out.count;
        }
    }
    if (const auto c = at.find("rgb"); c != at.end()) {
        if (out.count == 0 || !c->is_array() || c->size() != static_cast<std::size_t>(out.count))
            return in.fail(where, core::tr("cockpit_layout_json.rgb_must_one_red_green"));
        for (std::size_t i = 0; i < c->size(); ++i) {
            const auto& one = (*c)[i];
            if (!one.is_array() || one.size() != 3)
                return in.fail(where, core::tr("cockpit_layout_json.rgb_must_one_red_green"));
            for (std::size_t k = 0; k < 3; ++k) {
                if (!one[k].is_number_integer() || one[k].get<long long>() < 0 ||
                    one[k].get<long long>() > 255)
                    return in.fail(where,
                                   core::tr("cockpit_layout_json.rgb_values_must_whole_numbers"));
                out.rgb[i][k] = one[k].get<std::uint8_t>();
            }
        }
        out.has_rgb = true;
    }
    return true;
}

/// A yes-or-no key that may be left out (then it stays as it was).
bool read_flag(reader& in, const json& at, const char* key, bool& out, const std::string& where) {
    const auto found = at.find(key);
    if (found == at.end())
        return true;
    if (!found->is_boolean())
        return in.fail(where, core::tr("cockpit_layout_json.must_true_false", {key}));
    out = found->get<bool>();
    return true;
}

/// The sky and the dust, where the record has them.
bool read_sky_and_dust(reader& in, const json& at, cockpit_layout& l) {
    if (const auto sky = at.find("sky"); sky != at.end()) {
        auto& s = l.sky;
        if (!in.keys(*sky,
                     {"stars", "seed", "bright", "band", "stretch", "streak_from_motion", "colours",
                      "rgb"},
                     "sky") ||
            !in.number(*sky, "stars", 0, most_sky_stars, s.stars, "sky") ||
            !in.number(*sky, "seed", 0, 65535, s.seed, "sky") ||
            !in.number(*sky, "bright", 0, 20, s.bright, "sky") ||
            !in.number(*sky, "band", 0, 100, s.band, "sky") ||
            !in.number(*sky, "stretch", 0, 100, s.stretch, "sky") ||
            !read_flag(in, *sky, "streak_from_motion", s.streak_from_motion, "sky") ||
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
        return in.fail("sky", core::tr("cockpit_layout_json.sky_stars_needs_colours_palette"));
    if (l.dust.count > 0 && l.dust.colours.count == 0 && l.sky.colours.count == 0)
        return in.fail("dust", core::tr("cockpit_layout_json.dust_needs_colours_sky_colours"));
    return true;
}

/// The flight path marker, where the record has it.
bool read_flight_path(reader& in, const json& at, cockpit_layout::flight_path_style& f) {
    if (!in.keys(at, {"colour", "rgb", "radius", "wing", "fin", "arrow", "inset", "least_speed"},
                 "flight_path"))
        return false;
    if (!at.contains("colour"))
        return in.fail("flight_path", core::tr("cockpit_layout_json.colour_needed"));
    if (!in.colour(at, "colour", f.colour, "flight_path") ||
        !in.number(at, "radius", 2, 64, f.radius, "flight_path") ||
        !in.number(at, "wing", 0, 64, f.wing, "flight_path") ||
        !in.number(at, "fin", 0, 64, f.fin, "flight_path") ||
        !in.number(at, "arrow", 3, 64, f.arrow, "flight_path") ||
        !in.number(at, "inset", 0, 200, f.inset, "flight_path") ||
        !in.number(at, "least_speed", 1, most_speed, f.least_speed, "flight_path"))
        return false;
    if (const auto rgb = at.find("rgb"); rgb != at.end()) {
        const auto bad = [&] {
            return in.fail("flight_path",
                           core::tr("cockpit_layout_json.rgb_must_three_whole_numbers"));
        };
        if (!rgb->is_array() || rgb->size() != 3)
            return bad();
        for (std::size_t i = 0; i < 3; ++i) {
            const auto& value = (*rgb)[i];
            if (!value.is_number_integer() || value.get<long long>() < 0 ||
                value.get<long long>() > 255)
                return bad();
            f.rgb[i] = value.get<std::uint8_t>();
        }
        f.has_rgb = true;
    }
    f.shown = true;
    return true;
}

/// The slider's throttle tick, where the record has it.
bool read_throttle_tick(reader& in, const json& at,
                        cockpit_layout::slider_place::throttle_tick_style& tick) {
    const char* const w = "slider.throttle_tick";
    if (!in.keys(at, {"colour", "edge", "length", "gap"}, w))
        return false;
    if (!at.contains("colour") || !at.contains("edge"))
        return in.fail(w, core::tr("cockpit_layout_json.colour_edge_needed"));
    if (!in.colour(at, "colour", tick.colour, w) || !in.colour(at, "edge", tick.edge, w) ||
        !in.number(at, "length", 4, 64, tick.length, w) ||
        !in.number(at, "gap", 0, 64, tick.gap, w))
        return false;
    if (tick.length % 2 != 0)
        return in.fail(w, core::tr("cockpit_layout_json.length_must_even"));
    tick.shown = true;
    return true;
}

bool read_all(reader& in, const json& at, cockpit_layout& l) {
    if (!in.keys(at, {"space",         "shape",         "window",
                      "star_field",    "radar",         "display",
                      "hull_bar",      "message",       "view_label",
                      "dock_readout",  "hoist",         "meter",
                      "crosses",       "slider",        "fuel",
                      "glow_first",    "glows",         "sight_colour",
                      "glare_colour",  "doors",         "missile",
                      "crafts",        "plain",         "stars",
                      "radar_ranges",  "blink_entries", "missiles_per_row",
                      "star_spread",   "focal",         "field_of_view_setting",
                      "square_models", "lights",        "bars",
                      "dials",         "streak",        "sky",
                      "dust",          "eye",           "windows",
                      "indicators",    "target_mark",   "flight_path"},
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
            return in.fail("", core::tr("cockpit_layout_json.shape_must_tall_square"));
    }
    if (!in.rect(at, "window", l.window, "") ||
        !in.pair(at, "star_field", 1, most_star_field, l.star_field_w, l.star_field_h, "") ||
        !in.rect(at, "radar", l.radar, "", {"field"}) ||
        !in.rect(at, "display", l.display, "", {"focal"}) ||
        !in.rect(at, "meter", l.meter, "", {"full", "shown"}) ||
        !in.rect(at, "crosses", l.crosses, "", {"shown"}) ||
        !in.number(at, "glow_first", 0, 251, l.glow_first, "") ||
        !in.colour(at, "sight_colour", l.sight_colour, "") ||
        !in.colour(at, "glare_colour", l.glare_colour, "") ||
        !in.pair(at, "doors", -most_units, most_units, l.doors_x, l.doors_y, ""))
        return false;
    if (const auto r = at.find("radar");
        r != at.end() &&
        !in.pair(*r, "field", 1, most_units, l.radar_field_w, l.radar_field_h, "radar"))
        return false;
    if (const auto d = at.find("display");
        d != at.end() && !in.number(*d, "focal", 64, 4096, l.display_focal, "display"))
        return false;
    if (const auto m = at.find("meter");
        m != at.end() && (!in.number(*m, "full", 0, most_gun_wait, l.meter_full, "meter") ||
                          !read_flag(in, *m, "shown", l.meter_shown, "meter")))
        return false;
    if (const auto c = at.find("crosses");
        c != at.end() && !read_flag(in, *c, "shown", l.crosses_shown, "crosses"))
        return false;
    if (!in.number(at, "stars", 1, starfield_capacity, l.stars, "") ||
        !in.number(at, "star_spread", 1, most_star_spread, l.star_spread, "") ||
        !in.number(at, "focal", 64, 4096, l.focal, "") ||
        !in.number(at, "missiles_per_row", 1, most_missiles_per_row, l.missiles_per_row, ""))
        return false;
    if (const auto fov = at.find("field_of_view_setting"); fov != at.end()) {
        if (!fov->is_boolean())
            return in.fail("", core::tr("cockpit_layout_json.field_view_setting_must_true"));
        l.field_of_view_setting = fov->get<bool>();
    }
    if (const auto square = at.find("square_models"); square != at.end()) {
        if (!square->is_boolean())
            return in.fail("", core::tr("cockpit_layout_json.square_models_must_true_false"));
        l.square_models = square->get<bool>();
    }
    if (const auto mark = at.find("target_mark"); mark != at.end()) {
        if (!in.keys(*mark, {"colour", "least", "arrow", "most", "stroke", "padding", "turret"},
                     "target_mark"))
            return false;
        if (const auto turret = mark->find("turret"); turret != mark->end()) {
            if (!turret->is_boolean())
                return in.fail("target_mark",
                               core::tr("cockpit_layout_json.turret_must_true_false"));
            l.target_mark.turret = turret->get<bool>();
        }
        if (!mark->contains("colour"))
            return in.fail("target_mark", core::tr("cockpit_layout_json.colour_needed"));
        if (!in.colour(*mark, "colour", l.target_mark.colour, "target_mark") ||
            !in.number(*mark, "least", 4, 200, l.target_mark.least, "target_mark") ||
            !in.number(*mark, "arrow", 4, 64, l.target_mark.arrow, "target_mark") ||
            !in.number(*mark, "most", 4, 200, l.target_mark.most, "target_mark") ||
            !in.number(*mark, "stroke", 2, 64, l.target_mark.stroke, "target_mark") ||
            !in.number(*mark, "padding", 0, 64, l.target_mark.padding, "target_mark"))
            return false;
        l.target_mark.shown = true;
    }
    if (const auto path = at.find("flight_path");
        path != at.end() && !read_flight_path(in, *path, l.flight_path))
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
            return in.fail("", core::tr("cockpit_layout_json.radar_ranges_must_three_whole"));
        for (std::size_t i = 0; i < 3; ++i) {
            const auto& value = (*r)[i];
            if (!value.is_number_integer() || value.get<long long>() < 1 ||
                value.get<long long>() > most_radar_range)
                return in.fail("",
                               core::tr("cockpit_layout_json.radar_ranges_must_three_whole_numbers",
                                        {std::to_string(most_radar_range)}));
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
        b.in_turret = b.in_turret || m->contains("turret");
        if (!in.keys(*m, {"clear", "text", "colour", "turret"}, "message") ||
            !in.pair(*m, "turret", 0, most_units, b.turret_x, b.turret_y, "message") ||
            !in.rect(*m, "clear", b.clear, "message") ||
            !in.pair(*m, "text", 0, most_units, b.text_x, b.text_y, "message") ||
            !in.colour(*m, "colour", b.colour, "message"))
            return false;
    }
    if (const auto v = at.find("view_label"); v != at.end()) {
        auto& b = l.view_label;
        b.given = true;
        if (!in.keys(*v, {"x", "y", "colour", "dim_colour", "font", "fore_fade_seconds"},
                     "view_label") ||
            !in.number(*v, "x", 0, most_units, b.x, "view_label") ||
            !in.number(*v, "y", 0, most_units, b.y, "view_label") ||
            !in.colour(*v, "colour", b.colour, "view_label") ||
            !in.colour(*v, "dim_colour", b.dim_colour, "view_label") ||
            !in.number(*v, "font", 0, 1, b.font, "view_label") ||
            !in.number(*v, "fore_fade_seconds", 0, 3600, b.fore_fade_seconds, "view_label"))
            return false;
    }
    if (const auto d = at.find("dock_readout"); d != at.end()) {
        port_readout_place p;
        if (!in.keys(*d, {"x", "y", "line", "colour", "lit", "shadow"}, "dock_readout") ||
            !in.number(*d, "x", 0, most_units, p.x, "dock_readout") ||
            !in.number(*d, "y", 0, most_units, p.y, "dock_readout") ||
            !in.number(*d, "line", 1, 200, p.line, "dock_readout") ||
            !in.colour(*d, "colour", p.colour, "dock_readout") ||
            !in.colour(*d, "lit", p.lit, "dock_readout") ||
            !in.number(*d, "shadow", 0, 255, p.shadow, "dock_readout"))
            return false;
        l.dock_readout = p;
    }
    if (const auto h = at.find("hoist"); h != at.end()) {
        cockpit_layout::hoist_place p;
        if (!h->is_object())
            return in.fail("hoist",
                           core::tr("cockpit_layout_json.must_object_hoists_place_cockpits"));
        if (!in.keys(*h, {"area", "room", "entry"}, "hoist"))
            return false;
        const auto named = [&](const char* key, bool needed, std::string& out) {
            const auto found = h->find(key);
            if (found == h->end())
                return !needed;
            if (!found->is_string())
                return false;
            out = found->get<std::string>();
            return !out.empty() && out.size() <= 24 && out.front() >= 'a' && out.front() <= 'z' &&
                   std::ranges::all_of(out, [](char c) {
                       return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
                   });
        };
        if (!h->contains("area") || !named("room", true, p.room) || !named("entry", false, p.entry))
            return in.fail("hoist",
                           core::tr("cockpit_layout_json.must_give_place_cockpits_picture"));
        if (!in.rect(*h, "area", p.area, "hoist"))
            return false;
        l.hoist = std::move(p);
    }
    if (const auto s = at.find("slider"); s != at.end()) {
        auto& b = l.slider;
        if (!in.keys(*s,
                     {"x", "top", "w", "h", "cut", "max_y", "travel", "full", "true_speed",
                      "throttle_tick"},
                     "slider") ||
            !in.number(*s, "x", 0, most_units, b.x, "slider") ||
            !in.number(*s, "top", 0, most_units, b.top, "slider") ||
            !in.number(*s, "w", 1, most_units, b.w, "slider") ||
            !in.number(*s, "h", 1, most_units, b.h, "slider") ||
            !in.pair(*s, "cut", 0, most_units, b.cut_x, b.cut_y, "slider") ||
            !in.number(*s, "max_y", 0, most_units, b.max_y, "slider") ||
            !in.number(*s, "travel", 0, most_units, b.travel, "slider") ||
            !in.number(*s, "full", 0, most_speed, b.full, "slider"))
            return false;
        if (const auto t = s->find("true_speed"); t != s->end()) {
            auto& mark = b.true_speed;
            if (!in.keys(*t, {"colour", "edge", "overhang"}, "slider.true_speed"))
                return false;
            if (!t->contains("colour") || !t->contains("edge"))
                return in.fail("slider.true_speed",
                               core::tr("cockpit_layout_json.colour_edge_needed"));
            if (!in.colour(*t, "colour", mark.colour, "slider.true_speed") ||
                !in.colour(*t, "edge", mark.edge, "slider.true_speed") ||
                !in.number(*t, "overhang", 0, 64, mark.overhang, "slider.true_speed"))
                return false;
            mark.shown = true;
        }
        if (const auto t = s->find("throttle_tick");
            t != s->end() && !read_throttle_tick(in, *t, b.throttle_tick))
            return false;
    }
    if (const auto f = at.find("fuel"); f != at.end()) {
        auto& b = l.fuel;
        if (!in.keys(*f,
                     {"x", "w", "h", "cut_x", "cut_w", "line_x", "max_y", "travel", "line_colour",
                      "shown"},
                     "fuel") ||
            !in.number(*f, "x", 0, most_units, b.x, "fuel") ||
            !in.number(*f, "w", 1, most_units, b.w, "fuel") ||
            !in.number(*f, "h", 1, most_units, b.h, "fuel") ||
            !in.number(*f, "cut_x", 0, most_units, b.cut_x, "fuel") ||
            !in.number(*f, "cut_w", 1, most_units, b.cut_w, "fuel") ||
            !in.number(*f, "line_x", 0, most_units, b.line_x, "fuel") ||
            !in.number(*f, "max_y", 0, most_units, b.max_y, "fuel") ||
            !in.number(*f, "travel", 0, most_units, b.travel, "fuel") ||
            !in.colour(*f, "line_colour", b.line_colour, "fuel") ||
            !read_flag(in, *f, "shown", l.fuel_shown, "fuel"))
            return false;
    }
    if (const auto m = at.find("missile"); m != at.end() && !read_missile(in, *m, l.missile))
        return false;
    if (const auto c = at.find("crafts"); c != at.end() && !read_crafts(in, *c, l))
        return false;
    if (const auto v = at.find("lights"); v != at.end() && !read_lights(in, *v, l.lights))
        return false;
    if (const auto v = at.find("bars"); v != at.end() && !read_bars(in, *v, l))
        return false;
    if (const auto v = at.find("dials"); v != at.end() && !read_dials(in, *v, l))
        return false;
    if (const auto v = at.find("windows"); v != at.end() && !read_windows(in, *v, l))
        return false;
    if (const auto v = at.find("glows"); v != at.end() && !read_glows(in, *v, l))
        return false;
    if (const auto v = at.find("indicators"); v != at.end() && !read_indicators(in, *v, l))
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
                return in.fail("plain",
                               core::tr("cockpit_layout_json.lines_must_three_whole_numbers"));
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
    const auto outside = [](const std::string& what) {
        return core::tr("cockpit_layout_json.does_not_lie_inside_space", {what});
    };
    if (w < 16 || h < 16 || w > most_units || h > most_units)
        return core::tr("cockpit_layout_json.space_must_from_16_units",
                        {std::to_string(most_units)});
    if (!inside(l.window, w, h))
        return outside("'window'");
    if (l.star_field_w < 1 || l.star_field_h < 1 || l.star_field_w > most_star_field ||
        l.star_field_h > most_star_field)
        return core::tr("cockpit_layout_json.star_field_must_from_1",
                        {std::to_string(most_star_field)});
    if (!inside(l.radar, w, h))
        return outside("'radar'");
    if (!inside(l.display, w, h))
        return outside("'display'");
    const auto& hb = l.hull_bar;
    if (hb.y >= h || hb.clear_from > hb.clear_to || hb.clear_to >= w)
        return outside("'hull_bar'");
    if (!inside(l.message.clear, w, h))
        return outside("'message.clear'");
    if (l.view_label.x >= w || l.view_label.y >= h)
        return outside("'view_label'");
    if (l.hoist && !inside(l.hoist->area, w, h))
        return outside("'hoist.area'");
    // (A meter, crosses or fuel gauge left out is drawn nowhere: its place is not judged.)
    if (l.meter_shown && !inside(l.meter, w, h))
        return outside("'meter'");
    // (The crosses are drawn four units to a missile, five to a row in the original games, in two
    // rows four high and six apart: their place holds that much.)
    if (l.crosses_shown && (l.crosses.w < 4 * l.missiles_per_row || l.crosses.h < 10))
        return core::tr("cockpit_layout_json.crosses_must_least_units_wide",
                        {std::to_string(4 * l.missiles_per_row),
                         (l.missiles_per_row == 5 ? core::tr("cockpit_layout_json.five")
                                                  : std::to_string(l.missiles_per_row))});
    if (l.star_spread < 1 || l.star_spread > most_star_spread)
        return core::tr("cockpit_layout_json.star_spread_must_from_1",
                        {std::to_string(most_star_spread)});
    if (l.stars < 1 || l.stars > starfield_capacity)
        return core::tr("cockpit_layout_json.stars_must_from_1",
                        {std::to_string(starfield_capacity)});
    if (l.dust.box < 64 || l.dust.box > 4096 || (l.dust.box & (l.dust.box - 1)) != 0)
        return core::tr("cockpit_layout_json.dust_box_must_power_two");
    if (l.dust.near >= l.dust.box)
        return core::tr("cockpit_layout_json.dust_near_must_less_than");
    if (l.radar_ranges && !((*l.radar_ranges)[0] < (*l.radar_ranges)[1] &&
                            (*l.radar_ranges)[1] < (*l.radar_ranges)[2]))
        return core::tr("cockpit_layout_json.radar_ranges_must_each_further");
    for (std::size_t i = 0; i < l.blink.size(); ++i)
        for (std::size_t j = i + 1; j < l.blink.size(); ++j)
            if (l.blink[i] == l.blink[j])
                return core::tr("cockpit_layout_json.blink_entries_must_four_different");
    if (l.crosses_shown && !inside(l.crosses, w, h))
        return outside("'crosses'");
    const auto& s = l.slider;
    if (!inside({s.x, s.top, s.w, s.h}, w, h) || !inside({s.cut_x, s.cut_y, s.w, s.h}, w, h) ||
        s.max_y >= h)
        return outside("'slider'");
    if (s.true_speed.shown &&
        !inside({s.x - s.true_speed.overhang, s.top, s.w + 2 * s.true_speed.overhang, s.h}, w, h))
        return outside("'slider.true_speed.overhang'");
    if (const auto& t = s.throttle_tick; t.shown) {
        // (The pointer and its rim, at the column's top and at its rest.)
        const int half = t.length / 2;
        if (!inside(
                {s.x - t.gap - t.length - 1, s.top - half, t.length + 2, s.travel + t.length + 2},
                w, h))
            return outside("'slider.throttle_tick'");
    }
    const auto& f = l.fuel;
    if (l.fuel_shown &&
        (!inside({f.x, s.top, f.w, f.h}, w, h) || !inside({f.x, s.top, f.cut_w, 1}, w, h) ||
         !inside({f.cut_x, s.cut_y, f.cut_w, f.h}, w, h) || f.line_x >= w || f.max_y >= h))
        return outside("'fuel'");
    const auto place_problem = [&](const cockpit_layout::missile_place& m,
                                   const std::string& label) -> std::string {
        if (m.view_h > h)
            return outside("'" + label + ".view_h'");
        if (!inside({m.radar_x, m.radar_y, m.radar_w > 0 ? m.radar_w : radar_drawing_w(l),
                     m.radar_h > 0 ? m.radar_h : radar_drawing_h(l)},
                    w, h))
            return outside("'" + label + ".radar'");
        if (!inside(m.gauges, w, h) || !inside(m.filler, w, h) || m.gauges_max_y >= h)
            return outside("'" + label + ".gauges'");
        for (const auto* c : {&m.hull, &m.speed, &m.charge})
            if (!inside({c->cut_x, c->cut_y, m.piece_w, m.piece_h}, w, h) ||
                !inside({c->x, 0, m.piece_w, 1}, w, h))
                return outside(core::tr("cockpit_layout_json.piece", {label}));
        return {};
    };
    if (auto bad = place_problem(l.missile, "missile"); !bad.empty())
        return bad;
    for (std::size_t i = 0; i < l.crafts.size(); ++i)
        if (auto bad =
                place_problem(l.crafts[i].place, "crafts[" + std::to_string(i) + "].missile");
            !bad.empty())
            return bad;
    if (l.plain.view_w > w || l.plain.view_h > h)
        return outside("'plain.view'");
    if (l.bar_count < 0 || l.bar_count > static_cast<int>(cockpit_bar::most))
        return core::tr("cockpit_layout_json.bars_must_hold_most_bars",
                        {std::to_string(cockpit_bar::most)});
    for (int i = 0; i < l.bar_count; ++i) {
        const auto& bar = l.bars[static_cast<std::size_t>(i)];
        const std::string here = "'bars' " + std::to_string(i);
        if (!inside(bar.area, w, h))
            return core::tr("cockpit_layout_json.does_not_lie_inside_space", {here});
        if (bar.frame && (bar.area.w < 3 || bar.area.h < 3))
            return core::tr("cockpit_layout_json.has_frame_must_least_3", {here});
    }
    for (int i = 0; i < l.indicator_count; ++i) {
        const auto& lamp = l.indicators[static_cast<std::size_t>(i)];
        const std::string here = "'indicators' " + std::to_string(i);
        if (!inside(lamp.area, w, h))
            return core::tr("cockpit_layout_json.does_not_lie_inside_space", {here});
        if (lamp.index >= l.window_count)
            return core::tr("cockpit_layout_json.names_window_layout_does_not", {here});
    }
    for (std::size_t i = 0; i < l.glows.size(); ++i)
        if (const auto& at = l.glows[i].at;
            !inside({at.x, at.y, std::max(at.w, 1), std::max(at.h, 1)}, w, h))
            return core::tr("cockpit_layout_json.does_not_lie_inside_space",
                            {"'glows' " + std::to_string(i)});
    if (l.dial_count < 0 || l.dial_count > static_cast<int>(cockpit_dial::most))
        return core::tr("cockpit_layout_json.dials_must_hold_most_dials",
                        {std::to_string(cockpit_dial::most)});
    for (int i = 0; i < l.dial_count; ++i) {
        const auto& d = l.dials[static_cast<std::size_t>(i)];
        const std::string here = "'dials' " + std::to_string(i);
        if (!inside({d.at.x, d.at.y, d.frame_w, d.frame_h}, w, h))
            return core::tr("cockpit_layout_json.does_not_lie_inside_space", {here});
        if (d.plate.has && !inside({d.plate.at.x, d.plate.at.y, d.plate.w, d.plate.h}, w, h))
            return core::tr("cockpit_layout_json.s_plate_does_not_lie", {here});
        if (d.plate.has && (d.plate.text.x >= d.plate.w || d.plate.text.y >= d.plate.h))
            return core::tr("cockpit_layout_json.s_plate_has_words_outside", {here});
        if (d.needle_columns > d.needles)
            return core::tr("cockpit_layout_json.has_more_columns_needles_than", {here});
    }
    return {};
}

core::result<cockpit_layout> read_cockpit_layout(std::string_view text, std::string_view file,
                                                 const ui::own_colours& own) {
    reader in(file, own);
    const auto parsed = json::parse(text, nullptr, false);
    if (parsed.is_discarded())
        return core::fail(core::errc::bad_format,
                          core::tr("cockpit_layout_json.not_json",
                                   {std::string(file), core::json_fault_note(text)}));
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

/// A `missile` record of `m` (what the original's leaves out is not written).
json missile_json(const cockpit_layout::missile_place& m) {
    json missile = {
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
    if (m.radar_w > 0)
        missile["radar_size"] = {m.radar_w, m.radar_h};
    if (m.piece_rise != 32)
        missile["piece_rise"] = m.piece_rise;
    if (m.speed_full != 0)
        missile["speed_full"] = m.speed_full;
    json shown;
    if (!m.show_radar)
        shown["radar"] = false;
    if (!m.show_hull)
        shown["hull"] = false;
    if (!m.show_speed)
        shown["speed"] = false;
    if (!m.show_charge)
        shown["charge"] = false;
    if (!m.show_bars)
        shown["bars"] = false;
    if (!m.show_name)
        shown["name"] = false;
    if (!shown.empty())
        missile["show"] = shown;
    return missile;
}

} // namespace

std::string write_cockpit_layout(const cockpit_layout& l) {
    const json missile = missile_json(l.missile);
    json out;
    out["space"] = {l.space.width, l.space.height};
    out["shape"] = l.space.shape == core::layout_space::pixel_shape::square ? "square" : "tall";
    out["window"] = rect_json(l.window);
    out["star_field"] = {l.star_field_w, l.star_field_h};
    out["radar"] = rect_json(l.radar);
    if (l.radar_field_w > 0)
        out["radar"]["field"] = {l.radar_field_w, l.radar_field_h};
    out["display"] = rect_json(l.display);
    if (l.display_focal != 256)
        out["display"]["focal"] = l.display_focal;
    out["hull_bar"] = {{"y", l.hull_bar.y},
                       {"middle", l.hull_bar.middle},
                       {"clear_from", l.hull_bar.clear_from},
                       {"clear_to", l.hull_bar.clear_to},
                       {"whole_colour", l.hull_bar.whole_colour},
                       {"left_colour", l.hull_bar.left_colour}};
    out["message"] = {{"clear", rect_json(l.message.clear)},
                      {"text", {l.message.text_x, l.message.text_y}},
                      {"colour", l.message.colour}};
    if (l.message.in_turret)
        out["message"]["turret"] = {l.message.turret_x, l.message.turret_y};
    // (Written only where the record has it, with the keys it gives.)
    if (const auto& v = l.view_label; v.given) {
        out["view_label"] = json::object();
        if (v.x >= 0)
            out["view_label"]["x"] = v.x;
        if (v.y >= 0)
            out["view_label"]["y"] = v.y;
        if (v.colour >= 0)
            out["view_label"]["colour"] = v.colour;
        if (v.dim_colour >= 0)
            out["view_label"]["dim_colour"] = v.dim_colour;
        if (v.font != 0)
            out["view_label"]["font"] = v.font;
        if (v.fore_fade_seconds != default_fore_fade_seconds)
            out["view_label"]["fore_fade_seconds"] = v.fore_fade_seconds;
    }
    if (const auto& d = l.dock_readout) {
        out["dock_readout"] = {
            {"x", d->x}, {"y", d->y}, {"line", d->line}, {"colour", d->colour}, {"lit", d->lit}};
        if (d->shadow >= 0)
            out["dock_readout"]["shadow"] = d->shadow;
    }
    if (const auto& h = l.hoist) {
        out["hoist"] = {{"area", rect_json(h->area)}, {"room", h->room}};
        if (!h->entry.empty())
            out["hoist"]["entry"] = h->entry;
    }
    out["meter"] = rect_json(l.meter);
    if (l.meter_full > 0)
        out["meter"]["full"] = l.meter_full;
    if (!l.meter_shown)
        out["meter"]["shown"] = false;
    out["crosses"] = rect_json(l.crosses);
    if (!l.crosses_shown)
        out["crosses"]["shown"] = false;
    out["missiles_per_row"] = l.missiles_per_row;
    out["stars"] = l.stars;
    out["star_spread"] = l.star_spread;
    if (l.streak_sublight != 100 || l.streak_light != 100)
        out["streak"] = {{"sublight", l.streak_sublight}, {"light", l.streak_light}};
    out["focal"] = l.focal;
    if (l.field_of_view_setting)
        out["field_of_view_setting"] = true;
    if (l.square_models)
        out["square_models"] = true;
    if (l.target_mark.shown)
        out["target_mark"] = {{"colour", l.target_mark.colour}, {"least", l.target_mark.least},
                              {"arrow", l.target_mark.arrow},   {"most", l.target_mark.most},
                              {"stroke", l.target_mark.stroke}, {"padding", l.target_mark.padding}};
    if (l.target_mark.shown && l.target_mark.turret)
        out["target_mark"]["turret"] = true;
    if (const auto& f = l.flight_path; f.shown) {
        out["flight_path"] = {{"colour", f.colour},
                              {"radius", f.radius},
                              {"wing", f.wing},
                              {"fin", f.fin},
                              {"arrow", f.arrow},
                              {"inset", f.inset},
                              {"least_speed", f.least_speed}};
        if (f.has_rgb)
            out["flight_path"]["rgb"] = json::array({f.rgb[0], f.rgb[1], f.rgb[2]});
    }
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
        if (l.sky.streak_from_motion)
            out["sky"]["streak_from_motion"] = true;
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
    if (const auto& t = l.slider.true_speed; t.shown)
        out["slider"]["true_speed"] = {
            {"colour", t.colour}, {"edge", t.edge}, {"overhang", t.overhang}};
    if (const auto& t = l.slider.throttle_tick; t.shown)
        out["slider"]["throttle_tick"] = {
            {"colour", t.colour}, {"edge", t.edge}, {"length", t.length}, {"gap", t.gap}};
    out["fuel"] = {
        {"x", l.fuel.x},         {"w", l.fuel.w},           {"h", l.fuel.h},
        {"cut_x", l.fuel.cut_x}, {"cut_w", l.fuel.cut_w},   {"line_x", l.fuel.line_x},
        {"max_y", l.fuel.max_y}, {"travel", l.fuel.travel}, {"line_colour", l.fuel.line_colour}};
    if (!l.fuel_shown)
        out["fuel"]["shown"] = false;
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
            if (bar.over_full > 0)
                one["over"] = {{"full", bar.over_full}, {"colour", bar.over_colour}};
            if (bar.from == bar_source::item)
                one["item"] = std::string(bar.item_id());
            if (bar.from == bar_source::variable)
                one["variable"] = std::string(bar.variable_name());
            bars.push_back(one);
        }
        out["bars"] = bars;
    }
    if (l.window_count > 0) {
        json windows = json::array();
        for (int i = 0; i < l.window_count; ++i) {
            const auto& d = l.windows[static_cast<std::size_t>(i)];
            windows.push_back(
                {{"x", d.x}, {"y", d.y}, {"z", d.z}, {"yaw", d.yaw}, {"pitch", d.pitch}});
        }
        out["windows"] = windows;
    }
    if (l.indicator_count > 0) {
        json lamps = json::array();
        for (int i = 0; i < l.indicator_count; ++i) {
            const auto& d = l.indicators[static_cast<std::size_t>(i)];
            lamps.push_back({{"area", rect_json(d.area)},
                             {"off", d.off},
                             {"on", d.on},
                             {"source", "view_window"},
                             {"index", d.index}});
        }
        out["indicators"] = lamps;
    }
    if (l.dial_count > 0) {
        const auto point_json = [](const cockpit_point& p) { return json::array({p.x, p.y}); };
        json dials = json::array();
        for (int i = 0; i < l.dial_count; ++i) {
            const auto& d = l.dials[static_cast<std::size_t>(i)];
            const bool words_only = d.what == cockpit_dial::kind::plate;
            json one = {{"kind", words_only                            ? "plate"
                                 : d.what == cockpit_dial::kind::gauge ? "gauge"
                                                                       : "compass"},
                        {"picture", std::string(d.sheet_name())}};
            if (!words_only) {
                one["at"] = point_json(d.at);
                one["frame"] = {d.frame_w, d.frame_h};
                one["needles"] = {{"count", d.needles},
                                  {"columns", d.needle_columns},
                                  {"cut", point_json(d.needle_cut)}};
                one["face"] = point_json(d.face);
            }
            const bool gauge = d.what != cockpit_dial::kind::compass;
            if (gauge) {
                one["source"] = bar_source_names[static_cast<std::size_t>(d.source)];
                one["index"] = d.index;
                one["full"] = d.full;
                if (d.source == bar_source::variable)
                    one["variable"] = std::string(d.variable_name());
                if (d.pip)
                    one["pip"] = point_json(*d.pip);
            } else {
                one["face_dim"] = point_json(d.face_dim.value_or(cockpit_point{}));
                one["stowed"] = point_json(d.stowed.value_or(cockpit_point{}));
                one["pip"] = point_json(d.pip.value_or(cockpit_point{}));
                if (d.elevations > 0)
                    one["elevations"] = {{"count", d.elevations},
                                         {"cut", point_json(d.elevation_cut)},
                                         {"step", d.elevation_step}};
            }
            if (d.socket)
                one["socket"] = point_json(*d.socket);
            if (!d.item_id().empty())
                one["item"] = std::string(d.item_id());
            if (d.plate.has) {
                const auto& p = d.plate;
                one["plate"] = {{"at", point_json(p.at)},
                                {"size", {p.w, p.h}},
                                {"text", point_json(p.text)},
                                {"colour", p.colour},
                                {"dim_colour", p.dim_colour}};
                if (p.laid) {
                    one["plate"]["cut"] = point_json(p.cut);
                    one["plate"]["cut_dim"] = point_json(p.cut_dim);
                }
                if (p.centred)
                    one["plate"]["centred"] = true;
                if (!d.idle_words().empty())
                    one["plate"]["idle"] = std::string(d.idle_words());
                if (!d.plate_format().empty())
                    one["plate"]["format"] = std::string(d.plate_format());
                if (p.warn_at >= 0) {
                    one["plate"]["warn_at"] = p.warn_at;
                    one["plate"]["warn_colour"] = p.warn_colour;
                }
            }
            dials.push_back(one);
        }
        out["dials"] = dials;
    }
    out["glow_first"] = l.glow_first;
    if (!l.glows.empty()) {
        json glows = json::array();
        for (const auto& g : l.glows) {
            json one = {{"picture", g.picture},
                        {"at", {g.at.x, g.at.y}},
                        {"light", glow_light_names[static_cast<std::size_t>(g.light)]}};
            if (g.at.w > 0)
                one["size"] = {g.at.w, g.at.h};
            if (g.step > 0)
                one["step"] = g.step;
            glows.push_back(one);
        }
        out["glows"] = glows;
    }
    out["sight_colour"] = l.sight_colour;
    out["glare_colour"] = l.glare_colour;
    out["doors"] = {l.doors_x, l.doors_y};
    out["missile"] = missile;
    if (!l.crafts.empty()) {
        json crafts = json::array();
        for (const auto& c : l.crafts) {
            json one = {{"craft", c.craft}, {"missile", missile_json(c.place)}};
            if (!c.panel.empty())
                one["panel"] = c.panel;
            if (!c.frame.empty())
                one["frame"] = c.frame;
            crafts.push_back(one);
        }
        out["crafts"] = crafts;
    }
    out["plain"] = {{"view", {l.plain.view_w, l.plain.view_h}},
                    {"text_x", l.plain.text_x},
                    {"banner_y", l.plain.banner_y},
                    {"lines", {l.plain.lines[0], l.plain.lines[1], l.plain.lines[2]}}};
    return out.dump(2);
}

} // namespace starspeed::games::screens
