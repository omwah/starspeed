#include "games/common/combat/dignee.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}
i16 abs16(i16 v) {
    return v < 0 ? w16(-v) : v;
}
/// How far to the side each of the three missiles of a spread starts (the game's table).
constexpr std::array<std::int16_t, 3> spread = {0, -300, 300};

void add_part(world& w, int parent, u16 model, i16 radius, std::array<i16, 3> offset) {
    const int n = w.allocate();
    auto& p = w.objects[static_cast<std::size_t>(n)];
    const auto& s = w.objects[static_cast<std::size_t>(parent)];
    p.model = model;
    p.set_state(0xD07);
    p.hull = 1;
    p.radius = radius;
    p.part_offset = offset;
    p.x = p.previous_x = s.x;
    p.y = p.previous_y = s.y;
    p.z = p.previous_z = s.z;
    p.heading = s.heading, p.pitch = s.pitch, p.roll = s.roll;
    p.damage_dealt = 0;
    p.flag_36 = 3;
}

/// The three missiles of a spread, leaving from `from` (an offset per missile along x of the
/// frame the matrix gives) with the given angles.
void fire_spread(world& w, int index, const flight::matrix& m, i16 reach, u16 heading, u16 pitch) {
    const int frame = w.env().frame_ticks;
    for (int i = 0; i < 3; ++i) {
        const int n = w.allocate();
        auto& missile = w.objects[static_cast<std::size_t>(n)];
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        missile.set_state(static_cast<u16>(ship.owner << 8 | 2));
        missile.model = 0x102;
        const auto at = rotate_offset(m, spread[static_cast<std::size_t>(i)], reach, 0);
        missile.x = missile.previous_x = w16(ship.x + at.x);
        missile.y = missile.previous_y = w16(ship.y + at.y);
        missile.z = missile.previous_z = w16(ship.z + at.z);
        missile.heading = heading;
        missile.pitch = pitch;
        missile.timer = w16(frame * 7);
        missile.speed = 0xFA;
        missile.radius = 0xB4;
        missile.damage_dealt = 0x30;
        missile.turn_rate = 0x7FFF;
        missile.kind = w.env().rng->below(4) == 0;
        if (w.env().hyperspeed && reach == 0)   // (Hyperspeed's side volley is given the ship's own target)
            missile.target = static_cast<std::int16_t>(std::max<int>(ship.target, 0));
    }
    w.emit(event::kind::sound, 0xD);
}
} // namespace

int dignee::spawn_leader(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x101;
    s.set_state(0xD06);
    s.hull = 2000;
    s.radius = 2000;
    s.target = 0;
    s.heading = 0x8000;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.weapons = 1;
    s.light = 1;
    add_part(w, n, 0x184, 0x365, {0, 0, w16(0xFEE0)});
    return n;
}

int dignee::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x100;
    s.set_state(0xD04);
    s.turn_rate = 0xC00;
    s.speed = s.top_speed = 0x1E;
    s.hull = 0x2EE;
    s.radius = 0x2EE;
    s.target = 0;
    s.want_yaw = s.want_pitch = 0;
    s.heading = static_cast<u16>((x < 0 ? -1 : 1) << 13);
    s.roll = s.pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.weapons = 1;
    s.light = 1;
    add_part(w, n, 0x183, 0xC0, {0, w16(0xFD90), 0});
    return n;
}

void dignee::spawn_encounter(world& w, int level, int) const {
    if (level == 0) {
        spawn_leader(w, 0, 6000, w16(-1000));
        spawn_ship(w, 3000, 5000, w16(-1000));
        spawn_ship(w, w16(-3000), 4000, w16(-1000));
    } else if (level == 1) {
        spawn_leader(w, 0, 6000, w16(-1000));
        spawn_ship(w, 3000, 4500, w16(-1000));
    } else if (level == 2 || level == 3) {
        spawn_ship(w, w16(-1000), 6000, 1000);
    }
}

void dignee::think(world& w, int index, const senses&) const {
    const auto category = w.objects[static_cast<std::size_t>(index)].category;
    if (category == 6)
        think_leader(w, index);
    else if (category == 4)
        think_ship(w, index);
}

void dignee::think_ship(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 1 >= world::capacity ||
        w.objects[static_cast<std::size_t>(index + 1)].state() != 0xD07) {
        self.light &= 0xFE;
        self.weapons = 0;
    }
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (a.gap > 0x5DC) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
    }
    // The further along the table, the closer it comes.
    const i16 place = w16(index * 300 - 0xD48);
    if (w16(-a.gap) != place && a.gap <= w16(-place) && abs16(a.yaw_error) < 0x4001 &&
        abs16(a.pitch_error) < 0x4001)
        self.want_yaw = w16((a.yaw_error < 0 ? -1 : 1) * -0x4000 + a.yaw_error);
    if (w.phase <= 1)
        return;
    if (a.gap < 0x9C4 && abs16(w16(abs16(a.yaw_error) - 0x4000)) < 0x800 && self.cooldown == 0) {
        self.cooldown = w16(frame * 10);
        const u16 heading = static_cast<u16>((a.yaw_error < 0 ? -1 : 1) * 0x4000 + self.heading);
        const auto m =
            flight::matrix_from_angles(*w.env().math, heading, static_cast<u16>(0 - self.pitch),
                                       static_cast<u16>(0 - self.roll));
        fire_spread(w, index, m, 0, heading, static_cast<u16>(self.pitch + a.pitch_error));
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

void dignee::think_leader(world& w, int index) const {
    if (w.phase <= 1)
        return;
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 1 >= world::capacity ||
        w.objects[static_cast<std::size_t>(index + 1)].state() != 0xD07) {
        self.light &= 0xFE;
        self.weapons = 0;
    }
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (a.gap < 0x9C4 && self.cooldown == 0) {
        self.cooldown = w16(frame * 10);
        const u16 heading = static_cast<u16>(self.heading + a.yaw_error);
        const u16 pitch = static_cast<u16>(self.pitch + a.pitch_error);
        const auto m = flight::matrix_from_angles(
            *w.env().math, heading, static_cast<u16>(0 - pitch), static_cast<u16>(0 - self.roll));
        fire_spread(w, index, m, 2000, heading, pitch);
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

} // namespace starspeed::games::combat
