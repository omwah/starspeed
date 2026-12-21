#pragma once
// The pins of the fights: a fixed script of keys flown in a cockpit's fight, and the hashes of the
// fight's objects and of the picture taken on the way. What a pin is for, and how to take one anew,
// is in docs/contributing/fight_pins.md.
//
// A pin is one line of text: its name, the hash of the objects every `world_every` frames and the
// hash of the picture every `picture_every` frames, in hexadecimal (a pin taken without pictures
// has none after the bar, and the bar is left out). A fight that ends before the script does has
// zeros for the rest. The objects of a fight in the original games' world are
// hashed as that world's; a fight in another world is hashed by its own `hash()`.
#include "games/common/combat/combat.h"
#include "games/common/combat/dos_fight.h"
#include "games/common/combat/fight_hash.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/combat/world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "input/recording.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace starspeed::test {

/// Frames of the script, a frame being four ticks of the game's clock.
inline constexpr int pin_ticks_a_frame = 4;
/// How often the objects and the picture are hashed, in frames.
inline constexpr int pin_world_every = 30, pin_picture_every = 150;

/// What a script took from a fight.
struct pinned_fight {
    std::vector<std::uint64_t> worlds, pictures;
    friend bool operator==(const pinned_fight&, const pinned_fight&) = default;
};

/// A pin as its line of text, `name worlds... | pictures...` (`name worlds...` if it has no pictures).
inline std::string pin_line(const std::string& name, const pinned_fight& fight) {
    std::ostringstream out;
    out << name << ' ' << std::hex;
    for (const auto h : fight.worlds)
        out << h << ' ';
    if (fight.pictures.empty()) {
        auto line = out.str();
        line.pop_back();
        return line;
    }
    out << '|';
    for (const auto h : fight.pictures)
        out << ' ' << h;
    return out.str();
}

/// The pins in a text of lines (blank lines and lines starting with # are left out), by name.
inline std::map<std::string, std::string> pins_of(const std::string& text) {
    std::map<std::string, std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        const auto space = line.find(' ');
        if (line.empty() || line[0] == '#' || space == std::string::npos)
            continue;
        out[line.substr(0, space)] = line;
    }
    return out;
}

/// Whether the run is to write the pins it takes to standard error, in place of comparing them
/// (STARSPEED_RECORD_PINS is set).
inline bool recording_pins() {
    return std::getenv("STARSPEED_RECORD_PINS") != nullptr;
}

/// What a script does after each tick it runs (nothing: the ticks are run as they come).
using after_each_tick = std::function<void()>;

/// Runs `n` ticks, `after` after each (with none, `headless_run::run_ticks`). Stops where the game
/// ends.
inline void pin_ticks(games::headless_run& run, int n, const after_each_tick& after = {}) {
    if (!after) {
        run.run_ticks(static_cast<std::uint64_t>(n));
        return;
    }
    for (int i = 0; i < n; ++i) {
        if (!run.tick())
            return;
        after();
    }
}

/// Presses a key for the next tick only and lets it go.
inline void pin_pulse(games::headless_run& run, const char* code,
                      const after_each_tick& after = {}) {
    run.feed({input::input_event::kind::button, code, true, 0, 0});
    pin_ticks(run, 1, after);
    run.feed({input::input_event::kind::button, code, false, 0, 0});
}

/// The keys of the script's two launches where a game does not have the original games': the
/// fighter's, and the recall's with the key held with it (empty: none).
struct pin_keys {
    const char* fighter = "key:f";
    const char* recall = "key:r";
    const char* recall_with = "";
};

/// Flies the fight of `cockpit`, which is on top of the session and drawn by `run`, for `frames`
/// frames with a fixed script: turn to the left for forty frames, throttle up, fire for sixty,
/// launch a craft and fly it for a hundred and twenty with its gun going, give it up, then steer
/// at the nearest ship at full throttle with the gun going until the end. Takes the hashes on the
/// way (the pictures too, unless `take_pictures` is false: then the picture is not drawn for the
/// pin at all), and does `after` after every tick it runs. Nothing in the script reads a random
/// number or a clock.
inline pinned_fight fly_pinned_fight(games::headless_run& run,
                                     std::weak_ptr<games::screens::combat_screen* const> cockpit,
                                     int frames, const pin_keys& keys = {},
                                     bool take_pictures = true, const after_each_tick& after = {}) {
    pinned_fight out;
    const auto hold = [&](const char* code, bool down) {
        run.feed({input::input_event::kind::button, code, down, 0, 0});
    };
    const std::string fighting = run.screen_name();
    bool over = false;
    for (int frame = 0; frame < frames; ++frame) {
        const auto alive = cockpit.lock();
        const games::combat::fight_sim* sim = alive ? &(*alive)->sim() : nullptr;
        over = over || !sim || run.screen_name() != fighting;
        if (frame % pin_world_every == 0)
            out.worlds.push_back(over         ? 0
                                 : sim->dos() ? games::combat::hash_of(sim->dos()->world_ref())
                                              : sim->hash());
        if (take_pictures && frame % pin_picture_every == 0)
            out.pictures.push_back(over ? 0 : run.picture_hash());
        if (over)
            continue;
        if (frame == 0)
            hold("key:left", true);
        if (frame == 40)
            hold("key:left", false);
        if (frame >= 40 && frame < 80 && frame % 4 == 0)
            pin_pulse(run, "key:=", after);
        if (frame == 50)
            hold("key:return", true);
        if (frame == 110)
            hold("key:return", false);
        if (frame == 150) {
            pin_pulse(run, keys.fighter, after);
            hold("key:return", true);
        }
        if (frame == 270) {
            hold("key:return", false);
            if (*keys.recall_with != '\0')
                hold(keys.recall_with, true);
            pin_pulse(run, keys.recall, after);
            if (*keys.recall_with != '\0')
                hold(keys.recall_with, false);
        }
        if (frame >= 300) {
            // (Whatever is being flown turns at the nearest live ship and keeps firing.)
            const auto from = sim->at(sim->viewpoint());
            int best = -1, nearest = 1 << 30;
            for (int i = 2; i < sim->count(); ++i) {
                const auto o = sim->at(i);
                if (o.category != 5 || o.owner < 2 || o.owner >= 0x80)
                    continue;
                const int d =
                    std::abs(o.x - from.x) + std::abs(o.y - from.y) + std::abs(o.z - from.z);
                if (d < nearest)
                    best = i, nearest = d;
            }
            for (const char* code : {"key:left", "key:right", "key:up", "key:down"})
                hold(code, false);
            if (best >= 0) {
                const auto a = sim->aim(sim->viewpoint(), best);
                const int yaw = a.yaw_error, pitch = a.pitch_error;
                if (std::abs(yaw) > 0x0300)
                    hold(yaw > 0 ? "key:right" : "key:left", true);
                else if (std::abs(pitch) > 0x0300)
                    hold(pitch > 0 ? "key:up" : "key:down", true);
            }
            if (frame == 300) {
                hold("key:+", true);
                hold("key:return", true);
            }
        }
        pin_ticks(run, pin_ticks_a_frame, after);
    }
    for (const char* code : {"key:left", "key:right", "key:up", "key:down", "key:return", "key:+"})
        run.feed({input::input_event::kind::button, code, false, 0, 0});
    return out;
}

} // namespace starspeed::test
