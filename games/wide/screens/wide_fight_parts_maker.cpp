// A system's bodies placed in the wide world's fight, and the art of its blows, from a pack's data.
#include "games/wide/screens/wide_fight_parts_maker.h"

#include "games/wide/combat/wide_math.h"
#include "games/wide/screens/blow_art.h"
#include "games/wide/screens/scenery_models.h"
#include "games/wide/screens/scenery_sun.h"
#include "games/wide/screens/system_look.h"
#include "games/wide/supply/ports_json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

namespace {

/// The number of the mesh called `name` in a set's list, or -1.
int mesh_number(const std::vector<std::pair<std::string, int>>& list, const std::string& name) {
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].first == name)
            return static_cast<int>(i);
    return -1;
}

/// A body at `distance` units along `direction` (any length), in fine units from the origin.
std::array<std::int32_t, 3> placed_along(const std::array<int, 3>& direction,
                                         std::int64_t distance) {
    const auto n = combat::wide::unit30({direction[0], direction[1], direction[2]});
    const auto at = [&](std::int32_t part) {
        return static_cast<std::int32_t>(combat::wide::mul30(part, distance * 256));
    };
    return {at(n.x), at(n.y), at(n.z)};
}

/// A body `distance` units off along `direction` (any length), in whole units from the origin: the
/// sky's bodies are farther than the fight's fine units reach, so the place is in units, in 64
/// bits.
std::array<std::int64_t, 3> sky_along(const std::array<int, 3>& direction, std::int64_t distance) {
    const auto n = combat::wide::unit30({direction[0], direction[1], direction[2]});
    return {combat::wide::mul30(n.x, distance), combat::wide::mul30(n.y, distance),
            combat::wide::mul30(n.z, distance)};
}

/// Where a second body's middle is in the fight's space (fine units): the world's middle, which is
/// `world_distance` along `direction`, moved by the place's `[right, above, towards]` as a level
/// ship that faces the world sees them. The place is given for a world `place_distance` off, and
/// the world stands `world_distance` off: so the place is scaled by the ratio of the two. Its
/// radius is not scaled, as the world's is not.
std::array<std::int32_t, 3> second_body_at(const std::array<int, 3>& direction,
                                           std::int64_t world_distance, std::int64_t place_distance,
                                           const std::array<int, 3>& place) {
    namespace wide = combat::wide;
    // (All in whole numbers, as the fight's space is: a level ship's right, up and back, in Q30.)
    const auto d = wide::unit30({direction[0], direction[1], direction[2]});
    const auto cross = [](const wide::vec& a, const wide::vec& b) {
        return wide::vec64{wide::mul30(a.y, b.z) - wide::mul30(a.z, b.y),
                           wide::mul30(a.z, b.x) - wide::mul30(a.x, b.z),
                           wide::mul30(a.x, b.y) - wide::mul30(a.y, b.x)};
    };
    auto right = wide::unit30(cross(d, {0, 0, wide::one}));
    if (right == wide::vec{})
        right = {wide::one, 0, 0};
    auto above = wide::unit30(cross(right, d));
    if (above == wide::vec{})
        above = {0, 0, wide::one};
    const wide::vec back{-d.x, -d.y, -d.z};
    const auto world = placed_along(direction, world_distance);
    // (The place is scaled by `world_distance / place_distance` as a Q30 ratio; the pack's reader
    // keeps the result within the fight's space.)
    const std::int64_t ratio = (world_distance * wide::one + place_distance / 2) /
                               std::max<std::int64_t>(1, place_distance);
    const auto along = [&](std::int32_t r, std::int32_t u, std::int32_t b) {
        const std::int64_t sum =
            std::int64_t{place[0]} * r + std::int64_t{place[1]} * u + std::int64_t{place[2]} * b;
        return wide::mul30(wide::mul30(sum, ratio), 256);
    };
    const std::array<std::int64_t, 3> moved{along(right.x, above.x, back.x),
                                            along(right.y, above.y, back.y),
                                            along(right.z, above.z, back.z)};
    std::array<std::int32_t, 3> out{};
    for (std::size_t i = 0; i < 3; ++i)
        out[i] = static_cast<std::int32_t>(
            std::clamp<std::int64_t>(world[i] + moved[i], std::numeric_limits<std::int32_t>::min(),
                                     std::numeric_limits<std::int32_t>::max()));
    return out;
}

/// The farthest a body of the sky stands, in units.
constexpr std::int64_t sky_reach = std::int64_t{1} << 40;

/// A place of the map (whole units) in the fight's fine units.
std::array<std::int32_t, 3> fine_of(const std::array<int, 3>& place) {
    return {place[0] * 256, place[1] * 256, place[2] * 256};
}

/// Fine units as the nearest whole units of the map.
std::array<int, 3> map_of(const std::array<std::int32_t, 3>& at) {
    std::array<int, 3> out{};
    for (std::size_t i = 0; i < 3; ++i)
        out[i] = static_cast<int>((std::int64_t{at[i]} + (at[i] < 0 ? -128 : 128)) / 256);
    return out;
}

/// The way from `from` to `to`, of length 1 (both in fine units); ahead where they are one place.
std::array<double, 3> way_between(const std::array<std::int32_t, 3>& from,
                                  const std::array<std::int32_t, 3>& to) {
    std::array<double, 3> out{};
    double squared = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        out[i] = static_cast<double>(to[i]) - static_cast<double>(from[i]);
        squared += out[i] * out[i];
    }
    if (squared <= 0)
        return {0, 1, 0};
    const double length = std::sqrt(squared);
    for (auto& part : out)
        part /= length;
    return out;
}

/// Gives `a` the bodies of a system as bodies of the fight's space, where the pack's
/// `scenery.bodies` asks for it and the set has the world's mesh: the world and its still mesh
/// `world_distance` away, a second body of the place (Harbour's ark) where its place puts it, the
/// sun `sun_distance` away (in the direction `sun_toward`, where the system has a sun) of the size
/// that looks as large as it does at the world's distance. Each model's +y points the way its
/// place's `axis` is seen and its +z faces the ship as far as that allows (`scenery_facing`).
/// `turned` gives a body (by its id) a starting turn of its own in place of the data's, `moved`
/// a place on the system's map in place of the scenery's (the second body does not follow a moved
/// world, nor does the sun).
void give_scenery_bodies(system_look& a, const supply::content_source& content,
                         const supply::cockpit_content::scenery_look& look,
                         const supply::cockpit_content::scenery_look::models_look::place& place,
                         const supply::cockpit_content::scenery_look::second_look::place* ark,
                         const supply::cockpit_content::scenery_look::sky_look::place* sky,
                         const std::array<int, 3>& direction,
                         const std::optional<std::array<std::int32_t, 3>>& sun_toward,
                         const std::string& system,
                         const std::map<std::string, int, std::less<>>& turned,
                         const supply::body_places& moved) {
    using item = wide_scenery_bodies::item;
    const auto list = content.mesh_names(look.models.set);
    const int world = mesh_number(list, place.model);
    if (world < 0)
        return;
    const auto turned_of = [&turned](std::string_view id, int data) {
        const auto own = turned.find(id);
        return own != turned.end() ? own->second : data;
    };
    const auto moved_to = [&moved](std::string_view id) -> const std::array<int, 3>* {
        const auto own = moved.find(id);
        return own != moved.end() ? &own->second : nullptr;
    };
    const auto& bodies = look.bodies;
    auto& out = a.bodies;
    out.set = look.models.set;
    const auto make = [&](int mesh, std::int64_t radius, const std::array<std::int32_t, 3>& at,
                          const std::array<int, 3>& towards, const std::array<int, 3>& axis,
                          int turned, int seconds) {
        item i;
        i.mesh = mesh;
        i.list_radius = list[static_cast<std::size_t>(mesh)].second;
        i.radius = static_cast<std::int32_t>(radius);
        i.at = at;
        // (The model is turned about its +y by `turned`, a turn being 65536.)
        const auto turn = static_cast<combat::wide::angle>(turned & 0xFFFF) << 16;
        const int sine = static_cast<int>(combat::wide::sin30(turn) >> 15);
        const int cosine = static_cast<int>(combat::wide::cos30(turn) >> 15);
        i.facing = scenery_facing(towards, axis, sine, cosine);
        i.turn_seconds = seconds;
        i.map_at = map_of(at);
        i.map_radius = radius;
        return i;
    };
    const auto* const world_moved = moved_to("sys.world");
    const auto* const sun_moved = moved_to("sys.sun");
    const auto world_at =
        world_moved ? fine_of(*world_moved) : placed_along(direction, bodies.world_distance);
    const auto& world_toward = world_moved ? *world_moved : direction;
    const int sun = mesh_number(list, place.sun);
    const bool has_sun = sun >= 0 && sun_toward.has_value();
    std::array<int, 3> sun_to{};
    std::array<std::int32_t, 3> sun_at{};
    if (has_sun) {
        sun_to = {(*sun_toward)[0], (*sun_toward)[1], (*sun_toward)[2]};
        sun_at = placed_along(sun_to, bodies.sun_distance);
        if (sun_moved)
            sun_to = *sun_moved, sun_at = fine_of(*sun_moved);
    }
    // (The way to a body's light: the pack's own, unless the body or its sun has been moved, and
    // then the way from the one to the other.)
    const auto light_of = [&](const std::array<int, 3>& toward, const std::array<int, 3>& seen,
                              const std::array<std::int32_t, 3>& at, bool body_moved) {
        if (has_sun && (body_moved || sun_moved))
            return way_between(at, sun_at);
        return world_direction(toward, seen);
    };
    auto first = make(world, look.world_radius, world_at, world_toward, place.axis,
                      turned_of("sys.world", place.turned), place.turn_seconds);
    first.mass = place.world_mass >= 0 ? place.world_mass : bodies.world_mass;
    first.eye_lit = place.lit_from_eye;
    if (!place.lit_from_eye)
        first.light = light_of(world_toward, place.light, world_at, world_moved != nullptr);
    // The sky's bodies: at their true size, as far off as makes them look as large as the look
    // does (their radius over the look's, times the look's distance), by the same attitudes.
    const auto skied = [&](const item& like, int mesh, std::int64_t radius, std::int64_t seen,
                           std::int64_t seen_distance, const std::array<int, 3>& toward,
                           const std::array<int, 3>* moved_place,
                           const supply::cockpit_content::scenery_look::sky_look::body& body,
                           const char* id) {
        wide_sky_bodies::item i;
        i.mesh = mesh;
        i.list_radius = list[static_cast<std::size_t>(mesh)].second;
        i.radius = radius;
        // (A moved body is as far off as makes it look as large as it would at its place on the
        // map; no farther than the sky reaches.)
        const std::int64_t shown_at =
            moved_place
                ? combat::wide::length({(*moved_place)[0], (*moved_place)[1], (*moved_place)[2]})
                : seen_distance;
        i.at = sky_along(toward,
                         std::min(radius * shown_at / std::max<std::int64_t>(1, seen), sky_reach));
        i.map_at = like.map_at;
        i.map_radius = like.map_radius;
        i.facing = like.facing;
        i.turn_seconds = like.turn_seconds;
        i.mass = body.mass;
        i.mass_shift = body.mass_shift;
        i.eye_lit = like.eye_lit;
        i.light = like.light;
        i.radar_colour = body.radar_colour;
        i.id = id;
        return i;
    };
    if (sky && sky->has_world) {
        out.set = look.models.set;
        a.sky.items.push_back(skied(first, world, sky->world.radius, look.world_radius,
                                    bodies.world_distance, world_toward, world_moved, sky->world,
                                    "sys.world"));
    } else {
        first.radar = 1;
        first.radar_colour = place.world_radar_colour;
        first.id = "sys.world";
        out.items.push_back(first);
    }
    if (const int still = mesh_number(list, place.still); still >= 0) {
        auto second = make(still, look.world_radius, world_at, world_toward, place.axis, 0, 0);
        second.solid = false;
        second.mass = 0; // (the world's mass is its first body's)
        second.eye_lit = first.eye_lit, second.light = first.light;
        if (sky && sky->has_world) {
            auto stood =
                skied(second, still, sky->world.radius, look.world_radius, bodies.world_distance,
                      world_toward, world_moved, sky->world, "sys.world_still");
            stood.mass = 0;
            stood.radar = false; // (the world's mark is its first body's)
            a.sky.items.push_back(stood);
        } else {
            second.id = "sys.world_still";
            out.items.push_back(second);
        }
    }
    // (A second body, solid as the world is: ships are kept out of a sphere of its radius.)
    if (ark)
        if (const int mesh = mesh_number(list, ark->model); mesh >= 0) {
            // (It keeps its attitude wherever it is put, so that its docking place faces the
            // same way.)
            const auto* const ark_moved = moved_to("sys.second");
            const auto ark_at = ark_moved ? fine_of(*ark_moved)
                                          : second_body_at(direction, bodies.world_distance,
                                                           look.second.place_distance > 0
                                                               ? look.second.place_distance
                                                               : bodies.world_distance,
                                                           ark->at);
            auto body = make(mesh, ark->body_radius, ark_at, direction, ark->axis,
                             turned_of("sys.second", ark->turned), ark->turn_seconds);
            body.mass = ark->body_mass;
            body.radar = 2; // (a blip like a ship's)
            body.radar_colour = ark->radar_colour;
            body.eye_lit = ark->lit_from_eye;
            body.hull = ark->hull;
            body.hull_unit = ark->hull_unit;
            if (const auto* const rules = content.ports()) {
                body.bump_speed = rules->bump_speed;
                body.bump_percent = rules->bump_percent;
            }
            // (The terms: what `rules/ports.json` gives, then the body's record.)
            for (const auto& record : ark->ports) {
                const auto joined = supply::joined_port(record, system, content.ports());
                item::port_item port;
                port.id = joined.id;
                port.at = joined.at, port.turn = joined.turn;
                port.tolerance = joined.tolerance, port.approach = joined.approach;
                port.speed = joined.speed, port.lined = joined.lined;
                port.hold = joined.hold;
                port.guide = joined.guide;
                port.clamp = joined.clamp, port.settle_frames = joined.settle_frames;
                port.release_speed = joined.release_speed;
                port.release_frames = joined.release_frames;
                port.out = joined.out.value_or(std::array<int, 3>{});
                port.docked = joined.docked;
                if (const auto* const rules = content.ports())
                    if (const auto rule = rules->ports.find(std::string(system) + "." + joined.id);
                        rule != rules->ports.end()) {
                        port.camera = rule->second.camera;
                        port.board_room = rule->second.board_room;
                        port.board_entry = rule->second.board_entry;
                    }
                body.ports.push_back(std::move(port));
            }
            if (!ark->lit_from_eye)
                body.light = light_of(direction, ark->light, ark_at, ark_moved != nullptr);
            body.id = "sys.second";
            body.model = ark->model;
            out.items.push_back(body);
        }
    if (has_sun) {
        const auto radius = look.sun.body_radius * bodies.sun_distance / bodies.world_distance;
        auto body = make(sun, radius, sun_at, sun_to, {0, 1, 0}, turned_of("sys.sun", 0),
                         look.sun.turn_seconds);
        body.mass = place.sun_mass >= 0 ? place.sun_mass : bodies.sun_mass;
        if (sky && sky->has_sun) {
            // (The sun looks as large at its distance as `body_radius` at the world's.)
            const std::int64_t seen =
                std::max<std::int64_t>(1, std::int64_t{look.sun.body_radius} * bodies.sun_distance /
                                              bodies.world_distance);
            body.map_radius = seen;
            auto stood = skied(body, sun, sky->sun.radius, seen, bodies.sun_distance, sun_to,
                               sun_moved, sky->sun, "sys.sun");
            stood.eye_lit = true;
            a.sky.items.push_back(stood);
        } else {
            body.radar = 1;
            body.radar_colour = place.sun_radar_colour;
            body.id = "sys.sun";
            out.items.push_back(body);
        }
    }
}

class wide_parts final : public wide_fight_parts {
public:
    system_look
    look_of_system(const supply::content_source& content,
                   const supply::cockpit_content::scenery_look& look, const std::string& name,
                   const supply::cockpit_content::scenery_look::models_look::place& place,
                   const std::array<int, 3>& direction,
                   const std::map<std::string, int, std::less<>>& turned,
                   const supply::body_places& moved) const override {
        system_look out;
        // (The sun stands beside the world on the side the world's light comes from, by whole
        // numbers alone.)
        std::optional<std::array<std::int32_t, 3>> sun_toward;
        if (look.sun.present) {
            const auto own = look.sun.offsets.find(name);
            sun_toward = sun_direction(direction, look.sun_side,
                                       own != look.sun.offsets.end() ? own->second
                                                                     : look.sun.offset_degrees);
        }
        const auto ark = look.second.places.find(name);
        const auto sky = look.sky.places.find(name);
        give_scenery_bodies(out, content, look, place,
                            ark != look.second.places.end() ? &ark->second : nullptr,
                            sky != look.sky.places.end() ? &sky->second : nullptr, direction,
                            sun_toward, name, turned, moved);
        return out;
    }

    std::shared_ptr<const blow_art> read_blow_art(std::string_view cuts,
                                                  const content::image& picture,
                                                  const combat::fight_effects& effects,
                                                  std::string& wrong,
                                                  std::vector<std::string>& lacks) const override {
        auto art = std::make_shared<blow_art>();
        wrong = blow_art::read(cuts, picture, *art);
        if (!wrong.empty())
            return nullptr;
        lacks = art->lacks(effects);
        return art;
    }
};

} // namespace

std::unique_ptr<wide_fight_parts> make_wide_fight_parts() {
    return std::make_unique<wide_parts>();
}

} // namespace starspeed::games::screens
