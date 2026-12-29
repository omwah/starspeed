#include "games/common/ui/ui.h"

#include "render/raster.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <map>

namespace starspeed::games::ui {

const std::vector<binding_entry>& binding_table() {
    // Where an action is used: the fight (1), the menus and the trading screens (2), or both; the
    // trading page's own reading of the menu keys (8), which tells a key from a click and the space
    // bar from the other choosing keys; a room (16); a call at full screen (32); a free camera and
    // photo mode (64); the star map in three dimensions (128).
    static const std::vector<binding_entry> table{
        {"ui.up", {"key:up", "pad:dpad_up"}, "Menus: move up", 2 | 16},
        {"ui.down", {"key:down", "pad:dpad_down"}, "Menus: move down", 2 | 16},
        {"ui.left", {"key:left", "pad:dpad_left"}, "Menus: move left", 2 | 16},
        {"ui.right", {"key:right", "pad:dpad_right"}, "Menus: move right", 2 | 16},
        {"ui.select", {"key:return", "key:space", "pad:south", "mouse:left"}, "Menus: choose", 2},
        {"ui.back", {"key:escape", "pad:east", "mouse:right"}, "Menus: back out", 2},
        {"chart.left", {"key:left"}, "Chart: turn the view to the left", 4},
        {"chart.right", {"key:right"}, "Chart: turn the view to the right", 4},
        {"chart.up", {"key:up"}, "Chart: tip the view up", 4},
        {"chart.down", {"key:down"}, "Chart: tip the view down", 4},
        {"chart.zoom_in", {"key:z"}, "Chart: move the view in", 4},
        {"chart.zoom_out", {"key:x"}, "Chart: move the view out", 4},
        {"chart.next",
         {"key:.", "mouse:right"},
         "Chart: choose the next system out from the ship",
         4},
        {"chart.previous", {"key:,", "mouse:left"}, "Chart: choose the previous system", 4},
        {"chart.mine",
         {"key:m"},
         "Chart: on a planet's information, mine its deposit (a pod and the ship at that system)",
         4},
        {"chart.info",
         {"key:i"},
         "Chart: what is known of the chosen system (then , . or left, right, or a sideways "
         "movement of the pointer, choose its star and planets; Escape goes back)",
         4},
        {"chart.home", {"key:h"}, "Chart: choose the home base", 4},
        {"chart.drive",
         {"key:s", "key:return", "pad:south"},
         "Chart: spindrive to the chosen system",
         4},
        {"chart.leave", {"key:escape", "pad:east"}, "Chart: leave", 4},
        {"chart.alt",
         {"key:left_alt", "key:right_alt"},
         "Chart over a fight: hold with the drive key for the emergency spindrive",
         4},
        {"starmap.turn_left",
         {"key:a", "pad:right_stick_left"},
         "Star map in three dimensions: turn the map, its near side to the left",
         128},
        {"starmap.turn_right",
         {"key:d", "pad:right_stick_right"},
         "Star map: turn the map, its near side to the right",
         128},
        {"starmap.tip_up",
         {"key:w", "pad:right_stick_up"},
         "Star map: tip the map's near side up, to see it more from the side",
         128},
        {"starmap.tip_down",
         {"key:s", "pad:right_stick_down"},
         "Star map: tip the map's near side down, to see it more from above",
         128},
        {"starmap.slide",
         {"key:left_shift", "key:right_shift"},
         "Star map: hold with the turning keys to move the map along instead",
         128},
        {"starmap.zoom_in", {"key:z", "pad:right_trigger"}, "Star map: go nearer", 128},
        {"starmap.zoom_out", {"key:x", "pad:left_trigger"}, "Star map: go farther away", 128},
        {"starmap.next",
         {"key:right", "key:down", "key:.", "pad:dpad_right", "pad:dpad_down"},
         "Star map: choose the next system out from the ship",
         128},
        {"starmap.previous",
         {"key:left", "key:up", "key:,", "pad:dpad_left", "pad:dpad_up"},
         "Star map: choose the previous system",
         128},
        {"starmap.home_base", {"key:h"}, "Star map: choose the home base", 128},
        {"starmap.go",
         {"key:return", "pad:south"},
         "Star map: go to the chosen system (over a fight, with Alt held: the emergency spindrive)",
         128},
        {"starmap.turning",
         {"key:space", "pad:north"},
         "Star map: stop the map turning by itself, or start it, until the map is left",
         128},
        {"starmap.above", {"key:home"}, "Star map: see the map from straight above, and back", 128},
        {"starmap.leave", {"key:escape", "pad:east"}, "Star map: leave", 128},
        {"trade.accept", {"key:a", "pad:north"}, "Trading: settle the deal", 2},
        {"trade.cancel", {"key:c", "pad:west"}, "Trading: clear the table", 2},
        {"trade.choose",
         {"key:return", "pad:south"},
         "Trading: choose the marked entry or button with the keys",
         8},
        {"trade.mode",
         {"key:space", "pad:left_shoulder"},
         "Trading: move the keys between the lists and the buttons",
         8},
        {"trade.category",
         {"key:tab", "pad:right_shoulder"},
         "Trading: switch component and resource lists",
         2},
        {"room.next",
         {"key:tab", "pad:right_shoulder"},
         "Rooms: point at the next thing that can be pointed at (with Shift: the one before)",
         16},
        {"room.previous", {"pad:left_shoulder"}, "Rooms: point at the thing before", 16},
        {"room.act",
         {"key:return", "key:space", "pad:south", "mouse:left"},
         "Rooms: act on what is pointed at (a click: on what is under the pointer); skip the words "
         "a handler waits on",
         16},
        {"room.leave",
         {"key:escape", "pad:east"},
         "Rooms: leave the room (where the room holds the player for a time: skip what may be "
         "skipped, else the Pause menu)",
         16},
        {"talk.hang_up_hold", {"key:escape", "pad:east"}, "Call at full screen: held, hang up", 32},
        {"talk.hang_up", {"key:q"}, "Call at full screen: hang up", 32},
        {"talk.pause", {"key:p", "pad:start"}, "Call at full screen: the Pause menu", 32},
        {"camera.zoom_in",
         {"mouse:wheel_up", "pad:right_shoulder"},
         "Free camera and photo mode: a longer lens (closer)",
         64},
        {"camera.zoom_out",
         {"mouse:wheel_down", "pad:left_shoulder"},
         "Free camera and photo mode: a wider lens",
         64},
        {"camera.save", {"key:p", "pad:south"}, "Photo mode: save the picture as a PNG file", 64},
        {"camera.step",
         {"key:.", "pad:right_stick"},
         "Photo mode: move the frozen moment on by one step (held: on and on); leaving photo mode "
         "goes back to the moment it began",
         64},
        {"camera.leave", {"key:escape", "pad:east", "pad:start"}, "Photo mode: leave", 64},
        {"flight.pitch_up",
         {"key:up", "key:keypad_8"},
         "Fight: nose up (the ship, or the craft or turret looked from)",
         1},
        {"flight.pitch_down", {"key:down", "key:keypad_2"}, "Fight: nose down", 1},
        {"flight.left", {"key:left", "key:keypad_4"}, "Fight: turn left (with Shift: roll)", 1},
        {"flight.right", {"key:right", "key:keypad_6"}, "Fight: turn right (with Shift: roll)", 1},
        {"flight.shift",
         {"key:left_shift", "key:right_shift"},
         "Fight: hold to roll instead of turn",
         1},
        {"flight.navigate",
         {"key:n", "pad:east"},
         "Fight: the star chart over the fight (choose where to go, S there is the spindrive, "
         "Escape goes back)",
         1},
        {"flight.ctrl",
         {"key:left_ctrl", "key:right_ctrl"},
         "Fight: hold with a key that a game gives two actions (The Long Ebb: the jettison, the "
         "recall, the "
         "detail and the match speed go with it)",
         1},
        {"flight.alt",
         {"key:left_alt", "key:right_alt"},
         "Fight: hold with the spindrive key for the emergency spindrive",
         1},
        {"flight.fire",
         {"key:return", "pad:south", "mouse:left"},
         "Fight: fire the main gun, the turret's barrels or a fighter's blasters",
         1},
        {"flight.view_next",
         {"key:space"},
         "Fight: the next view: blaster turret, each craft in flight, then the ship",
         1},
        {"flight.window_next",
         {},
         "Fight: the view looks out of the next window of the ship, in a game whose ship has "
         "windows (none by default, The Long Ebb has V)",
         1},
        {"flight.cinematic_next",
         {"key:f2", "pad:back"},
         "Fight: the next cinematic view (a camera outside the ship), in a game that has them, "
         "and from the last of them back to the ordinary view",
         1},
        {"flight.kamikaze",
         {"key:k"},
         "Fight: launch a kamikaze (a missile you fly yourself) (The Long Ebb: M)",
         1},
        {"flight.guided_missile",
         {"key:g"},
         "Fight: launch a guided missile (it follows the chosen target); with Alt held, the save "
         "dialog (not in battle)",
         1},
        {"flight.fighter",
         {"key:f"},
         "Fight: launch a fighter (a small ship you fly, with blasters) (The Long Ebb: H)",
         1},
        {"flight.missile_return",
         {"key:r"},
         "Fight: give up the craft being flown (its chassis goes back in the store) (The Long Ebb: "
         "Ctrl-R)",
         1},
        {"flight.match_speed",
         {"key:m"},
         "Fight: a craft flown goes as fast as what is in its sights (The Long Ebb: Ctrl-M)",
         1},
        {"flight.target_next", {"key:t"}, "Fight: choose the next enemy ship as the target", 1},
        {"flight.load", {"key:l"}, "Fight: with Alt held, the load dialog (not in battle)", 1},
        {"flight.status",
         {"key:c"},
         "Fight: the cluster's status page (what has been found, treaties, species gone, time and "
         "rating)",
         1},
        {"flight.probe", {"key:p"}, "Fight: launch the probe (it looks for a system to answer)", 1},
        {"flight.hail",
         {"key:o", "pad:right_shoulder"},
         "Fight: hail by radio, free (the fleet that is meeting the tug, in a game that has them)",
         1},
        {"flight.pause", {"key:escape", "pad:start"}, "Fight: the Pause menu", 1},
        {"flight.undock", {"key:u", "pad:right_stick"}, "Undock", 1},
        {"flight.board", {"key:b", "pad:left_stick"}, "Go aboard", 1},
        {"flight.hoist", {"key:y"}, "Leave the helm", 1},
        {"flight.point", {"mouse:middle"}, "Free the pointer (hold)", 1},
        {"flight.escape_pod",
         {"key:escape"},
         "Fight: abandon the ship in the escape pod, with Shift held (it takes you home to a new "
         "one)",
         1},
        {"flight.spindrive",
         {"key:s"},
         "Fight: spindrive to the chosen system (not while the enemy fights); with Alt held, the "
         "emergency spindrive (at a cost in components) (The Long Ebb: J)",
         1},
        {"flight.engine_room",
         {"key:e"},
         "Fight: the engine room (from the ship or its turret) (The Long Ebb: Tab)",
         1},
        {"flight.mouse_roll",
         {"mouse:right"},
         "Fight: hold to roll with the mouse's sideways motion instead of turning",
         1},
        {"flight.airplane",
         {"key:a"},
         "Fight: with Alt held, turn the up and down steering round (airplane control) (The Long "
         "Ebb: no key; "
         "Settings, Controls, Airplane control)",
         1},
        {"flight.attitude_hold",
         {"key:h"},
         "Fight: with Alt held, switch the ship's attitude hold (its steering stopping a spin) on "
         "or off, in a game whose fights have one",
         1},
        {"flight.flight_assist",
         {"key:b"},
         "Fight: with Alt held, switch the ship's flight assist (the throttle sets a speed; off, "
         "it "
         "sets the engines' thrust and the ship coasts) on or off, in a game whose fights have "
         "thrust",
         1},
        {"flight.detail",
         {"key:d"},
         "Fight: with Alt held, the next lower graphics detail (after the least, the most) (The "
         "Long Ebb: Ctrl "
         "instead of Alt, Ctrl-D)",
         1},
        {"flight.stick_roll",
         {"pad:left_shoulder"},
         "Fight: hold to roll with the joystick's sideways motion instead of turning (held as the "
         "ship viewer opens: every species)",
         1},
        {"flight.origin",
         {"key:home"},
         "Fight: put what is flown back at the middle of space, level and standing",
         1},
        {"flight.jettison",
         {"key:j"},
         "Fight: give up the components an enemy demands (The Long Ebb: Ctrl-J)",
         1},
        {"flight.throttle_full",
         {"key:+"},
         "Fight: full throttle (also Shift with throttle up)",
         1},
        {"flight.throttle_up", {"key:=", "key:keypad_+"}, "Fight: throttle up", 1},
        {"flight.throttle_down",
         {"key:_", "key:keypad__"},
         "Fight: throttle down (with Shift: stop)",
         1},
        {"flight.radar_out", {"key:.", "key:x"}, "Fight: the radar sees twice as far", 1},
        {"flight.radar_in",
         {"key:,", "key:z"},
         "Fight: the radar sees half as far; Z with Alt held shows ten times the frames in a "
         "second (from the ship)",
         1},
        {"flight.sway_left",
         {},
         "Fight: the maneuvering thrusters push the ship left, along its own axis (in a game "
         "whose fights have them; none by default, The Long Ebb has A)",
         1},
        {"flight.sway_right",
         {},
         "Fight: the maneuvering thrusters push the ship right (The Long Ebb has D)",
         1},
        {"flight.heave_up",
         {},
         "Fight: the maneuvering thrusters push the ship up along its own axis (The Long Ebb has "
         "W)",
         1},
        {"flight.heave_down",
         {},
         "Fight: the maneuvering thrusters push the ship down (The Long Ebb has S)",
         1},
        {"flight.roll_left",
         {},
         "Fight: the maneuvering thrusters roll the ship the way a roll to the left turns it, "
         "counterclockwise as the pilot sees it (The Long Ebb has Q, and the pad's West button)",
         1},
        {"flight.roll_right",
         {},
         "Fight: the maneuvering thrusters roll the ship the other way (The Long Ebb has E, and "
         "the pad's North button)",
         1},
        {"flight.surge_forward",
         {},
         "Fight: the maneuvering thrusters give a burst forward along the nose; it does not move "
         "the "
         "throttle (The Long Ebb has R)",
         1},
        {"flight.surge_back",
         {},
         "Fight: the maneuvering thrusters give a burst astern, which the main drive cannot (The "
         "Long "
         "Ebb has F)",
         1},
    };
    return table;
}

action_registry::action_registry() : table_(binding_table()) {}

core::result<void> action_registry::add(std::string_view owner, binding_entry entry) {
    const auto refused = [&](const std::string& why) {
        return core::fail(core::errc::invalid, "the action '" + entry.action + "' " + why);
    };
    if (entry.action.empty())
        return refused("has no name");
    if (const auto taken = owners_.find(entry.action); taken != owners_.end())
        return refused("is registered by " + std::string(owner) + " and by " + taken->second);
    for (const auto& e : table_)
        if (e.action == entry.action)
            return refused("is one of the program's own");
    if (entry.opens_page ? entry.where != 5 : entry.where < 1 || entry.where > 4)
        return refused("is not said to be used anywhere");
    for (const auto& code : entry.codes) {
        const auto colon = code.find(':');
        const auto kind = std::string_view(code).substr(0, colon);
        if (colon == std::string::npos || colon + 1 == code.size() ||
            (kind != "key" && kind != "pad" && kind != "mouse"))
            return refused("has the code '" + code +
                           "', which is not key:, pad: or mouse: and a name");
    }
    owners_[entry.action] = std::string(owner);
    table_.push_back(std::move(entry));
    return {};
}

core::result<void> action_registry::set_defaults(std::string_view owner, const std::string& action,
                                                 std::vector<input::input_code> codes) {
    const auto refused = [&](const std::string& why) {
        return core::fail(core::errc::invalid,
                          std::string(owner) + " gives the action '" + action + "' " + why);
    };
    for (const auto& code : codes) {
        const auto colon = code.find(':');
        const auto kind = std::string_view(code).substr(0, colon);
        if (colon == std::string::npos || colon + 1 == code.size() ||
            (kind != "key" && kind != "pad" && kind != "mouse"))
            return refused("the code '" + code + "', which is not key:, pad: or mouse: and a name");
    }
    for (auto& e : table_)
        if (e.action == action && !owners_.contains(action)) {
            e.codes = std::move(codes);
            return {};
        }
    return refused("codes, but it is not one of the program's own");
}

input::bindings action_registry::defaults() const {
    input::bindings out;
    for (const auto& e : table_)
        out.set(e.action, e.codes);
    return out;
}

input::bindings default_bindings() {
    input::bindings b;
    for (const auto& e : binding_table())
        b.set(e.action, e.codes);
    return b;
}

namespace {

/// Two actions meant to share a code: a Shift held makes Escape the pod's instead of the pause's,
/// and a key that opens a mod's page does so only without the Alt that the program's action wants.
bool meant_to_share(const std::string& a, const std::string& b,
                    const std::vector<binding_entry>& table) {
    const auto with_alt = [](const std::string& action) {
        return action == "flight.load" || action == "flight.airplane" ||
               action == "flight.detail" || action == "flight.attitude_hold" ||
               action == "flight.flight_assist";
    };
    const auto opens_page = [&](const std::string& action) {
        return std::any_of(table.begin(), table.end(),
                           [&](const auto& e) { return e.opens_page && e.action == action; });
    };
    if ((with_alt(a) && opens_page(b)) || (with_alt(b) && opens_page(a)))
        return true;
    // A game may put two actions on one key and tell them apart by the Alt (the fighter and the
    // attitude hold) or the Ctrl (the jettison and the spindrive, the recall and the throttle, the
    // detail and a sway, the match speed and the kamikaze) held with it.
    const auto pair = [&](const char* x, const char* y) {
        return (a == x && b == y) || (a == y && b == x);
    };
    return pair("flight.pause", "flight.escape_pod") ||
           pair("flight.spindrive", "flight.jettison") ||
           pair("flight.fighter", "flight.attitude_hold") ||
           pair("flight.board", "flight.flight_assist") ||
           pair("flight.missile_return", "flight.throttle_up") ||
           pair("flight.missile_return", "flight.surge_forward") ||
           pair("flight.detail", "flight.sway_right") ||
           pair("flight.match_speed", "flight.kamikaze");
}

} // namespace

std::vector<std::string> keys_page_actions(const std::vector<binding_entry>& table,
                                           const input::bindings& bound, const std::string& group,
                                           const keys_offer& offer) {
    // (The Ctrl tells apart the pairs of actions that a game puts on one key.)
    const auto shares = [&](const char* x, const char* y) {
        const auto& a = bound.codes(x);
        const auto& b = bound.codes(y);
        return std::any_of(a.begin(), a.end(), [&](const auto& c) {
            return std::find(b.begin(), b.end(), c) != b.end();
        });
    };
    const bool ctrl_used = shares("flight.spindrive", "flight.jettison") ||
                           shares("flight.missile_return", "flight.throttle_up") ||
                           shares("flight.missile_return", "flight.surge_forward") ||
                           shares("flight.detail", "flight.sway_right") ||
                           shares("flight.match_speed", "flight.kamikaze");
    std::vector<std::string> out;
    for (const auto& e : table) {
        const auto& a = e.action;
        if (!a.starts_with(group))
            continue;
        if ((!offer.windows && a == "flight.window_next") ||
            (!offer.cinematic && a == "flight.cinematic_next") ||
            (!offer.hold && a == "flight.attitude_hold") ||
            (!offer.meetings && a == "flight.hail") || (!offer.undock && a == "flight.undock") ||
            (!offer.board && a == "flight.board") ||
            (!offer.hoist && (a == "flight.hoist" || a == "flight.point")) ||
            (!offer.thrust && a == "flight.flight_assist") || (!ctrl_used && a == "flight.ctrl") ||
            (!offer.thrusters && (a.starts_with("flight.sway_") || a.starts_with("flight.heave_") ||
                                  a.starts_with("flight.roll_") || a.starts_with("flight.surge_"))))
            continue;
        out.push_back(a);
    }
    return out;
}

std::vector<std::string> binding_conflicts(const input::bindings& b,
                                           const std::vector<binding_entry>& table) {
    std::map<std::string, int> where;
    for (const auto& e : table)
        where[e.action] = e.where;
    std::vector<std::string> out;
    const auto& all = b.all();
    for (auto a = all.begin(); a != all.end(); ++a)
        for (auto c = std::next(a); c != all.end(); ++c) {
            // (An action the table does not know is taken to be used everywhere.)
            const int wa = where.count(a->first) ? where[a->first] : 3;
            const int wc = where.count(c->first) ? where[c->first] : 3;
            if ((wa & wc) == 0 || meant_to_share(a->first, c->first, table))
                continue;
            for (const auto& code : a->second)
                if (std::find(c->second.begin(), c->second.end(), code) != c->second.end())
                    out.push_back(code + " is bound to both " + a->first + " and " + c->first);
        }
    return out;
}

std::string binding_label(const std::string& action) {
    static const std::map<std::string, std::string> labels{
        {"ui.up", "Up"},
        {"ui.down", "Down"},
        {"ui.left", "Left"},
        {"ui.right", "Right"},
        {"ui.select", "Choose"},
        {"ui.back", "Back"},
        {"chart.left", "Turn left"},
        {"chart.right", "Turn right"},
        {"chart.up", "Tip up"},
        {"chart.down", "Tip down"},
        {"chart.zoom_in", "Move in"},
        {"chart.zoom_out", "Move out"},
        {"chart.next", "Next system"},
        {"chart.previous", "Previous system"},
        {"chart.mine", "Mine"},
        {"chart.info", "Information"},
        {"chart.home", "Home base"},
        {"chart.drive", "Spindrive"},
        {"chart.leave", "Leave"},
        {"chart.alt", "Emergency (hold)"},
        {"starmap.turn_left", "Turn left"},
        {"starmap.turn_right", "Turn right"},
        {"starmap.tip_up", "Tip up"},
        {"starmap.tip_down", "Tip down"},
        {"starmap.slide", "Slide"},
        {"starmap.zoom_in", "Nearer"},
        {"starmap.zoom_out", "Farther"},
        {"starmap.next", "Next"},
        {"starmap.previous", "Previous"},
        {"starmap.home_base", "Home base"},
        {"starmap.go", "Go"},
        {"starmap.turning", "Stop/start"},
        {"starmap.above", "Above"},
        {"starmap.leave", "Leave"},
        {"trade.accept", "Settle"},
        {"trade.cancel", "Clear"},
        {"trade.choose", "Choose"},
        {"trade.mode", "Lists or buttons"},
        {"trade.category", "Next list"},
        {"room.next", "Next thing"},
        {"room.previous", "Thing before"},
        {"room.act", "Act"},
        {"room.leave", "Leave"},
        {"talk.hang_up_hold", "Hang up (hold)"},
        {"talk.hang_up", "Hang up"},
        {"talk.pause", "Pause a call"},
        {"flight.pitch_up", "Nose up"},
        {"flight.pitch_down", "Nose down"},
        {"camera.zoom_in", "Zoom in"},
        {"camera.zoom_out", "Zoom out"},
        {"camera.save", "Save picture"},
        {"camera.step", "Step on"},
        {"camera.leave", "Leave photo mode"},
        {"flight.left", "Turn left"},
        {"flight.right", "Turn right"},
        {"flight.shift", "Roll (hold)"},
        {"flight.navigate", "Star chart"},
        {"flight.undock", "Undock"},
        {"flight.board", "Go aboard"},
        {"flight.hoist", "Leave the helm"},
        {"flight.point", "Pointer (hold)"},
        {"flight.alt", "Alt (hold)"},
        {"flight.ctrl", "Ctrl (hold)"},
        {"flight.fire", "Fire"},
        {"flight.view_next", "Next view"},
        {"flight.window_next", "Next window"},
        {"flight.cinematic_next", "Cinematic view"},
        {"flight.kamikaze", "Kamikaze"},
        {"flight.guided_missile", "Guided (Alt: save)"},
        {"flight.fighter", "Fighter"},
        {"flight.missile_return", "Return craft"},
        {"flight.match_speed", "Match speed"},
        {"flight.target_next", "Next target"},
        {"flight.load", "Alt: load"},
        {"flight.status", "Status page"},
        {"flight.probe", "Probe"},
        {"flight.hail", "Hail"},
        {"flight.pause", "Pause"},
        {"flight.escape_pod", "Shift: escape pod"},
        {"flight.spindrive", "Spindrive"},
        {"flight.engine_room", "Engine room"},
        {"flight.mouse_roll", "Mouse roll (hold)"},
        {"flight.airplane", "Alt: airplane"},
        {"flight.detail", "Alt: detail"},
        {"flight.attitude_hold", "Alt: spin hold"},
        {"flight.flight_assist", "Alt: flight assist"},
        {"flight.stick_roll", "Stick roll (hold)"},
        {"flight.origin", "Go to middle"},
        {"flight.jettison", "Jettison"},
        {"flight.throttle_full", "Full throttle"},
        {"flight.throttle_up", "Throttle up"},
        {"flight.throttle_down", "Throttle down"},
        {"flight.radar_out", "Radar out"},
        {"flight.radar_in", "Radar in"},
        {"flight.sway_left", "Thrust left"},
        {"flight.sway_right", "Thrust right"},
        {"flight.heave_up", "Thrust up"},
        {"flight.heave_down", "Thrust down"},
        {"flight.roll_left", "Roll left"},
        {"flight.roll_right", "Roll right"},
        {"flight.surge_forward", "Thrust ahead"},
        {"flight.surge_back", "Thrust astern"},
    };
    const auto found = labels.find(action);
    if (found != labels.end())
        return found->second;
    // (A mod's action goes by what follows the mod's name.)
    if (action.starts_with("mod.") && action.find('.', 4) != std::string::npos)
        return action.substr(action.find('.', 4) + 1);
    return action;
}

std::string code_words(const input::input_code& code) {
    const auto colon = code.find(':');
    const std::string kind = code.substr(0, colon), name = colon == std::string::npos ? "" : code.substr(colon + 1);
    std::string words = name;
    // (The two codes that name a character by an underscore.)
    if (name == "_")
        words = "-";
    else if (name == "keypad__")
        words = "keypad -";
    else
        std::replace(words.begin(), words.end(), '_', ' ');
    if (kind == "mouse")
        words += " button";
    else if (kind == "pad")
        words = "pad " + words;
    if (!words.empty())
        words[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(words[0])));
    return words;
}

std::vector<std::string> actions_sharing(const input::bindings& b, const std::string& action,
                                         const std::vector<binding_entry>& table) {
    std::map<std::string, int> where;
    for (const auto& e : table)
        where[e.action] = e.where;
    std::vector<std::string> out;
    for (const auto& e : table) {
        if (e.action == action || (e.where & where[action]) == 0 ||
            meant_to_share(action, e.action, table))
            continue;
        const auto& theirs = b.codes(e.action);
        const auto& mine = b.codes(action);
        if (std::any_of(mine.begin(), mine.end(), [&](const auto& code) {
                return std::find(theirs.begin(), theirs.end(), code) != theirs.end();
            }))
            out.push_back(e.action);
    }
    return out;
}

std::vector<input::input_code> rebound(const std::string& action, const std::vector<input::input_code>& codes,
                                       const input::input_code& code) {
    const auto kind = [](const input::input_code& c) { return c.substr(0, c.find(':')); };
    const auto stays = [&](const input::input_code& c) {
        return (action == "ui.select" && c == "mouse:left") ||
               (action == "ui.back" && (c == "mouse:right" || c == "key:escape"));
    };
    std::vector<input::input_code> out;
    bool placed = false;
    for (const auto& old : codes) {
        if (kind(old) != kind(code) || stays(old)) {
            if (old != code)
                out.push_back(old);
        } else if (!placed) {
            out.push_back(code);
            placed = true;
        }
    }
    if (!placed)
        out.push_back(code);
    return out;
}

std::string controls_markdown() {
    std::string out =
        "| Action | Default keys and buttons | What it does |\n"
        "|---|---|---|\n";
    for (const auto& e : binding_table()) {
        out += "| `" + e.action + "` | ";
        for (std::size_t i = 0; i < e.codes.size(); ++i)
            out += (i ? ", `" : "`") + e.codes[i] + "`";
        out += " | " + e.what + " |\n";
    }
    return out;
}

void install_image_palette(render::renderer& r, const content::image& img) {
    if (!img.pal)
        return;
    const int first = std::clamp(img.pal_first, 0, 255),
              last = std::clamp(img.pal_last, first, 255);
    r.set_palette(first, std::span<const content::rgb>(img.pal->colors.data() + first,
                                                       static_cast<std::size_t>(last - first + 1)));
}

std::array<content::rgb, 16> toolkit_colours() {
    static const content::rgb colors[16] = {
        {0, 0, 0},       {10, 14, 40},    {20, 30, 60},    {40, 60, 100},
        {70, 90, 140},   {100, 120, 170}, {120, 120, 120}, {160, 160, 170},
        {200, 200, 210}, {255, 255, 255}, {240, 200, 60},  {230, 90, 60},
        {90, 200, 110},  {90, 160, 230},  {200, 110, 220}, {250, 250, 160}};
    // 240 black, 241 deep blue (background), 246 frame grey, 247 dim, 250 text, 252 highlight.
    std::array<content::rgb, 16> pal;
    for (int i = 0; i < 16; ++i)
        pal[static_cast<std::size_t>(i)] = colors[i];
    pal[0] = {0, 0, 0};
    pal[1] = {8, 12, 36};
    pal[6] = {110, 130, 190};
    pal[7] = {130, 140, 160};
    pal[10] = {235, 235, 245};
    pal[12] = {250, 200, 70};
    return pal;
}

void install_ui_palette(render::renderer& r) {
    const auto pal = toolkit_colours();
    r.set_palette(240, pal);
}

namespace {
thread_local std::uint64_t wrapped_count = 0, measured_count = 0;
}

std::uint64_t texts_wrapped() {
    return wrapped_count;
}

std::uint64_t letters_measured() {
    return measured_count;
}

std::vector<std::string> wrap_text(const render::renderer& r, const content::font& font,
                                   std::string_view text, int max_width) {
    ++wrapped_count;
    std::vector<std::string> lines;
    std::string line;
    const auto width_of = [&](std::string_view s) {
        measured_count += s.size();
        return r.text_width(font, s);
    };
    auto flush = [&] {
        lines.push_back(line);
        line.clear();
    };
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '\n') {
            flush();
            ++i;
            continue;
        }
        if (text[i] == ' ') {
            ++i;
            continue; // spaces are re-inserted between words
        }
        std::size_t j = i;
        while (j < text.size() && text[j] != ' ' && text[j] != '\n')
            ++j;
        std::string word(text.substr(i, j - i));
        i = j;
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (width_of(candidate) <= max_width) {
            line = candidate;
            continue;
        }
        if (!line.empty())
            flush();
        // A word wider than the whole line is split by character: each piece the longest start
        // of what is left that fits (one character at the least), until the rest fits. (The
        // widths of a word's starts grow with them: the longest that fits is found by doubling
        // and halving, so that a long word costs about as much as its length, not its square.)
        std::string_view rest(word);
        const auto start_width = [&](std::size_t n) { return width_of(rest.substr(0, n)); };
        while (!rest.empty()) {
            std::size_t fits = 0, over = rest.size() + 1;
            for (std::size_t step = 1;; step *= 2) {
                const std::size_t probe = std::min(fits + step, rest.size());
                if (start_width(probe) > max_width) {
                    over = probe;
                    break;
                }
                fits = probe;
                if (probe == rest.size())
                    break;
            }
            while (over - fits > 1 && over <= rest.size()) {
                const std::size_t mid = fits + (over - fits) / 2;
                if (start_width(mid) <= max_width)
                    fits = mid;
                else
                    over = mid;
            }
            if (fits == rest.size())
                break; // (the rest fits on a line)
            const std::size_t cut = std::max<std::size_t>(fits, 1);
            lines.emplace_back(rest.substr(0, cut));
            rest.remove_prefix(cut);
        }
        line = std::string(rest);
    }
    if (!line.empty() || lines.empty())
        flush();
    return lines;
}

void menu::set_items(std::vector<item> items) {
    items_ = std::move(items);
    selected_ = 0;
    if (!items_.empty() && !items_[0].enabled)
        move(+1);
}

void menu::select(int index) {
    if (index >= 0 && index < static_cast<int>(items_.size()) &&
        items_[static_cast<std::size_t>(index)].enabled)
        selected_ = index;
}

void menu::move(int direction) {
    const int n = static_cast<int>(items_.size());
    if (n == 0)
        return;
    int i = selected_;
    for (int step = 0; step < n; ++step) {
        i = (i + direction + n) % n;
        if (items_[static_cast<std::size_t>(i)].enabled) {
            selected_ = i;
            return;
        }
    }
}

menu::result menu::handle(const input::input_state& in) {
    if (in.pressed("ui.up"))
        move(-1);
    if (in.pressed("ui.down"))
        move(+1);
    if (in.pressed("ui.back"))
        return result::back;
    if (in.pressed("ui.select") && !items_.empty() &&
        items_[static_cast<std::size_t>(selected_)].enabled)
        return result::chosen;
    return result::none;
}

void menu::draw(render::renderer& r, const render::view& v, const content::font& font,
                const theme& t, int x, int y, int width, int line_height, int bar_top,
                int bar_height, int first, int rows, bool centred) const {
    // (What the letters mark: not the spacing after the last.)
    const auto inked = [&](const std::string& words) {
        return font.needs_fine_text()
                   ? font.units(render::raster::glyph_pixels(font, words) - font.spacing)
                   : r.text_width(font, words) - font.spacing;
    };
    const auto from = static_cast<std::size_t>(std::max(0, first));
    const auto end =
        rows > 0 ? std::min(items_.size(), from + static_cast<std::size_t>(rows)) : items_.size();
    for (std::size_t i = from; i < end; ++i) {
        const int row = y + static_cast<int>(i - from) * line_height;
        const bool is_selected = static_cast<int>(i) == selected_;
        render::text_style style;
        if (is_selected) {
            r.fill_rect(v, {t.highlight, render::color_op::replace},
                        {x - 2, row + bar_top, width, bar_height > 0 ? bar_height : line_height});
            style.fg = t.highlight_text;
        } else {
            style.fg = items_[i].enabled ? t.text : t.dim;
        }
        const int from_left =
            centred ? std::max(x, x - 2 + (width - inked(items_[i].label)) / 2) : x;
        r.draw_text(v, font, style, from_left, row, items_[i].label, render::clip_all);
    }
}

void draw_frame(render::renderer& r, const render::view& v, const render::rect& a,
                render::color_index color) {
    const render::pen p{color, render::color_op::replace};
    r.line(v, p, a.x, a.y, a.x + a.w - 1, a.y);
    r.line(v, p, a.x, a.y + a.h - 1, a.x + a.w - 1, a.y + a.h - 1);
    r.line(v, p, a.x, a.y, a.x, a.y + a.h - 1);
    r.line(v, p, a.x + a.w - 1, a.y, a.x + a.w - 1, a.y + a.h - 1);
}

} // namespace starspeed::games::ui
