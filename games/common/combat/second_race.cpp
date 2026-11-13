#include "games/common/combat/second_race.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}
/// The original's absolute value: -0x8000 stays negative.
i16 abs16(i16 v) {
    return v < 0 ? w16(-v) : v;
}

/// A turret riding on the object `parent`, at `offset` from it, spinning about its pitch axis.
int add_turret(world& w, int parent, std::uint16_t model, std::int16_t radius,
               std::array<std::int16_t, 3> offset, std::uint16_t turn_rate, std::int16_t reach,
               std::int16_t spin) {
    const int n = w.allocate();
    auto& t = w.objects[static_cast<std::size_t>(n)];
    const auto& p = w.objects[static_cast<std::size_t>(parent)];
    t.model = model;
    t.set_state(0x307);
    t.hull = 1;
    t.radius = radius;
    t.part_offset = offset;
    t.x = t.previous_x = p.x;
    t.y = t.previous_y = p.y;
    t.z = t.previous_z = p.z;
    t.heading = p.heading, t.pitch = p.pitch, t.roll = p.roll;
    t.turn_rate = turn_rate;
    t.top_speed = reach;
    t.damage_dealt = spin;
    t.flag_36 = 1;
    return n;
}
} // namespace

int second_race::spawn_mothership(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& m = w.objects[static_cast<std::size_t>(n)];
    m.model = 0x102;
    m.set_state(0x306);
    m.hull = 750;
    m.radius = 0x300;
    m.x = m.previous_x = x;
    m.y = m.previous_y = y;
    m.z = m.previous_z = z;
    m.pitch = 0x1000;
    m.light = 7;
    m.weapons = 7;
    add_turret(w, n, 0x18B, 0x14, {0, 0, w16(-500)}, 0xB398, 100, w16(0xC000));
    add_turret(w, n, 0x18B, 0x14, {0, 0, 500}, 0xB398, 100, 0x4000);
    return n;
}

int second_race::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x101;
    s.set_state(0x304);
    s.turn_rate = 0xC00;
    s.speed = s.top_speed = 0x28;
    s.hull = 200;
    s.radius = 0xA8;
    s.target = 0;
    s.heading = 0x8000;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.light = 3;
    add_turret(w, n, 0x18A, 0x14, {0, 0xC, w16(-16)}, 0xF5CD, 0x1E, w16(0xC000));
    add_turret(w, n, 0x18A, 0x14, {0, 0x84, 0x18}, 0xF5CD, 0x1E, 0x4000);
    return n;
}

int second_race::spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& f = w.objects[static_cast<std::size_t>(n)];
    f.model = 0x100;
    f.set_state(0x303);
    f.speed = f.top_speed = 0x5A;
    f.turn_rate = 0x2000;
    f.hull = 0x32;
    f.radius = 0x34;
    f.target = 0;
    f.heading = 0x4000;
    f.want_yaw = 0x4000;
    f.x = f.previous_x = x;
    f.y = f.previous_y = y;
    f.z = f.previous_z = z;
    return n;
}

void second_race::spawn_encounter(world& w, int level, int) const {
    if (level < 2) {
        spawn_mothership(w, 0, 6000, 0);
        spawn_ship(w, w16(-6000), 0, 0);
        spawn_ship(w, 6000, 0, 0);
        spawn_fighter(w, 0, 6000, 1000);
        spawn_fighter(w, w16(-1000), 0x1870, 0);
        spawn_fighter(w, 1000, 0x1970, 0);
    } else {
        spawn_ship(w, 0, 6000, 0);
        spawn_fighter(w, 0, 6000, 500);
        spawn_fighter(w, w16(-500), 0x1870, 0);
        spawn_fighter(w, 500, 0x1970, 0);
    }
}

void second_race::think(world& w, int index, const senses& s) const {
    switch (w.objects[static_cast<std::size_t>(index)].category) {
    case 3:
        think_fighter(w, index);
        break;
    case 4:
        think_ship(w, index, s);
        break;
    case 6:
        think_mothership(w, index);
        break;
    case 7:
        think_turret(w, index);
        break;
    default:
        break;
    }
}

void second_race::think_mothership(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto first = w.objects[static_cast<std::size_t>(index + 1)].state();
    const auto second = w.objects[static_cast<std::size_t>(index + 2)].state();
    if (first != 0x307)
        self.light &= 0xFE;
    if (second != 0x307)
        self.light &= 0xF9;
    // While its second turret stands, the cannon cannot hurt it.
    self.weapons = second == 0x307 ? 1 : 0;
}

void second_race::think_ship(world& w, int index, const senses& s) const {
    auto& rng = *w.env().rng;
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 1 < world::capacity &&
        w.objects[static_cast<std::size_t>(index + 1)].state() != 0x307)
        self.light &= 0xFE;
    if (index + 2 < world::capacity &&
        w.objects[static_cast<std::size_t>(index + 2)].state() != 0x307)
        self.light &= 0xFD;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (s.may_dodge)
        self.want_pitch = (rng.next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
    if (!s.player_firing)
        self.want_pitch = a.pitch_error;
    if (self.hull < self.damage_taken && w.level > 1) {
        // Hurt past its hull: turn tail and run.
        self.want_yaw = w16(a.yaw_error + 0x8000);
        w.flee(index, a.gap);
    } else {
        self.want_yaw = a.yaw_error;
        if (a.gap < 2000 && abs16(a.yaw_error) < 0x4001 && abs16(a.pitch_error) < 0x4001) {
            // Close and facing it: swing to one side so as to circle.
            const int side = a.yaw_error < 0 ? -1 : 1;
            self.want_yaw = w16(side * -0x4000 + a.yaw_error);
        }
    }
    if (w.phase > 1) {
        auto& me = w.objects[static_cast<std::size_t>(index)];
        if (a.gap < 2000 && me.cooldown == 0) {
            me.cooldown = w16(frame * 10);
            const int n = w.allocate();
            auto& shot = w.objects[static_cast<std::size_t>(n)];
            const auto& ship = w.objects[static_cast<std::size_t>(index)];
            shot.set_state(static_cast<u16>(ship.owner << 8 | 2));
            shot.model = 0x103;
            shot.x = shot.previous_x = ship.x;
            shot.y = shot.previous_y = ship.y;
            shot.z = shot.previous_z = ship.z;
            shot.heading = ship.heading, shot.pitch = ship.pitch, shot.roll = ship.roll;
            shot.turn_rate = 0x7FFF; // it homes on the player
            shot.speed = 200;
            shot.timer = w16(frame << 4);
            shot.radius = 0x19;
            shot.damage_dealt = w16(rng.below(0x40) + 0x40);
            shot.kind = 1;
            shot.target = 0;
            w.emit(event::kind::sound, 0xD);
        }
        auto& after = w.objects[static_cast<std::size_t>(index)];
        if (after.cooldown != 0)
            --after.cooldown;
    }
}

void second_race::think_fighter(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto& player = w.objects[0];
    if (w.phase != 3) {
        self.speed = self.top_speed;
        const auto a = aim_at(self, player);
        if (self.mode == 0) {
            if (w.sight < w16(a.gap + 0x200) || abs16(a.yaw_error) > 0x2FFF ||
                abs16(a.pitch_error) > 0x2FFF) {
                self.want_pitch = a.pitch_error;
                self.want_yaw = a.yaw_error;
            } else {
                // Lined up and close: break away to one side before the next pass.
                self.want_pitch = w16((a.pitch_error < 0 ? -1 : 1) * -0x2000);
                self.want_yaw = w16((a.yaw_error < 0 ? -1 : 1) * -0x4000);
                self.mode = 1;
            }
        } else if (a.gap > 0x5DB) {
            self.mode = 0;
        }
        if (w.phase > 1) {
            if (a.gap < 600 && abs16(a.yaw_error) < 0x500 && abs16(a.pitch_error) < 0x500 &&
                self.cooldown == 0) {
                self.cooldown = w16((frame + 1) >> 1);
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
                shot.timer = w16((frame >> 1) + frame);
                shot.radius = 2;
                shot.damage_dealt = 10;
                shot.kind = 0;
            }
            auto& after = w.objects[static_cast<std::size_t>(index)];
            if (after.cooldown != 0)
                --after.cooldown;
        }
        return;
    }
    // The enemy is running: keep off the player and fall in behind the first ship, a little further
    // back for each place along the table.
    const auto a = aim_at(self, player);
    w.flee(index, a.gap);
    auto& me = w.objects[static_cast<std::size_t>(index)];
    const auto& leader = w.objects[2];
    if (leader.state() == 0x304) {
        const auto l = aim_at(me, leader);
        me.want_pitch = l.pitch_error;
        me.want_yaw = l.yaw_error;
        me.speed = l.gap < w16(index * 0x100 + 0x2DC) ? leader.speed : me.top_speed;
    } else {
        me.speed = me.top_speed;
    }
}

} // namespace starspeed::games::combat
