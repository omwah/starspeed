#include "games/common/combat/lutin.h"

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

/// A shot from `ship` along its heading turned by the aim error.
object& new_shot(world& w, int ship_index, const aim& a, u16 state, u16 model, bool flip_roll,
                 std::int16_t speed, std::int16_t radius) {
    const int n = w.allocate();
    auto& shot = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(ship_index)];
    shot.set_state(state);
    shot.model = model;
    shot.x = shot.previous_x = ship.x;
    shot.y = shot.previous_y = ship.y;
    shot.z = shot.previous_z = ship.z;
    shot.heading = static_cast<u16>(ship.heading + a.yaw_error);
    shot.pitch = static_cast<u16>(ship.pitch + a.pitch_error);
    shot.roll =
        flip_roll ? static_cast<u16>(w16(-0x8000 - static_cast<i16>(ship.roll))) : ship.roll;
    shot.speed = speed;
    shot.radius = radius;
    return shot;
}
} // namespace

int lutin::spawn_ship(world& w, int kind, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.turn_rate = 0x1E00;
    if (kind == 3) {
        s.set_state(0x603);
        s.model = 0x101;
        s.speed = s.top_speed = 200;
        s.hull = 0x14;
        s.radius = 0x18;
        s.target = 2;
    } else {
        if (kind == 4) {
            s.set_state(0x604);
            s.model = 0x100;
            s.speed = s.top_speed = 0xDC;
            s.hull = 0xF;
            s.radius = 0x18;
        } else {
            s.set_state(0x605);
            s.model = 0x102;
            s.speed = s.top_speed = 0x96;
            s.hull = 0x4B;
            s.radius = 0x6C;
        }
        s.target = 0;
    }
    s.heading = s.want_yaw = 0x8000;
    s.roll = s.pitch = 0;
    s.want_pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

int lutin::spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x103;
    s.set_state(0x606);
    s.hull = 1000;
    s.radius = 0x420;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = 0x4000;
    s.turn_rate = 0x400;
    return n;
}

void lutin::spawn_encounter(world& w, int level, int) const {
    if (level == 0) {
        spawn_carrier(w, 0, 6000, 0);
        spawn_ship(w, 4, w16(-2000), 4000, 0);
        spawn_ship(w, 4, 2000, 4000, 0);
        spawn_ship(w, 5, w16(-1500), 6000, 300);
    } else if (level == 1) {
        spawn_carrier(w, 0, 6000, 0);
        spawn_ship(w, 4, w16(-2000), 4000, 0);
        spawn_ship(w, 4, 2000, 4000, 0);
    } else if (level == 2 || level == 3) {
        spawn_ship(w, 5, w16(-750), 6000, 0);
    }
}

void lutin::think(world& w, int index, const senses& s) const {
    switch (w.objects[static_cast<std::size_t>(index)].category) {
    case 3:
        think_escort(w, index);
        break;
    case 4:
    case 5:
        think_fighter(w, index, s);
        break;
    case 6:
        think_carrier(w, index);
        break;
    default:
        break;
    }
}

void lutin::think_escort(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (self.target < 0 || w.objects[static_cast<std::size_t>(self.target)].owner != 1)
        self.target = 2;
    if (self.target == 2 && !w.launched.empty()) {
        // It takes the first of the player's launched missiles for its own.
        self.target = static_cast<std::int16_t>(w.launched.front());
        w.launched.erase(w.launched.begin());
    }
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(self.target)]);
    if (self.target == 2) {
        // Beside the leader: swing away to one side so as to circle it.
        if (a.gap < 2000 && abs16(a.yaw_error) < 0x4001 && abs16(a.pitch_error) < 0x4001) {
            self.want_yaw = w16((a.yaw_error < 0 ? -1 : 1) * -0x4000 + a.yaw_error);
            self.want_pitch = a.pitch_error;
        }
        return;
    }
    if ((w.beat & 3) == 0) {
        self.want_yaw = a.yaw_error;
        self.want_pitch = a.pitch_error;
    }
    self.speed =
        a.gap < 400 ? w.objects[static_cast<std::size_t>(self.target)].speed : self.top_speed;
    if (w.phase != 2)
        return;
    if (a.gap < 1000 && abs16(a.yaw_error) < 0x800 && abs16(a.pitch_error) < 0x800) {
        if (self.cooldown != 0) {
            --self.cooldown;
            return;
        }
        self.cooldown = w16(frame);
        auto& shot =
            new_shot(w, index, a, static_cast<u16>(self.owner << 8 | 1), 0x11, true, 500, 4);
        shot.timer = w16(frame);
        shot.damage_dealt = 0x20;
        w.emit(event::kind::sound, 4);
    } else {
        self.cooldown = 0;
    }
}

void lutin::think_fighter(world& w, int index, const senses& s) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.mode == 0) {
        if (w.sight < w16(a.gap + 0x200) || abs16(a.yaw_error) > 0x2FFF ||
            abs16(a.pitch_error) > 0x2FFF) {
            self.want_pitch = a.pitch_error;
            self.want_yaw = a.yaw_error;
        } else {
            // Close and lined up: break away to one side before the next pass.
            self.want_pitch = w16((a.pitch_error < 0 ? -1 : 1) * -0x2000);
            self.want_yaw = w16((a.yaw_error < 0 ? -1 : 1) * -0x4000);
            self.mode = 1;
        }
        if (self.category == 5 && s.may_dodge) {
            self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
            self.mode = 2;
        }
    } else if (self.mode == 1 ? a.gap >= 1000 : (self.mode == 2 && !s.player_firing)) {
        self.mode = 0;
    }
    if (w.phase != 2)
        return;
    if (a.gap < 1000 && abs16(a.yaw_error) < 0x500 && abs16(a.pitch_error) < 0x500) {
        if (self.cooldown != 0) {
            --self.cooldown;
            return;
        }
        const bool heavy = self.category == 5;
        auto& shot = new_shot(w, index, a, static_cast<u16>(self.owner << 8 | 1), 0, true, 500, 4);
        auto& me = w.objects[static_cast<std::size_t>(index)];
        if (heavy) {
            me.cooldown = w16(frame * 6);
            shot.model = 4;
            shot.timer = w16(frame << 1);
            shot.damage_dealt = w16(w.env().rng->below(0xC0) + 0xC0);
        } else {
            me.cooldown = w16(frame << 2);
            shot.model = 0x11;
            shot.timer = w16(frame);
            shot.damage_dealt = 0x20;
        }
        w.emit(event::kind::sound, 4);
    } else {
        self.cooldown = 0;
    }
}

void lutin::think_carrier(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    self.want_yaw = a.yaw_error;
    self.want_pitch = a.pitch_error;
    if (a.gap < 4000 && abs16(a.yaw_error) < 0x800 && abs16(a.pitch_error) < 0x800) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame << 3);
            auto& shot = new_shot(w, index, a, 0x602, 4, false, 500, 0x60);
            shot.timer = w16(frame << 3);
            shot.damage_dealt = w16(w.env().rng->below(0xC0) + 0xC0);
            return;
        }
        --self.cooldown;
    }
}

} // namespace starspeed::games::combat
