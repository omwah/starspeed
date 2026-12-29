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
#include "studio/core/strings.h"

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
    const auto add = [&](const char* name, json value, bool there, const std::string& meaning,
                         const std::string& may_be, json usual) {
        json one{{"name", name},
                 {"value", std::move(value)},
                 {"there", there},
                 {"meaning", meaning},
                 {"may_be", may_be}};
        if (!usual.is_null())
            one["usual"] = std::move(usual);
        out.push_back(std::move(one));
    };
    const auto file = [&](const char* key, const std::string& meaning, const std::string& may_be) {
        const int at = source_with(sources, key);
        add(key, at < 0 ? json(nullptr) : sources[static_cast<std::size_t>(at)][key], at >= 0,
            meaning, may_be, nullptr);
    };
    file("recording", tr("sound.recording_played"), tr("sound.wav_ogg_flac_mp3_file"));
    if (kind == "music") {
        file("mt32", tr("sound.midi_file_made_roland_mt"), tr("sound.mid_file_pack_music_title"));
    }
    if (kind != "ambience")
        file("midi", tr("sound.midi_file_played_on_instruments"),
             tr("sound.mid_file_pack_music_title_mid"));
    const auto held = [&](const char* key, json usual) {
        return entry.is_object() && entry.contains(key) ? entry.at(key) : usual;
    };
    const auto has = [&](const char* key) { return entry.is_object() && entry.contains(key); };
    add("volume", held("volume", 1.0), has("volume"), tr("sound.how_loud_1_being_recorded"),
        tr("sound.number_from_0_silent_1"), 1.0);
    if (kind == "effect")
        add("priority", held("priority", 1), has("priority"),
            tr("sound.how_important_where_more_effects"), tr("sound.whole_number_from_0_100"), 1);
    const auto loops = [](const json& source) { return source.value("loop", false); };
    add("loop", std::ranges::any_of(sources, loops), std::ranges::any_of(sources, loops),
        tr("sound.whether_starts_again_end_until"), "true or false", false);
    const int recording = source_with(sources, "recording");
    const json start =
        recording < 0
            ? json(nullptr)
            : sources[static_cast<std::size_t>(recording)].value("loop_start_ms", json(nullptr));
    add("loop_start_ms", start.is_null() ? json(0) : start, !start.is_null(),
        tr("sound.where_recording_goes_on_when"), tr("sound.whole_number_less_than_recording"), 0);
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
        out["says"] = json::array({tr("sound.no_sound_hear_game_uses")});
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
                              tr("sound.pack_has_no_sound_nothing", {name, nearest_to(all, name)}));
        return sound_shown(on.pack, found->second);
    }
    const auto state = args.value("state", std::string());
    if (!state.empty() && state != "missing" && state != "broken" && state != "unasked" &&
        state != "plays")
        return refuse(tr("sound.there_no_state_give_missing", {state}));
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
        says.push_back(tr("sound.where_sound_missing_game_goes"));
    if (count["unasked"] > 0)
        says.push_back(tr("sound.nothing_studio_can_see_asks"));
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
            return refuse(tr("sound.sound_would_have_nothing_left", {sound.name}));
        return {};
    }
    const bool recorded = name == "recording";
    const std::string kinds =
        recorded ? tr("sound.wav_ogg_flac_mp3_file_2") : tr("sound.midi_file_whose_name_ends");
    const std::string example = recorded ? "audio/door.wav" : "music/title.mid";
    if (!values[key].is_string())
        return refuse(tr("sound.value_must_path_pack_null", {name, kinds, example}));
    const auto path = values[key].get<std::string>();
    if (recorded ? !is_recording(path) : !is_midi(path))
        return refuse(tr("sound.studio_cannot_give_which_must", {path, name, kinds, example}));
    if (!recorded && sound.kind == "ambience")
        return refuse(tr("sound.background_sound_place_must_recording"));
    if (name == "mt32" && sound.kind != "music")
        return refuse(tr("sound.only_music_played_on_mt", {sound.name}));
    if (name == "midi" && game.data().cues.soundfont().empty())
        return refuse(tr("sound.pack_has_no_soundfont_instruments", {path}));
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
            edit.say(tr("sound.place_where_old_recording_went"));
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
        edit.say(tr("sound.game_counts_long_which_length", {path, seconds_text(read->seconds)}));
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
        return refuse(tr("sound.value_loop_must_true_sound"));
    std::optional<bool> loop;
    if (values.contains("loop"))
        loop = gives("loop") && values["loop"].get<bool>();
    if (sound.kind == "ambience" && loop == false)
        return refuse(tr("sound.background_sound_place_always_starts"));
    if (entry.value("closing", false) && loop == true)
        return refuse(tr("sound.game_waits_end_cannot_start", {sound.name}));
    if (!loop && made_now && (sound.loops || sound.kind == "ambience")) {
        loop = true;
        edit.say(tr("sound.starts_again_end_because_heard"));
        if (sound.kind == "ambience")
            edit.say(tr("sound.background_sound_heard_where_places"));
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
        edit.say(tr("sound.game_does_not_end_itself", {sound.name}));

    const int at = source_with(sources, "recording");
    if (values.contains("loop_start_ms")) {
        if (at < 0)
            return refuse(tr("sound.only_recording_has_place_where"));
        auto& recording = sources[static_cast<std::size_t>(at)];
        const auto& start = values["loop_start_ms"];
        if (start.is_null() || start == 0) {
            recording.erase("loop_start_ms");
        } else {
            if (!whole_from(start, 0, most_start_ms))
                return refuse(tr("sound.value_loop_start_ms_must"));
            if (!recording.value("loop", false))
                return refuse(tr("sound.sound_does_not_start_again"));
            const auto path = recording["recording"].get<std::string>();
            const auto read = read_sound_file(on.pack, path);
            if (!read)
                return std::unexpected(read.error());
            if (start.get<double>() >= read->seconds * 1000)
                return refuse(
                    tr("sound.recording_long_cannot_go_on",
                       {path, seconds_text(read->seconds), seconds_text(start.get<double>() / 1000),
                        std::to_string(static_cast<long long>(read->seconds * 1000))}));
            recording["loop_start_ms"] = start;
        }
    }
    if (at >= 0) {
        const auto& recording = sources[static_cast<std::size_t>(at)];
        const auto path = recording["recording"].get<std::string>();
        if (recording.value("loop", false) && in_small_letters(path).ends_with(".mp3"))
            edit.say(tr("sound.mp3_file_cannot_start_again"));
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
            return refuse(tr("sound.value_volume_must_number_from"));
        } else {
            entry["volume"] = volume;
        }
    }
    if (values.contains("priority")) {
        const auto& priority = values["priority"];
        if (sound.kind != "effect")
            return refuse(tr("sound.only_effect_has_priority_leave",
                             {sound.name, (sound.kind == "music" ? tr("sound.music")
                                                                 : tr("sound.background_sound"))}));
        if (priority.is_null())
            entry.erase("priority");
        else if (!whole_from(priority, 0, most_priority))
            return refuse(tr("sound.value_priority_must_whole_number"));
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
        edit.say(tr("sound.game_asks_sound_number_numbers", {text}));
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
            return refuse(tr("sound.all_numbers_from_128_255"));
        if (!ends)
            if (const auto ok = edit.set(
                    cues_path, place_of_sound(silence),
                    json{{"when_recorded", "fade_out"},
                         {"sources", json::array({{{"driver", "any"}, {"effect", number}}})}});
                !ok)
                return ok;
        if (const auto ok = edit.set(cues_path, "numbers/" + std::to_string(number), silence); !ok)
            return ok;
        edit.say(tr("sound.cues_json_now_has_number", {silence}));
    }
    const int number = free_number();
    if (number < 0)
        return refuse(tr("sound.all_numbers_from_128_255"));
    if (const auto ok = edit.set(cues_path, "numbers/" + std::to_string(number), sound.name); !ok)
        return ok;
    const auto* const people = game.data().traits(sound.people);
    if (const auto ok =
            edit.set(species_file,
                     "species/" + place_part(people->name) + "/presentation/talk_tune", number);
        !ok)
        return ok;
    edit.say(tr("sound.talks_play_number_cues_json",
                {people_words(game, sound.people), std::to_string(number)}));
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
            sum = tr("sound.sha256", {core::sha256_hex(core::byte_view(
                                         reinterpret_cast<const std::uint8_t*>((*bytes)->data()),
                                         (*bytes)->size()))});
        edit.say(tr("sound.pack_lists_files_where_each", {files, path, sum}));
    }
    const bool louder = !was.empty() && entry.value("volume", 1.0) > was.value("volume", 1.0);
    if (!checks.empty() && (other_file || louder))
        edit.say(tr("sound.pack_has_checks_own_sounds", {listed(checks), checks.front()}));
    return {};
}

/// Says who hears another file than the one just given.
void sound_change::tell() const {
    if (std::ranges::any_of(file_keys, [&](const char* key) { return values.contains(key); }) &&
        source_with(sources, "mt32") >= 0 && source_with(sources, "recording") < 0 &&
        source_with(sources, "midi") < 0)
        edit.say(tr("sound.only_file_mt_32_left"));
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
            edit.say(tr("sound.players_who_hear_game_on", {path}));
        else
            edit.say(tr("sound.game_plays_first_because_stands", {path, key}));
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
        return refuse(tr("sound.no_name_sound_name_says", {name}));
    if (kind == "control" || (found != all.end() && found->second.kind == "control"))
        return refuse(tr("sound.sound_not_one_hear_game", {name}));
    if (found == all.end() && !args.value("new", false) &&
        std::ranges::find(sounds_of_the_originals(), name) != sounds_of_the_originals().end())
        return refuse(tr("sound.game_pack_never_asks_itself", {name}));
    if (found == all.end() && !args.value("new", false))
        return refuse(tr("sound.pack_has_no_sound_nothing_asks", {name, nearest_to(all, name)}));
    pack_sound fresh;
    fresh.name = name;
    fresh.kind = kind;
    const auto& sound = found == all.end() ? fresh : found->second;

    static const std::vector<std::string> known{"recording", "mt32", "midi",         "volume",
                                                "priority",  "loop", "loop_start_ms"};
    for (const auto& [key, value] : values.items())
        if (std::ranges::find(known, key) == known.end())
            return refuse(tr("sound.sound_has_no_value_named", {key, listed(known)}));
    const bool to_mend = sound.there && (!sound.numbers_wanted.empty() || sound.people != 0);
    if (values.empty() && !to_mend)
        return refuse(tr("sound.give_least_one_value_values", {listed(known)}));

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
            return refuse(tr("sound.sound_not_there_yet_give", {name}));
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
        edit.say(tr("sound.nothing_asks_yet_scenes_timeline", {name}));
    return edit.finish(command, args, *game);
}

} // namespace

void add_sound_commands(std::vector<command>& all) {
    all.push_back({"sound.show",
                   false,
                   tr("sound.sounds_music_game_asks_those"),
                   {{"name", type::text, false, tr("sound.sounds_name_effect_ui_confirm")},
                    {"state", type::text, false, tr("sound.only_those_missing_broken_file")}},
                   show});
    all.push_back(
        {"sound.set", true, tr("sound.changes_what_sound_plays_how"),
         with_data_arguments(
             {{"name", type::text, true, tr("sound.sounds_name_effect_ui_confirm")},
              {"values", type::object, true, tr("sound.values_name_recording_audio_door")},
              {"new", type::flag, false, tr("sound.true_make_sound_nothing_asks")}}),
         set});
}

} // namespace starspeed::studio
