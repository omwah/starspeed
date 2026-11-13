#include "games/common/combat/venge.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}

/// A part riding on `parent`. A turret has a reach (its top speed, times sixteen) and a cone (its
/// turn rate); an armour plate (`plate`) has neither and is left alone by the AI.
void add_part(world& w, int parent, u16 model, i16 radius, std::array<i16, 3> offset, bool plate) {
    const int n = w.allocate();
    auto& p = w.objects[static_cast<std::size_t>(n)];
    const auto& s = w.objects[static_cast<std::size_t>(parent)];
    p.model = model;
    p.set_state(0x1107);
    p.hull = 1;
    p.radius = radius;
    p.part_offset = offset;
    p.x = p.previous_x = s.x;
    p.y = p.previous_y = s.y;
    p.z = p.previous_z = s.z;
    p.heading = s.heading, p.pitch = s.pitch, p.roll = s.roll;
    p.damage_dealt = 0x4000;
    p.flag_36 = 1;
    if (plate) {
        p.kind = 1;
    } else {
        p.turn_rate = 0x8000;
        p.top_speed = 0x32;
    }
}

/// Whether the part `distance` records after `index` is still there; the ship's light bit
/// `bit` goes out when it is not.
bool part_there(const world& w, int index, int distance) {
    const int at = index + distance;
    return at < world::capacity && w.objects[static_cast<std::size_t>(at)].state() == 0x1107;
}

/// A missile leaving `index` from `at` (in the ship's frame) along the given angles.
void fire_missile(world& w, int index, const flight::matrix& m, i16 ox, i16 oy, i16 oz, u16 heading,
                  u16 pitch, std::uint8_t kind) {
    const int frame = w.env().frame_ticks;
    const int n = w.allocate();
    auto& missile = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    missile.set_state(static_cast<u16>(ship.owner << 8 | 2));
    missile.model = 0x102;
    const auto at = rotate_offset(m, ox, oy, oz);
    missile.x = missile.previous_x = w16(ship.x + at.x);
    missile.y = missile.previous_y = w16(ship.y + at.y);
    missile.z = missile.previous_z = w16(ship.z + at.z);
    missile.heading = heading;
    missile.pitch = pitch;
    missile.roll = 0;
    missile.turn_rate = 0x7FFF;
    missile.speed = 200;
    missile.timer = w16(frame * 15);
    missile.radius = 0x24;
    missile.damage_dealt = w16(w.env().rng->below(0x40) + 0x40);
    missile.kind = kind;
    missile.target = 0;
}
} // namespace

int venge::spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x100;
    s.set_state(0x1105);
    s.turn_rate = 0x800;
    s.hull = 500;
    s.radius = 600;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = static_cast<u16>(w.env().rng->next15());
    s.pitch = static_cast<u16>(w.env().rng->next15());
    s.speed = s.top_speed = 0x28;
    s.light = 7;
    add_part(w, n, 0x185, 100, {0, w16(0xFF60), 0x20}, true);
    add_part(w, n, 0x185, 100, {0, 0x2A0, 0x166}, false);
    add_part(w, n, 0x185, 100, {0, w16(0xFE40), 0x20}, false);
    return n;
}

int venge::spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x101;
    s.set_state(0x1106);
    s.hull = 0x5DC;
    s.radius = 0x540;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.target = 0;
    s.light = 0x1F;
    add_part(w, n, 0x187, 200, {0, 0, 0x380}, true);
    add_part(w, n, 0x186, 0x96, {0, 0x540, 0x2C0}, false);
    add_part(w, n, 0x186, 0x96, {0, w16(0xFAC0), 0x2C0}, false);
    add_part(w, n, 0x186, 0x96, {0x540, 0, 0x380}, false);
    add_part(w, n, 0x186, 0x96, {w16(0xFAC0), 0, 0x380}, false);
    return n;
}

void venge::spawn_encounter(world& w, int level, int) const {
    if (level < 0 || level > 3)
        return;
    if (level < 2) {
        spawn_ship(w, 4000, 2000, 0);
        spawn_carrier(w, 0, 6000, 0);
    } else {
        spawn_ship(w, 0, 4000, 0);
    }
}

void venge::think(world& w, int index, const senses&) const {
    const auto& self = w.objects[static_cast<std::size_t>(index)];
    if (self.category == 5)
        think_ship(w, index);
    else if (self.category == 6)
        think_carrier(w, index);
    else if (self.category == 7 && self.kind == 0)
        think_turret(w, index);
}

void venge::think_ship(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (!part_there(w, index, 1))
        self.light &= 0xFE;
    self.weapons = part_there(w, index, 1);
    if (!part_there(w, index, 2))
        self.light &= 0xFD;
    if (!part_there(w, index, 3))
        self.light &= 0xFB;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    auto quarter = [&] { return (w.env().rng->next15() & 1) == 0 ? w16(-0x4000) : w16(0x4000); };
    if (w.alarm_frames != 0 && self.flag_36 != 3) {
        self.want_yaw = w16(self.want_yaw + quarter());
        self.want_pitch = w16(self.want_pitch + quarter());
        self.speed = self.top_speed;
        self.flag_36 = 3;
    }
    switch (self.flag_36) {
    case 0:
        self.speed = self.top_speed;
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 0x5DC)
            self.flag_36 = 1;
        break;
    case 1:
        self.speed = 0;
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 1000)
            self.flag_36 = 2;
        if (a.gap > 3000)
            self.flag_36 = 0;
        break;
    case 2:
        self.speed = self.top_speed;
        self.want_pitch = a.pitch_error;
        self.want_yaw = w16(a.yaw_error + 0x7FFF);
        if (a.gap > 2000)
            self.flag_36 = 0;
        break;
    default:
        if (self.flag_36 == 3 && w.alarm_frames == 0)
            self.flag_36 = 0;
        break;
    }
    if (w.phase <= 1)
        return;
    if (a.gap < 3000 && self.flag_36 < 2 && self.cooldown == 0) {
        self.cooldown = w16(frame << 3);
        w.emit(event::kind::sound, 0xD);
        const auto m = flight::matrix_from_angles(*w.env().math, self.heading,
                                                  static_cast<u16>(0 - self.pitch),
                                                  static_cast<u16>(0 - self.roll));
        const u16 h = self.heading, p = self.pitch;
        fire_missile(w, index, m, 0, 0x220, 0x140, static_cast<u16>(h + a.yaw_error),
                     static_cast<u16>(p + a.pitch_error - 0x38E), 1);
        fire_missile(w, index, m, 0x1D6, 0x15, w16(-0x175),
                     static_cast<u16>(h + a.yaw_error - 0x38E),
                     static_cast<u16>(p + a.pitch_error + 0x38E), 0);
        fire_missile(w, index, m, w16(-0x1D6), 0x15, w16(-0x175),
                     static_cast<u16>(h + a.yaw_error + 0x38E),
                     static_cast<u16>(p + a.pitch_error + 0x38E), 0);
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown > 0)
        --after.cooldown;
}

void venge::think_carrier(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    for (int k = 1; k <= 5; ++k) {
        if (!part_there(w, index, k))
            self.light &= static_cast<std::uint8_t>(~(1 << (k - 1)));
        if (k == 1)
            self.weapons = part_there(w, index, 1);
    }
    self.heading = static_cast<u16>(self.heading + w.env().move_ticks * 0xF);
    if (w.phase <= 1)
        return;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (a.gap < 3000 && self.cooldown == 0) {
        self.cooldown = w16(frame << 2);
        w.emit(event::kind::sound, 0xD);
        const auto m = flight::matrix_from_angles(
            *w.env().math, static_cast<u16>(self.heading + a.yaw_error),
            static_cast<u16>(0 - (self.pitch + a.pitch_error)), static_cast<u16>(0 - self.roll));
        auto& rng = *w.env().rng;
        const int scatter_h = rng.below(0x444);
        const int scatter_p = rng.below(0x43A);
        const u16 heading = static_cast<u16>(self.heading + scatter_h + a.yaw_error - 0x222);
        const u16 pitch = static_cast<u16>(self.pitch + scatter_p + a.pitch_error - 0x222);
        // The missile's own rolls of the dice come after its aim: damage, then whether it is a
        // seeker.
        const int n = w.allocate();
        auto& missile = w.objects[static_cast<std::size_t>(n)];
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        missile.set_state(static_cast<u16>(ship.owner << 8 | 2));
        missile.model = 0x102;
        const auto at = rotate_offset(m, 0, 0x100, 0);
        missile.x = missile.previous_x = w16(ship.x + at.x);
        missile.y = missile.previous_y = w16(ship.y + at.y);
        missile.z = missile.previous_z = w16(ship.z + at.z);
        missile.heading = heading;
        missile.pitch = pitch;
        missile.roll = 0;
        missile.turn_rate = 0x7FFF;
        missile.speed = 200;
        missile.timer = w16(frame * 15);
        missile.radius = 0x24;
        missile.damage_dealt = w16(rng.below(0x40) + 0x40);
        missile.kind = rng.below(3) == 0;
        missile.target = 0;
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown > 0)
        --after.cooldown;
}

} // namespace starspeed::games::combat
