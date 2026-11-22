#include "games/common/combat/dacian.h"

#include "games/common/flight/attitude.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}

/// Plus or minus a quarter turn, by the toss of the game's random number.
i16 quarter_turn(world& w) {
    return (w.env().rng->next15() & 1) == 0 ? w16(-0x4000) : w16(0x4000);
}

/// Throws the ship's aim off by a quarter turn each way.
void jink(world& w, object& self) {
    self.want_yaw = w16(self.want_yaw + quarter_turn(w));
    self.want_pitch = w16(self.want_pitch + quarter_turn(w));
}

/// A homing missile from the nose of `index`, which lives `life` frames and hits for `damage`.
void fire_missile(world& w, int index, i16 life, i16 damage) {
    const int n = w.allocate();
    auto& missile = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    missile.set_state(static_cast<u16>(ship.owner << 8 | 1));
    missile.model = w.env().hyperspeed ? 0x11 : 0x111;   // (Hyperspeed draws it from the player's models)
    const auto m =
        flight::matrix_from_angles(*w.env().math, ship.heading, static_cast<u16>(0 - ship.pitch),
                                   static_cast<u16>(0 - ship.roll));
    const auto at = rotate_offset(m, 0, ship.radius, 0);
    missile.x = missile.previous_x = w16(ship.x + at.x);
    missile.y = missile.previous_y = w16(ship.y + at.y);
    missile.z = missile.previous_z = w16(ship.z + at.z);
    missile.heading = ship.heading, missile.pitch = ship.pitch, missile.roll = ship.roll;
    missile.turn_rate = 0x7FFF;
    missile.speed = 800;
    missile.timer = life;
    missile.damage_dealt = damage;
    missile.kind = 0;
    missile.target = 0;
    w.emit(event::kind::sound, 4);
}
} // namespace

int dacian::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0xC05);
    s.model = 0x100;
    s.speed = s.top_speed = 100;
    s.turn_rate = 0xC00;
    s.hull = 300;
    s.radius = 0x140;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = static_cast<u16>(w.env().rng->next15());
    s.pitch = static_cast<u16>(w.env().rng->next15());
    return n;
}

int dacian::spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                          std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0xC03);
    s.model = 0x101;
    s.speed = s.top_speed = 0x96;
    s.turn_rate = 0x1400;
    s.hull = 0x32;
    s.radius = 0x78;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = heading, s.pitch = pitch, s.roll = roll;
    return n;
}

int dacian::spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x102;
    s.set_state(0xC06);
    s.hull = 600;
    s.radius = 0x226;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.target = 0;
    s.light = 1;
    const int p = w.allocate();
    auto& part = w.objects[static_cast<std::size_t>(p)];
    const auto& carrier = w.objects[static_cast<std::size_t>(n)];
    part.model = 0x183;
    part.set_state(0xC07);
    part.hull = 1;
    part.radius = 200;
    part.part_offset = {0, 0, 0};
    part.x = part.previous_x = carrier.x;
    part.y = part.previous_y = carrier.y;
    part.z = part.previous_z = carrier.z;
    part.heading = carrier.heading, part.pitch = carrier.pitch, part.roll = carrier.roll;
    part.turn_rate = 0;
    part.top_speed = 0;
    part.damage_dealt = 0;
    part.flag_36 = 3;
    part.kind = 1;
    return n;
}

void dacian::spawn_encounter(world& w, int level, int) const {
    if (level < 0 || level > 3)
        return;
    if (level < 2) {
        spawn_carrier(w, 0, 5000, 0);
        spawn_ship(w, 2000, 4000, 0);
        if (level == 0)
            spawn_ship(w, 0, 2000, 4000);
    } else {
        spawn_ship(w, 0, 4000, 0);
    }
}

void dacian::before_remove(world& w, int index) const {
    if ((w.objects[static_cast<std::size_t>(index)].state() & 0x7FFF) != 0xC05)
        return;
    // Five fighters fly out of the wreck in a ring.
    for (int i = 0; i < 5; ++i) {
        const auto self = w.objects[static_cast<std::size_t>(index)];
        const auto m = flight::matrix_from_angles(
            *w.env().math, static_cast<u16>(self.heading - i * 0x3333),
            static_cast<u16>(0 - self.pitch), static_cast<u16>(0 - self.roll));
        const auto at = rotate_offset(m, 0, w16(self.radius + 10), 0);
        flight::attitude a;
        a.orientation = m;
        flight::read_angles(a, *w.env().math);
        spawn_fighter(w, w16(self.x + at.x), w16(self.y + at.y), w16(self.z + at.z), a.heading,
                      a.pitch, a.roll);
    }
}

void dacian::think(world& w, int index, const senses&) const {
    const auto category = w.objects[static_cast<std::size_t>(index)].category;
    if (category == 3)
        think_fighter(w, index);
    else if (category == 5)
        think_ship(w, index);
    else if (category == 6)
        think_carrier(w, index);
}

void dacian::think_fighter(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.flag_36 == 0) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 300) {
            jink(w, self);
            self.flag_36 = 1;
        }
    } else if (self.flag_36 == 1) {
        if (a.gap > 0x145) {
            self.want_yaw = static_cast<i16>(self.heading);
            self.want_pitch = static_cast<i16>(self.pitch);
            self.flag_36 = 2;
        }
    } else if (self.flag_36 == 2) {
        self.want_yaw = w16(self.want_yaw + 0x14);
        if (a.gap > 2000)
            self.flag_36 = 0;
    }
    if (self.timer != self.damage_taken)
        jink(w, self);
    self.timer = self.damage_taken;
    if (w.phase <= 1)
        return;
    if (a.gap < 800 && self.flag_36 == 0) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame >> 1);
            fire_missile(w, index, w16(frame), 0x18);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
}

void dacian::think_ship(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (w.alarm_frames != 0 && self.flag_36 != 3) {
        jink(w, self);
        self.flag_36 = 3;
    }
    switch (self.flag_36) {
    case 0:
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 0x1C2) {
            jink(w, self);
            self.flag_36 = 1;
        }
        break;
    case 1:
        if (a.gap > 0x1DB) {
            self.want_yaw = static_cast<i16>(self.heading);
            self.want_pitch = static_cast<i16>(self.pitch);
            self.flag_36 = 2;
        }
        break;
    case 2:
        self.want_yaw = w16(self.want_yaw + 0x14);
        if (a.gap >= 0x9C5)
            self.flag_36 = 0;
        break;
    case 3:
        if (w.alarm_frames == 0)
            self.flag_36 = 0;
        break;
    default:
        break;
    }
    if (w.phase <= 1)
        return;
    if (a.gap < 0x640 && self.flag_36 == 0) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame >> 1);
            fire_missile(w, index, w16(frame << 1), 0x3C);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
}

void dacian::think_carrier(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    self.heading = static_cast<u16>(self.heading + w.env().move_ticks * 0x14);
    const bool part_there = index + 1 < world::capacity &&
                            w.objects[static_cast<std::size_t>(index + 1)].state() == 0xC07;
    if (!part_there)
        self.light &= 0xFE;
    self.weapons = part_there;
    if ((w.beat & 3) == 0) {
        i16 best = 10000;
        for (int i = 0; i < w.count; ++i) {
            const auto& o = w.objects[static_cast<std::size_t>(i)];
            if (o.state() != 0 && o.category > 2 && o.category < 7 && o.owner == 1) {
                self.target = static_cast<i16>(i);
                const i16 gap = aim_at(self, o).gap;
                if (gap < best) {
                    self.target = static_cast<i16>(i);
                    best = gap;
                }
            }
        }
        if (best > 2000) {
            self.target = -1;
            self.cooldown = 0;
        }
    }
    for (int i = 0; i < w.count; ++i) {
        auto& o = w.objects[static_cast<std::size_t>(i)];
        if (o.target >= 0 && w.objects[static_cast<std::size_t>(o.target)].state() == 0)
            o.target = 0;
    }
    if (w.phase <= 1 || w.objects[static_cast<std::size_t>(index)].target < 0)
        return;
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown == 0) {
        if (w.count < 10) {
            me.cooldown = w16(frame * 10);
            w.emit(event::kind::sound, 0x15);
            const auto m = flight::matrix_from_angles(*w.env().math, me.heading,
                                                      static_cast<u16>(0 - me.pitch),
                                                      static_cast<u16>(0 - me.roll));
            const auto at = rotate_offset(m, 0, me.radius, 0);
            const auto parent = w.objects[static_cast<std::size_t>(index)];
            const int n =
                spawn_fighter(w, w16(parent.x + at.x), w16(parent.y + at.y), w16(parent.z + at.z),
                              parent.heading, parent.pitch, parent.roll);
            w.objects[static_cast<std::size_t>(n)].target = parent.target;
        }
    } else {
        --me.cooldown;
    }
}

} // namespace starspeed::games::combat
