#include "games/originals/combat/rill.h"

#include "games/common/combat/species_kit.h"

namespace starspeed::games::combat {

int rill::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    apply(s, stats_);
    s.target = 0;
    s.want_yaw = s.want_pitch = 0;
    s.heading = 0x8000;
    s.pitch = s.roll = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

void rill::spawn_encounter(world& w, int level, int) const {
    spawn_ship(w, 2000, 2000, 0);
    spawn_ship(w, 0, w16(-4000), 1000);
    if (level < 3) {
        spawn_ship(w, w16(-3000), 3000, 500);
        if (level < 2) {
            spawn_ship(w, 0, w16(-1000), 5000);
            spawn_ship(w, 0, 1000, w16(-6000));
        }
    }
}

void rill::think(world& w, int index, const senses& s) const {
    if (w.phase <= 1)
        return;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    self.speed = self.top_speed;
    const auto& target = w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))];
    const auto a = aim_at(self, target);
    if (s.may_dodge)
        self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
    if (!s.player_firing)
        self.want_pitch = a.pitch_error;
    if (self.mode != 0) {
        if (a.gap > 0x5DB)
            self.mode = 0;
        return;
    }
    if (w16(a.gap + 0x200) > w.sight) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        return;
    }
    // All but touching: it rams, and breaks away.
    self.want_pitch = a.pitch_error < 0 ? w16(0x2000) : w16(-0x2000);
    self.want_yaw = a.yaw_error < 0 ? w16(0x4000) : w16(-0x4000);
    self.mode = 1;
    const auto from = w16(flight::flight_math::heading_to(w16(self.previous_x - target.x),
                                                          w16(self.previous_y - target.y)) -
                          static_cast<std::int16_t>(target.heading));
    w.hit_player(w16(w.env().rng->below(0x80) + 0x80), from, event::blow::ram);
}

} // namespace starspeed::games::combat
