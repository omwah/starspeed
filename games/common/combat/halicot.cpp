#include "games/common/combat/halicot.h"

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

i16 gap_to_player(const world& w, const object& self) {
    using M = flight::flight_math;
    const auto& p = w.objects[0];
    const i16 across = static_cast<i16>(M::distance(w16(self.y - p.y), w16(self.z - p.z)));
    return w16(static_cast<i16>(M::distance(w16(self.x - p.x), across)) - self.radius - p.radius);
}

/// A bolt from `index` along its heading turned by the aim error.
void fire_bolt(world& w, int index, const aim& a, std::int16_t timer) {
    const int n = w.allocate();
    auto& shot = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    shot.set_state(static_cast<u16>(ship.owner << 8 | 1));
    shot.model = 0x11;
    shot.x = shot.previous_x = ship.x;
    shot.y = shot.previous_y = ship.y;
    shot.z = shot.previous_z = ship.z;
    shot.heading = static_cast<u16>(ship.heading + a.yaw_error);
    shot.pitch = static_cast<u16>(ship.pitch + a.pitch_error);
    shot.roll = static_cast<u16>(w16(-0x8000 - static_cast<i16>(ship.roll)));
    shot.speed = 400;
    shot.radius = 0;
    shot.timer = timer;
    shot.damage_dealt = 0x10;
    w.emit(event::kind::sound, 4);
}
} // namespace

int halicot::spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0xE03);
    s.model = 0x100;
    s.speed = s.top_speed = 0x96;
    s.turn_rate = 0x3200;
    s.hull = 0x14;
    s.radius = 0x14;
    s.target = 0;
    s.heading = s.want_yaw = 0x8000;
    s.roll = s.pitch = 0;
    s.want_pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

int halicot::spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x101;
    s.set_state(0xE06);
    s.hull = 700;
    s.radius = 0x2A0;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = 0x8000;
    s.turn_rate = 0;
    s.weapons = 1;
    s.light = 0x1F;
    const int p = w.allocate();
    auto& part = w.objects[static_cast<std::size_t>(p)];
    part.model = 0x184;
    part.set_state(0xE07);
    part.hull = 1;
    part.radius = 0x70;
    part.part_offset = {0, 0, 0xF0};
    part.x = part.previous_x = s.x;
    part.y = part.previous_y = s.y;
    part.z = part.previous_z = s.z;
    part.heading = s.heading, part.pitch = s.pitch, part.roll = s.roll;
    part.damage_dealt = 0;
    part.flag_36 = 3;
    return n;
}

void halicot::spawn_encounter(world& w, int level, int) const {
    if (level < 0 || level > 3)
        return;
    if (level < 2)
        spawn_carrier(w, 0, 6000, 0);
    spawn_fighter(w, w16(-750), 6000, 0);
    spawn_fighter(w, 0x2EE, 6000, 0);
    spawn_fighter(w, 0, 6000, 1000);
}

void halicot::think(world& w, int index, const senses&) const {
    const auto category = w.objects[static_cast<std::size_t>(index)].category;
    if (category == 3)
        think_fighter(w, index);
    else if (category == 6)
        think_carrier(w, index);
}

void halicot::think_fighter(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if ((w.beat & 3) == 0)
        w.retarget_nearest(index, gap_to_player(w, self));
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.mode == 0) {
        if (w.sight < w16(a.gap + 0x200) || abs16(a.yaw_error) > 0x2FFF ||
            abs16(a.pitch_error) > 0x2FFF) {
            self.want_pitch = a.pitch_error;
            self.want_yaw = a.yaw_error;
        } else {
            self.want_pitch = w16((a.pitch_error < 0 ? -1 : 1) * -0x2000);
            self.want_yaw = w16((a.yaw_error < 0 ? -1 : 1) * -0x4000);
            self.mode = 1;
        }
    } else if (a.gap > 499) {
        self.mode = 0;
    }
    if (w.phase != 2)
        return;
    if (a.gap < 800 && abs16(a.yaw_error) < 0x800 && abs16(a.pitch_error) < 0x800 &&
        self.cooldown == 0) {
        self.cooldown = w16(frame);
        fire_bolt(w, index, a, w16(frame << 1));
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

void halicot::think_carrier(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 1 >= world::capacity ||
        w.objects[static_cast<std::size_t>(index + 1)].state() != 0xE07) {
        self.light &= 0xFE;
        self.weapons = 0;
    }
    if ((w.beat & 3) == 0)
        w.retarget_nearest(index, gap_to_player(w, self));
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (w.phase != 2)
        return;
    if (a.gap < 2000 && self.cooldown == 0) {
        self.cooldown = w16(frame);
        fire_bolt(w, index, a, w16(frame * 5));
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

} // namespace starspeed::games::combat
