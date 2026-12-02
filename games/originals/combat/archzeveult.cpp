#include "games/originals/combat/archzeveult.h"

#include "games/common/combat/species_kit.h"

namespace starspeed::games::combat {

void archzeveult::spawn_encounter(world& w, int, int) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    apply(s, stats_[craft_ship]);
    s.target = 0;
    s.heading = s.pitch = s.roll = 0;
    s.x = s.previous_x = 0;
    s.y = s.previous_y = 4000;
    s.z = s.previous_z = 1000;
}

void archzeveult::think(world& w, int index, const senses&) const {
    if (w.phase != 2)
        return;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    self.weapons = w.fifth_group_third != 2;
    const int target = std::max<int>(self.target, 0);
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(target)]);
    if (self.timer != self.damage_taken) {
        const int n = w.allocate();
        auto& shot = w.objects[static_cast<std::size_t>(n)];
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 1));
        shot.model = 0x108;
        const auto heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
        const auto pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
        const auto nose = rotate_offset(
            flight::matrix_from_angles(*w.env().math, heading, static_cast<std::uint16_t>(-pitch),
                                       static_cast<std::uint16_t>(-ship.roll)),
            0, w16(ship.radius + 100), 0);
        shot.x = shot.previous_x = w16(ship.x + nose.x);
        shot.y = shot.previous_y = w16(ship.y + nose.y);
        shot.z = shot.previous_z = w16(ship.z + nose.z);
        shot.heading = heading;
        shot.pitch = pitch;
        shot.roll = ship.roll;
        shot.speed = 200;
        shot.timer = w16(w.env().frame_ticks * 30);
        shot.radius = 0x30;
        shot.damage_dealt = w16(ship.damage_taken - ship.timer);
        shot.turn_rate = 0x7FFF;
        shot.target = static_cast<std::int16_t>(target);
        shot.kind = 1;
        w.emit(event::kind::sound, 0xD);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    me.timer = me.damage_taken;
}

} // namespace starspeed::games::combat
