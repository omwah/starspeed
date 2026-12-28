// The studio's commands for the sounds and music of a pack, all named `sound.`: see commands.h.
// (`sound.list` is with the timelines, which name sounds.) A sound is a cue of `cues.json`.

#include "audio/cue_map.h"
#include "core/bytes.h"
#include "core/sha256.h"
#include "games/common/audio/cue_names.h"
#include "studio/core/command_table.h"
#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/pack_lists.h"
#include "studio/core/sounds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

/// The most the game takes, and how many of the game's ticks are a second.
constexpr long long most_priority = 100, most_start_ms = 600000;
constexpr double ticks_a_second = 70;

/// What a sound may be played from, in the order the game is to try them.
constexpr std::array<const char*, 3> file_keys{"mt32", "recording", "midi"};

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

const std::string cues_path(cues_file);

std::string place_of_sound(const std::string& name) {
    return "cues/" + place_part(name);
}

/// The key of a source that says what it is played from.
std::string key_of(const json& source) {
    for (const char* const key : file_keys)
        if (source.contains(key))
            return key;
    return "driver";
}

/// The first of the sources played from `key` (none: -1).
int source_with(const json& sources, std::string_view key) {
    for (std::size_t i = 0; i < sources.size(); ++i)
        if (key_of(sources[i]) == key)
            return static_cast<int>(i);
    return -1;
}

std::string number_text(double value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(6) << value;
    return out.str();
}

/// A length for a person: "0.8 seconds".
std::string seconds_text(double seconds) {
    const double shown = std::round(seconds * 100) / 100;
    return number_text(shown) + (shown == 1 ? " second" : " seconds");
}

/// The sound as `cues.json` has it (null: it has none).
json entry_of(const project& pack, const std::string& name) {
    const auto text = pack.read(cues_path);
    if (!text || !*text)
        return nullptr;
    const auto found = json_at(**text, place_of_sound(name));
    return found && found->is_object() ? *found : json(nullptr);
}

/// What can be changed of a sound of this kind, with what it is now.
json values_of(const std::string& kind, const json& entry) {
    const json sources = entry.is_object() ? entry.at("sources") : json::array();
    json out = json::array();
    const auto add = [&](const char* name, json value, bool there, const char* meaning,
                         const char* may_be, json usual) {
        json one{{"name", name},
                 {"value", std::move(value)},
                 {"there", there},
                 {"meaning", meaning},
                 {"may_be", may_be}};
        if (!usual.is_null())
            one["usual"] = std::move(usual);
        out.push_back(std::move(one));
    };
    const auto file = [&](const char* key, const char* meaning, const char* may_be) {
        const int at = source_with(sources, key);
        add(key, at < 0 ? json(nullptr) : sources[static_cast<std::size_t>(at)][key], at >= 0,
            meaning, may_be, nullptr);
    };
    file("recording", "the recording that is played",
         "a WAV, OGG, FLAC or MP3 file of the pack, for example audio/door.wav");
    if (kind == "music") {
        file("mt32", "the MIDI file made for a Roland MT-32, for players who hear the game on one",
             "a .mid file of the pack, for example music/title_mt32.mid");
    }
    if (kind != "ambience")
        file("midi", "the MIDI file played on the instruments of the pack's soundfont",
             "a .mid file of the pack, for example music/title.mid");
    const auto held = [&](const char* key, json usual) {
        return entry.is_object() && entry.contains(key) ? entry.at(key) : usual;
    };
    const auto has = [&](const char* key) { return entry.is_object() && entry.contains(key); };
    add("volume", held("volume", 1.0), has("volume"), "how loud it is, 1 being as recorded",
        "a number from 0 (silent) to 1", 1.0);
    if (kind == "effect")
        add("priority", held("priority", 1), has("priority"),
            "how important it is: where more effects sound at once than the game can play, those "
            "of a lower priority end first",
            "a whole number from 0 to 100", 1);
    const auto loops = [](const json& source) { return source.value("loop", false); };
    add("loop", std::ranges::any_of(sources, loops), std::ranges::any_of(sources, loops),
        "whether it starts again at its end, until something ends it", "true or false", false);
    const int recording = source_with(sources, "recording");
    const json start =
        recording < 0
            ? json(nullptr)
            : sources[static_cast<std::size_t>(recording)].value("loop_start_ms", json(nullptr));
    add("loop_start_ms", start.is_null() ? json(0) : start, !start.is_null(),
        "where in the recording it goes on when it starts again, in thousandths of a second from "
        "the beginning",
        "a whole number, less than the recording is long", 0);
    return out;
}

} // namespace

json sound_listed(const project& pack, const pack_sound& one) {
    json out{{"name", one.name}, {"kind", one.kind}, {"state", one.state()}};
    if (one.state() == "missing")
        out["optional"] = one.optional;
    out["heard"] = one.heard;
    out["named_by"] = one.named;
    if (!one.numbers.empty())
        out["numbers"] = one.numbers;
    if (!one.numbers_wanted.empty())
        out["numbers_wanted"] = one.numbers_wanted;
    if (!one.troubles.empty())
        out["troubles"] = one.troubles;
    if (!one.there || one.kind == "control")
        return out;
    const auto entry = entry_of(pack, one.name);
    json files = json::object();
    bool loops = false;
    for (const auto& source : entry.is_object() ? entry.at("sources") : json::array()) {
        const auto key = key_of(source);
        if (key != "driver" && !files.contains(key))
            files[key] = source[key];
        loops = loops || source.value("loop", false);
    }
    out["files"] = std::move(files);
    out["volume"] = entry.is_object() ? entry.value("volume", json(1.0)) : json(1.0);
    if (one.kind == "effect")
        out["priority"] = entry.is_object() ? entry.value("priority", json(1)) : json(1);
    out["loop"] = loops;
    return out;
}

json sound_shown(const project& pack, const pack_sound& one) {
    auto out = sound_listed(pack, one);
    if (one.kind == "control") {
        out["says"] = json::array({"This is no sound to hear: the game uses it to end other "
                                   "sounds."});
        return out;
    }
    if (out.contains("files")) {
        json lengths = json::object();
        for (const auto& [key, file] : out["files"].items()) {
            const auto path = file.get<std::string>();
            if (const auto read = read_sound_file(pack, path)) {
                lengths[key] = std::round(read->seconds * 1000) / 1000;
            } else if (read.error().code != core::errc::not_found) { // (told already)
                out["state"] = "broken";
                out["troubles"].push_back(read.error().message);
            }
        }
        out["seconds"] = std::move(lengths);
    }
    out["values"] = values_of(one.kind, entry_of(pack, one.name));
    return out;
}

namespace {

/// How many of the letters of `a` are to change to make `b`.
std::size_t apart(std::string_view a, std::string_view b) {
    std::vector<std::size_t> row(b.size() + 1);
    for (std::size_t j = 0; j < row.size(); ++j)
        row[j] = j;
    for (std::size_t i = 0; i < a.size(); ++i) {
        std::size_t corner = row[0];
        row[0] = i + 1;
        for (std::size_t j = 0; j < b.size(); ++j) {
            const auto above = row[j + 1];
            row[j + 1] = std::min({above + 1, row[j] + 1, corner + (a[i] == b[j] ? 0u : 1u)});
            corner = above;
        }
    }
    return row.back();
}

std::string nearest_to(const std::map<std::string, pack_sound>& all, const std::string& name) {
    std::vector<std::pair<std::size_t, std::string>> near;
    for (const auto& [known, one] : all)
        near.emplace_back(apart(name, known), known);
    std::ranges::sort(near);
    std::vector<std::string> out;
    for (std::size_t i = 0; i < std::min<std::size_t>(near.size(), 3); ++i)
        out.push_back(near[i].second);
    return listed(out);
}

result show(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto all = sounds_of(on, *game);
    if (args.contains("name")) {
        const auto name = args["name"].get<std::string>();
        const auto found = all.find(name);
        if (found == all.end())
            return core::fail(core::errc::not_found,
                              "The pack has no sound '" + name +
                                  "', and nothing asks for one. The nearest names are " +
                                  nearest_to(all, name) +
                                  ". sound.show without a name lists them all.");
        return sound_shown(on.pack, found->second);
    }
    const auto state = args.value("state", std::string());
    if (!state.empty() && state != "missing" && state != "broken" && state != "unasked" &&
        state != "plays")
        return refuse("There is no state '" + state +
                      "'. Give missing, broken, unasked or plays, for example state=missing.");
    json list = json::array();
    std::map<std::string_view, int> count;
    for (const auto& [name, one] : all) {
        ++count[one.state()];
        if (state.empty() || one.state() == state)
            list.push_back(sound_listed(on.pack, one));
    }
    json out{{"sounds", std::move(list)}, {"count", json::object()}};
    for (const char* const each : {"plays", "missing", "broken", "unasked"})
        out["count"][each] = count[each];
    json says = json::array();
    if (count["missing"] > 0)
        says.push_back("Where a sound is missing the game goes on in silence. sound.set gives it "
                       "one, for example sound.set name=effect.ui.confirm "
                       "values={\"recording\": \"audio/confirm.wav\"}.");
    if (count["unasked"] > 0)
        says.push_back("Nothing the studio can see asks for the sounds whose state is unasked. A "
                       "script may put a name together as it runs, which the studio does not see.");
    if (!says.empty())
        out["says"] = std::move(says);
    return out;
}

/// A sound as `sound.set` changes it.
struct sound_change {
    studio_session& on;
    const held_game& game;
    const pack_sound& sound;
    const json& values;
    data_edit& edit;
    json entry, sources;

    /// Whether the change gives `key`, and something other than null for it.
    bool gives(const char* key) const { return values.contains(key) && !values[key].is_null(); }

    core::result<void> file(const char* key);
    core::result<void> loops();
    core::result<void> balance();
    core::result<void> numbers();
    core::result<void> talk();
    void tell() const;
    core::result<void> tell_left(const json& was) const;
};

/// Puts another file in, or takes one away.
core::result<void> sound_change::file(const char* key) {
    const std::string name(key);
    const auto at = source_with(sources, name);
    if (values[key].is_null()) {
        if (at < 0)
            return {};
        sources.erase(static_cast<std::size_t>(at));
        if (sources.empty())
            return refuse("The sound " + sound.name +
                          " would have nothing left to play. Give another file in its place, or "
                          "give volume 0 to make it silent.");
        return {};
    }
    const bool recorded = name == "recording";
    const std::string kinds =
        recorded ? "a WAV, OGG, FLAC or MP3 file" : "a MIDI file, whose name ends in .mid";
    const std::string example = recorded ? "audio/door.wav" : "music/title.mid";
    if (!values[key].is_string())
        return refuse("The value " + name + " must be the path of " + kinds +
                      " in the pack, for example \"" + example + "\", or null to take it away.");
    const auto path = values[key].get<std::string>();
    if (recorded ? !is_recording(path) : !is_midi(path))
        return refuse("The studio cannot give " + path + " as " + name + ", which must be " +
                      kinds + " in the pack, for example " + example + ".");
    if (!recorded && sound.kind == "ambience")
        return refuse("The background sound of a place must be a recording. Give recording, for "
                      "example \"audio/hall.flac\".");
    if (name == "mt32" && sound.kind != "music")
        return refuse("Only music is played on an MT-32, and " + sound.name +
                      " is an effect. Give recording, for example \"audio/door.wav\".");
    if (name == "midi" && game.data().cues.soundfont().empty())
        return refuse("The pack has no soundfont, the instruments a MIDI file is played on, so " +
                      path +
                      " would be silent. Name one in cues.json first, for example \"soundfont\": "
                      "\"music/bank.sf2\", or give a recording.");
    const auto read = read_sound_file(on.pack, path);
    if (!read)
        return std::unexpected(read.error());
    if (at >= 0 && sources[static_cast<std::size_t>(at)][key] == path)
        return {}; // (its loop and its length are its own)
    json made = at < 0 ? json{{key, path}} : sources[static_cast<std::size_t>(at)];
    made[key] = path;
    if (made.contains("loop_start_ms")) {
        made.erase("loop_start_ms");
        if (!values.contains("loop_start_ms"))
            edit.say("The place where the old recording went on when it started again is not kept. "
                     "The new one starts again from its beginning. Give loop_start_ms for another "
                     "place.");
    }
    const bool others_loop =
        std::ranges::any_of(sources, [](const json& s) { return s.value("loop", false); });
    if (at < 0 && others_loop)
        made["loop"] = true;
    const bool counted =
        made.contains("length_ticks") || entry.value("closing", false) ||
        std::ranges::any_of(sources, [](const json& s) { return s.contains("length_ticks"); });
    if (counted) {
        made["length_ticks"] = std::llround(read->seconds * ticks_a_second);
        edit.say("The game counts " + path + " as " + seconds_text(read->seconds) +
                 " long, which is its length.");
    }
    if (at >= 0) {
        sources[static_cast<std::size_t>(at)] = std::move(made);
        return {};
    }
    // (In the order of `file_keys`, and before what the sound card plays.)
    const auto rank = [](const std::string& of) {
        return std::ranges::find(file_keys, of) - file_keys.begin();
    };
    std::size_t to = 0;
    while (to < sources.size() && rank(key_of(sources[to])) < rank(name))
        ++to;
    sources.insert(sources.begin() + static_cast<std::ptrdiff_t>(to), std::move(made));
    return {};
}

core::result<void> sound_change::loops() {
    const bool made_now = !sound.there;
    if (values.contains("loop") && !values["loop"].is_boolean() && !values["loop"].is_null())
        return refuse("The value loop must be true, for a sound that starts again at its end, or "
                      "false.");
    std::optional<bool> loop;
    if (values.contains("loop"))
        loop = gives("loop") && values["loop"].get<bool>();
    if (sound.kind == "ambience" && loop == false)
        return refuse("The background sound of a place always starts again at its end. Leave loop "
                      "out, or give true.");
    if (entry.value("closing", false) && loop == true)
        return refuse("The game waits for the end of " + sound.name +
                      ", so it cannot start again. Leave loop out, or give false.");
    if (!loop && made_now && (sound.loops || sound.kind == "ambience")) {
        loop = true;
        edit.say("It starts again at its end, because it is to be heard until the game ends it. "
                 "Give loop=false in values for a sound that plays once.");
        if (sound.kind == "ambience")
            edit.say("A background sound is heard where \"places\" in cues.json names it.");
    }
    if (loop)
        for (auto& source : sources) {
            if (key_of(source) == "driver")
                continue;
            if (*loop) {
                source["loop"] = true;
            } else {
                source.erase("loop");
                source.erase("loop_start_ms");
            }
        }
    if (loop == true && !sound.loops && sound.kind == "effect")
        edit.say("The game does not end " + sound.name +
                 " by itself, so it goes on until a script ends it or all sound is stopped. Give "
                 "loop=false in values for a sound that plays once.");

    const int at = source_with(sources, "recording");
    if (values.contains("loop_start_ms")) {
        if (at < 0)
            return refuse("Only a recording has a place where it goes on when it starts again, and "
                          "this sound has none. Give recording too, or leave loop_start_ms out.");
        auto& recording = sources[static_cast<std::size_t>(at)];
        const auto& start = values["loop_start_ms"];
        if (start.is_null() || start == 0) {
            recording.erase("loop_start_ms");
        } else {
            if (!whole_from(start, 0, most_start_ms))
                return refuse("The value loop_start_ms must be a whole number of thousandths of a "
                              "second from 0 to 600000, for example 3000 for three seconds.");
            if (!recording.value("loop", false))
                return refuse("The sound does not start again at its end, so loop_start_ms has no "
                              "use. Give loop=true with it.");
            const auto path = recording["recording"].get<std::string>();
            const auto read = read_sound_file(on.pack, path);
            if (!read)
                return std::unexpected(read.error());
            if (start.get<double>() >= read->seconds * 1000)
                return refuse("The recording " + path + " is " + seconds_text(read->seconds) +
                              " long, so it cannot go on from " +
                              seconds_text(start.get<double>() / 1000) +
                              ". Give a loop_start_ms less than " +
                              std::to_string(static_cast<long long>(read->seconds * 1000)) + ".");
            recording["loop_start_ms"] = start;
        }
    }
    if (at >= 0) {
        const auto& recording = sources[static_cast<std::size_t>(at)];
        const auto path = recording["recording"].get<std::string>();
        if (recording.value("loop", false) && in_small_letters(path).ends_with(".mp3"))
            edit.say("An MP3 file cannot start again without a gap. An OGG, FLAC or WAV file can.");
    }
    return {};
}

core::result<void> sound_change::balance() {
    if (values.contains("volume")) {
        const auto& volume = values["volume"];
        if (volume.is_null()) {
            entry.erase("volume");
        } else if (!volume.is_number() ||
                   !(volume.get<double>() >= 0 && volume.get<double>() <= 1)) {
            return refuse("The value volume must be a number from 0, which is silent, to 1, which "
                          "is as loud as the file, for example 0.7.");
        } else {
            entry["volume"] = volume;
        }
    }
    if (values.contains("priority")) {
        const auto& priority = values["priority"];
        if (sound.kind != "effect")
            return refuse("Only an effect has a priority, and " + sound.name + " is " +
                          (sound.kind == "music" ? "music" : "a background sound") +
                          ". Leave priority out.");
        if (priority.is_null())
            entry.erase("priority");
        else if (!whole_from(priority, 0, most_priority))
            return refuse("The value priority must be a whole number from 0 to 100, for example 3. "
                          "Where too many effects sound at once, those of a lower priority end "
                          "first.");
        else
            entry["priority"] = priority;
    }
    return {};
}

/// Gives the sound the numbers the game asks for it by.
core::result<void> sound_change::numbers() {
    for (const int number : sound.numbers_wanted) {
        const auto text = std::to_string(number);
        if (const auto ok = edit.set(cues_path, "numbers/" + text, sound.name); !ok)
            return ok;
        edit.say("The game asks for this sound by the number " + text +
                 ", so \"numbers\" in cues.json gives that number to it.");
    }
    return {};
}

/// Has the talks of a people play their tune, which the game asks for by a number.
core::result<void> sound_change::talk() {
    if (sound.people == 0)
        return {};
    const std::string species_file = "species.json";
    if (from_program(game, species_file))
        return refuse(copy_it_first(game, species_file));
    std::set<int> taken;
    for (int n = 0; n < 256; ++n)
        if (game.data().cues.by_number(n))
            taken.insert(n);
    for (const auto& one : game.data().species_list)
        if (one.presentation.talk_tune)
            taken.insert(*one.presentation.talk_tune);
    // (Those the game's fights and scripts ask for are low.)
    const auto free_number = [&]() -> int {
        for (int n = 255; n >= 128; --n)
            if (taken.insert(n).second)
                return n;
        return -1;
    };
    // What ends a tune as the talk is left.
    const std::string silence(games::cues::silence);
    if (const auto* const ends = game.data().cues.find(silence);
        !ends || (ends->effect > 0 && !game.data().cues.by_number(ends->effect))) {
        const int number = ends ? ends->effect : free_number();
        if (number < 0)
            return refuse("All numbers from 128 to 255 in \"numbers\" of cues.json are taken, and "
                          "the talk needs one for its tune. Take one away first.");
        if (!ends)
            if (const auto ok = edit.set(
                    cues_path, place_of_sound(silence),
                    json{{"when_recorded", "fade_out"},
                         {"sources", json::array({{{"driver", "any"}, {"effect", number}}})}});
                !ok)
                return ok;
        if (const auto ok = edit.set(cues_path, "numbers/" + std::to_string(number), silence); !ok)
            return ok;
        edit.say("cues.json now has " + silence +
                 " with a number, by which a talk ends its tune when it is left.");
    }
    const int number = free_number();
    if (number < 0)
        return refuse("All numbers from 128 to 255 in \"numbers\" of cues.json are taken, and the "
                      "talk needs one for its tune. Take one away first.");
    if (const auto ok = edit.set(cues_path, "numbers/" + std::to_string(number), sound.name); !ok)
        return ok;
    const auto* const people = game.data().traits(sound.people);
    if (const auto ok =
            edit.set(species_file,
                     "species/" + place_part(people->name) + "/presentation/talk_tune", number);
        !ok)
        return ok;
    edit.say("The talks of the " + people_words(game, sound.people) + " play it, by the number " +
             std::to_string(number) + " in cues.json and as talk_tune in species.json.");
    return {};
}

/// Says what a pack's own list of its files and its own checks still ask for, which the studio
/// cannot do: it knows neither where a file comes from nor how loud several sounds are together.
/// `was` is the sound before the change.
core::result<void> sound_change::tell_left(const json& was) const {
    std::map<std::string, std::string> ledgers;
    std::vector<std::string> checks;
    for (const auto& file : on.pack.files()) {
        const bool check = file.starts_with("tools/check_") && file.ends_with(".py");
        if (!check && !is_ledger(file))
            continue;
        const auto text = on.pack.read(file);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            continue;
        if (!check)
            ledgers.emplace(file, **text);
        else if ((*text)->find(cues_path) != std::string::npos)
            checks.push_back(file);
    }
    const auto listed_in = [&](const std::string& path) {
        std::vector<std::string> out;
        for (const auto& [ledger, text] : ledgers)
            if (checksum_in(text, path))
                out.push_back(ledger);
        return out;
    };
    // (Those that list the sound's file so far, where the pack has more than one.)
    std::vector<std::string> of_sounds;
    if (!ledgers.empty())
        of_sounds.push_back(ledgers.begin()->first);
    const json before = was.value("sources", json::array());
    for (const auto& source : before)
        if (const auto key = key_of(source); key != "driver" && source[key].is_string())
            if (const auto held = listed_in(source[key].get<std::string>()); !held.empty())
                of_sounds = held;
    bool other_file = false;
    for (const char* const key : file_keys) {
        if (!gives(key))
            continue;
        const auto path = values[key].get<std::string>();
        if (const auto at = source_with(before, key);
            at >= 0 && before[static_cast<std::size_t>(at)][key] == path)
            continue;
        other_file = true;
        auto lacking = of_sounds;
        for (const auto& ledger : listed_in(path))
            std::erase(lacking, ledger);
        if (lacking.empty())
            continue;
        std::string files;
        for (const auto& ledger : lacking)
            files += (files.empty() ? "" : " and ") + ledger;
        std::string sum;
        if (const auto bytes = on.pack.read(path); bytes && *bytes)
            sum = " Its sha256 is " +
                  core::sha256_hex(core::byte_view(
                      reinterpret_cast<const std::uint8_t*>((*bytes)->data()), (*bytes)->size())) +
                  ".";
        edit.say("The pack lists its files, with where each comes from, in " + files + ", and " +
                 path +
                 " is not listed. The studio does not know where it comes from, so add it there by "
                 "hand as the others are." +
                 sum);
    }
    const bool louder = !was.empty() && entry.value("volume", 1.0) > was.value("volume", 1.0);
    if (!checks.empty() && (other_file || louder))
        edit.say("The pack has checks of its own for its sounds, which the studio does not run: " +
                 listed(checks) +
                 ". They may ask for a certain recording, or refuse sounds that are too loud "
                 "together. Save, and then run each in the pack's folder, for example python3 " +
                 checks.front() + ".");
    return {};
}

/// Says who hears another file than the one just given.
void sound_change::tell() const {
    if (std::ranges::any_of(file_keys, [&](const char* key) { return values.contains(key); }) &&
        source_with(sources, "mt32") >= 0 && source_with(sources, "recording") < 0 &&
        source_with(sources, "midi") < 0)
        edit.say("Only the file for the MT-32 is left for this sound. Most players do not hear the "
                 "game on an MT-32, and they hear nothing here. Give a recording or a MIDI file "
                 "too, for example values={\"recording\": \"audio/title.ogg\"}.");
    if (!gives("recording") && !gives("midi"))
        return;
    const auto given = source_with(sources, gives("recording") ? "recording" : "midi");
    for (int i = 0; i < given; ++i) {
        const auto& source = sources[static_cast<std::size_t>(i)];
        const auto key = key_of(source);
        if (values.contains(key) || key == "driver")
            continue;
        const auto path = source[key].get<std::string>();
        if (key == "mt32")
            edit.say("Players who hear the game on an MT-32 hear " + path +
                     " as before. Give mt32 too, with another file or with null.");
        else
            edit.say("The game plays " + path +
                     " first, because it stands before the new file in cues.json, so nothing "
                     "sounds different yet. Take that file away too, to have the new one "
                     "heard: choose None for it in the window, or give " +
                     key + "=null in values.");
    }
}

result set(studio_session& on, const std::string& command, const json& args) {
    const auto name = args["name"].get<std::string>();
    const auto& values = args["values"];
    const auto kind = kind_of_sound(name);
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto all = sounds_of(on, *game);
    const auto found = all.find(name);
    if (found == all.end() && kind.empty())
        return refuse("'" + name +
                      "' is no name of a sound. A name says its kind first (music, effect or "
                      "ambience), then where and what it is, in small letters with dots between, "
                      "for example effect.room.door.");
    if (kind == "control" || (found != all.end() && found->second.kind == "control"))
        return refuse("The sound " + name +
                      " is not one to hear: the game uses it to end other sounds, so the studio "
                      "leaves it alone. sound.show lists the sounds.");
    if (found == all.end() && !args.value("new", false) &&
        std::ranges::find(sounds_of_the_originals(), name) != sounds_of_the_originals().end())
        return refuse("The game of a pack never asks for " + name +
                      " by itself, so it would not be heard. sound.show lists the sounds it asks "
                      "for. To make it for a script or a scene to play, give new=true.");
    if (found == all.end() && !args.value("new", false))
        return refuse("The pack has no sound '" + name +
                      "', and nothing asks for one. The nearest names are " +
                      nearest_to(all, name) +
                      ". To make a sound that a script or a scene is to play, give new=true.");
    pack_sound fresh;
    fresh.name = name;
    fresh.kind = kind;
    const auto& sound = found == all.end() ? fresh : found->second;

    static const std::vector<std::string> known{"recording", "mt32", "midi",         "volume",
                                                "priority",  "loop", "loop_start_ms"};
    for (const auto& [key, value] : values.items())
        if (std::ranges::find(known, key) == known.end())
            return refuse("A sound has no value named " + key +
                          ". Its values are: " + listed(known) + ".");
    const bool to_mend = sound.there && (!sound.numbers_wanted.empty() || sound.people != 0);
    if (values.empty() && !to_mend)
        return refuse("Give at least one value, for example values={\"volume\": 0.7}. The values "
                      "of a sound are: " +
                      listed(known) + ".");

    data_edit edit(on);
    const auto text = on.pack.read(cues_path);
    if (!text)
        return std::unexpected(text.error());
    const bool no_file = !*text;
    if (no_file && from_program(*game, cues_path))
        return refuse(copy_it_first(*game, cues_path));
    json entry = entry_of(on.pack, name);
    if (entry.is_null()) {
        const auto gives = [&](const char* key) {
            return values.contains(key) && !values[key].is_null();
        };
        if (!gives("recording") && !gives("midi") && !gives("mt32"))
            return refuse("The sound " + name +
                          " is not there yet, so give the file it is to play, for example "
                          "values={\"recording\": \"audio/door.wav\"}.");
        entry = json::object();
        if (sound.waits)
            entry["closing"] = true;
        entry["sources"] = json::array();
    }
    const json was = entry;
    sound_change change{on, *game, sound, values, edit, entry, entry.at("sources")};
    // (What is taken away goes last, so that another file may take its place.)
    for (const bool taken : {false, true})
        for (const char* const key : file_keys)
            if (values.contains(key) && values[key].is_null() == taken)
                if (const auto ok = change.file(key); !ok)
                    return std::unexpected(ok.error());
    for (const auto step : {&sound_change::loops, &sound_change::balance})
        if (const auto ok = (change.*step)(); !ok)
            return std::unexpected(ok.error());
    change.entry["sources"] = change.sources;

    const auto at = place_of_sound(name);
    if (!sound.there) {
        // (The order in which a cue is written by hand: what it is like, and then what it plays.)
        json ordered = json::object();
        for (const char* const key : {"closing", "priority", "volume", "sources"})
            if (change.entry.contains(key))
                ordered[key] = change.entry[key];
        if (no_file) // (each sound on a line of its own, as those after it are then)
            edit.make(cues_path, "{\n  \"cues\": {\n    " + json(name).dump() + ": " +
                                     one_line(ordered) + "\n  }\n}\n");
        else if (const auto ok = edit.set(cues_path, at, ordered); !ok)
            return std::unexpected(ok.error());
    } else {
        for (const char* const key : {"priority", "volume", "sources"}) {
            const bool there = was.contains(key), stays = change.entry.contains(key);
            if (stays && (!there || was[key] != change.entry[key])) {
                if (const auto ok = edit.set(cues_path, at + "/" + key, change.entry[key]); !ok)
                    return std::unexpected(ok.error());
            } else if (there && !stays) {
                if (const auto ok = edit.remove(cues_path, at + "/" + key); !ok)
                    return std::unexpected(ok.error());
            }
        }
    }
    for (const auto step : {&sound_change::numbers, &sound_change::talk})
        if (const auto ok = (change.*step)(); !ok)
            return std::unexpected(ok.error());
    change.tell();
    if (const auto ok = change.tell_left(was); !ok)
        return std::unexpected(ok.error());
    if (!sound.asked())
        edit.say("Nothing asks for " + name +
                 " yet. A scene's timeline plays it where a sound clip names it, and a room's "
                 "script with r.sound(\"" +
                 name + "\").");
    return edit.finish(command, args, *game);
}

} // namespace

void add_sound_commands(std::vector<command>& all) {
    all.push_back({"sound.show",
                   false,
                   "the sounds and music the game asks for and those cues.json has: when each is "
                   "heard, what names it, what it plays, and whether it is missing. With name=N, "
                   "one of them with its length and the values that can be changed",
                   {{"name", type::text, false, "the sound's name, for example effect.ui.confirm"},
                    {"state", type::text, false,
                     "only those that are missing, broken (a file is not there), unasked (nothing "
                     "asks for them) or plays"}},
                   show});
    all.push_back(
        {"sound.set", true,
         "changes what a sound plays and how, or gives a missing sound a file. sound.show name=N "
         "lists the values",
         with_data_arguments(
             {{"name", type::text, true, "the sound's name, for example effect.ui.confirm"},
              {"values", type::object, true,
               "the values by name, for example {\"recording\": \"audio/door.wav\", \"volume\": "
               "0.7}: recording, mt32, midi, volume, priority, loop, loop_start_ms; null takes one "
               "away"},
              {"new", type::flag, false,
               "true: make a sound nothing asks for yet, for a script or a scene to play"}}),
         set});
}

} // namespace starspeed::studio
