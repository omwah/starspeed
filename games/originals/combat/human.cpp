#include "games/originals/combat/human.h"

#include "games/common/combat/species_kit.h"

namespace starspeed::games::combat {

void human::spawn_encounter(world& w, int, int) const {
    const int home = w.allocate();
    {
        auto& s = w.objects[static_cast<std::size_t>(home)];
        apply(s, station_stats);
        s.x = s.previous_x = 0;
        s.y = s.previous_y = 4000;
        s.z = s.previous_z = 600;
        s.pitch = 0xF800;
    }
    auto& s = w.objects[static_cast<std::size_t>(w.allocate())];
    apply(s, stats_);
    s.target = static_cast<std::int16_t>(home);
    s.heading = 0x4000;
    s.pitch = s.roll = 0;
    s.x = s.previous_x = 0;
    s.y = s.previous_y = 6000;
    s.z = s.previous_z = 600;
}

void human::think(world& w, int index, const senses&) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (self.category != 3)
        return;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    self.want_pitch = a.pitch_error;
    self.want_yaw = a.yaw_error;
    if (a.gap < 1000 && abs16(a.yaw_error) < 0x4001 && abs16(a.pitch_error) < 0x4001)
        self.want_yaw = w16(a.yaw_error - (a.yaw_error < 0 ? -0x4000 : 0x4000));
}

} // namespace starspeed::games::combat
