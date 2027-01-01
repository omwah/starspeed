#include "studio/core/sounds.h"

#include "audio/cue_map.h"
#include "audio/midi_render.h"
#include "audio/mt32_music.h"
#include "formats/modern/audio_read.h"
#include "formats/modern/midi_read.h"
#include "games/common/audio/cue_names.h"
#include "games/wide/pack/withheld_screens.h"
#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/resources.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <set>
#include <variant>

namespace starspeed::studio {

namespace names = games::cues;
using json = nlohmann::ordered_json;

const std::vector<program_sound>& program_sounds() {
    static const std::vector<program_sound> all{
        {names::confirm, "", tr("sounds.choice_made_menu_talk_on")},
        {names::refused, "", tr("sounds.choice_cannot_taken_answer_closed")},
        {names::menu_departure, "main_menu", tr("sounds.game_started_from_first_menu")},
        {names::title, "ship_view", tr("sounds.while_ship_viewer_open"), true, -1, true},
        {names::mine, "chart", tr("sounds.deposit_mined_on_star_chart")},
        {names::engine_room, "engine_room", tr("sounds.engine_room_opened_from_cockpit")},

        {names::ship_engines_start, "cockpit", tr("sounds.engines_players_ship_start_from")},
        {names::craft_engines_start, "cockpit", tr("sounds.engines_craft_player_flies_start")},
        {names::ship_hum, "cockpit", tr("sounds.view_goes_ship_turret_while")},
        {names::craft_hum, "cockpit", tr("sounds.view_goes_craft_while_engines")},
        {names::bay_doors, "doors", tr("sounds.ship_about_leave_bay"), true},
        {names::bay_doors_open, "doors", tr("sounds.bays_doors_open_ship_leaves"), true},
        {names::bay_arrival, "arrival", tr("sounds.ship_flies_homes_dock_programs"), true},
        {names::bay_doors_open, "arrival", tr("sounds.bays_doors_slide_apart_programs"), true},

        {names::drive_run, "cockpit", tr("sounds.ship_goes_into_spindrive_spin"), true, -1, true},
        {names::drive_loop, "cockpit", tr("sounds.place_spin_up_where_game"), true, -1, true},
        {names::klaxon, "cockpit", tr("sounds.again_again_while_fleet_near"), true},
        {names::drive_spin_down, "cockpit", tr("sounds.spindrive_ends"), true},
        {names::drive_slowing, "cockpit", tr("sounds.ship_comes_out_spindrive_escape")},
        {names::system_damaged, "cockpit", tr("sounds.ship_struck_while_spindrive")},
        {names::pass_by, "cockpit", tr("sounds.fleet_met_does_not_attack")},

        {"effect.cockpit.main_gun", "cockpit", tr("sounds.main_gun_fires"), false, 6},
        {names::gun_ready, "cockpit", tr("sounds.main_gun_ready_fire_again")},
        {"effect.fight.blaster", "cockpit", tr("sounds.bolt_leaves_another_ship_craft"), false, 3},
        {names::launch, "cockpit", tr("sounds.craft_probe_escape_pod_leaves"), false, 5},
        {names::hit, "cockpit", tr("sounds.players_ship_struck_craft_player")},
        {"effect.fight.struck", "cockpit", tr("sounds.shot_beam_strikes_ship_craft"), false, 4},
        {"effect.fight.glance", "cockpit", tr("sounds.bolt_glances_off_hull_spark"), false, 12},
        {"effect.cockpit.explosion", "cockpit", tr("sounds.ship_craft_blows_up"), false, 9},
        {names::pod_rush, "cockpit", tr("sounds.escape_pod_rushes_away_from")},
        {"effect.fight.over", "cockpit", tr("sounds.fight_ends"), false, 24},

        {names::call_placed, "call", tr("sounds.player_calls_somebody_from_cockpit"), true},
        {names::call_ringing, "call", tr("sounds.again_again_while_somebody_calls"), true},
        {names::call_answered, "call", tr("sounds.call_takes_whole_screen"), true},
        {names::call_live, "call", tr("sounds.now_then_while_call_goes"), true},
        {names::call_waiting, "call", tr("sounds.caller_waits_answer"), true},
        {names::call_urgent, "call", tr("sounds.caller_about_end_call"), true},
        {names::call_hung_up, "call", tr("sounds.call_hung_up"), true},
        {names::call_ended, "call", tr("sounds.call_comes_end_itself"), true},

        {names::ending_start, "ending", tr("sounds.ending_begins")},
        {names::ending_scene[0], "ending", tr("sounds.scene_ending_first_four_moments")},
        {names::ending_scene[1], "ending", tr("sounds.scene_ending_second_four_moments")},
        {names::ending_scene[2], "ending", tr("sounds.scene_ending_third_four_moments")},
        {names::ending_scene[3], "ending", tr("sounds.scene_ending_last_four_moments")},
        {names::ending_page, "ending", tr("sounds.page_words_ending_comes_up")},
        {names::ending_outcome[0], "ending", tr("sounds.end_ending_first_outcome"), false, -1,
         false, true},
        {names::ending_outcome[1], "ending", tr("sounds.end_ending_second_outcome"), false, -1,
         false, true},
        {names::ending_outcome[2], "ending", tr("sounds.end_ending_third_outcome"), false, -1,
         false, true},

        {names::silence, "", tr("sounds.tune_end"), true},
        {names::stop, "", tr("sounds.everything_silent"), true},
        {names::engines_quiet, "cockpit", tr("sounds.engines_stop"), true},
        {names::passage_gone_by, "cockpit", tr("sounds.fleet_met_left_behind"), true},
    };
    return all;
}

const std::vector<std::string_view>& sounds_of_the_originals() {
    static const std::vector<std::string_view> all{names::opening_next, names::bay_turn};
    return all;
}

std::string_view pack_sound::state() const {
    if (!there)
        return "missing";
    if (!troubles.empty())
        return "broken";
    return asked() || kind == "control" ? "plays" : "unasked";
}

std::string kind_of_sound(std::string_view name) {
    const auto dot = name.find('.');
    if (dot == std::string_view::npos || name.back() == '.' ||
        name.find("..") != std::string_view::npos || !std::ranges::all_of(name, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
        }))
        return {};
    const auto first = name.substr(0, dot);
    for (const std::string_view kind : {"music", "effect", "ambience", "control"})
        if (first == kind)
            return std::string(kind);
    return {};
}

namespace {

bool ends_in(std::string_view path, std::initializer_list<std::string_view> endings) {
    const auto small = in_small_letters(path);
    return std::ranges::any_of(endings, [&](auto one) { return small.ends_with(one); });
}

} // namespace

bool is_recording(std::string_view path) {
    return ends_in(path, {".wav", ".ogg", ".flac", ".mp3"});
}

bool is_midi(std::string_view path) {
    return ends_in(path, {".mid", ".midi"});
}

core::result<sound_file> read_sound_file(const project& pack, const std::string& path) {
    const auto refuse = [](std::string why) {
        return core::fail(core::errc::invalid, std::move(why));
    };
    const auto files = pack.files();
    if (std::ranges::find(files, path) == files.end())
        return core::fail(core::errc::not_found, tr("sounds.there_no_file_pack_put", {path}));
    std::ifstream in(pack.dir() / std::filesystem::path(std::u8string(path.begin(), path.end())),
                     std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
    if (!in.is_open())
        return refuse(tr("sounds.studio_cannot_open_check_you", {path}));
    constexpr std::string_view pointer = "version https://git-lfs";
    if (bytes.size() > pointer.size() && std::equal(pointer.begin(), pointer.end(), bytes.begin()))
        return refuse(tr("sounds.has_not_been_fetched_yet", {path}));
    if (bytes.size() > audio::cue_player::largest_file)
        return refuse(tr("sounds.too_large_game_plays_files", {path}));
    if (is_midi(path)) {
        const auto read = formats::decode_midi(bytes);
        if (!read)
            return refuse(tr("sounds.game_cannot_play", {path, read.error().message}));
        const auto song = audio::mt32_song::make(*read);
        if (!song)
            return refuse(tr("sounds.game_cannot_play", {path, song.error().message}));
        return sound_file{static_cast<double>(song->length()) / 1e9};
    }
    const auto clip = formats::decode_audio(bytes);
    if (!clip)
        return refuse(tr("sounds.game_cannot_play_plays_wav", {path, clip.error().message}));
    if (clip->channels > 2)
        return refuse(
            tr("sounds.has_channels_game_plays_one", {path, std::to_string(clip->channels)}));
    if (clip->frames() == 0 || clip->rate <= 0)
        return refuse(tr("sounds.has_no_sound", {path}));
    return sound_file{static_cast<double>(clip->frames()) / clip->rate, clip->channels, clip->rate};
}

std::map<std::string, pack_sound> sounds_of(studio_session& on, const held_game& game) {
    std::map<std::string, pack_sound> out;
    const auto& cues = game.data().cues;
    const auto entry = [&](const std::string& name) -> pack_sound& {
        auto& one = out[name];
        one.name = name;
        if (one.kind.empty())
            one.kind = kind_of_sound(name);
        return one;
    };
    // What cues.json has.
    const auto listed = on.pack.files();
    const std::set<std::string> files(listed.begin(), listed.end());
    constexpr std::string_view kinds[] = {"music", "effect", "control", "ambience"};
    for (const auto& name : cues.names()) {
        auto& one = entry(name);
        const auto& cue = *cues.find(name);
        one.there = true;
        one.kind = kinds[static_cast<std::size_t>(cue.kind)];
        for (const auto& source : cue.sources) {
            const auto* const file = std::visit(
                [](const auto& s) -> const std::string* {
                    if constexpr (std::is_same_v<std::decay_t<decltype(s)>, audio::driver_source>)
                        return nullptr;
                    else
                        return &s.file;
                },
                source);
            if (file && !files.contains(*file))
                one.troubles.push_back(tr("sounds.there_no_file_pack", {*file}));
        }
    }
    for (int number = 0; number < 256; ++number)
        if (const auto* const cue = cues.by_number(number))
            entry(cue->name).numbers.push_back(number);

    // What the program asks for, on the screens this game has.
    const auto& content = *game.content;
    const bool own_arrival = std::ranges::any_of(listed, [&](const std::string& path) {
        if (!path.ends_with(".lua") || !is_read(path))
            return false;
        const auto text = on.pack.read(path);
        return text && *text && (*text)->find("starspeed.arrival") != std::string::npos;
    });
    const auto has = [&](std::string_view screen) {
        if (screen.empty())
            return true;
        const bool cockpit = games::pack::content_makes(content, "cockpit");
        if (screen == "doors")
            return cockpit && !content.screens().refit.doors_picture.empty();
        if (screen == "call")
            return cockpit && content.translator().layout &&
                   content.translator().layout->call.has_value();
        if (screen == "arrival")
            return own_arrival;
        if (screen == "engine_room" && !cockpit)
            return false;
        return games::pack::content_makes(content, screen);
    };
    const auto by_number = [&](int number, const std::string& name, const std::string& when) {
        const auto* const cue = cues.by_number(number);
        auto& one = entry(cue ? cue->name : name);
        one.heard.push_back(when);
        if (!cue && std::ranges::find(one.numbers_wanted, number) == one.numbers_wanted.end())
            one.numbers_wanted.push_back(number);
    };
    for (const auto& asked : program_sounds()) {
        if (!has(asked.screen))
            continue;
        const std::string name(asked.name), when(asked.when);
        if (asked.number >= 0) {
            by_number(asked.number, name, when);
            continue;
        }
        if (name.starts_with("control.") && !cues.find(name))
            continue; // (nothing is heard of it, so nothing is missing)
        const bool known = out.contains(name) && out[name].asked();
        auto& one = entry(name);
        one.optional = asked.optional && (!known || one.optional);
        one.heard.push_back(when);
        one.loops = one.loops || asked.loops;
        one.waits = one.waits || asked.waits;
    }
    if (has("cockpit")) {
        const auto& world = game.data().fight_world;
        for (const auto& [number, name, when] :
             {std::tuple{world.bump_sound, "effect.fight.bump", tr("sounds.two_hulls_bump")},
              std::tuple{world.heavy_sound, "effect.fight.bump_heavy",
                         tr("sounds.two_hulls_bump_hard")},
              std::tuple{world.scrape_sound, "effect.fight.scrape",
                         tr("sounds.one_hull_scrapes_along_another")}})
            if (number >= 0)
                by_number(number, name, when);
    }

    // The cockpit's own tunes, one for each stage the game's rules tell of.
    if (has("cockpit"))
        for (const auto& name : cues.names())
            for (const auto& [prefix, when] :
                 {std::pair{names::flight_prefix, tr("sounds.cockpit_while_no_fight_on")},
                  std::pair{names::fight_prefix, tr("sounds.cockpit_while_fight_on")}})
                if (name.size() > prefix.size() && name.starts_with(prefix)) {
                    auto& one = entry(name);
                    one.heard.push_back(tr("sounds.stage_game_called",
                                           {std::string(when), name.substr(prefix.size())}));
                    one.loops = true;
                }

    // The peoples' talks, each with its tune.
    std::set<int> talking;
    std::set<std::string> named; // (those a conversation of no species belongs to)
    if (const auto text = on.pack.read("dialog/conversations.json"); text && *text)
        if (const auto list = parse_json(**text); list && list->is_array())
            for (const auto& talk : *list) {
                if (!talk.is_object())
                    continue;
                if (talk.contains("species")) {
                    if (talk["species"].is_number_integer())
                        talking.insert(talk["species"].get<int>());
                } else if (talk.contains("name") && talk["name"].is_string()) {
                    named.insert(talk["name"].get<std::string>());
                }
            }
    for (const auto& whose : named) {
        const auto name = std::string(names::talk_prefix) + whose;
        if (const auto* const own = cues.find(name); own && own->effect > 0) {
            auto& one = entry(name);
            one.heard.push_back(tr("sounds.while_talk_open", {whose}));
            one.loops = true;
        }
    }
    for (const auto& species : game.data().species_list) {
        if (!talking.contains(species.number) || !has("talk"))
            continue;
        const auto name = std::string(names::talk_prefix) + species.name;
        const auto when = tr("sounds.while_talk_open", {people_words(game, species.number)});
        const auto& tune = species.presentation.talk_tune;
        const auto* const own = cues.find(name);
        if (tune) {
            by_number(*tune, name, when);
        } else if (own && own->effect > 0) {
            entry(name).heard.push_back(when);
        } else if (!kind_of_sound(name).empty()) {
            auto& one = entry(name);
            one.heard.push_back(when);
            one.people = species.number;
        }
        if (auto& one = out[name]; one.name == name)
            one.loops = true;
        else
            out.erase(name);
    }

    // What the pack's own files name, and the sounds of its places.
    const auto resources = resources_of(on);
    for (auto& [name, users] : sounds_named(on.pack, resources)) {
        if (kind_of_sound(name) == "control" && !cues.find(name))
            continue;
        entry(name).named = std::move(users);
        out[name].optional = false;
    }
    if (const auto text = on.pack.read(std::string(cues_file)); text && *text)
        if (const auto doc = parse_json(**text); doc && doc->contains("places")) {
            std::map<std::string, std::vector<std::string>> places;
            for (const auto& [place, bed] : (*doc)["places"].items())
                if (bed.is_string())
                    places[bed.get<std::string>()].push_back(place);
            for (const auto& [bed, where] : places)
                entry(bed).heard.push_back(
                    tr("sounds.background_these_screens", {studio::listed(where)}));
        }

    for (auto& [name, one] : out) {
        if (one.there && !one.numbers_wanted.empty()) {
            std::vector<std::string> numbers;
            for (const int n : one.numbers_wanted)
                numbers.push_back(std::to_string(n));
            one.troubles.push_back(
                tr("sounds.game_asks_number_which_cues", {studio::listed(numbers)}));
        }
        if (one.there && one.people != 0)
            one.troubles.push_back(
                tr("sounds.talk_does_not_play_because", {people_words(game, one.people)}));
        // (Which number a script or another file sends is not known.)
        if (one.there && !one.asked())
            for (const int n : one.numbers)
                one.heard.push_back(tr("sounds.where_script_asks_number", {std::to_string(n)}));
    }
    return out;
}

} // namespace starspeed::studio
