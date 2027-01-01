#include "studio/core/word_places.h"

#include "studio/core/data_fields.h"
#include "studio/core/json_edit.h"
#include "studio/core/own_data.h"
#include "studio/core/strings.h"
#include "studio/core/word_links.h"

#include <algorithm>
#include <set>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

using in = shown_in;

constexpr std::string_view screens = "content/screen_words.json",
                           fight = "content/fight_words.json";

/// The first that names a place says where its words are shown, so the closer ones come first.
/// (What is said of each is the key of its words.)
constexpr word_place all_places[] = {
    // The screens round the flight.
    {screens, "menus/cockpit/0", "word_places.title_cockpit_s_menu"},
    {screens, "menus/cockpit", "word_places.choice_cockpit_s_menu"},
    {screens, "menus/pages", "word_places.page_words_shown_cockpit"},
    {screens, "file_dialog/0", "word_places.before_name_typed_game"},
    {screens, "file_dialog/2", "word_places.no_saved_game_has"},
    {screens, "file_dialog/3", "word_places.game_cannot_saved_because"},
    {screens, "file_dialog/4", "word_places.title_page_saves_game"},
    {screens, "file_dialog/6", "word_places.title_page_loads_game"},
    {screens, "file_dialog/8", "word_places.file_chosen_no_saved"},
    {screens, "file_dialog/10", "word_places.game_could_not_saved"},
    {screens, "file_dialog", "word_places.page_saves_loads_games"},
    {screens, "status/congratulation", "word_places.page_cluster_ready_colony"},
    {screens, "status", "word_places.status_page_4"},
    {screens, "chart/mine_refusals", "word_places.star_chart_mining_refused"},
    {screens, "chart/labels/0", "word_places.star_chart_before_fuel"},
    {screens, "chart/labels/1", "word_places.star_chart_before_fuel_aboard"},
    {screens, "chart/labels/2", "word_places.star_chart_system_nothing"},
    {screens, "chart/labels/3", "word_places.star_chart_while_gathers"},
    {screens, "chart/labels/4", "word_places.star_chart_before_distance"},
    {screens, "chart", "word_places.star_chart_s_page"},
    {screens, "journey/lines/8", "word_places.on_journey_fuel_runs", in::message_bar},
    {screens, "journey/lines/10", "word_places.journey_asked_navigator_broken", in::message_bar},
    {screens, "journey/lines/11", "word_places.journey_asked_navigator_broken_there",
     in::message_bar},
    {screens, "journey/lines/12", "word_places.journey_asked_system_ship", in::message_bar},
    {screens, "journey/lines/13", "word_places.there_not_enough_fuel", in::message_bar},
    {screens, "journey", "word_places.cockpit_on_journey_4", in::message_bar},
    {screens, "refit/done", "word_places.cockpit_when_refit_ends", in::message_bar},
    {screens, "system_page/owner", "word_places.system_s_page_before"},
    {screens, "system_page/status", "word_places.system_s_page_before_kind"},
    {screens, "system_page/position", "word_places.system_s_page_before_position"},
    {screens, "system_page/deposits", "word_places.system_s_page_over", in::system_line},
    {screens, "system_page/nothing", "word_places.system_s_page_has"},
    {screens, "system_page/nobody", "word_places.system_s_page_nobody"},
    {screens, "system_page/player", "word_places.system_s_page_name"},
    {screens, "system_page/unheld", "word_places.system_s_page_nobody_holds"},
    {screens, "system_page/kinds/0", "word_places.system_s_page_kind"},
    {screens, "system_page/kinds/1", "word_places.system_s_page_kind_place"},
    {screens, "system_page/kinds/2", "word_places.system_s_page_kind_place_nobody"},
    {screens, "system_page/deposit_kinds", "word_places.system_s_page_name_kind"},
    {screens, "system_page/mined_mark", "word_places.system_s_page_after"},
    {screens, "system_page/menu/0", "word_places.menu_system_s_page", in::people_menu},
    {screens, "system_page/menu/1", "word_places.menu_system_s_page_trade", in::people_menu},
    {screens, "system_page/menu/2", "word_places.menu_system_s_page_mine", in::system_menu},
    {screens, "system_page/menu/3", "word_places.menu_system_s_page_fly", in::system_menu},
    {screens, "system_page/menu/4", "word_places.menu_system_s_page_look", in::system_menu},
    {screens, "system_page/menu/5", "word_places.menu_system_s_page_leave", in::system_menu},
    {screens, "system_page/messages/0", "word_places.system_s_page_when", in::system_line},
    {screens, "system_page/messages/1", "word_places.system_s_page_there", in::system_line},
    {screens, "system_page/messages/2", "word_places.system_s_page_nothing", in::system_line},
    {screens, "system_page/messages/3", "word_places.system_s_page_nothing_can", in::system_line},
    {screens, "system_page/unvisited/0", "word_places.system_s_page_place", in::system_line},
    {screens, "system_page/unvisited/1", "word_places.menu_system_s_page_people"},
    {screens, "system_page/unscanned/0", "word_places.system_s_page_deposits"},
    {screens, "system_page/unscanned/1", "word_places.system_s_page_people"},
    {screens, "system_page/descriptions/*", "word_places.what_page_system_0", in::description},
    {screens, "trade_page/title", "word_places.default_trading_page_before"},
    {screens, "trade_page/goods", "word_places.default_trading_page_heading"},
    {screens, "trade_page/aboard", "word_places.default_trading_page_heading_how"},
    {screens, "trade_page/aboard_short", "word_places.default_trading_page_same"},
    {screens, "trade_page/pays", "word_places.default_trading_page_heading_what"},
    {screens, "trade_page/asks", "word_places.default_trading_page_heading_what_they"},
    {screens, "trade_page/trade", "word_places.default_trading_page_heading_what_on"},
    {screens, "trade_page/give", "word_places.default_trading_page_before_how"},
    {screens, "trade_page/take", "word_places.default_trading_page_before_how_many"},
    {screens, "trade_page/you_have", "word_places.default_trading_page_over"},
    {screens, "trade_page/they_have", "word_places.default_trading_page_over_list"},
    {screens, "trade_page/table", "word_places.default_trading_page_over_table"},
    {screens, "trade_page/you_give", "word_places.default_trading_page_what"},
    {screens, "trade_page/you_take", "word_places.default_trading_page_what_taken"},
    {screens, "trade_page/nothing", "word_places.default_trading_page_list"},
    {screens, "trade_page/fuel", "word_places.default_trading_page_before_fuel"},
    {screens, "trade_page/choose", "word_places.default_trading_page_while"},
    {screens, "trade_page/fair", "word_places.default_trading_page_when"},
    {screens, "trade_page/offer_more", "word_places.default_trading_page_when_too"},
    {screens, "trade_page/offer_more_end", "word_places.default_trading_page_same_after"},
    {screens, "trade_page/take_something", "word_places.default_trading_page_when_nothing"},
    {screens, "trade_page/want_more", "word_places.default_trading_page_when_they"},
    {screens, "trade_page/take_back", "word_places.default_trading_page_good"},
    {screens, "trade_page/done", "word_places.default_trading_page_when_deal"},
    {screens, "trade_page/done_filled", "word_places.default_trading_page_same_when"},
    {screens, "trade_page/not_bought", "word_places.default_trading_page_good_they"},
    {screens, "trade_page/not_sold", "word_places.default_trading_page_good_they_do"},
    {screens, "trade_page/none_left", "word_places.default_trading_page_when_ship"},
    {screens, "trade_page/table_full", "word_places.default_trading_page_when_table"},
    {screens, "trade_page/tank_full", "word_places.default_trading_page_when_tank"},
    {screens, "trade_page/no_page", "word_places.default_trading_page_when_page"},
    {screens, "trade_page/deal", "word_places.default_trading_page_button"},
    {screens, "trade_page/clear", "word_places.default_trading_page_button_clears"},
    {screens, "trade_page/leave", "word_places.default_trading_page_button_leaves"},
    {screens, "species_names/*", "word_places.name_people_wherever_game"},
    {screens, "ending", "word_places.pages_end_game_4"},
    {screens, "rules", "word_places.game_s_own_rules"},
    // The fights.
    {fight, "from_the_hail/lines/0", "word_places.cockpit_fleet_may_attack", in::message_bar},
    {fight, "from_the_hail/lines/1", "word_places.cockpit_when_fleet_begins", in::message_bar},
    {fight, "from_the_hail/lines/2", "word_places.cockpit_when_people_refuses", in::message_bar},
    {fight, "from_the_hail/lines/3", "word_places.cockpit_when_people_never", in::message_bar},
    {fight, "from_the_hail", "word_places.cockpit_when_people_refuses_fight", in::message_bar},
    {fight, "from_the_warning/lines/0", "word_places.cockpit_fleet_may_attack", in::message_bar},
    {fight, "from_the_warning", "word_places.cockpit_fleet_comes_near", in::message_bar},
    {fight, "demand/refused", "word_places.cockpit_when_player_refuses", in::message_bar},
    {fight, "demand/first_half", "word_places.cockpit_when_fleet_demands", in::message_bar},
    {fight, "demand/second_half", "word_places.cockpit_when_fleet_demands_goods", in::message_bar},
    {fight, "demand/met", "word_places.cockpit_when_player_gives", in::message_bar},
    {fight, "surrender", "word_places.cockpit_when_player_gives_up", in::message_bar},
    {fight, "fleet_gone", "word_places.cockpit_when_fleet_has", in::message_bar},
    {fight, "fleet_destroyed", "word_places.cockpit_when_fleet_has_been", in::message_bar},
    {fight, "pod_needs_home", "word_places.cockpit_when_escape_pod", in::message_bar},
    {fight, "detail_level", "word_places.fight_when_level_detail", in::message_bar},
    {fight, "frame_rate", "word_places.fight_when_pictures_second", in::message_bar},
    {fight, "probe_launched", "word_places.cockpit_when_probe_launched", in::message_bar},
    {fight, "probe_no_reply", "word_places.cockpit_when_probe_finds", in::message_bar},
    {fight, "hail_no_reply", "word_places.cockpit_when_fleet_does", in::message_bar},
    {fight, "probe_none", "word_places.cockpit_when_there_no", in::message_bar},
    {fight, "fleet_near", "word_places.on_star_chart_when", in::message_bar},
    {fight, "hold_on", "word_places.fight_when_attitude_hold", in::message_bar},
    {fight, "hold_off", "word_places.fight_when_attitude_hold_put", in::message_bar},
    {fight, "assist_on", "word_places.fight_when_flight_assist", in::message_bar},
    {fight, "assist_off", "word_places.fight_when_flight_assist_put", in::message_bar},
    {fight, "leash", "word_places.fight_when_craft_strays", in::message_bar},
    {fight, "recall_on", "word_places.fight_when_craft_called", in::message_bar},
    {fight, "recall_off", "word_places.fight_when_call_craft", in::message_bar},
    {fight, "recall_failed", "word_places.fight_when_craft_called_back", in::message_bar},
    {fight, "gunner", "word_places.first_time_fight_turret", in::message_bar},
    {fight, "wingman", "word_places.first_time_fight_fighter", in::message_bar},
    {fight, "wingman_tug", "word_places.first_time_fight_ship", in::message_bar},
    {fight, "docked", "word_places.cockpit_when_ship_docks", in::message_bar},
    {fight, "undock_first", "word_places.cockpit_when_drive_asked", in::message_bar},
    {fight, "undock_hint", "word_places.cockpit_after_line_docking"},
    {fight, "board_hint", "word_places.cockpit_after_how_go"},
    {fight, "hull_hit", "word_places.first_time_fight_hit", in::message_bar},
    {fight, "hull_low", "word_places.fight_when_little_hull", in::message_bar},
    {fight, "hull_breached", "word_places.when_ship_breaks_up", in::message_bar},
    {fight, "destroyed_title", "word_places.title_page_after_ship"},
    {fight, "destroyed_load", "word_places.page_after_ship_destroyed"},
    {fight, "destroyed_menu", "word_places.page_after_ship_destroyed_go"},
    {fight, "destroyed_quit", "word_places.page_after_ship_destroyed_end"},
    {fight, "window_views", "word_places.cockpit_when_view_goes", in::message_bar},
    {fight, "view_fore", "word_places.word_corner_view_ahead"},
    {fight, "view_starboard", "word_places.word_corner_view_right"},
    {fight, "view_aft", "word_places.word_corner_view_behind"},
    {fight, "view_port", "word_places.word_corner_view_left"},
    {fight, "view_turret", "word_places.word_corner_view_from"},
    {fight, "hoist/name", "word_places.beside_cockpit_s_hoist"},
    {fight, "hoist", "word_places.cockpit_when_pilot_may", in::message_bar},
    {fight, "hails/*/closing", "word_places.cockpit_fleet_0_bears", in::message_bar},
    {fight, "hails/*/passing", "word_places.cockpit_fleet_0_goes", in::message_bar},
    {fight, "hails/*/approach", "word_places.cockpit_when_ship_goes", in::message_bar},
    {fight, "hails/*/warning", "word_places.cockpit_while_fleet_0", in::message_bar},
    {fight, "port_readout", "word_places.readout_guides_ship_into"},
    {"content/world_names.json", "emptied/name", "word_places.name_system_has_been"},
    {"content/viewer.json", "ships/*/*/name", "word_places.ship_viewer_name_ship"},
    {"content/viewer.json", "ships/*/*/about", "word_places.ship_viewer_what_says"},
    {"content/cockpit.json", "system_names/*", "word_places.cockpit_name_part_ship"},
    {"content/cockpit.json", "scenery/second/places/*/dock/docked",
     "word_places.cockpit_when_ship_docks_station", in::message_bar},
    {"content/stations.json", "*/dock/docked", "word_places.cockpit_when_ship_docks_station",
     in::message_bar},
    // Names, and what else the rules say.
    {"clusters/*.json", "systems/*/name", "word_places.name_star_system_wherever"},
    {"dialog/*.json", "speakers/*", "word_places.name_of_who_speaks_for_state"},
    {"rules/items.json", "items/*/name", "word_places.name_item_wherever_game"},
    {"rules/ports.json", "ports/*/docked", "word_places.cockpit_when_ship_docks_station",
     in::message_bar},
    {"rules/saving.json", "refusal", "word_places.game_may_not_saved"},
    {"encounters/*.json", "notice", "word_places.cockpit_when_encounter_file", in::message_bar},
    // The menus and what is before them.
    {"menus.json", "pages/*/choices/*/label", "word_places.line_menu_page_0", in::menu_line},
    {"menus.json", "pages/*/choices/*/locked_says", "word_places.line_menu_page_0_while",
     in::menu_line},
    {"menus.json", "pages/*/words/*/text", "word_places.words_on_menu_page", in::menu_words},
    {"sequences/*.json", "steps/*/text", "word_places.shown_opening_closing_pages"},
    {"pilot.json", "words", "word_places.page_on_which_player"},
    {"pilot.json", "names", "word_places.name_page_pilot_offers"},
    {"pilot.json", "suits/*/name", "word_places.page_pilot_name_suit"},
    {"pilot.json", "suits/*/schemes/*/name", "word_places.page_pilot_name_suit_s"},
    // The rooms.
    {"rooms/*.json", "objects/*/name", "word_places.room_file_name_thing"},
    {"rooms/*.json", "actors/*/name", "word_places.room_file_name_someone"},
    // The pages' own words.
    {"layouts/trade.json", "words/title", "word_places.trading_page_before_people"},
    {"layouts/trade.json", "words/buttons", "word_places.trading_page_button_4"},
    {"layouts/trade.json", "words/items", "word_places.trading_page_name_item", in::trade_line},
    {"layouts/trade.json", "words/about", "word_places.trading_page_line_about", in::trade_line},
    {"layouts/trade.json", "words/refusals", "word_places.trading_page_why_people"},
    {"layouts/trade.json", "words", "word_places.trading_page_4"},
    {"layouts/trade_buttons.json", "extra_buttons/*/label", "word_places.trading_page_button_4"},
    {"layouts/chart.json", "plain/title/words", "word_places.title_star_chart_4"},
    {"layouts/chart.json", "plain/help/words", "word_places.star_chart_how_used"},
    {"layouts/chart.json", "plain", "word_places.star_chart_4"},
    {"layouts/cockpit.json", "dials/*/plate/format", "word_places.plate_dial_cockpit_4"},
    {"layouts/talk.json", "captions/review_label", "word_places.conversation_button_lists_what"},
    {"layouts/cinematic.json", "views/*/label", "word_places.view_fight_from_outside"},
    {"layouts/system_view.json", "hint", "word_places.system_s_page_how"},
    {"layouts/engine_room.json", "board/*/empty_about", "word_places.engine_room_what_says"},
    {"layouts/engine_room.json", "columns/*/tiers/*/one", "word_places.engine_room_name_part"},
    {"layouts/engine_room.json", "columns/*/tiers/*/many", "word_places.engine_room_word_several"},
    {"layouts/engine_room.json", "columns/*/about", "word_places.engine_room_what_says_part"},
    {"layouts/engine_room.json", "zones/*/name", "word_places.engine_room_name_bay"},
    {"layouts/engine_room.json", "keepsakes/slots/*/name",
     "word_places.engine_room_name_something"},
    {"layouts/engine_room.json", "keepsakes/slots/*/about",
     "word_places.engine_room_what_says_something"},
    {"layouts/engine_room.json", "tip/empty", "word_places.engine_room_name_empty"},
    {"layouts/engine_room.json", "tip/empty_about", "word_places.engine_room_what_says"},
    {"layouts/engine_room.json", "tip/also_takes", "word_places.engine_room_what_says_empty"},
    {"layouts/engine_room.json", "tip/takes", "word_places.engine_room_what_says_empty_socket"},
    {"layouts/ending.json", "outcomes/*/paragraphs", "word_places.ending_0_paragraph_4"},
    {"layouts/ending.json", "outcomes/*/prompt", "word_places.ending_0_how_go"},
};

/// The files whose every text is words the player reads, but for these.
bool all_words(std::string_view path) {
    return path == screens || path == fight || names_path("words/*.json", path) ||
           is_own_data_file(path);
}

/// Whether a text of a data file of the pack's own is a name that only files and scripts use and
/// no words: small letters and signs alone, as `effect.door` or `tug_2`.
bool a_name(const std::string& words) {
    return std::ranges::all_of(words, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
               std::string_view("_-.:/#").contains(c);
    });
}

bool a_file_name(const std::vector<std::string>& parts, const std::string& words) {
    return parts.back().ends_with("picture") ||
           (words.find('/') != std::string::npos && words.find(' ') == std::string::npos);
}

/// "fight/port_readout/up" as "fight, port readout, up".
std::string in_words(const std::vector<std::string>& parts) {
    std::string out;
    for (auto part : parts) {
        std::ranges::replace(part, '_', ' ');
        out += (out.empty() ? "" : ", ") + part;
    }
    return out;
}

bool letters(const std::string& words) {
    return std::ranges::any_of(words, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               static_cast<unsigned char>(c) >= 0x80;
    });
}

std::string stem_of(std::string_view path) {
    const auto name = path.substr(path.rfind('/') + 1);
    return std::string(name.substr(0, name.rfind('.')));
}

std::string filled(std::string_view words, std::string_view path,
                   const std::vector<std::string>& stars) {
    std::string out(words);
    const auto put = [&](const std::string& mark, std::string value) {
        std::ranges::replace(value, '_', ' ');
        if (const auto at = out.find(mark); at != std::string::npos)
            out.replace(at, mark.size(), value);
    };
    put("{file}", stem_of(path));
    for (std::size_t i = 0; i < stars.size(); ++i)
        put("{" + std::to_string(i) + "}", stars[i]);
    return out;
}

/// What a person calls the thing at a part of a place: its key, or the name of one in a list.
std::string called(const json& doc, const std::vector<std::string>& parts, std::size_t count) {
    const json* held = &doc;
    for (std::size_t i = 0; i < count && held; ++i) {
        const json* next = nullptr;
        if (held->is_object() && held->contains(parts[i]))
            next = &(*held)[parts[i]];
        else if (held->is_array())
            next = &(*held)[static_cast<std::size_t>(std::stoul(parts[i]))];
        held = next;
    }
    if (held && held->is_object())
        for (const char* const key : {"name", "id"})
            if (const auto name = held->find(key); name != held->end() && name->is_string())
                return name->get<std::string>();
    return parts[count - 1];
}

std::vector<placed_words> talk_words(std::string_view path, const json& doc) {
    std::vector<placed_words> out;
    const auto text = [](const json& of, const char* key) {
        const auto held = of.find(key);
        return held != of.end() && held->is_string() ? held->get<std::string>() : std::string();
    };
    auto speaker = text(doc, "speaker");
    if (!speaker.empty())
        out.push_back({"speaker", speaker, tr("word_places.name_speaker_conversation"),
                       shown_in::unknown, true});
    else
        speaker = stem_of(path);
    std::size_t number = 0;
    for (const auto& node : doc["nodes"]) {
        const auto at = "nodes/" + std::to_string(number++) + "/prose";
        const auto prose = node.is_object() ? node.find("prose") : node.end();
        if (!node.is_object() || prose == node.end())
            continue;
        std::string words;
        if (prose->is_string())
            words = prose->get<std::string>();
        else
            for (const auto& line : *prose)
                if (line.is_string())
                    words += (words.empty() ? "" : " ") + line.get<std::string>();
        std::ranges::replace(words, '\r', ' ');
        std::ranges::replace(words, '\n', ' ');
        const auto name = text(node, "name");
        out.push_back({at, words,
                       tr("word_places.conversation_what_said",
                          {speaker, (name.empty() ? "." : tr("word_places.at", {name}))}),
                       shown_in::talk, true});
    }
    number = 0;
    for (const auto& label : doc["labels"]) {
        const auto at = "labels/" + std::to_string(number++);
        if (label.is_string())
            out.push_back({at, label.get<std::string>(),
                           tr("word_places.conversation_answer_player_gives", {speaker}),
                           shown_in::unknown, true});
    }
    return out;
}

} // namespace

bool is_talk_words(std::string_view path, const json& doc) {
    return names_path("words/*.json", path) && doc.is_object() && doc.contains("labels") &&
           doc["labels"].is_array() && doc.contains("nodes") && doc["nodes"].is_array();
}

bool has_word_places(std::string_view path) {
    return all_words(path) || std::ranges::any_of(all_places, [&](const word_place& one) {
               return names_path(one.file, path);
           });
}

std::vector<placed_words> words_in(std::string_view path, const json& doc, const json* schema) {
    if (is_talk_words(path, doc))
        return talk_words(path, doc);
    std::vector<placed_words> out;
    if (!has_word_places(path))
        return out;
    const auto take = [&](const auto& self, const json& held,
                          std::vector<std::string>& parts) -> void {
        if (held.is_object()) {
            for (const auto& [key, inside] : held.items()) {
                parts.push_back(key);
                self(self, inside, parts);
                parts.pop_back();
            }
        } else if (held.is_array()) {
            for (std::size_t i = 0; i < held.size(); ++i) {
                parts.push_back(std::to_string(i));
                self(self, held[i], parts);
                parts.pop_back();
            }
        } else if (held.is_string() && !parts.empty()) {
            const auto words = held.get<std::string>();
            if (!letters(words))
                return;
            const auto at = place_of_parts(parts, parts.size());
            for (const auto& one : all_places) {
                const auto wanted = place_parts(one.place);
                if (!names_path(one.file, path) || wanted.size() > parts.size() ||
                    !touches(one.place, "", at))
                    continue;
                std::vector<std::string> stars;
                for (std::size_t i = 0; i < wanted.size(); ++i)
                    if (wanted[i] == "*")
                        stars.push_back(i + 1 == parts.size() ? parts[i]
                                                              : called(doc, parts, i + 1));
                if (a_file_name(parts, words))
                    return;
                out.push_back({at, words, filled(tr(one.shows), path, stars), one.in, true});
                return;
            }
            if (!all_words(path) || a_file_name(parts, words))
                return;
            placed_words made{at, words, {}, shown_in::unknown, false};
            const json* const told_by = schema ? schema : data_schema(path);
            const auto field = told_by ? data_field_at(told_by, doc, at) : std::nullopt;
            // (One of the few values a schema allows is no words either.)
            if (is_own_data_file(path) && (a_name(words) || (field && !field->one_of.empty())))
                return;
            made.shows = field && !field->meaning.empty()
                             ? field->meaning
                             : tr("word_places.under_studio_does_not_know",
                                  {std::string(path), in_words(parts)});
            out.push_back(std::move(made));
        }
    };
    std::vector<std::string> parts;
    take(take, doc, parts);
    return out;
}

bool only_words_differ(std::string_view path, std::string_view before, std::string_view after) {
    if (!has_word_places(path))
        return false;
    const auto was = parse_json(before);
    if (!was || is_talk_words(path, *was))
        return false;
    std::set<std::string> known;
    for (const auto& one : words_in(path, *was))
        known.insert(one.at);
    return std::ranges::all_of(differences(before, after), [&](const difference& one) {
        return one.words && known.contains(one.at);
    });
}

} // namespace starspeed::studio
