#pragma once
// A pilot for the tests of The Long Ebb: it flies the tug through a cockpit's fight with the keys a
// player has, turns to the ship that is nearest its sights, leads it and fires, and records how the
// fight went. The pacing test and the timing test fly their fights with it.
//
// Set EBB_PACING_TRACE to `from:to:every` (in ticks) to have the fight's objects written to stderr.
#include "games/common/combat/combat.h"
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
#include <vector>

namespace long_ebb_tests {

using namespace starspeed;

/// The ticks in a second of the game's clock.
inline constexpr int ticks_a_second = 70;
/// The most a fight is let run before it is called stuck: three minutes.
inline constexpr int give_up_ticks = 180 * ticks_a_second;
/// How many units a bolt of the tug's gun flies in one frame of the fight (its speed of 800, a
/// frame being four ticks).
inline constexpr double gun_units_a_frame = 100.0;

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
    int ships = 0;          ///< ships of the fleet at the start
    int closest = 1 << 30;  ///< the least gap between a ship of the fleet and the tug
    std::vector<int> kills; ///< the tick each ship of the fleet was gone at
    double seconds() const { return static_cast<double>(ticks) / ticks_a_second; }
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
inline bool is_enemy_ship(const games::combat::object& o) {
    return o.category == 5 && o.owner >= 2 && o.owner < 0x80;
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
inline void trace(const games::combat::world& world, int tick) {
    const auto& me = world.objects[0];
    std::fprintf(stderr, "t%d tug heading %u pitch %u roll %u\n", tick, me.heading, me.pitch,
                 me.roll);
    for (int i = 2; i < world.count; ++i) {
        const auto& o = world.objects[static_cast<std::size_t>(i)];
        if (o.state() == 0)
            continue;
        const auto seen = games::combat::aim_at(me, o);
        const auto sees = games::combat::aim_at(o, me);
        std::fprintf(stderr,
                     "   #%d state %x owner %d at %d %d %d hull %d damage %d, tug sees yaw %d "
                     "pitch %d gap %d; it sees yaw %d pitch %d, mode %d cooldown %d speed %d\n",
                     i, o.state(), o.owner, o.x, o.y, o.z, o.hull, o.damage_taken, seen.yaw_error,
                     seen.pitch_error, seen.gap, sees.yaw_error, sees.pitch_error, o.mode,
                     o.cooldown, o.speed);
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
    const auto& world = cockpit->world();
    const int working_at_start = working_parts(cockpit->ship_model());
    for (const auto& o : world.objects)
        out.ships += is_enemy_ship(o) && o.owner == species;
    // (The fire key counts once it has been seen up.)
    walk.run_ticks(8 + (seed * 37) % 140);
    const double exactness = 0.5 + 0.1 * (seed % 5);
    bool firing = false;
    std::vector<bool> shot_slot(world.objects.size(), false),
        enemy_slot(world.objects.size(), false);
    // The screen is destroyed the moment it is popped, so everything read from it is read while the
    // watch token is live and kept here for after the fight.
    bool won = false;
    int hits = 0, parts_lost = 0;
    for (int tick = 0; tick < give_up_ticks && !watching.expired() && !won; ++tick) {
        if (tick % 4 == 0) {
            int nearest = -1, nearest_off = 1 << 30;
            for (int i = 2; i < world.count; ++i) {
                const auto& o = world.objects[static_cast<std::size_t>(i)];
                if (!is_enemy_ship(o))
                    continue;
                const auto theirs = games::combat::aim_at(o, world.objects[0]);
                const auto mine = games::combat::aim_at(world.objects[0], o);
                const int off = std::abs(mine.yaw_error) + std::abs(mine.pitch_error) -
                                (std::abs(theirs.yaw_error) < 0x1000 ? 0x800 : 0);
                if (off < nearest_off)
                    nearest = i, nearest_off = off;
            }
            if (tracing(tick))
                trace(world, tick);
            bool aligned = false;
            if (nearest >= 0) {
                const auto& target = world.objects[static_cast<std::size_t>(nearest)];
                // Where the ship will be when a bolt gets to it.
                auto ahead = target;
                const auto now = games::combat::aim_at(world.objects[0], target);
                const double frames =
                    std::hypot(std::hypot(now.dx, now.dy), now.dz) / gun_units_a_frame;
                ahead.x =
                    static_cast<std::int16_t>(target.x + (target.x - target.previous_x) * frames);
                ahead.y =
                    static_cast<std::int16_t>(target.y + (target.y - target.previous_y) * frames);
                ahead.z =
                    static_cast<std::int16_t>(target.z + (target.z - target.previous_z) * frames);
                const auto a = games::combat::aim_at(world.objects[0], ahead);
                // The angle the ship covers at this distance (65536 to a turn).
                const double distance = std::hypot(std::hypot(a.dx, a.dy), a.dz) + 1;
                const int tolerance = std::clamp(
                    static_cast<int>(10430.0 * target.radius / distance * exactness), 0x40, 0x1000);
                if (const char* const turn =
                        steering_key(a.yaw_error, a.pitch_error, std::max(0x20, tolerance / 4)))
                    walk.feed(key(turn, true));
                aligned = std::abs(a.yaw_error) <= tolerance &&
                          std::abs(a.pitch_error) <= tolerance && a.gap < 4500;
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
        parts_lost = working_at_start - working_parts(cockpit->ship_model());
        int left = 0;
        for (int i = 2; i < world.count; ++i) {
            const auto& o = world.objects[static_cast<std::size_t>(i)];
            if (is_enemy_ship(o) && o.owner == species) {
                ++left;
                out.closest =
                    std::min<int>(out.closest, games::combat::aim_at(world.objects[0], o).gap);
            }
        }
        while (static_cast<int>(out.kills.size()) < out.ships - left)
            out.kills.push_back(out.ticks);
        for (std::size_t i = 0; i < shot_slot.size(); ++i) {
            const auto& o = world.objects[i];
            const bool theirs = o.category == 1 && o.owner >= 2 && o.owner < 0x80;
            out.enemy_shots += theirs && !enemy_slot[i];
            enemy_slot[i] = theirs;
            const bool mine = o.state() == 0x101 && o.model == 4;
            out.shots += mine && !shot_slot[i];
            shot_slot[i] = mine;
        }
    }
    out.timed_out = !watching.expired() && !won;
    out.won = won;
    out.hits = hits;
    out.parts_lost = parts_lost;
    if (firing)
        walk.feed(key("key:return", false));
    return out;
}

} // namespace long_ebb_tests
