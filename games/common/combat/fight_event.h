#pragma once
// What a fight tells the screen, in either world: the events of a frame, what is in the sights, the
// approach's lines and what the approach depends on.
#include <cstdint>

namespace starspeed::games::combat {

/// Things that happen during a frame that the screen may want to show or play.
struct event {
    enum class kind {
        sound,
        ship_destroyed,
        player_struck,
        player_hit,
        cleared,
        systems_hit,    ///< a hit on the ship's systems rather than its hull (value: how much)
        rammed,         ///< a ship rammed the player's: something on the panels is broken
        demand,         ///< a ship demands that many components be jettisoned
        message,        ///< a line for the screen (value: a `fight_message`)
        loot,           ///< salvage from the end of the fight (value: the item, 0..16)
        surrendered,    ///< the player met a demand: the fight is over (value: components given up)
        view_lost,      ///< the missile the player was flying is gone: back to the ship
        missile_struck, ///< the missile the player was flying hit a ship (it is gone from the view)
        pod_ready,      ///< the escape pod has flown its time (value: its object)
        probe_ready,    ///< the probe has flown its time and is gone (value: its object)
        halted,         ///< the throttle is brought to nothing
        bumped,         ///< what is being flown ran into something (the screen shakes)
        impact, ///< a blow on what is being flown, in the wide world: the value is the strength in
                ///< bits 0-7 (0 to 255), bit 8 when the two slid along each other and bit 9 when it
                ///< cost something
        leash,  ///< the craft being flown has strayed out of range and is being turned toward the
                ///< ship (wide world, with `leash_banner`; the value is its object)
        craft_docked, ///< a recalled craft is in its bay and is taken aboard (the value is its kind
                      ///< of craft; the craft is removed in the same frame)
        recall_timeout, ///< a recall ran out of time: the craft is the pilot's again (the value is
                        ///< its object)
        docked, ///< the player's ship has docked at a port of a body of scenery (wide world; the
                ///< value is the body's index, `port` the port's number on it)
        dock_approach, ///< the player's ship has come within the approach of a docking place (wide
                       ///< world; the value is the body's index, `port` as `docked`'s)
        undocked, ///< the player's ship, docked, has left the docking place (wide world; the value
                  ///< is the body's index, `port` as `docked`'s)
    } what = kind::sound;
    int value = 0; ///< sound number, object index or damage
    int other = 0; ///< for `craft_docked`, the craft's object; for `docked`, 1 where the ship was
                   ///< at the docking place as the fight began (it has come to nothing); for
                   ///< `player_struck`, what struck (a `blow`) and `shielded` where the shields
                   ///< took it; for `ship_destroyed`, the model of what was destroyed
    /// For `ship_destroyed`: the species of the enemy whose ship (or part of a ship) it was, or 0
    /// where it was no enemy's ship (one of the player's craft or missiles, a missile, a shot). For
    /// `player_struck` and `player_hit` of a fight of several species, whose blow it was (else 0).
    int species = 0;
    /// For `docked`, `dock_approach` and `undocked`: which of the body's docking ports, from 0.
    int port = 0;
    /// What struck the player's ship, as the fight's record of a blow names it (`strike::weapon`).
    enum class blow : std::uint8_t { bolt, missile, ram, beam, ray };
    static constexpr int shielded = 0x100;
    /// What `player_struck` keeps of the blow in `other`. (Only told: no rule reads it back.)
    static constexpr int struck(blow how, bool shields_took_it) {
        return static_cast<int>(how) | (shields_took_it ? shielded : 0);
    }
};

/// What the player's ship has in its sights: the nearest object that is not the player's
/// side, a shot or a fixed part, within about 22 degrees of where the ship points, in both
/// directions.
struct sighting {
    int index = 0;                ///< the object (0 if there is none)
    std::uint16_t reach = 0x7FFF; ///< its distance
    std::int16_t gap = 0x7FFF;    ///< its distance less its own size
};

/// The lines the approach puts up (events of kind `message`).
enum class fight_message {
    cease_approach,   ///< the warning that starts the countdown
    hostilities,      ///< the countdown ran out, or the player fired first
    treaty,           ///< a treaty with the species forbids fighting
    forbidden,        ///< the species will not allow combat (the species that never fights)
    jettison_refused, ///< the player tried to jettison components but nothing is demanded
    // 5..7 are the pieces of the demand lines (see `combat_screen::assets::messages`).
    scavenge_surrender = 8,  ///< the leader is destroyed: the aliens surrender
    scavenge_gone = 9,       ///< the enemy ran and none is left
    scavenge_destroyed = 10, ///< the last enemy ship is destroyed
    forbidden_second = 11    ///< the species that will not allow combat, in the later game
};

/// What the approach depends on that the fight itself does not decide.
struct approach_facts {
    bool target_chosen = true; ///< the player has a ship picked out
    bool power = true;         ///< the ship's power gauge is not empty
    bool treaty = false;       ///< the species has a treaty with the player
};

} // namespace starspeed::games::combat
