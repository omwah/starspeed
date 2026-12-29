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
        {names::confirm, "", "As a choice is made in a menu, in a talk or on a page."},
        {names::refused, "",
         "As a choice cannot be taken: an answer that is closed, a part a socket does not take, a "
         "deal that is refused."},
        {names::menu_departure, "main_menu", "As a game is started from the first menu."},
        {names::title, "ship_view", "While the ship viewer is open.", true, -1, true},
        {names::mine, "chart", "As a deposit is mined on the star chart."},
        {names::engine_room, "engine_room", "As the engine room is opened from the cockpit."},

        {names::ship_engines_start, "cockpit",
         "As the engines of the player's ship start from a standstill."},
        {names::craft_engines_start, "cockpit",
         "As the engines of the craft the player flies start from a standstill."},
        {names::ship_hum, "cockpit",
         "As the view goes to the ship or its turret while the engines run."},
        {names::craft_hum, "cockpit", "As the view goes to a craft while its engines run."},
        {names::bay_doors, "doors", "As the ship is about to leave its bay.", true},
        {names::bay_doors_open, "doors", "As the bay's doors open and the ship leaves.", true},
        {names::bay_arrival, "arrival",
         "As the ship flies in to its home's dock, in the program's own scene of the arrival.",
         true},
        {names::bay_doors_open, "arrival",
         "As the bay's doors slide apart, in the program's own scene of the arrival.", true},

        {names::drive_run, "cockpit",
         "As the ship goes into the spindrive: the spin-up, and then the steady note until the "
         "drive ends.",
         true, -1, true},
        {names::drive_loop, "cockpit",
         "In place of the spin-up, where a game is loaded or the sound is switched on while the "
         "ship is in the spindrive. It goes on until the drive ends.",
         true, -1, true},
        {names::klaxon, "cockpit",
         "Again and again while a fleet is near and the ship stays in the spindrive.", true},
        {names::drive_spin_down, "cockpit", "As the spindrive ends.", true},
        {names::drive_slowing, "cockpit",
         "As the ship comes out of the spindrive, and as the escape pod slows down."},
        {names::system_damaged, "cockpit", "As the ship is struck while it is in the spindrive."},
        {names::pass_by, "cockpit", "As a fleet is met that does not attack at once."},

        {"effect.cockpit.main_gun", "cockpit", "As the main gun fires.", false, 6},
        {names::gun_ready, "cockpit", "As the main gun is ready to fire again."},
        {"effect.fight.blaster", "cockpit", "As a bolt leaves another ship, a craft or the turret.",
         false, 3},
        {names::launch, "cockpit", "As a craft, a probe or the escape pod leaves the ship.", false,
         5},
        {names::hit, "cockpit",
         "As the player's ship is struck, and as a craft the player flies strikes something."},
        {"effect.fight.struck", "cockpit",
         "As a shot or a beam strikes the ship or the craft the player looks out of.", false, 4},
        {"effect.fight.glance", "cockpit", "As a bolt glances off a hull as a spark.", false, 12},
        {"effect.cockpit.explosion", "cockpit", "As a ship or a craft blows up.", false, 9},
        {names::pod_rush, "cockpit", "As the escape pod rushes away from the ship that is lost."},
        {"effect.fight.over", "cockpit", "As a fight ends.", false, 24},

        {names::call_placed, "call", "As the player calls somebody from the cockpit.", true},
        {names::call_ringing, "call", "Again and again while somebody calls the ship.", true},
        {names::call_answered, "call", "As a call takes the whole screen.", true},
        {names::call_live, "call", "Now and then while a call goes on.", true},
        {names::call_waiting, "call", "As the caller waits for an answer.", true},
        {names::call_urgent, "call", "As the caller is about to end the call.", true},
        {names::call_hung_up, "call", "As a call is hung up.", true},
        {names::call_ended, "call", "As a call comes to its end by itself.", true},

        {names::ending_start, "ending", "As the ending begins."},
        {names::ending_scene[0], "ending",
         "In the scene of the ending, at the first of four "
         "moments."},
        {names::ending_scene[1], "ending",
         "In the scene of the ending, at the second of four "
         "moments."},
        {names::ending_scene[2], "ending",
         "In the scene of the ending, at the third of four "
         "moments."},
        {names::ending_scene[3], "ending",
         "In the scene of the ending, at the last of four "
         "moments."},
        {names::ending_page, "ending", "As the page of words of the ending comes up."},
        {names::ending_outcome[0], "ending", "At the end of the ending with the first outcome.",
         false, -1, false, true},
        {names::ending_outcome[1], "ending", "At the end of the ending with the second outcome.",
         false, -1, false, true},
        {names::ending_outcome[2], "ending", "At the end of the ending with the third outcome.",
         false, -1, false, true},

        {names::silence, "", "As a tune is to end.", true},
        {names::stop, "", "As everything is to be silent.", true},
        {names::engines_quiet, "cockpit", "As the engines stop.", true},
        {names::passage_gone_by, "cockpit", "As a fleet that was met is left behind.", true},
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
        return core::fail(core::errc::not_found,
                          "There is no file " + path +
                              " in the pack. Put the file into the pack's folder first, for "
                              "example as audio/door.wav, and name it by that path.");
    std::ifstream in(pack.dir() / std::filesystem::path(std::u8string(path.begin(), path.end())),
                     std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
    if (!in.is_open())
        return refuse("The studio cannot open " + path + ". Check that you may read it.");
    constexpr std::string_view pointer = "version https://git-lfs";
    if (bytes.size() > pointer.size() && std::equal(pointer.begin(), pointer.end(), bytes.begin()))
        return refuse(path + " has not been fetched yet: it only says where Git LFS keeps the "
                             "sound. Run git lfs pull, and try again.");
    if (bytes.size() > audio::cue_player::largest_file)
        return refuse(path + " is too large. The game plays files of up to 256 MB.");
    if (is_midi(path)) {
        const auto read = formats::decode_midi(bytes);
        if (!read)
            return refuse("The game cannot play " + path + ": " + read.error().message + ".");
        const auto song = audio::mt32_song::make(*read);
        if (!song)
            return refuse("The game cannot play " + path + ": " + song.error().message + ".");
        return sound_file{static_cast<double>(song->length()) / 1e9};
    }
    const auto clip = formats::decode_audio(bytes);
    if (!clip)
        return refuse("The game cannot play " + path + ": " + clip.error().message +
                      ". It plays WAV, OGG, FLAC and MP3 files of up to ten minutes.");
    if (clip->channels > 2)
        return refuse(path + " has " + std::to_string(clip->channels) +
                      " channels, and the game plays one or two. Export it as mono or stereo.");
    if (clip->frames() == 0 || clip->rate <= 0)
        return refuse(path + " has no sound in it.");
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
                one.troubles.push_back("There is no file " + *file + " in the pack.");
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
             {std::tuple{world.bump_sound, "effect.fight.bump", "As two hulls bump."},
              std::tuple{world.heavy_sound, "effect.fight.bump_heavy", "As two hulls bump hard."},
              std::tuple{world.scrape_sound, "effect.fight.scrape",
                         "As one hull scrapes along another."}})
            if (number >= 0)
                by_number(number, name, when);
    }

    // The cockpit's own tunes, one for each stage the game's rules tell of.
    if (has("cockpit"))
        for (const auto& name : cues.names())
            for (const auto& [prefix, when] :
                 {std::pair{names::flight_prefix, "In the cockpit while no fight is on"},
                  std::pair{names::fight_prefix, "In the cockpit while a fight is on"}})
                if (name.size() > prefix.size() && name.starts_with(prefix)) {
                    auto& one = entry(name);
                    one.heard.push_back(std::string(when) + ", at the stage of the game called " +
                                        name.substr(prefix.size()) + ".");
                    one.loops = true;
                }

    // The peoples' talks, each with its tune.
    std::set<int> talking;
    if (const auto text = on.pack.read("dialog/conversations.json"); text && *text)
        if (const auto list = parse_json(**text); list && list->is_array())
            for (const auto& talk : *list)
                if (talk.is_object() && talk.contains("species") &&
                    talk["species"].is_number_integer())
                    talking.insert(talk["species"].get<int>());
    for (const auto& species : game.data().species_list) {
        if (!talking.contains(species.number) || !has("talk"))
            continue;
        const auto name = std::string(names::talk_prefix) + species.name;
        const auto when =
            "While a talk with the " + people_words(game, species.number) + " is open.";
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
                    "In the background of these screens: " + studio::listed(where) + ".");
        }

    for (auto& [name, one] : out) {
        if (one.there && !one.numbers_wanted.empty()) {
            std::vector<std::string> numbers;
            for (const int n : one.numbers_wanted)
                numbers.push_back(std::to_string(n));
            one.troubles.push_back("The game asks for it by the number " + studio::listed(numbers) +
                                   ", which cues.json gives to no sound.");
        }
        if (one.there && one.people != 0)
            one.troubles.push_back("The talk does not play it, because species.json gives the " +
                                   people_words(game, one.people) + " no talk_tune.");
        // (Which number a script or another file sends is not known.)
        if (one.there && !one.asked())
            for (const int n : one.numbers)
                one.heard.push_back("Where a script asks for the number " + std::to_string(n) +
                                    ".");
    }
    return out;
}

} // namespace starspeed::studio
