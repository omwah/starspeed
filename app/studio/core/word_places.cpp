#include "studio/core/word_places.h"

#include "studio/core/data_fields.h"
#include "studio/core/json_edit.h"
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
constexpr word_place all_places[] = {
    // The screens round the flight.
    {screens, "menus/cockpit/0", "The title of the cockpit's menu."},
    {screens, "menus/cockpit", "A choice of the cockpit's menu."},
    {screens, "menus/pages", "A page of words shown in the cockpit."},
    {screens, "file_dialog/0", "Before the name typed, where a game is saved or loaded."},
    {screens, "file_dialog/2", "Said where no saved game has the name typed."},
    {screens, "file_dialog/3", "Said where the game cannot be saved because of a fight."},
    {screens, "file_dialog/4", "The title of the page that saves a game."},
    {screens, "file_dialog/6", "The title of the page that loads a game."},
    {screens, "file_dialog/8", "Said where the file chosen is no saved game."},
    {screens, "file_dialog/10", "Said where a game could not be saved."},
    {screens, "file_dialog", "The page that saves and loads games."},
    {screens, "status/congratulation", "The page for a cluster that is ready for its colony."},
    {screens, "status", "The status page."},
    {screens, "chart/mine_refusals", "The star chart, where mining is refused."},
    {screens, "chart/labels/0", "The star chart, before the fuel a journey needs."},
    {screens, "chart/labels/1", "The star chart, before the fuel aboard."},
    {screens, "chart/labels/2", "The star chart, for a system nothing is known of."},
    {screens, "chart/labels/3", "The star chart, while it gathers what is known."},
    {screens, "chart/labels/4", "The star chart, before the distance to a system."},
    {screens, "chart", "The star chart's page about a system."},
    {screens, "journey/lines/8", "Said on a journey, where the fuel runs out.", in::message_bar},
    {screens, "journey/lines/10", "Said where a journey is asked for and the navigator is broken.",
     in::message_bar},
    {screens, "journey/lines/11",
     "Said where a journey is asked for, the navigator is broken and there is no spare.",
     in::message_bar},
    {screens, "journey/lines/12", "Said where a journey is asked for to the system the ship is in.",
     in::message_bar},
    {screens, "journey/lines/13", "Said where there is not enough fuel for the journey asked for.",
     in::message_bar},
    {screens, "journey", "Said in the cockpit on a journey.", in::message_bar},
    {screens, "refit/done", "Said in the cockpit when the refit ends.", in::message_bar},
    {screens, "system_page/owner", "A system's page, before the name of the people that hold it."},
    {screens, "system_page/status", "A system's page, before the kind of place it is."},
    {screens, "system_page/position", "A system's page, before its position."},
    {screens, "system_page/deposits", "A system's page, over the list of its deposits.",
     in::system_line},
    {screens, "system_page/nothing", "A system's page, where it has no deposits."},
    {screens, "system_page/nobody", "A system's page, where nobody holds the system."},
    {screens, "system_page/player",
     "A system's page, the name of the player's own people where they hold it."},
    {screens, "system_page/unheld",
     "A system's page, where nobody holds the system: the whole line of its holder."},
    {screens, "system_page/kinds/0", "A system's page: the kind of place that is a home."},
    {screens, "system_page/kinds/1", "A system's page: the kind of place that is a colony."},
    {screens, "system_page/kinds/2", "A system's page: the kind of place where nobody lives."},
    {screens, "system_page/deposit_kinds", "A system's page: the name of a kind of deposit."},
    {screens, "system_page/mined_mark", "A system's page, after a deposit that has been mined."},
    {screens, "system_page/menu/0", "The menu of a system's page: talk, before the people's name.",
     in::people_menu},
    {screens, "system_page/menu/1", "The menu of a system's page: trade, before the people's name.",
     in::people_menu},
    {screens, "system_page/menu/2", "The menu of a system's page: mine a deposit.",
     in::system_menu},
    {screens, "system_page/menu/3", "The menu of a system's page: fly.", in::system_menu},
    {screens, "system_page/menu/4", "The menu of a system's page: look at the ship.",
     in::system_menu},
    {screens, "system_page/menu/5", "The menu of a system's page: leave the page.",
     in::system_menu},
    {screens, "system_page/messages/0", "A system's page, when a deposit has been mined.",
     in::system_line},
    {screens, "system_page/messages/1", "A system's page, where there is no pod to mine with.",
     in::system_line},
    {screens, "system_page/messages/2", "A system's page, where nothing is left to mine.",
     in::system_line},
    {screens, "system_page/messages/3", "A system's page, where nothing can be mined.",
     in::system_line},
    {screens, "system_page/unvisited/0",
     "A system's page, in place of its facts until the ship has been there.", in::system_line},
    {screens, "system_page/unvisited/1",
     "The menu of a system's page, for the people there until the ship has been there."},
    {screens, "system_page/unscanned/0", "A system's page, for deposits that no probe has read."},
    {screens, "system_page/unscanned/1", "A system's page, where the people refuse a probe."},
    {screens, "system_page/descriptions/*", "What the page of the system {0} says of it.",
     in::description},
    {screens, "trade_page/title",
     "The default trading page. Before the name of the people traded with, over a room."},
    {screens, "trade_page/goods", "The default trading page. The heading of the goods."},
    {screens, "trade_page/aboard",
     "The default trading page. The heading of how many the ship has."},
    {screens, "trade_page/aboard_short", "The default trading page. The same, on a small page."},
    {screens, "trade_page/pays", "The default trading page. The heading of what they pay."},
    {screens, "trade_page/asks", "The default trading page. The heading of what they ask."},
    {screens, "trade_page/trade", "The default trading page. The heading of what is on the table."},
    {screens, "trade_page/give", "The default trading page. Before how many of a good are given."},
    {screens, "trade_page/take", "The default trading page. Before how many of a good are taken."},
    {screens, "trade_page/you_have",
     "The default trading page. Over the list of what the ship has."},
    {screens, "trade_page/they_have", "The default trading page. Over the list of what they have."},
    {screens, "trade_page/table", "The default trading page. Over the table."},
    {screens, "trade_page/you_give", "The default trading page. What is given, before its worth."},
    {screens, "trade_page/you_take", "The default trading page. What is taken, before its worth."},
    {screens, "trade_page/nothing",
     "The default trading page. In a list, or a half of the table, with nothing in it."},
    {screens, "trade_page/fuel", "The default trading page. Before the fuel aboard."},
    {screens, "trade_page/choose", "The default trading page. Said while nothing is on the table."},
    {screens, "trade_page/fair", "The default trading page. Said when they would take the deal."},
    {screens, "trade_page/offer_more",
     "The default trading page. Said when too little is given, before the number that is missing."},
    {screens, "trade_page/offer_more_end", "The default trading page. The same, after the number."},
    {screens, "trade_page/take_something",
     "The default trading page. Said when nothing is taken for what is given."},
    {screens, "trade_page/want_more",
     "The default trading page. Said when they refuse the deal by a rule of their own."},
    {screens, "trade_page/take_back", "The default trading page. Said of a good on the table."},
    {screens, "trade_page/done", "The default trading page. Said when the deal is done."},
    {screens, "trade_page/done_filled",
     "The default trading page. The same, when the tank was filled."},
    {screens, "trade_page/not_bought", "The default trading page. Said of a good they do not buy."},
    {screens, "trade_page/not_sold", "The default trading page. Said of a good they do not sell."},
    {screens, "trade_page/none_left",
     "The default trading page. Said when the ship has no more of a good."},
    {screens, "trade_page/table_full",
     "The default trading page. Said when the table has no place left."},
    {screens, "trade_page/tank_full",
     "The default trading page. Said when the tank takes no more fuel."},
    {screens, "trade_page/no_page",
     "The default trading page. Said when the page of a button of the pack's cannot be opened."},
    {screens, "trade_page/deal", "The default trading page. The button that makes the deal."},
    {screens, "trade_page/clear", "The default trading page. The button that clears the table."},
    {screens, "trade_page/leave", "The default trading page. The button that leaves the page."},
    {screens, "species_names/*", "The name of a people, wherever the game says it."},
    {screens, "ending", "The pages that end the game."},
    {screens, "rules", "Said by this game's own rules, in the cockpit or on the chart."},
    // The fights.
    {fight, "from_the_hail/lines/0", "Said in the cockpit as a fleet that may attack comes near.",
     in::message_bar},
    {fight, "from_the_hail/lines/1", "Said in the cockpit when a fleet begins to fight.",
     in::message_bar},
    {fight, "from_the_hail/lines/2",
     "Said in the cockpit when a people refuses a fight because of a treaty.", in::message_bar},
    {fight, "from_the_hail/lines/3",
     "Said in the cockpit when a people that never fights refuses a fight.", in::message_bar},
    {fight, "from_the_hail", "Said in the cockpit when a people refuses a fight again.",
     in::message_bar},
    {fight, "from_the_warning/lines/0",
     "Said in the cockpit as a fleet that may attack comes near.", in::message_bar},
    {fight, "from_the_warning", "Said in the cockpit as a fleet comes near.", in::message_bar},
    {fight, "demand/refused", "Said in the cockpit when the player refuses what a fleet demands.",
     in::message_bar},
    {fight, "demand/first_half", "Said in the cockpit when a fleet demands goods, before them.",
     in::message_bar},
    {fight, "demand/second_half", "Said in the cockpit when a fleet demands goods, after them.",
     in::message_bar},
    {fight, "demand/met", "Said in the cockpit when the player gives what a fleet demands.",
     in::message_bar},
    {fight, "surrender", "Said in the cockpit when the player gives up.", in::message_bar},
    {fight, "fleet_gone", "Said in the cockpit when a fleet has gone.", in::message_bar},
    {fight, "fleet_destroyed", "Said in the cockpit when a fleet has been destroyed.",
     in::message_bar},
    {fight, "pod_needs_home", "Said in the cockpit when the escape pod has no home base to go to.",
     in::message_bar},
    {fight, "detail_level", "Said in a fight when the level of detail is changed.",
     in::message_bar},
    {fight, "frame_rate", "Said in a fight when the pictures a second are shown.", in::message_bar},
    {fight, "probe_launched", "Said in the cockpit when a probe is launched.", in::message_bar},
    {fight, "probe_no_reply", "Said in the cockpit when a probe finds no one to answer it.",
     in::message_bar},
    {fight, "hail_no_reply", "Said in the cockpit when a fleet does not answer a hail.",
     in::message_bar},
    {fight, "probe_none", "Said in the cockpit when there is no probe to launch.", in::message_bar},
    {fight, "fleet_near", "Said on the star chart when a fleet keeps the ship from leaving.",
     in::message_bar},
    {fight, "hold_on", "Said in a fight when the attitude hold is put on.", in::message_bar},
    {fight, "hold_off", "Said in a fight when the attitude hold is put off.", in::message_bar},
    {fight, "assist_on", "Said in a fight when the flight assist is put on.", in::message_bar},
    {fight, "assist_off", "Said in a fight when the flight assist is put off.", in::message_bar},
    {fight, "leash", "Said in a fight when a craft that strays too far is turned back.",
     in::message_bar},
    {fight, "recall_on", "Said in a fight when a craft is called back to the ship.",
     in::message_bar},
    {fight, "recall_off", "Said in a fight when the call to a craft is taken back.",
     in::message_bar},
    {fight, "recall_failed", "Said in a fight when a craft called back does not reach its bay.",
     in::message_bar},
    {fight, "gunner", "Said the first time in a fight that the turret fires by itself.",
     in::message_bar},
    {fight, "wingman", "Said the first time in a fight that a fighter craft fights by itself.",
     in::message_bar},
    {fight, "wingman_tug",
     "Said the first time in a fight that the ship fights by itself while the player flies a "
     "fighter craft.",
     in::message_bar},
    {fight, "docked", "Said in the cockpit when the ship docks.", in::message_bar},
    {fight, "undock_first",
     "Said in the cockpit when the drive is asked for while the ship is "
     "docked.",
     in::message_bar},
    {fight, "undock_hint", "Said in the cockpit after the line of docking: how to undock."},
    {fight, "board_hint", "Said in the cockpit after that: how to go aboard."},
    {fight, "hull_hit", "Said the first time in a fight that a hit wears the hull.",
     in::message_bar},
    {fight, "hull_low", "Said in a fight when little of the hull is left.", in::message_bar},
    {fight, "hull_breached", "Said when the ship breaks up.", in::message_bar},
    {fight, "destroyed_title", "The title of the page after the ship is destroyed."},
    {fight, "destroyed_load", "The page after the ship is destroyed: load a game."},
    {fight, "destroyed_menu", "The page after the ship is destroyed: go to the main menu."},
    {fight, "destroyed_quit", "The page after the ship is destroyed: end the program."},
    {fight, "window_views", "Said in the cockpit when the view goes to another window.",
     in::message_bar},
    {fight, "view_fore", "The word in the corner of the view ahead."},
    {fight, "view_starboard", "The word in the corner of the view to the right."},
    {fight, "view_aft", "The word in the corner of the view behind."},
    {fight, "view_port", "The word in the corner of the view to the left."},
    {fight, "view_turret", "The word in the corner of the view from the turret."},
    {fight, "hoist/name", "Beside the cockpit's hoist while the pointer is on it."},
    {fight, "hoist", "Said in the cockpit when the pilot may not leave by the hoist.",
     in::message_bar},
    {fight, "hails/*/closing", "Said in the cockpit as a fleet of the {0} bears down on the ship.",
     in::message_bar},
    {fight, "hails/*/passing", "Said in the cockpit as a fleet of the {0} goes by.",
     in::message_bar},
    {fight, "hails/*/approach", "Said in the cockpit when the ship goes near a fleet of the {0}.",
     in::message_bar},
    {fight, "hails/*/warning",
     "Said in the cockpit while a fleet of the {0} is near and the ship stays in the drive.",
     in::message_bar},
    {fight, "port_readout", "The readout that guides the ship into a dock."},
    {"content/world_names.json", "emptied/name", "The name of a system that has been emptied."},
    {"content/viewer.json", "ships/*/*/name", "The ship viewer: the name of a ship."},
    {"content/viewer.json", "ships/*/*/about", "The ship viewer: what it says of a ship."},
    {"content/cockpit.json", "system_names/*", "The cockpit: the name of a part of the ship."},
    {"content/cockpit.json", "scenery/second/places/*/dock/docked",
     "Said in the cockpit when the ship docks at the station \"{0}\".", in::message_bar},
    {"content/stations.json", "*/dock/docked",
     "Said in the cockpit when the ship docks at the station \"{0}\".", in::message_bar},
    // Names, and what else the rules say.
    {"clusters/*.json", "systems/*/name", "The name of a star system, wherever the game says it."},
    {"rules/items.json", "items/*/name", "The name of an item, wherever the game says it."},
    {"rules/ports.json", "ports/*/docked",
     "Said in the cockpit when the ship docks at the station \"{0}\".", in::message_bar},
    {"rules/saving.json", "refusal", "Said where the game may not be saved."},
    {"encounters/*.json", "notice", "Said in the cockpit when the encounter {file} begins.",
     in::message_bar},
    // The menus and what is before them.
    {"menus.json", "pages/*/choices/*/label", "A line of the menu page {0}.", in::menu_line},
    {"menus.json", "pages/*/choices/*/locked_says",
     "A line of the menu page {0}, while it cannot be chosen yet.", in::menu_line},
    {"menus.json", "pages/*/words/*/text", "Words on the menu page {0}.", in::menu_words},
    {"sequences/*.json", "steps/*/text", "Shown in the opening or closing pages {file}."},
    {"pilot.json", "words", "The page on which the player chooses a pilot."},
    {"pilot.json", "names", "A name the page of the pilot offers."},
    {"pilot.json", "suits/*/name", "The page of the pilot: the name of a suit."},
    {"pilot.json", "suits/*/schemes/*/name",
     "The page of the pilot: the name of a suit's colours."},
    // The rooms.
    {"rooms/*.json", "objects/*/name", "The room {file}: the name of a thing in it."},
    {"rooms/*.json", "actors/*/name", "The room {file}: the name of someone in it."},
    // The pages' own words.
    {"layouts/trade.json", "words/title", "The trading page, before the people's name."},
    {"layouts/trade.json", "words/buttons", "The trading page: a button."},
    {"layouts/trade.json", "words/items", "The trading page: the name of an item.", in::trade_line},
    {"layouts/trade.json", "words/about", "The trading page: the line about an item.",
     in::trade_line},
    {"layouts/trade.json", "words/refusals",
     "The trading page: why the people there do not take an offer."},
    {"layouts/trade.json", "words", "The trading page."},
    {"layouts/trade_buttons.json", "extra_buttons/*/label", "The trading page: a button."},
    {"layouts/chart.json", "plain/title/words", "The title of the star chart."},
    {"layouts/chart.json", "plain/help/words", "The star chart: how it is used."},
    {"layouts/chart.json", "plain", "The star chart."},
    {"layouts/cockpit.json", "dials/*/plate/format", "The plate of a dial of the cockpit."},
    {"layouts/talk.json", "captions/review_label",
     "A conversation: the button that lists what has been said."},
    {"layouts/cinematic.json", "views/*/label", "The view of a fight from outside: its name."},
    {"layouts/system_view.json", "hint", "A system's page: how it is used."},
    {"layouts/engine_room.json", "board/*/empty_about",
     "The engine room: what it says of an empty socket."},
    {"layouts/engine_room.json", "columns/*/tiers/*/one", "The engine room: the name of a part."},
    {"layouts/engine_room.json", "columns/*/tiers/*/many",
     "The engine room: the word for several of a part."},
    {"layouts/engine_room.json", "columns/*/about", "The engine room: what it says of a part."},
    {"layouts/engine_room.json", "zones/*/name", "The engine room: the name of a bay."},
    {"layouts/engine_room.json", "keepsakes/slots/*/name",
     "The engine room: the name of something kept there."},
    {"layouts/engine_room.json", "keepsakes/slots/*/about",
     "The engine room: what it says of something kept there."},
    {"layouts/engine_room.json", "tip/empty", "The engine room: the name of an empty socket."},
    {"layouts/engine_room.json", "tip/empty_about",
     "The engine room: what it says of an empty socket."},
    {"layouts/engine_room.json", "tip/also_takes",
     "The engine room: what it says of an empty socket that takes more than one part ({} is their "
     "names)."},
    {"layouts/engine_room.json", "tip/takes",
     "The engine room: what it says of an empty socket whose parts are all without pictures ({} is "
     "their names)."},
    {"layouts/ending.json", "outcomes/*/paragraphs", "The ending {0}: a paragraph."},
    {"layouts/ending.json", "outcomes/*/prompt", "The ending {0}: how to go on."},
};

/// The files whose every text is words the player reads, but for these.
bool all_words(std::string_view path) {
    return path == screens || path == fight || names_path("words/*.json", path);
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
        out.push_back({"speaker", speaker, "The name of the speaker of a conversation.",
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
                       "The conversation with " + speaker + ": what is said" +
                           (name.empty() ? "." : " at " + name + "."),
                       shown_in::talk, true});
    }
    number = 0;
    for (const auto& label : doc["labels"]) {
        const auto at = "labels/" + std::to_string(number++);
        if (label.is_string())
            out.push_back({at, label.get<std::string>(),
                           "The conversation with " + speaker + ": an answer the player gives.",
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

std::vector<placed_words> words_in(std::string_view path, const json& doc) {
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
                out.push_back({at, words, filled(one.shows, path, stars), one.in, true});
                return;
            }
            if (!all_words(path) || a_file_name(parts, words))
                return;
            placed_words made{at, words, {}, shown_in::unknown, false};
            const auto field = data_schema(path) ? data_field_at(path, doc, at) : std::nullopt;
            made.shows = field && !field->meaning.empty()
                             ? field->meaning
                             : "In " + std::string(path) + ", under " + in_words(parts) +
                                   ". The studio does not know where the game shows it.";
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
