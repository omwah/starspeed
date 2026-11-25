#include "games/common/combat/collector.h"
#include "games/common/combat/race_kit.h"

namespace starspeed::games::combat {

void collector::spawn_encounter(world& w, int level, int) const {
    if (level < 0 || level > 3)
        return;
    auto& s = w.objects[static_cast<std::size_t>(w.allocate())];
    s.target = 0;
    s.pitch = s.roll = 0;
    if (level < 2) {
        apply(s, station_stats);
        s.x = s.previous_x = w16(-500);
        s.y = s.previous_y = 4000;
        s.z = s.previous_z = 400;
        s.weapons = s.light;
        return;
    }
    apply(s, stats_);
    s.heading = 0x3000;
    s.x = s.previous_x = w16(-1000);
    s.y = s.previous_y = 0x1394;
    s.z = s.previous_z = w16(-1000);
    s.light = w.phase > 1 ? 1 : 0;
    s.weapons = s.light;
}

void collector::fire(world& w, int index, const aim& a, std::int16_t damage) const {
    const int n = w.allocate();
    auto& shot = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 1));
    shot.model = 0x102;
    shot.x = shot.previous_x = ship.x;
    shot.y = shot.previous_y = ship.y;
    shot.z = shot.previous_z = ship.z;
    shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
    shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
    shot.roll = ship.roll;
    shot.speed = 400;
    shot.timer = w16(w.env().frame_ticks << 2);
    shot.radius = 8;
    shot.damage_dealt = damage;
    shot.turn_rate = 0x4000;
    shot.target = 0;
    shot.kind = 1;
    if (w.viewpoint == 0)
        w.emit(event::kind::sound, 4);
}

void collector::think_ship(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[0]);
    if (self.mode == 0) {
        if (w16(w.sight + 800) < w16(a.gap + 0x200)) {
            self.want_pitch = a.pitch_error;
            self.want_yaw = a.yaw_error;
        } else {
            self.want_pitch = a.pitch_error < 0 ? w16(0x2000) : w16(-0x2000);
            self.want_yaw = a.yaw_error < 0 ? w16(0x4000) : w16(-0x4000);
            self.mode = 1;
        }
    } else if (a.gap > 0x95F) {
        self.mode = 0;
    }
    if (w.phase <= 1)
        return;
    self.light = a.gap < 0x514 ? 1 : 0;
    self.weapons = self.light;
    if (a.gap < 1000 && abs16(a.yaw_error) < 0x1000 && abs16(a.pitch_error) < 0x1000 && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks);
        fire(w, index, a, 0x24);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void collector::think_station(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    self.heading = static_cast<std::uint16_t>(self.heading + w.env().move_ticks * 0x40);
    if (w.phase <= 1)
        return;
    if (self.timer == 0) {
        self.light ^= 1;
        self.weapons = self.light;
        self.timer = w16(self.light == 0 ? w.env().frame_ticks << 1 : w.env().frame_ticks * 3);
    } else {
        --self.timer;
    }
    const auto a = aim_at(self, w.objects[0]);
    if (a.gap < 0x5DC && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks);
        fire(w, index, a, 0x18);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void collector::think(world& w, int index, const senses&) const {
    if (w.objects[static_cast<std::size_t>(index)].category == 3)
        think_ship(w, index);
    else
        think_station(w, index);
}

} // namespace starspeed::games::combat
