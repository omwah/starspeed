#include "games/common/combat/jot.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w16(int v) {
    return static_cast<i16>(v);
}

struct part_spec {
    u16 model;
    i16 hull, radius;
    std::array<i16, 3> offset;
    u16 turn_rate;
    i16 top_speed;
    i16 damage_dealt;
    std::uint8_t flag;
    std::uint8_t kind;
};

void add_part(world& w, int parent, const part_spec& spec) {
    const int n = w.allocate();
    auto& p = w.objects[static_cast<std::size_t>(n)];
    const auto& s = w.objects[static_cast<std::size_t>(parent)];
    p.model = spec.model;
    p.set_state(0xF07);
    p.hull = spec.hull;
    p.radius = spec.radius;
    p.part_offset = spec.offset;
    p.x = p.previous_x = s.x;
    p.y = p.previous_y = s.y;
    p.z = p.previous_z = s.z;
    p.heading = s.heading, p.pitch = s.pitch, p.roll = s.roll;
    p.turn_rate = spec.turn_rate;
    p.top_speed = spec.top_speed;
    p.damage_dealt = spec.damage_dealt;
    p.flag_36 = spec.flag;
    p.kind = spec.kind;
}

bool part_there(const world& w, int index, int distance) {
    const int at = index + distance;
    return at < world::capacity && w.objects[static_cast<std::size_t>(at)].state() == 0xF07;
}

/// Plus or minus `amount`, by the toss of the game's random number.
i16 either_way(world& w, int amount) {
    return (w.env().rng->next15() & 1) == 0 ? w16(-amount) : w16(amount);
}

/// A missile from the nose of `index` (its radius ahead of it), as the Jot's fighters and escorts
/// shoot them.
void fire_nose_missile(world& w, int index, std::uint8_t kind, i16 target) {
    const int frame = w.env().frame_ticks;
    w.emit(event::kind::sound, 4);
    const int n = w.allocate();
    auto& m = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    m.set_state(static_cast<u16>(ship.owner << 8 | 2));
    m.model = 0x105;
    const auto rot =
        flight::matrix_from_angles(*w.env().math, ship.heading, static_cast<u16>(0 - ship.pitch),
                                   static_cast<u16>(0 - ship.roll));
    const auto at = rotate_offset(rot, 0, ship.radius, 0);
    m.x = m.previous_x = w16(ship.x + at.x);
    m.y = m.previous_y = w16(ship.y + at.y);
    m.z = m.previous_z = w16(ship.z + at.z);
    m.heading = ship.heading, m.pitch = ship.pitch, m.roll = ship.roll;
    m.turn_rate = 0x7FFF;
    m.speed = 300;
    m.timer = w16(frame << 2);
    m.radius = 0x24;
    m.damage_dealt = 0x40;
    m.kind = kind;
    m.target = target;
}
} // namespace

int jot::spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x101;
    s.set_state(0xF03);
    s.turn_rate = 0x2000;
    s.hull = 200;
    s.radius = 0xD0;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = static_cast<u16>(w.env().rng->next15());
    s.pitch = static_cast<u16>(w.env().rng->next15());
    s.speed = s.top_speed = 0x46;
    return n;
}

int jot::spawn_escort(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x100;
    s.set_state(0xF04);
    s.turn_rate = 0x4000;
    s.hull = 200;
    s.radius = 0xD0;
    s.target = w.leader;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = static_cast<u16>(w.env().rng->next15());
    s.pitch = static_cast<u16>(w.env().rng->next15());
    s.speed = s.top_speed = 0x5A;
    return n;
}

int jot::spawn_gunship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x102;
    s.set_state(0xF05);
    s.turn_rate = 0x800;
    s.hull = 0x28A;
    s.radius = 700;
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.heading = static_cast<u16>(w.env().rng->next15());
    s.pitch = static_cast<u16>(w.env().rng->next15());
    s.speed = s.top_speed = 0x19;
    s.light = 3;
    add_part(w, n, {0x188, 1, 0x20, {0x90, w16(0xFDE0), 0x40}, 0, 0x28, 0x4000, 0, 0});
    add_part(w, n, {0x189, 1, 0x20, {w16(0xFF70), w16(0xFDE0), 0x40}, 0, 0, w16(0xC000), 0, 1});
    return n;
}

int jot::spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.model = 0x104;
    s.set_state(0xF06);
    s.hull = 1000;
    s.radius = 0x44C;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    s.target = -1;
    w.leader = static_cast<i16>(n);
    s.light = 7;
    add_part(w, n, {0x18A, 0x32, 800, {0x3E4, 0, 0}, 0, 0x32, 0x4000, 0, 0});
    add_part(w, n, {0x18A, 1, 800, {w16(0xFC1C), 0, 0}, 0, 0x32, w16(0xC000), 0, 0});
    add_part(w, n, {0x18B, 1, 900, {0, 0, w16(0xFC1C)}, 0, 0, w16(0xC000), 1, 1});
    return n;
}

void jot::spawn_encounter(world& w, int level, int) const {
    if (level == 0) {
        spawn_carrier(w, 0, 6000, 0);
        spawn_escort(w, 0, 6000, 1000);
        spawn_escort(w, 0, 6000, w16(0xFC18));
        spawn_gunship(w, 0, w16(0xEC78), 0);
    } else if (level == 1) {
        spawn_carrier(w, 0, 6000, 0);
        spawn_escort(w, 0, 6000, w16(0xFC18));
        spawn_escort(w, 1000, 6000, 0);
    } else if (level == 2) {
        spawn_gunship(w, 0, 5000, 0);
    } else if (level == 3) {
        spawn_fighter(w, 1000, 500, w16(0xEC78));
        spawn_fighter(w, w16(0xEC78), 500, 0);
    }
}

void jot::think(world& w, int index, const senses&) const {
    const auto& self = w.objects[static_cast<std::size_t>(index)];
    switch (self.category) {
    case 3:
        think_fighter(w, index);
        break;
    case 4:
        think_escort(w, index);
        break;
    case 5:
        think_gunship(w, index);
        break;
    case 6:
        think_carrier(w, index);
        break;
    case 7:
        if (self.kind == 0)
            think_turret(w, index);
        break;
    default:
        break;
    }
}

void jot::think_fighter(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.flag_36 == 0) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 100) {
            self.want_yaw = w16(self.want_yaw + either_way(w, 0x1000));
            self.want_pitch = w16(self.want_pitch + either_way(w, 0x2000));
            self.flag_36 = 1;
        }
    } else if (self.flag_36 == 1) {
        if (a.gap > 0x6E) {
            self.want_yaw = static_cast<i16>(self.heading);
            self.want_pitch = static_cast<i16>(self.pitch);
            self.flag_36 = 2;
        }
    } else if (self.flag_36 == 2) {
        self.want_yaw = w16(self.want_yaw + 0x14);
        if (a.gap > 0x5DC)
            self.flag_36 = 0;
    }
    if (w.phase <= 1)
        return;
    if (a.gap < 0x4B0 && self.flag_36 == 0) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame);
            fire_nose_missile(w, index, 1, 0);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
}

void jot::think_escort(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    const i16 leader_target =
        w.leader >= 0 ? w.objects[static_cast<std::size_t>(w.leader)].target : i16{1};
    bool adopt = true; // whether the leader's target is looked at after the state change
    switch (self.flag_36) {
    case 0:
        self.want_yaw = a.yaw_error;
        self.want_pitch = a.pitch_error;
        if (a.gap < 0x44C)
            self.flag_36 = 1;
        break;
    case 1: {
        const i16 over = w16(a.gap - 1000);
        self.want_yaw =
            a.yaw_error < 0 ? w16(a.yaw_error - over + 0x4000) : w16(over + a.yaw_error - 0x4000);
        self.want_pitch = a.pitch_error;
        break;
    }
    case 2:
    case 3:
    case 4:
        adopt = false;
        if (self.flag_36 == 2) {
            self.want_pitch = a.pitch_error;
            self.want_yaw = a.yaw_error;
            if (a.gap < 0x96) {
                self.want_yaw = w16(self.want_yaw + either_way(w, 0x1000));
                self.want_pitch = w16(self.want_pitch + either_way(w, 0x1000));
                self.flag_36 = 3;
            }
        } else if (self.flag_36 == 3) {
            if (a.gap > 0xAF) {
                self.want_yaw = static_cast<i16>(self.heading);
                self.want_pitch = static_cast<i16>(self.pitch);
                self.flag_36 = 4;
            }
        } else {
            self.want_yaw = w16(self.want_yaw + 0x14);
            if (a.gap > 1000)
                self.flag_36 = 2;
        }
        if (leader_target < 0) {
            self.target = w.leader;
            self.flag_36 = 0;
        }
        break;
    default:
        adopt = false;
        break;
    }
    if (adopt && leader_target >= 0) {
        self.target = leader_target;
        self.flag_36 = 2;
    }
    if (w.phase <= 1)
        return;
    if (a.gap < 0x4B0 && self.flag_36 == 2) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame);
            fire_nose_missile(w, index, 0, self.target);
            return;
        }
        --self.cooldown;
        return;
    }
    self.cooldown = 0;
}

void jot::think_gunship(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (!part_there(w, index, 1))
        self.light &= 0xFD;
    if (!part_there(w, index, 2))
        self.light &= 0xFE;
    self.weapons = part_there(w, index, 2);
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    switch (self.flag_36) {
    case 0:
        self.speed = self.top_speed;
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 0xE10)
            self.flag_36 = 1;
        break;
    case 1:
        self.speed = 0;
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 2000)
            self.flag_36 = 2;
        if (a.gap > 4000)
            self.flag_36 = 0;
        break;
    case 2:
        self.speed = self.top_speed;
        self.want_pitch = a.pitch_error;
        self.want_yaw = w16(a.yaw_error + 0x7FFF);
        if (a.gap > 0xE10)
            self.flag_36 = 0;
        break;
    default:
        break;
    }
    if (w.phase <= 1)
        return;
    if (a.gap >= 4000) {
        self.cooldown = 0;
        return;
    }
    if (self.cooldown != 0) {
        --self.cooldown;
        return;
    }
    self.cooldown = w16(frame * 7);
    w.emit(event::kind::sound, 0xD);
    const int n = w.allocate();
    auto& m = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    m.set_state(static_cast<u16>(ship.owner << 8 | 2));
    m.model = 0x103;
    const auto rot =
        flight::matrix_from_angles(*w.env().math, ship.heading, static_cast<u16>(0 - ship.pitch),
                                   static_cast<u16>(0 - ship.roll));
    const auto at = rotate_offset(rot, 0, ship.radius, 0);
    m.x = m.previous_x = w16(ship.x + at.x);
    m.y = m.previous_y = w16(ship.y + at.y);
    m.z = m.previous_z = w16(ship.z + at.z);
    m.heading = ship.heading;
    m.pitch = static_cast<u16>(ship.pitch - 0x4000);
    m.roll = ship.roll;
    m.turn_rate = 0x7FFF;
    m.speed = 200;
    m.timer = w16(frame * 20);
    m.radius = 0x18;
    m.damage_dealt = w16(w.env().rng->below(0x40) + 0x40);
    m.kind = 1;
    m.target = 0;
}

void jot::think_carrier(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (!part_there(w, index, 1))
        self.light &= 0xFE;
    if (!part_there(w, index, 2))
        self.light &= 0xFD;
    if (!part_there(w, index, 3))
        self.light &= 0xFB;
    self.weapons = part_there(w, index, 3);
    self.heading = static_cast<u16>(self.heading + w.env().move_ticks * 0xF);
    if ((w.beat & 3) == 0) {
        i16 best = 4000;
        for (int i = 0; i < w.count; ++i) {
            const auto& o = w.objects[static_cast<std::size_t>(i)];
            if (o.state() != 0 && o.category > 1 && o.category < 7 && o.owner == 1) {
                self.target = static_cast<i16>(i);
                const i16 gap = aim_at(self, o).gap;
                if (gap < best) {
                    self.target = static_cast<i16>(i);
                    best = gap;
                }
            }
        }
        if (best > 3000) {
            self.target = -1;
            self.cooldown = 0;
        }
    }
    if (w.phase != 2 || w.objects[static_cast<std::size_t>(index)].target < 0)
        return;
    auto& me = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(me, w.objects[static_cast<std::size_t>(me.target)]);
    if (a.gap >= 2000)
        return;
    if (me.cooldown != 0) {
        --me.cooldown;
        return;
    }
    me.cooldown = w16(frame * 5);
    w.emit(event::kind::sound, 0xD);
    const int n = w.allocate();
    auto& m = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    m.set_state(static_cast<u16>(ship.owner << 8 | 2));
    m.model = 0x103;
    const auto rot = flight::matrix_from_angles(*w.env().math, static_cast<u16>(a.yaw_error),
                                                static_cast<u16>(0 - a.pitch_error), 0);
    const auto at = rotate_offset(rot, 0, ship.radius, 0);
    m.x = m.previous_x = w16(ship.x + at.x);
    m.y = m.previous_y = w16(ship.y + at.y);
    m.z = m.previous_z = w16(ship.z + at.z);
    m.heading = static_cast<u16>(ship.heading + a.yaw_error);
    m.pitch = static_cast<u16>(ship.pitch + a.pitch_error);
    m.roll = 0;
    m.turn_rate = 0x7FFF;
    m.speed = 200;
    m.timer = w16(frame * 10);
    m.radius = 0x18;
    m.damage_dealt = w16(w.env().rng->below(0x40) + 0x40);
    m.kind = 1;
    m.target = ship.target;
}

} // namespace starspeed::games::combat
