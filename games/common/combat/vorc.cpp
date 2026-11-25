#include "games/common/combat/vorc.h"
#include "games/common/combat/race_kit.h"

namespace starspeed::games::combat {

namespace {
int add_ship(world& w, const ship_stats& stats, std::int16_t x, std::int16_t y, std::int16_t z) {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    apply(s, stats);
    s.heading = 0x8000;
    s.pitch = s.roll = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

object& add_part(world& w, std::uint16_t model, std::int16_t x, std::int16_t y, std::int16_t z) {
    auto& p = w.objects[static_cast<std::size_t>(w.allocate())];
    const auto& at = w.objects[0]; // (its first place is the player's record's; it follows its ship from the first frame)
    p.model = model;
    p.set_state(0x1807);
    p.hull = 1;
    p.radius = 100;
    p.part_offset = {x, y, z};
    p.x = p.previous_x = at.x;
    p.y = p.previous_y = at.y;
    p.z = p.previous_z = at.z;
    p.heading = at.heading, p.pitch = at.pitch, p.roll = at.roll;
    return p;
}
} // namespace

void vorc::spawn_encounter(world& w, int level, int) const {
    auto mother = [&] {
        const int n = add_ship(w, mother_stats, 0, 5000, w16(-1000));
        auto& s = w.objects[static_cast<std::size_t>(n)];
        s.target = 0;
        s.heading = 0;
        s.weapons = 1;
        auto& part = add_part(w, 0x183, 0, 0, 0xA0);
        part.damage_dealt = 0;
        part.flag_36 = 3;
    };
    auto cruiser = [&](std::int16_t x, std::int16_t y, std::int16_t z) {
        const int n = add_ship(w, cruiser_stats, x, y, z);
        w.objects[static_cast<std::size_t>(n)].target = 0;
        auto& part = add_part(w, 0x184, 0, w16(-100), 0);
        part.turn_rate = 0x4000;
        part.top_speed = 0x1E;
        part.damage_dealt = w16(0x8000);
        part.flag_36 = 0;
    };
    auto fighter = [&](std::int16_t x, std::int16_t y, std::int16_t z) { add_ship(w, fighter_stats, x, y, z); };
    if (level == 0) {
        mother();
        cruiser(0, 4000, 500);
        fighter(w16(-1000), 0xED8, w16(-50));
        fighter(1000, 0xD48, w16(-50));
        fighter(w16(-500), 0x1068, 50);
        fighter(500, 3000, 50);
    } else if (level == 1) {
        mother();
        cruiser(0, 4000, 500);
        fighter(w16(-1000), 3000, w16(-20));
        fighter(1000, 0xDAC, w16(-20));
    } else if (level == 2 || level == 3) {
        if ((w.env().rng->next15() & 1) != 0) {
            cruiser(w16(-500), 5000, 500);
            return;
        }
        fighter(w16(-500), 6000, 500);
        fighter(w16(-500), w16(-6000), 500);
    }
}

void vorc::check_part(world& w, int index) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 1 < world::capacity && w.objects[static_cast<std::size_t>(index + 1)].state() == 0x1807)
        return;
    self.light &= 0xFE;
    if (self.category != 3)
        self.weapons = 0;
}

void vorc::think_fighter(world& w, int index) const {
    check_part(w, index);
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[0]);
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
    if (a.gap < 600 && abs16(a.yaw_error) < 0x500 && abs16(a.pitch_error) < 0x500 && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks + 1);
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
        shot.roll = static_cast<std::uint16_t>(0x8000 - ship.roll);
        shot.speed = 300;
        shot.timer = w16(w.env().frame_ticks << 1);
        shot.radius = 2;
        shot.damage_dealt = 0x20;
        shot.kind = 0;
        if (w.viewpoint == 0)
            w.emit(event::kind::sound, 4);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void vorc::think_cruiser(world& w, int index, const senses& s) const {
    if (w.phase != 2)
        return;
    check_part(w, index);
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const int target = std::max<int>(self.target, 0);
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(target)]);
    if (self.mode == 0 && s.may_dodge && a.gap < 2000) {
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
    if (a.gap >= 1000) {
        self.speed = self.top_speed;
        self.light = 1;
        return;
    }
    self.speed = 0;
    if (!(abs16(a.yaw_error) < 0xAAB && abs16(a.pitch_error) < 0xAAB))
        return;
    self.mode = 2;
    w.beams.emplace_back(index, target);
    auto& held = w.objects[static_cast<std::size_t>(target)];
    held.speed = 0;
    held.damage_dealt = 0;
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.timer != 0) {
        --me.timer;
        return;
    }
    me.timer = w16(w.env().frame_ticks * 6);
    w.emit(event::kind::systems_hit, 1);
}

void vorc::think_mother(world& w, int index) const {
    if (w.phase != 2)
        return;
    check_part(w, index);
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto& player = w.objects[0];
    const auto across = static_cast<std::int16_t>(
        flight::flight_math::distance(w16(self.y - player.y), w16(self.z - player.z)));
    const std::int16_t player_gap = w16(static_cast<std::int16_t>(flight::flight_math::distance(w16(self.x - player.x), across)) -
                                        self.radius - player.radius);
    if ((w.beat & 3) == 0)
        w.retarget_nearest(index, player_gap);
    if (self.target != 0) {
        const int target = std::max<int>(self.target, 0);
        const auto a = aim_at(self, w.objects[static_cast<std::size_t>(target)]);
        if (a.gap < 3000 && self.cooldown == 0) {
            self.cooldown = w16(w.env().frame_ticks << 2);
            const int n = w.allocate();
            auto& shot = w.objects[static_cast<std::size_t>(n)];
            const auto& ship = w.objects[static_cast<std::size_t>(index)];
            shot.set_state(0x1802);
            shot.model = 3;
            shot.x = shot.previous_x = ship.x;
            shot.y = shot.previous_y = ship.y;
            shot.z = shot.previous_z = ship.z;
            shot.speed = 300;
            shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
            shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
            shot.roll = ship.roll;
            shot.timer = w16(w.env().frame_ticks * 10);
            shot.radius = 0x1E;
            shot.damage_dealt = 0x20;
            shot.kind = 1;
            shot.target = static_cast<std::int16_t>(target);
        }
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
    if (player_gap >= 2000)
        return;
    me.mode = 2;
    me.light = 4;
    w.beams.emplace_back(index, 0);
    w.objects[0].speed = 0;
    w.objects[0].damage_dealt = 0;
    if (me.timer == 0) {
        me.timer = w16(w.env().frame_ticks * 6);
        w.emit(event::kind::systems_hit, 1);
    } else {
        --me.timer;
    }
}

void vorc::think(world& w, int index, const senses& s) const {
    switch (w.objects[static_cast<std::size_t>(index)].category) {
    case 3:
        think_fighter(w, index);
        break;
    case 5:
        think_cruiser(w, index, s);
        break;
    case 6:
        think_mother(w, index);
        break;
    case 7:
        think_turret(w, index);
        break;
    default:
        break;
    }
}

} // namespace starspeed::games::combat
