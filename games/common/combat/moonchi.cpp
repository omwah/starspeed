#include "games/common/combat/moonchi.h"
#include "games/common/combat/race_kit.h"

namespace starspeed::games::combat {

moonchi::moonchi(core::byte_view counts, const ship_stats& stats) : stats_(stats) {
    for (std::size_t i = 0; i < counts_.size() && 2 * i + 1 < counts.size(); ++i)
        counts_[i] = static_cast<std::int16_t>(static_cast<std::uint16_t>(counts[2 * i]) |
                                               static_cast<std::uint16_t>(counts[2 * i + 1]) << 8);
}

void moonchi::spawn_encounter(world& w, int level, int) const {
    if (level < 0 || level > 3)
        return;
    for (int i = 0; i < counts_[static_cast<std::size_t>(level)]; ++i) {
        const int n = w.allocate();
        auto& s = w.objects[static_cast<std::size_t>(n)];
        apply(s, stats_);
        if (i == 0)
            s.category = 5;
        s.target = w16(n - 1);
        s.x = s.previous_x = 0x5DC;
        s.y = s.previous_y = w16((i + 10) * 300);
        s.z = s.previous_z = 500;
    }
}

void moonchi::fire(world& w, int index, const aim& a) const {
    if (w.phase != 2)
        return;
    const int n = w.allocate();
    auto& shot = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 1));
    shot.model = 0x101;
    shot.x = shot.previous_x = ship.x;
    shot.y = shot.previous_y = ship.y;
    shot.z = shot.previous_z = ship.z;
    shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
    shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
    shot.roll = ship.roll;
    shot.speed = 100;
    shot.timer = w16(w.env().frame_ticks << 2);
    shot.radius = 0x12;
    shot.damage_dealt = w16(w.env().rng->below(0x30) + 0x40);
    shot.kind = 0;
    if (w.viewpoint == 0)
        w.emit(event::kind::sound, 4);
}

void moonchi::lead(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const int frame = w.env().frame_ticks;
    const auto a = aim_at(self, w.objects[0]);
    self.want_pitch = a.pitch_error;
    if (self.mode == 0 && a.gap < 0x191) {
        self.want_yaw = a.yaw_error < 0 ? w16(0x4000) : w16(-0x4000);
        self.mode = 2;
        self.cooldown = w16(frame << 2);
        fire(w, index, a);
    } else {
        auto& me = w.objects[static_cast<std::size_t>(index)];
        me.want_pitch = w16(me.want_pitch + (me.flag_36 == 0 ? 0xD000 : 0x3000));
        if (me.mode == 2) {
            if (a.gap > 0x5DB)
                me.mode = 0;
        } else {
            me.want_yaw = a.yaw_error;
        }
        if (me.cooldown == 0) {
            me.cooldown = w16(frame << 2);
            me.flag_36 ^= 1;
        }
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown > 0)
        --me.cooldown;
}

void moonchi::think(world& w, int index, const senses&) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (self.category == 5) {
        lead(w, index);
        return;
    }
    if (self.category != 3)
        return;
    const auto& ahead = w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))];
    if (ahead.owner != race) {
        // The ship ahead is gone: this one leads.
        self.category = 5;
        self.mode = 0;
        lead(w, index);
        return;
    }
    const auto follow = aim_at(self, ahead);
    self.want_pitch = follow.pitch_error;
    self.want_yaw = follow.yaw_error;
    const auto a = aim_at(self, w.objects[0]);
    if (a.gap > 1000)
        self.mode = 0;
    if (self.mode == 0 && a.gap < 0x1F5 && abs16(a.yaw_error) > 0x2000) {
        fire(w, index, a);
        w.objects[static_cast<std::size_t>(index)].mode = 1;
    }
}

} // namespace starspeed::games::combat
