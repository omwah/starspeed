#include "games/originals/combat/zeveult.h"

#include "games/common/combat/species_kit.h"

namespace starspeed::games::combat {

namespace {
int add_ship(world& w, const ship_stats& stats, std::int16_t x, std::int16_t y, std::int16_t z) {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    apply(s, stats);
    s.target = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

object& add_part(world& w, int parent, std::uint16_t model, std::int16_t radius) {
    auto& p = w.objects[static_cast<std::size_t>(w.allocate())];
    const auto& s = w.objects[static_cast<std::size_t>(parent)];
    p.model = model;
    p.set_state(0x1D07);
    p.hull = 1;
    p.radius = radius;
    p.x = p.previous_x = s.x;
    p.y = p.previous_y = s.y;
    p.z = p.previous_z = s.z;
    p.heading = s.heading, p.pitch = s.pitch, p.roll = s.roll;
    return p;
}

/// A new shot of `state` category from the ship at `index`, at the ship's place.
object& new_shot(world& w, int index, int category, std::uint16_t model) {
    const int n = w.allocate();
    auto& shot = w.objects[static_cast<std::size_t>(n)];
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    shot.set_state(static_cast<std::uint16_t>(ship.owner << 8 | category));
    shot.model = model;
    shot.x = shot.previous_x = ship.x;
    shot.y = shot.previous_y = ship.y;
    shot.z = shot.previous_z = ship.z;
    return shot;
}

/// Moves a new shot `ahead` units out from the ship along the given angles.
void move_out(world& w, object& shot, std::uint16_t heading, std::uint16_t pitch,
              std::uint16_t roll, std::int16_t ahead) {
    const auto at = rotate_offset(flight::matrix_from_angles(*w.env().math, heading,
                                                             static_cast<std::uint16_t>(0 - pitch),
                                                             static_cast<std::uint16_t>(0 - roll)),
                                  0, ahead, 0);
    shot.x = shot.previous_x = w16(shot.x + at.x);
    shot.y = shot.previous_y = w16(shot.y + at.y);
    shot.z = shot.previous_z = w16(shot.z + at.z);
}
} // namespace

void zeveult::spawn_encounter(world& w, int level, int) const {
    int kind;
    if (level == 1) {
        const int n = add_ship(w, stats_[mother_ship], 0, 5000, 2000);
        auto& s = w.objects[static_cast<std::size_t>(n)];
        s.heading = s.pitch = s.roll = 0;
        s.weapons = s.light;
        auto& part = add_part(w, n, 0x189, 0x5DC);
        part.turn_rate = 0xFFFF;
        part.top_speed = 200;
        part.damage_dealt = w16(0xC000);
        part.flag_36 = 1;
        kind = static_cast<std::int8_t>(w.system_number) % 6;
    } else {
        kind = w.env().rng->below(8);
    }
    if (kind < 3) {
        add_ship(w, stats_[fighter_ship], 0, 4000, 1000);
        add_ship(w, stats_[fighter_ship], 0, w16(-4000), 1000);
        if (level < 3) {
            add_ship(w, stats_[fighter_ship], 4000, 0, w16(-1000));
            add_ship(w, stats_[fighter_ship], w16(-4000), 0, w16(-1000));
        }
    } else if (kind < 6) {
        auto cruiser = [&](std::int16_t y, std::int16_t z) {
            const int n = add_ship(w, stats_[cruiser_ship], 0, y, z);
            auto& s = w.objects[static_cast<std::size_t>(n)];
            s.want_yaw = s.want_pitch = 0;
            s.heading = 0xE000;
            s.roll = 0;
            s.pitch = 0x2000;
        };
        cruiser(4000, 1000);
        if (level == 2)
            cruiser(w16(-4000), 0);
    } else {
        w.fade_stretch = 64;
        const int n = add_ship(w, stats_[fader_ship], w16(-2000), 5000, 1000);
        auto& s = w.objects[static_cast<std::size_t>(n)];
        s.heading = 0x4000;
        s.pitch = s.roll = 0;
        s.timer = 0x100;
        s.cooldown = 0xC;
        s.flag_36 = 2;
        auto& part = add_part(w, n, 0x18A, 600);
        part.part_offset = {0, w16(-760), 0x172};
        part.damage_dealt = 0;
        part.flag_36 = 3;
    }
}

void zeveult::think_fighter(world& w, int index, const senses& s) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const int target = std::max<int>(self.target, 0);
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(target)]);
    // A quarter turn to one side or the other, each way.
    auto swerve = [&] {
        self.want_yaw = w16(self.want_yaw + ((w.env().rng->next15() & 1) == 0 ? 0xC000 : 0x4000));
        self.want_pitch =
            w16(self.want_pitch + ((w.env().rng->next15() & 1) == 0 ? 0xC000 : 0x4000));
    };
    if (self.flag_36 == 0) {
        if (!s.player_firing)
            self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
        if (a.gap < 300) {
            swerve();
            self.flag_36 = 1;
        }
    } else if (self.flag_36 == 1) {
        if (a.gap > 0x145) {
            self.want_yaw = static_cast<std::int16_t>(self.heading);
            self.want_pitch = static_cast<std::int16_t>(self.pitch);
            self.flag_36 = 2;
        }
    } else if (self.flag_36 == 2) {
        self.want_yaw = w16(self.want_yaw + 0x14);
        if (a.gap > 2000)
            self.flag_36 = 0;
    }
    if (s.may_dodge || self.timer != self.damage_taken)
        swerve();
    self.timer = self.damage_taken;
    if (w.phase <= 1)
        return;
    if (!(a.gap < 800 && self.flag_36 == 0)) {
        self.cooldown = 0;
        return;
    }
    if (self.cooldown != 0) {
        --self.cooldown;
        return;
    }
    self.cooldown = w16(w.env().frame_ticks >> 1);
    w.emit(event::kind::sound, 4);
    auto& shot = new_shot(w, index, 1, 0x11);
    const auto& ship = w.objects[static_cast<std::size_t>(index)];
    move_out(w, shot, ship.heading, ship.pitch, ship.roll, ship.radius);
    shot.heading = ship.heading, shot.pitch = ship.pitch, shot.roll = ship.roll;
    shot.turn_rate = 0x7FFF;
    shot.speed = 400;
    shot.timer = w16(w.env().frame_ticks << 1);
    shot.radius = 0;
    shot.damage_dealt = 0x20;
    shot.kind = 0;
    shot.target = 0;
}

void zeveult::think_cruiser(world& w, int index, const senses& s) const {
    auto& self = w.objects[static_cast<std::size_t>(index)];
    auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (s.may_dodge)
        self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
    if (!s.player_firing)
        self.want_pitch = a.pitch_error;
    self.want_yaw = a.yaw_error;
    if (a.gap < 0x6A4 && abs16(a.yaw_error) <= 0x4000 && abs16(a.pitch_error) <= 0x4000)
        self.want_yaw = w16(a.yaw_error + (a.yaw_error < 0 ? 0x4000 : -0x4000));
    if (w.phase <= 1)
        return;
    // The first thing of the player's in reach; failing that the player's ship, if that was near
    // enough. (The aim is left where the last thing looked at put it.)
    const std::int16_t first_gap = a.gap;
    int target = -1;
    for (int i = 2; i < w.count && target < 0; ++i) {
        const auto& other = w.objects[static_cast<std::size_t>(i)];
        if (other.state() != 0 && other.category > 1 && other.owner != self.owner) {
            a = aim_at(self, other);
            if (a.gap < 0x640)
                target = i;
        }
    }
    if (target < 0 && first_gap < 2000)
        target = 0;
    if (target >= 0 && self.cooldown == 0) {
        self.cooldown = w16(w.env().frame_ticks << 4);
        auto& shot = new_shot(w, index, 2, 0x105);
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        move_out(w, shot, ship.heading, ship.pitch, ship.roll, w16(ship.radius + 100));
        shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
        shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
        shot.roll = ship.roll;
        shot.kind = 1;
        shot.target = static_cast<std::int16_t>(target);
        const bool at_player = target == 0; // (a slower, harder shot for the player's ship itself)
        shot.timer = w16(w.env().frame_ticks * (at_player ? 15 : 8));
        shot.turn_rate = at_player ? 0xA00 : 0x4000;
        shot.speed = at_player ? 120 : 180;
        shot.radius = at_player ? 0x60 : 0x30;
        shot.damage_dealt = w16(w.env().rng->below(0x40) + (at_player ? 0xC0 : 0x40));
        w.emit(event::kind::sound, 0xD);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    if (me.cooldown != 0)
        --me.cooldown;
}

void zeveult::think_fader(world& w, int index) const {
    if (w.phase <= 1)
        return;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const int frame = w.env().frame_ticks;
    const int move = w.env().move_ticks;
    self.speed = self.top_speed;
    const auto a = aim_at(self, w.objects[0]);
    if (self.mode == 0) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
    } else {
        self.want_yaw = w16(self.want_yaw + (self.want_yaw < 0 ? -1 : 1) * move * 0x14);
        if (a.gap > 0xD47)
            self.mode = 0;
    }
    const bool fitted = index + 1 < world::capacity &&
                        w.objects[static_cast<std::size_t>(index + 1)].state() == 0x1D07;
    if (!fitted && self.light != 2 && self.flag_36 < 4) {
        self.flag_36 = 4;
        self.light = 2;
    }
    switch (self.flag_36) {
    case 0:
        if (a.gap < 0x898 && abs16(a.yaw_error) < 0x500 && abs16(a.pitch_error) < 0x500) {
            self.flag_36 = 1;
            self.timer = 0;
        }
        break;
    case 1: {
        self.timer = w16(self.timer + move * 2);
        if (self.timer <= 0xFF)
            break;
        if (fitted)
            self.light = 1;
        auto& shot = new_shot(w, index, 2, 0x106);
        auto& ship = w.objects[static_cast<std::size_t>(index)];
        shot.heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
        shot.pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
        shot.roll = ship.roll;
        shot.speed = 300;
        shot.timer = w16(frame * 6);
        shot.radius = 0x14;
        shot.damage_dealt = w16(w.env().rng->below(0x80) + 200);
        shot.kind = 0;
        w.emit(event::kind::sound, 0xD);
        ship.flag_36 = 2;
        ship.timer = 0x100;
        ship.want_pitch = a.pitch_error < 0 ? w16(0x2000) : w16(-0x2000);
        ship.want_yaw = a.yaw_error < 0 ? w16(0x4000) : w16(-0x4000);
        ship.mode = 1;
        break;
    }
    case 2:
        self.timer = w16(self.timer - move * 2);
        if (self.timer < 0) {
            self.timer = 0;
            self.cooldown = w16(frame << 1);
            self.flag_36 = 3;
            self.light &= 0xFE;
        }
        break;
    case 3:
        if (fitted)
            w.fade(self.model & 1, 0);
        self.cooldown = w16(self.cooldown - 1);
        if (self.cooldown == 0)
            self.flag_36 = 0;
        break;
    case 4:
        self.timer = w16(self.timer + move * 2);
        if (self.timer > 0xFF) {
            self.flag_36 = 0;
            self.timer = 0x100;
        }
        w.fade(self.model & 1, self.timer);
        break;
    default:
        break;
    }
    if (fitted)
        w.fade(self.model & 1, self.timer);
}

void zeveult::think_mother(world& w, int index) const {
    if (w.phase != 2)
        return;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    if (index + 1 >= world::capacity ||
        w.objects[static_cast<std::size_t>(index + 1)].state() != 0x1D07) {
        self.light &= 0xFC;
        self.weapons = 0;
        self.radius = 0x240;
    }
    const int target = std::max<int>(self.target, 0);
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(target)]);
    if (self.timer != self.damage_taken) {
        auto& shot = new_shot(w, index, 1, 0x107);
        const auto& ship = w.objects[static_cast<std::size_t>(index)];
        const auto heading = static_cast<std::uint16_t>(ship.heading + a.yaw_error);
        const auto pitch = static_cast<std::uint16_t>(ship.pitch + a.pitch_error);
        move_out(w, shot, heading, pitch, ship.roll, w16(ship.radius + 100));
        shot.heading = heading;
        shot.pitch = pitch;
        shot.roll = ship.roll;
        shot.speed = 200;
        shot.timer = w16(w.env().frame_ticks * 30);
        shot.radius = 0x30;
        shot.damage_dealt = w16(ship.damage_taken - ship.timer);
        shot.turn_rate = 0x7FFF;
        shot.target = static_cast<std::int16_t>(target);
        shot.kind = 1;
        w.emit(event::kind::sound, 0xD);
    }
    auto& me = w.objects[static_cast<std::size_t>(index)];
    me.timer = me.damage_taken;
}

void zeveult::think(world& w, int index, const senses& s) const {
    switch (w.objects[static_cast<std::size_t>(index)].category) {
    case 3:
        think_fighter(w, index, s);
        break;
    case 4:
        think_cruiser(w, index, s);
        break;
    case 5:
        think_fader(w, index);
        break;
    case 6:
        think_mother(w, index);
        break;
    case 7: // (the fading ship's part does not shoot at missiles)
        if (index > 0 && w.objects[static_cast<std::size_t>(index - 1)].category != 5)
            think_turret(w, index);
        break;
    default:
        break;
    }
}

} // namespace starspeed::games::combat
