#include "games/common/combat/balath.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}
} // namespace

int balath::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                       std::uint16_t heading) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0xB05);
    s.model = 0x100;
    s.top_speed = 0x96;
    s.turn_rate = 0x1400;
    s.radius = 100;
    s.hull = 100;
    s.target = 0;
    s.heading = heading;
    s.roll = s.pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

void balath::spawn_encounter(world& w, int level, int) const {
    if (level < 0)
        return;
    if (level < 2) {
        spawn_ship(w, w16(-2000), 6000, 0, 0x3000);
        spawn_ship(w, 2000, 6000, 0, 0xD000);
        spawn_ship(w, 0, 6000, w16(-2400), 0x8000);
    } else if (level <= 3) {
        spawn_ship(w, w16(-750), 6000, 2000, 0xC000);
    }
}

void balath::think(world& w, int index, const senses&) const {
    if (w.phase != 2)
        return;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    self.speed = self.top_speed;
    const auto& player = w.objects[0];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    self.want_pitch = a.pitch_error;
    self.want_yaw = a.yaw_error;
    if (a.gap >= 0x32 || !paths_cross(self, player))
        return;
    const auto boxes = w.env().boxes->boxes_for(player.model, w.env().race);
    if (!touches(*w.env().math, *w.env().trig, self, player, boxes, w.env().hyperspeed))
        return;
    // Rammed: the player is shaken, something in its cockpit is damaged, and the ship is gone.
    w.emit(event::kind::sound, 10);
    w.emit(event::kind::rammed);
    w.remove(index);
}

} // namespace starspeed::games::combat
