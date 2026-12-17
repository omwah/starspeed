#pragma once

#include "games/common/combat/approach.h"
#include "games/common/combat/combat.h"
#include "games/common/combat/fight_numbers.h"
#include "games/common/combat/fight_options.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/combat/fight_traits.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::combat {

/// How much damage breaks one point of the player's ship (see `world::damage_unit`): in the first cluster it starts
/// at 192 and comes down to 64 as the expedition's time (`score`) goes by; from the second cluster on it is 64.
std::int16_t player_damage_unit(int cluster, std::int64_t score);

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
        message,        ///< a line for the screen (value: a `world::message`)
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
        docked, ///< the player's ship has docked at a body of scenery's docking place (wide world;
                ///< the value is the body's index)
        dock_approach, ///< the player's ship has come within the approach of a docking place (wide
                       ///< world; the value is the body's index)
        undocked, ///< the player's ship, docked, has left the docking place (wide world; the value
                  ///< is the body's index)
    } what = kind::sound;
    int value = 0; ///< sound number, object index or damage
    int other = 0; ///< for `craft_docked`, the craft's object; for `docked`, 1 where the ship was
                   ///< at the docking place as the fight began (it has come to nothing); for
                   ///< `player_struck`, what struck (a `blow`) and `shielded` where the shields
                   ///< took it; for `ship_destroyed`, the model of what was destroyed
    /// For `ship_destroyed`: the species of the enemy whose ship (or part of a ship) it was, or 0
    /// where it was no enemy's ship (one of the player's craft or missiles, a missile, a shot).
    int species = 0;
    /// What struck the player's ship, as the fight's record of a blow names it (`strike::weapon`).
    enum class blow : std::uint8_t { bolt, missile, ram, beam, ray };
    static constexpr int shielded = 0x100;
    /// What `player_struck` keeps of the blow in `other`. (Only told: no rule reads it back.)
    static constexpr int struck(blow how, bool shields_took_it) {
        return static_cast<int>(how) | (shields_took_it ? shielded : 0);
    }
};

/// The player's launchable weapons (the original's three types), as the program's table has
/// them: what each does when it hits, what rides on it, how guided it is and how fast it
/// goes. Type 0 is a kamikaze (a missile that does a lot of damage, flown by the pilot), 1 a guided missile (homing) and 2 a fighter (a small ship the pilot flies, which does its damage with blasters, not by hitting).
struct weapon_stats {
    static constexpr int types = 3;
    static constexpr std::size_t bytes = 0x12; ///< the table's length
    std::array<std::int16_t, types> damage{};
    std::array<std::uint8_t, types> parts{}; ///< the weapon count the object carries
    std::array<std::uint8_t, types>
        guidance{}; ///< 0 flies straight, anything else homes on a target
    std::array<int, types> speed{}; ///< (a game whose fights have a pace goes past a byte)
    int count = types; ///< how many of the three kinds the game has
    /// Where each kind starts relative to the ship (x across, y ahead, z up, in units), where a
    /// game gives it; a kind without one leaves from under the ship.
    std::array<std::optional<std::array<int, 3>>, types> launch_at{};
    /// The push out of the bay and the frames it lasts, of the wide fight (0: none; see
    /// `launch_type`).
    std::array<int, types> eject_speed{}, eject_frames{}, eject_release_frames{};
    /// The model each launched craft is, in the wide fight (-1: the fight's own choice).
    std::array<int, types> model{-1, -1, -1};
    /// The wide fight's drive and steering of each kind (see `launch_type`).
    std::array<int, types> top_speed{}, accel{}, turn_rate{}, steer_after{};
    std::array<int, types> turn_gain{1, 1, 1};
    std::array<int, types> missile_mass{}; ///< see `launch_type`
    explicit weapon_stats(core::byte_view data);
    /// The kinds a game gives (at most three).
    explicit weapon_stats(std::span<const launch_type> given);
};

/// What the rules need from outside.
struct environment {
    const flight::flight_math* math = nullptr;
    const space3d::trig* trig = nullptr;
    const hit_boxes* boxes = nullptr;
    core::rng* rng = nullptr;
    int species =
        first_alien_species; ///< the enemy species (numbered from 2; the player's people are 1)
    int frame_ticks = 4; ///< the ticks of a frame as the AI counts them
    int move_ticks = 4;  ///< ticks that passed since the last frame (movement is scaled by it)
    const weapon_stats* weapons = nullptr;
    /// The species' rules are the revised ones, where there are two (the species' own trait).
    bool revised_ai = false;
    fight_options options; ///< the rules turned on or off
    fight_shape shape;     ///< the size of the table of objects
    fight_numbers
        numbers; ///< the numbers the fight is made of (the originals' unless the game gives others)
};

/// The thing the target key moves on to from `current` (-1: nothing chosen): the next one, wrapping
/// round the first `count`, that is a ship or a part of one drawn on its own, and not the player's.
/// -1 if there is none. Where `target_held` says so, the choice stays where it is.
int next_target(std::span<const object> objects, int count, int current, const fight_traits& traits,
                int species);
/// Whether the choice of target stays as it is: the traits hold it, or the fight's third thing is a
/// ship fading from sight.
bool target_held(std::span<const object> objects, const fight_traits& traits, int species);

/// The things in space: a table of objects (30 in the original games), the first two the player's.
class world {
public:
    explicit world(environment env)
        : objects(static_cast<std::size_t>(env.shape.objects)), sight(env.numbers.sight_range),
          env_(env) {}

    /// The places in the table of objects.
    int capacity() const { return static_cast<int>(objects.size()); }

    std::vector<object> objects;
    int count = 0;
    std::vector<event> events;
    int score = 0;
    /// How well the player's ship is shielded against a hit from the front and from behind (0..8: a
    /// hit gets through when a random 0..7 reaches the number) and how much damage makes one point
    /// of ship damage.
    int shield_front = 0, shield_back = 0, damage_unit = 0x40;
    /// What the ship has fitted in the third place of its fifth group (see ship_systems): with the item of grade 2
    /// there, Hyperspeed's species 30 cannot bring its weapons to bear.
    std::uint8_t fifth_group_third = 0;
    /// Ships that fade from sight do it with their colours: the enemy's colours (from entry 192) are shown in
    /// stretches of `fade_stretch` entries (0: none of the species' ships fade), each at a level out of 256 of what the
    /// first stretch's colours were at the start. A level of -1: the stretch has not been touched yet.
    int fade_stretch = 0;
    std::array<std::int16_t, 2> fade_level{-1, -1};
    /// Shows stretch `which` at `level`. (As the original does it, asking for the whole 256 changes nothing: a ship
    /// keeps the last level short of it.)
    void fade(int which, std::int16_t level) {
        if (level != 0x100)
            fade_level[static_cast<std::size_t>(which & 1)] = level;
    }
    /// The number of the system the fight is at, among its cluster's (one species' set-up is picked by it).
    int system_number = 0;

    environment& env() { return env_; }
    const environment& env() const { return env_; }

    /// The object at `index`, a ship's part say. Beyond the table, where a ship stands too near its
    /// end for the part to be there, a free object that belongs to nothing: what is written to it
    /// is lost.
    object& beside(int index) {
        if (index >= 0 && index < capacity())
            return objects[static_cast<std::size_t>(index)];
        beyond_ = object{};
        return beyond_;
    }

    /// A free object, cleared. When the table is full it is the last slot again, uncleared (as in
    /// the original), so callers need not check for failure.
    int allocate();
    /// Removes an object (and the parts riding on it); updates the score for an enemy ship.
    void remove(int index);

    /// Everything moves one frame along its heading (parts follow the ship they ride on).
    void move_all();
    /// What each object decides and does in a frame, then turns toward what it was asked.
    void think_all();

    /// The player's cannon: a bolt from 30 units to the left (`side` even) or right (odd) of the
    /// ship at `index`, aimed to cross the ship's line of fire `range` units ahead.
    void fire_cannon(int index, int side, int range, bool heavy = false);

    /// The blasters of a craft the player flies (a fighter has two): `count` bolts of 10 damage
    /// that live a frame, from the craft at `index`, in the same way as the cannon's. Each bolt is
    /// a barrel's: the first from the left, the next from the right, and so on.
    void fire_blasters(int index, int count, int range);

    /// The player's ship launches a weapon of `type` (0..2) at the object `target` (needed only by
    /// a homing one; pass -1 for none). It leaves from under the ship. The caller keeps the
    /// ammunition. At most four unguided weapons may be in flight; a fifth is not made.
    /// @return the new object's index, or -1 if none was made.
    int launch_missile(int type, int target);

    /// The escape pod leaves the ship (it goes from under it, as a kamikaze does) and flies for
    /// twice the frame ticks, then an event `pod_ready` says its time is up.
    /// @return the pod's index, or -1 if none was made.
    int launch_pod();
    /// The probe (the original's P key): a craft that flies straight ahead at speed 150 for three
    /// times the frame ticks, then is gone with an event `probe_ready`. It is not flown.
    /// @return the probe's index, or -1 if none was made.
    int launch_probe();

    /// One bolt of the cannon or the blasters (`side` picks the barrel as in `fire_cannon`).
    int fire_bolt(int index, int side, int range, std::int16_t damage, std::int16_t life);

    /// The player's main gun: one bolt of `damage`, speed 300, from 100 units ahead of the ship,
    /// that lives four frames. Firing it alarms the enemy ships (see `gun_alarm`).
    /// @return the bolt's index, or -1 if the table is full.
    int fire_main_gun(int damage);

    /// The state of the fight (the original's variable): 2 is the fight itself; 3 means an enemy
    /// ship has been hurt past its hull and is running (the fight ends when none are left, and the
    /// reward is worked out from `retreat_score`, the score at that moment). 0 and 1 are the
    /// approach: nobody has fired yet, and in 1 the enemy has warned the player off and is counting
    /// down (see `approach_step`). Enemy ships act only in 2 and later.
    int phase = 2;

    /// The lines the approach puts up (events of kind `message`).
    enum class message {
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
    } approach;
    /// Frames of warning left before the enemy opens fire.
    std::int16_t warning_clock = 0;
    /// How the species answers being approached (the fight is given it as it begins).
    approach_rules approach_answer;
    /// One frame of the approach: in phase 0, with a ship picked out and power in the ship, the
    /// enemy warns the player off (unless a treaty or the species forbids it) and phase 1
    /// begins; in phase 1 the warning counts down (back to 0 if the power fails), and when it ends
    /// the enemy opens fire (phase 2).
    void approach_step();
    /// The player picks a weapon (0..2 the missiles, 3 the main gun) or fires it. In phase 0 or 1
    /// that opens hostilities (phase 2), unless a treaty or the species forbids it.
    /// @return false if the weapon may not be used just now.
    bool weapon_chosen(int weapon);
    int retreat_score = 0;
    /// Damage the player's ship's systems have taken so far (the original's variable): it adds to
    /// what the wreckage gives up.
    int absorbed = 0;
    /// A probe is on its way (Hyperspeed launches no other until it reports).
    bool probe_out = false;
    /// The seven items (or 0xFF for none) this species' wreckage can give, one picked at random for
    /// each piece of salvage.
    std::array<std::uint8_t, 8> salvage{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    /// The end of the fight: announces it (once), salvages the wreckage (how much depends on the
    /// score and on what the player's ship has suffered, picked at random from `salvage`) and
    /// puts the phase back to 0.
    void finish(message text);
    /// Has the end of the fight been announced (the original's variable)? It is, once the enemy's
    /// leader (a carrier or mothership) is destroyed: then every enemy and shot is cleared away.
    bool over = false;
    /// Which of the original's four set-ups this fight is; a hurt ship runs only from
    /// level 2.
    int level = 2;
    /// How far the player's ship can see its fight-mates (the original's variable): 250 from the
    /// ship's seat.
    int sight;

    /// Where the player's eye is from the ship's centre, along the ship's own axes (`x` to its
    /// right, `y` ahead, `z` up); zero is the centre. The view, the sights, the radar and the main
    /// gun's bolt go from `eye_of(0)`; what touches what does not.
    std::array<std::int16_t, 3> eye_offset{};
    /// The object `i` as an eye: for the ship, a copy of it with its place moved to the eye's; for
    /// anything else (a craft the player flies) the object itself.
    object eye_of(int i) const;

    /// What the player's ship has in its sights: the nearest object that is not the player's
    /// side, a shot or a fixed part, within about 22 degrees of where the ship points, in both
    /// directions.
    struct sighting {
        int index = 0;                ///< the object (0 if there is none)
        std::uint16_t reach = 0x7FFF; ///< its distance
        std::int16_t gap = 0x7FFF;    ///< its distance less its own size
    };
    /// What the sights of the object `eye` (the ship, or a craft the player is flying) are on.
    sighting in_sight(int eye = 0) const;

    /// An enemy ship at `index` that is `gap` away from the player turns tail: it is taken out of
    /// the fight when it has gone more than 4000 units, and the fight is now one the enemy is
    /// running from.
    void flee(int index, std::int16_t gap);

    /// The game's slow beat: it counts `move_ticks` each frame and, every 16 or so, gives a beat
    /// number (turrets look for missiles only on some beats). 0xFFFF is "no beat this frame".
    std::uint16_t beat = 0xFFFF;
    int beat_clock = 0;
    std::uint16_t beat_count = 0;
    void advance_beat() {
        beat_clock += env_.move_ticks;
        if (beat_clock > env_.numbers.beat_length) {
            beat_clock -= env_.numbers.beat_length;
            beat = beat_count++;
        } else {
            beat = 0xFFFF;
        }
    }

    /// What the enemy ships notice of the main gun: for three frames after a shot they may leave
    /// off (`alarm_frames`), and in the frame of the shot itself they may swerve (`fired_now`).
    /// `end_frame` runs the countdown.
    int alarm_frames = 0;
    bool fired_now = false;
    void end_frame() {
        advance_spin();
        held = std::any_of(beams.begin(), beams.end(),
                           [this](const auto& beam) { return beam.second == viewpoint; });
        fired_now = false;
        if (alarm_frames != 0)
            --alarm_frames;
    }

    /// Objects of the player's weapons that are in flight (at most 20), and the unguided ones among
    /// them (at most 4), by index, oldest first.
    std::vector<int> launched, unguided;

    /// The object the player is looking from and steering: 0 is the ship, anything else a missile
    /// of the player's (the original's variable). When it is gone, or hits something, this goes
    /// back to 0 and an event says so.
    int viewpoint = 0;
    /// A beam was on what is being flown in the last frame: it cannot be turned, the main gun does not fire and a
    /// missile cannot be given up.
    bool held = false;
    /// Gives up the flown missile `craft`: it is gone (the caller returns it to the store). Not while held.
    bool give_up(int craft) {
        if (held)
            return false;
        remove(craft);
        return true;
    }
    /// Takes back the unguided missiles still flying, at the end of a fight. @return how many.
    /// With `by_type` given, each craft taken back is also counted in the place of its kind of
    /// launch (the kinds a game has).
    int take_back_unguided(std::array<int, weapon_stats::types>* by_type = nullptr);
    /// The speed a flown craft takes to match `target`: the target's, but no more than the craft can go.
    int matching_speed(int craft, int target) const {
        return std::min<int>(objects[static_cast<std::size_t>(target)].speed,
                             objects[static_cast<std::size_t>(craft)].top_speed);
    }
    int last_struck = 0; ///< the flown missile that hit most recently

    /// The sound of a shot at `target`: it is heard only when the shot is aimed at what the player looks from
    /// (the ship, or the missile being flown), as in the original.
    void shot_heard(int target) {
        if (target == (viewpoint == 1 ? 0 : viewpoint))
            emit(event::kind::sound, 4);
    }

    /// A shot's frame: homing, whatever it hits, and the end of its life.
    void shot_step(int index);

    /// A frame of one of the player's ships or craft meeting others at least its own size in kind:
    /// one it has run into puts it back where it was. The player's ship stops dead against a large
    /// one; otherwise what is being flown is thrown back and damaged.
    void collide(int index);

    /// A craft of the player's that has strayed too far from the ship turns back toward it.
    void come_home(int index);

    /// The ship's own boxes, as a chain of spheres inside them, against `other`'s boxes: whether
    /// the ship touches it. (Used where the game asks for `player_box_bumps`.)
    bool player_touches(const object& other, std::span<const hit_box> boxes) const;

    /// The player's ship has run into the large hull at `other`, closing on it at `closing` (the
    /// speed of the two together, in speed units): it is hurt in proportion, thrown back away from
    /// it and slowed, and not stopped dead. (Used where the game gives `bump_full_speed`.)
    void rebound_player(int other, int closing);

    /// The ship that last bumped the player's ship (-1: none) and the frames since.
    int bumped_by = -1, bumped_frames = 0;
    /// Frames left in which a further bump does not count.
    int bump_rest = 0;

    /// What is left of the throw back after a collision: frames to go, how far it moves what is
    /// being flown each frame, and by how much that lessens.
    struct bounce_state {
        std::int8_t frames = 0;
        std::array<std::int16_t, 3> step{}, fall{};
    } bounce;

    /// A destroyed object is replaced by an explosion at its position.
    void explode(int victim);

    /// The model to draw for an explosion's next frame (6 plus the frame counter); advances it.
    std::uint16_t next_explosion_model(int index);

    /// Is any object still on the given side?
    bool side_alive(int owner) const;

    /// Called with an enemy ship's index to let its species' AI decide.
    std::function<void(world&, int)> enemy_ai;
    /// Called at the start of removing an object, while it still stands, so that a species can keep
    /// its own records of its ships.
    std::function<void(world&, int)> on_remove;

    /// Records the second-to-last species of ships keeps: two chains of a leader and up to four
    /// followers each, as object indices (0: none), and a guard against the chain collapsing twice.
    std::array<std::uint8_t, 10> chain{};
    std::uint8_t chain_guard = 0;

    /// Records of the species that launches drones: how many drones are out, and, for each of its two
    /// kinds of launcher, which side the next missile leaves from (they alternate, and the original
    /// keeps them from one fight to the next).
    std::int16_t drones = 0;
    std::array<std::uint8_t, 2> launch_side{};
    /// The carrier the escorts of the species that keeps one follow (the last one set up), or -1.
    std::int16_t leader = -1;

    /// The player's ship is hit by `damage` from the direction `from` (relative to its heading),
    /// struck by `how` (only told, with `player_struck`: the hit is the same whatever struck).
    void hit_player(std::int16_t damage, std::int16_t from, event::blow how);

    /// A ship at `index` that is `gap` from the player looks for the nearest of the player's other
    /// craft (missiles, kamikazes, fighters) that is closer, and makes it its target; otherwise the
    /// player is.
    void retarget_nearest(int index, std::int16_t gap);

    /// Beams drawn this frame, as (from, to) object indices. They and the ray stay, to be drawn, until the next
    /// frame's thinking (or `clear_lights`).
    std::vector<std::pair<int, int>> beams;
    /// A ray from a part of the enemy's on what is being flown in the frame just thought: the
    /// part it comes from, or `ray_struck` when it did its harm (the view flares).
    static constexpr int ray_struck = -1;
    std::optional<int> ray;
    /// Puts out the frame's beams and ray.
    void clear_lights() {
        beams.clear();
        ray.reset();
    }

    /// The countdown of a species that makes demands: from level 2 the ship at index 2 counts a
    /// number of frames down, and each time it runs out asks for one component more than before.
    std::int16_t demand_count = -1, demand_clock = 0; ///< a count of -1 means nothing is demanded
    /// The player answers a demand by giving up that many components. That ends the fight: the
    /// enemy ships leave and the phase becomes 4.
    /// @return the number of components to give up, or -1 if nothing was demanded (or the fight is
    /// already over).
    int surrender();
    void begin_demand();
    void tick_demand();

    /// Nine angles that turn all the time at different rates (the original keeps them for parts of
    /// models that spin); some ships steer parts by them. Index i turns by 0x80 * (i + 1) a tick
    /// (times the ticks of the frame).
    std::array<std::int16_t, 9> spin{};
    void advance_spin() {
        for (std::size_t i = 0; i < spin.size(); ++i)
            spin[i] = static_cast<std::int16_t>(spin[i] + env_.move_ticks * env_.numbers.spin_rate *
                                                              static_cast<int>(i + 1));
    }

    void emit(event::kind what, int value = 0) { events.push_back({what, value}); }
    /// Tells that the object at `index` is destroyed (`ship_destroyed`), with its model and, where
    /// it is an enemy's ship or a part of one, the enemy's species. (Only told: nothing changes.)
    void emit_destroyed(int index) {
        const auto& o = objects[static_cast<std::size_t>(index)];
        const int owner = o.owner & 0x7F;
        events.push_back(
            {event::kind::ship_destroyed, index, o.model, o.category > 2 && owner > 1 ? owner : 0});
    }

private:
    object beyond_{}; ///< (see `beside`)
    environment env_;
    void part_follows(int index, int parent);
};

/// The player's own two records, as the flight set-up creates them.
void spawn_player(world& w);

} // namespace starspeed::games::combat
