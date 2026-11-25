#include "games/common/combat/vitagen.h"
#include "games/common/combat/race_kit.h"

namespace starspeed::games::combat {

vitagen::vitagen(core::byte_view lights, const ship_stats& stats) : stats_(stats) {
    for (std::size_t i = 0; i < lights_.size() && i < lights.size(); ++i)
        lights_[i] = static_cast<std::uint8_t>(lights[i]);
}

void vitagen::spawn_encounter(world& w, int level, int) const {
    auto station = [&](std::int16_t y, std::int16_t z) {
        auto& s = w.objects[static_cast<std::size_t>(w.allocate())];
        apply(s, station_stats);
        s.heading = 0x8000;
        s.x = s.previous_x = 0;
        s.y = s.previous_y = y;
        s.z = s.previous_z = z;
    };
    auto ship = [&](std::int16_t y, std::int16_t z) {
        auto& s = w.objects[static_cast<std::size_t>(w.allocate())];
        apply(s, stats_);
        s.target = 0;
        s.heading = 0x4000;
        s.x = s.previous_x = 0;
        s.y = s.previous_y = y;
        s.z = s.previous_z = z;
    };
    if (level == 0) {
        station(6000, 0);
        ship(4000, 2000);
    } else if (level == 1) {
        station(6000, 500);
    } else if (level == 2 || level == 3) {
        ship(6000, 500);
    }
}

void vitagen::fire(world& w, int index, const aim& a, int life) const {
    const int n = w.allocate();
    auto& shot = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 2));
    shot.model = 0x102;
    shot.x = shot.previous_x = ship.x;
    shot.y = shot.previous_y = ship.y;
    shot.z = shot.previous_z = ship.z;
    shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
    shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
    shot.roll = ship.roll;
    shot.turn_rate = 0x4000;
    shot.speed = 300;
    shot.timer = w16(w.env().frame_ticks * life);
    shot.radius = 0x78;
    shot.damage_dealt = 0x180;
    shot.target = 0;
    shot.kind = 1;
    if (w.viewpoint == 0)
        w.emit(event::kind::sound, 4);
}

void vitagen::think_ship(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const std::uint16_t beat = w.beat;
    if ((beat & 3) == 0)
        self.light ^= 3;
    self.speed = self.top_speed;
    const auto a = aim_at(self, w.objects[0]);
    self.want_pitch = a.pitch_error;
    const std::int16_t weave = (beat & 0x10) == 0 ? w16(0x3000) : w16(-0x3000);
    if (self.mode == 0) {
        if (w16(w.sight + 400) < w16(a.gap + 0x200)) {
            if ((beat & 0xF) == 0)
                self.want_yaw = w16(weave + a.yaw_error);
        } else {
            self.want_yaw = a.yaw_error < 0 ? w16(0x4000) : w16(-0x4000);
            self.mode = 1;
        }
    } else if (a.gap < 0x9C4) {
        if ((beat & 0xF) == 0)
            self.want_yaw = w16(self.want_yaw + weave);
    } else {
        self.mode = 0;
    }
    if (w.phase <= 1)
        return;
    if (a.gap < 1000 && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks * 10);
        fire(w, index, a, 3);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void vitagen::think_station(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (w.beat != 0xFFFF) {
        self.light = lights_[self.mode & 7];
        self.mode = static_cast<std::uint8_t>((self.mode + 1) & 7);
    }
    if (w.phase <= 1)
        return;
    const auto a = aim_at(self, w.objects[0]);
    if (a.gap < 6000 && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks * 10);
        fire(w, index, a, 12);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void vitagen::think(world& w, int index, const senses&) const {
    const auto category = w.objects[static_cast<std::size_t>(index)].category;
    if (category == 3)
        think_ship(w, index);
    else if (category == 6)
        think_station(w, index);
}

} // namespace starspeed::games::combat
