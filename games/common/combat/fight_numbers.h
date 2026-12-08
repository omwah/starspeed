#pragma once
/// The numbers a fight is made of that the program used to fix: how the player's craft and guns are
/// made, how far a shot reaches and how long it lives, what a collision costs, the ranges and
/// timers of the fight's rules. A game gives them in `rules/fight.json`; a game that gives none has
/// the original games' numbers, which are what the members hold until a file changes them.
#include <bitset>
#include <cstddef>
#include <span>
#include <string_view>

namespace starspeed::games::combat {

struct fight_numbers {
    // The player's own two records.
    int player_radius =
        0x200; ///< size of the player's ship (and what it is given back after a hit is checked)
    int player_hull = 0x200;      ///< hull of the player's ship
    int player_turn_rate = 0x800; ///< most the player's ship turns in a frame
    int player_top_speed = 0x28;  ///< top speed of the player's ship until the ship's power sets it
    int cockpit_turn_rate = 0x4000; ///< the cockpit's (the view's) turn rate
    int sight_range = 250;          ///< how far the ship sees its fight-mates

    // Launched craft.
    int launched_limit =
        20;                 ///< craft of the player's in flight that are kept in the cockpit's list
    int unguided_limit = 4; ///< unguided ones in flight at most
    int homing_drop = 0x32; ///< how far under the ship a homing missile leaves from
    int launch_drop = 0x50; ///< how far under the ship the other launched craft leave from, before
                            ///< `launch_drop_per_tick` a tick of the frame is added
    int launch_drop_per_tick = 5;   ///< added to `launch_drop` for each tick of a frame
    int missile_radius = 0x19;      ///< size (and hull) of a launched craft
    int armed_missile_hull = 1;     ///< hull of one that does damage when it hits
    int missile_turn_rate = 0x3000; ///< most a launched craft turns in a frame
    int pod_speed = 200;            ///< speed of the escape pod
    int pod_radius = 1;             ///< size of the escape pod
    int pod_ticks = 2;              ///< the pod flies this many frames' ticks before it is ready
    int probe_drop = 0x32;          ///< how far under the ship the probe leaves from
    int probe_ahead = 0; ///< wide fight: above 0 the probe leaves this far ahead of the eye
    int probe_speed = 150;          ///< speed of the probe
    int probe_radius = 1;           ///< size of the probe
    int probe_ticks = 3;            ///< frames' ticks the probe flies before it is gone

    // The guns.
    int gun_ahead = 100; ///< how far ahead of the eye (the ship's centre unless the view has one
                         ///< elsewhere) the main gun's bolt starts
    int gun_speed = 300;      ///< speed of the main gun's bolt
    int gun_radius = 10;      ///< size of the main gun's bolt
    int gun_life_ticks = 4;   ///< frames' ticks the bolt lives
    int gun_alarm_ticks = 3;  ///< frames' ticks after a shot that the enemy ships may leave off
    int cannon_damage = 0x14; ///< damage of a bolt of the cannon
    int heavy_cannon_damage = 0x50; ///< damage of a bolt of a heavy barrel
    int cannon_life_extra = 1;      ///< ticks added to a frame's for the cannon's bolt to live
    int blaster_damage = 10;        ///< damage of a bolt of a blaster
    int bolt_speed = 400;           ///< speed of a bolt of the cannon or the blasters
    int bolt_turn_rate = 0x4000;    ///< turn rate of such a bolt
    int bolt_radius = 4;            ///< size of such a bolt
    int bolt_side = 0x1e;           ///< how far to the side of the craft a barrel is
    int bolt_range = 800;           ///< the farthest a bolt is aimed to cross the line of fire

    // Hits, collisions and the damage a hull takes.
    int damage_per_hull = 2;    ///< a ship is gone when what it has taken is its hull times this
    int craft_check_radius = 1; ///< what a craft's size is made while its collisions are checked
    int halt_hull = 0x5a;       ///< a thing with a hull above this stops the player's ship dead
    int halt_damage = 0x40;     ///< what running into it does
    int bounce_ticks = 2;       ///< frames' ticks a craft is thrown back for
    int bump_damage_shift = 1;  ///< a bump costs the craft its hull shifted right by this
    int player_box_bumps = 0;   ///< 1: the player's ship runs into things by its own boxes (a chain
                              ///< of spheres inside them) and not by one sphere of `player_radius`
    int bump_full_speed =
        0; ///< above 0: running into a large hull is not a dead stop but a rebound,
           ///< and costs `halt_damage` at this closing speed (in proportion to it)
    int bump_keep_percent = 0; ///< the part of its speed the ship keeps after such a rebound
    int bump_rebound =
        0; ///< how hard it is thrown back: percent of the closing speed, each frame at first
    int bump_rest_frames = 0; ///< frames after a rebound in which no further bump counts
    int bump_push_other = 0;  ///< how far the ship it ran into is pushed straight away at once:
                              ///< percent of the closing speed's distance a frame
    int launch_grace_frames =
        0; ///< frames after a launch in which a craft passes through its own ship
    int player_struck_radius =
        0x80;               ///< size of the player's ship while enemy shots are checked against it
    int heavy_hit = 100;    ///< a shot that does more than this makes a ship flash
    int armour_hull = 0xc9; ///< a ship with a hull this big or more shrugs off a light hit
    int spark_life = 0xb;   ///< frames a glancing bolt tumbles on as a spark
    int spark_speed = 200;  ///< speed of that spark
    int explosion_life = 8; ///< frames an explosion lasts

    // The fight's rules.
    int come_home_distance =
        0x4269; ///< how far a craft may stray from the ship before it turns back
    int sight_cone =
        0x1000; ///< how far off the ship's heading (in turns of 65536) a thing may be seen
    int flee_distance = 4000;   ///< a ship running from the fight is gone when it is this far
    int warning_ticks = 5;      ///< frames' ticks of warning before the enemy opens fire
    int demand_least = 3;       ///< components a demand asks for at first, at least
    int demand_spread_mask = 3; ///< a random number from 0 to this (one less than a power of two)
                                ///< is added to `demand_least`
    int demand_first_ticks = 2; ///< frames' ticks before the first demand
    int demand_next_ticks = 60; ///< frames' ticks before each demand after the first
    int score_per_hull = 2;     ///< score for each point of hull of a ship destroyed
    int salvage_divisor = 100;  ///< pieces of salvage: score over this, at random
    int salvage_absorbed_shift = 1; ///< the damage the ship's systems took, shifted right by this,
                                    ///< is added to the pieces of salvage
    int beat_length = 15;           ///< ticks of the slow beat
    int pod_rush_speed = 0xaa;      ///< speed of the rush that follows the escape pod's flight
    int hull_sight_range =
        0x960;                ///< how far the sight reaches when the ship's own hull is the view
    int blaster_delay = 12;   ///< ticks between the shots of a flown craft's blasters
    int blaster_least = 0x40; ///< the blasters fire only with more charge than this
    int blaster_cost = 0x155; ///< charge a volley takes
    int blaster_full = 0x800; ///< the most charge there is
    int blaster_rise = 5;     ///< charge gained each tick
    int spin_rate = 0x80;     ///< the turn of the first of the nine spinning angles each tick

    // A fleet met on a journey that may be hailed (frames of the cockpit's clock, 15 to the
    // second). A cockpit that holds the ship for such a meeting lets it be flown (the throttle
    // only) when `meeting_still_frames` is above 0.
    int meeting_still_frames = 0; ///< 0: the meeting is the original's fixed hold; above: frames
                                  ///< the ship must stand still for the fleet's attack to be rolled
    int meeting_still_speed = 0; ///< the ship stands still at or below this speed
    int meeting_approach_gain =
        0; ///< above 0: the ship has approached when its speed has risen by this much
    int meeting_approach_frames = 30; ///< ... within this many frames
    int meeting_max_frames = 0; ///< above 0: a meeting held this many frames with no approach and no
                                ///< standing still has the fleet's attack rolled as if it had stood
    /// In a game whose rules warn of a fleet first (`meetings_warn_first`): how long the warning
    /// in the drive lasts, and the frame of it at which a fleet that attacks engages the ship.
    int meeting_warn_frames = 150;
    int meeting_engage_frames = 45;
    /// 1: a fighter craft (weapon 2) may be launched while the fleet is not yet at war with the
    /// ship, where the treaty or the species' refusal stops the other weapons (the lance, the
    /// missiles); 0, the originals': every weapon is refused.
    int fighter_launch_in_hail = 0;

    /// 1: a guided missile (weapon 1) may also be launched, at the chosen target, from the view of
    /// the ship's blaster turret; 0, the originals': only from the ship's own view.
    int turret_guided_launch = 0;
    /// How near what is ahead must be for the sight's box in the turret's view; 0, the originals':
    /// `bolt_range`.
    int turret_sight_range = 0;
    /// Ticks added to a frame's for the bolt of a flown craft's blasters to live (0, the
    /// originals': a frame's alone).
    int blaster_life_extra = 0;
    /// How near what is ahead must be for the sight's box in the view of a flown craft that has
    /// blasters; 0, the originals': `bolt_range`.
    int blaster_sight_range = 0;

    friend bool operator==(const fight_numbers&, const fight_numbers&) = default;

    /// Which numbers the game gave in a file, in the order of `fight_number_fields()`.
    std::bitset<128> given;
    /// Whether the game gave every one of its numbers.
    bool complete() const;
};

/// One number of `fight_numbers`: the key of the file, the member and the range the file may give.
struct fight_number_field {
    std::string_view key;
    int fight_numbers::* member;
    int least, most;
};

/// Every number, in the order the file lists them.
std::span<const fight_number_field> fight_number_fields();

} // namespace starspeed::games::combat
