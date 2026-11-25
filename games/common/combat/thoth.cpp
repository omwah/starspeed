#include "games/common/combat/thoth.h"
#include "games/common/combat/race_kit.h"

namespace starspeed::games::combat {

namespace {
/// The part that rides on the ship at `parent`.
object& add_part(world& w, int parent, std::uint16_t model, std::int16_t x, std::int16_t y, std::int16_t z) {
    const int n = w.allocate();
    auto& p = w.objects[static_cast<std::size_t>(n)];
    const auto& s = w.objects[static_cast<std::size_t>(parent)];
    p.model = model;
    p.set_state(0x1607);
    p.hull = 1;
    p.radius = 0x104;
    p.part_offset = {x, y, z};
    p.x = p.previous_x = s.x;
    p.y = p.previous_y = s.y;
    p.z = p.previous_z = s.z;
    p.heading = s.heading, p.pitch = s.pitch, p.roll = s.roll;
    p.damage_dealt = 0;
    p.flag_36 = 3;
    return p;
}

/// The player's distance, surface to surface (across first, then along).
std::int16_t gap_to_player(const world& w, const object& self) {
    const auto& p = w.objects[0];
    const auto across = static_cast<std::int16_t>(flight::flight_math::distance(w16(self.y - p.y), w16(self.z - p.z)));
    return w16(static_cast<std::int16_t>(flight::flight_math::distance(w16(self.x - p.x), across)) - self.radius - p.radius);
}
} // namespace

int thoth::spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z, std::uint16_t heading) const {
    ++w.drones;
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    apply(s, fighter_stats);
    s.target = 0;
    s.heading = heading;
    s.pitch = s.roll = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

void thoth::spawn_encounter(world& w, int level, int) const {
    w.drones = 0;
    auto ship = [&](const ship_stats& stats, std::int16_t x, std::int16_t y, std::int16_t z, std::uint16_t heading) {
        const int n = w.allocate();
        auto& s = w.objects[static_cast<std::size_t>(n)];
        apply(s, stats);
        s.target = 0;
        s.heading = heading;
        s.pitch = s.roll = 0;
        s.x = s.previous_x = x;
        s.y = s.previous_y = y;
        s.z = s.previous_z = z;
        s.weapons = s.light;
        return n;
    };
    auto carrier = [&] {
        const int n = ship(carrier_stats, 0, 6000, w16(-1500), 0);
        add_part(w, n, 0x185, 0x37A, 0x550, w16(-102));
    };
    auto cruiser = [&](std::int16_t x, std::int16_t z, std::uint16_t heading) {
        const int n = ship(cruiser_stats, x, 0x1194, z, heading);
        auto& part = add_part(w, n, 0x184, 0, 0xF0, 0x21C);
        part.turn_rate = 0xFFFF;
        part.top_speed = 0x96;
    };
    if (level == 0) {
        carrier();
        cruiser(2000, 0, 0xD000);
    } else if (level == 1) {
        carrier();
    } else if (level == 2 || level == 3) {
        cruiser(w16(-750), 2000, 0xC000);
    }
}

void thoth::think_capital(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const bool carrier = self.category == 6;
    if (carrier)
        self.heading = static_cast<std::uint16_t>(self.heading - w.env().move_ticks * 0x40);
    if (w.phase <= 1)
        return;
    if (index + 1 >= world::capacity || w.objects[static_cast<std::size_t>(index + 1)].state() != 0x1607) {
        self.light &= 0xFE;
        self.weapons = 0;
    }
    if ((w.beat & 3) == 0)
        w.retarget_nearest(index, gap_to_player(w, self));
    const int target = std::max<int>(self.target, 0);
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(target)]);
    if (a.gap < (carrier ? 4000 : 1000) && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks << 1);
        const int n = w.allocate();
        auto& shot = w.objects[static_cast<std::size_t>(n)];
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 2));
        shot.model = 0x103;
        shot.x = shot.previous_x = ship.x;
        shot.y = shot.previous_y = ship.y;
        shot.z = shot.previous_z = ship.z;
        shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
        shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
        shot.roll = ship.roll;
        shot.turn_rate = 0x7FFF;
        shot.speed = 400;
        shot.timer = w16(w.env().frame_ticks * (carrier ? 7 : 3));
        shot.radius = 0x32;
        shot.damage_dealt = 0x30;
        shot.kind = 1;
        shot.target = static_cast<std::int16_t>(target);
        w.emit(event::kind::sound, 0xD);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
    if (carrier)
        return;
    const auto b = aim_at(me, w.objects[0]);
    me.want_yaw = b.yaw_error;
    me.want_pitch = b.pitch_error;
    if (me.hull < me.damage_taken && w.level > 1) {
        me.want_yaw = w16(me.want_yaw + 0x8000);
        me.speed = 0x3C;
        w.flee(index, b.gap);
    } else {
        if (b.gap < 3000 && w.drones < 4 && me.timer == 0) {
            const std::uint16_t aside = (w.env().rng->next15() & 1) == 0 ? 0xE000 : 0x2000;
            spawn_fighter(w, me.x, me.y, me.z, static_cast<std::uint16_t>(aside + me.heading));
            w.objects[static_cast<std::size_t>(index)].timer = w16(w.env().frame_ticks * 10);
            w.emit(event::kind::sound, 4);
        }
        auto& after = w.objects[static_cast<std::size_t>(index)];
        after.speed = b.gap < 0x1F5 ? std::int16_t{0} : after.top_speed;
    }
    auto& last = w.objects[static_cast<std::size_t>(index)];
    if (last.timer != 0)
        --last.timer;
}

void thoth::think_fighter(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[0]);
    if (w.phase == 3) {
        w.flee(index, a.gap);
        // Back to the cruiser, if it is still there.
        if (w.objects[2].state() != 0x1605)
            return;
        auto& me = w.objects[static_cast<std::size_t>(index)];
        const auto home = aim_at(me, w.objects[2]);
        me.want_pitch = home.pitch_error;
        me.want_yaw = home.yaw_error;
        if (home.gap < 500) {
            me.hull = 0;
            w.remove(index);
        }
        return;
    }
    if (self.mode == 0) {
        if (w.sight < w16(a.gap + 0x200) || abs16(a.yaw_error) > 0x2FFF || abs16(a.pitch_error) > 0x2FFF) {
            self.want_pitch = a.pitch_error;
            self.want_yaw = a.yaw_error;
        } else {
            self.want_pitch = a.pitch_error < 0 ? w16(0x2000) : w16(-0x2000);
            self.want_yaw = a.yaw_error < 0 ? w16(0x4000) : w16(-0x4000);
            self.mode = 1;
        }
    } else if (a.gap > 0x5DB) {
        self.mode = 0;
    }
    if (w.phase <= 1)
        return;
    if (a.gap < 800 && abs16(a.yaw_error) < 0x500 && abs16(a.pitch_error) < 0x500 && self.cooldown == 0) {
        self.cooldown = w16((w.env().frame_ticks + 1) >> 1);
        const int n = w.allocate();
        auto& shot = w.objects[static_cast<std::size_t>(n)];
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | 1));
        shot.model = 0x11;
        shot.x = shot.previous_x = ship.x;
        shot.y = shot.previous_y = ship.y;
        shot.z = shot.previous_z = ship.z;
        shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
        shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
        shot.roll = ship.roll;
        shot.speed = 400;
        shot.timer = w16(w.env().frame_ticks << 1);
        shot.radius = 2;
        shot.damage_dealt = 8;
        if (w.viewpoint == 0)
            w.emit(event::kind::sound, 4);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void thoth::think(world& w, int index, const senses&) const {
    const auto& self = w.objects[static_cast<std::size_t>(index)];
    if (self.category == 3)
        think_fighter(w, index);
    else if (self.category == 5 || self.category == 6)
        think_capital(w, index);
    else if (self.category == 7 && self.model == 0x184)
        think_turret(w, index);
}

} // namespace starspeed::games::combat
