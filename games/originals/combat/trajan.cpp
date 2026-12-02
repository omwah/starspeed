#include "games/originals/combat/trajan.h"

#include "games/common/combat/species_kit.h"

namespace starspeed::games::combat {

trajan::trajan(core::byte_view data) {
    auto byte = [&](std::size_t at) {
        return at < data.size() ? static_cast<int>(static_cast<std::uint8_t>(data[at])) : 0;
    };
    for (int k = 0; k < 3; ++k) {
        auto& s = kinds_[static_cast<std::size_t>(k)];
        s.state = static_cast<std::uint16_t>(0x1700 | (k + 3));
        s.model = static_cast<std::uint16_t>(0x100 | k);
        s.top_speed = w16(byte(static_cast<std::size_t>(k)));
        s.starts_at_top_speed = true;
        s.turn_rate = static_cast<std::uint16_t>(byte(static_cast<std::size_t>(4 + k)) << 8);
        s.hull = w16(byte(static_cast<std::size_t>(8 + 2 * k)) |
                     byte(static_cast<std::size_t>(9 + 2 * k)) << 8);
        s.radius = w16(s.hull + (s.hull >> 1));
        s.light = 1;
    }
}

int trajan::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z, int kind) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    apply(s, kinds_[static_cast<std::size_t>(kind)]);
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

void trajan::spawn_encounter(world& w, int level, int) const {
    if (level == 0) {
        auto& s = w.objects[static_cast<std::size_t>(w.allocate())];
        apply(s, station_stats);
        s.target = 0;
        s.x = s.previous_x = 0;
        s.y = s.previous_y = 6000;
        s.z = s.previous_z = w16(-2000);
    }
    if (level == 0 || level == 1) {
        spawn_ship(w, 0, 0x1194, w16(-1500), 0);
        spawn_ship(w, 0, w16(-4500), 500, 0);
        spawn_ship(w, 0x1194, 0, 0, 1);
        spawn_ship(w, w16(-4500), 0, 0, 2);
    } else if (level == 2 || level == 3) {
        const int kind = (w.env().rng->next15() & 1) + 1;
        spawn_ship(w, 2000, 0x1194, 500, kind);
    }
}

void trajan::torpedo(world& w, int index, const aim& a, int target) const {
    const int n = w.allocate();
    auto& shot = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 1));
    shot.model = 0x105;
    shot.x = shot.previous_x = ship.x;
    shot.y = shot.previous_y = ship.y;
    shot.z = shot.previous_z = ship.z;
    shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
    shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
    shot.roll = ship.roll;
    shot.turn_rate = 0x7FFF;
    shot.speed = 100;
    shot.timer = w16(w.env().frame_ticks * 0x2A);
    shot.radius = 0xF0;
    shot.damage_dealt = w16(w.env().rng->below(0x80) + 0x80);
    shot.kind = 0;
    shot.target = static_cast<std::int16_t>(target);
    w.emit(event::kind::sound, 0xD);
}

void trajan::think_gunship(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (w.beat != 0xFFFF)
        self.light ^= 3;
    int target = 0;
    auto a = aim_at(self, w.objects[0]);
    bool holds = false;
    if (self.category == 3) {
        if ((w.beat & 3) == 0)
            w.retarget_nearest(index, a.gap);
        target = std::max<int>(self.target, 0);
        a = aim_at(self, w.objects[static_cast<std::size_t>(target)]);
    } else {
        holds = a.gap < 1000;
    }
    self.speed = holds ? std::int16_t{0} : self.top_speed;
    self.want_yaw = a.yaw_error;
    self.want_pitch = a.pitch_error;
    if (w.phase <= 1)
        return;
    if (a.gap < 2000 && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks * 10);
        const int n = w.allocate();
        auto& shot = w.objects[static_cast<std::size_t>(n)];
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 2));
        shot.model = 0x104;
        shot.x = shot.previous_x = ship.x;
        shot.y = shot.previous_y = ship.y;
        shot.z = shot.previous_z = ship.z;
        shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
        shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
        shot.roll = ship.roll;
        shot.turn_rate = 0x7FFF;
        shot.speed = 150;
        shot.timer = w16(w.env().frame_ticks << 3);
        shot.radius = 0xF0;
        shot.damage_dealt = w16(w.env().rng->below(0x40) + 0x40);
        // (The slot's old target decides whether it homes: only a slot that held the player's does
        // not.)
        if (shot.target != 0)
            shot.kind = 1;
        shot.target = static_cast<std::int16_t>(target);
        w.emit(event::kind::sound, 4);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void trajan::think_torpedo_ship(world& w, int index, const senses& s) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[0]);
    self.want_yaw = a.yaw_error;
    self.want_pitch = a.pitch_error;
    self.speed = a.gap < 1000 ? std::int16_t{0} : self.top_speed;
    if (w.phase <= 1)
        return;
    if (s.may_dodge) {
        self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
        self.speed = self.top_speed;
    }
    if (!s.player_firing)
        self.want_pitch = a.pitch_error;
    if (a.gap < 4000 && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks * 20);
        torpedo(w, index, a, 0);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void trajan::think_station(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    self.heading = static_cast<std::uint16_t>(self.heading + w.env().move_ticks * 0x14);
    if ((w.beat & 1) == 0)
        self.light ^= 3;
    if (w.phase <= 1)
        return;
    const int target = std::max<int>(self.target, 0);
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(target)]);
    if (a.gap < 4000 && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks * 20);
        torpedo(w, index, a, target);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void trajan::think(world& w, int index, const senses& s) const {
    switch (w.objects[static_cast<std::size_t>(index)].category) {
    case 3:
    case 4:
        think_gunship(w, index);
        break;
    case 5:
        think_torpedo_ship(w, index, s);
        break;
    case 6:
        think_station(w, index);
        break;
    default:
        break;
    }
}

} // namespace starspeed::games::combat
