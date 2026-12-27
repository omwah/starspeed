#pragma once
/// The rules a mod written in Lua can override (`ss.override`), each as plain structs of what it is
/// given and what it answers. A struct names its fields in `fields`, and a Lua table with those
/// names stands for it.
#include "games/common/hooks/ids.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::hooks::points {

/// `travel.fuel_for`: what the spindrive burns for a stretch.
struct travel_fuel_for_args {
    int length = 0;        ///< the stretch
    int working_pairs = 0; ///< working pairs of turbines and accelerators
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("length", s.length);
        f("working_pairs", s.working_pairs);
    }
};
struct travel_fuel_for_result {
    int fuel = 0;
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("fuel", s.fuel); }
};

/// `travel.legs`: the stretches a journey is flown in.
struct travel_legs_args {
    int distance = 0;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("distance", s.distance);
    }
};
struct travel_legs_result {
    std::vector<int> legs; ///< stretch lengths in flying order
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("legs", s.legs); }
};

/// A system as `travel.roll_encounter` sees it.
struct encounter_system {
    std::int16_t x = 0, y = 0, z = 0;
    species_number species = no_species; ///< whose it is
    bool lives = false;                  ///< that species has a system left
    int number = -1;                     ///< its place in the cluster's file, from 0
    /// A script that hands `base` a list of its own from before there was a number still may.
    static bool may_lack(std::string_view field) { return field == "number"; }
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("x", s.x);
        f("y", s.y);
        f("z", s.z);
        f("species", s.species);
        f("lives", s.lives);
        f("number", s.number);
    }
};
/// `travel.roll_encounter`: what the ship meets at the end of a leg.
struct travel_roll_encounter_args {
    int cluster = 1;
    std::array<std::int16_t, 3> position{}; ///< the ship
    std::vector<encounter_system> systems;  ///< the cluster's, in its file's order
    std::vector<int> treaties;              ///< the species with a signed treaty
    int forced = 0; ///< the species that has set out to find the ship (0: none)
    /// Whether the leg's chance passed. In a game with `journey_meetings` the program rolls it before the hook is asked
    /// (a hook that meets someone whatever the chance, such as a gauntlet, ignores it, and `base(args)` meets no one when it
    /// is false); in the original games the roll draws it, and it is true.
    bool met = true;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("cluster", s.cluster);
        f("position", s.position);
        f("systems", s.systems);
        f("treaties", s.treaties);
        f("forced", s.forced);
        f("met", s.met);
    }
};
struct travel_roll_encounter_result {
    species_number species = -1; ///< the species met, or -1 for nothing
    int level = 3;               ///< 2 near a base, 3 in deep space
    int forced = 0;              ///< the species still looking for the ship after this
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
        f("level", s.level);
        f("forced", s.forced);
    }
};

/// `travel.attacks`: whether a species met pulls the ship out of the drive.
struct travel_attacks_args {
    int cluster = 1;
    species_number species = no_species;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("cluster", s.cluster);
        f("species", s.species);
    }
};
struct travel_attacks_result {
    bool attacks = false;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("attacks", s.attacks);
    }
};

/// `travel.answers_hail`: whether a fleet met on a journey answers a hail (a game with `journey_meetings`).
struct travel_answers_hail_args {
    int cluster = 1;
    species_number species = no_species;
    bool attacks = false; ///< what the fleet decided when it was met
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("cluster", s.cluster);
        f("species", s.species);
        f("attacks", s.attacks);
    }
};
struct travel_answers_hail_result {
    bool answers = false;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("answers", s.answers);
    }
};

/// `travel.meeting_seconds`: how long a meeting lasts when it is not hailed.
struct travel_meeting_seconds_args {
    int cluster = 1;
    species_number species = no_species;
    int seconds = 10; ///< the cluster's number
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("cluster", s.cluster);
        f("species", s.species);
        f("seconds", s.seconds);
    }
};
struct travel_meeting_seconds_result {
    int seconds = 10;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("seconds", s.seconds);
    }
};

/// The answer of a rule that answers nothing: whatever the function returns will do.
struct nothing {
    template <class Self, class Field> static void fields(Self&, Field&&) {}
};

/// `trade.prices`: what a species charges for its items and pays for the ship's (0: not traded).
/// The lists have one price for each item of the game's list of items (23 for the original games),
/// and the answer must be as long.
struct trade_prices_args {
    species_number species = no_species;
    std::vector<std::uint8_t> sells; ///< the game's own
    std::vector<std::uint8_t> buys;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
        f("sells", s.sells);
        f("buys", s.buys);
    }
};
struct trade_prices_result {
    std::vector<std::uint8_t> sells;
    std::vector<std::uint8_t> buys;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("sells", s.sells);
        f("buys", s.buys);
    }
};

/// An item a species will not give, and what it says of it.
struct trade_refusal {
    std::string item; ///< the item's id
    std::string message;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("item", s.item);
        f("message", s.message);
    }
};
/// `trade.refuse`: what a species will not give while the trading table holds what it does.
struct trade_refuse_args {
    species_number species = no_species;
    std::vector<std::string> offered;   ///< the id of every unit the player offers
    std::vector<std::string> requested; ///< the id of every unit asked for
    std::vector<trade_refusal> refused; ///< what the game's own rows refuse
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
        f("offered", s.offered);
        f("requested", s.requested);
        f("refused", s.refused);
    }
};
struct trade_refuse_result {
    std::vector<trade_refusal> refused;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("refused", s.refused);
    }
};

/// `trade.acceptable`: whether a deal is made.
struct trade_acceptable_args {
    int offered = 0;   ///< what the offer is worth
    int requested = 0; ///< what the goods asked for cost
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("offered", s.offered);
        f("requested", s.requested);
    }
};
struct trade_acceptable_result {
    bool acceptable = false;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("acceptable", s.acceptable);
    }
};

/// `combat.damage_unit`: how much damage breaks one point of the player's ship.
struct combat_damage_unit_args {
    int cluster = 1;
    std::int64_t score = 0; ///< the expedition's time
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("cluster", s.cluster);
        f("score", s.score);
    }
};
struct combat_damage_unit_result {
    int unit = 0; ///< 1 to 32767
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("unit", s.unit); }
};

/// `combat.hit_amount`: how much of a hit reaches the ship's systems.
struct combat_hit_amount_args {
    species_number species = no_species; ///< whose shot (0: no enemy)
    int amount = 0;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
        f("amount", s.amount);
    }
};
struct combat_hit_amount_result {
    int amount = 0;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("amount", s.amount);
    }
};

/// `mining.mine`: mining a deposit. What describes the state (`deposit`, `pods`, `stock`, `cargo`)
/// is written back as the function returns it.
struct mining_mine_args {
    int deposit = 0xFF; ///< the chosen deposit's byte (255: none)
    int pods = 0;
    std::array<int, 5> stock{}; ///< ore taken so far, by kind
    std::vector<int> cargo; ///< the carried goods in the hold: one count for each carried item of
                            ///< the game's list (4 for the original games)
    bool in_view = true, is_current = true, minable = true;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("deposit", s.deposit);
        f("pods", s.pods);
        f("stock", s.stock);
        f("cargo", s.cargo);
        f("in_view", s.in_view);
        f("is_current", s.is_current);
        f("minable", s.minable);
    }
};
struct mining_mine_result {
    std::string result; ///< "mined", or why not
    int deposit = 0xFF;
    int pods = 0;
    std::array<int, 5> stock{};
    std::vector<int> cargo; ///< as long as the argument's
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("result", s.result);
        f("deposit", s.deposit);
        f("pods", s.pods);
        f("stock", s.stock);
        f("cargo", s.cargo);
    }
};

/// `ending.ends_at`: whether reaching a system ends the game.
struct ending_ends_at_args {
    int system = 0; ///< its place in the cluster's file
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("system", s.system);
    }
};
struct ending_ends_at_result {
    bool ends = false;
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("ends", s.ends); }
};

/// `talk.action`: an action a conversation asks for.
struct talk_action_args {
    species_number species = no_species;
    std::string name; ///< before the first ':'
    std::string arg;  ///< what follows it
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
        f("name", s.name);
        f("arg", s.arg);
    }
};
struct talk_action_result {
    bool handled = false;
    std::string follow_up; ///< "", "trade", "trade_special:<table>" or "ending"
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("handled", s.handled);
        f("follow_up", s.follow_up);
    }
};

/// `talk.insert`: what the "%s" of a node's text stands for.
struct talk_insert_args {
    species_number species = no_species;
    int node = 0;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
        f("node", s.node);
    }
};
struct talk_insert_result {
    std::string text;
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("text", s.text); }
};

/// `world.leg_flown`: what happens as time passes.
struct world_leg_flown_args {
    int time = 0; ///< what the leg added to the expedition's time
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("time", s.time); }
};

/// `world.arrived`: what happens on reaching a system.
struct world_arrived_args {
    int system = 0; ///< its place in the cluster's file
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("system", s.system);
    }
};

/// `world.fight_won`: what follows a fight won (one that counts, outside the first cluster).
struct world_fight_won_args {
    species_number species = no_species;
    int level = 0;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
        f("level", s.level);
    }
};
struct world_fight_won_result {
    bool mend = false; ///< whether the ship's broken panels are mended
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("mend", s.mend); }
};

/// `species.settle_tally`: what a conversation has tallied is folded into the species' record.
struct species_settle_tally_args {
    species_number species = no_species;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
    }
};

} // namespace starspeed::games::hooks::points
