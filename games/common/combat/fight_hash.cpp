#include "games/common/combat/fight_hash.h"

#include "core/fnv.h"

#include <cstddef>
#include <cstdint>

namespace starspeed::games::combat {

namespace {

/// Adds a signed or unsigned number of any size as eight bytes.
template <class T> void add(core::fnv1a& hash, T value) {
    hash.add_number(static_cast<std::uint64_t>(static_cast<std::int64_t>(value)));
}

/// Adds every field of an object, in the order they are declared.
void add_object(core::fnv1a& h, const object& o) {
    add(h, o.model);
    add(h, o.x), add(h, o.y), add(h, o.z);
    add(h, o.previous_x), add(h, o.previous_y), add(h, o.previous_z);
    add(h, o.step);
    add(h, o.heading), add(h, o.pitch), add(h, o.roll);
    add(h, o.speed);
    add(h, o.want_yaw), add(h, o.want_pitch);
    add(h, o.turn_rate);
    add(h, o.top_speed);
    add(h, o.timer), add(h, o.cooldown), add(h, o.radius);
    add(h, o.damage_taken), add(h, o.damage_dealt), add(h, o.hull);
    add(h, o.target);
    add(h, o.category), add(h, o.owner);
    add(h, o.flag_36), add(h, o.mode), add(h, o.light), add(h, o.flash), add(h, o.weapons),
        add(h, o.kind);
    add(h, o.launch_type);
    add(h, o.grace);
    for (const auto part : o.part_offset)
        add(h, part);
}

} // namespace

std::uint64_t hash_of(const world& w) {
    core::fnv1a h;
    add(h, w.count), add(h, w.phase), add(h, w.viewpoint), add(h, w.score);
    add(h, w.bumped_by), add(h, w.bumped_frames), add(h, w.bump_rest);
    add(h, w.bounce.frames);
    for (const auto v : w.bounce.step)
        add(h, v);
    for (const auto v : w.bounce.fall)
        add(h, v);
    for (int i = 0; i < w.count && i < w.capacity(); ++i)
        add_object(h, w.objects[static_cast<std::size_t>(i)]);
    return h.value();
}

} // namespace starspeed::games::combat
