#include "games/originals/combat/blephar.h"

#include "games/common/combat/species_kit.h"

namespace starspeed::games::combat {

int blephar::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z, int kind) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    apply(s, stats_);
    s.model = static_cast<std::uint16_t>(0x100 | kind);
    s.target = 0;
    s.heading = 0x4000;
    s.pitch = s.roll = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.timer = 0x100;
    s.flag_36 = 2;
    s.cooldown = 0xC;
    auto& part = w.objects[static_cast<std::size_t>(w.allocate())];
    const auto& at = w.objects[0]; // (it takes its first place from the player's record, and
                                   // follows its ship from the first frame)
    part.model = 0x183;
    part.set_state(0x1307);
    part.hull = 1;
    part.radius = 0x9C;
    part.part_offset = {0, w16(-168), 0x9C};
    part.x = part.previous_x = at.x;
    part.y = part.previous_y = at.y;
    part.z = part.previous_z = at.z;
    part.heading = at.heading, part.pitch = at.pitch, part.roll = at.roll;
    part.damage_dealt = 0;
    part.flag_36 = 3;
    return n;
}

void blephar::spawn_encounter(world& w, int level, int) const {
    w.fade_stretch = 32; // (a stretch for each of the two kinds of ship)
    if (level == 0 || level == 1) {
        spawn_ship(w, w16(-500), 0x1870, 400, 0);
        spawn_ship(w, 0x1394, 2000, 1000, 1);
    } else if (level == 2) {
        spawn_ship(w, w16(-4000), 1000, 0, 0);
        spawn_ship(w, 1000, 0x1394, 1000, 1);
    } else if (level == 3) {
        spawn_ship(w, w16(-1000), 0x1394, w16(-1000), 0);
    }
}

void blephar::think(world& w, int index, const senses&) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (self.category != 3 || w.phase <= 1)
        return;
    const int frame = w.env().frame_ticks;
    const int move = w.env().move_ticks;
    self.speed = self.top_speed;
    const auto a = aim_at(self, w.objects[0]);
    if (self.mode == 0) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
    } else if (a.gap > 0x95F) {
        self.mode = 0;
    }
    const bool fitted = index + 1 < world::capacity &&
                        w.objects[static_cast<std::size_t>(index + 1)].state() == 0x1307;
    if (!fitted && self.light != 2 && self.flag_36 < 4) {
        self.flag_36 = 4;
        self.cooldown = w16(move << 1);
        self.light = 2;
    }
    switch (self.flag_36) {
    case 0:
        if (a.gap < 0x6D6 && abs16(a.yaw_error) < 0x500 && abs16(a.pitch_error) < 0x500) {
            self.flag_36 = 1;
            self.cooldown = w16(move << 1);
            self.timer = 0;
        }
        break;
    case 1: {
        self.timer = w16(self.timer + self.cooldown);
        if (self.timer <= 0xFF)
            break;
        if (fitted)
            self.light = 1;
        const int n = w.allocate();
        auto& shot = w.objects[static_cast<std::size_t>(n)];
        auto& ship = w.objects[static_cast<std::size_t>(index)];
        shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 2));
        shot.model = 0x102;
        shot.x = shot.previous_x = ship.x;
        shot.y = shot.previous_y = ship.y;
        shot.z = shot.previous_z = ship.z;
        shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
        shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
        shot.roll = ship.roll;
        shot.speed = 300;
        shot.timer = w16(frame << 2);
        shot.radius = 0x14;
        shot.damage_dealt = 0xC0;
        shot.kind = 0;
        w.emit(event::kind::sound, 0xD);
        ship.flag_36 = 2;
        ship.timer = 0x100;
        ship.want_pitch = a.pitch_error < 0 ? w16(0x2000) : w16(-0x2000);
        ship.want_yaw = a.yaw_error < 0 ? w16(0x4000) : w16(-0x4000);
        ship.mode = 1;
        break;
    }
    case 2:
        self.timer = w16(self.timer - self.cooldown);
        if (self.timer < 0) {
            self.timer = 0;
            self.cooldown = w16(frame << 1);
            self.flag_36 = 3;
            self.light &= 0xFE;
        }
        break;
    case 3:
        self.cooldown = w16(self.cooldown - 1);
        if (self.cooldown == 0)
            self.flag_36 = 0;
        break;
    case 4:
        self.timer = w16(self.timer + self.cooldown);
        if (self.timer > 0xFF) {
            self.flag_36 = 0;
            self.timer = 0x100;
        }
        w.fade(self.model & 1, self.timer);
        break;
    default:
        break;
    }
    if (fitted)
        w.fade(self.model & 1, self.timer);
}

} // namespace starspeed::games::combat
