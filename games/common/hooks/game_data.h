#pragma once
#include "games/common/campaign/attacks.h"
#include "games/common/campaign/encounters.h"
#include "games/common/combat/fight_options.h"
#include "games/common/hooks/ids.h"
#include "games/common/hooks/traits.h"
#include "games/common/trade/trade.h"

#include <cstdint>
#include <map>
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
};

/// The sounds the screens ask for by number, where a game's data can differ. Not settled.
struct cue_table {
    /// The tune of the opening.
    static constexpr int opening_tune = 2;
    /// Counted from `ending`: the cues of the ending's scene at four of its steps, one of three for
    /// the outcomes, and the page's.
    static constexpr int ending_scene_cues = 4, ending_outcome_after = 5, ending_page_after = 8;
    int ending = 0x2F;      ///< the ending's first sound
    int opening_next = 0;   ///< what moves the opening's tune on (0: nothing does)
    int menu_departure = 5; ///< heard as a game is started from the first menu
    int ship_hum = 0x39;    ///< the engines heard from the ship
    int craft_hum = 0x38;   ///< and from a craft
    int bay = 0x3A;         ///< the arrival at the home base
    int bay_turn = 0x3B;    ///< its other turn
    int doors = 0x3C;       ///< the bay's doors begin to open
    int doors_open = 0x3D;  ///< and are open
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
    int save_layout = 1; ///< which layout the original's saved game has: 1 or 3
    bool talks_carry_ship_stores =
        false; ///< its conversations read and change what the ship carries, as variables
    bool stock_taken_everywhere = false; ///< a conversation's call to take stock is answered in
                                         ///< every cluster, not the first alone
    bool fight_counts_in_rows = false; ///< what is counted of a species' fights is kept in its row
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
    cue_table cues;
    front_options front;
    program_data program;

    /// The price rows the data gives, by the species' name; a species without one trades at the program's.
    std::map<std::string, trade::price_row> prices;

    /// Whether a species attacks in a cluster: its own rule, or else the cluster's for species without one.
    const common::attack_rule& attack_rule_of(int cluster, int species) const {
        if (const auto* s = traits(species))
            if (const auto it = s->attacks.find(cluster); it != s->attacks.end())
                return it->second;
        for (const auto& c : clusters)
            if (c.number == cluster)
                return c.unlisted_attacks;
        static const common::attack_rule always;
        return always;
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
