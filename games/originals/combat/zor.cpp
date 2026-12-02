#include "games/originals/combat/zor.h"

#include "games/common/combat/species_kit.h"

namespace starspeed::games::combat {

void zor::spawn_encounter(world& w, int level, int) const {
    auto ship = [&](std::int16_t x, std::int16_t y, std::int16_t z, std::uint16_t heading) {
        auto& s = w.objects[static_cast<std::size_t>(w.allocate())];
        apply(s, stats_);
        s.target = 0;
        s.heading = heading;
        s.pitch = s.roll = 0;
        s.x = s.previous_x = x;
        s.y = s.previous_y = y;
        s.z = s.previous_z = z;
        s.cooldown = w16(w.env().frame_ticks);
        s.light = 0;
    };
    if (level == 0 || level == 1) {
        ship(w16(-6000), 6000, 0, 0x3000);
        ship(3000, 3000, 0, 0xD000);
    } else if (level == 2 || level == 3) {
        ship(w16(-750), 6000, 2000, 0xC000);
        w.begin_demand();
    }
}

void zor::think(world& w, int index, const senses&) const {
    if (index == 2)
        w.tick_demand();
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    const int frame = w.env().frame_ticks;
    const std::int16_t half = w16((frame + 1) >> 1);
    auto turn = [&self](int by) { self.heading = static_cast<std::uint16_t>(self.heading + by); };
    // Counts the step's time down; true when it has run out.
    auto done = [&self] {
        self.cooldown = w16(self.cooldown - 1);
        return self.cooldown <= 0;
    };
    switch (self.flag_36) {
    case 0:
        if (a.gap <= 800) {
            self.flag_36 = 1;
            self.cooldown = half;
        } else {
            self.speed = self.top_speed;
        }
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        return;
    case 1:
        self.speed = 0;
        self.light = 1;
        if (done()) {
            self.flag_36 = 2;
            self.cooldown = half;
            turn(0x1000);
        }
        return;
    case 2:
        if (done()) {
            self.flag_36 = 3;
            self.cooldown = half;
            turn(-0x1000);
        }
        return;
    case 3:
        if (done()) {
            self.flag_36 = 4;
            self.cooldown = half;
            turn(-0x1000);
        }
        return;
    case 4:
        if (done()) {
            self.flag_36 = 5;
            self.cooldown = half;
            turn(0x1000);
        }
        return;
    case 5: {
        if (!done())
            return;
        if (w.phase == 2) {
            const auto& me = w.objects[static_cast<std::size_t>(index)];
            const auto m = flight::matrix_from_angles(*w.env().math, me.heading,
                                                      static_cast<std::uint16_t>(0 - me.pitch),
                                                      static_cast<std::uint16_t>(0 - me.roll));
            for (int k = 0; k < 2; ++k) {
                const int n = w.allocate();
                auto& missile = w.objects[static_cast<std::size_t>(n)];
                const auto& ship = w.objects[static_cast<std::size_t>(index)];
                const auto at =
                    rotate_offset(m, k == 0 ? std::int16_t{600} : std::int16_t{-600}, 0, 0);
                missile.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 2));
                missile.model = 0x101;
                missile.x = missile.previous_x = w16(ship.x + at.x);
                missile.y = missile.previous_y = w16(ship.y + at.y);
                missile.z = missile.previous_z = w16(ship.z + at.z);
                missile.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
                missile.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
                missile.roll = ship.roll;
                missile.turn_rate = 0x7FFF;
                missile.speed = 400;
                missile.timer = w16(frame * 5);
                missile.radius = 0x96;
                missile.damage_dealt = w16(w.env().rng->below(0x40) + 0x40);
                missile.kind = 1;
                missile.target = 0;
                w.emit(event::kind::sound, 0xD);
            }
        }
        auto& me = w.objects[static_cast<std::size_t>(index)];
        me.want_yaw = me.want_pitch = 0;
        me.heading = static_cast<std::uint16_t>(me.heading + a.yaw_error + 0x8000);
        me.pitch = static_cast<std::uint16_t>(me.pitch + a.pitch_error);
        me.cooldown = w16(frame * 6);
        me.flag_36 = 6;
        me.speed = me.top_speed;
        me.light = 0;
        return;
    }
    case 6:
        if (done()) {
            self.flag_36 = 0;
            self.heading = static_cast<std::uint16_t>(self.heading + a.yaw_error);
            self.pitch = static_cast<std::uint16_t>(self.pitch + a.pitch_error);
            self.want_yaw = self.want_pitch = 0;
        }
        return;
    default:
        return;
    }
}

} // namespace starspeed::games::combat
