#include "games/common/combat/stentor.h"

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

int stentor::spawn_leader(world& w, int k) const {
    const int n = w.allocate();
    w.chain[static_cast<std::size_t>(k * 5)] = static_cast<std::uint8_t>(n);
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0x703);
    s.model = 0x100;
    s.cooldown = w16(w.env().frame_ticks * 10);
    s.turn_rate = 0x3000;
    s.top_speed = 0x82;
    s.radius = 0x1E;
    s.hull = 0x1E;
    s.target = 0;
    s.heading = s.want_yaw = 0x4000;
    s.roll = s.pitch = 0;
    s.want_pitch = 0;
    s.x = s.previous_x = k == 0 ? 500 : w16(-500);
    s.y = s.previous_y = 6000;
    s.z = s.previous_z = 500;
    return n;
}

int stentor::spawn_follower(world& w, int k, int slot, int leader) const {
    const int n = w.allocate();
    w.chain[static_cast<std::size_t>(slot + k * 5)] = static_cast<std::uint8_t>(n);
    auto& f = w.objects[static_cast<std::size_t>(n)];
    const auto& l = w.objects[static_cast<std::size_t>(leader)];
    f.set_state(0x703);
    f.model = static_cast<u16>(0x100 | slot);
    f.speed = f.top_speed = 0x82;
    f.turn_rate = 0x3000;
    f.radius = 0x23;
    f.hull = 0x23;
    f.target = 0;
    f.heading = f.want_yaw = l.heading;
    f.pitch = f.want_pitch = l.pitch;
    f.x = f.previous_x = w16((k == 0 ? 500 : -500) * slot + l.x);
    f.y = f.previous_y = l.y;
    f.z = f.previous_z = l.z;
    return n;
}

void stentor::spawn_encounter(world& w, int level, int) const {
    w.chain.fill(0);
    w.chain_guard = 0;
    spawn_leader(w, 0);
    if (level < 2)
        spawn_leader(w, 1);
    else
        w.begin_demand();
}

void stentor::before_remove(world& w, int index) const {
    if ((w.objects[static_cast<std::size_t>(index)].state() & 0x7FFF) != 0x703)
        return;
    for (int k = 0; k < 2; ++k) {
        for (int slot = 0; slot < 5; ++slot) {
            auto& entry = w.chain[static_cast<std::size_t>(slot + k * 5)];
            if (entry != index)
                continue;
            entry = 0;
            auto& leader = w.objects[w.chain[static_cast<std::size_t>(k * 5)]];
            if (slot < leader.flag_36)
                leader.flag_36 = static_cast<std::uint8_t>(slot);
            if (w.chain_guard != 0)
                return;
            ++w.chain_guard;
            // Everything behind it in the chain goes with it.
            for (int behind = slot + 1; behind < 5; ++behind) {
                const auto next = w.chain[static_cast<std::size_t>(behind + k * 5)];
                if (next != 0)
                    w.remove(next);
            }
            --w.chain_guard;
            return;
        }
    }
}

void stentor::think(world& w, int index, const senses&) const {
    if (w.objects[static_cast<std::size_t>(index)].category != 3 || w.phase != 2)
        return;
    const int frame = w.env().frame_ticks;
    if (index == 2)
        w.tick_demand();
    {
        auto& self = w.objects[static_cast<std::size_t>(index)];
        for (int k = 0; k < 2; ++k) {
            if (w.chain[static_cast<std::size_t>(k * 5)] != index)
                continue;
            if (self.flag_36 != 0) {
                // Waiting to let the next follower out.
                if (--self.cooldown != 0)
                    return;
                self.speed = self.top_speed;
                spawn_follower(w, k, self.flag_36, index);
                self.flag_36 = 0;
            }
            if (self.flag_36 == 0) {
                for (int slot = 1; slot < 5; ++slot) {
                    if (w.chain[static_cast<std::size_t>(slot + k * 5)] == 0) {
                        self.flag_36 = static_cast<std::uint8_t>(slot);
                        self.speed = 0;
                        self.cooldown = w16(frame * 10);
                        return;
                    }
                }
            }
        }
    }
    auto& self = w.objects[static_cast<std::size_t>(index)];
    self.speed = self.top_speed;
    const auto a = aim_at(self, w.objects[0]);
    if (self.mode == 0) {
        if (w.sight < w16(a.gap + 0x200) || abs16(a.yaw_error) > 0x2FFF ||
            abs16(a.pitch_error) > 0x2FFF) {
            self.want_pitch = a.pitch_error;
            self.want_yaw = a.yaw_error;
        } else {
            self.want_pitch = w16((a.pitch_error < 0 ? -1 : 1) * -0x2000);
            self.want_yaw = w16((a.yaw_error < 0 ? -1 : 1) * -0x4000);
            self.mode = 1;
        }
    } else if (a.gap > 0x5DB) {
        self.mode = 0;
    }
    if (self.cooldown != 0) {
        --self.cooldown;
        return;
    }
    // Shoot the first thing of another side that is close and not far off to either side.
    for (int j = 0; j < w.count; ++j) {
        const auto& other = w.objects[static_cast<std::size_t>(j)];
        if (other.state() == 0 || other.category < 2 || other.owner == self.owner)
            continue;
        const auto b = aim_at(self, other);
        if (b.gap > 299 || abs16(b.yaw_error) > 0x3FFF)
            continue;
        self.cooldown = w16((frame + 1) >> 1);
        const int n = w.allocate();
        auto& shot = w.objects[static_cast<std::size_t>(n)];
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        shot.set_state(static_cast<u16>(ship.owner << 8 | 1));
        shot.model = 0x11;
        shot.x = shot.previous_x = ship.x;
        shot.y = shot.previous_y = ship.y;
        shot.z = shot.previous_z = ship.z;
        shot.heading = static_cast<u16>(ship.heading + b.yaw_error);
        shot.pitch = static_cast<u16>(ship.pitch + b.pitch_error);
        shot.roll = static_cast<u16>(w16(-0x8000 - static_cast<i16>(ship.roll)));
        shot.speed = 800;
        shot.timer = w16((frame + 1) >> 1);
        shot.radius = 4;
        shot.damage_dealt = 0x20;
        shot.kind = 0;
        w.emit(event::kind::sound, 4);
        return;
    }
}

} // namespace starspeed::games::combat
