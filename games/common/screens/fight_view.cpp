#include "games/common/screens/fight_view.h"

#include "games/common/flight/flight_math.h"
#include "games/common/flight/projection.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
std::int16_t w16(int v) { return static_cast<std::int16_t>(v); }
using i16 = std::int16_t;

/// Where a thing at `at` (raised by `up`) shows to the one looking from `me`.
std::array<i16, 2> shows_at(const flight::matrix& camera, const combat::object& me,
                            const combat::object& at, int up, int max_x, int max_y,
                            bool square_pixels) {
    const auto p = flight::project_point(camera, w16(at.x - me.x), w16(at.y - me.y),
                                         w16(w16(at.z - me.z) + up), max_x >> 1, max_y >> 1, 256,
                                         square_pixels);
    return {p.x, p.y};
}

} // namespace

std::vector<seen_object> look_from(combat::world& world, int eye, bool lit, tipped_ships tipped) {
    const combat::object me = world.eye_of(eye);
    struct placed {
        int index;
        std::int16_t distance;
    };
    std::vector<placed> order;
    // (From the ship and from its turret, which is inside it, neither is drawn.)
    for (int i = eye < 2 ? 2 : 0; i < world.count; ++i) {
        const auto& o = world.objects[static_cast<std::size_t>(i)];
        if (i == eye || o.state() == 0 || (o.model & 0x80))
            continue;
        using M = flight::flight_math;
        const auto across = static_cast<std::int16_t>(M::distance(w16(o.y - me.y), w16(o.z - me.z)));
        const auto distance = static_cast<std::int16_t>(M::distance(w16(o.x - me.x), across));
        // Before the first that is nearer; behind those as far.
        const auto at = std::find_if(order.begin(), order.end(),
                                     [distance](const placed& p) { return distance > p.distance; });
        order.insert(at, {i, distance});
    }
    std::vector<seen_object> seen;
    seen.reserve(order.size());
    for (const auto& p : order) {
        auto& o = world.objects[static_cast<std::size_t>(p.index)];
        seen_object s;
        s.index = p.index;
        s.x = w16(o.x - me.x), s.y = w16(o.y - me.y), s.z = w16(o.z - me.z);
        s.heading = static_cast<std::uint16_t>(0 - o.heading), s.pitch = o.pitch, s.roll = o.roll;
        if (o.state() == 0x8000) {
            s.how = seen_object::as::explosion;
            s.model = world.next_explosion_model(p.index);
            s.radius = o.radius;
        } else {
            s.model = o.model;
            s.light = o.light;
            s.parts_shown = o.category > 2;
            const auto flash = static_cast<std::int8_t>(o.flash);
            if (flash < 0) {
                ++o.flash;
                lit = false;
                s.how = seen_object::as::shield;
            } else {
                lit = flash != 0;
                if (flash > 0)
                    --o.flash;
                if (o.owner == tipped.owner) // (some species' ships ride nose down)
                    s.pitch = static_cast<std::uint16_t>(s.pitch + tipped.pitch);
            }
        }
        s.lit = lit;
        seen.push_back(s);
    }
    return seen;
}

std::vector<beam_shape> beam_shapes(const combat::world& world, const flight::matrix& camera,
                                    int eye, int max_x, int max_y, bool square_pixels) {
    const auto me = world.eye_of(eye);
    std::vector<beam_shape> out;
    for (const auto& [from, to] : world.beams) {
        beam_shape s;
        s.colour = 0x0D;
        s.at[0] = shows_at(camera, me, world.objects[static_cast<std::size_t>(from)], 0, max_x,
                           max_y, square_pixels);
        if (to == world.viewpoint) {
            // On what is flown: it spreads to the foot of the view.
            const i16 middle = w16(max_x >> 1);
            s.at[1] = {w16(middle - 10), w16(max_y)};
            s.at[2] = {w16(middle + 10), w16(max_y)};
        } else {
            const auto& target = world.objects[static_cast<std::size_t>(to)];
            s.at[1] = shows_at(camera, me, target, 0, max_x, max_y, square_pixels);
            s.at[2] = shows_at(camera, me, target, 0x28, max_x, max_y, square_pixels);
        }
        out.push_back(s);
    }
    return out;
}

beam_shape ray_shape(const combat::world& world, const flight::matrix& camera, int eye, int from,
                     int max_x, int max_y, const std::function<int(int)>& chance,
                     bool square_pixels) {
    beam_shape s;
    s.colour = 0x10;
    s.at[0] = shows_at(camera, world.eye_of(eye), world.objects[static_cast<std::size_t>(from)], 0,
                       max_x, max_y, square_pixels);
    const int edge = chance(4);
    if (edge == 1 || edge == 3) {
        const i16 y = edge == 1 ? w16(max_y) : i16{0};
        const i16 x = w16(chance(max_x));
        s.at[1] = {x, y};
        s.at[2] = {w16(x + 6), y};
    } else {
        const i16 x = edge == 0 ? w16(max_x) : i16{0};
        const i16 y = w16(chance(max_y));
        s.at[1] = {x, y};
        s.at[2] = {x, w16(y + 6)};
    }
    return s;
}

shown_target show_target(combat::world& world, int target, std::uint16_t spin) {
    auto& o = world.objects[static_cast<std::size_t>(target)];
    if (o.state() == 0x8000) {
        o.cooldown = std::min<std::int16_t>(o.cooldown, 6);
        o.model = static_cast<std::uint16_t>(o.cooldown + 6);
    }
    shown_target shown;
    shown.model = o.model;
    // (A carrier, which keeps its side to the eye.)
    shown.heading = o.category == 6 ? 0x8000 : spin;
    const auto& math = *world.env().math;
    const auto reach = w16(o.radius << 2);
    shown.y = w16(-flight::flight_math::mul(reach, math.sin(0x1000)));
    shown.z = w16(-flight::flight_math::mul(reach, math.cos(0x1000)));
    shown.lit = o.flash != 0;
    if (o.category > 2)
        for (int bit = 0; bit < 8; ++bit)
            shown.animation[static_cast<std::size_t>(1 + bit)] = (o.light >> bit) & 1;
    return shown;
}

} // namespace starspeed::games::screens
