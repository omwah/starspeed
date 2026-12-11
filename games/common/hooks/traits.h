#pragma once
#include "games/common/campaign/attacks.h"
#include "games/common/campaign/rating_weights.h"
#include "games/common/combat/fight_outcome.h"
#include "games/common/combat/fight_traits.h"
#include "games/common/hooks/ids.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

/// What is known of a species and of a cluster, as data: what the rules ask instead of comparing numbers. Not
/// settled; the data files give only some of these so far.
namespace starspeed::games::hooks {

/// Which random numbers pass, and whether a species met on a journey attacks (the travel rules decide by them).
using common::attack_rule;
using common::draw_test;

using combat::hit_effect;

/// What a species is worth in the rating of an expedition.
using common::rating_weights;

/// How a species is shown; the rules never read this.
struct presentation_traits {
    /// Its fleet's files by level (the last serves the levels past it; none: the file named for the
    /// species' short name serves them all). The ships' models and their colours go by this name.
    std::vector<std::string> fleet_files;
    std::string models_file;   ///< another file the ships' models come from (the colours stay the
                               ///< fleet's own)
    std::string cloak_palette; ///< the colours of its fading ships
    /// For a species the ship viewer's own data lists no ships of: which of its models are its
    /// ships.
    std::vector<int> viewer_models;
    int viewer_pitch = 0;     ///< how far the viewer tips its ships
    int viewer_lights = 0xFF; ///< which of its ships' lit parts the viewer shows, a bit each
    std::map<int, int> viewer_model_lights; ///< ... for these models
    bool centred_translator = false;
    bool translator_shows_standing =
        false; ///< (the first two clusters) the translator is coloured by the standing
    std::optional<int> talk_tune;
};

struct species_traits : combat::fight_traits { // (the base: what a fight asks)
    species_number number = no_species;
    std::string name;          ///< its name in code and data; never shown
    std::vector<int> clusters; ///< the clusters it lives in
    std::string fight;         ///< the name of the maker of its fight rules
    std::string stats;         ///< its name in `ship_stats.json` (empty: its numbers are in the player's files)

    // Journeys.
    bool never_met_on_journeys = false;
    /// A fleet of it met on a journey may be hailed: the ship is held in the cockpit for a while
    /// (whether the fleet attacks or not) and a key opens a conversation with it, whose end decides
    /// between a fight and flying on.
    bool hailable = false;
    /// In a meeting that may be flown (see `fight_numbers::meeting_still_frames`) a fleet of it
    /// does not hail a ship that approaches: it warns it off, in its `approach` line, and the fight
    /// begins.
    bool warrior = false;
    std::map<int, attack_rule> attacks; ///< by cluster

    // Conquest and what follows a fight (the names are of handlers a module registers).
    bool takes_no_system = false;
    std::string spared_base;
    std::string aftermath;

    /// The bytes of its record as a new game sets them, by their offset (the first is its
    /// standing).
    std::map<int, int> starting_record;

    /// What a fight with it leaves in the world when it ends won, lost or paid off (none: the
    /// species' own rules, as the original games' stay).
    combat::fight_outcomes outcomes;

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
    /// For a species with no rule of its own here (none given: `always`, or in a game with `journey_meetings` a
    /// chance of a quarter).
    std::optional<attack_rule> unlisted_attacks;
    std::string name;                ///< its name on the menus
};

} // namespace starspeed::games::hooks
