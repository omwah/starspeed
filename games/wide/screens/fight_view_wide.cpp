#include "games/wide/screens/fight_view_wide.h"

#include "games/common/flight/flight_math.h"
#include "games/common/flight/projection.h"

#include <algorithm>
#include <cstddef>

namespace starspeed::games::screens {

namespace {
using i16 = std::int16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}

/// Where the body `at` (raised by `up` units) shows to the one looking from `eye`.
std::array<i16, 2> shows_at(const combat::wide_fight& fight, const flight::matrix& camera, int eye,
                            int at, int up, int max_x, int max_y, bool square_pixels) {
    const auto d = fight.view_from_eye(eye, at);
    const auto p = flight::project_point_wide(camera, d[0], d[1], d[2] + up, max_x >> 1, max_y >> 1,
                                              256, square_pixels);
    return {p.x, p.y};
}

/// The squared distance in fine units' whole parts: exact, in 64 bits.
std::uint64_t square_of(const std::array<std::int32_t, 3>& d) {
    std::uint64_t sum = 0;
    for (const auto v : d) {
        const auto a = static_cast<std::uint64_t>(v < 0 ? -static_cast<std::int64_t>(v) : v);
        sum += a * a;
    }
    return sum;
}
} // namespace

combat::wide::mat drawn_facing(const combat::wide::body& b, tipped_ships tipped) {
    // (Some species' ships ride nose down.)
    int pitch = b.owner == tipped.owner ? tipped.pitch : 0;
    for (const auto& [owner, tip] : tipped.more)
        if (b.owner == owner)
            pitch = tip;
    if (pitch == 0)
        return b.facing;
    return combat::wide::turned(b.facing, 0, static_cast<combat::wide::angle>(pitch) << 16, 0);
}

void turn_seen(seen_wide& s, const combat::wide::mat& facing) {
    s.orientation = combat::orientation_of(facing);
    s.facing = facing;
}

std::vector<seen_wide> look_from_wide(combat::wide_fight& fight, int eye, bool lit,
                                      tipped_ships tipped, bool advance, bool parts) {
    auto& world = fight.world_ref();
    struct placed {
        int index;
        std::uint64_t distance;
        bool own; ///< the body the view is of, seen from outside it: drawn, but changed in nothing
    };
    std::vector<placed> order;
    // (From the ship and from its turret, which is inside it, neither is drawn. From a free eye
    // the body whose view it is, the ship for the turret too, is seen from outside like any other,
    // and the rest as they are: what is counted down below is the same with and without the eye.)
    const bool outside = fight.eye_is_free(eye);
    const int viewer = eye < 2 ? 0 : eye;
    for (int i = 0; i < world.count; ++i) {
        const auto& b = world.bodies[static_cast<std::size_t>(i)];
        const bool own = outside && i == viewer;
        if ((!own && (i == eye || (eye < 2 && i < 2))) || b.state() == 0 ||
            (b.category != 8 && (b.model & 0x80)))
            continue;
        // (A body whose end is being shown has no picture to look at without moving it on.)
        if (own && b.state() == 0x8000)
            continue;
        order.push_back({i, square_of(fight.view_from_eye(eye, i)), own});
    }
    // Farthest first; the ones as far keep the table's order.
    std::stable_sort(order.begin(), order.end(),
                     [](const placed& a, const placed& b) { return a.distance > b.distance; });
    std::vector<seen_wide> seen;
    seen.reserve(order.size());
    for (const auto& p : order) {
        auto& b = world.bodies[static_cast<std::size_t>(p.index)];
        seen_wide s;
        s.index = p.index;
        const auto d = fight.view_from_eye(eye, p.index);
        s.x = d[0], s.y = d[1], s.z = d[2];
        if (parts && b.state() != 0x8000)
            s.part = fight.view_from_eye_part(eye, p.index);
        auto facing = b.facing;
        if (p.own) {
            // (Read-only: what is shown of a blow is the view's own count, not the body's flash,
            // and the chain of what was lit before is left as it was.)
            s.model = b.model;
            s.light = b.light;
            s.parts_shown = b.category > 2;
            bool shown_lit = false;
            if (const auto flash = world.camera_flash; flash < 0) {
                if (advance)
                    ++world.camera_flash;
                s.how = seen_object::as::shield;
            } else {
                shown_lit = flash != 0;
                if (flash > 0 && advance)
                    --world.camera_flash;
                facing = drawn_facing(b, tipped);
            }
            turn_seen(s, facing);
            s.lit = shown_lit;
            seen.push_back(s);
            continue;
        }
        if (b.category == 8) {
            // (Scenery: its mesh at its size, never lit up by a hit; the flash of what was drawn
            // before it is left for what comes after.)
            s.scenery = true;
            s.model = b.model;
            s.radius = b.radius;
            turn_seen(s, facing);
            seen.push_back(s);
            continue;
        }
        if (b.state() == 0x8000) {
            s.how = seen_object::as::explosion;
            s.model =
                advance ? world.next_explosion_model(p.index) : world.explosion_model_next(p.index);
            s.radius = b.radius;
        } else {
            s.model = b.model;
            s.light = b.light;
            s.parts_shown = b.category > 2;
            const auto flash = static_cast<std::int8_t>(b.flash);
            if (flash < 0) {
                if (advance)
                    ++b.flash;
                lit = false;
                s.how = seen_object::as::shield;
            } else {
                lit = flash != 0;
                if (flash > 0 && advance)
                    --b.flash;
                facing = drawn_facing(b, tipped);
            }
        }
        turn_seen(s, facing);
        s.lit = lit;
        seen.push_back(s);
    }
    // The sky, behind everything, the farthest first (a body of it, the same size from its true
    // distance as seen from the eye, is drawn nearer and smaller: no ship can tell).
    struct far_off {
        int index;
        combat::wide::sky_sight sight;
    };
    std::vector<far_off> sky;
    for (int i = 0; i < world.sky_count(); ++i)
        sky.push_back({i, world.sky_from_view(eye, i)});
    std::stable_sort(sky.begin(), sky.end(), [](const far_off& a, const far_off& b) {
        return a.sight.length > b.sight.length;
    });
    std::vector<seen_wide> behind;
    for (std::size_t k = 0; k < sky.size(); ++k) {
        const auto& f = sky[k];
        if (f.sight.length <= 0)
            continue;
        const auto& body = world.sky_body(f.index);
        // (The drawing distance is stepped by the place in the order, so that it never falls
        // below the nearest ship's.)
        const std::int64_t drawn = sky_draw_distance - sky_draw_step * static_cast<std::int64_t>(k);
        const auto scaled = [&](std::int64_t part) {
            const auto size = static_cast<std::uint64_t>(part < 0 ? -part : part);
            const auto moved = static_cast<std::int64_t>(
                combat::wide::mul_div(size, static_cast<std::uint64_t>(drawn),
                                      static_cast<std::uint64_t>(f.sight.length)));
            return static_cast<std::int32_t>(part < 0 ? -moved : moved);
        };
        const auto radius = combat::wide::mul_div(static_cast<std::uint64_t>(body.radius) << 8,
                                                  static_cast<std::uint64_t>(drawn),
                                                  static_cast<std::uint64_t>(f.sight.length));
        if (radius == 0)
            continue; // (smaller than anything that can be drawn)
        seen_wide s;
        s.sky = true;
        s.index = f.index;
        s.model = body.model;
        s.x = scaled(f.sight.offset.x), s.y = scaled(f.sight.offset.y),
        s.z = scaled(f.sight.offset.z);
        s.radius = static_cast<std::int32_t>(std::min<std::uint64_t>(radius, 8388607));
        s.away = f.sight.length, s.drawn_away = drawn << 8;
        turn_seen(s, body.facing);
        behind.push_back(s);
    }
    seen.insert(seen.begin(), behind.begin(), behind.end());
    return seen;
}

void shrink_explosion_wide(seen_wide& item) {
    const std::int64_t radius = std::max<std::int64_t>(item.radius, 0x40);
    item.x = static_cast<std::int32_t>(std::int64_t{item.x} * 0x40 / radius);
    item.y = static_cast<std::int32_t>(std::int64_t{item.y} * 0x40 / radius);
    item.z = static_cast<std::int32_t>(std::int64_t{item.z} * 0x40 / radius);
}

std::vector<beam_shape> beams_wide(const combat::wide_fight& fight, const flight::matrix& camera,
                                   int eye, int max_x, int max_y, bool square_pixels) {
    const auto& world = fight.world_ref();
    std::vector<beam_shape> out;
    for (const auto& [from, to] : world.beams) {
        beam_shape s;
        s.colour = 0x0D;
        s.at[0] = shows_at(fight, camera, eye, from, 0, max_x, max_y, square_pixels);
        if (to == world.viewpoint && !fight.eye_is_free(eye)) {
            // On what is flown: it spreads to the foot of the view. (From a free eye, outside the
            // body it is flown in, it is a beam like any other, to the body's own place.)
            const i16 middle = w16(max_x >> 1);
            s.at[1] = {w16(middle - 10), w16(max_y)};
            s.at[2] = {w16(middle + 10), w16(max_y)};
        } else {
            s.at[1] = shows_at(fight, camera, eye, to, 0, max_x, max_y, square_pixels);
            s.at[2] = shows_at(fight, camera, eye, to, 0x28, max_x, max_y, square_pixels);
        }
        out.push_back(s);
    }
    return out;
}

beam_shape ray_shape_wide(const combat::wide_fight& fight, const flight::matrix& camera, int eye,
                          int from, int max_x, int max_y, const std::function<int(int)>& chance,
                          bool square_pixels) {
    beam_shape s;
    s.colour = 0x10;
    s.at[0] = shows_at(fight, camera, eye, from, 0, max_x, max_y, square_pixels);
    // (The same two numbers are drawn from the chance whatever the eye is, so that the stream of
    // chance goes on as it would without a free eye.)
    const int edge = chance(4);
    const bool along_x = edge == 1 || edge == 3;
    const int across = chance(along_x ? max_x : max_y);
    if (fight.eye_is_free(eye)) {
        // From outside the body flown, the ray goes to the body itself, where the view has it
        // (a few pixels wide, across the way the edge it would have gone to runs).
        const auto struck = shows_at(fight, camera, eye, fight.world_ref().viewpoint, 0, max_x,
                                     max_y, square_pixels);
        s.at[1] = struck;
        s.at[2] = along_x ? std::array<i16, 2>{w16(struck[0] + 6), struck[1]}
                          : std::array<i16, 2>{struck[0], w16(struck[1] + 6)};
    } else if (along_x) {
        const i16 y = edge == 1 ? w16(max_y) : i16{0};
        const i16 x = w16(across);
        s.at[1] = {x, y};
        s.at[2] = {w16(x + 6), y};
    } else {
        const i16 x = edge == 0 ? w16(max_x) : i16{0};
        const i16 y = w16(across);
        s.at[1] = {x, y};
        s.at[2] = {x, w16(y + 6)};
    }
    return s;
}

shown_target show_target_wide(combat::wide_fight& fight, int target, std::uint16_t spin) {
    auto& world = fight.world_ref();
    auto& b = world.bodies[static_cast<std::size_t>(target)];
    if (b.state() == 0x8000) {
        b.cooldown = std::min<std::int32_t>(b.cooldown, 6);
        b.model = static_cast<std::uint16_t>(b.cooldown + 6);
    }
    shown_target shown;
    shown.model = b.model;
    // (A carrier, which keeps its side to the eye.)
    shown.heading = b.category == 6 ? 0x8000 : spin;
    const auto& math = *world.env().math;
    // The display stands four radii away; a radius too big for 16 bits is worked in 64.
    const std::int64_t reach = std::int64_t{b.radius} * 4;
    const auto away = [&](std::int16_t factor) {
        const std::int64_t v = -(reach * factor >> 15);
        return static_cast<i16>(std::clamp<std::int64_t>(v, -32768, 32767));
    };
    if (reach >= -32768 && reach <= 32767) {
        shown.y = w16(-flight::flight_math::mul(w16(static_cast<int>(reach)), math.sin(0x1000)));
        shown.z = w16(-flight::flight_math::mul(w16(static_cast<int>(reach)), math.cos(0x1000)));
    } else {
        shown.y = away(math.sin(0x1000));
        shown.z = away(math.cos(0x1000));
    }
    shown.lit = b.flash != 0;
    if (b.category > 2)
        for (int bit = 0; bit < 8; ++bit)
            shown.animation[static_cast<std::size_t>(1 + bit)] = (b.light >> bit) & 1;
    return shown;
}

} // namespace starspeed::games::screens
