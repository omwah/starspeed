#include "games/common/combat/species_kit.h"
#include "games/common/combat/enemy_species.h"

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
} // namespace

void think_turret(world& w, int index) {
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
    // (A ray on what the player flies is seen and heard.)
    const bool on_us = missile == w.viewpoint;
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
        if (on_us) {
            w.ray = world::ray_struck;
            w.emit(event::kind::sound, 4);
        }
    } else if (on_us && !w.ray) {
        w.ray = index;
        w.emit(event::kind::sound, 4);
    }
}

} // namespace starspeed::games::combat
