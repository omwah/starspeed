#include "games/common/combat/athdal.h"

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
/// How far each missile of a volley is turned up from the ship's pitch (the game's table).
constexpr std::array<std::uint16_t, 3> fan = {0, 0x3000, 0xD000};
} // namespace

int athdal::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x100;
    s.set_state(0x904);
    s.turn_rate = 0x1400;
    s.speed = s.top_speed = 0x50;
    s.hull = 300;
    s.radius = 0x104;
    s.target = 0;
    s.want_yaw = s.want_pitch = 0;
    s.heading = 0xE000;
    s.roll = 0;
    s.pitch = 0x2000;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

void athdal::spawn_encounter(world& w, int level, int) const {
    if (level < 2) {
        spawn_ship(w, w16(-1000), 4000, 1000);
        spawn_ship(w, 1000, 4000, w16(-1000));
    } else {
        spawn_ship(w, 0, 4000, 1000);
    }
}

void athdal::think(world& w, int index, const senses& s) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (s.may_dodge)
        self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
    if (!s.player_firing)
        self.want_pitch = a.pitch_error;
    const bool hs = w.env().hyperspeed;
    if (!hs && self.hull < self.damage_taken && w.level > 1) {
        self.want_yaw = w16(a.yaw_error + 0x8000);
        w.flee(index, a.gap);
    } else {
        self.want_yaw = a.yaw_error;
        // (Hyperspeed's ships never run, and turn aside from a little nearer.)
        if (a.gap < (hs ? 0x6A4 : 2000) && abs16(a.yaw_error) < 0x4001 && abs16(a.pitch_error) < 0x4001)
            self.want_yaw = w16((a.yaw_error < 0 ? -1 : 1) * -0x4000 + a.yaw_error);
    }
    if (w.phase <= 1)
        return;
    // Whom to fire at: the first thing of another side within 1600, else the player if close.
    int victim = -1;
    auto last_aim = a;   // (Hyperspeed's missile is turned by the last aim worked out: the last ship looked at)
    for (int j = 2; j < w.count; ++j) {
        const auto& other = w.objects[static_cast<std::size_t>(j)];
        if (other.state() != 0 && other.category > 1 && other.owner != self.owner) {
            last_aim = aim_at(self, other);
            if (last_aim.gap < 0x640) {
                victim = j;
                break;
            }
        }
    }
    if (victim < 0 && a.gap < 2000)
        victim = 0;
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (victim >= 0 && me.cooldown == 0) {
        me.cooldown = w16(frame << 4);
        const auto m =
            flight::matrix_from_angles(*w.env().math, me.heading, static_cast<u16>(0 - me.pitch),
                                       static_cast<u16>(0 - me.roll));
        for (int i = 0; i < (hs ? 1 : 3); ++i) {
            const int n = w.allocate();
            auto& missile = w.objects[static_cast<std::size_t>(n)];
            const auto& ship = w.objects[static_cast<std::size_t>(index)];
            missile.set_state(static_cast<u16>(ship.owner << 8 | 2));
            missile.model = hs ? 0x105 : 0x102;
            const auto at = rotate_offset(m, 0, w16(ship.radius + 100), 0);
            missile.x = missile.previous_x = w16(ship.x + at.x);
            missile.y = missile.previous_y = w16(ship.y + at.y);
            missile.z = missile.previous_z = w16(ship.z + at.z);
            // (Hyperspeed's missile leaves turned as far as the ship is out of line with its target.)
            missile.heading = hs ? static_cast<u16>(ship.heading + last_aim.yaw_error) : ship.heading;
            missile.pitch = hs ? static_cast<u16>(ship.pitch + last_aim.pitch_error) : static_cast<u16>(fan[static_cast<std::size_t>(i)] + ship.pitch);
            missile.roll = ship.roll;
            missile.kind = 1;
            missile.target = static_cast<std::int16_t>(victim);
            if (victim == 0) {
                missile.timer = w16(frame * (hs ? 15 : 14));
                missile.turn_rate = 0xA00;
                missile.speed = 0x78;
                missile.radius = 0x60;
                missile.damage_dealt = w16(w.env().rng->below(0x40) + 0xC0);
            } else {
                missile.timer = w16(frame << 3);
                missile.turn_rate = 0x4000;
                missile.speed = 0xB4;
                missile.radius = 0x30;
                missile.damage_dealt = w16(w.env().rng->below(0x40) + 0x40);
            }
            w.emit(event::kind::sound, 0xD);
        }
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

} // namespace starspeed::games::combat
