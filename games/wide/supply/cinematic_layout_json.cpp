#include "games/wide/supply/cinematic_layout_json.h"

#include "core/json_fault.h"
#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

namespace {

using json = nlohmann::json;
using screens::cinematic_event;
using screens::cinematic_layout;
using screens::cinematic_motion_kind;
using screens::cinematic_point;
using screens::cinematic_view;

/// The largest number a place may have, each way, and the farthest a ship's camera may be put
/// before the warning says the ship is a few pixels across.
constexpr int most_place = 32767;
constexpr int far_place = 20000;
constexpr std::size_t most_id = 24, most_triggers = 8;

/// "a drift", "an orbit".
std::string article(std::string_view noun) {
    const bool vowel = !noun.empty() && std::string_view("aeiou").find(noun.front()) != std::string_view::npos;
    return std::string(vowel ? "an " : "a ") + std::string(noun);
}

std::string quoted(std::string_view key) {
    return "'" + std::string(key) + "'";
}

/// "a, b or c" for a list of names.
std::string one_of(std::span<const std::string_view> names) {
    std::string out;
    for (std::size_t i = 0; i < names.size(); ++i)
        out += (i == 0 ? "" : i + 1 == names.size() ? " or " : ", ") + std::string(names[i]);
    return out;
}

/// Reads one record's parts; the first thing that is wrong is kept.
class record_reader {
public:
    explicit record_reader(const std::string& file, int furthest = most_place)
        : in_(file), furthest_(furthest) {}

    sequence::json_reader& in() { return in_; }

    /// Reads three whole numbers `[x, y, z]` at `key` into `out` (left as it is if the key is not
    /// there; then false only if it is `needed`).
    bool point(const json& from, std::string_view key, cinematic_point& out,
               const std::string& where, bool needed = false) {
        const auto at = from.find(key);
        if (at == from.end())
            return needed ? in_.fail(where, quoted(key) + " is needed") : true;
        const auto fits = [this](const json& v) {
            return sequence::whole_between(v, -furthest_, furthest_);
        };
        if (!at->is_array() || at->size() != 3 || !fits((*at)[0]) || !fits((*at)[1]) ||
            !fits((*at)[2]))
            return in_.fail(where, quoted(key) + " must be three whole numbers from " +
                                       std::to_string(-furthest_) + " to " +
                                       std::to_string(furthest_) + " (x, y, z)");
        out = {(*at)[0].get<int>(), (*at)[1].get<int>(), (*at)[2].get<int>()};
        return true;
    }

    /// Reads one of `names` at `key` into `out` as its number in the list (left as it is if the
    /// key is not there; then false only if it is `needed`).
    template <class E>
    bool choice(const json& from, std::string_view key, std::span<const std::string_view> names,
                E& out, const std::string& where, bool needed = false) {
        const auto at = from.find(key);
        if (at == from.end())
            return needed ? in_.fail(where, quoted(key) + " is needed") : true;
        const auto found =
            at->is_string() ? std::ranges::find(names, at->get<std::string>()) : names.end();
        if (found == names.end())
            return in_.fail(where, quoted(key) + " must be one of " + one_of(names));
        out = static_cast<E>(found - names.begin());
        return true;
    }

    /// Reads a view's `label`: printable characters of ASCII (letters, numbers, spaces and
    /// punctuation), from 1 to 20 of them, with no space at either end. (Whether it fits the
    /// picture at the font is for the screen, which cuts a label short that would not.)
    bool label(const json& from, std::string& out, const std::string& where) {
        const auto at = from.find("label");
        if (at == from.end())
            return true;
        const bool plain =
            at->is_string() && !at->get<std::string>().empty() &&
            at->get<std::string>().size() <= cinematic_view::most_label &&
            at->get<std::string>().front() != ' ' && at->get<std::string>().back() != ' ' &&
            std::ranges::all_of(at->get<std::string>(),
                                [](char c) { return c >= 0x20 && c <= 0x7E; });
        if (!plain)
            return in_.fail(where, "'label' must be from 1 to " +
                                       std::to_string(cinematic_view::most_label) +
                                       " printable ASCII characters, with no space at either end");
        out = at->get<std::string>();
        return true;
    }

    /// Reads a view's name: lower case letters, digits and '_', from a letter, at most 24 long.
    bool id(const json& from, std::string& out, const std::string& where) {
        if (!from.contains("id"))
            return in_.fail(where, "'id' is needed");
        const auto& value = from.at("id");
        const bool plain =
            value.is_string() && !value.get<std::string>().empty() &&
            value.get<std::string>().size() <= most_id &&
            std::islower(static_cast<unsigned char>(value.get<std::string>().front())) &&
            std::ranges::all_of(value.get<std::string>(), [](char c) {
                return std::islower(static_cast<unsigned char>(c)) ||
                       std::isdigit(static_cast<unsigned char>(c)) || c == '_';
            });
        if (!plain)
            return in_.fail(where, "'id' must be lower case letters, digits and '_', starting with "
                                   "a letter, from 1 to " +
                                       std::to_string(most_id) + " characters");
        out = value.get<std::string>();
        return true;
    }

    /// Reads the motion of a view at `motion` (a view with none is fixed to the ship).
    bool motion(const json& from, screens::cinematic_motion& out, const std::string& view) {
        const auto at = from.find("motion");
        if (at == from.end())
            return true;
        const std::string where = view + ".motion";
        if (!in_.keys(*at,
                      {"kind", "degrees_per_second", "axis", "to", "seconds", "then", "place_lag",
                       "turn_lag", "ahead", "side", "up", "replace_beyond"},
                      where) ||
            !choice(*at, "kind", std::span<const std::string_view>(screens::cinematic_motion_names),
                    out.kind, where))
            return false;
        // (Each key is for one kind of motion; a key given to another is a mistake worth saying.)
        struct own {
            std::string_view key;
            cinematic_motion_kind kind;
        };
        static constexpr std::array<own, 11> owners{{
            {"degrees_per_second", cinematic_motion_kind::orbit},
            {"axis", cinematic_motion_kind::orbit},
            {"to", cinematic_motion_kind::drift},
            {"seconds", cinematic_motion_kind::drift},
            {"then", cinematic_motion_kind::drift},
            {"place_lag", cinematic_motion_kind::chase},
            {"turn_lag", cinematic_motion_kind::chase},
            {"ahead", cinematic_motion_kind::flyby},
            {"side", cinematic_motion_kind::flyby},
            {"up", cinematic_motion_kind::flyby},
            {"replace_beyond", cinematic_motion_kind::flyby},
        }};
        for (const auto& o : owners)
            if (at->contains(o.key) && o.kind != out.kind)
                return in_.fail(
                    where,
                    quoted(o.key) + " is a key of " +
                        article(screens::cinematic_motion_names[static_cast<std::size_t>(o.kind)]) +
                        " motion, and this one is " +
                        std::string(
                            screens::cinematic_motion_names[static_cast<std::size_t>(out.kind)]));
        switch (out.kind) {
        case cinematic_motion_kind::fixed:
            return true;
        case cinematic_motion_kind::orbit:
            if (!in_.number(*at, "degrees_per_second", -180, 180, out.degrees_per_second, where,
                            true) ||
                !choice(*at, "axis",
                        std::span<const std::string_view>(screens::cinematic_axis_names), out.axis,
                        where))
                return false;
            return out.degrees_per_second != 0 ||
                   in_.fail(where,
                            "'degrees_per_second' must not be 0 (the camera would not move)");
        case cinematic_motion_kind::drift:
            return point(*at, "to", out.to, where, true) &&
                   in_.number(*at, "seconds", 1, 120, out.seconds, where, true) &&
                   choice(*at, "then",
                          std::span<const std::string_view>(screens::cinematic_drift_end_names),
                          out.then, where);
        case cinematic_motion_kind::chase:
            return in_.number(*at, "place_lag", 0, 1000, out.place_lag, where) &&
                   in_.number(*at, "turn_lag", 0, 1000, out.turn_lag, where);
        case cinematic_motion_kind::flyby:
            return in_.number(*at, "ahead", -most_place, most_place, out.ahead, where, true) &&
                   in_.number(*at, "side", -most_place, most_place, out.side, where) &&
                   in_.number(*at, "up", -most_place, most_place, out.up, where) &&
                   in_.number(*at, "replace_beyond", 1, 60000, out.replace_beyond, where, true);
        }
        return true;
    }

    /// Reads `auto`: the events that start the view by themselves.
    bool triggers(const json& from, cinematic_view& out, const std::string& view) {
        const auto at = from.find("auto");
        if (at == from.end())
            return true;
        if (!at->is_array() || at->size() > most_triggers)
            return in_.fail(view, "'auto' must be a list of at most " +
                                      std::to_string(most_triggers) + " shots");
        for (std::size_t i = 0; i < at->size(); ++i) {
            const std::string where = view + ".auto[" + std::to_string(i) + "]";
            const auto& one = (*at)[i];
            screens::cinematic_trigger trigger;
            if (!in_.keys(one, {"on", "seconds"}, where) ||
                !choice(one, "on",
                        std::span<const std::string_view>(screens::cinematic_event_names),
                        trigger.on, where, true) ||
                !in_.number(one, "seconds", 0, 60, trigger.seconds, where))
                return false;
            const bool lasting = trigger.on == cinematic_event::docked ||
                                 trigger.on == cinematic_event::dock_approach;
            if (trigger.seconds == 0 && !lasting)
                return in_.fail(
                    where,
                    "'seconds' 0 (as long as the event lasts) is only for "
                    "\"docked\" and \"dock_approach\"; \"" +
                        std::string(
                            screens::cinematic_event_names[static_cast<std::size_t>(trigger.on)]) +
                        "\" needs a time from 1 to 60");
            for (const auto& before : out.autos)
                if (before.on == trigger.on)
                    return in_.fail(
                        where,
                        "'on' names \"" +
                            std::string(screens::cinematic_event_names[static_cast<std::size_t>(
                                trigger.on)]) +
                            "\" twice in one view");
            out.autos.push_back(trigger);
        }
        return true;
    }

    /// Reads one view of `views`.
    bool view(const json& one, std::size_t index, cinematic_layout& l) {
        const std::string where = "views[" + std::to_string(index) + "]";
        cinematic_view v;
        if (!view_named(one, v, where))
            return false;
        for (std::size_t before = 0; before < l.views.size(); ++before)
            if (l.views[before].id == v.id)
                return in_.fail(where, "'id' \"" + v.id + "\" is given twice (views[" +
                                           std::to_string(before) + "] has it)");
        if (!view_rest(one, v, where))
            return false;
        l.views.push_back(std::move(v));
        return true;
    }

    /// Reads a view alone (see `read_cinematic_view`).
    bool view_alone(const json& one, cinematic_view& v, const std::string& where) {
        return view_named(one, v, where) && view_rest(one, v, where);
    }

    /// Reads a view's keys, its `id` and its `label`.
    bool view_named(const json& one, cinematic_view& v, const std::string& where) {
        return in_.keys(one,
                        {"id", "label", "at", "look_at", "frame", "roll", "fov", "for", "mode",
                         "motion", "shake", "cycle", "auto", "avoid_hulls"},
                        where) &&
               id(one, v.id, where) && label(one, v.label, where);
    }

    /// Reads the rest of a view: where its camera is and how it moves, and when it is shown.
    bool view_rest(const json& one, cinematic_view& v, const std::string& where) {
        if (!point(one, "at", v.at, where, true) || !point(one, "look_at", v.look_at, where) ||
            !choice(one, "frame", std::span<const std::string_view>(screens::cinematic_frame_names),
                    v.frame, where) ||
            !in_.number(one, "roll", -180, 180, v.roll, where) ||
            !in_.number(one, "fov", 20, 120, v.fov, where) ||
            !choice(one, "for", std::span<const std::string_view>(screens::cinematic_for_names),
                    v.for_, where) ||
            !choice(one, "mode", std::span<const std::string_view>(screens::cinematic_mode_names),
                    v.mode, where) ||
            !motion(one, v.motion, where) || !in_.number(one, "shake", 0, 200, v.shake, where) ||
            !in_.flag(one, "cycle", v.cycle, where) || !triggers(one, v, where) ||
            !in_.flag(one, "avoid_hulls", v.avoid_hulls, where))
            return false;
        return true;
    }

    /// Reads `views`.
    bool views(const json& from, cinematic_layout& l) {
        const auto at = from.find("views");
        if (at == from.end())
            return true;
        if (!at->is_array() || at->size() > cinematic_layout::most_views)
            return in_.fail("", "'views' must be a list of at most " +
                                    std::to_string(cinematic_layout::most_views) + " views");
        for (std::size_t i = 0; i < at->size(); ++i)
            if (!view((*at)[i], i, l))
                return false;
        return true;
    }

    /// Reads `glow`: the ship's glows.
    bool glows(const json& from, cinematic_layout& l) {
        const auto at = from.find("glow");
        if (at == from.end())
            return true;
        if (!at->is_array() || at->size() > cinematic_layout::most_glows)
            return in_.fail("", "'glow' must be a list of at most " +
                                    std::to_string(cinematic_layout::most_glows) + " glows");
        for (std::size_t i = 0; i < at->size(); ++i) {
            const std::string where = "glow[" + std::to_string(i) + "]";
            const auto& one = (*at)[i];
            screens::cinematic_glow glow;
            if (!in_.keys(one, {"at", "radius", "colour", "throttle"}, where) ||
                !point(one, "at", glow.at, where, true) ||
                !in_.number(one, "radius", 1, 2000, glow.radius, where, true) ||
                !in_.number(one, "colour", 0, 255, glow.colour, where, true) ||
                !in_.flag(one, "throttle", glow.throttle, where))
                return false;
            l.glows.push_back(glow);
        }
        return true;
    }

    /// Reads `burn_glow`: how the lamps of the drive's burn glow.
    bool burn_glow(const json& from, cinematic_layout& l) {
        const auto at = from.find("burn_glow");
        if (at == from.end())
            return true;
        auto& b = l.burn_glow;
        static constexpr std::array<std::string_view, 2> each{"triangle", "lamp"};
        int which = b.each_lamp ? 1 : 0;
        if (!in_.keys(*at, {"strength", "reach", "most", "each"}, "burn_glow") ||
            !in_.number(*at, "strength", 0, 100, b.look.strength, "burn_glow") ||
            !in_.number(*at, "reach", 10, 400, b.look.reach, "burn_glow") ||
            !in_.number(*at, "most", 0, 1000, b.look.most, "burn_glow") ||
            !choice(*at, "each", std::span<const std::string_view>(each), which, "burn_glow"))
            return false;
        b.each_lamp = which == 1;
        return true;
    }

    /// Reads `banner`: how the views' names are flashed.
    bool banner(const json& from, cinematic_layout& l) {
        const auto at = from.find("banner");
        if (at == from.end())
            return true;
        auto& b = l.banner;
        if (!in_.keys(*at, {"show", "seconds", "colour", "shadow", "outline", "font", "margin"},
                      "banner") ||
            !in_.flag(*at, "show", b.show, "banner") ||
            !in_.number(*at, "seconds", 1, 60, b.seconds, "banner") ||
            !in_.number(*at, "colour", 0, 255, b.colour, "banner") ||
            !in_.number(*at, "shadow", 0, 255, b.shadow, "banner") ||
            !in_.number(*at, "outline", 0, 255, b.outline, "banner") ||
            !choice(*at, "font",
                    std::span<const std::string_view>(screens::cinematic_banner_font_names),
                    b.font, "banner") ||
            !in_.number(*at, "margin", 0, 64, b.margin, "banner"))
            return false;
        if (b.shadow >= 0 && b.outline >= 0)
            return in_.fail("banner", "give 'shadow' or 'outline', not both (an outline is used in "
                                      "place of a shadow)");
        return true;
    }

    /// Reads `hud`: what is drawn over a view.
    bool hud(const json& from, cinematic_layout& l) {
        const auto at = from.find("hud");
        if (at == from.end())
            return true;
        if (!in_.keys(*at, {"port_readout"}, "hud"))
            return false;
        const auto one = at->find("port_readout");
        if (one == at->end())
            return true;
        const std::string where = "hud.port_readout";
        screens::port_readout_place p;
        int colour = p.colour, lit = p.lit;
        if (!in_.keys(*one, {"x", "y", "line", "colour", "lit", "shadow"}, where) ||
            !in_.number(*one, "x", 0, most_place, p.x, where, true) ||
            !in_.number(*one, "y", 0, most_place, p.y, where, true) ||
            !in_.number(*one, "line", 1, 200, p.line, where) ||
            !in_.number(*one, "colour", 0, 255, colour, where) ||
            !in_.number(*one, "lit", 0, 255, lit, where) ||
            !in_.number(*one, "shadow", 0, 255, p.shadow, where))
            return false;
        p.colour = static_cast<std::uint8_t>(colour);
        p.lit = static_cast<std::uint8_t>(lit);
        l.port_readout = p;
        return true;
    }

    /// Reads `free`: the free camera.
    bool free_camera(const json& from, cinematic_layout& l) {
        const auto at = from.find("free");
        if (at == from.end())
            return true;
        screens::cinematic_free free;
        if (!in_.keys(*at, {"allowed", "photo_mode", "speed", "max_distance", "solid"}, "free") ||
            !in_.flag(*at, "allowed", free.allowed, "free") ||
            !in_.flag(*at, "photo_mode", free.photo_mode, "free") ||
            !in_.number(*at, "speed", 1, 9600, free.speed, "free") ||
            !in_.number(*at, "max_distance", 1, 60000, free.max_distance, "free") ||
            !in_.flag(*at, "solid", free.solid, "free"))
            return false;
        l.free = free;
        return true;
    }

private:
    sequence::json_reader in_;
    int furthest_;
};

/// A whole number near the square root of `value` (the largest whose square is not above it).
std::int64_t isqrt(std::int64_t value) {
    std::int64_t root = 0;
    while ((root + 1) * (root + 1) <= value)
        ++root;
    return root;
}

} // namespace

core::result<screens::cinematic_layout> read_cinematic_layout(std::string_view text,
                                                              const std::string& file) {
    const auto doc = json::parse(text, nullptr, false);
    if (doc.is_discarded())
        return core::fail(core::errc::invalid,
                          file + ": is not JSON" + core::json_fault_note(text));
    record_reader r(file);
    auto& in = r.in();
    cinematic_layout l;
    const bool ok =
        in.keys(doc, {"muzzle", "glow", "burn_glow", "free", "banner", "hud", "views"}, "") &&
        [&] {
            cinematic_point muzzle;
            if (!r.point(doc, "muzzle", muzzle, ""))
                return false;
            if (doc.contains("muzzle"))
                l.muzzle = muzzle;
            return true;
        }() &&
        r.glows(doc, l) && r.burn_glow(doc, l) && r.free_camera(doc, l) && r.banner(doc, l) &&
        r.hud(doc, l) && r.views(doc, l);
    if (!ok)
        return std::unexpected(in.error());
    if (l.views.empty() && !(l.free && l.free->allowed))
        return core::fail(core::errc::invalid,
                          file + ": gives no view and no free camera: list at least one in "
                                 "'views', or allow the free camera ('free')");
    return l;
}

core::result<screens::cinematic_view> read_cinematic_view(const nlohmann::json& one,
                                                          const std::string& file,
                                                          const std::string& where, int furthest) {
    record_reader r(file, furthest);
    cinematic_view v;
    if (!r.view_alone(one, v, where))
        return std::unexpected(r.in().error());
    return v;
}

core::result<void> check_cinematic_game(const screens::cinematic_layout& layout,
                                        const cinematic_game& game, const std::string& file) {
    if (!game.wide_world)
        return core::fail(core::errc::invalid,
                          file + (layout.views.empty() ? ": free: only a game whose fights are in the "
                                                          "wide world has a free camera; "
                                                        : ": views: only a game whose fights are in "
                                                          "the wide world has views; ") +
                              "rules/fight_world.json must say \"world\": \"wide\"");
    if (game.launch_kinds == 0)
        for (std::size_t i = 0; i < layout.views.size(); ++i)
            if (layout.views[i].for_ == screens::cinematic_for::craft)
                return core::fail(core::errc::invalid,
                                  file + ": views[" + std::to_string(i) +
                                      "]: 'for' is \"craft\" and the game launches no craft "
                                      "(rules/fight_shape.json gives no 'launch_types'); use "
                                      "\"ship\" or \"both\"");
    return {};
}

std::vector<cinematic_warning> cinematic_warnings(const screens::cinematic_layout& layout) {
    using screens::cinematic_for;
    std::vector<cinematic_warning> out;
    const auto warn = [&](std::string place, std::string what) {
        out.push_back({std::move(place), std::move(what)});
    };
    for (std::size_t i = 0; i < layout.views.size(); ++i) {
        const auto& v = layout.views[i];
        const std::string place = "views[" + std::to_string(i) + "]";
        const std::string name = place + " (\"" + v.id + "\")";
        if (v.frame == screens::cinematic_frame::ship && v.at == v.look_at)
            warn(place, name + ": 'at' and 'look_at' are the same point, so the camera has "
                               "nothing to aim at (give 'look_at', which is the ship's centre "
                               "when left out)");
        if (v.frame == screens::cinematic_frame::ship_and_target && v.look_at != cinematic_point{})
            warn(place, name +
                            ": 'look_at' is used by a \"ship_and_target\" view only while it has "
                            "no target (with one, the camera aims between the ship and the "
                            "target)");
        const std::int64_t x = v.at.x, y = v.at.y, z = v.at.z;
        if (v.motion.kind == screens::cinematic_motion_kind::flyby) {
            const std::int64_t ahead = v.motion.ahead, side = v.motion.side, up = v.motion.up;
            const std::int64_t beyond = v.motion.replace_beyond;
            const std::int64_t squared = ahead * ahead + side * side + up * up;
            if (squared > beyond * beyond)
                warn(place, name + ": the flyby puts the camera " + std::to_string(isqrt(squared)) +
                                " units from the ship, which is farther than 'replace_beyond' (" +
                                std::to_string(v.motion.replace_beyond) +
                                "): it would be put again at every tick and never stay still in "
                                "the world");
        }
        const auto distance = isqrt(x * x + y * y + z * z);
        if (distance > far_place)
            warn(place, name + ": 'at' is " + std::to_string(distance) +
                            " units from the ship's centre, farther than " +
                            std::to_string(far_place) + ": the ship would be a few pixels across");
        if (!v.cycle && v.autos.empty())
            warn(place, name + ": is not in the cinematic key's cycle ('cycle' is false) and has "
                               "no automatic shot ('auto'): only a docking port's 'camera' can "
                               "show it");
    }
    // (The key goes through the views of each kind of ship; one with none in the cycle does
    // nothing.)
    for (const auto kind : {cinematic_for::ship, cinematic_for::craft}) {
        bool any = false, cycled = false;
        for (const auto& v : layout.views)
            if (v.for_ == kind || v.for_ == cinematic_for::both) {
                any = true;
                cycled = cycled || v.cycle;
            }
        if (any && !cycled)
            warn("views",
                 std::string("no view for the ") +
                     std::string(screens::cinematic_for_names[static_cast<std::size_t>(kind)]) +
                     " is in the cinematic key's cycle ('cycle' is false in every one), "
                     "so the key does nothing there");
    }
    // (An event shows the first view that has it; a later view for the same ship never starts. A
    // view for both is shadowed only where the earlier views with the event together cover the ship
    // and the craft: one for the ship and one for the craft take every start of a later one for
    // both.)
    const auto kinds_of = [](cinematic_for f) {
        return f == cinematic_for::ship ? 1 : f == cinematic_for::craft ? 2 : 3;
    };
    for (std::size_t i = 0; i < layout.views.size(); ++i) {
        std::vector<screens::cinematic_event> told;
        for (const auto& trigger : layout.views[i].autos) {
            if (std::ranges::find(told, trigger.on) != told.end())
                continue;
            told.push_back(trigger.on);
            int covered = 0;
            std::optional<std::size_t> first;
            for (std::size_t before = 0; before < i; ++before) {
                const auto& other = layout.views[before];
                const bool has = std::ranges::any_of(
                    other.autos, [&](const auto& t) { return t.on == trigger.on; });
                const int kinds = kinds_of(other.for_);
                if (has && (kinds & kinds_of(layout.views[i].for_)) != 0) {
                    covered |= kinds;
                    if (!first)
                        first = before;
                }
            }
            const int mine = kinds_of(layout.views[i].for_);
            if (first && (mine & ~covered) == 0)
                warn("views[" + std::to_string(i) + "]",
                     "views[" + std::to_string(i) + "] (\"" + layout.views[i].id +
                         "\"): the event \"" +
                         std::string(
                             screens::cinematic_event_names[static_cast<std::size_t>(trigger.on)]) +
                         "\" already starts views[" + std::to_string(*first) + "] (\"" +
                         layout.views[*first].id +
                         "\"), which is used first, so this shot never starts");
        }
    }
    if (layout.free && layout.free->photo_mode && !layout.free->allowed)
        warn("free", "'photo_mode' is true and 'allowed' is not: photo mode needs the free camera");
    return out;
}

std::string port_camera_problem(const screens::cinematic_layout* layout, std::string_view port,
                                std::string_view camera) {
    const std::string head = "rules/ports.json: " + std::string(port) + ": 'camera' ";
    if (!layout)
        return head + "names the view \"" + std::string(camera) +
               "\", and the game has no layouts/cinematic.json to give it";
    if (layout->find(camera))
        return {};
    std::string names;
    for (const auto& v : layout->views)
        names += (names.empty() ? "" : ", ") + v.id;
    return head + "names the view \"" + std::string(camera) +
           "\", which layouts/cinematic.json does not have (its views: " +
           (names.empty() ? "none" : names) + ")";
}

} // namespace starspeed::games::supply
