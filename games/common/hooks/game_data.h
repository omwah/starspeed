#pragma once
#include "audio/cue_map.h"
#include "games/common/campaign/attacks.h"
#include "games/common/campaign/encounters.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/combat/fight_numbers.h"
#include "games/common/combat/fight_options.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/fleet_ships.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/ids.h"
#include "games/common/hooks/new_game.h"
#include "games/common/hooks/save_points.h"
#include "games/common/hooks/species_layout.h"
#include "games/common/hooks/traits.h"
#include "games/common/trade/rule_numbers.h"
#include "games/common/trade/trade.h"
#include "games/common/world/system_layout.h"

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::hooks {

/// The rules a game turns on or off, by name (`game.json`). All off is the first game's. Not settled; there will be
/// more.
struct rule_options {
    combat::fight_options fight;
    bool contact_makes_colony = true;    ///< a first contact marks the system as holding a colony of its species
    bool refusal_halts_throttle = true;  ///< a refused shot also brings the throttle to nothing
    bool warning_first_refusals = false; ///< the approach's lines begin at the warning, with a second refusal
    bool taken_worlds_keep_their_mark =
        false; ///< a world that was taken is shown as no species', visited or not
    bool new_name_for_taken_worlds = true; ///< a taken world's name can be replaced by a new one
    bool status_words_rotated =
        false; ///< the program's status page has two more lines before its rating
    bool resource_goals_by_cluster =
        false; ///< what a cluster asks of each resource is the program's table
    bool signed_ending_colours =
        false; ///< the ending's gradients round a falling step toward nothing
    bool fleets_stay_gone =
        false; ///< a fleet beaten at a system stays gone until the ship's next arrival
    bool journeys_must_be_paid = false; ///< the chart shows, and the drive asks, the fuel of every
                                        ///< leg together: a journey the tank cannot pay is refused
    /// A fleet met on a journey (of a species that may be hailed, in a game whose meeting may be
    /// flown) does not take the ship out of the drive: a warning is given while the ship flies on
    /// (`fight_numbers::meeting_warn_frames`), and the ship drops out only when the fleet engages
    /// or the probe is fired.
    bool meetings_warn_first = false;
    /// The probe fired in such a warning spends one of the item the fight's shape names as the
    /// probe's (`probe_item`) from the hold, and with none it is refused (the fight words'
    /// `probe_none`) and the warning goes on. Off, it costs nothing (unless
    /// `probes_always_spend`).
    bool warning_probe_spends = false;
    /// Every launch of the probe spends one of that item: one the game's flow answers with a page,
    /// one fired in a warning in the drive and a hail of a fleet the ship stands with. With none the
    /// launch is refused and `probe_none` said. Off, a probe the flow answers and a hail in a flown
    /// meeting cost nothing. The cockpit's own launches are counted by a ship of the game's own
    /// shape.
    bool probes_always_spend = false;
    /// The cockpit of the drive is at no system: the rules are not told there that the ship is at
    /// one (`world_events::at_system`) and no notice is said in it; and what an arrival that
    /// follows the drive leads to is made as the drive ends, so that what it does to the ship is
    /// done then. Off, it is made before the drive is shown.
    bool arrivals_wait_for_the_drive = false;
    /// A cockpit that has a notice to say asks for the next each time its console falls quiet out of
    /// a fight, until there is none. Off, a cockpit says one.
    bool notices_follow_each_other = false;
    /// A cockpit the drive drops the ship into with a fleet shows that fleet from the first frame.
    /// In a flown meeting its ships are drawn in the view, with the radar and the target's mark.
    /// While the view runs in from the drive, into a meeting or into an attack on a journey, the
    /// ships are where they are, not held far off with the way in. Off, a meeting has only the
    /// stars in the view, and the ships come in with the view.
    bool meetings_show_the_fleet = false;
    /// A fleet met on a journey (a species that may be hailed, in a game whose meeting may be flown)
    /// never holds the ship: the ship is in its own cockpit, flown as anywhere (the turn, the
    /// throttle, the thrusters, the weapons, the chart, the pause and the rest), with the fleet's
    /// line up. The hail key hails at once; when the fleet's time (`meeting_warn_frames`) has run,
    /// a fleet that attacks has engaged the ship (at `meeting_engage_frames`) and any other lets
    /// the ship go on. Off, the cockpit holds the ship while the fleet is near (the warning in the
    /// drive takes no orders, and the meeting that follows takes only the throttle).
    bool meetings_never_block = false;
    /// In the flow of `journey_meetings` the target's display shows one of the fleet's ships, turning, while the ship is
    /// met in the drive. On, it shows none (the console and the klaxon still tell of the fleet).
    bool meeting_scanner_off = false;
    /// A fleet met on a journey is met by the engine's own flow (see `campaign::fly_on`): the
    /// journey is cut into legs of the cluster's `leg_length`; after each leg but the last one in
    /// `meet_one_in` meets a fleet, the species and whether it attacks are decided once, and the
    /// ship, never held, may hail it (the hail key, by radio: free) or let the cluster's
    /// `meeting_seconds` run, when a fleet that does not attack lets it go and one that does
    /// ambushes it. Off in the original games; on for a pack on the common module unless its
    /// `game.json` says otherwise.
    bool journey_meetings = false;
    /// A fight of the wide world names the view at the top left of it (the window the ship looks
    /// out of, or the blaster turret; nothing in a craft's view), where the player has it on in
    /// the Settings, and the Settings have the choice. Only a game whose ship has windows or a
    /// turret has it. Off in the original games; on for a pack on the common module unless its
    /// `game.json` says otherwise.
    bool view_label = false;
};

/// How a game's screens differ in what they show. Not settled.
struct front_options {
    bool own_door_colours = false;  ///< the doors of the bay bring their own colours
    bool silent_viewer_end = false; ///< the ship viewer is left without its closing sound
    bool menu_star_rush = true; ///< the stars rush past as a game is started from the first menu
};

/// What the conversations' rules are told by a game's data.
struct talk_data {
    std::string panels_mended_var =
        "panels_mended"; ///< what a conversation reads once the panels have been mended
};

/// The fights a game sets up of its own accord, each against a species by name.
struct fixed_fights {
    std::string cockpit; ///< whose ships the empty cockpit is made with (none of them is there)
    struct opening_fight {
        std::string species;
        int level = 3;
    } opening; ///< what a new game begins in
    /// The species of the development title's fights: the first serves the title's own practice and
    /// fleet fights, the next the pair named for it.
    std::vector<std::string> development;
};

/// Where a game's own files differ in what is read from them. A module's own: a mod cannot change
/// it.
struct program_data {
    std::string conversations = "species"; ///< the list of the species' conversation graphs
    std::uint16_t hit_box_table =
        0x888;           ///< where the collision boxes' table of box lists is in its block
    int save_layout =
        1; ///< which layout the original's saved game has: 1 or 3, or 0 for a game with none
    bool talks_carry_ship_stores =
        false; ///< its conversations read and change what the ship carries, as variables
    bool stock_taken_everywhere = false; ///< a conversation's call to take stock is answered in
                                         ///< every cluster, not the first alone
    bool fight_counts_in_rows = false; ///< what is counted of a species' fights is kept in its row
    /// A pack's game that has its own rules (`own_rules` in its `game.toml`): it must give every
    /// rule number, and no rule of the original games is used unless the game's modules replace it;
    /// reaching one stops the program.
    bool own_rules = false;
    /// The most instructions a call into one of the game's scripts, or of a mod over it, may run,
    /// as a pack says in its `game.toml` (`script_instructions`; 0: no limit).
    std::uint64_t script_instructions = 0;
};

/// A game's data, as its module gives it. Not settled; it will hold more.
struct game_data {
    std::vector<species_traits> species_list; ///< the game's species, by ascending number
    /// Each species' entry as the data files give it (JSON), a later file's fields over an earlier
    /// one's; what a mod written in Lua is shown of a species.
    std::map<species_number, std::string> species_entries;
    std::vector<cluster_data> clusters;       ///< the game's clusters, by ascending number
    std::map<int, common::encounter_table> encounters; ///< who is met on journeys, by cluster
    rule_options rules;                                ///< the rules turned on or off
    talk_data talk;
    fixed_fights fights;
    audio::cue_map cues; ///< what each of the game's sounds is (`cues.json`)
    front_options front;
    program_data program;
    species_layout layout =
        species_layout::original(); ///< how the speakers are numbered and what each keeps
                                    ///< (`rules/species_fields.json`; the original games' without
                                    ///< it)
    system_layout systems = system_layout::original(); ///< the places for deposits, the kinds
                                                       ///< of deposit and the fields a system has
                                                       ///< (`rules/systems.json`)
    trade::rule_numbers numbers; ///< the tank, the craft store, the table's places and the starting
                                 ///< pods (`rules/numbers.json`)
    /// The items the game trades in (`rules/items.json`); the original games' list where it gives
    /// none. The price rows are one price long for each, and so are the holdings.
    std::shared_ptr<const trade::item_table> items = trade::item_table::original();
    bool gave_items = false; ///< whether the game gave a list of its own
    combat::fight_shape
        fight_shape; ///< the table of objects and the launched craft (`rules/fight_shape.json`)
    combat::fight_numbers fight_numbers; ///< the numbers a fight is made of (`rules/fight.json`)
    /// Which world the fights are flown in and the wide world's numbers (`rules/fight_world.json`;
    /// the original games' world without it).
    combat::fight_world fight_world;
    /// What a blow shows where it strikes, and on the window (`rules/fight_effects.json`;
    /// nothing without it).
    combat::fight_effects fight_effects;
    /// The ships of the peoples the game fights, for its script (`rules/fleet_ships.json`).
    combat::fleet_ships fleet_ships;
    combat::ship_shape ship; ///< the player's ship as the game gives it (`rules/ship.json`)
    /// Where the game may be saved (`rules/saving.json`); the originals' rule where it gives none.
    save_points saving;
    /// Where a new game starts (`rules/new_game.json`); as the game's flow or the original has it
    /// where it gives none.
    new_game_start new_game;
    /// The ship's shape resolved against the game's items (null: the game gave none, and its ship
    /// is the original games').
    std::shared_ptr<const combat::ship_layout> ship_layout;

    /// The data files of the game's own that were read from the pack itself, by name
    /// (`prices.json`): a module of the program puts its own copy only where the pack has none.
    std::set<std::string, std::less<>> pack_files;
    /// Those the pack has not, for which the module's own copy stands in.
    std::set<std::string, std::less<>> program_files;

    /// The price rows the data gives, by the species' name; a species without one trades at the program's.
    std::map<std::string, trade::price_row> prices;

    /// What single systems change in the prices of whoever trades there (the `systems` of
    /// `prices.json`), by `trade::system_key` of the system's name.
    std::map<std::string, trade::system_prices> system_prices;

    /// The price rows a conversation's offer may open the trade page with, by the offer's name
    /// (`talk_prices.json`).
    std::map<std::string, trade::price_row> talk_prices;
    /// The offers among them whose trade page puts both tables into one deal (`one_table`), so that
    /// a request of one category may be paid with items of the other.
    std::set<std::string> one_table_offers;

    /// Whether a species attacks in a cluster: its own rule, or else the cluster's for species without one. With
    /// neither, the original games' species always attack; in a game with `journey_meetings` a species attacks
    /// one time in four (a chance of 25 percent).
    const common::attack_rule& attack_rule_of(int cluster, int species) const {
        if (const auto* s = traits(species))
            if (const auto it = s->attacks.find(cluster); it != s->attacks.end())
                return it->second;
        for (const auto& c : clusters)
            if (c.number == cluster && c.unlisted_attacks)
                return *c.unlisted_attacks;
        static const common::attack_rule always;
        static const common::attack_rule a_quarter = [] {
            common::attack_rule rule;
            rule.what = common::attack_rule::kind::chance;
            rule.chance.percent = 25;
            return rule;
        }();
        return rules.journey_meetings ? a_quarter : always;
    }

    /// Who is met in a cluster (null: no one).
    const common::encounter_table* encounters_of(int cluster) const {
        const auto it = encounters.find(cluster);
        return it == encounters.end() ? nullptr : &it->second;
    }

    /// What is known of a species (null for one the game does not have).
    const species_traits* traits(species_number number) const {
        for (const auto& s : species_list)
            if (s.number == number)
                return &s;
        return nullptr;
    }
    /// The species of that name, or `no_species`.
    species_number species_of(std::string_view name) const {
        for (const auto& s : species_list)
            if (s.name == name)
                return s.number;
        return no_species;
    }
    /// The highest number a species has (`no_species` without any).
    species_number last_species() const { return species_list.empty() ? no_species : species_list.back().number; }
};

} // namespace starspeed::games::hooks
