#pragma once
// A pilot for the tests of The Long Ebb: it flies the tug through a cockpit's fight with the keys a
// player has, turns to the ship that is nearest its sights, leads it and fires, and records how the
// fight went. The pacing test and the timing test fly their fights with it. It reads the fight
// through the screen's `sim()`, whatever world the fight is flown in; the helpers below that set a
// fight up move the bodies of the wide world (the game's fights are flown there).
//
// Set EBB_PACING_TRACE to `from:to:every` (in ticks) to have the fight's objects written to stderr.
#include "games/common/combat/combat.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/combat/wide/wide_math.h"
#include "games/common/combat/world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <stdexcept>
#include <vector>

namespace long_ebb_tests {

using namespace starspeed;

/// The ticks in a second of the game's clock.
inline constexpr int ticks_a_second = 70;
/// The most a fight is let run before it is called stuck: three minutes.
inline constexpr int give_up_ticks = 180 * ticks_a_second;
/// The gap within which the pilot fires, for a fight at a pace of 100.
inline constexpr int firing_gap = 4500;

/// What one fight came to.
struct fight_record {
    int species = 0, level = 0;
    std::uint32_t seed = 0;
    bool won = false;       ///< the fleet was cleared or ran
    bool timed_out = false; ///< still going when the pilot gave up
    int ticks = 0;          ///< from the first tick the pilot flew to the end of the fight
    int shots = 0;          ///< shots of the main gun
    int enemy_shots = 0;    ///< bolts the fleet fired
    int hits = 0;           ///< points of damage that reached the ship
    int parts_lost = 0;     ///< working parts of the ship that were broken or upset
    int hull_lost = 0;      ///< percent of the hull worn away
    bool exploded = false;  ///< the hull was worn to nothing: the pilot stops as the tug breaks up
    int ships = 0;          ///< ships of the fleet at the start
    int closest = 1 << 30;  ///< the least gap between a ship of the fleet and the tug
    std::vector<int> kills; ///< the tick each ship of the fleet was gone at
    int first_hit = -1;     ///< the tick the first damage reached the ship (-1: none did)
    int contacts = 0;       ///< hulls of the fleet that met the tug, a window of 30 frames apart
    /// The most any ship of the fleet turned its heading in one frame, as a share of what its
    /// `turn_rate` allows a frame (the rate over the world's `frame_ticks`; frames of a bump left
    /// out: a blow turns a ship of itself).
    double heading_share = 0;
    /// The most a ship of the fleet banked, in 16-bit angle units.
    int most_bank = 0;
    double seconds() const { return static_cast<double>(ticks) / ticks_a_second; }
    double first_hit_seconds() const { return static_cast<double>(first_hit) / ticks_a_second; }
};

/// The working parts of the ship's bays.
inline int working_parts(const games::combat::ship_model& ship) {
    int working = 0;
    for (int bay = 0; bay < ship.bay_count(); ++bay)
        for (int socket = 0; socket < ship.socket_count(bay); ++socket)
            working += ship.is_fitted(bay, socket) && ship.is_working(bay, socket);
    return working;
}

/// Whether the object is a ship of an enemy fleet.
inline bool is_enemy_ship(const games::combat::sim_object& o) {
    return o.category == 5 && o.owner >= 2 && o.owner < 0x80;
}

/// The wide world of the fight the cockpit holds, for a test that sets a fight up by moving its
/// bodies (the screen itself only reads it). Throws `std::logic_error` for a flat fight.
inline games::combat::wide::wide_world&
wide_world_of(const games::screens::combat_screen& cockpit) {
    const auto* const wide = cockpit.sim().wide();
    if (!wide)
        throw std::logic_error("the fight is not flown in the wide world");
    return const_cast<games::combat::wide::wide_world&>(wide->world_ref());
}

/// Fine units to a whole unit in the wide world.
inline constexpr int fine_units = 256;

/// Puts the body at `i` at a place (whole units), where it was a frame ago too, with no drift.
inline void put_body(games::combat::wide::wide_world& world, int i, int x, int y, int z) {
    auto& b = world.bodies[static_cast<std::size_t>(i)];
    b.at = b.previous = {x * fine_units, y * fine_units, z * fine_units};
    b.drift = {};
}

/// Turns the body at `i` to three 16-bit angles, with no spin.
inline void turn_body(games::combat::wide::wide_world& world, int i, int heading, int pitch,
                      int roll) {
    auto& b = world.bodies[static_cast<std::size_t>(i)];
    const auto wide = [](int a) { return static_cast<std::uint32_t>(a & 0xFFFF) << 16; };
    b.set_angles(wide(heading), wide(pitch), wide(roll));
    b.spin = {};
}

/// Whether the tick is one to trace: EBB_PACING_TRACE is `from:to:every` in ticks.
inline bool tracing(int tick) {
    const char* const text = std::getenv("EBB_PACING_TRACE");
    int from = 0, to = 0, every = 0;
    return text && std::sscanf(text, "%d:%d:%d", &from, &to, &every) == 3 && tick >= from &&
           tick < to && tick % every == 0;
}

/// Writes the fight's objects to stderr: each ship's place, how it sees the tug and how the tug
/// sees it.
inline void trace(const games::combat::fight_sim& sim, int tick) {
    const auto me = sim.at(0);
    std::fprintf(stderr, "t%d tug heading %u pitch %u roll %u at %d %d %d\n", tick, me.heading,
                 me.pitch, me.roll, me.x, me.y, me.z);
    for (int i = 2; i < sim.count(); ++i) {
        const auto o = sim.at(i);
        if (o.state() == 0)
            continue;
        const auto seen = sim.aim(0, i);
        const auto sees = sim.aim(i, 0);
        std::fprintf(stderr,
                     "   #%d state %x owner %d at %d %d %d hull %d damage %d, tug sees yaw %d "
                     "pitch %d gap %d; it sees yaw %d pitch %d, speed %d\n",
                     i, o.state(), o.owner, o.x, o.y, o.z, o.hull, o.damage_taken, seen.yaw_error,
                     seen.pitch_error, seen.gap, sees.yaw_error, sees.pitch_error, o.speed);
    }
}

/// The key to hold for the turn the tug still has to make toward the target, if any: the axis that
/// is further off goes first, as one steering key is taken a frame.
inline const char* steering_key(int yaw, int pitch, int centre) {
    const bool yaw_off = std::abs(yaw) > centre, pitch_off = std::abs(pitch) > centre;
    if (yaw_off && (!pitch_off || std::abs(yaw) >= 2 * std::abs(pitch)))
        return yaw > 0 ? "key:right" : "key:left";
    if (pitch_off)
        return pitch > 0 ? "key:up" : "key:down";
    return nullptr;
}

/// How the tug's eye sees the ship at `target` where it will be `frames` frames on if it goes on
/// as it went in the last frame: the turns to make toward that place about the tug's own axes (in
/// the wide world, from its attitude; in the original games' world, from its heading and pitch, as
/// that world aims), and the offset and gap of the place ahead.
inline games::combat::sim_aim led_aim(const games::combat::fight_sim& sim, int target,
                                      double frames) {
    const auto now = sim.aim_from_eye(0, target);
    const auto tug = sim.at(0), ship = sim.at(target);
    const double ahead[3] = {now.dx + (ship.x - ship.previous_x) * frames,
                             now.dy + (ship.y - ship.previous_y) * frames,
                             now.dz + (ship.z - ship.previous_z) * frames};
    auto out = now;
    if (const auto* const wide = sim.wide()) {
        namespace w = games::combat::wide;
        const w::vec64 d{std::llround(ahead[0] * fine_units), std::llround(ahead[1] * fine_units),
                         std::llround(ahead[2] * fine_units)};
        const auto local = w::unrotate(wide->world_ref().bodies[0].facing, d);
        const auto signed16 = [](w::angle a) {
            return static_cast<std::int16_t>(static_cast<std::uint16_t>((a + 0x8000u) >> 16));
        };
        const auto ground = static_cast<std::int64_t>(
            w::isqrt64(static_cast<std::uint64_t>(local.x * local.x + local.y * local.y)));
        out.yaw_error = signed16(w::atan2_turn(local.y, local.x));
        out.pitch_error = signed16(w::atan2_turn(ground, local.z));
    } else {
        games::combat::object from, there;
        from.heading = tug.heading, from.pitch = tug.pitch;
        there.x = static_cast<std::int16_t>(std::lround(ahead[0]));
        there.y = static_cast<std::int16_t>(std::lround(ahead[1]));
        there.z = static_cast<std::int16_t>(std::lround(ahead[2]));
        const auto a = games::combat::aim_at(from, there);
        out.yaw_error = a.yaw_error, out.pitch_error = a.pitch_error;
    }
    out.dx = static_cast<std::int32_t>(std::lround(ahead[0]));
    out.dy = static_cast<std::int32_t>(std::lround(ahead[1]));
    out.dz = static_cast<std::int32_t>(std::lround(ahead[2]));
    out.gap = static_cast<std::int32_t>(
                  std::lround(std::hypot(std::hypot(ahead[0], ahead[1]), ahead[2]))) -
              ship.radius - tug.radius;
    return out;
}

/// Flies the fight that `cockpit` holds, which is on top of the session and has begun, until it
/// ends or the pilot gives up (three minutes). The tug stands still. Every frame the pilot picks
/// the ship nearest the sights (one with its nose on the tug counts as nearer), aims where it will
/// be when a bolt gets there, turns until it is in the middle of the sights, and holds the fire key
/// down while it is near enough for the shot to hit. `before_tick`, when given, is called with the
/// tick's number before each tick (a test may use it to make the cockpit leave). If the cockpit is
/// gone after a tick the pilot stops at once and reports what it had read before. The seed sets how
/// long the pilot takes to react (up to two seconds) and how true the aim must be before the gun
/// fires.
inline fight_record fly_cockpit(games::headless_run& walk, games::screens::combat_screen* cockpit,
                                int species, int level, std::uint32_t seed,
                                const std::function<void(int)>& before_tick = {}) {
    fight_record out;
    out.species = species, out.level = level, out.seed = seed;
    const auto watching = cockpit->watch();
    const auto& sim = cockpit->sim();
    // What the pilot knows of the fight's numbers: how many units a bolt of the gun flies in one
    // frame (a speed of 8 is a unit a frame of four ticks), and how near it fires from (the fight's
    // pace takes both further).
    const auto* const flown = sim.wide();
    const double gun_units_a_frame =
        flown ? flown->world_ref().env().numbers.gun_speed / 8.0 : 100.0;
    const int fire_within =
        flown ? firing_gap * flown->world_ref().numbers().pace_percent / 100 : firing_gap;
    const int working_at_start = working_parts(cockpit->ship_model());
    for (int i = 0; i < sim.count(); ++i) {
        const auto o = sim.at(i);
        out.ships += is_enemy_ship(o) && o.owner == species;
    }
    // (The fire key counts once it has been seen up.)
    walk.run_ticks(8 + (seed * 37) % 140);
    const double exactness = 0.5 + 0.1 * (seed % 5);
    bool firing = false;
    const auto slots = static_cast<std::size_t>(sim.capacity());
    std::vector<bool> shot_slot(slots, false), enemy_slot(slots, false);
    // The screen is destroyed the moment it is popped, so everything read from it is read while the
    // watch token is live and kept here for after the fight.
    bool won = false;
    int hits = 0, parts_lost = 0, hull_lost = 0;
    bool exploded = false;
    const auto hull_of = [cockpit] {
        const auto* const ship = cockpit->ship_model().declared();
        return ship ? ship->hull : 100;
    };
    const int hull_at_start = hull_of();
    int last_contact = -(1 << 20);
    int bumped_before = 1 << 20;
    std::vector<int> heading_was(slots, -1);
    for (int tick = 0; tick < give_up_ticks && !watching.expired() && !won; ++tick) {
        if (tick % 4 == 0) {
            int nearest = -1, nearest_off = 1 << 30;
            for (int i = 2; i < sim.count(); ++i) {
                if (!is_enemy_ship(sim.at(i)))
                    continue;
                const auto theirs = sim.aim(i, 0);
                const auto mine = sim.aim_from_eye(0, i);
                const int off = std::abs(mine.yaw_error) + std::abs(mine.pitch_error) -
                                (std::abs(theirs.yaw_error) < 0x1000 ? 0x800 : 0);
                if (off < nearest_off)
                    nearest = i, nearest_off = off;
            }
            if (tracing(tick))
                trace(sim, tick);
            bool aligned = false;
            if (nearest >= 0) {
                const auto target = sim.at(nearest);
                // Where the ship will be when a bolt gets to it.
                const auto now = sim.aim_from_eye(0, nearest);
                const double frames =
                    std::hypot(std::hypot(now.dx, now.dy), now.dz) / gun_units_a_frame;
                const auto a = led_aim(sim, nearest, frames);
                // The angle the ship covers at this distance (65536 to a turn).
                const double distance = std::hypot(std::hypot(a.dx, a.dy), a.dz) + 1;
                const int tolerance = std::clamp(
                    static_cast<int>(10430.0 * target.radius / distance * exactness), 0x40, 0x1000);
                if (const char* const turn =
                        steering_key(a.yaw_error, a.pitch_error, std::max(0x20, tolerance / 4)))
                    walk.feed(key(turn, true));
                aligned = std::abs(a.yaw_error) <= tolerance &&
                          std::abs(a.pitch_error) <= tolerance && a.gap < fire_within;
            }
            if (aligned != firing) {
                walk.feed(key("key:return", aligned));
                firing = aligned;
            }
        } else if (tick % 4 == 1) {
            for (const char* code : {"key:right", "key:left", "key:up", "key:down"})
                walk.feed(key(code, false));
        }
        if (before_tick)
            before_tick(tick);
        if (watching.expired())
            break;
        walk.tick();
        ++out.ticks;
        if (watching.expired())
            break;
        won = cockpit->won();
        hits = cockpit->hits_taken();
        if (hits > 0 && out.first_hit < 0)
            out.first_hit = out.ticks;
        if (const auto* const wide = sim.wide()) {
            const auto& world = wide->world_ref();
            // (A contact: a hull of the fleet bumps the tug, once in a window of 30 frames.)
            if (world.bumped_by >= 2 && world.bumped_frames == 1 && bumped_before != 1 &&
                out.ticks - last_contact > 30 * 4) {
                ++out.contacts;
                last_contact = out.ticks;
            }
            bumped_before = world.bumped_frames;
            if (out.ticks % 4 == 0)
                for (int i = 2; i < world.count; ++i) {
                    const auto& b = world.bodies[static_cast<std::size_t>(i)];
                    if (!(b.category == 5 && b.owner >= 2 && b.owner < 0x80))
                        continue;
                    out.most_bank = std::max(out.most_bank, std::abs(b.bank));
                    auto& was = heading_was[static_cast<std::size_t>(i)];
                    const int now = b.heading16();
                    const bool struck = b.last_bump.frames >= 0 && b.last_bump.frames <= 3;
                    if (was >= 0 && !struck && b.turn_rate > 3) {
                        const int d = std::abs(static_cast<std::int16_t>(now - was));
                        out.heading_share =
                            std::max(out.heading_share, d / (static_cast<double>(b.turn_rate) /
                                                             world.env().frame_ticks));
                    }
                    was = now;
                }
        }
        parts_lost = working_at_start - working_parts(cockpit->ship_model());
        hull_lost = hull_at_start - hull_of();
        exploded = cockpit->exploding();
        if (exploded)
            break;
        int left = 0;
        for (int i = 2; i < sim.count(); ++i) {
            const auto o = sim.at(i);
            if (is_enemy_ship(o) && o.owner == species) {
                ++left;
                out.closest = std::min<int>(out.closest, sim.aim(0, i).gap);
            }
        }
        while (static_cast<int>(out.kills.size()) < out.ships - left)
            out.kills.push_back(out.ticks);
        for (std::size_t i = 0; i < shot_slot.size(); ++i) {
            const auto o = sim.at(static_cast<int>(i));
            const bool theirs = o.category == 1 && o.owner >= 2 && o.owner < 0x80;
            out.enemy_shots += theirs && !enemy_slot[i];
            enemy_slot[i] = theirs;
            const bool mine = o.state() == 0x101 && o.model == 4;
            out.shots += mine && !shot_slot[i];
            shot_slot[i] = mine;
        }
    }
    out.timed_out = !watching.expired() && !won && !exploded;
    out.hull_lost = hull_lost;
    out.exploded = exploded;
    out.won = won;
    out.hits = hits;
    out.parts_lost = parts_lost;
    if (firing)
        walk.feed(key("key:return", false));
    return out;
}

} // namespace long_ebb_tests
