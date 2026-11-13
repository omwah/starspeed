#include "games/common/combat/didin.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
using M = flight::flight_math;
i16 w16(int v) {
    return static_cast<i16>(v);
}
i16 abs16(i16 v) {
    return v < 0 ? w16(-v) : v;
}
} // namespace

int didin::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0x405);
    s.model = 0x100;
    s.top_speed = 0x3C;
    s.turn_rate = 0x1000;
    s.radius = 300;
    s.hull = 300;
    s.target = 0;
    s.heading = s.want_yaw = y < 1 ? 0x8000 : 0;
    s.pitch = s.roll = 0;
    s.want_pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.light = 1;
    return n;
}

void didin::spawn_encounter(world& w, int level, int) const {
    if (level < 0)
        return;
    if (level < 2) {
        spawn_ship(w, w16(-6000), 6000, 500);
        spawn_ship(w, 6000, 6000, 500);
        spawn_ship(w, 0, w16(-6000), 500);
    } else if (level == 2) {
        spawn_ship(w, w16(-6000), 6000, 500);
        spawn_ship(w, 6000, 6000, 500);
        w.begin_demand();
    } else if (level == 3) {
        spawn_ship(w, w16(-500), 6000, 500);
        w.begin_demand();
    }
}

void didin::think(world& w, int index, const senses& s) const {
    if (w.phase != 2)
        return;
    if (index == 2)
        w.tick_demand();
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto& player = w.objects[0];
    const int frame = w.env().frame_ticks;
    const i16 across =
        static_cast<i16>(M::distance(w16(self.y - player.y), w16(self.z - player.z)));
    const i16 player_gap = w16(static_cast<i16>(M::distance(w16(self.x - player.x), across)) -
                               self.radius - player.radius);
    if (self.mode < 2 && (w.beat & 3) == 0)
        w.retarget_nearest(index, player_gap);
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.mode == 0 && s.may_dodge && player_gap < 2000) {
        self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
        self.want_yaw = 0;
        self.speed = self.top_speed;
        self.mode = 3;
        return;
    }
    if (self.mode == 3) {
        if (!s.player_firing)
            self.mode = 0;
        return;
    }
    self.want_pitch = a.pitch_error;
    self.want_yaw = a.yaw_error;
    if (a.gap >= 0x5DC) {
        self.speed = self.top_speed;
        self.light = 1;
        return;
    }
    self.mode = 1;
    self.speed = 0;
    if (!(abs16(a.yaw_error) < 0xAAB && abs16(a.pitch_error) < 0xAAB))
        return;
    // Lined up and close: the beam is on.
    self.mode = 2;
    if (self.cooldown == 0) {
        self.cooldown = w16(frame >> 1);
        self.light = 2;
    } else if (self.cooldown == 1) {
        self.light = 4;
    } else {
        --self.cooldown;
    }
    const int target = std::max<int>(self.target, 0);
    w.beams.emplace_back(index, target);
    auto& hit = w.objects[static_cast<std::size_t>(target)];
    hit.speed = 0;
    hit.damage_dealt = 0;
    if (target == 0) {
        if (self.timer != 0) {
            --self.timer;
            return;
        }
        self.timer = w16(frame << 2);
        w.emit(event::kind::systems_hit, 1);
        return;
    }
    if (a.gap < 0x32) {
        // Close enough to the target to take it apart.
        w.remove(target);
        auto& me = w.objects[static_cast<std::size_t>(index)];
        me.mode = 0;
        me.cooldown = 0;
        me.timer = 0;
        const auto& p = w.objects[0];
        const i16 up = static_cast<i16>(M::distance(w16(me.y - p.y), w16(me.z - p.z)));
        const i16 gap =
            w16(static_cast<i16>(M::distance(w16(me.x - p.x), up)) - me.radius - p.radius);
        w.retarget_nearest(index, gap);
        return;
    }
    // Otherwise the target is dragged a little toward the ship.
    auto& victim = w.objects[static_cast<std::size_t>(target)];
    const auto& source = w.objects[static_cast<std::size_t>(index)];
    const auto b = aim_at(victim, source);
    const i16 raw = w16(w.env().move_ticks * 0x32);
    const i16 sign = static_cast<i16>(raw >> 15);
    const i16 jitter = w16((static_cast<u16>(w16((raw ^ sign) - sign)) >> 5 ^ sign) - sign);
    victim.step = static_cast<u16>(jitter);
    const auto& math = *w.env().math;
    const i16 level = M::mul(jitter, math.cos(static_cast<u16>(victim.pitch + b.pitch_error)));
    victim.previous_x = victim.x, victim.previous_y = victim.y, victim.previous_z = victim.z;
    victim.x =
        w16(victim.x + M::mul(level, math.sin(static_cast<u16>(victim.heading + b.yaw_error))));
    victim.y =
        w16(victim.y + M::mul(level, math.cos(static_cast<u16>(victim.heading + b.yaw_error))));
    victim.z =
        w16(victim.z + M::mul(jitter, math.sin(static_cast<u16>(victim.pitch + b.pitch_error))));
}

} // namespace starspeed::games::combat
