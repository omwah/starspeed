#pragma once
#include "games/common/combat/approach.h"
#include "games/common/hooks/ids.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

/// What is known of a species and of a cluster, as data: what the rules ask instead of comparing numbers. Not
/// settled; the data files give only some of these so far.
namespace starspeed::games::hooks {

/// A 15-bit number is drawn and passes when `number & mask` is one of `accept`. A mask of 0 draws nothing and
/// passes.
struct draw_test {
    int mask = 0;
    std::vector<int> accept;
};

/// Whether a species met on a journey attacks.
struct attack_rule {
    enum class kind { always, never, chance, standing };
    enum class compare { at_least, above, equals, not_equals };
    kind what = kind::always;
    unsigned offset = 1; ///< the byte of the species' record compared (as a signed number)
    compare test = compare::at_least;
    int value = 0;
    draw_test chance; ///< drawn after a passing test, or alone
};

/// How a species' hits act on the player's ship.
enum class hit_effect { breaks, upsets };

/// A species' weights in the rating of an expedition, in one cluster.
struct rating_weights {
    int destroyed = 0;
    int treaty = 0;
};

/// How a species is shown; the rules never read this.
struct presentation_traits {
    std::string files;
    std::vector<int> cloak_colours;
    std::string viewer;
    bool centred_translator = false;
    std::optional<int> talk_tune;
};

struct species_traits {
    species_number number = no_species;
    std::string name;          ///< its name in code and data; never shown
    std::vector<int> clusters; ///< the clusters it lives in
    std::string fight;         ///< the name of the maker of its fight rules
    std::string stats;         ///< its name in `ship_stats.json` (empty: its numbers are in the player's files)

    // Journeys.
    bool never_met_on_journeys = false;
    std::map<int, attack_rule> attacks; ///< by cluster

    // Fights.
    combat::refusal refuses_combat = combat::refusal::no;
    bool holds_target = false;
    bool fought_unseen = false;
    bool fading_ships_hold_target = false;
    hit_effect hits = hit_effect::breaks;

    // Conquest and what follows a fight (the names are of handlers a module registers).
    bool takes_no_system = false;
    std::string spared_base;
    std::string aftermath;

    // Conversations.
    std::string talk_insert;
    std::string contact_count;
    std::set<int> flagless_in_clusters;

    // The story.
    std::string stock;
    bool never_named = false;
    bool never_displaced = false;

    std::map<int, rating_weights> rating; ///< by cluster

    presentation_traits presentation;
};

struct cluster_data {
    int number = 1;
    std::vector<std::string> events; ///< story events, by name
    attack_rule unlisted_attacks;    ///< for a species with no rule of its own here
    std::string name;                ///< its name on the menus
};

} // namespace starspeed::games::hooks
