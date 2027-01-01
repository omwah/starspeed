#include "games/common/ui/ui.h"

#include "core/words.h"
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
    // photo mode (64); the star map in three dimensions (128); a room whose keys play its actor
    // (256).
    static const std::vector<binding_entry> table{
        {"ui.up",
         {"key:up", "pad:dpad_up"},
         core::tr("ui.menus_move_up"),
         2 | 16 | used_where_keys_play},
        {"ui.down",
         {"key:down", "pad:dpad_down"},
         core::tr("ui.menus_move_down"),
         2 | 16 | used_where_keys_play},
        {"ui.left",
         {"key:left", "pad:dpad_left"},
         core::tr("ui.menus_move_left"),
         2 | 16 | used_where_keys_play},
        {"ui.right",
         {"key:right", "pad:dpad_right"},
         core::tr("ui.menus_move_right"),
         2 | 16 | used_where_keys_play},
        {"ui.select",
         {"key:return", "key:space", "pad:south", "mouse:left"},
         core::tr("ui.menus_choose"),
         2},
        {"ui.back", {"key:escape", "pad:east", "mouse:right"}, core::tr("ui.menus_back_out"), 2},
        {"chart.left", {"key:left"}, core::tr("ui.chart_turn_view_left"), 4},
        {"chart.right", {"key:right"}, core::tr("ui.chart_turn_view_right"), 4},
        {"chart.up", {"key:up"}, core::tr("ui.chart_tip_view_up"), 4},
        {"chart.down", {"key:down"}, core::tr("ui.chart_tip_view_down"), 4},
        {"chart.zoom_in", {"key:z"}, core::tr("ui.chart_move_view"), 4},
        {"chart.zoom_out", {"key:x"}, core::tr("ui.chart_move_view_out"), 4},
        {"chart.next", {"key:.", "mouse:right"}, core::tr("ui.chart_choose_next_system_out"), 4},
        {"chart.previous", {"key:,", "mouse:left"}, core::tr("ui.chart_choose_previous_system"), 4},
        {"chart.mine", {"key:m"}, core::tr("ui.chart_on_planets_information_mine"), 4},
        {"chart.info", {"key:i"}, core::tr("ui.chart_what_known_chosen_system"), 4},
        {"chart.home", {"key:h"}, core::tr("ui.chart_choose_home_base"), 4},
        {"chart.drive",
         {"key:s", "key:return", "pad:south"},
         core::tr("ui.chart_spindrive_chosen_system"),
         4},
        {"chart.leave", {"key:escape", "pad:east"}, core::tr("ui.chart_leave"), 4},
        {"chart.alt",
         {"key:left_alt", "key:right_alt"},
         core::tr("ui.chart_over_fight_hold_drive"),
         4},
        {"starmap.turn_left",
         {"key:a", "pad:right_stick_left"},
         core::tr("ui.star_map_three_dimensions_turn"),
         128},
        {"starmap.turn_right",
         {"key:d", "pad:right_stick_right"},
         core::tr("ui.star_map_turn_map_near"),
         128},
        {"starmap.tip_up",
         {"key:w", "pad:right_stick_up"},
         core::tr("ui.star_map_tip_maps_near"),
         128},
        {"starmap.tip_down",
         {"key:s", "pad:right_stick_down"},
         core::tr("ui.star_map_tip_maps_near_side"),
         128},
        {"starmap.slide",
         {"key:left_shift", "key:right_shift"},
         core::tr("ui.star_map_hold_turning_keys"),
         128},
        {"starmap.zoom_in", {"key:z", "pad:right_trigger"}, core::tr("ui.star_map_go_nearer"), 128},
        {"starmap.zoom_out",
         {"key:x", "pad:left_trigger"},
         core::tr("ui.star_map_go_farther_away"),
         128},
        {"starmap.next",
         {"key:right", "key:down", "key:.", "pad:dpad_right", "pad:dpad_down"},
         core::tr("ui.star_map_choose_next_system"),
         128},
        {"starmap.previous",
         {"key:left", "key:up", "key:,", "pad:dpad_left", "pad:dpad_up"},
         core::tr("ui.star_map_choose_previous_system"),
         128},
        {"starmap.home_base", {"key:h"}, core::tr("ui.star_map_choose_home_base"), 128},
        {"starmap.go", {"key:return", "pad:south"}, core::tr("ui.star_map_go_chosen_system"), 128},
        {"starmap.turning",
         {"key:space", "pad:north"},
         core::tr("ui.star_map_stop_map_turning"),
         128},
        {"starmap.above", {"key:home"}, core::tr("ui.star_map_see_map_from"), 128},
        {"starmap.leave", {"key:escape", "pad:east"}, core::tr("ui.star_map_leave"), 128},
        {"trade.accept", {"key:a", "pad:north"}, core::tr("ui.trading_settle_deal"), 2},
        {"trade.cancel", {"key:c", "pad:west"}, core::tr("ui.trading_clear_table"), 2},
        {"trade.choose",
         {"key:return", "pad:south"},
         core::tr("ui.trading_choose_marked_entry_button"),
         8},
        {"trade.mode",
         {"key:space", "pad:left_shoulder"},
         core::tr("ui.trading_move_keys_between_lists"),
         8},
        {"trade.category",
         {"key:tab", "pad:right_shoulder"},
         core::tr("ui.trading_switch_component_resource_lists"),
         2},
        {"room.next",
         {"key:tab", "pad:right_shoulder"},
         core::tr("ui.rooms_point_next_thing_can"),
         16 | used_where_keys_play},
        {"room.previous",
         {"pad:left_shoulder"},
         core::tr("ui.rooms_point_thing_before"),
         16 | used_where_keys_play},
        {"room.act",
         {"key:return", "key:space", "pad:south", "mouse:left"},
         core::tr("ui.rooms_act_on_what_pointed"),
         16},
        // (Where the keys play the room's actor, the space bar is the jump's and not the act key's
        // while the actor may walk: room_screen.h. So the two share it, and are no clash.)
        {"room.act_near",
         {"key:e", "pad:west"},
         core::tr("ui.rooms_act_on_nearest"),
         used_where_keys_play},
        {"room.jump", {"key:space", "pad:north"}, core::tr("ui.rooms_jump"), used_where_keys_play},
        {"room.leave",
         {"key:escape", "pad:east"},
         core::tr("ui.rooms_leave_room_where_room"),
         16 | used_where_keys_play},
        {"talk.hang_up_hold",
         {"key:escape", "pad:east"},
         core::tr("ui.call_full_screen_held_hang"),
         32},
        {"talk.hang_up", {"key:q"}, core::tr("ui.call_full_screen_hang_up"), 32},
        {"talk.pause", {"key:p", "pad:start"}, core::tr("ui.call_full_screen_pause_menu"), 32},
        {"camera.zoom_in",
         {"mouse:wheel_up", "pad:right_shoulder"},
         core::tr("ui.free_camera_photo_mode_longer"),
         64},
        {"camera.zoom_out",
         {"mouse:wheel_down", "pad:left_shoulder"},
         core::tr("ui.free_camera_photo_mode_wider"),
         64},
        {"camera.save", {"key:p", "pad:south"}, core::tr("ui.photo_mode_save_picture_png"), 64},
        {"camera.step",
         {"key:.", "pad:right_stick"},
         core::tr("ui.photo_mode_move_frozen_moment"),
         64},
        {"camera.leave",
         {"key:escape", "pad:east", "pad:start"},
         core::tr("ui.photo_mode_leave"),
         64},
        {"flight.pitch_up", {"key:up", "key:keypad_8"}, core::tr("ui.fight_nose_up_ship_craft"), 1},
        {"flight.pitch_down", {"key:down", "key:keypad_2"}, core::tr("ui.fight_nose_down"), 1},
        {"flight.left", {"key:left", "key:keypad_4"}, core::tr("ui.fight_turn_left_shift_roll"), 1},
        {"flight.right",
         {"key:right", "key:keypad_6"},
         core::tr("ui.fight_turn_right_shift_roll"),
         1},
        {"flight.shift",
         {"key:left_shift", "key:right_shift"},
         core::tr("ui.fight_hold_roll_instead_turn"),
         1},
        {"flight.navigate", {"key:n", "pad:east"}, core::tr("ui.fight_star_chart_over_fight"), 1},
        {"flight.ctrl",
         {"key:left_ctrl", "key:right_ctrl"},
         core::tr("ui.fight_hold_key_game_gives"),
         1},
        {"flight.alt",
         {"key:left_alt", "key:right_alt"},
         core::tr("ui.fight_hold_spindrive_key_emergency"),
         1},
        {"flight.fire",
         {"key:return", "pad:south", "mouse:left"},
         core::tr("ui.fight_fire_main_gun_turrets"),
         1},
        {"flight.view_next", {"key:space"}, core::tr("ui.fight_next_view_blaster_turret"), 1},
        {"flight.window_next", {}, core::tr("ui.fight_view_looks_out_next"), 1},
        {"flight.cinematic_next",
         {"key:f2", "pad:back"},
         core::tr("ui.fight_next_cinematic_view_camera"),
         1 | used_in_rooms}, // (photo mode, in a room)
        {"flight.kamikaze", {"key:k"}, core::tr("ui.fight_launch_kamikaze_missile_you"), 1},
        {"flight.guided_missile", {"key:g"}, core::tr("ui.fight_launch_guided_missile_follows"), 1},
        {"flight.fighter", {"key:f"}, core::tr("ui.fight_launch_fighter_small_ship"), 1},
        {"flight.missile_return", {"key:r"}, core::tr("ui.fight_give_up_craft_being"), 1},
        {"flight.match_speed", {"key:m"}, core::tr("ui.fight_craft_flown_goes_fast"), 1},
        {"flight.target_next", {"key:t"}, core::tr("ui.fight_choose_next_enemy_ship"), 1},
        {"flight.load", {"key:l"}, core::tr("ui.fight_alt_held_load_dialog"), 1},
        {"flight.status", {"key:c"}, core::tr("ui.fight_clusters_status_page_what"), 1},
        {"flight.probe", {"key:p"}, core::tr("ui.fight_launch_probe_looks_system"), 1},
        {"flight.hail",
         {"key:o", "pad:right_shoulder"},
         core::tr("ui.fight_hail_radio_free_fleet"),
         1},
        {"flight.pause", {"key:escape", "pad:start"}, core::tr("ui.fight_pause_menu"), 1},
        {"flight.undock", {"key:u", "pad:right_stick"}, "Undock", 1},
        {"flight.board", {"key:b", "pad:left_stick"}, core::tr("ui.go_aboard"), 1},
        {"flight.hoist", {"key:y"}, core::tr("ui.leave_helm"), 1},
        {"flight.point", {"mouse:middle"}, core::tr("ui.free_pointer_hold"), 1},
        {"flight.escape_pod", {"key:escape"}, core::tr("ui.fight_abandon_ship_escape_pod"), 1},
        {"flight.spindrive", {"key:s"}, core::tr("ui.fight_spindrive_chosen_system_not"), 1},
        {"flight.engine_room", {"key:e"}, core::tr("ui.fight_engine_room_from_ship"), 1},
        {"flight.mouse_roll", {"mouse:right"}, core::tr("ui.fight_hold_roll_mouses_sideways"), 1},
        {"flight.airplane", {"key:a"}, core::tr("ui.fight_alt_held_turn_up"), 1},
        {"flight.attitude_hold", {"key:h"}, core::tr("ui.fight_alt_held_switch_ships"), 1},
        {"flight.flight_assist", {"key:b"}, core::tr("ui.fight_alt_held_switch_ships_flight"), 1},
        {"flight.detail", {"key:d"}, core::tr("ui.fight_alt_held_next_lower"), 1},
        {"flight.stick_roll",
         {"pad:left_shoulder"},
         core::tr("ui.fight_hold_roll_joysticks_sideways"),
         1},
        {"flight.origin", {"key:home"}, core::tr("ui.fight_put_what_flown_back"), 1},
        {"flight.jettison", {"key:j"}, core::tr("ui.fight_give_up_components_enemy"), 1},
        {"flight.throttle_full", {"key:+"}, core::tr("ui.fight_full_throttle_also_shift"), 1},
        {"flight.throttle_up", {"key:=", "key:keypad_+"}, core::tr("ui.fight_throttle_up"), 1},
        {"flight.throttle_down",
         {"key:_", "key:keypad__"},
         core::tr("ui.fight_throttle_down_shift_stop"),
         1},
        {"flight.radar_out", {"key:.", "key:x"}, core::tr("ui.fight_radar_sees_twice_far"), 1},
        {"flight.radar_in", {"key:,", "key:z"}, core::tr("ui.fight_radar_sees_half_far"), 1},
        {"flight.sway_left", {}, core::tr("ui.fight_maneuvering_thrusters_push_ship"), 1},
        {"flight.sway_right", {}, core::tr("ui.fight_maneuvering_thrusters_push_ship_right"), 1},
        {"flight.heave_up", {}, core::tr("ui.fight_maneuvering_thrusters_push_ship_up"), 1},
        {"flight.heave_down", {}, core::tr("ui.fight_maneuvering_thrusters_push_ship_down"), 1},
        {"flight.roll_left", {}, core::tr("ui.fight_maneuvering_thrusters_roll_ship"), 1},
        {"flight.roll_right", {}, core::tr("ui.fight_maneuvering_thrusters_roll_ship_other"), 1},
        {"flight.surge_forward", {}, core::tr("ui.fight_maneuvering_thrusters_give_burst"), 1},
        {"flight.surge_back", {}, core::tr("ui.fight_maneuvering_thrusters_give_burst_astern"), 1},
    };
    return table;
}

action_registry::action_registry() : table_(binding_table()) {}

core::result<void> action_registry::add(std::string_view owner, binding_entry entry) {
    const auto refused = [&](const std::string& why) {
        return core::fail(core::errc::invalid, core::tr("ui.action", {entry.action, why}));
    };
    if (entry.action.empty())
        return refused(core::tr("ui.has_no_name"));
    if (const auto taken = owners_.find(entry.action); taken != owners_.end())
        return refused(core::tr("ui.registered", {std::string(owner), taken->second}));
    for (const auto& e : table_)
        if (e.action == entry.action)
            return refused(core::tr("ui.one_programs_own"));
    if (entry.opens_page ? entry.where != 5
                         : (entry.where < 1 || entry.where > 4) && entry.where != used_in_rooms)
        return refused(core::tr("ui.not_said_used_anywhere"));
    for (const auto& code : entry.codes) {
        const auto colon = code.find(':');
        const auto kind = std::string_view(code).substr(0, colon);
        if (colon == std::string::npos || colon + 1 == code.size() ||
            (kind != "key" && kind != "pad" && kind != "mouse"))
            return refused(core::tr("ui.has_code_which_not_key", {code}));
    }
    owners_[entry.action] = std::string(owner);
    table_.push_back(std::move(entry));
    return {};
}

core::result<void> action_registry::set_defaults(std::string_view owner, const std::string& action,
                                                 std::vector<input::input_code> codes) {
    const auto refused = [&](const std::string& why) {
        return core::fail(core::errc::invalid,
                          core::tr("ui.gives_action", {std::string(owner), action, why}));
    };
    for (const auto& code : codes) {
        const auto colon = code.find(':');
        const auto kind = std::string_view(code).substr(0, colon);
        if (colon == std::string::npos || colon + 1 == code.size() ||
            (kind != "key" && kind != "pad" && kind != "mouse"))
            return refused(core::tr("ui.code_which_not_key_pad", {code}));
    }
    for (auto& e : table_)
        if (e.action == action && !owners_.contains(action)) {
            e.codes = std::move(codes);
            return {};
        }
    return refused(core::tr("ui.codes_but_not_one_programs"));
}

void action_registry::leave_out(std::string_view action) {
    for (auto& e : table_)
        if (e.action == action)
            e.unused = true, e.codes.clear();
}

void action_registry::set_label(std::string_view action, std::string label) {
    for (auto& e : table_)
        if (e.action == action)
            e.label = std::move(label);
}

std::string action_registry::label_of(const std::string& action) const {
    const auto at = std::ranges::find(table_, action, &binding_entry::action);
    return at == table_.end() || at->label.empty() ? binding_label(action) : at->label;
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
        if (!a.starts_with(group) || e.unused)
            continue;
        if ((!offer.windows && a == "flight.window_next") ||
            (!offer.cinematic && a == "flight.cinematic_next") ||
            (!offer.played_rooms && (a == "room.act_near" || a == "room.jump")) ||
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
                                           const std::vector<binding_entry>& table,
                                           const meant_sharing& shared) {
    std::map<std::string, int> where;
    for (const auto& e : table)
        where[e.action] = e.unused ? 0 : e.where;
    const auto meant = [&shared](const input::input_code& code, const std::string& one,
                                 const std::string& other) {
        const auto at = shared.find(code);
        return at != shared.end() && std::ranges::find(at->second, one) != at->second.end() &&
               std::ranges::find(at->second, other) != at->second.end();
    };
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
                if (std::find(c->second.begin(), c->second.end(), code) != c->second.end() &&
                    !meant(code, a->first, c->first))
                    out.push_back(core::tr("ui.bound_both", {code, a->first, c->first}));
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
        {"chart.left", core::tr("ui.turn_left")},
        {"chart.right", core::tr("ui.turn_right")},
        {"chart.up", core::tr("ui.tip_up")},
        {"chart.down", core::tr("ui.tip_down")},
        {"chart.zoom_in", core::tr("ui.move")},
        {"chart.zoom_out", core::tr("ui.move_out")},
        {"chart.next", core::tr("ui.next_system")},
        {"chart.previous", core::tr("ui.previous_system")},
        {"chart.mine", "Mine"},
        {"chart.info", "Information"},
        {"chart.home", core::tr("ui.home_base")},
        {"chart.drive", "Spindrive"},
        {"chart.leave", "Leave"},
        {"chart.alt", core::tr("ui.emergency_hold")},
        {"starmap.turn_left", core::tr("ui.turn_left")},
        {"starmap.turn_right", core::tr("ui.turn_right")},
        {"starmap.tip_up", core::tr("ui.tip_up")},
        {"starmap.tip_down", core::tr("ui.tip_down")},
        {"starmap.slide", "Slide"},
        {"starmap.zoom_in", "Nearer"},
        {"starmap.zoom_out", "Farther"},
        {"starmap.next", "Next"},
        {"starmap.previous", "Previous"},
        {"starmap.home_base", core::tr("ui.home_base")},
        {"starmap.go", "Go"},
        {"starmap.turning", "Stop/start"},
        {"starmap.above", "Above"},
        {"starmap.leave", "Leave"},
        {"trade.accept", "Settle"},
        {"trade.cancel", "Clear"},
        {"trade.choose", "Choose"},
        {"trade.mode", core::tr("ui.lists_buttons")},
        {"trade.category", core::tr("ui.next_list")},
        {"room.next", core::tr("ui.next_thing")},
        {"room.previous", core::tr("ui.thing_before")},
        {"room.act", "Act"},
        {"room.act_near", core::tr("ui.act_on_nearest")},
        {"room.jump", core::tr("ui.jump")},
        {"room.leave", "Leave"},
        {"talk.hang_up_hold", core::tr("ui.hang_up_hold")},
        {"talk.hang_up", core::tr("ui.hang_up")},
        {"talk.pause", core::tr("ui.pause_call")},
        {"flight.pitch_up", core::tr("ui.nose_up")},
        {"flight.pitch_down", core::tr("ui.nose_down")},
        {"camera.zoom_in", core::tr("ui.zoom")},
        {"camera.zoom_out", core::tr("ui.zoom_out")},
        {"camera.save", core::tr("ui.save_picture")},
        {"camera.step", core::tr("ui.step_on")},
        {"camera.leave", core::tr("ui.leave_photo_mode")},
        {"flight.left", core::tr("ui.turn_left")},
        {"flight.right", core::tr("ui.turn_right")},
        {"flight.shift", core::tr("ui.roll_hold")},
        {"flight.navigate", core::tr("ui.star_chart")},
        {"flight.undock", "Undock"},
        {"flight.board", core::tr("ui.go_aboard")},
        {"flight.hoist", core::tr("ui.leave_helm")},
        {"flight.point", core::tr("ui.pointer_hold")},
        {"flight.alt", core::tr("ui.alt_hold")},
        {"flight.ctrl", core::tr("ui.ctrl_hold")},
        {"flight.fire", "Fire"},
        {"flight.view_next", core::tr("ui.next_view")},
        {"flight.window_next", core::tr("ui.next_window")},
        {"flight.cinematic_next", core::tr("ui.cinematic_view")},
        {"flight.kamikaze", "Kamikaze"},
        {"flight.guided_missile", core::tr("ui.guided_alt_save")},
        {"flight.fighter", "Fighter"},
        {"flight.missile_return", core::tr("ui.return_craft")},
        {"flight.match_speed", core::tr("ui.match_speed")},
        {"flight.target_next", core::tr("ui.next_target")},
        {"flight.load", core::tr("ui.alt_load")},
        {"flight.status", core::tr("ui.status_page")},
        {"flight.probe", "Probe"},
        {"flight.hail", "Hail"},
        {"flight.pause", "Pause"},
        {"flight.escape_pod", core::tr("ui.shift_escape_pod")},
        {"flight.spindrive", "Spindrive"},
        {"flight.engine_room", core::tr("ui.engine_room")},
        {"flight.mouse_roll", core::tr("ui.mouse_roll_hold")},
        {"flight.airplane", core::tr("ui.alt_airplane")},
        {"flight.detail", core::tr("ui.alt_detail")},
        {"flight.attitude_hold", core::tr("ui.alt_spin_hold")},
        {"flight.flight_assist", core::tr("ui.alt_flight_assist")},
        {"flight.stick_roll", core::tr("ui.stick_roll_hold")},
        {"flight.origin", core::tr("ui.go_middle")},
        {"flight.jettison", "Jettison"},
        {"flight.throttle_full", core::tr("ui.full_throttle")},
        {"flight.throttle_up", core::tr("ui.throttle_up")},
        {"flight.throttle_down", core::tr("ui.throttle_down")},
        {"flight.radar_out", core::tr("ui.radar_out")},
        {"flight.radar_in", core::tr("ui.radar")},
        {"flight.sway_left", core::tr("ui.thrust_left")},
        {"flight.sway_right", core::tr("ui.thrust_right")},
        {"flight.heave_up", core::tr("ui.thrust_up")},
        {"flight.heave_down", core::tr("ui.thrust_down")},
        {"flight.roll_left", core::tr("ui.roll_left")},
        {"flight.roll_right", core::tr("ui.roll_right")},
        {"flight.surge_forward", core::tr("ui.thrust_ahead")},
        {"flight.surge_back", core::tr("ui.thrust_astern")},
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
    const std::string kind = code.substr(0, colon),
                      name = colon == std::string::npos ? "" : code.substr(colon + 1);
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
        if (e.action == action || e.unused || (e.where & where[action]) == 0 ||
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

bool always_bound(std::string_view action, std::string_view code) {
    return (action == "ui.select" && code == "mouse:left") ||
           (action == "ui.back" && (code == "mouse:right" || code == "key:escape"));
}

std::vector<input::input_code> rebound(const std::string& action,
                                       const std::vector<input::input_code>& codes,
                                       const input::input_code& code) {
    const auto kind = [](const input::input_code& c) { return c.substr(0, c.find(':')); };
    const auto stays = [&](const input::input_code& c) { return always_bound(action, c); };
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
    std::string out = core::tr("ui.action_default_keys_buttons_what");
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

content::palette palette_under(const render::renderer& r, const content::image* img) {
    auto out = r.palette();
    if (img && img->pal)
        for (int i = std::max(0, img->pal_first); i <= std::min(255, img->pal_last); ++i)
            out.colors[static_cast<std::size_t>(i)] = img->pal->colors[static_cast<std::size_t>(i)];
    std::ranges::copy(toolkit_colours(), out.colors.begin() + 240);
    return out;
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
                render::ink color) {
    const render::pen p{color, render::color_op::replace};
    r.line(v, p, a.x, a.y, a.x + a.w - 1, a.y);
    r.line(v, p, a.x, a.y + a.h - 1, a.x + a.w - 1, a.y + a.h - 1);
    r.line(v, p, a.x, a.y, a.x, a.y + a.h - 1);
    r.line(v, p, a.x + a.w - 1, a.y, a.x + a.w - 1, a.y + a.h - 1);
}

} // namespace starspeed::games::ui
