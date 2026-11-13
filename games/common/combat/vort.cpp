#include "games/common/combat/vort.h"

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

int vort::spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0x1203);
    s.model = 0x100;
    s.top_speed = 0x78;
    s.turn_rate = 0x2400;
    s.hull = 0x19;
    s.radius = 0x40;
    s.target = 0;
    s.heading = 0x8000;
    s.roll = s.pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

int vort::spawn_gunship(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                        std::uint16_t heading) const {
    const int n = w.allocate();
    auto& s = w.objects[static_cast<std::size_t>(n)];
    s.set_state(0x1205);
    s.model = 0x102;
    s.top_speed = 0x1E;
    s.turn_rate = 0xC00;
    s.radius = 400;
    s.hull = 400;
    s.target = 0;
    s.heading = heading;
    s.roll = s.pitch = 0;
    s.x = s.previous_x = x;
    s.y = s.previous_y = y;
    s.z = s.previous_z = z;
    return n;
}

void vort::spawn_encounter(world& w, int level, int) const {
    if (level < 0)
        return;
    if (level < 2) {
        spawn_gunship(w, w16(-1000), 0x1518, 0, 0x3000);
        spawn_gunship(w, 1000, 6000, 0, 0xD000);
        spawn_fighter(w, 0, 0x1518, w16(-750));
        spawn_fighter(w, 0, 6000, 0x2EE);
    } else if (level == 2) {
        spawn_fighter(w, w16(-750), 0x1518, 0);
        spawn_fighter(w, 0x2EE, 6000, 0);
        spawn_gunship(w, 0, 6000, 1000, 0x3000);
        w.begin_demand();
    } else if (level == 3) {
        spawn_fighter(w, 0, 0x12C0, 0x2EE);
        spawn_fighter(w, 0, 0x1450, w16(-750));
        spawn_fighter(w, w16(-750), 0x15E0, 0);
        spawn_fighter(w, 0x2EE, 6000, 0);
        w.begin_demand();
    }
}

void vort::think(world& w, int index, const senses& s) const {
    const auto category = w.objects[static_cast<std::size_t>(index)].category;
    if (category == 3)
        think_fighter(w, index);
    else if (category == 5)
        think_gunship(w, index, s);
}

void vort::think_fighter(world& w, int index) const {
    if (w.phase != 2)
        return;
    const int frame = w.env().frame_ticks;
    if (index == 2)
        w.tick_demand();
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
    for (int j = 0; j < w.count; ++j) {
        const auto& other = w.objects[static_cast<std::size_t>(j)];
        if (other.state() == 0 || other.category < 2 || other.owner == self.owner)
            continue;
        const auto b = aim_at(self, other);
        if (b.gap > 299 || abs16(b.yaw_error) > 0xFFF || abs16(b.pitch_error) > 0xFFF)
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
        shot.speed = 400;
        shot.timer = w16(frame);
        shot.radius = 4;
        shot.damage_dealt = 0x10;
        w.emit(event::kind::sound, 4);
        return;
    }
}

void vort::think_gunship(world& w, int index, const senses& s) const {
    if (w.phase != 2)
        return;
    const int frame = w.env().frame_ticks;
    auto& self = w.objects[static_cast<std::size_t>(index)];
    const auto a = aim_at(self, w.objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
    if (self.mode == 0) {
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
    } else if (self.mode == 2 && !s.player_firing) {
        self.mode = 0;
    }
    if (a.gap < 2000 && abs16(a.yaw_error) < 0xAAB && abs16(a.pitch_error) < 0xAAB) {
        self.speed = 0;
        if (self.cooldown == 0) {
            self.cooldown = w16(frame * 10);
            const auto m = flight::matrix_from_angles(*w.env().math, self.heading,
                                                      static_cast<u16>(0 - self.pitch),
                                                      static_cast<u16>(0 - self.roll));
            const auto at = rotate_offset(m, 0, w16(self.radius + 100), w16(-0x60));
            const int n = w.allocate();
            auto& missile = w.objects[static_cast<std::size_t>(n)];
            const auto& ship = w.objects[static_cast<std::size_t>(index)];
            missile.set_state(static_cast<u16>(ship.owner << 8 | 2));
            missile.model = 0x103;
            missile.x = missile.previous_x = w16(ship.x + at.x);
            missile.y = missile.previous_y = w16(ship.y + at.y);
            missile.z = missile.previous_z = w16(ship.z + at.z);
            missile.heading = static_cast<u16>(ship.heading + a.yaw_error);
            missile.pitch = static_cast<u16>(ship.pitch + a.pitch_error);
            missile.roll = ship.roll;
            missile.speed = 0x96;
            missile.timer = w16(frame * 7);
            missile.radius = 0x30;
            missile.damage_dealt = 0x100;
            w.emit(event::kind::sound, 0xD);
        }
    } else {
        self.speed = self.top_speed;
        if (s.may_dodge && a.gap < 2000) {
            self.want_pitch = (w.env().rng->next15() & 1) == 0 ? w16(0xD000) : w16(0x3000);
            self.want_yaw = 0;
            self.mode = 2;
        }
    }
    auto& after = w.objects[static_cast<std::size_t>(index)];
    if (after.cooldown != 0)
        --after.cooldown;
}

} // namespace starspeed::games::combat
