#include "games/wide/combat/wide_fight.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>

namespace starspeed::games::combat {

namespace {
/// A Q30 number as a Q15 one, to the nearest, held to what 16 bits can say.
std::int16_t q15_of(std::int32_t v) {
    const std::int32_t r = (v + 0x4000) >> 15;
    return static_cast<std::int16_t>(std::clamp(r, -32767, 32767));
}

/// The entry of `m` at (row, column).
std::int16_t at_of(const wide::mat& m, int row, int column) {
    return q15_of(m[static_cast<std::size_t>(3 * row + column)]);
}

/// A length in fine units as whole units, rounded down (held to what 32 bits take, which the
/// world's places never reach: they are held to 1.5 times 2^30 fine units).
std::int32_t whole(std::int64_t fine) {
    return static_cast<std::int32_t>(
        std::clamp<std::int64_t>(fine >> 8, std::numeric_limits<std::int32_t>::min(),
                                 std::numeric_limits<std::int32_t>::max()));
}

/// A turn rate (an unsigned 16-bit word that is a signed number) as a signed whole number.
std::int32_t signed_of(std::uint16_t rate) {
    return static_cast<std::int16_t>(rate);
}

/// The body at `index`, which the caller keeps inside the table.
const wide::body& body_at(const wide::wide_world& w, int index) {
    return w.bodies.at(static_cast<std::size_t>(index));
}
wide::body& body_at(wide::wide_world& w, int index) {
    return w.bodies.at(static_cast<std::size_t>(index));
}

/// The aim of the wide world as the interface says it.
sim_aim narrowed(const wide::wide_aim& a) {
    return {a.dx, a.dy, a.dz, a.yaw_error, a.pitch_error, a.gap};
}
} // namespace

/// The attitude as the view's camera: the world's x, z and y against the camera's right, up and
/// ahead, with the depth's sign the way `rotation_zyx` has it.
space3d::mat3 camera_of(const wide::mat& m) {
    const auto f = [&m](int row, int column) { return at_of(m, row, column); };
    const auto n = [&m](int row, int column) {
        return static_cast<std::int16_t>(-at_of(m, row, column));
    };
    return {
        {{f(0, 0), f(0, 2), n(0, 1)}, {f(2, 0), f(2, 2), n(2, 1)}, {n(1, 0), n(1, 2), f(1, 1)}}};
}

/// The same rotation as the matrix the projection takes: rows are the world's x, z and y, columns
/// the camera's right, up and ahead.
flight::matrix projection_of(const wide::mat& m) {
    const auto f = [&m](int row, int column) { return at_of(m, row, column); };
    return {f(0, 0), f(0, 2), f(0, 1), f(2, 0), f(2, 2), f(2, 1), f(1, 0), f(1, 2), f(1, 1)};
}

/// The matrix a flown craft keeps beside its angles.
flight::matrix flown_of(const wide::mat& m) {
    const auto f = [&m](int row, int column) { return at_of(m, row, column); };
    const auto n = [&m](int row, int column) {
        return static_cast<std::int16_t>(-at_of(m, row, column));
    };
    return {f(0, 0), n(0, 2), f(0, 1), n(2, 0), f(2, 2), n(2, 1), f(1, 0), n(1, 2), f(1, 1)};
}

/// A drawn thing's orientation is the transpose of the camera made from its own angles.
space3d::mat3 orientation_of(const wide::mat& m) {
    return space3d::transpose(camera_of(m));
}

/// A copy of the whole world (its hooks capture no pointer into this fight).
std::unique_ptr<fight_sim> wide_fight::clone() const {
    return std::make_unique<wide_fight>(*this);
}

/// The player's eye, then what the world does at the start of a fight.
void wide_fight::begin(const fight_setup& setup, const enemy_species* species) {
    w_.eye_offset = {setup.eye[0], setup.eye[1], setup.eye[2]};
    w_.begin(setup, species);
}

void wide_fight::place_player(const std::array<int, 3>& at, std::uint16_t heading,
                              std::uint16_t pitch) {
    w_.to_origin(0);
    auto& p = body_at(w_, 0);
    p.at = p.previous = {at[0] * 256, at[1] * 256, at[2] * 256};
    w_.face(0, heading, pitch, 0);
}

/// A copy of the fields the screen reads; the angles are the attitude's, in 16 bits.
sim_object wide_fight::at(int index) const {
    const auto& b = body_at(w_, index);
    sim_object s;
    s.model = b.model;
    s.category = b.category, s.owner = b.owner, s.kind = b.kind;
    s.flash = b.flash, s.light = b.light, s.weapons = b.weapons;
    s.launch_type = b.launch_type;
    s.speed = b.speed, s.top_speed = b.top_speed, s.hull = b.hull;
    s.damage_taken = b.damage_taken, s.radius = b.radius;
    s.x = whole(b.at.x), s.y = whole(b.at.y), s.z = whole(b.at.z);
    s.previous_x = whole(b.previous.x), s.previous_y = whole(b.previous.y),
    s.previous_z = whole(b.previous.z);
    s.step = b.step;
    s.ejecting = b.eject > 0;
    s.target = static_cast<std::int16_t>(b.target);
    s.heading = b.heading16(), s.pitch = b.pitch16(), s.roll = b.roll16();
    return s;
}

/// The world's aim of the two bodies: exact, nothing wraps.
sim_aim wide_fight::aim(int from, int to) const {
    return narrowed(w_.aim_at(from, to));
}

/// The world's aim from the eye of `from`.
sim_aim wide_fight::aim_from_eye(int from, int to) const {
    return narrowed(w_.aim_from_eye(from, to));
}

/// The world's fields as the screen reads them.
fight_status wide_fight::status() const {
    fight_status s;
    s.phase = w_.phase, s.level = w_.level, s.score = w_.score, s.absorbed = w_.absorbed;
    s.last_struck = w_.last_struck, s.system_number = w_.system_number;
    s.shield_front = w_.shield_front, s.shield_back = w_.shield_back;
    s.shield_front_extra = w_.shield_front_extra, s.shield_back_extra = w_.shield_back_extra;
    s.alarm_frames = w_.alarm_frames, s.fade_stretch = w_.fade_stretch;
    s.fade_level = w_.fade_level;
    s.beat = w_.beat;
    s.held = w_.held, s.over = w_.over, s.fired_now = w_.fired_now, s.probe_out = w_.probe_out;
    return s;
}

/// Sets the speed (a whole number: it is not cut to 16 bits).
void wide_fight::set_speed(int index, int speed) {
    body_at(w_, index).speed = speed;
}

/// Sets the top speed.
void wide_fight::set_top_speed(int index, int top) {
    body_at(w_, index).top_speed = top;
}

/// Hands the frame's turn to the world. A roll of `flight::turn` makes the roll angle smaller, a
/// roll of the world's makes it bigger, so it goes in with its sign turned.
void wide_fight::steer_flown(const flight::turn_rates& rates) {
    wide::turn_asked asked;
    asked.yaw = signed_of(rates.yaw);
    asked.pitch = signed_of(rates.pitch);
    asked.roll = -signed_of(rates.roll);
    w_.set_turning(w_.viewpoint, asked);
}

/// The angles and the matrix the screen keeps of what it flies.
flight::attitude wide_fight::look(int eye) const {
    const auto& b = body_at(w_, eye);
    flight::attitude a;
    a.orientation = flown_of(b.facing);
    a.heading = b.heading16(), a.pitch = b.pitch16(), a.roll = b.roll16();
    return a;
}

wide::mat wide_fight::camera_facing(int eye) const {
    const auto& b = body_at(w_, eye);
    // A craft that has pitched over backwards is looked out of the right way up: turned about,
    // and rolled the other way round (as the screen does it from the 16-bit angles).
    if (const int tilt = static_cast<std::int16_t>(b.pitch16()); tilt > 0x4000 || tilt < -0x4000)
        return wide::from_angles(b.heading + 0x80000000u, 0x80000000u - b.pitch,
                                 0x80000000u - b.roll);
    return b.facing;
}

/// The view's camera from the body's attitude.
space3d::mat3 wide_fight::camera(int eye) const {
    return camera_of(camera_facing(eye));
}

/// The matrix the projection takes, from the body's attitude.
flight::matrix wide_fight::projection(int eye) const {
    return projection_of(body_at(w_, eye).facing);
}

/// The camera of the view that is drawn: the attitude with the window's turn in it, or the free
/// eye's, looked out of the right way up as `camera` does it.
wide::mat wide_fight::view_camera_facing(int eye) const {
    if (!w_.view_is_moved(eye))
        return camera_facing(eye);
    const auto facing = w_.view_facing(eye);
    wide::angle heading = 0, pitch = 0, roll = 0;
    wide::angles_of(facing, heading, pitch, roll);
    if (const int tilt = static_cast<std::int16_t>(wide::body::angle16(pitch));
        tilt > 0x4000 || tilt < -0x4000)
        return wide::from_angles(heading + 0x80000000u, 0x80000000u - pitch, 0x80000000u - roll);
    return facing;
}

space3d::mat3 wide_fight::view_camera(int eye) const {
    return camera_of(view_camera_facing(eye));
}

flight::matrix wide_fight::view_projection(int eye) const {
    if (!w_.view_is_moved(eye))
        return projection(eye);
    return projection_of(w_.view_facing(eye));
}

std::array<std::int32_t, 3>
wide_fight::in_view(const std::array<std::int32_t, 3>& ship_axes) const {
    if (w_.view_is_free(0)) {
        // (Through the world's axes: the ship's turn, then the eye's turned back.)
        const auto world =
            wide::rotate(w_.bodies[0].facing, {ship_axes[0], ship_axes[1], ship_axes[2]});
        const auto v = wide::unrotate(w_.camera->facing, world);
        return {static_cast<std::int32_t>(v.x), static_cast<std::int32_t>(v.y),
                static_cast<std::int32_t>(v.z)};
    }
    if (!w_.window || w_.window->viewer != 0)
        return ship_axes;
    const auto turn = wide::from_angles(static_cast<wide::angle>(w_.window->yaw) << 16,
                                        static_cast<wide::angle>(w_.window->pitch) << 16, 0);
    const auto v = wide::unrotate(turn, {ship_axes[0], ship_axes[1], ship_axes[2]});
    return {static_cast<std::int32_t>(v.x), static_cast<std::int32_t>(v.y),
            static_cast<std::int32_t>(v.z)};
}

std::array<std::int32_t, 3> wide_fight::view_from_eye(int eye, int to) const {
    return from_place(w_.view_eye_at(eye), to);
}

std::array<std::int32_t, 3> wide_fight::view_from_eye_part(int eye, int to) const {
    const auto from = w_.view_eye_at(eye);
    const auto& at = body_at(w_, to).at;
    const auto part = [](std::int32_t to, std::int32_t of) {
        const std::int64_t fine = static_cast<std::int64_t>(to) - of;
        // (Where the whole units were held to 32 bits, what is past them is no part of a unit.)
        const std::int64_t units = fine >> 8;
        if (units < std::numeric_limits<std::int32_t>::min() ||
            units > std::numeric_limits<std::int32_t>::max())
            return 0;
        return static_cast<int>(fine & 255);
    };
    return {part(at.x, from.x), part(at.y, from.y), part(at.z, from.z)};
}

/// From the eye's own place (a ship's eye is not its centre) to the body `to`, in whole units.
std::array<std::int32_t, 3> wide_fight::from_eye(int eye, int to) const {
    return from_place(w_.eye_at(eye), to);
}

/// From the place `from` to the body `to`, in whole units.
std::array<std::int32_t, 3> wide_fight::from_place(const wide::vec& from, int to) const {
    const auto& at = body_at(w_, to).at;
    // (The difference of two places is worked out in 64 bits: two places at opposite ends of the
    // world are further apart than 32 bits of fine units.)
    const auto between = [](std::int32_t to, std::int32_t of) {
        return whole(static_cast<std::int64_t>(to) - of);
    };
    return {between(at.x, from.x), between(at.y, from.y), between(at.z, from.z)};
}

} // namespace starspeed::games::combat
