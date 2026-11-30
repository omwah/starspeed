#include "games/common/combat/species_kit.h"
#include "games/common/combat/automata.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
// Where each table starts, as offsets from the first byte of the stretch.
constexpr int category_table = 0x00, model_table = 0x0A, part_model_table = 0x14,
              top_speed_table = 0x1E, turn_table = 0x28, size_table = 0x32;
} // namespace

automata::automata(core::byte_view stats) : data_(stats.begin(), stats.end()) {}

std::int16_t automata::table(int which, int kind) const {
    const auto at = static_cast<std::size_t>(which + 2 * kind);
    if (at + 1 >= data_.size())
        return 0;
    return static_cast<i16>(data_[at] | data_[at + 1] << 8);
}

int automata::spawn(world& w, int kind, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    {
        auto& s = w.objects[static_cast<std::size_t>(n)];
        s.set_state(static_cast<u16>(table(category_table, kind) | 0xA00));
        s.model = static_cast<u16>(table(model_table, kind) | 0x100);
        s.top_speed = table(top_speed_table, kind);
        s.turn_rate = static_cast<u16>((table(turn_table, kind) & 0xFF) << 8);
        s.radius = s.hull = table(size_table, kind);
        if (kind > 2)
            s.radius = w16(s.radius + 200);
        if (kind == 1 && w.env().revised_ai)
            s.radius = 0x7D; // (The revised second kind is a little larger)
        s.target = 0;
        s.heading = 0;
        s.roll = s.pitch = 0;
        s.x = s.previous_x = x;
        s.y = s.previous_y = y;
        s.z = s.previous_z = z;
    }
    if (kind == 0) {
        ++w.drones;
        return n;
    }
    w.objects[static_cast<std::size_t>(n)].light = 1;
    auto add_part = [&](u16 model, i16 hull, i16 radius, std::array<i16, 3> offset) {
        const int p = w.allocate();
        auto& part = w.objects[static_cast<std::size_t>(p)];
        const auto& ship = w.objects[static_cast<std::size_t>(n)];
        part.model = model;
        part.set_state(0xA07);
        part.hull = hull;
        part.radius = radius;
        part.part_offset = offset;
        part.x = part.previous_x = ship.x;
        part.y = part.previous_y = ship.y;
        part.z = part.previous_z = ship.z;
        part.heading = ship.heading, part.pitch = ship.pitch, part.roll = ship.roll;
        part.damage_dealt = 0;
        part.flag_36 = 3;
    };
    add_part(static_cast<u16>(table(part_model_table, kind) | 0x100), 0x3FFF,
             w16(table(size_table, kind) + 0x32), {0, 0, 0});
    if (kind > 2) {
        if (kind == 3)
            add_part(0x18D, 1, 0x150, {0, 0, 0x180});
        else
            add_part(0x18E, 1, 0x2A0, {0, 0, 0x300});
    }
    return n;
}

void automata::spawn_encounter(world& w, int level, int) const {
    w.drones = 0;
    int kind, y = 6000, z;
    if (level == 0 || level == 1) {
        spawn(w, 4, 0, 6000, w16(-4000));
        kind = level == 0 ? 3 : 2;
        y = 4000, z = 2000;
    } else if (level == 2) {
        const auto r = w.env().rng->next15() & 7;
        kind = r == 0 ? 3 : r < 4 ? 2 : 1;
        z = 0;
    } else if (level == 3) {
        const auto r = w.env().rng->next15();
        kind = (w.env().revised_ai ? (r & 7) < 2 : (r & 1) == 0)
                   ? 2
                   : 1; // (The revised rules send the larger one less often)
        z = 0x2EE;
    } else {
        return;
    }
    spawn(w, kind, 0, w16(y), w16(z));
    spawn(w, 0, w16(-750), 3000, 0);
    spawn(w, 0, 0x2EE, 3000, 0);
}

void automata::before_remove(world& w, int index) const {
    if ((w.objects[static_cast<std::size_t>(index)].state() & 0x7FFF) == 0xA03)
        --w.drones;
}

void automata::think(world& w, int index, const senses& s) const {
    switch (w.objects[static_cast<std::size_t>(index)].category) {
    case 3:
        think_drone(w, index, s);
        break;
    case 4:
        think_gunboat(w, index);
        break;
    case 5:
        think_heavy(w, index);
        break;
    case 6:
        think_carrier(w, index);
        break;
    case 7:
        think_part(w, index);
        break;
    default:
        break;
    }
}

void automata::think_drone(world& w, int index, const senses& s) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    self.speed = self.top_speed;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    const bool free_to_climb = (w.alarm_frames >> 1) == 0;
    if (self.mode == 0) {
        if (w.sight < w16(a.gap + 0x200) || abs16(a.yaw_error) > 0x2FFF ||
            abs16(a.pitch_error) > 0x2FFF) {
            if (free_to_climb)
                self.want_pitch = a.pitch_error;
            self.want_yaw = a.yaw_error;
        } else {
            if (free_to_climb)
                self.want_pitch = w16((a.pitch_error < 0 ? -1 : 1) * -0x2000);
            self.want_yaw = w16((a.yaw_error < 0 ? -1 : 1) * -0x4000);
            self.mode = 1;
        }
    } else if (a.gap > 0x5DB) {
        self.mode = 0;
    }
    if (s.may_dodge)
        self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
    if (w.phase != 2)
        return;
    if (a.gap < 800 && abs16(a.yaw_error) < 0x800 && abs16(a.pitch_error) < 0x800 &&
        self.cooldown == 0) {
        self.cooldown = w16((frame + 1) >> 1);
        const int n = w.allocate();
        auto& shot = w.objects[static_cast<std::size_t>(n)];
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        shot.set_state(static_cast<u16>(ship.owner << 8 | 1));
        shot.model = 0x105;
        shot.x = shot.previous_x = ship.x;
        shot.y = shot.previous_y = ship.y;
        shot.z = shot.previous_z = ship.z;
        shot.heading = static_cast<u16>(ship.heading + a.yaw_error);
        shot.pitch = static_cast<u16>(ship.pitch + a.pitch_error);
        shot.roll = ship.roll;
        shot.speed = 200;
        shot.timer = w16(frame * 3);
        shot.radius = 6;
        shot.damage_dealt = 0xC;
        w.shot_heard(w.objects[static_cast<std::size_t>(index)].target);
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

void automata::fire_missile(world& w, int index, const aim&, int flip_slot, std::int16_t timer,
                            std::uint16_t model, std::int16_t radius, std::int16_t damage) const {
    const auto& self = w.objects[static_cast<std::size_t>(index)];
    const bool right = w.launch_side[static_cast<std::size_t>(flip_slot)] == 0;
    const auto m =
        flight::matrix_from_angles(*w.env().math, self.heading, static_cast<u16>(0 - self.pitch),
                                   static_cast<u16>(0 - self.roll));
    const auto at = rotate_offset(m, 0, 0, right ? self.radius : w16(-self.radius));
    const int n = w.allocate();
    auto& missile = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    missile.set_state(static_cast<u16>(ship.owner << 8 | 2));
    missile.x = missile.previous_x = w16(ship.x + at.x);
    missile.y = missile.previous_y = w16(ship.y + at.y);
    missile.z = missile.previous_z = w16(ship.z + at.z);
    missile.heading = ship.heading;
    missile.pitch = static_cast<u16>(ship.pitch + (right ? 0x4000 : -0x4000));
    w.launch_side[static_cast<std::size_t>(flip_slot)] ^= 1;
    missile.roll = ship.roll;
    missile.turn_rate = 0x2D00;
    missile.kind = 1;
    missile.target = ship.target;
    missile.speed = 200;
    missile.timer = timer;
    missile.model = model;
    missile.radius = radius;
    missile.damage_dealt = damage;
    w.emit(event::kind::sound, 0xD);
}

void automata::think_gunboat(world& w, int index) const {
    if (w.phase != 2)
        return;
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    self.want_pitch = a.pitch_error;
    if (self.mode == 0) {
        self.speed = a.gap < 0x5DC ? 0 : self.top_speed;
        self.want_yaw = a.yaw_error;
        if (a.gap < 500)
            self.mode = 1;
    }
    if (self.mode == 1) {
        if (a.gap > 0x5DC)
            self.mode = 0;
        self.speed = self.top_speed;
        self.want_yaw = w16(a.yaw_error + 0x8000);
    }
    if (a.gap < 2000 && abs16(a.yaw_error) < 0xAAB && abs16(a.pitch_error) < 0xAAB &&
        self.cooldown == 0) {
        self.cooldown = w16(frame << 1);
        // (The revised rules pick the shot by the ship's model, not its category: only the plain
        // model fires the small one.)
        if (w.env().revised_ai && self.model != 0x100)
            fire_missile(w, index, a, 0, w16(frame * 10), 0x107, 0x18, 0x30);
        else
            fire_missile(w, index, a, 0, w16(frame * 10), 0x106, 0xC, 0x18);
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

void automata::think_heavy(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 2 >= world::capacity ||
        w.objects[static_cast<std::size_t>(index + 2)].state() != 0xA07) {
        w.objects[static_cast<std::size_t>(index + 1)].owner |= 0x80;
        self.light &= 0xFE;
        self.weapons = 0;
    }
    if (w.phase != 2)
        return;
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    self.want_pitch = a.pitch_error;
    self.want_yaw = a.yaw_error;
    self.speed = a.gap < 0x5DC ? 0 : self.top_speed;
    if (a.gap < 2000 && self.cooldown == 0) {
        self.cooldown = w16(frame << 2);
        fire_missile(w, index, a, 1, w16(frame * 10), 0x108, 0x30, 0x60);
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

void automata::think_carrier(world& w, int index) const {
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 2 >= world::capacity ||
        w.objects[static_cast<std::size_t>(index + 2)].state() != 0xA07) {
        w.objects[static_cast<std::size_t>(index + 1)].owner |= 0x80;
        self.light &= 0xFE;
        self.weapons = 0;
    }
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (a.gap < 0x9C4) {
        if (self.cooldown == 0) {
            self.cooldown = w16(frame * 4);
            if (w.drones < 2) {
                spawn(w, 0, self.x, self.y, self.z);
                // (The original's closing countdown then falls on the new drone, whose own
                // countdown is not running, rather than on the carrier. The revised rules restore
                // the carrier first.)
                if (!w.env().revised_ai)
                    return;
            }
        } else {
            --self.cooldown;
        }
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

void automata::think_part(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (static_cast<i16>(self.model) >= 0x18D)
        return;
    self.hull = 0x3FFF;
    const bool on_carrier =
        index > 0 && w.objects[static_cast<std::size_t>(index - 1)].category == 6;
    self.heading = static_cast<u16>(on_carrier ? w.spin[0] : -w.spin[0]);
}

} // namespace starspeed::games::combat
