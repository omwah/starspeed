#pragma once
// What differs between the games the lightspeed engine runs, named by what it changes, so the engine asks
// "does this game rotate its status words?" and never "is this Hyperspeed?". The one place that looks at which
// game it is is `game_profile::for_build`.
#include <cstdint>
#include <optional>
#include <string_view>

namespace starspeed::games {

struct game_profile {
    const char* dialog_set = "species";   ///< which species-dialog table the game uses
    const char* sound_description = "lightspeed"; ///< which shipped AdLib driver description it uses
    std::uint16_t hit_box_table = 0x888; ///< where the collision boxes' table of box lists is in its block
    int standings_cap = 18;             ///< how many species a conversation's screen clamps standings for
    bool hyperspeed_combat_rules = false; ///< the fight rules and approach lines of the later game
    bool rotated_status_words = false;  ///< the status page's words are reordered
    bool reads_new_text = true;         ///< the ending's text has a second (new) part
    bool warning_first_refusals = false; ///< the approach's stretch begins at the warning, with a second refusal
    bool own_ending = false;            ///< the ending and status page are the game's own screens
    bool extra_species = false;           ///< the second set of species is started with the world
    bool later_clusters = false;        ///< clusters 3 and 4 exist (with their own events and chart eye)
    bool arrival_events = false;        ///< arriving at a system can raise events
    bool contact_makes_colony = true;   ///< a first contact marks the system as holding a colony of its species
    bool conquest_exceptions = false;   ///< some beaten bases keep their system, and a taken one changes its mark
    bool event_driven_species = false;    ///< species act through the events table, not the first cluster's settling
    const char* panels_mended_var = "panels_mended"; ///< what a conversation reads once the panels have been mended
    bool signed_colour_steps = false;   ///< the ending's gradients round a falling step toward nothing
    bool flagless_talks = false;        ///< some talks do not set the fight flag
    bool v3_save_layout = false;        ///< the original's saved game has the later layout
    bool own_door_colours = false;      ///< the doors of the bay bring their own colours
    bool silent_viewer_end = false;     ///< the ship viewer is left without its closing sound
    bool later_tune_order = false;      ///< species 21 to 26 have their conversation tunes in another order
    /// The ending's first sound: the four of the scene, the three of the outcomes and the page's follow it.
    int ending_cue = 0x2F;
    /// The cues the ending's tune moves on by, counted from `ending_cue`: at four steps of its scene,
    /// with its page, and one of the three outcomes.
    static constexpr int ending_scene_cues = 4, ending_outcome_after = 5, ending_page_after = 8;
    /// The tune of the opening, and the cue by which Hyperspeed's briefing moves it on as it ends.
    static constexpr int opening_tune = 2, briefing_end_cue = 74;
    int opening_next_cue = 0; ///< the cue that moves the opening's tune on, if one does
    /// What is heard as a game is started from the first menu, and whether the stars rush past first.
    int menu_departure_cue = 5;
    bool menu_star_rush = true;
    /// A species' conversation tune.
    int talk_tune(int species) const {
        if (later_tune_order && species >= 21 && species <= 26)
            return species == 26 ? 49 : 29 + species;
        return 28 + species;
    }
    int ship_hum = 0x39, craft_hum = 0x38; ///< the engines' note, heard from the ship and from a craft
    /// The sounds of the arrival at the home base: the bay's, its other turn, the bay's doors as they begin to
    /// open and once they are open.
    int bay_cue = 0x3A, bay_turn_cue = 0x3B, doors_cue = 0x3C, doors_open_cue = 0x3D;

    /// The profile for a game build, or nothing if the engine does not run it.
    static std::optional<game_profile> for_build(std::string_view id) {
        game_profile p;
        if (id == "lightspeed-1990")
            return p;
        if (!id.starts_with("hyperspeed"))
            return std::nullopt;
        p.dialog_set = "hs_species";
        p.sound_description = "hyperspeed";
        p.hit_box_table = 0xB62;
        p.standings_cap = 30;
        p.hyperspeed_combat_rules = p.rotated_status_words = p.warning_first_refusals = p.own_ending = true;
        p.extra_species = p.later_clusters = p.arrival_events = p.event_driven_species = p.flagless_talks = true;
        p.signed_colour_steps = true;
        p.panels_mended_var = "row.9.8";
        p.v3_save_layout = true;
        p.own_door_colours = true;
        p.silent_viewer_end = true;
        p.ship_hum = 0x45, p.craft_hum = 0x44;
        p.bay_cue = 0x46, p.bay_turn_cue = 0x47, p.doors_cue = 0x48, p.doors_open_cue = 0x49;
        p.reads_new_text = false;
        p.later_tune_order = true;
        p.ending_cue = 0x3B;
        p.opening_next_cue = briefing_end_cue;
        p.menu_departure_cue = 1;
        p.menu_star_rush = false;
        p.contact_makes_colony = false;
        p.conquest_exceptions = true;
        return p;
    }
};

} // namespace starspeed::games
