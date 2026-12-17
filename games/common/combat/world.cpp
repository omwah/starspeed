#include "games/common/combat/world.h"

#include "games/common/world/species_ids.h"

#include <algorithm>

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w(int v) {
    return static_cast<i16>(v);
}
using M = flight::flight_math;
} // namespace

weapon_stats::weapon_stats(core::byte_view data) {
    auto byte = [&](std::size_t at) -> std::uint8_t {
        return at < data.size() ? static_cast<std::uint8_t>(data[at]) : std::uint8_t{0};
    };
    for (int i = 0; i < types; ++i) {
        const auto n = static_cast<std::size_t>(i);
        damage[n] = static_cast<i16>(byte(n * 2) | byte(n * 2 + 1) << 8);
        parts[n] = byte(0x6 + n);
        guidance[n] = byte(0xa + n);
        speed[n] = byte(0xe + n);
    }
}

weapon_stats::weapon_stats(std::span<const launch_type> given) {
    count = std::min<int>(static_cast<int>(given.size()), types);
    for (int i = 0; i < count; ++i) {
        const auto n = static_cast<std::size_t>(i);
        damage[n] = static_cast<i16>(given[n].damage);
        parts[n] = static_cast<std::uint8_t>(given[n].parts);
        guidance[n] = static_cast<std::uint8_t>(given[n].guidance);
        speed[n] = given[n].speed;
        launch_at[n] = given[n].launch_at;
        eject_speed[n] = given[n].eject_speed;
        eject_frames[n] = given[n].eject_frames;
        eject_release_frames[n] = given[n].eject_release_frames;
        model[n] = given[n].model;
        top_speed[n] = given[n].top_speed;
        accel[n] = given[n].accel;
        turn_rate[n] = given[n].turn_rate;
        turn_gain[n] = given[n].turn_gain;
        steer_after[n] = given[n].steer_after;
        missile_mass[n] = given[n].missile_mass;
    }
}

int world::allocate() {
    for (int i = 0; i < capacity(); ++i) {
        if (objects[static_cast<std::size_t>(i)].state() == 0) {
            objects[static_cast<std::size_t>(i)] = object{};
            if (bumped_by == i)
                bumped_by = -1; // (a new object is not what bumped the ship)
            count = std::max(count, i + 1);
            return i;
        }
    }
    // Full: the original hands out the last slot again, whatever is in it and without clearing it,
    // so a later object overwrites an earlier one field by field. Kept for exactness, but for what
    // a game's own numbers add: the last slot's grace (it would let a ship pass through the player
    // for the frames it had left) and its mark as the last to bump the player's ship.
    const int last = capacity() - 1;
    objects[static_cast<std::size_t>(last)].grace = 0;
    if (bumped_by == last)
        bumped_by = -1;
    return last;
}

bool world::side_alive(int owner) const {
    for (int i = 0; i < count; ++i)
        if (objects[static_cast<std::size_t>(i)].state() != 0 &&
            objects[static_cast<std::size_t>(i)].owner == owner)
            return true;
    return false;
}

void world::remove(int index) {
    auto& o = objects[static_cast<std::size_t>(index)];
    if (o.state() == 0)
        return;
    if (on_remove)
        on_remove(*this, index);
    const auto old_category = o.category;
    const auto old_owner = o.owner;
    const auto hull = o.hull;
    const auto old_state = static_cast<std::uint16_t>(o.state() & 0x7FFF);
    const auto old_guidance = o.kind;
    o.set_state(0);
    if (index == viewpoint)
        bounce.frames = 0; // (a new view is not thrown about)
    if (index == viewpoint && index != 0) {
        viewpoint = 0;
        emit(event::kind::view_lost);
    }
    if (old_state == 0x102 || old_state == 0x103) {
        // A missile of the player's leaves the lists the cockpit keeps of them.
        std::erase(launched, index);
        if (old_guidance == 0)
            std::erase(unguided, index);
    }
    const bool counts = old_category > 2 && !(env_.options.parts_score_nothing && old_category == 7);
    if (counts && old_owner == env_.species)
        score += hull * env_.numbers.score_per_hull;
    // Homing weapons of the player's that were after this ship are lost with it.
    if (counts && old_owner == env_.species) {
        for (int j = 0; j < count; ++j) {
            auto& other = objects[static_cast<std::size_t>(j)];
            if (other.state() != 0 && other.category == 2 && other.owner == 1 && other.kind != 0 &&
                other.target == index)
                remove(j);
        }
    }
    if (old_category != 6 && old_owner != 1 && old_owner != 0 && !side_alive(env_.species)) {
        emit(event::kind::cleared);
        finish(phase == 3 ? message::scavenge_gone : message::scavenge_destroyed);
    }
    if (old_category == 6) {
        // The leader is gone: that ends the fight, and everything that is not the player's goes.
        if (!over)
            emit(event::kind::cleared);
        finish(message::scavenge_surrender);
        for (int pass = 0; pass < 2; ++pass)
            for (int j = 0; j < count; ++j) {
                const auto& other = objects[static_cast<std::size_t>(j)];
                if (!(other.owner & 0x80) && (other.owner & 0x7F) != 1)
                    remove(j);
            }
    }
    if (index == count - 1) {
        do {
            --count;
        } while (count > 0 && objects[static_cast<std::size_t>(count - 1)].state() == 0);
        return;
    }
    // Parts riding on the ship go with it.
    if (index + 1 < capacity() && objects[static_cast<std::size_t>(index + 1)].category == 7)
        remove(index + 1);
}

void world::finish(message text) {
    if (over)
        return;
    over = true;
    emit(event::kind::message, static_cast<int>(text));
    emit(event::kind::sound, 0x18);
    const int basis = (phase == 3 ? retreat_score : score) / env_.numbers.salvage_divisor;
    int pieces = basis > 0 ? env_.rng->below(static_cast<std::int16_t>(basis)) : 0;
    if (basis == 0)
        (void)env_.rng->next15();
    pieces += absorbed >> env_.numbers.salvage_absorbed_shift;
    pieces = std::min(pieces, basis);
    for (int i = 0; i < pieces; ++i)
        emit(event::kind::loot, salvage[env_.rng->next15() & 7]);
    phase = 0;
}

bool target_held(std::span<const object> objects, const fight_traits& traits, int species) {
    // (A ship's state: its side, which is the species' number, over the class of a ship.)
    return traits.holds_target || (traits.fading_ships_hold_target && objects.size() > 2 &&
                                   objects[2].state() == (species << 8 | 5));
}

int next_target(std::span<const object> objects, int count, int current, const fight_traits& traits,
                int species) {
    if (target_held(objects, traits, species))
        return current;
    int at = current < 0 ? 0 : current;
    for (int step = 0; step < count; ++step) {
        if (++at >= count)
            at = 0;
        const auto& o = objects[static_cast<std::size_t>(at)];
        if (o.state() != 0 && o.owner != 1 && o.category > 2 && !(o.model & 0x80))
            return at;
    }
    return -1;
}

void world::explode(int victim) {
    const int n = allocate();
    if (n < 0)
        return;
    auto& e = objects[static_cast<std::size_t>(n)];
    const auto& v = objects[static_cast<std::size_t>(victim)];
    e.set_state(0x8000);
    e.timer = w(env_.numbers.explosion_life);
    e.cooldown = 0;
    e.speed = 0;
    e.heading = static_cast<u16>(env_.rng->next15() << 1);
    e.pitch = static_cast<u16>(env_.rng->next15() << 1);
    e.x = v.x, e.y = v.y, e.z = v.z;
    e.radius = v.radius;
    emit(event::kind::sound, 9);
}

std::uint16_t world::next_explosion_model(int index) {
    auto& e = objects[static_cast<std::size_t>(index)];
    if (e.cooldown > 6)
        e.cooldown = 6;
    e.model = static_cast<u16>(e.cooldown + 6);
    ++e.cooldown;
    return e.model;
}

void world::part_follows(int index, int parent) {
    auto& o = objects[static_cast<std::size_t>(index)];
    const auto& p = objects[static_cast<std::size_t>(parent)];
    o.step = p.step;
    o.speed = p.speed;
    // (The part that is looked from, and so steered, keeps the angles it has: the blaster turret.)
    if (index == viewpoint)
        return;
    o.heading = p.heading, o.pitch = p.pitch, o.roll = p.roll;
    // A part that spins adds its rate to one angle.
    if (o.flag_36 == 0)
        o.heading = static_cast<u16>(o.heading + o.damage_dealt);
    else if (o.flag_36 == 1)
        o.pitch = static_cast<u16>(o.pitch + o.damage_dealt);
    else if (o.flag_36 == 2)
        o.roll = static_cast<u16>(o.roll + o.damage_dealt);
    // (its offset from the ship is held in the part's speed vector fields)
}

void world::move_all() {
    int parent = 0;
    for (int i = 0; i < count; ++i) {
        auto& o = objects[static_cast<std::size_t>(i)];
        if (o.state() == 0)
            continue;
        if (o.category == 7) {
            // Parts keep the ship's angles and sit at a fixed offset from it, turned with it.
            part_follows(i, parent);
            const auto& p = objects[static_cast<std::size_t>(parent)];
            const i16 vx = o.part_offset[0], vy = o.part_offset[1], vz = o.part_offset[2];
            offset rotated{vx, vy, vz};
            if (vx != 0 || vy != 0 || vz != 0) {
                const auto m =
                    flight::matrix_from_angles(*env_.math, p.heading, static_cast<u16>(0 - p.pitch),
                                               static_cast<u16>(0 - p.roll));
                rotated = rotate_offset(m, vx, vy, vz);
            }
            o.previous_x = o.x, o.previous_y = o.y, o.previous_z = o.z;
            o.x = w(p.x + rotated.x), o.y = w(p.y + rotated.y), o.z = w(p.z + rotated.z);
            continue;
        }
        const auto scaled = w(o.speed * env_.move_ticks);
        o.step = static_cast<u16>(static_cast<u16>(scaled) >> 5);
        const auto distance = static_cast<i16>(o.step);
        const auto level = M::mul(distance, env_.math->cos(o.pitch));
        o.previous_x = o.x, o.previous_y = o.y, o.previous_z = o.z;
        o.x = w(o.x + M::mul(level, env_.math->sin(o.heading)));
        o.y = w(o.y + M::mul(level, env_.math->cos(o.heading)));
        o.z = w(o.z +
                M::mul(static_cast<i16>(static_cast<u16>(scaled) >> 5), env_.math->sin(o.pitch)));
        if (i == viewpoint && bounce.frames != 0) {
            --bounce.frames;
            o.x = w(o.x + bounce.step[0]);
            o.y = w(o.y + bounce.step[1]);
            o.z = w(o.z + bounce.step[2]);
            for (std::size_t k = 0; k < 3; ++k)
                bounce.step[k] = w(bounce.step[k] - bounce.fall[k]);
        }
        parent = i;
    }
}

void world::collide(int index) {
    using M = flight::flight_math;
    auto& self = objects[static_cast<std::size_t>(index)];
    // (A craft is made all but a point while it is checked, and given its size back after.)
    if (index > 1)
        self.radius = w(env_.numbers.craft_check_radius);
    // (A craft just launched passes through the ship it left, for the frames the game gives.)
    const bool leaving = index > 1 && self.grace > 0;
    if (leaving)
        --self.grace;
    for (int i = 0; i < count; ++i) {
        const auto& other = objects[static_cast<std::size_t>(i)];
        if (i == index || other.state() == 0 || (other.owner & 0x80) || other.category == 7 ||
            self.category > other.category || (leaving && i == 0))
            continue;
        if (!paths_cross(self, other))
            continue;
        const bool rebounds = index == 0 && env_.numbers.bump_full_speed > 0;
        const auto others_boxes = env_.boxes->boxes_for(other.model, env_.species);
        if (index == 0 && env_.numbers.player_box_bumps != 0
                ? !player_touches(other, others_boxes)
                : !touches(*env_.math, *env_.trig, self, other, others_boxes,
                           env_.options.later_rounding))
            continue;
        // (How fast the two came together this frame, before the ship is put back.)
        int closing = 0;
        if (rebounds) {
            const i16 rx = w((self.x - self.previous_x) - (other.x - other.previous_x));
            const i16 ry = w((self.y - self.previous_y) - (other.y - other.previous_y));
            const i16 rz = w((self.z - self.previous_z) - (other.z - other.previous_z));
            closing = M::distance(static_cast<i16>(M::distance(rx, ry)), rz) * 32 /
                      std::max(1, env_.move_ticks);
        }
        self.x = self.previous_x, self.y = self.previous_y, self.z = self.previous_z;
        if (rebounds && other.hull > env_.numbers.halt_hull) {
            if (bump_rest == 0)
                rebound_player(i, closing);
            break;
        }
        const auto toward = aim_at(self, other);
        if (index == 0 && other.hull > env_.numbers.halt_hull) {
            if (self.speed != 0)
                hit_player(w(env_.numbers.halt_damage), toward.yaw_error, event::blow::ram);
            self.speed = 0;
            if (index == viewpoint) {
                emit(event::kind::halted);
                emit(event::kind::bumped);
                emit(event::kind::sound, 10);
            }
            break;
        }
        if (index == viewpoint && self.speed != 0) {
            if (bounce.frames == 0) {
                emit(event::kind::bumped);
                emit(event::kind::sound, 10);
                bounce.frames =
                    static_cast<std::int8_t>(env_.frame_ticks * env_.numbers.bounce_ticks);
                self.step = static_cast<u16>(static_cast<u16>(w(self.speed * env_.move_ticks)) >> 5);
                // Straight back the way it came.
                const auto heading = static_cast<u16>(self.heading + 0x8000);
                const auto distance = static_cast<i16>(self.step);
                const auto level = M::mul(distance, env_.math->cos(self.pitch));
                bounce.step = {M::mul(level, env_.math->sin(heading)), M::mul(level, env_.math->cos(heading)),
                               M::mul(distance, env_.math->sin(static_cast<u16>(self.pitch + 0x8000)))};
                for (std::size_t k = 0; k < 3; ++k)
                    bounce.fall[k] = w(bounce.step[k] / bounce.frames);
                self.speed = 0;
                self.step = 0;
                self.damage_taken =
                    w(self.damage_taken + (self.hull >> env_.numbers.bump_damage_shift));
                const i16 limit = w(self.hull * env_.numbers.damage_per_hull);
                if (w(limit - self.damage_taken) == 0 || limit < self.damage_taken) {
                    self.owner |= 0x80;
                    self.timer = w(env_.frame_ticks >> 1);
                    self.flash = static_cast<std::uint8_t>(env_.frame_ticks >> 1);
                }
            }
            break;
        }
    }
    if (index > 1)
        self.radius = self.hull;
}

bool world::player_touches(const object& other, std::span<const hit_box> boxes) const {
    const auto& self = objects[0];
    const auto mine = env_.boxes->boxes_for(self.model, env_.species);
    if (mine.empty())
        return touches(*env_.math, *env_.trig, self, other, boxes, env_.options.later_rounding);
    const auto matrix =
        flight::matrix_from_angles(*env_.math, self.heading, static_cast<u16>(0 - self.pitch),
                                   static_cast<u16>(0 - self.roll));
    for (const auto& box : mine) {
        // A chain of spheres, as large as the box is thick, along its longest side: all of them
        // inside it.
        const int size[3] = {box.dx, box.dy, box.dz};
        const int from[3] = {box.x, box.y, box.z};
        int longest = 0;
        for (int k = 1; k < 3; ++k)
            if (size[k] > size[longest])
                longest = k;
        int thin = size[longest];
        for (int k = 0; k < 3; ++k)
            thin = std::min(thin, size[k]);
        const int r = std::max(1, thin / 2);
        const int span = std::max(0, size[longest] - 2 * r);
        const int count = span == 0 ? 1 : (span + 2 * r - 1) / (2 * r) + 1;
        for (int n = 0; n < count; ++n) {
            int at[3] = {from[0] + size[0] / 2, from[1] + size[1] / 2, from[2] + size[2] / 2};
            if (count > 1)
                at[longest] = from[longest] + r + (size[longest] - 2 * r) * n / (count - 1);
            const auto off = rotate_offset(matrix, w(at[0]), w(at[1]), w(at[2]));
            object probe = self;
            probe.x = w(self.x + off.x), probe.y = w(self.y + off.y), probe.z = w(self.z + off.z);
            probe.previous_x = probe.x, probe.previous_y = probe.y, probe.previous_z = probe.z;
            probe.radius = w(r);
            if (touches(*env_.math, *env_.trig, probe, other, boxes, env_.options.later_rounding))
                return true;
        }
    }
    return false;
}

void world::rebound_player(int other_index, int closing) {
    auto& self = objects[0];
    auto& other = objects[static_cast<std::size_t>(other_index)];
    const auto& n = env_.numbers;
    bumped_by = other_index;
    bumped_frames = 0;
    bump_rest = n.bump_rest_frames;
    if (closing > 0) {
        // The cost, in proportion to how hard they met.
        const auto wide =
            static_cast<std::int64_t>(n.halt_damage) * closing / std::max(1, n.bump_full_speed);
        const int cost = static_cast<int>(std::clamp<std::int64_t>(wide, 1, 32767));
        hit_player(w(cost), aim_at(self, other).yaw_error, event::blow::ram);
    }
    // Thrown back, away from what it hit.
    const i16 dx = w(self.x - other.x), dy = w(self.y - other.y), dz = w(self.z - other.z);
    const int length = M::distance(static_cast<i16>(M::distance(dx, dy)), dz);
    // (Products in 64 bits, and what is thrown held to what a coordinate can take.)
    const auto limit = [](std::int64_t v) {
        return static_cast<int>(std::clamp<std::int64_t>(v, -32768, 32767));
    };
    const int per_frame = limit(static_cast<std::int64_t>(closing) * std::max(1, env_.move_ticks) /
                                32 * n.bump_rebound / 100);
    std::array<int, 3> away{0, 0, 0};
    if (length > 0) {
        away = {limit(static_cast<std::int64_t>(per_frame) * dx / length),
                limit(static_cast<std::int64_t>(per_frame) * dy / length),
                limit(static_cast<std::int64_t>(per_frame) * dz / length)};
    } else {
        const auto back = static_cast<u16>(self.heading + 0x8000);
        away = {M::mul(w(per_frame), env_.math->sin(back)),
                M::mul(w(per_frame), env_.math->cos(back)), 0};
    }
    const int frames = std::max(1, env_.frame_ticks * n.bounce_ticks);
    if (viewpoint == 0) {
        bounce.frames = static_cast<std::int8_t>(frames);
        for (std::size_t k = 0; k < 3; ++k) {
            bounce.step[k] = w(away[k]);
            bounce.fall[k] = w(away[k] / frames);
        }
    } else {
        // (What is flown is another craft: the ship is moved the whole way at once.)
        self.x = w(self.x + away[0] * frames / 2);
        self.y = w(self.y + away[1] * frames / 2);
        self.z = w(self.z + away[2] * frames / 2);
    }
    self.speed = w(self.speed * n.bump_keep_percent / 100);
    // The other ship is pushed straight away from the player's.
    if (length > 0 && n.bump_push_other > 0) {
        const auto push = static_cast<std::int64_t>(closing) * std::max(1, env_.move_ticks) / 32 *
                          n.bump_push_other / 100;
        other.x = w(other.x - limit(push * dx / length));
        other.y = w(other.y - limit(push * dy / length));
        other.z = w(other.z - limit(push * dz / length));
        other.previous_x = other.x, other.previous_y = other.y, other.previous_z = other.z;
    }
    // (Only what is seen from the ship hears and feels it, as the original's bump does.)
    if (viewpoint == 0) {
        emit(event::kind::bumped);
        emit(event::kind::sound, 10);
        if (self.speed == 0)
            emit(event::kind::halted);
    }
}

void world::come_home(int index) {
    auto& self = objects[static_cast<std::size_t>(index)];
    const auto& ship = objects[0];
    const int too_far = env_.numbers.come_home_distance;
    auto size = [](i16 v) { return v < 0 ? w(-v) : v; };
    if (size(w(self.x - ship.x)) < too_far && size(w(self.y - ship.y)) < too_far &&
        size(w(self.z - ship.z)) < too_far)
        return;
    const auto a = aim_at(self, ship);
    self.want_yaw = a.yaw_error;
    self.want_pitch = a.pitch_error;
}

void world::retarget_nearest(int index, std::int16_t gap) {
    using M = flight::flight_math;
    auto& self = objects[static_cast<std::size_t>(index)];
    self.target = 0;
    std::int16_t best = gap;
    for (int i = 2; i < count; ++i) {
        const auto& o = objects[static_cast<std::size_t>(i)];
        if (o.category <= 1 || o.category == 7 || o.owner != 1)
            continue;
        const i16 across = static_cast<i16>(M::distance(w(o.y - self.y), w(o.z - self.z)));
        const i16 g =
            w(static_cast<i16>(M::distance(w(o.x - self.x), across)) - o.radius - self.radius);
        if (g < best) {
            self.target = static_cast<std::int16_t>(i);
            best = g;
        }
    }
}

void world::approach_step() {
    if (!is_alien(env_.species) || !approach.target_chosen)
        return;
    if (phase == 0 && !over) {
        if (!approach.power)
            return;
        const auto refuses = approach_answer.refuses;
        if (approach.treaty) {
            emit(event::kind::message, static_cast<int>(message::treaty));
        } else if (refuses == refusal::forbids) {
            emit(event::kind::message, static_cast<int>(message::forbidden));
        } else if (refuses == refusal::forbids_second) {
            emit(event::kind::message, static_cast<int>(message::forbidden_second));
        } else {
            emit(event::kind::message, static_cast<int>(message::cease_approach));
            warning_clock =
                static_cast<std::int16_t>(env_.frame_ticks * env_.numbers.warning_ticks);
            phase = 1;
        }
    } else if (phase == 1) {
        if (!approach.power) {
            phase = 0;
            return;
        }
        if (--warning_clock == 0) {
            emit(event::kind::message, static_cast<int>(message::hostilities));
            phase = 2;
        }
    }
}

bool world::weapon_chosen(int weapon) {
    const auto rules = approach_answer;
    // (A species may take a shot as the start of it whether or not one of its ships is picked out.)
    const bool at_them = approach.target_chosen || rules.shot_counts_unseen;
    if (is_alien(env_.species) && at_them && phase < 2 && weapon < 4 && !over) {
        // (A game may let the fighter craft go from a ship that is hailed, not at war.)
        const bool hailed = approach.treaty || rules.refuses != refusal::no;
        if (weapon == 2 && hailed && env_.numbers.fighter_launch_in_hail != 0)
            return true;
        if (approach.treaty) {
            emit(event::kind::message, static_cast<int>(message::treaty));
            return false;
        }
        if (rules.refuses != refusal::no) {
            emit(event::kind::message, static_cast<int>(rules.refuses == refusal::forbids ? message::forbidden
                                                                                          : message::forbidden_second));
            if (rules.halts_throttle)
                emit(event::kind::halted);
            return false;
        }
        emit(event::kind::message, static_cast<int>(message::hostilities));
        phase = 2;
    }
    return true;
}

int world::surrender() {
    if (demand_count == -1) {
        emit(event::kind::message, static_cast<int>(message::jettison_refused));
        return -1;
    }
    if (over)
        return -1;
    over = true;
    phase = 4;
    for (int pass = 0; pass < 2; ++pass)
        for (int j = 0; j < count; ++j) {
            const auto& other = objects[static_cast<std::size_t>(j)];
            if (!(other.owner & 0x80) && (other.owner & 0x7F) != 1)
                remove(j);
        }
    emit(event::kind::surrendered, demand_count);
    return demand_count;
}

void world::begin_demand() {
    demand_count =
        (env_.rng->next15() & env_.numbers.demand_spread_mask) + env_.numbers.demand_least;
    demand_clock = env_.frame_ticks * env_.numbers.demand_first_ticks;
}

void world::tick_demand() {
    if (level <= 1)
        return;
    demand_clock = w(demand_clock - 1);
    if (demand_clock == 0) {
        ++demand_count;
        emit(event::kind::demand, demand_count);
        demand_clock = w(env_.frame_ticks * env_.numbers.demand_next_ticks);
    }
}

object world::eye_of(int i) const {
    object me = objects[static_cast<std::size_t>(i)];
    if (i != 0 || (eye_offset[0] == 0 && eye_offset[1] == 0 && eye_offset[2] == 0))
        return me;
    const auto matrix = flight::matrix_from_angles(
        *env_.math, me.heading, static_cast<u16>(0 - me.pitch), static_cast<u16>(0 - me.roll));
    const auto off = rotate_offset(matrix, eye_offset[0], eye_offset[1], eye_offset[2]);
    me.x = w(me.x + off.x), me.y = w(me.y + off.y), me.z = w(me.z + off.z);
    return me;
}

world::sighting world::in_sight(int eye) const {
    using M = flight::flight_math;
    sighting best;
    const auto me = eye_of(eye);
    auto abs16 = [](std::int16_t v) { return v < 0 ? static_cast<std::int16_t>(-v) : v; };
    for (int i = 2; i < count; ++i) {
        const auto& o = objects[static_cast<std::size_t>(i)];
        // (The ship's sights ignore the shots and missiles in the sky; a craft's do not.)
        if (o.owner == player_species || o.state() == 0 || o.owner == 0x80 || o.category == 1 ||
            (o.category == 2 && eye == 0))
            continue;
        const auto dx = w(o.x - me.x), dy = w(o.y - me.y), dz = w(o.z - me.z);
        const auto ground = static_cast<std::int16_t>(M::distance(dx, dy));
        const auto reach = static_cast<std::uint16_t>(M::distance(dz, ground));
        if (!(reach < best.reach))
            continue;
        if (abs16(w(M::heading_to(dx, dy) - static_cast<std::int16_t>(me.heading))) >=
            env_.numbers.sight_cone)
            continue;
        if (abs16(w(M::heading_to(dz, static_cast<std::int16_t>(reach)) -
                    static_cast<std::int16_t>(me.pitch))) >= env_.numbers.sight_cone)
            continue;
        best.reach = reach;
        best.gap = w(reach - o.radius);
        best.index = i;
    }
    return best;
}

void world::flee(int index, std::int16_t gap) {
    if (env_.numbers.flee_distance < gap)
        remove(index);
    if (phase != 3) {
        phase = 3;
        retreat_score = score;
    }
}

int world::launch_missile(int type, int target) {
    if (type < 0 || !env_.weapons || type >= env_.weapons->count)
        return -1;
    const auto t = static_cast<std::size_t>(type);
    const auto& ws = *env_.weapons;
    const int n = allocate();
    if (n < 0)
        return -1;
    // (The slot is taken before the cap is checked, as the original does: a refused launch leaves
    // the object count raised.)
    if (ws.guidance[t] == 0 &&
        unguided.size() >= static_cast<std::size_t>(env_.numbers.unguided_limit))
        return -1;
    auto& m = objects[static_cast<std::size_t>(n)];
    const auto& p = objects[0];
    m.want_yaw = m.want_pitch = 0;
    m.heading = p.heading, m.pitch = p.pitch, m.roll = p.roll;
    // It leaves from below the ship: a homing one close under it, the others a little further down.
    const i16 down =
        type == 1
            ? w(-env_.numbers.homing_drop)
            : w(-(env_.move_ticks * env_.numbers.launch_drop_per_tick + env_.numbers.launch_drop));
    const auto matrix = flight::matrix_from_angles(
        *env_.math, p.heading, static_cast<u16>(0 - p.pitch), static_cast<u16>(0 - p.roll));
    // (A game that gives the kind a place of its own has it start there.)
    const auto& at = ws.launch_at[t];
    const auto off = at ? rotate_offset(matrix, w((*at)[0]), w((*at)[1]), w((*at)[2]))
                        : rotate_offset(matrix, 0, 0, down);
    m.x = m.previous_x = w(p.x + off.x);
    m.y = m.previous_y = w(p.y + off.y);
    m.z = m.previous_z = w(p.z + off.z);
    m.speed = m.top_speed = ws.speed[t];
    m.weapons = ws.parts[t];
    m.damage_dealt = ws.damage[t];
    m.kind = ws.guidance[t];
    m.launch_type = static_cast<std::int8_t>(type);
    m.grace = w(env_.numbers.launch_grace_frames);
    m.radius = m.hull = w(env_.numbers.missile_radius);
    if (m.damage_dealt == 0) {
        m.set_state(0x103);
        m.model = 0;
    } else {
        m.set_state(0x102);
        m.model = 2;
        m.hull = w(env_.numbers.armed_missile_hull);
    }
    m.target = static_cast<std::int16_t>(target);
    m.turn_rate = static_cast<u16>(env_.numbers.missile_turn_rate);
    m.timer = -1;
    if (m.kind == 0)
        unguided.push_back(n);
    if (launched.size() < static_cast<std::size_t>(env_.numbers.launched_limit))
        launched.push_back(n);
    emit(event::kind::sound, 5);
    return n;
}

int world::launch_pod() {
    const int n = allocate();
    if (n < 0)
        return -1;
    auto& m = objects[static_cast<std::size_t>(n)];
    const auto& p = objects[0];
    m.want_yaw = m.want_pitch = 0;
    m.heading = p.heading, m.pitch = p.pitch, m.roll = p.roll;
    const auto matrix = flight::matrix_from_angles(
        *env_.math, p.heading, static_cast<u16>(0 - p.pitch), static_cast<u16>(0 - p.roll));
    const auto off = rotate_offset(
        matrix, 0, 0,
        w(-(env_.move_ticks * env_.numbers.launch_drop_per_tick + env_.numbers.launch_drop)));
    m.x = m.previous_x = w(p.x + off.x);
    m.y = m.previous_y = w(p.y + off.y);
    m.z = m.previous_z = w(p.z + off.z);
    m.speed = m.top_speed = w(env_.numbers.pod_speed);
    m.radius = m.hull = w(env_.numbers.pod_radius);
    m.model = 0;
    m.set_state(0x104);
    m.timer = static_cast<std::int16_t>(env_.frame_ticks * env_.numbers.pod_ticks);
    emit(event::kind::sound, 5);
    return n;
}

int world::launch_probe() {
    const int n = allocate();
    if (n < 0)
        return -1;
    // (Where one probe is out at a time, a refused one's place stays counted, as with a refused missile.)
    if (env_.options.one_probe_at_a_time && probe_out)
        return -1;
    probe_out = env_.options.one_probe_at_a_time;
    auto& m = objects[static_cast<std::size_t>(n)];
    const auto& p = objects[0];
    m.want_yaw = m.want_pitch = 0;
    m.heading = p.heading, m.pitch = p.pitch, m.roll = p.roll;
    const auto matrix = flight::matrix_from_angles(
        *env_.math, p.heading, static_cast<u16>(0 - p.pitch), static_cast<u16>(0 - p.roll));
    const auto off = rotate_offset(matrix, 0, 0, w(-env_.numbers.probe_drop));
    m.x = m.previous_x = w(p.x + off.x);
    m.y = m.previous_y = w(p.y + off.y);
    m.z = m.previous_z = w(p.z + off.z);
    m.speed = m.top_speed = w(env_.numbers.probe_speed);
    m.radius = m.hull = w(env_.numbers.probe_radius);
    m.model = 13;
    m.set_state(0x104);
    m.timer = static_cast<std::int16_t>(env_.frame_ticks * env_.numbers.probe_ticks);
    emit(event::kind::sound, 5);
    return n;
}

int world::fire_main_gun(int damage) {
    const int n = allocate();
    if (n < 0)
        return -1;
    // (Held by a beam, nothing is made of the shot; its place stays counted.)
    if (held)
        return -1;
    auto& b = objects[static_cast<std::size_t>(n)];
    const auto& p = objects[0];
    b.heading = p.heading, b.pitch = p.pitch, b.roll = p.roll;
    const auto matrix = flight::matrix_from_angles(
        *env_.math, p.heading, static_cast<u16>(0 - p.pitch), static_cast<u16>(0 - p.roll));
    // (The bolt starts ahead of the eye, in the sight line.)
    // (An eye far ahead and a long reach would wrap round to behind the ship: they stop at the
    // farthest a place can be.)
    const auto ahead =
        static_cast<i16>(std::clamp(eye_offset[1] + env_.numbers.gun_ahead, -32768, 32767));
    const auto off = rotate_offset(matrix, eye_offset[0], ahead, eye_offset[2]);
    b.x = b.previous_x = w(p.x + off.x);
    b.y = b.previous_y = w(p.y + off.y);
    b.z = b.previous_z = w(p.z + off.z);
    b.set_state(0x101);
    b.model = 4;
    b.kind = 0;
    b.speed = w(env_.numbers.gun_speed);
    b.damage_dealt = w(damage);
    b.radius = w(env_.numbers.gun_radius);
    b.timer = w(env_.frame_ticks * env_.numbers.gun_life_ticks);
    fired_now = true;
    alarm_frames = env_.frame_ticks * env_.numbers.gun_alarm_ticks;
    emit(event::kind::sound, 6);
    return n;
}

void world::fire_cannon(int index, int side, int range, bool heavy) {
    const int n =
        fire_bolt(index, side, range,
                  w(heavy ? env_.numbers.heavy_cannon_damage : env_.numbers.cannon_damage),
                  w(env_.frame_ticks + env_.numbers.cannon_life_extra));
    if (n < 0 || !env_.options.turned_cannon_bolts)
        return;
    // The lower pair's bolts are turned a quarter over, and the heavy barrels make a bolt of their own, turned a
    // quarter again.
    auto& s = objects[static_cast<std::size_t>(n)];
    if (heavy) {
        s.model = 0x11;
        s.roll = static_cast<u16>(s.roll + 0x4000);
    }
    if (side & 2)
        s.roll = static_cast<u16>(s.roll + 0x4000);
}

void world::fire_blasters(int index, int count, int range) {
    for (int side = 0; side < count; ++side)
        fire_bolt(index, side, range, w(env_.numbers.blaster_damage),
                  w(env_.frame_ticks + env_.numbers.blaster_life_extra));
}

int world::fire_bolt(int index, int side, int range, std::int16_t damage, std::int16_t life) {
    const int n = allocate();
    if (n < 0)
        return -1;
    auto& s = objects[static_cast<std::size_t>(n)];
    const auto& p = objects[static_cast<std::size_t>(index)];
    s.set_state(0x101);
    s.model = 3;
    s.heading = p.heading, s.pitch = p.pitch, s.roll = p.roll;
    s.speed = w(env_.numbers.bolt_speed);
    s.turn_rate = static_cast<u16>(env_.numbers.bolt_turn_rate);
    s.timer = life;
    s.radius = w(env_.numbers.bolt_radius);
    s.damage_dealt = damage;
    s.kind = 0;
    const i16 lateral = (side & 1) == 0 ? w(env_.numbers.bolt_side) : w(-env_.numbers.bolt_side);
    // The craft's own axes, from its angles.
    const auto m = flight::matrix_from_angles(*env_.math, p.heading, static_cast<u16>(0 - p.pitch),
                                              static_cast<u16>(0 - p.roll));
    i16 ox, oy, oz;
    if ((side & 2) == 0) {
        ox = M::mul(lateral, m[0]), oy = M::mul(lateral, m[6]), oz = M::mul(lateral, m[3]);
    } else {
        ox = M::mul(lateral, m[1]), oy = M::mul(lateral, m[7]), oz = M::mul(lateral, m[4]);
    }
    s.x = w(p.x + ox), s.y = w(p.y + oy), s.z = w(p.z + oz);
    s.previous_x = s.x, s.previous_y = s.y, s.previous_z = s.z;
    // Aim so the bolt crosses the line of fire `range` units ahead of the ship.
    range = std::min(range, env_.numbers.bolt_range);
    const i16 ground = M::mul(w(range), env_.math->cos(p.pitch));
    const i16 tx = w(M::mul(ground, env_.math->sin(p.heading)) - ox);
    const i16 ty = w(M::mul(ground, env_.math->cos(p.heading)) - oy);
    const i16 tz = w(M::mul(w(range), env_.math->sin(p.pitch)) - oz);
    const i16 level = static_cast<i16>(M::distance(tx, ty));
    s.heading = static_cast<u16>(s.heading + (M::heading_to(tx, ty) - static_cast<i16>(s.heading)));
    s.pitch = static_cast<u16>(s.pitch + (M::heading_to(tz, level) - static_cast<i16>(s.pitch)));
    emit(event::kind::sound, 3);
    return n;
}

int world::take_back_unguided(std::array<int, weapon_stats::types>* by_type) {
    // (The newest first, as the original does.)
    int taken = 0;
    for (int k = static_cast<int>(unguided.size()) - 1; k >= 0; --k) {
        if (k >= static_cast<int>(unguided.size()))
            continue;
        const int kind =
            objects[static_cast<std::size_t>(unguided[static_cast<std::size_t>(k)])].launch_type;
        if (by_type && kind >= 0 && kind < weapon_stats::types)
            ++(*by_type)[static_cast<std::size_t>(kind)];
        remove(unguided[static_cast<std::size_t>(k)]);
        ++taken;
    }
    return taken;
}

std::int16_t player_damage_unit(int cluster, std::int64_t score) {
    if (cluster >= 2)
        return 0x40;
    // (The time as the original holds it: 32 bits, of which a negative one counts by its low half as it stands.)
    const auto whole = static_cast<std::int32_t>(score);
    auto t = static_cast<std::uint16_t>(whole);
    if (whole >= 0 && whole > 0x1555)
        t = 0x1555;
    const auto three_quarters = static_cast<std::uint16_t>(t - (static_cast<std::int16_t>(t) >> 2));
    return static_cast<std::int16_t>(0xC0 - (static_cast<std::int16_t>(three_quarters) >> 5));
}

void world::hit_player(std::int16_t damage, std::int16_t from, event::blow how) {
    const auto struck = events.size();
    emit(event::kind::player_struck, damage);
    const auto roll = static_cast<std::uint8_t>(env_.rng->next15());
    // (The size of the angle in 16 bits, as the original takes it: dead astern, -0x8000, counts as ahead.)
    const int shield = w(from < 0 ? -from : from) < 0x4000 ? shield_front : shield_back;
    events[struck].other = event::struck(how, shield > (roll & 7));
    if (shield > (roll & 7))
        return; // the shields took it
    auto& p = objects[0];
    p.damage_taken = w(p.damage_taken + damage);
    if (p.damage_taken >= damage_unit) {
        emit(event::kind::player_hit, p.damage_taken / damage_unit);
        p.damage_taken = w(p.damage_taken % damage_unit);
    }
}

void world::shot_step(int index) {
    auto& self = objects[static_cast<std::size_t>(index)];
    // The player's record is made small while enemy shots are checked against it.
    const bool enemy_shot = self.owner != 1 && self.category == 2;
    const auto player_radius = objects[0].radius;
    if (enemy_shot)
        objects[0].radius = w(env_.numbers.player_struck_radius);
    if (self.kind != 0) {
        const auto a =
            aim_at(self, objects[static_cast<std::size_t>(std::max<int>(self.target, 0))]);
        self.want_pitch = a.pitch_error;
        self.want_yaw = a.yaw_error;
    }
    bool stop = false;
    for (int i = 0; i < count && !stop; ++i) {
        auto& other = objects[static_cast<std::size_t>(i)];
        if (other.state() == 0 || i == index || (other.owner & 0x80) || other.category == 1 ||
            other.owner == self.owner)
            continue;
        if (!paths_cross(self, other))
            continue;
        const auto boxes = env_.boxes->boxes_for(other.model, env_.species);
        if (!touches(*env_.math, *env_.trig, self, other, boxes, env_.options.later_rounding))
            continue;
        self.timer = 1;
        if (i == 0) {
            const auto from =
                w(M::heading_to(w(self.previous_x - other.x), w(self.previous_y - other.y)) -
                  static_cast<i16>(other.heading));
            hit_player(self.damage_dealt, from,
                       self.category == 1 ? event::blow::bolt : event::blow::missile);
        } else if (i > 1) {
            const bool damageable = other.weapons == 0 || other.owner == 1 || self.category != 1;
            if (damageable) {
                if (index == viewpoint && self.category == 2) {
                    // The missile the player is flying has hit: the view goes back to the ship.
                    last_struck = viewpoint;
                    viewpoint = 0;
                    bounce.frames = 0;
                    emit(event::kind::missile_struck);
                }
                other.damage_taken = w(other.damage_taken + self.damage_dealt);
                const i16 limit = w(other.hull * env_.numbers.damage_per_hull);
                const bool gone = w(limit - other.damage_taken) == 0 || limit < other.damage_taken;
                if (gone && i == viewpoint) {
                    // What the player is flying blows up around the view before it goes.
                    other.owner |= 0x80;
                    other.timer = w(env_.frame_ticks);
                    other.flash = static_cast<std::uint8_t>(env_.frame_ticks);
                } else if (gone) {
                    explode(i);
                    emit_destroyed(i);
                    if (other.category != 7) {
                        remove(i);
                        stop = true; // nothing else is checked this frame
                    } else {
                        other.owner |= 0x80;
                    }
                } else if (self.state() == 0x101) {
                    if (env_.numbers.heavy_hit < self.damage_dealt) {
                        other.flash = static_cast<std::uint8_t>(env_.frame_ticks >> 1);
                    } else if (other.hull < env_.numbers.armour_hull) {
                        // A glancing hit turns the bolt into a spark that tumbles away.
                        self.set_state(0x8001);
                        self.model = 5;
                        self.timer = w(env_.numbers.spark_life);
                        self.speed = w(env_.numbers.spark_speed);
                        self.heading = static_cast<u16>(env_.rng->next15() << 1);
                        self.pitch = static_cast<u16>(env_.rng->next15() << 1);
                        self.roll = static_cast<u16>(env_.rng->next15() << 1);
                        emit(event::kind::sound, 0xc);
                    } else {
                        other.damage_taken =
                            w(other.damage_taken - self.damage_dealt); // armour: no damage
                    }
                } else if (self.state() == 0x102) {
                    explode(index); // a missile bursts on what it does not destroy
                    stop = true;
                }
            } else {
                other.flash = static_cast<std::uint8_t>(-env_.frame_ticks >> 1);
            }
        }
    }
    // The shot's life runs out.
    --self.timer;
    if (self.timer == 0)
        remove(index);
    (void)player_radius;
    objects[0].radius = w(env_.numbers.player_radius); // the player's ship is full size again
}

void world::think_all() {
    clear_lights();
    if (bump_rest > 0)
        --bump_rest;
    if (bumped_frames < 1000)
        ++bumped_frames;
    for (int i = 0; i < count; ++i) {
        auto& o = objects[static_cast<std::size_t>(i)];
        // (Every eighth beat the player's own craft see how far they have gone.)
        if (beat != 0xFFFF && (beat & 7) == 0 && o.owner == 1 && o.category > 1 && i > 1)
            come_home(i);
        if (o.state() == 0)
            continue;
        if (!(o.owner & 0x80)) {
            if (o.category < 3 && o.category != 0) {
                shot_step(i);
            } else if (o.category >= 3 && o.owner >= 2 && enemy_ai) {
                enemy_ai(*this, i);
            } else if (o.category == 4 && o.owner == 1) {
                // The escape pod: when its time runs out the way home begins.
                if (--o.timer == 0) {
                    if (o.model == 13) {
                        probe_out = false;
                        emit(event::kind::probe_ready, i);
                        remove(i);
                    } else {
                        emit(event::kind::pod_ready, i);
                    }
                }
            } else if (o.owner == 1 && o.category > 2) {
                collide(i);
            }
        } else {
            // Being destroyed: the explosion counts down and goes.
            --o.timer;
            if (o.timer == 0)
                remove(i);
        }
        auto& after = objects[static_cast<std::size_t>(i)];
        if (after.state() != 0)
            steer(after, w(env_.frame_ticks));
    }
}

/// The player's own two records, as the flight set-up creates them.
void spawn_player(world& w) {
    w.objects.assign(w.objects.size(), object{});
    w.count = 0;
    int n = w.allocate();
    auto& p = w.objects[static_cast<std::size_t>(n)];
    p.model = 1;
    p.set_state(0x105);
    const auto& numbers = w.env().numbers;
    p.radius = static_cast<i16>(numbers.player_radius);
    p.hull = static_cast<i16>(numbers.player_hull);
    p.turn_rate = static_cast<u16>(numbers.player_turn_rate);
    p.top_speed = static_cast<i16>(numbers.player_top_speed);
    n = w.allocate();
    auto& cockpit = w.objects[static_cast<std::size_t>(n)];
    cockpit.turn_rate = static_cast<u16>(numbers.cockpit_turn_rate);
    cockpit.model = 0x80;
    cockpit.set_state(0x107);
}

} // namespace starspeed::games::combat
