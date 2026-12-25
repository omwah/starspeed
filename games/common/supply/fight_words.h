#pragma once
// What a fight says, in the game's words, and what a beaten fleet leaves behind.

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// The lines of the approach to a fleet: the warning, the opening of hostilities, the refusal for
/// a treaty, the refusal of a species that never fights, and a second refusal (empty where there
/// is none).
struct approach_lines {
    std::array<std::string, 4> lines;
    std::string second_refusal;
};

/// The lines of a demand for goods: the refusal, the demand's two halves, and the demand met.
struct demand_lines {
    std::string refused, first_half, second_half, met;
};

/// What a hailable fleet's cockpit says as the fleet comes near on a journey: `closing` while it
/// bears down on the ship (a key hails it), `passing` while it goes by without attacking. In a
/// meeting the ship may fly, `approach` is said when the ship approaches the fleet: a talking
/// species hails and asks what the ship is doing, a warrior species warns the ship off (empty:
/// nothing is said).
struct hail_lines {
    std::string closing, passing, approach;
    /// What the cockpit says while the ship stays in the drive with the fleet near (a game with
    /// `meetings_warn_first`); empty: `passing`.
    std::string warning;
};

/// The words of the readout that guides the pilot into a docking port; an empty one is said in
/// English.
struct port_readout_words {
    std::string distance, right, up, ahead, angle, closing;
    std::string metres, metres_a_second, degrees;
    std::string position_lamp, angle_lamp, speed_lamp;
    friend bool operator==(const port_readout_words&, const port_readout_words&) = default;
};

/// The words of the cockpit's hoist (`hoist` of the cockpit layout): its name as the pointer is on
/// it, and what the console says where the pilot may not leave the controls by it: with a fleet
/// near, in the drive, with a craft or a probe out, and in a call. An empty one is said in English.
struct hoist_words {
    std::string name, fleet, drive, craft, call;
    friend bool operator==(const hoist_words&, const hoist_words&) = default;
};

/// Content a game does not have is empty.
struct fight_words {
    /// The approach as a game says it whose lines begin at the hail, and as one says it whose
    /// lines begin at the warning (`rules.warning_first_refusals` chooses).
    std::optional<approach_lines> from_the_hail, from_the_warning;
    demand_lines demand;
    std::string surrender, fleet_gone, fleet_destroyed;
    std::string pod_needs_home; ///< what the pod key says when there is no home base to go to
    std::string detail_level, frame_rate;
    std::string probe_launched, probe_no_reply; ///< the probe key's lines
    /// What the console says when a hail of a fleet met on a journey gets no answer (a game with
    /// `journey_meetings`, where the hail key is not the probe key; empty: English).
    std::string hail_no_reply;
    /// What the console says when the probe is refused for want of one to spend (the rules
    /// `warning_probe_spends` and `probes_always_spend`; empty: nothing is said).
    std::string probe_none;
    /// What the chart says when a journey is chosen while a fleet is meeting the ship in the drive (a game with
    /// `journey_meetings`; empty: English).
    std::string fleet_near;
    std::string hold_on, hold_off; ///< what the attitude hold key says (empty: English)
    std::string assist_on, assist_off; ///< what the flight assist key says (empty: English)
    /// The wide fight's craft leash and recall (empty: English): a flown craft that strays too far
    /// is turned toward the ship; the recall key brings it into its bay, and says so again when
    /// it is given up or cancelled.
    std::string leash, recall_on, recall_off, recall_failed;
    /// What the console says the first time in a fight that the turret fires by itself, "%s" for
    /// the name of the part that does (empty: nothing is said).
    std::string gunner;
    /// What the console says the first time in a fight that a fighter flies and fires by itself,
    /// "%s" for the name of the part that does (empty: nothing is said).
    std::string wingman;
    std::string wingman_tug;
    /// What the console says when the ship docks at a docking place of the system's scenery (empty:
    /// nothing is said).
    std::string docked;
    /// What the console says when the drive (or the return to the start) is asked for while a
    /// docking port holds the ship (empty: English).
    std::string undock_first;
    port_readout_words port_readout;
    /// What follows the docking line where the port holds the ship, "%s" for the name of the key
    /// or pad control that undocks (empty: English).
    std::string undock_hint;
    /// What follows that where the port can be boarded through (`port_rule::board_room`), "%s" for
    /// the key or pad control of the board action (empty: English).
    std::string board_hint;
    hoist_words hoist;
    /// A ship with a hull (`rules/ship.json`): the console's line the first time in a fight that a
    /// hit wears it, its warning when it first falls low ("%d" for the percent left) and its last
    /// line as the ship breaks up (each empty: nothing is said).
    std::string hull_hit, hull_low, hull_breached;
    /// The page after the ship is destroyed: its title, and its rows that load a game, go to the
    /// main menu and quit (each empty: English).
    std::string destroyed_title, destroyed_load, destroyed_menu, destroyed_quit;
    /// The line for each window of the ship's cockpit (`windows` of the cockpit layout, in its
    /// order) when the view goes to it; the window numbered past the list says nothing, and a game
    /// with none says nothing.
    std::vector<std::string> window_views;
    /// The words of the view's label (`view_label`) for a window that looks ahead (and for the
    /// view from the layout's eye), to the right, astern and to the left, and for the blaster
    /// turret; empty: no label for that view.
    std::string view_fore = "FORE", view_starboard = "STARBOARD", view_aft = "AFT",
                view_port = "PORT", view_turret = "TURRET";
    /// What each hailable species' cockpit says as it is met on a journey, by the species' name in
    /// `species.json`.
    std::map<std::string, hail_lines> hails;
    std::string former_name, new_name;          ///< the words of a taken system's name
    std::vector<std::uint8_t> salvage;          ///< eight items for each species, from species 2
};

} // namespace starspeed::games::supply
