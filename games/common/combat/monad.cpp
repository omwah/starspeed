#include "games/common/combat/monad.h"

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
} // namespace

int monad::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0x1003);
    s.model = 0x100;
    s.hull = w.level < 2 ? 0x65 : 0x28;
    s.speed = s.top_speed = w.level < 2 ? 0x96 : 100;
    s.turn_rate = 0x7FFF;
    s.radius = 0x50;
    s.target = 0;
    s.heading = s.want_yaw = 0x8000;
    s.roll = s.pitch = 0;
    s.want_pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

void monad::spawn_encounter(world& w, int level, int) const {
    if (w.phase != 2 || level < 0)
        return;
    if (level < 2) {
        w.level = level = 2;
    } else if (level == 3) {
        spawn_ship(w, w16(-500), 2500, w16(-750));
        return;
    } else if (level != 2) {
        return;
    }
    spawn_ship(w, w16(-500), 2500, w16(-750));
    spawn_ship(w, 2000, 500, 750);
    spawn_ship(w, 0, w16(-4000), 0);
}

void monad::think(world& w, int index, const senses&) const {
    if (w.objects[static_cast<std::size_t>(index)].category != 3)
        return;
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.mode == 0) {
        if (w.sight < w16(a.gap + 0x200) || abs16(a.yaw_error) > 0x2FFF) {
            self.want_pitch = a.pitch_error;
            self.want_yaw = a.yaw_error;
        } else {
            // Close and lined up: turn right about.
            self.want_yaw = (w.env().rng->next15() & 1) == 0 ? w16(0x7FFF) : w16(0x8001);
            self.mode = 1;
        }
    } else if (self.mode == 1) {
        if (a.gap > 0x31) {
            self.roll = static_cast<u16>(self.roll + w.env().move_ticks * 0x400);
            self.mode = 2;
        }
    } else if (self.mode == 2) {
        const i16 step = w16(w.env().move_ticks * 0x200);
        self.roll = static_cast<u16>(self.roll + step);
        const i16 turned = abs16(static_cast<i16>(self.roll));
        if (turned < step && static_cast<i16>(self.roll) != -0x8000) {
            self.roll = 0;
            self.mode = 3;
        }
    } else if (a.gap > 799) {
        self.mode = 0;
    }
    if (a.gap < 200 && abs16(a.yaw_error) < 0x800 && abs16(a.pitch_error) < 0x800) {
        if (self.cooldown != 0) {
            --self.cooldown;
            return;
        }
        self.cooldown = w16(frame);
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
        shot.timer = w16(frame);
        shot.damage_dealt = w.level < 2 ? 100 : 0x10;
        w.emit(event::kind::sound, 4);
        return;
    }
    self.cooldown = 0;
}

} // namespace starspeed::games::combat
