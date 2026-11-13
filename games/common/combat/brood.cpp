#include "games/common/combat/brood.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}
using M = flight::flight_math;

// Where each table sits in the data segment (the stretch passed in starts at 0x0).
constexpr u16 base = 0x0;
constexpr u16 top_speed_table = 0x12, turn_table = 0x1A, hull_table = 0x22,
              model_table = 0x2A, part_speed_table = 0x32, part_radius_table = 0x3A,
              part_top_speed_table = 0x42, shot_count_table = 0xB0;
constexpr u16 turret_spin_table = 0x4C, turret_axis_table = 0x58, turret_x_table = 0x64,
              turret_y_table = 0x70, turret_z_table = 0x7C;
constexpr u16 x_offsets_small = 0x88, z_offsets_small = 0x90, x_offsets_heavy = 0x98,
              z_offsets_heavy = 0xA4;
} // namespace

brood::brood(core::byte_view stats) : data_(stats.begin(), stats.end()) {}

std::int16_t brood::table(std::uint16_t address, int i) const {
    const std::size_t at =
        static_cast<std::size_t>(address - base) + 2 * static_cast<std::size_t>(i);
    if (at + 1 >= data_.size())
        return 0;
    return static_cast<i16>(data_[at] | data_[at + 1] << 8);
}

void spawn_player(world& w) {
    w.objects = {};
    w.count = 0;
    int n = w.allocate();
    auto& p = w.objects[static_cast<std::size_t>(n)];
    p.model = 1;
    p.set_state(0x105);
    p.radius = 0x200;
    p.hull = 0x200;
    p.turn_rate = 0x800;
    p.top_speed = 0x28;
    n = w.allocate();
    auto& cockpit = w.objects[static_cast<std::size_t>(n)];
    cockpit.turn_rate = 0x4000;
    cockpit.model = 0x80;
    cockpit.set_state(0x107);
}

int brood::spawn(world& w, int kind, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    if (n < 0)
        return -1;
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = static_cast<u16>(table(model_table, kind) | 0x100);
    s.set_state(0x205);
    s.kind = static_cast<std::uint8_t>(kind);
    s.turn_rate = static_cast<u16>(table(turn_table, kind));
    s.top_speed = table(top_speed_table, kind);
    s.hull = s.radius = table(hull_table, kind);
    s.light = 3;
    s.target = 0;
    // The first ship picks a heading at random; the rest face the way it does.
    s.heading = n == 2 ? static_cast<u16>(w.env().rng->next15() << 1) : w.objects[2].heading;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;

    const int p = w.allocate();
    if (p < 0)
        return n;
    auto& part = w.objects[static_cast<std::size_t>(p)];
    const auto& ship = w.objects[static_cast<std::size_t>(n)];
    part.model = 0x187;
    part.set_state(0x207);
    part.hull = 1;
    part.radius = table(part_radius_table, kind);
    part.part_offset = {0, table(part_speed_table, kind), 0};
    part.x = part.previous_x = ship.x;
    part.y = part.previous_y = ship.y;
    part.z = part.previous_z = ship.z;
    part.heading = ship.heading, part.pitch = ship.pitch, part.roll = ship.roll;
    part.turn_rate = 0;
    part.top_speed = table(part_top_speed_table, kind);
    part.damage_dealt = 0;
    part.flag_36 = 3;
    return n;
}

int brood::spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    if (n < 0)
        return -1;
    auto& c = w.objects[static_cast<std::size_t>(n)];
    c.model = 0x103;
    c.set_state(0x206);
    c.hull = 1000;
    c.radius = 0x480;
    c.x = c.previous_x = x;
    c.y = c.previous_y = y;
    c.z = c.previous_z = z;
    c.target = 0;
    c.turn_rate = 0x400;
    c.light = 0x3F;
    for (int i = 0; i < 6; ++i) {
        const int p = w.allocate();
        if (p < 0)
            break;
        auto& t = w.objects[static_cast<std::size_t>(p)];
        const auto& carrier = w.objects[static_cast<std::size_t>(n)];
        t.model = 0x187;
        t.set_state(0x207);
        t.hull = 1;
        t.radius = 0x18;
        t.x = t.previous_x = carrier.x;
        t.y = t.previous_y = carrier.y;
        t.z = t.previous_z = carrier.z;
        t.heading = carrier.heading, t.pitch = carrier.pitch, t.roll = carrier.roll;
        t.turn_rate = 0;
        t.top_speed = 0x46;
        t.damage_dealt = table(turret_spin_table, i);
        t.flag_36 = static_cast<std::uint8_t>(table(turret_axis_table, i));
        t.part_offset = {table(turret_x_table, i), table(turret_y_table, i),
                         table(turret_z_table, i)};
    }
    return n;
}

void brood::spawn_encounter(world& w, int level, int stage) const {
    auto& rng = *w.env().rng;
    if (level == 0) {
        spawn_carrier(w, 0, 6000, 0);
        spawn(w, 3, 2000, stage < 2 ? -4000 : -2000, 0);
    } else if (level == 1) {
        spawn_carrier(w, 0, 6000, 0);
        spawn(w, 2, 2000, -4000, 0);
    } else if (level == 2) {
        spawn(w, rng.next15() < 3 ? 2 : 1, 0, 6000, 0);
        spawn(w, 0, 1500, 6000, 0);
    } else if (level == 3) {
        const auto r = static_cast<std::uint8_t>(rng.next15());
        spawn(w, ((r & 7) < 2) + 1, 0, 6000, 0);
    }
}

void brood::think(world& w, int index, const senses& s) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (self.category == 7) {
        think_turret(w, index);
        return;
    }
    if (self.category == 6) {
        think_carrier(w, index);
        return;
    }
    if (self.category != 5)
        return;
    const auto& frame = w.env().frame_ticks;
    // A part that has gone leaves the ship's light flag cleared.
    if (w.objects[static_cast<std::size_t>(index + 1)].state() != 0x207)
        self.light &= 0xFE;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.mode == 0) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
    } else if (self.mode == 2 && !s.player_firing) {
        self.mode = 0;
    }
    auto abs16 = [](i16 v) { return v < 0 ? -v : v; };
    if (a.gap < 2000 && abs16(a.yaw_error) < 0xAAA && abs16(a.pitch_error) < 0xAAA) {
        // Lined up and close: stop and shoot.
        self.speed = 0;
        self.light = static_cast<std::uint8_t>((self.light & 0xF9) | 4);
        if (self.cooldown == 0) {
            self.cooldown = w16(frame * 10);
            const int kind = self.kind;
            const auto m = flight::matrix_from_angles(*w.env().math, self.heading,
                                                      static_cast<u16>(0 - self.pitch),
                                                      static_cast<u16>(0 - self.roll));
            const int guns = table(shot_count_table, kind);
            for (int g = 0; g < guns; ++g) {
                const int n = w.allocate();
                if (n < 0)
                    break;
                auto& shot = w.objects[static_cast<std::size_t>(n)];
                const auto& ship = w.objects[static_cast<std::size_t>(index)];
                shot.set_state(static_cast<u16>(ship.owner << 8 | 2));
                shot.model = static_cast<u16>(((kind > 0) + 4) | 0x100);
                i16 ox, oz;
                if (kind == 3)
                    ox = table(x_offsets_heavy, g), oz = table(z_offsets_heavy, g);
                else if (kind == 0)
                    ox = 0, oz = 0;
                else
                    ox = table(x_offsets_small, g), oz = table(z_offsets_small, g);
                const auto at = rotate_offset(m, ox, w16(ship.radius + 100), oz);
                shot.x = shot.previous_x = w16(ship.x + at.x);
                shot.y = shot.previous_y = w16(ship.y + at.y);
                shot.z = shot.previous_z = w16(ship.z + at.z);
                shot.heading = static_cast<u16>(ship.heading + a.yaw_error);
                shot.pitch = static_cast<u16>(ship.pitch + a.pitch_error);
                shot.roll = ship.roll;
                shot.speed = 200;
                shot.timer = w16(frame * 7);
                shot.radius = 0x40;
                const auto roll = w.env().rng->below(0x80);
                shot.damage_dealt = w16((kind > 0 ? roll : 0) + 0x40);
            }
            w.emit(event::kind::sound, 0xd);
        }
    } else {
        // Out of range or not lined up: close in at full speed, now and then swerving.
        self.speed = self.top_speed;
        self.light = static_cast<std::uint8_t>((self.light & 0xF9) | 2);
        if (s.may_dodge && a.gap < 2000) {
            const auto r = w.env().rng->next15();
            self.want_pitch = (r & 1) == 0 ? w16(0xD000) : w16(0x3000);
            self.want_yaw = 0;
            self.mode = 2;
        }
    }
    if (self.cooldown != 0)
        --self.cooldown;
}

void brood::think_turret(world& w, int index) const {
    auto& rng = *w.env().rng;
    const auto& math = *w.env().math;
    auto in_reach = [&](const object& part, const object& other) {
        return in_line_of_fire(math, part, other, w16(part.top_speed << 4),
                               static_cast<i16>(part.turn_rate));
    };
    auto& part = w.objects[static_cast<std::size_t>(index)];
    bool engage = false;
    int missile = -1;
    if (part.target < 0 && (w.beat & 3) == 0) {
        for (int i = 0; i < w.count; ++i) {
            const auto& o = w.objects[static_cast<std::size_t>(i)];
            if (o.state() != 0 && o.category > 1 && o.category < 4 && o.owner == 1 &&
                in_reach(part, o)) {
                part.target = static_cast<i16>(i);
                missile = i;
                engage = true;
                break;
            }
        }
    }
    if (!engage && part.target >= 0 && w.beat != 0xFFFF &&
        (static_cast<std::uint8_t>(rng.next15()) & 1) == (w.beat & 1)) {
        missile = part.target;
        if (!in_reach(part, w.objects[static_cast<std::size_t>(missile)])) {
            part.target = -1;
            return;
        }
        engage = true;
    }
    if (!engage)
        return;
    // One time in four a hit lands; two hundred percent of the hull in damage destroys it.
    if ((rng.next15() & 3) == 0) {
        auto& m = w.objects[static_cast<std::size_t>(missile)];
        m.damage_taken = w16(m.damage_taken + 0x19);
        const i16 limit = w16(m.hull * 2);
        if (w16(limit - m.damage_taken) == 0 || limit < m.damage_taken) {
            m.owner |= 0x80;
            const auto half = w16(w.env().frame_ticks >> 1);
            m.timer = half;
            m.flash = static_cast<std::uint8_t>(half);
            w.objects[static_cast<std::size_t>(index)].target = -1;
        }
    }
}

void brood::think_carrier(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    for (int i = 0; i < 6; ++i)
        if (index + 1 + i >= world::capacity ||
            w.objects[static_cast<std::size_t>(index + 1 + i)].state() != 0x207)
            self.light &= static_cast<std::uint8_t>(~(1 << i));
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    self.want_pitch = a.pitch_error;
    self.want_yaw = a.yaw_error;
    const int frame = w.env().frame_ticks;
    if (a.gap < 2000 && self.cooldown == 0) {
        self.cooldown = w16(frame * 10);
        const auto m = flight::matrix_from_angles(*w.env().math, self.heading,
                                                  static_cast<u16>(0 - self.pitch),
                                                  static_cast<u16>(0 - self.roll));
        for (int g = 0; g < 4; ++g) {
            const int n = w.allocate();
            if (n < 0)
                break;
            auto& shot = w.objects[static_cast<std::size_t>(n)];
            const auto& ship = w.objects[static_cast<std::size_t>(index)];
            shot.set_state(static_cast<u16>(ship.owner << 8 | 2));
            shot.model = 0x105;
            const auto at = rotate_offset(m, table(x_offsets_small, g), w16(ship.radius + 100),
                                          table(z_offsets_small, g));
            shot.x = shot.previous_x = w16(ship.x + at.x);
            shot.y = shot.previous_y = w16(ship.y + at.y);
            shot.z = shot.previous_z = w16(ship.z + at.z);
            shot.heading = static_cast<u16>(ship.heading + a.yaw_error);
            shot.pitch = static_cast<u16>(ship.pitch + a.pitch_error);
            shot.roll = ship.roll;
            shot.speed = 200;
            shot.timer = w16(frame * 6);
            shot.radius = 0x40;
            shot.damage_dealt = w16(w.env().rng->below(0x80) + 0x40);
        }
        w.emit(event::kind::sound, 0xd);
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

} // namespace starspeed::games::combat
