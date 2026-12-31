#include "games/wide/supply/cockpit_content_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"
#include "games/wide/supply/hit_boxes_json.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

/// Notes the first thing wrong in a file, as a message naming the file and the place.
class reader {
public:
    reader(const std::string& where, const ui::own_colours& own) : where_(where), own_(own) {}

    bool failed() const { return !error_.empty(); }
    core::error error() const { return {core::errc::invalid, where_ + ": " + error_}; }
    bool fail(const std::string& place, const std::string& why) {
        if (error_.empty())
            error_ = (place.empty() ? "" : place + ": ") + why;
        return false;
    }

    /// Whether `in` is an object that has only the keys `allowed`, and those of `passed_over`,
    /// which are not read (keys that were once read and are now left alone, so that an older file
    /// still loads).
    bool keys(const json& in, std::initializer_list<const char*> allowed, const std::string& place,
              std::initializer_list<const char*> passed_over = {}) {
        if (!in.is_object())
            return fail(place, core::tr("cockpit_content_json.must_object"));
        const auto named = [](std::initializer_list<const char*> list, const std::string& key) {
            return std::ranges::any_of(list, [&](const char* k) { return key == k; });
        };
        for (const auto& [key, value] : in.items())
            if (!named(allowed, key) && !named(passed_over, key))
                return fail(place, core::tr("cockpit_content_json.not_key_here", {key}));
        return true;
    }
    /// A whole number from `low` to `high`.
    bool whole(const json& v, long long low, long long high, long long& out,
               const std::string& place) {
        if (!v.is_number_integer() || v.get<long long>() < low || v.get<long long>() > high)
            return fail(place, core::tr("cockpit_content_json.must_whole_number_from",
                                        {std::to_string(low), std::to_string(high)}));
        out = v.get<long long>();
        return true;
    }
    /// A colour: a palette entry, or one that is put in one.
    bool colour(const json& v, int& out, const std::string& place) {
        std::string why;
        // (Told of by its key: the last name in quotes of the place.)
        const auto end = place.rfind('\''), start = end ? place.rfind('\'', end - 1) : end;
        const auto key = start == std::string::npos || end == std::string::npos
                             ? std::string("colour")
                             : place.substr(start + 1, end - start - 1);
        const auto read = sequence::colour_of(v, key, 0, own_.names, why);
        if (!read)
            return fail(place, why);
        out = !ui::is_own_colour(*read) ? *read : (own_.entry ? own_.entry(*read) : 0);
        return true;
    }
    /// A plain name: letters, digits, '.', '-' and '_', not beginning with '.'.
    bool plain_name(const json& v, std::string& out, const std::string& place) {
        const bool ok = v.is_string() && !v.get<std::string>().empty() &&
                        v.get<std::string>().size() <= 64 && v.get<std::string>().front() != '.' &&
                        std::ranges::all_of(v.get<std::string>(), [](char c) {
                            return std::isalnum(static_cast<unsigned char>(c)) || c == '.' ||
                                   c == '-' || c == '_';
                        });
        if (!ok)
            return fail(place, core::tr("cockpit_content_json.must_plain_name"));
        out = v.get<std::string>();
        return true;
    }
    /// Exactly `count` whole numbers from `low` to `high` in `v`, into `out` (of that size).
    template <typename T>
    bool numbers(const json& v, std::size_t count, long long low, long long high, T* out,
                 const std::string& place) {
        if (!v.is_array() || v.size() != count)
            return fail(place, core::tr("cockpit_content_json.must_list_whole_numbers",
                                        {std::to_string(count)}));
        for (std::size_t i = 0; i < count; ++i) {
            long long n = 0;
            if (!whole(v[i], low, high, n, place + " " + std::to_string(i)))
                return false;
            out[i] = static_cast<T>(n);
        }
        return true;
    }
    /// `count` colours of three numbers from 0 to 63 each.
    bool colours(const json& v, std::size_t count, std::array<std::uint8_t, 3>* out,
                 const std::string& place) {
        if (!v.is_array() || v.size() != count)
            return fail(
                place, core::tr("cockpit_content_json.must_list_colours", {std::to_string(count)}));
        for (std::size_t i = 0; i < count; ++i)
            if (!numbers(v[i], 3, 0, 63, out[i].data(), place + " " + std::to_string(i)))
                return false;
        return true;
    }

private:
    std::string where_, error_;
    const ui::own_colours& own_;
};

/// A list at `key` of `in`, if there is one: its elements, or null.
const json* list_at(const json& in, const char* key) {
    const auto at = in.find(key);
    return at == in.end() ? nullptr : &*at;
}

/// `directions`: one to sixteen, each three whole numbers that are not all zero.
bool read_scenery_directions(reader& r, const json& v, cockpit_content& out) {
    auto& s = out.scenery;
    if (const auto* d = list_at(v, "directions")) {
        if (!d->is_array() || d->empty() || d->size() > 16)
            return r.fail(core::tr("cockpit_content_json.scenery_directions"),
                          core::tr("cockpit_content_json.must_list_1_16_directions"));
        for (std::size_t i = 0; i < d->size(); ++i) {
            std::array<int, 3> at{};
            if (!r.numbers(
                    (*d)[i], 3, -32768, 32767, at.data(),
                    core::tr("cockpit_content_json.scenery_directions_2", {std::to_string(i)})))
                return false;
            if (at[0] == 0 && at[1] == 0 && at[2] == 0)
                return r.fail(
                    core::tr("cockpit_content_json.scenery_directions_2", {std::to_string(i)}),
                    core::tr("cockpit_content_json.must_not_all_zero"));
            s.directions.push_back(at);
        }
    }
    return true;
}

/// `name` in lower case (a system's name in a pack's record is matched in lower case).
std::string lower_case(std::string name) {
    std::ranges::transform(name, name.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name;
}

/// The two bodies of a system, each optional: `world` (its radius in world units, the side its sun
/// stands on) and `sun` (its radius, distance from the world in degrees, a system's own distances
/// and the turn of its model). (`folder` and the world's `light` were the flat discs' and are
/// passed over.)
bool read_scenery_pair(reader& r, const json& v, cockpit_content& out) {
    auto& s = out.scenery;
    if (const auto* w = list_at(v, "world")) {
        if (!r.keys(*w, {"body_radius", "sun_side"}, core::tr("cockpit_content_json.scenery_world"),
                    {"folder", "light"}))
            return false;
        if (const auto* n = list_at(*w, "body_radius")) {
            long long value = 0;
            if (!r.whole(*n, 1, 1 << 24, value,
                         core::tr("cockpit_content_json.scenery_world_body_radius")))
                return false;
            s.world_radius = value;
        }
        if (const auto* l = list_at(*w, "sun_side")) {
            if (!r.numbers(*l, 2, -32768, 32767, s.sun_side.data(),
                           core::tr("cockpit_content_json.scenery_world_sun_side")))
                return false;
            if (s.sun_side[0] == 0 && s.sun_side[1] == 0)
                return r.fail(core::tr("cockpit_content_json.scenery_world_sun_side"),
                              core::tr("cockpit_content_json.must_not_both_zero"));
        }
    }
    if (const auto* d = list_at(v, "sun")) {
        auto& sun = s.sun;
        if (!r.keys(*d, {"body_radius", "offset_degrees", "offsets", "turn_seconds"},
                    core::tr("cockpit_content_json.scenery_sun"), {"folder"}))
            return false;
        const auto* radius = list_at(*d, "body_radius");
        const auto* offset = list_at(*d, "offset_degrees");
        if (!radius)
            return r.fail(core::tr("cockpit_content_json.scenery_sun"),
                          core::tr("cockpit_content_json.body_radius_needed"));
        if (!offset)
            return r.fail(core::tr("cockpit_content_json.scenery_sun"),
                          core::tr("cockpit_content_json.offset_degrees_needed"));
        long long n = 0;
        if (!r.whole(*radius, 1, 1 << 24, n,
                     core::tr("cockpit_content_json.scenery_sun_body_radius")))
            return false;
        sun.body_radius = n;
        if (!r.whole(*offset, 1, 89, n,
                     core::tr("cockpit_content_json.scenery_sun_offset_degrees")))
            return false;
        sun.offset_degrees = static_cast<int>(n);
        if (const auto* o = list_at(*d, "offsets")) {
            if (!o->is_object())
                return r.fail(core::tr("cockpit_content_json.scenery_sun_offsets"),
                              core::tr("cockpit_content_json.must_object"));
            if (o->size() > 64)
                return r.fail(core::tr("cockpit_content_json.scenery_sun_offsets"),
                              core::tr("cockpit_content_json.must_have_most_64_systems"));
            for (const auto& [name, value] : o->items()) {
                const auto place = core::tr("cockpit_content_json.scenery_sun_offsets_2", {name});
                std::string plain;
                if (!r.plain_name(json(name), plain, place) || !r.whole(value, 1, 89, n, place))
                    return false;
                // (A system is named in lower case: a name in capitals is read as that name.)
                if (!sun.offsets.emplace(lower_case(name), static_cast<int>(n)).second)
                    return r.fail(place,
                                  core::tr("cockpit_content_json.names_system_twice_case_name"));
            }
        }
        if (const auto* t = list_at(*d, "turn_seconds")) {
            if (!r.whole(*t, 0, 86400, n,
                         core::tr("cockpit_content_json.scenery_sun_turn_seconds")))
                return false;
            sun.turn_seconds = static_cast<int>(n);
        }
        sun.present = true;
    }
    return true;
}

/// The bodies as models: `set` (a plain name) and `places`, by a system's name in lower case, each
/// with the `model` of its world (needed), a `still` mesh, its `sun`, the `axis` of the world's
/// turn and its `light` (three whole numbers each, or "eye" for the light), `turn_seconds` and
/// `turned`.
bool read_scenery_models(reader& r, const json& v, cockpit_content& out) {
    const auto* m = list_at(v, "models");
    if (!m)
        return true;
    auto& models = out.scenery.models;
    const std::string top = core::tr("cockpit_content_json.scenery_models");
    if (!r.keys(*m, {"set", "places"}, top))
        return false;
    const auto* set = list_at(*m, "set");
    const auto* places = list_at(*m, "places");
    if (!set)
        return r.fail(top, core::tr("cockpit_content_json.set_needed"));
    if (!places)
        return r.fail(top, core::tr("cockpit_content_json.places_needed"));
    if (!r.plain_name(*set, models.set, top + " 'set'"))
        return false;
    if (!places->is_object() || places->empty() || places->size() > 64)
        return r.fail(core::tr("cockpit_content_json.places", {top}),
                      core::tr("cockpit_content_json.must_object_1_64_systems"));
    for (const auto& [name, body] : places->items()) {
        const auto where = top + " 'places' '" + name + "'";
        std::string plain;
        if (!r.plain_name(json(name), plain, where))
            return false;
        if (!r.keys(body,
                    {"model", "still", "sun", "axis", "light", "turn_seconds", "turned",
                     "world_mass", "sun_mass", "world_radar_colour", "sun_radar_colour"},
                    where))
            return false;
        cockpit_content::scenery_look::models_look::place place;
        const auto* model = list_at(body, "model");
        if (!model)
            return r.fail(where, core::tr("cockpit_content_json.model_needed"));
        if (!r.plain_name(*model, place.model, where + " 'model'"))
            return false;
        if (const auto* a = list_at(body, "still");
            a && !r.plain_name(*a, place.still, where + " 'still'"))
            return false;
        if (const auto* a = list_at(body, "sun");
            a && !r.plain_name(*a, place.sun, where + " 'sun'"))
            return false;
        const auto direction = [&](const char* key, std::array<int, 3>& to) {
            const auto* a = list_at(body, key);
            if (!a)
                return true;
            const auto here = where + " '" + key + "'";
            if (!r.numbers(*a, 3, -32768, 32767, to.data(), here))
                return false;
            if (to[0] == 0 && to[1] == 0 && to[2] == 0)
                return r.fail(here, core::tr("cockpit_content_json.must_not_all_zero"));
            return true;
        };
        if (!direction("axis", place.axis))
            return false;
        if (const auto* a = list_at(body, "light")) {
            if (a->is_string()) {
                if (a->get<std::string>() != "eye")
                    return r.fail(core::tr("cockpit_content_json.light", {where}),
                                  core::tr("cockpit_content_json.must_eye_list_3"));
            } else {
                if (!direction("light", place.light))
                    return false;
                place.lit_from_eye = false;
            }
        }
        long long n = 0;
        if (const auto* a = list_at(body, "turn_seconds")) {
            if (!r.whole(*a, 0, 86400, n, core::tr("cockpit_content_json.turn_seconds", {where})))
                return false;
            place.turn_seconds = static_cast<int>(n);
        }
        if (const auto* a = list_at(body, "turned")) {
            if (!r.whole(*a, 0, 65535, n, where + " 'turned'"))
                return false;
            place.turned = static_cast<int>(n);
        }
        for (const auto& [key, to] :
             {std::pair{"world_mass", &place.world_mass}, std::pair{"sun_mass", &place.sun_mass}}) {
            const auto* a = list_at(body, key);
            if (!a)
                continue;
            if (!r.whole(*a, 0, 2147483647, n, where + " '" + key + "'"))
                return false;
            *to = static_cast<std::int32_t>(n);
        }
        for (const auto& [key, to] : {std::pair{"world_radar_colour", &place.world_radar_colour},
                                      std::pair{"sun_radar_colour", &place.sun_radar_colour}}) {
            const auto* a = list_at(body, key);
            if (!a)
                continue;
            if (!r.colour(*a, *to, where + " '" + key + "'"))
                return false;
        }
        // (A system is named in lower case: a name in capitals is read as that name.)
        if (!models.places.emplace(lower_case(name), std::move(place)).second)
            return r.fail(where, core::tr("cockpit_content_json.names_system_twice_case_name"));
    }
    models.present = true;
    return true;
}

using port_look = cockpit_content::scenery_look::second_look::place::port_look;

/// A port's `at`, `turn` and `out` (`at` needed).
bool read_port_mark(reader& r, const json& v, const std::string& here, port_look& port) {
    const auto* mark = list_at(v, "at");
    if (!mark)
        return r.fail(here, core::tr("cockpit_content_json.port_has_no_give_mark"));
    if (!r.numbers(*mark, 3, -(1 << 20), 1 << 20, port.at.data(), here + " 'at'"))
        return false;
    if (const auto* t = list_at(v, "turn");
        t && !r.numbers(*t, 3, -32768, 32767, port.turn.data(), here + " 'turn'"))
        return false;
    if (const auto* a = list_at(v, "out")) {
        std::array<int, 3> way{};
        if (!r.numbers(*a, 3, -32768, 32767, way.data(), here + " 'out'"))
            return false;
        if (way[0] == 0 && way[1] == 0 && way[2] == 0)
            return r.fail(core::tr("cockpit_content_json.out", {here}),
                          core::tr("cockpit_content_json.all_three_numbers_zero_which"));
        port.out = way;
    }
    return true;
}

/// A body's `dock` (one port, with its limits and words).
bool read_dock(reader& r, const json& v, const std::string& here, port_look& port) {
    if (!r.keys(v,
                {"at", "turn", "out", "tolerance", "approach", "speed", "lined", "hold", "docked"},
                here) ||
        !read_port_mark(r, v, here, port))
        return false;
    const auto whole = [&](const char* key, long long low, long long high, int& to) {
        const auto* a = list_at(v, key);
        if (!a)
            return true;
        long long m = 0;
        if (!r.whole(*a, low, high, m, here + " '" + key + "'"))
            return false;
        to = static_cast<int>(m);
        return true;
    };
    if (!whole("tolerance", 1, 65536, port.tolerance) ||
        !whole("approach", 1, 65536, port.approach) || !whole("speed", 0, 255, port.speed) ||
        !whole("lined", 0, 32767, port.lined) || !whole("hold", 1, 65535, port.hold))
        return false;
    if (const auto* t = list_at(v, "docked")) {
        if (!t->is_string() || t->get<std::string>().size() > 80)
            return r.fail(core::tr("cockpit_content_json.docked", {here}),
                          core::tr("cockpit_content_json.must_text_most_80_characters"));
        port.docked = t->get<std::string>();
    }
    if (port.approach < port.tolerance)
        return r.fail(core::tr("cockpit_content_json.approach", {here}),
                      core::tr("cockpit_content_json.must_not_under_tolerance"));
    return true;
}

/// One record of a body's `ports`: its name and geometry. `system` is the body's system.
bool read_listed_port(reader& r, const json& v, const std::string& system, const std::string& here,
                      port_look& port) {
    if (!v.is_object())
        return r.fail(here, core::tr("cockpit_content_json.port_must_object_id_airlock"));
    for (const auto& [key, value] : v.items())
        if (key != "id" && key != "at" && key != "turn" && key != "out")
            return r.fail(here, core::tr("cockpit_content_json.key_not_known_here_listed", {key}));
    const auto* id = list_at(v, "id");
    if (!id)
        return r.fail(here, core::tr("cockpit_content_json.port_has_no_id_give"));
    if (!r.plain_name(*id, port.id, here + " 'id'"))
        return false;
    // (A port is named `<system>.<id>`, and the name stays short.)
    if (system.size() + 1 + port.id.size() > 64)
        return r.fail(core::tr("cockpit_content_json.id", {here}),
                      core::tr("cockpit_content_json.ports_full_name_systems_name"));
    return read_port_mark(r, v, here, port);
}

/// A body's ports: its list `ports`, or the one of its `dock`, or none.
bool read_body_ports(reader& r, const json& body, const std::string& system,
                     const std::string& where, std::vector<port_look>& out) {
    const auto* dock = list_at(body, "dock");
    const auto* list = list_at(body, "ports");
    if (dock && list)
        return r.fail(where, core::tr("cockpit_content_json.body_gives_both_dock_ports"));
    if (dock) {
        port_look port;
        if (!read_dock(r, *dock, where + " 'dock'", port))
            return false;
        out.push_back(std::move(port));
    }
    if (!list)
        return true;
    if (!list->is_array() || list->empty() || list->size() > 8)
        return r.fail(core::tr("cockpit_content_json.ports", {where}),
                      core::tr("cockpit_content_json.give_list_1_8_ports"));
    for (std::size_t i = 0; i < list->size(); ++i) {
        const auto here = where + " 'ports' " + std::to_string(i);
        port_look port;
        if (!read_listed_port(r, (*list)[i], system, here, port))
            return false;
        if (std::ranges::any_of(out, [&](const port_look& p) { return p.id == port.id; }))
            return r.fail(core::tr("cockpit_content_json.id", {here}),
                          core::tr("cockpit_content_json.two_ports_body_named_give", {port.id}));
        out.push_back(std::move(port));
    }
    return true;
}

/// The second bodies: `place_distance` (optional, the world distance the places are given at) and
/// `places`, by a system's name in lower case, each with its `model` and `body_radius` (needed),
/// `place` (`[right, above, towards]` from the world's middle, whole numbers; towards is checked
/// once the bodies are read, see `check_second_places`), and the `axis`, `light`, `turn_seconds`
/// and `turned` of a model, its mass, radar colour, hull and ports. It needs the models. (`folder`
/// and a place's `picture` were the flat discs' and are passed over.)
bool read_scenery_second(reader& r, const json& v, cockpit_content& out) {
    const auto* m = list_at(v, "second");
    if (!m)
        return true;
    auto& s = out.scenery;
    const std::string top = core::tr("cockpit_content_json.scenery_second");
    if (!r.keys(*m, {"place_distance", "places"}, top, {"folder"}))
        return false;
    const auto* places = list_at(*m, "places");
    if (!places)
        return r.fail(top, core::tr("cockpit_content_json.places_needed"));
    if (const auto* d = list_at(*m, "place_distance")) {
        long long n = 0;
        if (!r.whole(*d, 1, 1 << 24, n, core::tr("cockpit_content_json.place_distance", {top})))
            return false;
        s.second.place_distance = n;
    }
    if (!s.models.present)
        return r.fail(top, core::tr("cockpit_content_json.needs_models"));
    if (!places->is_object() || places->empty() || places->size() > 64)
        return r.fail(core::tr("cockpit_content_json.places", {top}),
                      core::tr("cockpit_content_json.must_object_1_64_systems"));
    for (const auto& [name, body] : places->items()) {
        const auto where = top + " 'places' '" + name + "'";
        std::string plain;
        if (!r.plain_name(json(name), plain, where))
            return false;
        if (!r.keys(body,
                    {"model", "body_radius", "place", "axis", "light", "turn_seconds", "turned",
                     "body_mass", "radar_colour", "hull", "hull_unit", "dock", "ports"},
                    where, {"picture"}))
            return false;
        cockpit_content::scenery_look::second_look::place place;
        const auto* model = list_at(body, "model");
        if (!model)
            return r.fail(where, core::tr("cockpit_content_json.model_needed"));
        if (!r.plain_name(*model, place.model, where + " 'model'"))
            return false;
        long long n = 0;
        const auto* radius = list_at(body, "body_radius");
        if (!radius)
            return r.fail(where, core::tr("cockpit_content_json.body_radius_needed"));
        if (!r.whole(*radius, 1, 1 << 24, n, core::tr("cockpit_content_json.body_radius", {where})))
            return false;
        place.body_radius = n;
        const auto* at = list_at(body, "place");
        if (!at)
            return r.fail(where, core::tr("cockpit_content_json.place_needed"));
        if (!r.numbers(*at, 3, -(1 << 24), 1 << 24, place.at.data(), where + " 'place'"))
            return false;
        const auto direction = [&](const char* key, std::array<int, 3>& to) {
            const auto* a = list_at(body, key);
            if (!a)
                return true;
            const auto here = where + " '" + key + "'";
            if (!r.numbers(*a, 3, -32768, 32767, to.data(), here))
                return false;
            if (to[0] == 0 && to[1] == 0 && to[2] == 0)
                return r.fail(here, core::tr("cockpit_content_json.must_not_all_zero"));
            return true;
        };
        if (!direction("axis", place.axis))
            return false;
        if (const auto* a = list_at(body, "light")) {
            if (a->is_string()) {
                if (a->get<std::string>() != "eye")
                    return r.fail(core::tr("cockpit_content_json.light", {where}),
                                  core::tr("cockpit_content_json.must_eye_list_3"));
            } else {
                if (!direction("light", place.light))
                    return false;
                place.lit_from_eye = false;
            }
        }
        if (const auto* a = list_at(body, "turn_seconds")) {
            if (!r.whole(*a, 0, 86400, n, core::tr("cockpit_content_json.turn_seconds", {where})))
                return false;
            place.turn_seconds = static_cast<int>(n);
        }
        if (const auto* a = list_at(body, "turned")) {
            if (!r.whole(*a, 0, 65535, n, where + " 'turned'"))
                return false;
            place.turned = static_cast<int>(n);
        }
        if (const auto* a = list_at(body, "radar_colour")) {
            if (!r.colour(*a, place.radar_colour,
                          core::tr("cockpit_content_json.radar_colour", {where})))
                return false;
        }
        if (const auto* a = list_at(body, "body_mass")) {
            if (!r.whole(*a, 0, 2147483647, n, core::tr("cockpit_content_json.body_mass", {where})))
                return false;
            place.body_mass = static_cast<std::int32_t>(n);
        }
        if (const auto* a = list_at(body, "hull_unit")) {
            if (!r.whole(*a, 1, 64, n, core::tr("cockpit_content_json.hull_unit", {where})))
                return false;
            place.hull_unit = static_cast<int>(n);
        }
        if (const auto* a = list_at(body, "hull")) {
            auto boxes = read_hit_box_list(*a, where, "'hull'");
            if (!boxes)
                return r.fail(core::tr("cockpit_content_json.hull", {where}),
                              boxes.error().message);
            place.hull = std::move(*boxes);
            // (What the contact maths holds: no box beyond 262,144 units from the middle.)
            for (const auto& b : place.hull)
                for (const long long v :
                     {static_cast<long long>(b.x), static_cast<long long>(b.y),
                      static_cast<long long>(b.z), static_cast<long long>(b.x + b.dx),
                      static_cast<long long>(b.y + b.dy), static_cast<long long>(b.z + b.dz)})
                    if (std::llabs(v) * place.hull_unit > 262144)
                        return r.fail(core::tr("cockpit_content_json.hull", {where}),
                                      core::tr("cockpit_content_json.has_box_beyond_262_144"));
        }
        if (!read_body_ports(r, body, name, where, place.ports))
            return false;
        if (!s.second.places.emplace(lower_case(name), std::move(place)).second)
            return r.fail(where, core::tr("cockpit_content_json.names_system_twice_case_name"));
    }
    s.second.present = true;
    return true;
}

/// The bodies as bodies of the fight's space: `world_distance` and `sun_distance` (both needed, in
/// whole units, the sun's at least the world's). It needs the models, the directions and the
/// world's radius that place the bodies, a world radius a keep-out sphere can have, and a sun that
/// stays so.
bool read_scenery_bodies(reader& r, const json& v, cockpit_content& out) {
    const auto* b = list_at(v, "bodies");
    if (!b)
        return true;
    const std::string top = core::tr("cockpit_content_json.scenery_bodies");
    if (!r.keys(*b, {"world_distance", "sun_distance", "world_mass", "sun_mass"}, top))
        return false;
    auto& s = out.scenery;
    long long n = 0;
    for (const auto& [key, to] : {std::pair{"world_distance", &s.bodies.world_distance},
                                  std::pair{"sun_distance", &s.bodies.sun_distance}}) {
        const auto* a = list_at(*b, key);
        if (!a)
            return r.fail(top, core::tr("cockpit_content_json.needed", {key}));
        if (!r.whole(*a, 1, 4000000, n, top + " '" + key + "'"))
            return false;
        *to = static_cast<int>(n);
    }
    for (const auto& [key, to] : {std::pair{"world_mass", &s.bodies.world_mass},
                                  std::pair{"sun_mass", &s.bodies.sun_mass}}) {
        const auto* a = list_at(*b, key);
        if (!a)
            continue;
        if (!r.whole(*a, 0, 2147483647, n, top + " '" + key + "'"))
            return false;
        *to = static_cast<std::int32_t>(n);
    }
    if (s.bodies.sun_distance < s.bodies.world_distance)
        return r.fail(core::tr("cockpit_content_json.sun_distance", {top}),
                      core::tr("cockpit_content_json.must_least_world_distance"));
    if (!s.models.present)
        return r.fail(top, core::tr("cockpit_content_json.needs_models"));
    if (s.directions.empty() || s.world_radius <= 0)
        return r.fail(top, core::tr("cockpit_content_json.needs_directions_worlds_body_radius"));
    if (s.world_radius > 8388607)
        return r.fail(top, core::tr("cockpit_content_json.needs_world_body_radius_most"));
    if (s.sun.present &&
        s.sun.body_radius * s.bodies.sun_distance / s.bodies.world_distance > 8388607)
        return r.fail(top, core::tr("cockpit_content_json.makes_sun_larger_than_8388607"));
    for (const auto& [name, place] : s.second.places) {
        if (place.body_radius > 8388607)
            return r.fail(top,
                          core::tr("cockpit_content_json.needs_second_body_body_radius", {name}));
        // (The body stands the world's distance along, moved by the place scaled by the world's
        // distance over `place_distance`; counted by the sum of the place's parts, which the move
        // cannot pass, it must stay within the fight's space: 1.5 * 2^30 fine units, 256 to a
        // unit.)
        const std::int64_t moved =
            (std::int64_t{std::abs(place.at[0])} + std::abs(place.at[1]) + std::abs(place.at[2])) *
            s.bodies.world_distance /
            std::max<std::int64_t>(1, s.second.place_distance > 0 ? s.second.place_distance
                                                                  : s.bodies.world_distance);
        if ((s.bodies.world_distance + moved) * 256 > 3 * (std::int64_t{1} << 29))
            return r.fail(top,
                          core::tr("cockpit_content_json.puts_second_body_outside_fights", {name}));
    }
    s.bodies.present = true;
    return true;
}

/// The world and the sun at their true size, as bodies of the fight's sky: by a system's name, each
/// body's `radius`, `mass`, `mass_shift` and `radar_colour`. It needs `bodies` (what places them)
/// and keeps each body within the 2^40 units the sky reaches, at the distance that gives it the
/// look `bodies` gives it.
bool read_scenery_sky(reader& r, const json& v, cockpit_content& out) {
    const auto* m = list_at(v, "sky");
    if (!m)
        return true;
    auto& s = out.scenery;
    const std::string top = core::tr("cockpit_content_json.scenery_sky");
    if (!r.keys(*m, {"places"}, top))
        return false;
    const auto* places = list_at(*m, "places");
    if (!places)
        return r.fail(top, core::tr("cockpit_content_json.places_needed"));
    if (!s.bodies.present)
        return r.fail(top, core::tr("cockpit_content_json.needs_bodies"));
    if (!places->is_object() || places->empty() || places->size() > 64)
        return r.fail(core::tr("cockpit_content_json.places", {top}),
                      core::tr("cockpit_content_json.must_object_1_64_systems"));
    constexpr long long reach = 1ll << 40;
    // The apparent radius of the sun at `sun_distance` (as the bodies place it): the true radius
    // and distance keep the ratio of the two.
    const long long sun_seen =
        s.sun.present ? std::max<long long>(1, std::int64_t{s.sun.body_radius} *
                                                   s.bodies.sun_distance / s.bodies.world_distance)
                      : 0;
    for (const auto& [name, place_json] : places->items()) {
        const auto where = top + " 'places' '" + name + "'";
        std::string plain;
        if (!r.plain_name(json(name), plain, where))
            return false;
        if (!r.keys(place_json, {"world", "sun"}, where))
            return false;
        cockpit_content::scenery_look::sky_look::place place;
        for (const char* which : {"world", "sun"}) {
            const auto* b = list_at(place_json, which);
            if (!b)
                continue;
            const auto here = where + " '" + which + "'";
            if (!r.keys(*b, {"radius", "mass", "mass_shift", "radar_colour"}, here))
                return false;
            cockpit_content::scenery_look::sky_look::body body;
            long long n = 0;
            const auto* radius = list_at(*b, "radius");
            if (!radius)
                return r.fail(here, core::tr("cockpit_content_json.radius_needed"));
            if (!r.whole(*radius, 1, reach, n, here + " 'radius'"))
                return false;
            body.radius = n;
            if (const auto* a = list_at(*b, "mass")) {
                if (!r.whole(*a, 0, 1ll << 48, n, here + " 'mass'"))
                    return false;
                body.mass = static_cast<std::uint64_t>(n);
            }
            if (const auto* a = list_at(*b, "mass_shift")) {
                if (!r.whole(*a, 0, 24, n, core::tr("cockpit_content_json.mass_shift", {here})))
                    return false;
                body.mass_shift = static_cast<int>(n);
            }
            if (const auto* a = list_at(*b, "radar_colour")) {
                if (!r.colour(*a, body.radar_colour,
                              core::tr("cockpit_content_json.radar_colour", {here})))
                    return false;
            }
            const bool is_world = std::string_view(which) == "world";
            if (!is_world && !s.sun.present)
                return r.fail(here, core::tr("cockpit_content_json.needs_scenerys_sun"));
            // (How far off it stands: its radius over the look's radius, times the look's
            // distance.)
            const long long seen = is_world ? s.world_radius : sun_seen;
            const long long distance_seen =
                is_world ? s.bodies.world_distance : s.bodies.sun_distance;
            if (seen <= 0 || body.radius > reach / distance_seen * seen + seen)
                return r.fail(core::tr("cockpit_content_json.radius", {here}),
                              core::tr("cockpit_content_json.puts_body_farther_than_2"));
            (is_world ? place.world : place.sun) = body;
            (is_world ? place.has_world : place.has_sun) = true;
        }
        if (!place.has_world && !place.has_sun)
            return r.fail(where, core::tr("cockpit_content_json.needs_world_sun"));
        if (!s.sky.places.emplace(lower_case(name), std::move(place)).second)
            return r.fail(where, core::tr("cockpit_content_json.names_system_twice_case_name"));
    }
    s.sky.present = true;
    return true;
}

/// A second body is not behind the arriving ship: the third part of its place (`towards`) is under
/// the distance the places are given at (`place_distance`, or the bodies' `world_distance` where
/// there is none). It may lie beyond the world's place (under 0).
bool check_second_places(reader& r, const cockpit_content& out) {
    const auto& s = out.scenery;
    const std::int64_t distance = s.second.place_distance > 0
                                      ? s.second.place_distance
                                      : (s.bodies.present ? s.bodies.world_distance : 0);
    if (distance <= 0)
        return true;
    for (const auto& [name, place] : s.second.places)
        if (place.at[2] >= distance)
            return r.fail(core::tr("cockpit_content_json.scenery_second_places_place", {name}),
                          core::tr("cockpit_content_json.towards_third_must_under_place"));
    return true;
}

bool read_stars(reader& r, const json& v, cockpit_content& out) {
    if (!r.keys(v, {"colours", "speeds", "vga_ramp"}, "'stars'"))
        return false;
    flight::starfield::tables t;
    if (const auto* c = list_at(v, "colours")) {
        const auto place = core::tr("cockpit_content_json.stars_colours");
        if (!c->is_array() || c->size() != t.colours.size())
            return r.fail(place, core::tr("cockpit_content_json.must_list_drawn_colours",
                                          {std::to_string(t.colours.size())}));
        for (std::size_t i = 0; i < t.colours.size(); ++i) {
            int entry = 0;
            if (!r.colour((*c)[i], entry, place + " " + std::to_string(i)))
                return false;
            t.colours[i] = static_cast<std::uint8_t>(entry);
        }
    }
    if (const auto* s = list_at(v, "speeds");
        s && !r.numbers(*s, t.speeds.size(), -32768, 32767, t.speeds.data(),
                        core::tr("cockpit_content_json.stars_speeds")))
        return false;
    if (const auto* g = list_at(v, "vga_ramp")) {
        if (!g->is_boolean())
            return r.fail(core::tr("cockpit_content_json.stars_vga_ramp"),
                          core::tr("cockpit_content_json.must_true_false"));
        t.vga_ramp = g->get<bool>();
    }
    out.stars = t;
    return true;
}

bool read_radar(reader& r, const json& v, cockpit_content& out) {
    if (!r.keys(v, {"range", "box_width", "box_height", "mark_bodies", "colours"}, "'radar'"))
        return false;
    flight::radar::tables t;
    if (const auto* a = list_at(v, "range");
        a && !r.numbers(*a, t.range.size(), 1, 32767, t.range.data(),
                        core::tr("cockpit_content_json.radar_range")))
        return false;
    if (const auto* a = list_at(v, "box_width");
        a && !r.numbers(*a, t.box_width.size(), 0, 255, t.box_width.data(),
                        core::tr("cockpit_content_json.radar_box_width")))
        return false;
    if (const auto* a = list_at(v, "box_height");
        a && !r.numbers(*a, t.box_height.size(), 0, 255, t.box_height.data(),
                        core::tr("cockpit_content_json.radar_box_height")))
        return false;
    if (t.range[0] >= t.range[1] || t.range[1] >= t.range[2])
        return r.fail(core::tr("cockpit_content_json.radar_range"),
                      core::tr("cockpit_content_json.must_each_further_than_last"));
    if (const auto* a = list_at(v, "mark_bodies")) {
        long long n = 0;
        if (!r.whole(*a, 0, 1, n, core::tr("cockpit_content_json.radar_mark_bodies")))
            return false;
        t.mark_bodies = static_cast<int>(n);
    }
    if (const auto* a = list_at(v, "colours")) {
        auto& c = t.colours;
        const std::string place = "'radar' 'colours'";
        if (!r.keys(*a, {"rings", "near", "far", "friend", "missile", "ship"}, place))
            return false;
        for (const auto& [key, to] :
             {std::pair{"rings", &c.rings}, std::pair{"near", &c.near_mark},
              std::pair{"far", &c.far_mark}, std::pair{"friend", &c.friendly},
              std::pair{"missile", &c.missile}, std::pair{"ship", &c.ship}})
            if (const auto* one = list_at(*a, key);
                one && !r.colour(*one, *to, place + " '" + key + "'"))
                return false;
    }
    out.radar = t;
    return true;
}

bool read_blink(reader& r, const json& v, cockpit_content& out) {
    if (!r.keys(v, {"pulse", "amber", "blue"}, "'blink'"))
        return false;
    flight::palette_blink::tables t;
    if (const auto* a = list_at(v, "pulse");
        a && !r.colours(*a, t.pulse.size(), t.pulse.data(),
                        core::tr("cockpit_content_json.blink_pulse")))
        return false;
    if (const auto* a = list_at(v, "amber");
        a && !r.colours(*a, t.amber.size(), t.amber.data(),
                        core::tr("cockpit_content_json.blink_amber")))
        return false;
    if (const auto* a = list_at(v, "blue");
        a &&
        !r.colours(*a, t.blue.size(), t.blue.data(), core::tr("cockpit_content_json.blink_blue")))
        return false;
    out.blink = t;
    return true;
}

bool read_lights(reader& r, const json& v, cockpit_content& out) {
    if (!v.is_array() || v.size() > 128)
        return r.fail("'lights'", core::tr("cockpit_content_json.must_list_most_128_rectangles"));
    for (std::size_t i = 0; i < v.size(); ++i) {
        const std::string place = "'lights' " + std::to_string(i);
        if (!r.keys(v[i], {"x", "y", "width", "height"}, place))
            return false;
        screens::combat_screen::assets::light_rect light;
        long long n = 0;
        struct side {
            const char* key;
            int* at;
            long long low;
        };
        for (const side& s : {side{"x", &light.x, 0}, side{"y", &light.y, 0},
                              side{"width", &light.w, 1}, side{"height", &light.h, 1}}) {
            const auto* at = list_at(v[i], s.key);
            if (!at)
                return r.fail(place, core::tr("cockpit_content_json.needed", {s.key}));
            if (!r.whole(*at, s.low, 4096, n, place + " '" + s.key + "'"))
                return false;
            *s.at = static_cast<int>(n);
        }
        out.lights.push_back(light);
    }
    return true;
}

} // namespace

core::result<cockpit_content> read_cockpit_content_json(std::string_view text,
                                                        const std::string& where,
                                                        const ui::own_colours& own) {
    reader r(where, own);
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(
            core::error{core::errc::invalid, core::tr("cockpit_content_json.not_json",
                                                      {where, core::json_fault_note(text)})});
    cockpit_content out;
    const auto done = [&]() -> core::result<cockpit_content> {
        return r.failed() ? core::result<cockpit_content>(std::unexpected(r.error()))
                          : core::result<cockpit_content>(std::move(out));
    };
    if (!r.keys(in,
                {"picture", "full_colour", "bracket_picture", "stars", "radar", "blink", "lights",
                 "gauge_bars", "system_names", "glow_shades", "scenery"},
                ""))
        return done();
    if (const auto* v = list_at(in, "picture"); v && !r.plain_name(*v, out.picture, "'picture'"))
        return done();
    if (const auto* v = list_at(in, "full_colour");
        v && !r.plain_name(*v, out.full_colour, "'full_colour'"))
        return done();
    // (A cockpit in full colour alone may be named by either key.)
    if (out.picture.empty())
        out.picture = std::exchange(out.full_colour, {});
    if (const auto* v = list_at(in, "bracket_picture");
        v && !r.plain_name(*v, out.bracket_picture, "'bracket_picture'"))
        return done();
    if (const auto* v = list_at(in, "scenery")) {
        // (The keys of the flat discs the bodies were once drawn as are passed over: see
        // docs/modding/experimental/ship-content.md, "Migrating from the flat discs".)
        if (!r.keys(*v, {"directions", "world", "sun", "models", "second", "bodies", "sky"},
                    "'scenery'", {"folder", "radius", "dx", "dy", "distances", "fade"}))
            return done();
        if (!read_scenery_directions(r, *v, out) || !read_scenery_pair(r, *v, out) ||
            !read_scenery_models(r, *v, out) || !read_scenery_second(r, *v, out) ||
            !read_scenery_bodies(r, *v, out) || !read_scenery_sky(r, *v, out) ||
            !check_second_places(r, out))
            return done();
    }
    if (const auto* v = list_at(in, "stars"); v && !read_stars(r, *v, out))
        return done();
    if (const auto* v = list_at(in, "radar"); v && !read_radar(r, *v, out))
        return done();
    if (const auto* v = list_at(in, "blink"); v && !read_blink(r, *v, out))
        return done();
    if (const auto* v = list_at(in, "lights"); v && !read_lights(r, *v, out))
        return done();
    if (const auto* v = list_at(in, "gauge_bars")) {
        if (!v->is_array() || v->size() > 64) {
            r.fail("'gauge_bars'", core::tr("cockpit_content_json.must_list_most_64_widths"));
            return done();
        }
        for (std::size_t i = 0; i < v->size(); ++i) {
            long long n = 0;
            if (!r.whole((*v)[i], 0, 255, n,
                         core::tr("cockpit_content_json.gauge_bars", {std::to_string(i)})))
                return done();
            out.gauge_bars.push_back(static_cast<int>(n));
        }
    }
    if (const auto* v = list_at(in, "system_names")) {
        if (!v->is_array() || v->size() > 64) {
            r.fail("'system_names'", core::tr("cockpit_content_json.must_list_most_64_texts"));
            return done();
        }
        for (std::size_t i = 0; i < v->size(); ++i) {
            const auto& name = (*v)[i];
            if (!name.is_string() || name.get<std::string>().size() > 32 ||
                !std::ranges::all_of(name.get<std::string>(),
                                     [](char c) { return c >= 32 && c <= 126; })) {
                r.fail(core::tr("cockpit_content_json.system_names", {std::to_string(i)}),
                       core::tr("cockpit_content_json.must_text_most_32_printable"));
                return done();
            }
            out.system_names.push_back(name.get<std::string>());
        }
    }
    if (const auto* v = list_at(in, "glow_shades")) {
        if (!v->is_array() || v->size() > 6) {
            r.fail("'glow_shades'", core::tr("cockpit_content_json.must_list_most_6_palette"));
            return done();
        }
        for (std::size_t i = 0; i < v->size(); ++i) {
            int entry = 0;
            if (!r.colour((*v)[i], entry,
                          core::tr("cockpit_content_json.glow_shades", {std::to_string(i)})))
                return done();
            out.glow_shades.push_back(entry);
        }
    }
    return done();
}

} // namespace starspeed::games::supply
