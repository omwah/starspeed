#include "games/common/combat/fel.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
using M = flight::flight_math;
i16 w16(int v) {
    return static_cast<i16>(v);
}
i16 abs16(i16 v) {
    return v < 0 ? w16(-v) : v;
}

/// The part that rides on the ship at `parent`, at its position and angle.
int add_part(world& w, int parent, std::uint16_t model, std::uint16_t state, std::int16_t hull,
             std::int16_t radius) {
    const int n = w.allocate();
    auto& p = w.objects[static_cast<std::size_t>(n)];
    const auto& s = w.objects[static_cast<std::size_t>(parent)];
    p.model = model;
    p.set_state(state);
    p.hull = hull;
    p.radius = radius;
    p.part_offset = {0, 0, 0};
    p.x = p.previous_x = s.x;
    p.y = p.previous_y = s.y;
    p.z = p.previous_z = s.z;
    p.heading = s.heading, p.pitch = s.pitch, p.roll = s.roll;
    return n;
}

i16 gap_to_player(const world& w, const object& self) {
    const auto& p = w.objects[0];
    const i16 across = static_cast<i16>(M::distance(w16(self.y - p.y), w16(self.z - p.z)));
    return w16(static_cast<i16>(M::distance(w16(self.x - p.x), across)) - self.radius - p.radius);
}
} // namespace

int fel::spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x100;
    s.set_state(0x503);
    s.turn_rate = 0x800;
    s.top_speed = 0x3C;
    s.hull = 100;
    s.radius = 200;
    s.light = 1;
    s.target = 0;
    s.want_yaw = s.want_pitch = 0;
    s.heading = 0x8000;
    s.roll = s.pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    add_part(w, n, 0x186, 0x507, 100, 0xA8);
    return n;
}

int fel::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x101;
    s.set_state(0x504);
    s.turn_rate = 0x800;
    s.top_speed = 0x5A;
    s.hull = 0x7D;
    s.radius = 0x78;
    s.target = 0;
    s.want_yaw = s.want_pitch = 0;
    s.heading = 0x8000;
    s.roll = s.pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

int fel::spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x102;
    s.set_state(0x506);
    s.hull = 500;
    s.radius = 0x200;
    s.target = 0;
    s.heading = 0x8000;
    s.roll = s.pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    const int p = add_part(w, n, 0x187, 0x505, 0x3FFF, 0x200);
    auto& part = w.objects[static_cast<std::size_t>(p)];
    part.damage_dealt = 0;
    part.flag_36 = 3;
    return n;
}

void fel::spawn_encounter(world& w, int level, int) const {
    if (level == 0) {
        spawn_carrier(w, 0, 6000, 0);
        spawn_ship(w, 500, 3000, 500);
        spawn_ship(w, w16(-500), 3000, 500);
    } else if (level == 1) {
        spawn_carrier(w, 0, 6000, 0);
        spawn_ship(w, 500, 3000, 500);
    } else if (level == 2) {
        w.env().rng->next15(); // (drawn and not used)
        spawn_ship(w, 500, 6000, 500);
    } else if (level == 3) {
        spawn_fighter(w, 500, 6000, 500);
    }
}

void fel::think(world& w, int index, const senses& s) const {
    const auto category = w.objects[static_cast<std::size_t>(index)].category;
    if (category == 3 || category == 4) {
        if (w.phase <= 1)
            return;
        if (w.objects[2].state() != 0x506)
            think_free(w, index, s);
        else
            think_escort(w, index, s);
    } else if (category == 6) {
        think_carrier(w, index);
    }
}

void fel::think_free(world& w, int index, const senses& s) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if ((!w.env().hyperspeed || self.category == 3) &&
        (index + 1 >= world::capacity ||
         w.objects[static_cast<std::size_t>(index + 1)].state() != 0x507)) {
        // Without its part the ship goes faster.
        self.light = 0;
        self.top_speed = 0xBE;
    }
    const i16 player_gap = gap_to_player(w, self);
    if ((w.beat & 3) == 0)
        w.retarget_nearest(index, player_gap);
    const auto& target = w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))];
    const auto a = aim_at(self, target);
    if (!s.may_dodge || player_gap >= 2000) {
        if (self.mode == 1) {
            if (!s.player_firing)
                self.mode = 0;
        } else if (self.category == 3 && self.hull < self.damage_taken) {
            // A fighter hurt past its hull turns tail.
            self.speed = self.top_speed;
            self.want_pitch = w16(-a.pitch_error);
            self.want_yaw = w16(a.yaw_error + 0x8000);
            w.flee(index, a.gap);
        } else if (a.gap < 0x4B1) {
            if (a.gap < 1000) {
                self.speed = std::min(self.top_speed, target.top_speed);
                self.want_pitch = w16(-a.pitch_error);
                self.want_yaw = w16(a.yaw_error + 0x8000);
            }
        } else {
            self.speed = 0;
        }
    } else {
        self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
        self.want_yaw = 0;
        self.speed = self.top_speed;
        self.mode = 1;
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown == 0) {
        if (a.gap < 1000) {
            // Lays a mine.
            me.cooldown = w16(frame << 2);
            const int n = w.allocate();
            auto& mine = w.objects[static_cast<std::size_t>(n)];
            const auto& ship = w.objects[static_cast<std::size_t>(index)];
            mine.set_state(0x502);
            mine.model = 0x103;
            mine.x = mine.previous_x = ship.x;
            mine.y = mine.previous_y = ship.y;
            mine.z = mine.previous_z = ship.z;
            mine.heading = ship.heading, mine.pitch = ship.pitch, mine.roll = ship.roll;
            mine.timer = w16(frame * 20);
            mine.radius = 0x60;
            mine.damage_dealt = w16(w.env().rng->below(0x80) + 0x40);
        }
    } else {
        --me.cooldown;
    }
}

void fel::fire_homing(world& w, int index, const aim& a) const {
    const int frame = w.env().frame_ticks;
    const int n = w.allocate();
    auto& shot = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    shot.set_state(0x502);
    shot.model = 0x104;
    shot.x = shot.previous_x = ship.x;
    shot.y = shot.previous_y = ship.y;
    shot.z = shot.previous_z = ship.z;
    shot.speed = 0x96;
    shot.heading = static_cast<u16>(ship.heading + a.yaw_error);
    shot.pitch = static_cast<u16>(ship.pitch + a.pitch_error);
    shot.roll = ship.roll;
    shot.timer = w16(frame << 3);
    shot.radius = 0x60;
    shot.damage_dealt = 0x20;
    shot.kind = 1;
    shot.target = ship.target;
}

void fel::think_escort(world& w, int index, const senses& s) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.mode == 0) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
    } else if (self.mode == 2 && !s.player_firing) {
        self.mode = 0;
    }
    if (a.gap < 2000 && abs16(a.yaw_error) < 0xAAB && abs16(a.pitch_error) < 0xAAB) {
        self.speed = 0;
        self.light = static_cast<std::uint8_t>((self.light & (w.env().hyperspeed ? 0xFD : 0xF9)) | 4);
        if (self.cooldown == 0) {
            self.cooldown = w16(frame << 2);
            fire_homing(w, index, a);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
    self.speed = self.top_speed;
    self.light = static_cast<std::uint8_t>((self.light & (w.env().hyperspeed ? 0xFB : 0xF9)) | 2);
    if (s.may_dodge && a.gap < 2000) {
        self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
        self.want_yaw = 0;
        self.mode = 2;
    }
}

void fel::think_carrier(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    auto& part = w.objects[static_cast<std::size_t>(index + 1)];
    part.heading = static_cast<u16>(-w.spin[5]);
    self.damage_taken = w16(self.damage_taken + part.damage_taken);
    part.damage_taken = 0;
    self.flash |= part.flash;
    part.flash = 0;
    const i16 twice = w16(self.hull * 2);
    if (w16(twice - self.damage_taken) == 0 || twice < self.damage_taken) {
        w.explode(index);
        w.remove(index);
        return;
    }
    if (w.phase <= 1)
        return;
    if ((w.beat & 3) == 0)
        w.retarget_nearest(index, gap_to_player(w, self));
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (a.gap < 2000) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame << 2);
            fire_homing(w, index, a);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
}

} // namespace starspeed::games::combat
