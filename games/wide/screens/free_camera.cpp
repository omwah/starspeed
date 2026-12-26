// The free camera (see the header).
#include "games/wide/screens/free_camera.h"

#include "games/wide/combat/wide_math.h"

#include <algorithm>
#include <array>

namespace starspeed::games::screens {

using namespace combat::wide;

namespace {

using i64 = std::int64_t;

/// The most it goes before the hulls are looked at again: 8 units.
constexpr i64 move_step = 8 * 256;
/// The farthest up or down it looks: 89 degrees.
constexpr std::int32_t most_pitch = 1'061'812'326;
/// How far from the origin a place is held, in fine units.
constexpr i64 world_reach = (i64{1} << 30) + (i64{1} << 29);

vec place_of(const vec& anchor, const vec64& offset) {
    const auto held = [](i64 v) {
        return static_cast<std::int32_t>(std::clamp(v, -world_reach, world_reach));
    };
    return {held(anchor.x + offset.x), held(anchor.y + offset.y), held(anchor.z + offset.z)};
}

i64 length_of(const vec64& v) {
    return static_cast<i64>(length(v));
}

/// `v` made `to` long (zero stays zero).
vec64 made_long(const vec64& v, i64 to) {
    const i64 now = length_of(v);
    if (now == 0)
        return {};
    return {v.x * to / now, v.y * to / now, v.z * to / now};
}

/// Takes a camera that a hull has come over out of it: straight out from that hull's middle, and,
/// for as long as another holds it, out from that one.
vec64 put_out(const vec& anchor, vec64 offset, std::span<const camera_hull> hulls) {
    for (int tries = 0; tries < 2048; ++tries) {
        const vec at = place_of(anchor, offset);
        const int in = hull_holding(at, hulls);
        if (in < 0)
            break;
        const auto& h = hulls[static_cast<std::size_t>(in)];
        vec64 out{i64{at.x} - h.at.x, i64{at.y} - h.at.y, i64{at.z} - h.at.z};
        if (out.x == 0 && out.y == 0 && out.z == 0)
            out = {0, 0, 256};
        const vec64 by = made_long(out, move_step);
        offset = {offset.x + by.x, offset.y + by.y, offset.z + by.z};
    }
    return offset;
}

} // namespace

mat free_camera::facing() const {
    return orthonormal(multiply(pose_.basis, from_angles(static_cast<angle>(pose_.yaw),
                                                         static_cast<angle>(pose_.pitch),
                                                         static_cast<angle>(pose_.roll))));
}

void free_camera::start(const free_eye& from, const vec& anchor, int fov) {
    // (Its level is the level of what was looked from: the basis is that attitude, and the three
    // angles in it are none.)
    pose_ = {};
    pose_.offset = {i64{from.at.x} - anchor.x, i64{from.at.y} - anchor.y,
                    i64{from.at.z} - anchor.z};
    pose_.basis = from.facing;
    pose_.fov = std::clamp(fov, longest, widest);
}

void free_camera::start_beside(const mat& facing, std::int32_t radius) {
    // Behind, a little to the right and above, looking down at the ship.
    const i64 far = i64{std::max(radius, 40)} * 256;
    const vec64 offset = rotate(facing, {far * 7 / 10, -far * 2, far * 7 / 10});
    pose_ = {};
    pose_.offset = offset;
    pose_.basis = facing;
    pose_.fov = 60;
    // (The heading and pitch, in the ship's axes, that look back at its middle.)
    const vec64 back = unrotate(facing, {-offset.x, -offset.y, -offset.z});
    pose_.yaw = static_cast<std::int32_t>(atan2_turn(back.x, back.y));
    const i64 level = static_cast<i64>(
        isqrt64(static_cast<std::uint64_t>((back.x >> 4) * (back.x >> 4) +
                                           (back.y >> 4) * (back.y >> 4)))
        << 4);
    pose_.pitch = static_cast<std::int32_t>(atan2_turn(back.z, level));
}

void free_camera::step(const free_camera_input& in, const vec& anchor,
                       std::span<const camera_hull> hulls, int ticks_per_second) {
    const auto turned_by = [](std::int32_t at, int by) {
        return static_cast<std::int32_t>(static_cast<std::uint32_t>(at) +
                                         (static_cast<std::uint32_t>(by) << 16));
    };
    // (A turn is asked for as the picture shows it: with the camera tilted, to the right of the
    // picture is partly up or down.)
    const auto roll = static_cast<angle>(pose_.roll);
    const i64 c = cos30(roll), s = sin30(roll);
    const auto yaw = static_cast<int>(mul30(in.yaw, c) + mul30(in.pitch, s));
    const auto pitch = static_cast<int>(mul30(in.pitch, c) - mul30(in.yaw, s));
    pose_.yaw = turned_by(pose_.yaw, yaw);
    pose_.roll = turned_by(pose_.roll, in.roll);
    pose_.pitch = static_cast<std::int32_t>(std::clamp<i64>(
        i64{pose_.pitch} + i64{pitch} * 65536, -i64{most_pitch}, i64{most_pitch}));
    pose_.fov = std::clamp(pose_.fov - in.zoom * zoom_step, longest, widest);

    pose_.offset = put_out(anchor, pose_.offset, hulls);
    if (in.right == 0 && in.ahead == 0 && in.up == 0)
        return;
    const i64 away = length_of(pose_.offset) / 256;
    const i64 speed = std::clamp<i64>(away / 3, least_speed, most_speed);
    const i64 by = speed * 256 / std::max(1, ticks_per_second);
    const vec64 way = rotate(facing(), {i64{in.right} * by, i64{in.ahead} * by, i64{in.up} * by});

    // In steps no longer than a hull is thin, each tried whole and then along each of the world's
    // axes alone, so that the camera slides along what it meets.
    const i64 steps = std::max<i64>(1, (length_of(way) + move_step - 1) / move_step);
    const auto clear = [&](const vec64& offset) {
        return hull_holding(place_of(anchor, offset), hulls) < 0;
    };
    for (i64 n = 0; n < steps; ++n) {
        const auto part = [&](i64 v) { return v * (n + 1) / steps - v * n / steps; };
        const vec64 d{part(way.x), part(way.y), part(way.z)};
        const vec64 whole{pose_.offset.x + d.x, pose_.offset.y + d.y, pose_.offset.z + d.z};
        if (clear(whole)) {
            pose_.offset = whole;
            continue;
        }
        for (const vec64& one : std::array<vec64, 3>{{{d.x, 0, 0}, {0, d.y, 0}, {0, 0, d.z}}}) {
            const vec64 next{pose_.offset.x + one.x, pose_.offset.y + one.y,
                             pose_.offset.z + one.z};
            if (clear(next))
                pose_.offset = next;
        }
    }
    if (const i64 far = length_of(pose_.offset); far > i64{most_units} * 256)
        pose_.offset = made_long(pose_.offset, i64{most_units} * 256);
}

free_eye free_camera::eye(const vec& anchor, int viewer) const {
    free_eye out;
    out.viewer = viewer;
    out.at = place_of(anchor, pose_.offset);
    out.facing = facing();
    return out;
}

std::vector<camera_hull> world_hulls(const wide_world& world, int own) {
    std::vector<camera_hull> hulls;
    for (int i = 0; i < world.count; ++i) {
        const auto& b = world.bodies[static_cast<std::size_t>(i)];
        const bool mine = i == own;
        const bool solid = b.category == 3 || b.category == 5 || (b.category == 8 && b.kind == 1);
        if (b.state() == 0 || (!mine && !solid))
            continue;
        // (A body of scenery is kept out of as the fight keeps ships out of it: its own hull
        // boxes, or the sphere of its radius. Its model's number is no ship's, and the boxes
        // `shape_of_body` gives for it are a ship's list's, or a cube of its radius.)
        const auto* shape = b.category == 8 ? world.scenery_hull(i) : &world.shape_of_body(i);
        hulls.push_back({b.at, b.facing, shape, b.radius, mine});
    }
    return hulls;
}

} // namespace starspeed::games::screens
