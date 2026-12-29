#pragma once
/// The shape of a fight that the program used to fix: how many places the table of objects has and
/// what the craft the player launches are. A game gives it in `rules/fight_shape.json`; a game that
/// gives none has the original games' shape, which is what the members hold until a file changes
/// them.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace starspeed::games::combat {

/// One kind of craft the player launches: what it does when it hits, what rides on it, whether it
/// homes and how fast it goes.
struct launch_type {
    int damage =
        0;         ///< damage when it hits (0: it does none by hitting, as a fighter's blasters do)
    int parts = 0; ///< the weapon count the object carries
    int guidance = 0; ///< 0 flies straight, anything else homes on a target
    int speed = 0;    ///< its speed and top speed
    /// The id of the item of the ship's list that is this craft: each launch spends one of it from
    /// the ship's spares, and with none the craft is not launched (empty: the ship's one store of
    /// craft serves it, as in the original games).
    std::string item;
    /// Where the craft starts, relative to the ship's centre in the ship's own axes and the fight's
    /// units (x across, y ahead, z up), instead of the one place under the ship that every kind
    /// leaves from. A game takes it from the bay the craft leaves from. Not given: the one place.
    std::optional<std::array<int, 3>> launch_at;
    /// The wide fight only: a craft that is pushed out of its bay before it flies. For
    /// `eject_frames` frames (0: not at all, the craft flies from the first frame) its drive is off
    /// and its steering locked, and it goes on with the ship's velocity plus a push of
    /// `eject_speed` (speed units, 0 to 255) straight down in the ship's own frame; then the drive
    /// lights and it is flown as any craft is, from a speed of 0 up to its own.
    int eject_speed = 0;
    int eject_frames = 0;
    /// The wide fight only, with `eject_frames`: when the push ends, the push's own drift (not the
    /// ship's velocity the craft carries) is taken back in this many equal steps, one a frame, so
    /// that the craft's velocity relative to the ship's way at the launch ends along its nose.
    /// 0: the push stays in the craft's drift.
    int eject_release_frames = 0;
    /// The wide fight only: the number of the model the launched craft is drawn as and its hit
    /// boxes are those of (the player's side's list of models). -1: the fight's own choice, as
    /// before (model 2 for a craft that does damage, model 0 for one that does none).
    int model = -1;
    /// The wide fight only: a craft whose own drive takes it past the speed it leaves at. From the
    /// launch it gains `accel` speed units a frame up to `top_speed`; it leaves its bay, and the
    /// ship takes its recoil, at `speed`. 0: it keeps `speed`.
    int top_speed = 0;
    int accel = 0;
    /// The wide fight only: the most this craft turns, as the fight number `missile_turn_rate` is
    /// read. 0: that number.
    int turn_rate = 0;
    /// The wide fight only, a craft that homes: how many times what is left to turn it asks for
    /// each frame, within its turn rate. 1: what is left, of which a frame takes its share.
    int turn_gain = 1;
    /// The wide fight only, a craft that homes: the frames it flies straight on, as it left, before
    /// it starts to steer, so that it is clear of the ship it left. 0: it steers from the first.
    int steer_after = 0;
    /// The wide fight only: the mass of this kind of craft, in place of the fight world's
    /// `missile_mass` and in its thousandths (rounded to whole units, at least 1): the ship's
    /// recoil at the launch, its bumps, its strike and blasts all use it. 0: `missile_mass`.
    int missile_mass = 0;
    friend bool operator==(const launch_type&, const launch_type&) = default;
};

/// The weapons a game leaves out (`without`): their keys do nothing and are not offered, and the
/// cockpit has nothing of them.
struct weapons_left_out {
    bool gun = false;    ///< the main gun, fired from the ship's own view
    bool turret = false; ///< the turret, and its view
    bool kamikaze = false, guided_missile = false, fighter = false; ///< the launched craft, by key
    /// Whether no craft that is flown is launched, and whether none is at all.
    bool flown_craft() const { return kamikaze && fighter; }
    bool every_craft() const { return flown_craft() && guided_missile; }
    friend bool operator==(const weapons_left_out&, const weapons_left_out&) = default;
};

struct fight_shape {
    /// The original games' table of objects: 30, the first two the player's.
    static constexpr int original_objects = 30;
    /// The most and the fewest places a table may have (the fewest keeps the places the species'
    /// fights read.)
    static constexpr int least_objects = 3, most_objects = 64;
    /// The farthest a craft's place may be from the ship's centre along an axis, in units.
    static constexpr int most_launch_reach = 4000;
    /// The most kinds of launched craft: the ship's stores and the keys that choose them are three.
    static constexpr int most_launch_types = 3;

    int objects = original_objects; ///< places in the table of objects
    /// The kinds of craft the player launches, as the game gives them; empty means the table of the
    /// original games, which the program reads from the game's files.
    std::vector<launch_type> launch_types;
    /// The id of the item a probe is: each launch of the probe spends one of it from the ship's
    /// spares, and with none no probe is launched (empty: the probe is not counted).
    std::string probe_item;
    weapons_left_out without; ///< (none: the ship has them all, as in the original games)
    /// Which parts of the shape the game gave in a file: bit 0 the table's size, bit 1 the craft.
    unsigned given = 0;
    bool complete() const { return given == 3; }

    friend bool operator==(const fight_shape&, const fight_shape&) = default;
};

/// The craft a ship holds in all: the ship's spares of each item a kind of craft is (`launch_items`
/// holds the number of that item for each kind, or -1 for a kind the one store serves), and the
/// one `store` as well when any of the first `kinds` kinds is served by it. An item that the
/// spares do not have is the store's kind.
inline int craft_aboard(std::span<const int> spares, std::span<const int> launch_items, int kinds,
                        int store) {
    int total = 0;
    bool from_store = false;
    for (int kind = 0; kind < kinds; ++kind) {
        const int item = static_cast<std::size_t>(kind) < launch_items.size()
                             ? launch_items[static_cast<std::size_t>(kind)]
                             : -1;
        if (item >= 0 && static_cast<std::size_t>(item) < spares.size())
            total += spares[static_cast<std::size_t>(item)];
        else
            from_store = true;
    }
    return from_store ? total + store : total;
}

} // namespace starspeed::games::combat
