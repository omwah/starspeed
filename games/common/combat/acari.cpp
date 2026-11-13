#include "games/common/combat/acari.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}

/// A part riding on `parent`, at its position and angles, with no hull to speak of.
object& add_part(world& w, int parent, std::uint16_t model, std::uint16_t state) {
    const int n = w.allocate();
    auto& p = w.objects[static_cast<std::size_t>(n)];
    const auto& s = w.objects[static_cast<std::size_t>(parent)];
    p.model = model;
    p.set_state(state);
    p.part_offset = {0, 0, 0};
    p.x = p.previous_x = s.x;
    p.y = p.previous_y = s.y;
    p.z = p.previous_z = s.z;
    p.heading = s.heading, p.pitch = s.pitch, p.roll = s.roll;
    return p;
}

/// A homing missile leaves `ship` at `at` (an offset from it), with the given angles.
object& new_missile(world& w, int ship_index, offset at, u16 model, u16 heading, u16 pitch,
                    u16 roll) {
    const int n = w.allocate();
    auto& m = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(ship_index)];
    m.set_state(static_cast<u16>(ship.owner << 8 | 2));
    m.model = model;
    m.x = m.previous_x = w16(ship.x + at.x);
    m.y = m.previous_y = w16(ship.y + at.y);
    m.z = m.previous_z = w16(ship.z + at.z);
    m.heading = heading, m.pitch = pitch, m.roll = roll;
    m.turn_rate = 0x7FFF;
    m.speed = 300;
    m.kind = 1;
    m.target = 0;
    return m;
}

/// Where a missile leaves the ship: its own radius below its belly, turned with the ship.
offset beneath(const world& w, const object& ship) {
    const auto m =
        flight::matrix_from_angles(*w.env().math, ship.heading, static_cast<u16>(0 - ship.pitch),
                                   static_cast<u16>(0 - ship.roll));
    return rotate_offset(m, 0, ship.radius, 0);
}
} // namespace

int acari::spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0x803);
    s.model = 0x101;
    s.top_speed = s.speed = 0x78;
    s.turn_rate = 0x1000;
    s.hull = 400;
    s.radius = 0x144;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = w.env().rng->next15();
    s.pitch = w.env().rng->next15();
    s.light = 3;
    auto& part = add_part(w, n, 0x188, 0x807);
    part.hull = 1;
    part.radius = 0xF;
    part.part_offset = {0, 0x120, 0};
    part.turn_rate = 0;
    part.top_speed = 0x1E;
    part.damage_dealt = 0;
    part.flag_36 = 3;
    return n;
}

int acari::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x100;
    s.set_state(0x805);
    s.hull = 200;
    s.radius = 0xC6;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = w.env().rng->next15();
    s.pitch = w.env().rng->next15();
    s.speed = s.top_speed = 0x3C;
    s.turn_rate = 0x1800;
    return n;
}

int acari::spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x104;
    s.set_state(0x806);
    s.hull = 0x2EE;
    s.radius = 0x4B0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.target = 0;
    for (const std::uint16_t model : {0x189, 0x18A}) {
        auto& part = add_part(w, n, model, 0x804);
        part.hull = 0x3FFF;
        part.radius = 0x56C;
        part.damage_dealt = 0;
        part.flag_36 = 3;
    }
    return n;
}

void acari::spawn_encounter(world& w, int level, int) const {
    if (level == 0) {
        spawn_ship(w, 0, w16(-4000), 5000);
        spawn_ship(w, 0, w16(-4000), w16(-5000));
        spawn_fighter(w, 0, 5000, 2000);
        spawn_fighter(w, 0, 5000, w16(-2000));
        spawn_carrier(w, 0, 6000, 0);
    } else if (level == 1) {
        spawn_ship(w, w16(-5000), w16(-4000), 0);
        spawn_ship(w, 5000, w16(-4000), 0);
        spawn_fighter(w, 0, 5000, 2000);
        spawn_carrier(w, 0, 6000, 0);
    } else if (level == 2) {
        spawn_ship(w, 4000, 5000, 0);
        spawn_ship(w, 4000, w16(-5000), 0);
        spawn_fighter(w, w16(-2000), 2000, w16(-4000));
    } else if (level == 3) {
        spawn_ship(w, 5000, 500, 0);
        spawn_fighter(w, 0, 0, 5000);
    }
}

void acari::think(world& w, int index, const senses& s) const {
    switch (w.objects[static_cast<std::size_t>(index)].category) {
    case 3:
        think_fighter(w, index);
        break;
    case 5:
        think_ship(w, index, s);
        break;
    case 6:
        think_carrier(w, index);
        break;
    case 7:
        think_turret(w, index);
        break;
    default:
        break;
    }
}

void acari::think_ship(world& w, int index, const senses& s) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    self.want_pitch = a.pitch_error;
    self.want_yaw = a.yaw_error;
    if (a.gap < 1000)
        self.speed = 0;
    if (a.gap > 0x4B0) {
        self.speed = self.top_speed;
        if (!s.player_firing) {
            self.timer = 0;
        } else {
            // While the player fires, it weaves up or down.
            if (self.timer == 0)
                self.timer = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
            self.want_pitch = w16(self.want_pitch + self.timer);
        }
    }
    if (w.phase <= 1)
        return;
    if (a.gap < 0x4B0) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame << 2);
            w.emit(event::kind::sound, 0xD);
            auto& m =
                new_missile(w, index, beneath(w, self), 0x102, self.heading, self.pitch, self.roll);
            m.timer = w16(frame * 5);
            m.radius = 0xC;
            m.damage_dealt = w16(w.env().rng->below(0x10) + 0x10);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
}

void acari::think_fighter(world& w, int index) const {
    auto& rng = *w.env().rng;
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 1 >= world::capacity ||
        w.objects[static_cast<std::size_t>(index + 1)].state() != 0x807)
        self.light &= 0xFE;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.flag_36 == 0) {
        // Making a pass.
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 0xFA) {
            self.want_yaw = w16(self.want_yaw + ((rng.next15() & 1) == 0 ? -0x3000 : 0x3000));
            self.want_pitch = w16(self.want_pitch + ((rng.next15() & 1) == 0 ? -0x3000 : 0x3000));
            self.flag_36 = 1;
        }
    } else if (self.flag_36 == 1) {
        // Swerving off.
        if (a.gap > 0x113) {
            self.want_yaw = static_cast<i16>(self.heading);
            self.want_pitch = static_cast<i16>(self.pitch);
            self.flag_36 = 2;
        }
    } else if (self.flag_36 == 2) {
        // Coming round again.
        self.want_yaw = w16(self.want_yaw + 0x14);
        if (a.gap > 0x8FC)
            self.flag_36 = 0;
    }
    if (w.phase <= 1)
        return;
    if (a.gap < 0x4B0 && self.flag_36 == 0) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame << 2);
            w.emit(event::kind::sound, 0xD);
            auto& m =
                new_missile(w, index, beneath(w, self), 0x103, self.heading, self.pitch, self.roll);
            m.timer = w16(frame << 2);
            m.radius = 0x18;
            m.damage_dealt = w16(rng.below(0x20) + 0x20);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
}

void acari::think_carrier(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    for (int i = 1; i <= 2; ++i) {
        auto& part = w.objects[static_cast<std::size_t>(index + i)];
        part.heading = static_cast<u16>(i == 1 ? -w.spin[2] : w.spin[2]);
        self.damage_taken = w16(self.damage_taken + part.damage_taken);
        part.damage_taken = 0;
        self.flash |= part.flash;
        part.flash = 0;
    }
    const i16 twice = w16(self.hull * 2);
    if (w16(twice - self.damage_taken) == 0 || twice < self.damage_taken) {
        w.explode(index);
        w.remove(index);
        return;
    }
    if (w.phase <= 1)
        return;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (a.gap < 2000) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame << 1);
            w.emit(event::kind::sound, 0xD);
            auto& m = new_missile(w, index, {}, 0x102, static_cast<u16>(self.want_yaw),
                                  static_cast<u16>(self.want_pitch), 0);
            m.timer = w16(frame * 7);
            m.radius = 0xC;
            m.damage_dealt = w16(w.env().rng->below(0x10) + 0x10);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
}

} // namespace starspeed::games::combat
