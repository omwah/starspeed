#include "games/wide/pack/json_kinds.h"

#include <algorithm>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::pack {
namespace {

using json = nlohmann::json;

/// A kind as the table below writes it: lists as words parted by spaces, a key's value after a
/// colon (`steps:array`, `kind:=terrain`).
struct written_kind {
    const char* name;
    const char* what;
    const char* schema;
    const char* homes;
    bool list;
    const char* required;
    const char* one_of;
    const char* keys;
    bool open = false;
    bool notes = false;
};

// (Where two kinds share a key, the value says which it is where it can: a sequence's `steps` is a
// list, the chart's an object. The keys and values of a kind with a schema are its schema's
// (`json_kinds_test` holds them to it); the others are their readers':
// cues.json in cue_map.cpp, the terrain in flipbook_scene.cpp, the graph of
// nodes in dialog.cpp, the trading page's buttons in trade_page_record.cpp, the sound drivers' in
// sound_data.cpp. The 3D scene's set file is the scripted scenes' plan's:
// the static keys of a scene, its timeline being the script's.)
const written_kind written[] = {
    {"game data", "the game's data (game.json)", "game_data.schema.json", "game.json", false, "",
     "rules talk fights front program", "rules talk fights front program"},
    {"species", "the species", "species.schema.json", "species.json", false, "species", "",
     "species:objects"},
    {"prices", "the species' prices", "prices.schema.json", "prices.json", false, "species", "",
     "species:object systems:object"},
    {"clusters' data", "the clusters' data", "clusters.schema.json", "clusters.json", false,
     "clusters", "", "clusters:objects"},
    {"encounters", "the encounters", "encounters.schema.json", "encounters.json", false, "clusters",
     "", "clusters:object"},
    {"talk prices", "the talks' prices", "talk_prices.schema.json", "talk_prices.json", false,
     "tables", "", "tables:object"},
    {"sounds", "the sounds (cues.json)", "", "cues.json", false, "cues", "",
     "cues:object numbers soundfont places:object"},
    // (The two sound drivers' files are told apart only by their names.)
    {"sound driver data", "the sound driver's data (sound.json)", "", "sound.json", false, "",
     "layout effects callbacks", "layout:object effects callbacks"},
    {"mt32 driver data", "the MT-32 driver's data (mt32.json)", "", "mt32.json", false, "",
     "layout effects callbacks", "layout:object effects callbacks"},
    {"menus", "the menus", "menus.schema.json", "menus.json", false, "pages", "", "first pages"},
    {"cluster", "a cluster's systems", "cluster.schema.json", "clusters/#.json", false, "systems",
     "", "systems"},
    {"rule numbers", "the rules' numbers", "rule_numbers.schema.json", "rules/numbers.json", false,
     "", "", "tank craft_store component_places resource_places starting_pods"},
    {"items", "the items", "items.schema.json", "rules/items.json", false, "items", "",
     "items:objects"},
    {"trade refusals", "the trading table's refusals", "trade_refusals.schema.json",
     "rules/trade_refusals.json", false, "refusals", "", "refusals:objects"},
    {"systems", "the systems' rules", "systems.schema.json", "rules/systems.json", false,
     "places kinds", "", "places:integer kinds fields:object"},
    {"species fields", "the species' fields", "species_fields.schema.json",
     "rules/species_fields.json", false, "aliens fields", "",
     "aliens fields:object saved_variables"},
    {"fight numbers", "the fights' numbers", "fight_numbers.schema.json", "rules/fight.json", false,
     "", "",
     "player_radius player_hull player_turn_rate player_top_speed cockpit_turn_rate sight_range "
     "launched_limit unguided_limit homing_drop launch_drop launch_drop_per_tick missile_radius "
     "armed_missile_hull missile_turn_rate pod_speed pod_radius pod_ticks probe_drop probe_ahead "
     "probe_speed probe_radius probe_ticks gun_ahead gun_speed gun_radius gun_life_ticks "
     "gun_alarm_ticks cannon_damage heavy_cannon_damage cannon_life_extra blaster_damage "
     "bolt_speed bolt_turn_rate bolt_radius bolt_side bolt_range damage_per_hull "
     "craft_check_radius halt_hull halt_damage player_box_bumps bump_full_speed bump_keep_percent "
     "bump_rebound bump_rest_frames:integer bump_push_other launch_grace_frames bounce_ticks "
     "bump_damage_shift player_struck_radius heavy_hit armour_hull spark_life spark_speed "
     "explosion_life come_home_distance sight_cone flee_distance warning_ticks demand_least "
     "demand_spread_mask demand_first_ticks demand_next_ticks score_per_hull salvage_divisor "
     "salvage_absorbed_shift beat_length pod_rush_speed hull_sight_range blaster_delay "
     "blaster_least blaster_cost blaster_full blaster_rise spin_rate meeting_still_frames "
     "meeting_still_speed meeting_approach_gain meeting_approach_frames meeting_max_frames "
     "meeting_warn_frames meeting_engage_frames fighter_launch_in_hail turret_guided_launch "
     "turret_sight_range blaster_life_extra blaster_sight_range"},
    {"fight shape", "the fights' shape", "fight_shape.schema.json", "rules/fight_shape.json", false,
     "", "", "objects launch_types probe_item"},
    {"fight world", "the fights' world", "fight_world.schema.json", "rules/fight_world.json", false,
     "world", "",
     "world substeps_most pair_steps_most restitution friction scrape_speed spin_scale spin_cap "
     "spin_decay_frames thrust_cancel drift_decay unpowered_drift_decay damage_ref_speed "
     "damage_ref damage_cap damage_floor_speed damage_ref_mass bump_rest_frames:integer "
     "player_mass ship_ship debris_most debris_life debris_speed debris_model bump_sound "
     "heavy_sound scrape_sound heavy_impulse shake_least shake_most shake_frames "
     "shots_inherit_velocity explosion_keeps_velocity rigid_contacts spin_about_centre "
     "rigid_spin_cap hold_torque hold_mass_ref hold_power_ref thrust_accel thrust_power_ref "
     "player_speed_percent pace_percent ship_speed_percent reverse_fraction scenery_bodies "
     "sky_bodies gyro_terms contact_points part_mass bolt_mass blaster_bolt_mass missile_mass "
     "recoil_fraction craft_recoil_centre blast_impulse blast_radius blast_by_size "
     "damage_by_energy gravity_constant gravity_feel gravity_reach gravity_between "
     "gravity_through_thrust leash_banner recall_frames recall_speed recall_close_speed "
     "recall_tolerance turret_damage thruster_sway thruster_heave thruster_roll thruster_surge "
     "thruster_top thruster_ramp thruster_settle throttle_catch_up throttle_spool gunner_reach "
     "gunner_turn gunner_error gunner_error_frames gunner_settle_frames gunner_fire_within "
     "gunner_lead gunner_wait_frames craft_station wingman_range wingman_guard wingman_fire_range "
     "wingman_clear wingman_speed wingman_turn wingman_error wingman_error_frames "
     "wingman_settle_frames wingman_fire_within wingman_lead wingman_wait_frames wingman_tug_look "
     "wingman_tug_room wingman_tug_react wingman_tug_turn wingman_tug_error wingman_tug_speed "
     "wingman_tug_home wingman_tug_near wingman_tug_weave_frames wingman_tug_loop recall_standoff "
     "hit_effects hit_shake hit_nudge craft_thruster_sway craft_thruster_heave "
     "craft_thruster_surge craft_thruster_roll craft_thruster_top"},
    {"fight effects", "the fights' effects", "fight_effects.schema.json",
     "rules/fight_effects.json", false, "", "", "sheet dealt taken viewport destroyed"},
    {"fleet ships", "the ships of the peoples it fights", "fleet_ships.schema.json",
     "rules/fleet_ships.json", false, "peoples", "", "peoples:object behaviours:object"},
    {"saving", "where the game may be saved", "saving.schema.json", "rules/saving.json", false,
     "checkpoints", "", "checkpoints inside refusal"},
    {"new game", "where a new game starts", "new_game.schema.json", "rules/new_game.json", false,
     "starts", "", "starts system:string"},
    {"docking ports", "the docking ports", "ports.schema.json", "rules/ports.json", false, "ports",
     "", "ports:object bump_speed:integer bump_percent:integer"},
    {"ship", "the ship", "ship.schema.json", "rules/ship.json", false, "bays", "",
     "bays new_ship above_count practice roles refit_saved_ships numbers hit_table hull:object"},
    {"chart layout", "the chart's layout", "chart_layout.schema.json", "layouts/chart.json", false,
     "", "",
     "space shape cockpit view centre bar:object fuel_required fuel_onboard clear_colour:integer "
     "marks below stars:objects information plain:object steps:object eye:object mode map"},
    {"place encounter", "an encounter at a place", "encounter.schema.json", "encounters/*.json",
     false, "at", "",
     "at when:array chance:integer repeat priority:integer speaks:string player:object "
     "begins notice:string ships:objects bodies:object keeps:object "
     "improves:string base_print:string",
     false, true},
    {"system bodies", "a system's bodies", "system_bodies.schema.json", "bodies/*.json", false,
     "system bodies", "", "system:string bodies:object", false, true},
    {"cinematic layout", "the views from outside", "cinematic.schema.json",
     "layouts/cinematic.json", false, "", "",
     "muzzle glow:objects burn_glow:object free hud:object banner views"},
    {"cockpit layout", "a cockpit's layout", "cockpit_layout.schema.json",
     "layouts/cockpit.json layouts/cockpits/*.json", false, "", "",
     "space:array shape window:object star_field stars:integer streak eye:object windows "
     "indicators sky dust star_spread focal field_of_view_setting square_models radar_ranges "
     "blink_entries missiles_per_row radar:object display:object hull_bar message:object "
     "view_label dock_readout hoist:object meter crosses slider fuel:object lights:object bars "
     "dials glow_first "
     "sight_colour "
     "target_mark flight_path glare_colour doors missile crafts plain:object"},
    {"ending layout", "the ending's layout", "ending_layout.schema.json", "layouts/ending.json",
     false,
     "space text_colour text_shade fonts text_font title_font stars scene page narration "
     "closing_title closing_line planet glow fades outcomes",
     "",
     "space:array shape text_colour:integer text_shade fonts:string text_font title_font "
     "stars:object scene:array page:object narration closing_title closing_line page_heading "
     "page_panel planet glow:array fades outcomes"},
    {"engine room layout", "the engine room's layout", "engine_room_layout.schema.json",
     "layouts/engine_room.json", false,
     "pictures font cuts_a cuts_b lists board flash_pictures lights columns picks zone_name "
     "listing",
     "",
     "space:array shape pictures:object font:object rows clear:integer backdrop_at cuts_a cuts_b "
     "offset_a offset_b lists board flash_pictures lights:object columns picks pick_order zones "
     "zone_name listing tip keepsakes spare_count rack refit:object hull:object fans "
     "unpictured:object leave_actions key_step pointer_start"},
    {"system view layout", "a system view layout", "system_view_layout.schema.json",
     "layouts/system_view.json", false, "", "",
     "space shape title frame owner status:object position fuel:object deposits_heading deposits "
     "nothing message:object menu:object pointer picture:object description menu_without "
     "show_closed_lines hide_unvisited hide_unscanned scan_probes leave_by_flow font:object "
     "colours:object"},
    {"talk layout", "the talk page's layout", "talk_layout.schema.json", "layouts/talk.json", false,
     "scene places probe arrangements moves sprites bar button_area scroll_up_at scroll_down_at "
     "window text_x text_depth centred_width text_colour left_label right_label_x right_label_dy "
     "shadow label_colour label_shadow lit_inset choice_colour choice_flash arrow_colour "
     "arrow_flash more_above more_below",
     "",
     "space shape scene:array clear_colour:integer scene_colours terrains choices buttons "
     "places:objects probe arrangements moves sprites bar:object button_area scroll_up_at "
     "scroll_down_at window:array window_colour text_x text_depth centred_width "
     "text_colour:integer left_label buttons_picture label_font label_over_lit right_label_dx "
     "right_label_x right_label_dy shadow label_colour label_shadow lit_inset choice_colour "
     "choice_flash arrow_colour arrow_flash more_above more_below captions:object "
     "live_call:object"},
    {"trade layout", "the trading page's layout", "trade_layout.schema.json", "layouts/trade.json",
     false, "space pictures fonts colours pieces items page value_bar words", "",
     "one_page table_tile heading_align values_view tables:array unwanted take_back extra_buttons "
     "scroll_arrows space:array shape pictures:object fonts:object colours:object pieces "
     "items:object page:object value_bar resources values words"},
    {"trade buttons", "the trading page's buttons", "", "layouts/trade_buttons.json", false,
     "extra_buttons", "", "extra_buttons"},
    {"boxes", "the words and choice boxes", "boxes.schema.json", "layouts/boxes.json", false, "",
     "", "", true},
    {"pilot", "what a new game asks of its pilot", "pilot.schema.json", "pilot.json", false,
     "words names suits", "",
     "background words:object name_length:integer names:array suits:objects"},
    {"window pages layout", "a window pages layout", "window_pages.schema.json",
     "layouts/window_pages.json", false, "", "",
     "space shape window:array backdrop clear:integer menu:object menu_controls:object "
     "file_dialog:object status_page mod_page quit_prompt full_colour:string"},
    {"controls page", "the page that shows the controls", "", "layouts/controls_test.json", false,
     "", "", "space shape area:object palette icon:object theme:object scheme:string skins:array"},
    {"form look", "how a script's form looks", "form_look.schema.json", "layouts/controls/*.json",
     false, "", "",
     "space:array shape area:array palette:string skin scheme:string theme:object toggles:string"},
    {"control skin", "a look of the controls", "control_skin.schema.json",
     "layouts/control_skins/*.json", false, "", "",
     "name:string row:integer pad:integer gap:integer clear backdrop:string tint:object "
     "theme:object scheme:string toggles:string looks:object"},
    {"cockpit content", "the cockpit's pictures and tables", "cockpit_content.schema.json",
     "content/cockpit.json", false, "", "",
     "picture:string bracket_picture stars:object radar:object blink lights:objects gauge_bars "
     "system_names glow_shades scenery"},
    {"lighting", "the lighting", "lighting.schema.json", "content/lighting.json", false, "", "",
     "sun:integer shade:integer lamps:integer shine:integer particles:integer "
     "shadow_edge:integer flight_shade:integer own_light:array sun_from:array"},
    {"model looks", "what a pack adds to its models", "model_looks.schema.json",
     "content/model_looks.json", false, "", "",
     "lamps:object parts:object emitters:object marks:object areas:object same_as:object"},
    {"textures", "the textures models may wear", "textures.schema.json", "textures/textures.json",
     false, "textures", "", "textures:object"},
    {"particles", "the kinds of particles", "particles.schema.json", "content/particles.json",
     false, "", "", "", true},
    {"star map", "how the star map looks", "star_map.schema.json", "content/star_map.json", false,
     "", "",
     "dots:object lines:object course:object grid:object dust:object names:object "
     "turn:object systems:object"},
    {"fight words", "the fights' words", "fight_words.schema.json", "content/fight_words.json",
     false, "", "",
     "from_the_hail from_the_warning demand surrender fleet_gone fleet_destroyed pod_needs_home "
     "detail_level frame_rate probe_launched probe_no_reply hail_no_reply fleet_near probe_none "
     "hold_on hold_off assist_on assist_off leash recall_on recall_off recall_failed gunner "
     "wingman wingman_tug hull_hit hull_low hull_breached destroyed_title destroyed_load "
     "destroyed_menu destroyed_quit docked undock_first undock_hint board_hint hoist port_readout "
     "window_views "
     "view_fore "
     "view_starboard "
     "view_aft "
     "view_port view_turret hails former_name new_name salvage"},
    {"screen words", "the screens' words", "screen_words.schema.json", "content/screen_words.json",
     false, "", "",
     "menus file_dialog:array status:object chart journey refit:object species_names ending "
     "rules system_page trade_page"},
    {"world names", "the worlds' names", "world_names.schema.json", "content/world_names.json",
     false, "", "",
     "emptied founded gift_base settled_colony reclaimed_colony given_in_talks second_cluster "
     "third_cluster fourth_cluster delivery symbols talk_words cicis_words dignee_titles "
     "dignee_world"},
    {"hit boxes", "the hit boxes", "hit_boxes.schema.json", "content/hit_boxes.json", false, "", "",
     "player species:arrays"},
    {"viewer", "the ship viewer's list", "viewer.schema.json", "content/viewer.json", false, "", "",
     "pitch space:array loop:boolean hand shape ships"},
    {"stand-ins", "the stand-ins of pictures, terrains and models", "stand_ins.schema.json",
     "content/stand_ins.json", false, "", "", "pictures:object terrains:object models:object"},
    {"starting goods", "the starting goods", "starting_goods.schema.json",
     "content/starting_goods.json", false, "", "", "", true},
    {"ship stats", "the species' ships' numbers", "", "content/ship_stats.json", false, "", "", "",
     true},
    {"conversations", "the list of the conversations", "conversations.schema.json", "dialog/*.json",
     true, "species graph bin", "",
     "cluster species graph bin pan terrain terrain_number ship_terrain font"},
    {"conversation", "a conversation", "dialog.schema.json", "dialog/*.json", false,
     "bin start states", "",
     "bin on_start start init on_end world_inputs derived insert_species states", false, true},
    {"conversation graph", "a conversation graph", "", "dialog/*.json", false, "start nodes", "",
     "start:string nodes:object"},
    {"words", "a speaker's words", "dialogue.schema.json", "words/*.json", false, "labels nodes",
     "", "speaker:string species:integer face labels nodes"},
    {"2d scene (flip-book)", "a 2D scene (flip-book)", "flipbook_scene.schema.json",
     "scenes/2d/*.json", false, "picture at frames loop ticks_a_frame", "",
     "kind:=speaker speaker:string species:integer terrain space:array frame_size picture:string "
     "at frames loop:array ticks_a_frame"},
    {"2d scene (terrain)", "a 2D scene (terrain)", "", "scenes/2d/*.json", false, "kind picture",
     "", "kind:=terrain picture:string system:string space:array size at turns"},
    {"2d scene (sprite speaker)", "a 2D scene (a speaker that is a sprite)",
     "sprite_speaker.schema.json", "scenes/2d/*.json", false, "kind sprite at", "",
     "kind:=sprite sprite:string at:array idle:string talk:string talk_ticks:object "
     "speaker:string species:integer terrain:string space:array"},
    {"sprite", "a sprite", "sprite.schema.json", "sprites/*.json", false,
     "format sheet frames tags", "",
     "format:integer sheet:string frames:objects tags:object events:object points:object "
     "layers:object hit:string dye_mask:string"},
    {"3d scene", "a 3D scene", "scene3d.schema.json", "scenes/3d/*.json", false, "format",
     "bodies cameras cockpits",
     "format:integer seed system:object sky:object space:array shape palette_species "
     "bodies:objects cameras:object cockpits:object boxes:object paths:object "
     "light:object"},
    {"room", "a room", "room.schema.json", "rooms/*.json", false, "format",
     "objects backdrop walkable actors entries",
     "format:integer made_by:string made_print:string improved_from:string base_print:string "
     "space:array shape backdrop:string colour:integer outline seed "
     "objects:objects "
     "walkable:objects walk_behinds:objects scale:object actors:objects entries:objects "
     "windows:objects emitters:objects"},
    {"sequence", "a sequence", "sequence.schema.json", "sequences/*.json", false, "steps", "",
     "space:array shape steps:array"},
    {"meshes", "a list of meshes", "meshes.schema.json", "models/*.json", false, "meshes", "",
     "meshes lamp_glow:object"},
    {"font", "a font", "fonts.schema.json", "fonts/*.json", true,
     "atlas first_char glyphs cell_width cell_height height", "",
     "atlas first_char glyphs cell_width cell_height height descender spacing fixed_width detail "
     "soft fine_of widths"},
    {"benchmark sequence", "a benchmark's sequence", "benchmark.schema.json", "benchmarks/*.json",
     false, "format title kind frames", "",
     "format:integer title:string kind:string seed skip_ticks frames draw scored order group "
     "cost_of_interpolation:boolean antialias:boolean expect:objects scene3d:string room:string "
     "entry args answers "
     "recording:string fight:object"},
    {"benchmark set list", "a benchmark set's list of its files", "", "SET.json", false,
     "format set version frozen files", "",
     "format:integer set:string version:integer frozen:boolean files:object"},
    {"picture cuts", "a picture's cuts", "", "pictures/**/*.cuts.json", false, "", "", "", true},
};

/// The words of `text` parted by spaces.
std::vector<std::string> words_of(std::string_view text) {
    std::vector<std::string> out;
    std::size_t at = 0;
    while (at < text.size()) {
        const auto end = std::min(text.find(' ', at), text.size());
        if (end > at)
            out.emplace_back(text.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

json_kind_key key_of(const std::string& word) {
    json_kind_key key;
    const auto colon = word.find(':');
    key.name = word.substr(0, colon);
    if (colon == std::string::npos)
        return key;
    const std::string value = word.substr(colon + 1);
    if (value.starts_with("=")) {
        key.value = json_value::constant;
        key.constant = value.substr(1);
        return key;
    }
    static const std::pair<const char*, json_value> names[] = {
        {"object", json_value::object},   {"array", json_value::array},
        {"objects", json_value::objects}, {"arrays", json_value::arrays},
        {"string", json_value::string},   {"integer", json_value::integer},
        {"number", json_value::number},   {"boolean", json_value::boolean}};
    for (const auto& [name, v] : names)
        if (value == name)
            key.value = v;
    return key;
}

std::vector<json_kind> make_kinds() {
    std::vector<json_kind> out;
    for (const auto& w : written) {
        json_kind k;
        k.name = w.name;
        k.what = w.what;
        k.schema = w.schema;
        k.homes = words_of(w.homes);
        k.list = w.list;
        k.required = words_of(w.required);
        k.one_of = words_of(w.one_of);
        for (const auto& word : words_of(w.keys))
            k.keys.push_back(key_of(word));
        k.open = w.open;
        k.notes = w.notes;
        out.push_back(std::move(k));
    }
    return out;
}

bool holds(const json& v, const json_kind_key& key) {
    const auto every = [&](auto test) { return v.is_array() && std::ranges::all_of(v, test); };
    switch (key.value) {
    case json_value::any:
        return true;
    case json_value::object:
        return v.is_object();
    case json_value::array:
        return v.is_array();
    case json_value::objects:
        return every([](const json& e) { return e.is_object(); });
    case json_value::arrays:
        return every([](const json& e) { return e.is_array(); });
    case json_value::string:
        return v.is_string();
    case json_value::integer:
        return v.is_number_integer();
    case json_value::number:
        return v.is_number();
    case json_value::boolean:
        return v.is_boolean();
    case json_value::constant:
        return v.is_string() && v.get<std::string>() == key.constant;
    }
    return false;
}

/// Whether a value could be both of sort `a` and of sort `b`.
bool overlap(const json_kind_key& a, const json_kind_key& b) {
    using enum json_value;
    if (a.value == any || b.value == any || a.value == b.value)
        return a.value != constant || a.constant == b.constant;
    const auto pair = [&](json_value x, json_value y) {
        return (a.value == x && b.value == y) || (a.value == y && b.value == x);
    };
    return pair(array, objects) || pair(array, arrays) || pair(integer, number) ||
           pair(string, constant);
}

const json_kind_key* key_in(const json_kind& kind, std::string_view name) {
    for (const auto& k : kind.keys)
        if (k.name == name)
            return &k;
    return nullptr;
}

/// Whether one object (a file, or an entry of a list) fits `kind`.
bool object_fits(const json_kind& kind, const json& o) {
    if (!o.is_object())
        return false;
    for (const auto& r : kind.required)
        if (!o.contains(r))
            return false;
    if (!kind.one_of.empty() &&
        std::ranges::none_of(kind.one_of, [&](const std::string& k) { return o.contains(k); }))
        return false;
    if (kind.open)
        return true;
    for (const auto& [name, value] : o.items()) {
        if (kind.notes && name.starts_with("_"))
            continue;
        const auto* key = key_in(kind, name);
        if (!key || !holds(value, *key))
            return false;
    }
    return true;
}

bool fits(const json_kind& kind, const json& doc) {
    if (!kind.list)
        return object_fits(kind, doc);
    return doc.is_array() &&
           std::ranges::all_of(doc, [&](const json& e) { return object_fits(kind, e); });
}

/// The keys a file (or the entries of a list) has.
std::vector<std::string> keys_of(const json& doc) {
    std::vector<std::string> out;
    const auto add = [&](const json& o) {
        if (o.is_object())
            for (const auto& [name, value] : o.items())
                if (std::ranges::find(out, name) == out.end())
                    out.push_back(name);
    };
    if (doc.is_array())
        for (const auto& e : doc)
            add(e);
    else
        add(doc);
    return out;
}

bool name_fits(std::string_view pattern_name, std::string_view name) {
    // (`*` any plain name, `#` a whole number as the readers write it, else the name itself.)
    if (pattern_name == "*.json")
        return name.ends_with(".json") && name.size() > 5;
    if (pattern_name == "#.json") {
        if (!name.ends_with(".json") || name.size() <= 5)
            return false;
        const auto digits = name.substr(0, name.size() - 5);
        return std::ranges::all_of(digits, [](char c) { return c >= '0' && c <= '9'; }) &&
               (digits.size() == 1 || digits.front() != '0');
    }
    if (pattern_name == "*.cuts.json")
        return name.ends_with(".cuts.json") && name.size() > 10;
    return name == pattern_name;
}

bool at_home(std::string_view home, std::string_view path) {
    const auto deep = home.find("**/");
    if (deep != std::string_view::npos) {
        const auto folder = home.substr(0, deep);
        const auto last = path.rfind('/');
        return path.starts_with(folder) && last != std::string_view::npos &&
               last + 1 >= folder.size() && name_fits(home.substr(deep + 3), path.substr(last + 1));
    }
    const auto slash = home.rfind('/');
    const auto folder =
        slash == std::string_view::npos ? std::string_view() : home.substr(0, slash + 1);
    const auto last = path.rfind('/');
    const auto path_folder =
        last == std::string_view::npos ? std::string_view() : path.substr(0, last + 1);
    if (folder != path_folder)
        return false;
    const auto name = home.substr(folder.size());
    return name_fits(name, path.substr(path_folder.size()));
}

std::string_view file_name(std::string_view path) {
    const auto last = path.rfind('/');
    return last == std::string_view::npos ? path : path.substr(last + 1);
}

std::string listed(const std::vector<const json_kind*>& kinds) {
    std::string out;
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        if (i > 0)
            out += i + 1 == kinds.size() ? " and " : ", ";
        out += kinds[i]->what;
    }
    return out;
}

} // namespace

const std::vector<json_kind>& json_kinds() {
    static const std::vector<json_kind> kinds = make_kinds();
    return kinds;
}

const json_kind* find_json_kind(std::string_view name) {
    for (const auto& k : json_kinds())
        if (k.name == name)
            return &k;
    return nullptr;
}

const std::vector<std::string>& schemas_of_other_files() {
    static const std::vector<std::string> other = {"game.schema.json",
                                                   "provenance_ledger.schema.json"};
    return other;
}

std::vector<const json_kind*> kinds_of_place(std::string_view path) {
    std::vector<const json_kind*> out;
    for (const auto& k : json_kinds())
        if (std::ranges::any_of(k.homes, [&](const std::string& h) { return at_home(h, path); }))
            out.push_back(&k);
    return out;
}

bool telling_key(const json_kind& kind, std::string_view name) {
    const auto* key = key_in(kind, name);
    if (!key || kind.open)
        return false;
    for (const auto& other : json_kinds()) {
        if (&other == &kind || other.open || other.list != kind.list)
            continue;
        if (const auto* theirs = key_in(other, name); theirs && overlap(*key, *theirs))
            return false;
    }
    return true;
}

std::vector<json_fit> kinds_of_content(std::string_view text) {
    const json doc = json::parse(text, nullptr, false);
    std::vector<json_fit> out;
    if (doc.is_discarded())
        return out;
    for (const auto& k : json_kinds())
        if (!k.open && fits(k, doc))
            out.push_back({&k, false});
    const auto keys = keys_of(doc);
    for (auto& f : out)
        f.strong = std::ranges::any_of(
                       keys, [&](const std::string& key) { return telling_key(*f.kind, key); }) ||
                   (!f.kind->required.empty() && out.size() == 1);
    return out;
}

bool fits_kind(const json_kind& kind, std::string_view text) {
    const json doc = json::parse(text, nullptr, false);
    return !doc.is_discarded() && fits(kind, doc);
}

std::optional<std::string> home_of(const json_kind& kind, std::string_view path) {
    const auto name = file_name(path);
    if (kind.homes.empty())
        return std::nullopt;
    // (A fixed home whose name is not the file's gives way to a by-name home, where there is one:
    // a cockpit layout called `seat.json` goes to `layouts/cockpits/seat.json`.)
    for (const auto& home : kind.homes) {
        if (home.find('*') == std::string::npos && home.find('#') == std::string::npos &&
            file_name(home) != name && std::ranges::any_of(kind.homes, [](const std::string& h) {
                return h.find('*') != std::string::npos;
            }))
            continue;
        if (home.find("**/") != std::string::npos)
            return std::nullopt; // (only an open kind lives there, and none is moved)
        const auto slash = home.rfind('/');
        const std::string folder = slash == std::string::npos ? "" : home.substr(0, slash + 1);
        const std::string pattern = home.substr(folder.size());
        if (pattern == "*.json" || pattern == "#.json") {
            if (!name_fits(pattern, name))
                return std::nullopt;
            return folder + std::string(name);
        }
        return home;
    }
    return std::nullopt;
}

std::string home_words(std::string_view home) {
    std::string out;
    for (const char c : home)
        out += c == '*'   ? std::string("<name>")
               : c == '#' ? std::string("<number>")
                          : std::string(1, c);
    return out;
}

bool judged_place(std::string_view path) {
    const auto slash = path.find('/');
    if (file_name(path).starts_with("."))
        return false;
    if (slash == std::string_view::npos)
        return true;
    const auto folder = path.substr(0, slash);
    static constexpr std::string_view folders[] = {
        "benchmarks", "bodies",   "clusters", "content", "dialog",    "fonts",   "layouts",
        "models",     "pictures", "rules",    "scenes",  "sequences", "sprites", "words"};
    if (std::ranges::find(folders, folder) == std::end(folders))
        return false;
    // (Hidden folders below are left alone too.)
    std::size_t at = slash + 1;
    while (true) {
        const auto next = path.find('/', at);
        if (next == std::string_view::npos)
            return true;
        if (path[at] == '.')
            return false;
        at = next + 1;
    }
}

bool in_old_scenes_folder(std::string_view path) {
    return path.starts_with("scenes/") && path.find('/', 7) == std::string_view::npos &&
           path.ends_with(".json");
}

json_verdict judge_json_file(std::string_view path, std::string_view text) {
    json_verdict v;
    const json doc = json::parse(text, nullptr, false);
    if (doc.is_discarded())
        return v;
    v.place = kinds_of_place(path);
    v.error = in_old_scenes_folder(path);
    if (std::ranges::any_of(v.place, [&](const json_kind* k) { return fits(*k, doc); })) {
        v.found = json_verdict::rule::right;
        return v;
    }
    const auto fitting = kinds_of_content(text);
    std::vector<const json_kind*> strong, weak;
    for (const auto& f : fitting)
        (f.strong ? strong : weak).push_back(f.kind);
    if (strong.size() == 1) {
        v.found = json_verdict::rule::misplaced;
        v.kinds = strong;
        v.target = home_of(*strong.front(), path);
        v.error = true;
        return v;
    }
    if (!strong.empty() || !weak.empty()) {
        v.found = json_verdict::rule::unclear;
        v.kinds = strong.empty() ? weak : strong;
        return v;
    }
    v.found = v.place.empty() ? json_verdict::rule::unknown : json_verdict::rule::unlike_place;
    return v;
}

std::string verdict_words(std::string_view path, const json_verdict& verdict,
                          std::string_view picture) {
    const std::string at(path);
    switch (verdict.found) {
    case json_verdict::rule::not_json:
    case json_verdict::rule::right:
        return {};
    case json_verdict::rule::misplaced: {
        const auto* kind = verdict.kinds.front();
        std::string line = at + " looks like " + kind->what + ": ";
        if (!verdict.target)
            return line + "move it to " + home_words(kind->homes.front()) +
                   " by hand (its name cannot be one there)";
        line += "move to " + *verdict.target;
        if (!picture.empty())
            line += " (with " + std::string(picture) + ")";
        return line;
    }
    case json_verdict::rule::unclear:
        if (verdict.kinds.size() == 1)
            return at + " may be " + verdict.kinds.front()->what +
                   ", but has only keys other files share: not moved; move it by hand if it is";
        return at + " fits " + listed(verdict.kinds) + ": not moved; rename it by hand";
    case json_verdict::rule::unlike_place:
        return at + " does not look like " + listed(verdict.place) + "; its reader will say why";
    case json_verdict::rule::unknown:
        return at + ": no run reads it, and it looks like no file the program knows";
    }
    return {};
}

std::string old_scene_words(std::string_view path, std::string_view picture) {
    const std::string name(file_name(path));
    std::string line = std::string(path) + ": picture scenes are in scenes/2d/ now: move it";
    if (!picture.empty())
        line += " (and " + std::string(picture) + ")";
    return line + " to scenes/2d/" + name + "; 'starspeed-pack folders --fix <pack>' does it";
}

std::string scene_picture(std::string_view text) {
    const json doc = json::parse(text, nullptr, false);
    if (doc.is_object() && doc.contains("picture") && doc.at("picture").is_string())
        return doc.at("picture").get<std::string>();
    return {};
}

} // namespace starspeed::games::pack
