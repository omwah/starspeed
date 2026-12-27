// The commands of timeline scenes: a scene whose script is a table of clips the studio writes
// (timeline_script.h) and `starspeed.timeline` plays. Every change is judged whole, against the
// scene's set, the movements and the pack's sounds, before it is held.

#include "core/sha256.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "studio/core/command_table.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/movements.h"
#include "studio/core/ownership.h"
#include "studio/core/resources.h"
#include "studio/core/timeline_script.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace starspeed::studio {

namespace {

namespace s3 = games::scene3d;
using json = nlohmann::ordered_json;
using result = core::result<json>;

/// The longest scene and clip, in beats.
constexpr double most_beats = 4000;
/// How long a new scene is, in beats: ten seconds at 120 beats a minute.
constexpr double new_beats = 20;
/// Each number of a camera movement's point, either way (a camera record's own limit).
constexpr std::int64_t most_point = s3::ceilings::place;

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string script_path(const std::string& scene) {
    return "scripts/studio/" + scene + ".lua";
}

std::string beats_text(double beats) {
    char out[32];
    // (Nine digits: a time on a tick, given back as it was told, is still that tick.)
    std::snprintf(out, sizeof out, "%.9g", beats);
    return out;
}

/// A number of beats as it is written: a whole one where it is whole.
json beats_value(double beats) {
    if (beats == std::floor(beats))
        return static_cast<std::int64_t>(beats);
    return beats;
}

core::result<void> named(const std::string& name, const char* what) {
    if (!s3::scene_name(name))
        return refuse("'" + name + "' cannot be the name of " + what +
                      ". A name has 1 to 24 lower case letters, digits and '_', and starts with a "
                      "letter, for example fly_by.");
    return {};
}

/// The timeline of the scene `scene`; an error where its script is none of the studio's timelines.
result timeline_of(const project& pack, const std::string& scene) {
    if (auto ok = named(scene, "a scene"); !ok)
        return std::unexpected(ok.error());
    const auto text = pack.read(script_path(scene));
    if (!text)
        return std::unexpected(text.error());
    if (*text && owner_of(**text) == script_owner::studio)
        if (auto timeline = read_timeline_script(**text))
            return std::move(*timeline);
    return refuse("The scene '" + scene + "' has no timeline the studio can change, because " +
                  script_path(scene) +
                  " is not there, was changed by hand or is of another kind. The command "
                  "timeline.new makes a timeline scene.");
}

/// The cues of the pack's cues.json: name -> whether it is music. None where the pack has no file.
core::result<std::vector<std::pair<std::string, bool>>> cues_of(const project& pack) {
    std::vector<std::pair<std::string, bool>> out;
    const auto text = pack.read("cues.json");
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return out;
    const json read = json::parse(**text, nullptr, false, true);
    if (!read.is_object() || !read.contains("cues") || !read["cues"].is_object())
        return refuse("The studio cannot read the pack's cues.json, so it does not know its "
                      "sounds. The command check says what is wrong with it.");
    for (const auto& [name, cue] : read["cues"].items()) {
        const bool control = name.starts_with("control.");
        if (control)
            continue;
        if (cue.is_object() && cue.contains("class") && !cue["class"].is_string())
            return refuse("The studio cannot read the pack's cues.json, because the 'class' of "
                          "the cue '" +
                          name + "' is not text. A class is written as \"class\": \"music\".");
        const bool music = cue.is_object() && cue.value("class", std::string()) != ""
                               ? cue.value("class", std::string()) == "music"
                               : name.starts_with("music.");
        out.emplace_back(name, music);
    }
    return out;
}

// ---- judging -------------------------------------------------------------------------------

/// What a timeline is judged against.
struct world {
    std::string scene;
    s3::set_record set;
    json movements;
    std::vector<std::pair<std::string, bool>> cues;
    games::supply::model_looks looks;
    std::vector<json> particles_before; ///< the clips of particles the scene's script has now
    double length = 0;
};

const json* movement_of(const world& w, const std::string& name, std::int64_t version) {
    for (const auto& m : w.movements)
        if (m["name"] == name && m["version"] == version)
            return &m;
    return nullptr;
}

std::string ids_of_bodies(const world& w) {
    std::string out;
    for (const auto& body : w.set.bodies)
        out += (out.empty() ? "" : ", ") + body.id;
    return out.empty() ? "none" : out;
}

bool has_body(const world& w, const std::string& id) {
    return std::ranges::any_of(w.set.bodies, [&](const auto& b) { return b.id == id; });
}

/// A whole number that a signed one of 64 bits holds.
bool whole(const json& v) {
    return v.is_number_integer() &&
           (!v.is_number_unsigned() ||
            v.get<std::uint64_t>() <=
                static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()));
}

bool three_whole(const json& v) {
    return v.is_array() && v.size() == 3 && std::ranges::all_of(v, whole);
}

/// Refused where `value` is no place a movement can be given.
core::result<void> judge_place(const world& w, const std::string& who, const std::string& key,
                               const json& value) {
    const std::string examples =
        " A place is three whole numbers such as [0, 2400, 0], \"sys.arrival\", or a place found "
        "from a body such as {\"of\": \"sys.second\", \"at\": [0, 900, 0]}.";
    const auto read = s3::read_place(nlohmann::json(value), who, key);
    if (!read)
        return refuse(who + ": '" + key + "' cannot be used as a place." + examples +
                      " The reason is: " + read.error().message + ".");
    if (!read->body.empty() && value.contains("dock") == false && !read->optional &&
        !has_body(w, read->body) && !read->body.starts_with("sys."))
        return refuse(who + ": '" + key + "' is found from a body named '" + read->body +
                      "', which the scene has not. The scene has " + ids_of_bodies(w) + ".");
    return {};
}

core::result<void> judge_params(const world& w, const std::string& who, const json& movement,
                                const json& given) {
    const std::string name = movement["name"];
    for (const auto& [key, value] : given.items()) {
        const auto& params = movement["params"];
        const auto param =
            std::ranges::find_if(params, [&](const json& p) { return p["name"] == key; });
        if (param == params.end()) {
            std::string takes;
            for (const auto& p : params)
                takes += (takes.empty() ? "" : ", ") + p["name"].get<std::string>();
            return refuse(who + ": the movement " + name + " has no value named '" + key +
                          "'. It takes " + (takes.empty() ? "none" : takes) + ".");
        }
        const std::string kind = (*param)["type"];
        if (kind == "number") {
            if (!whole(value))
                return refuse(who + ": '" + key + "' must be a whole number, for example 300.");
            const auto number = value.get<std::int64_t>();
            const bool low = param->contains("min") && number < (*param)["min"].get<std::int64_t>();
            const bool high =
                param->contains("max") && number > (*param)["max"].get<std::int64_t>();
            if (low || high)
                return refuse(who + ": '" + key + "' is " + std::to_string(number) +
                              ", which is out of range. It must be from " +
                              param->value("min", json(std::int64_t{-4000000})).dump() + " to " +
                              param->value("max", json(std::int64_t{4000000})).dump() + ".");
        } else if (kind == "choice") {
            const json& choices = (*param)["choices"];
            if (std::ranges::find(choices, value) == choices.end())
                return refuse(who + ": '" + key + "' must be one of " + choices.dump() + ".");
        } else if (kind == "flag") {
            if (!value.is_boolean())
                return refuse(who + ": '" + key + "' must be true or false.");
        } else if (kind == "body") {
            if (!value.is_string() ||
                (!has_body(w, value) && !value.get<std::string>().starts_with("sys.")))
                return refuse(who + ": '" + key +
                              "' must name a body of the scene. The scene has " + ids_of_bodies(w) +
                              ".");
        } else if (kind == "point") {
            if (!three_whole(value) || !std::ranges::all_of(value, [](const json& n) {
                    const auto at = n.get<std::int64_t>();
                    return at >= -most_point && at <= most_point;
                }))
                return refuse(who + ": '" + key +
                              "' must be three whole numbers from -4194304 to 4194304, such as "
                              "[0, -2400, 600].");
        } else if (auto ok = judge_place(w, who, key, value); !ok) {
            return ok;
        }
    }
    for (const auto& p : movement["params"])
        if (!p.contains("default") && !p.value("optional", false) &&
            !given.contains(p["name"].get<std::string>()))
            return refuse(who + ": the movement " + name + " needs a value for '" +
                          p["name"].get<std::string>() + "'.");
    return {};
}

/// The time in beats a timeline at `tempo` has for `beats`: a quarter of a beat as it is, and one
/// told as near to a whole tick of the game's clock (70 a second) as a person writes it, that tick.
/// None for any other.
std::optional<double> time_of(double beats, double tempo) {
    if (!(beats >= 0 && beats <= most_beats))
        return std::nullopt;
    if (beats * 4 == std::floor(beats * 4))
        return beats;
    const double ticks = beats * 4200 / tempo, nearest = std::round(ticks);
    if (std::abs(ticks - nearest) < 0.01)
        return nearest * tempo / 4200;
    return std::nullopt;
}

bool timed(const json& v, double tempo) {
    return v.is_number() && time_of(v.get<double>(), tempo);
}

/// The keys of a clip that are times in beats.
constexpr const char* time_keys[] = {"at",      "beats",    "over",   "blend",
                                     "fade_in", "fade_out", "timeout"};

/// Puts each time told nearly on a tick on it, so that two of them that are the same are equal.
void settle_times(json& timeline) {
    const json tempo = timeline.value("tempo", json());
    if (!tempo.is_number() || tempo.get<double>() <= 0)
        return; // (refused by the judge)
    const auto settle = [&](json& of, const char* key) {
        if (of.is_object() && of.contains(key) && of[key].is_number())
            if (const auto time = time_of(of[key].get<double>(), tempo.get<double>()))
                of[key] = beats_value(*time);
    };
    const auto settle_clips = [&](json& clips) {
        for (auto& clip : clips)
            for (const char* key : time_keys)
                settle(clip, key);
    };
    settle(timeline, "beats");
    settle_clips(timeline["clips"]);
    for (auto& [name, pattern] : timeline["patterns"].items()) {
        settle(pattern, "beats");
        settle_clips(pattern["clips"]);
    }
}

/// Whether `a` is an earlier time than `b`, and not the same one.
bool before(double a, double b) {
    return a < b && !same_beat(a, b);
}

/// The end of the words that refuse a time.
constexpr const char* how_timed = "to a quarter of a beat or to a whole tick of the game's clock "
                                  "(70 a second) at the scene's tempo";

/// The kinds of clip, with the keys each may have beside `id`, `at` and `kind`.
const std::vector<std::string>* keys_of_kind(const std::string& kind) {
    static const std::map<std::string, std::vector<std::string>> kinds{
        {"move", {"beats", "over", "body", "movement", "version", "params"}},
        {"camera", {"camera", "blend"}},
        {"camera_move", {"beats", "movement", "version", "params"}},
        {"cockpit", {"cockpit", "hud"}},
        {"sound", {"beats", "cue", "fade_in", "fade_out", "row"}},
        {"music", {"beats", "cue", "fade_in", "fade_out", "row"}},
        {"words", {"beats", "text", "speaker"}},
        {"choice", {"answers", "default", "words", "speaker", "name", "timeout"}},
        {"fade", {"beats", "fade", "to"}},
        {"values", {"beats", "cockpit", "body", "values"}},
        {"glow", {"beats", "body", "level"}},
        {"light", {"beats", "body", "light", "level", "fade_in", "fade_out"}},
        {"particles", {"beats", "body", "emitter", "level"}},
        {"end", {}},
        {"drive", {"beats", "level", "ease", "along"}},
        {"blow", {"body", "weapon", "result", "from", "damage"}},
        {"blast", {"body"}},
        {"shake", {"beats", "amount"}},
        {"pattern", {"pattern"}}};
    const auto found = kinds.find(kind);
    return found == kinds.end() ? nullptr : &found->second;
}

core::result<void> judge_body(const world& w, const std::string& who, const json& clip,
                              const char* key) {
    const std::string body = clip.value(key, std::string());
    if (!has_body(w, body) && !body.starts_with("sys."))
        return refuse(who + ": the scene has no body named '" + body + "'. It has " +
                      ids_of_bodies(w) + ".");
    return {};
}

core::result<void> judge_cockpit(const world& w, const std::string& who, const json& clip) {
    const std::string cockpit = clip.value("cockpit", std::string());
    std::string have;
    for (const auto& c : w.set.cockpits) {
        if (c.id == cockpit)
            return {};
        have += (have.empty() ? "" : ", ") + c.id;
    }
    return refuse(who + ": the scene has no cockpit named '" + cockpit + "'. " +
                  (have.empty() ? "Its set file has none; add one under \"cockpits\"."
                                : "It has " + have + "."));
}

core::result<void> judge_word(const std::string& who, const json& clip, const char* key,
                              std::initializer_list<std::string_view> words) {
    if (!clip.contains(key))
        return {};
    std::string list;
    for (const std::string_view word : words) {
        if (clip[key].is_string() && clip[key].get<std::string>() == word)
            return {};
        list += (list.empty() ? "\"" : ", \"") + std::string(word) + "\"";
    }
    return refuse(who + ": '" + key + "' must be one of " + list + ".");
}

core::result<void> judge_whole(const std::string& who, const json& value, const std::string& key,
                               std::int64_t least, std::int64_t most) {
    if (whole(value) && value.get<std::int64_t>() >= least && value.get<std::int64_t>() <= most)
        return {};
    return refuse(who + ": '" + key + "' must be a whole number from " + std::to_string(least) +
                  " to " + std::to_string(most) + ".");
}

core::result<void> judge_text(const std::string& who, const json& clip, const char* key,
                              bool needed) {
    if (!clip.contains(key) && !needed)
        return {};
    if (!clip.contains(key) || !clip[key].is_string() || clip[key].get<std::string>().empty() ||
        clip[key].get<std::string>().size() > 2000)
        return refuse(who + ": '" + key + "' must be words, from 1 to 2000 letters.");
    return {};
}

/// The kinds of the keys of a clip that are read as text or as whole numbers, judged before
/// anything reads them.
core::result<void> judge_types(const std::string& who, const json& clip) {
    constexpr std::pair<const char*, const char*> texts[] = {
        {"kind", "move"},       {"pattern", "leave"},
        {"body", "tug"},        {"movement", "starspeed.fly_to"},
        {"camera", "wide"},     {"cockpit", "seat"},
        {"cue", "music.title"}, {"from", "tug"},
        {"along", "tug"},       {"light", "work"}};
    for (const auto& [key, example] : texts)
        if (clip.contains(key) && !clip[key].is_string())
            return refuse(who + ": '" + key + "' must be text, for example \"" + key + "\": \"" +
                          example + "\".");
    if (clip.contains("version"))
        if (auto ok = judge_whole(who, clip["version"], "version", 1, 1000000); !ok)
            return ok;
    if (clip.contains("row"))
        if (auto ok = judge_whole(who, clip["row"], "row", 1, 32); !ok)
            return ok;
    return {};
}

/// The compass a "values" clip gives a cockpit.
core::result<void> judge_compass(const std::string& who, const json& value) {
    const auto wrong = [&](const std::string& why) {
        return refuse(who + ": " + why +
                      " A compass is false, or an object such as {\"bearing\": 0, "
                      "\"elevation\": 0, \"name\": \"Harbour\", \"in_sight\": true}, where "
                      "\"from_arg\": \"to\" may stand in place of the name.");
    };
    if (!value.is_object() || value.contains("name") == value.contains("from_arg"))
        return wrong("'compass' needs either a 'name' or a 'from_arg'.");
    for (const auto& [key, held] : value.items()) {
        if (key == "name" || key == "from_arg") {
            if (!held.is_string() || held.get<std::string>().empty() ||
                held.get<std::string>().size() > 200)
                return wrong("the compass's '" + key + "' must be text of 1 to 200 letters.");
        } else if (key == "bearing" || key == "elevation") {
            const std::int64_t most = key == "bearing" ? 360 : 90;
            if (!whole(held) || held.get<std::int64_t>() < -most || held.get<std::int64_t>() > most)
                return wrong("the compass's '" + key + "' must be a whole number from " +
                             std::to_string(-most) + " to " + std::to_string(most) + ".");
        } else if (key == "in_sight") {
            if (!held.is_boolean())
                return wrong("the compass's 'in_sight' must be true or false.");
        } else {
            return wrong("a compass has nothing named '" + key + "'.");
        }
    }
    return {};
}

/// What a "values" clip gives a cockpit's instruments, or a body.
core::result<void> judge_values(const world& w, const std::string& who, const json& clip) {
    const json values = clip.value("values", json::object());
    if (!values.is_object() || values.empty())
        return refuse(who + ": 'values' must be an object such as {\"speed\": 40}.");
    if (clip.contains("body") == clip.contains("cockpit"))
        return refuse(who + ": a values clip is for a 'cockpit' or for a 'body', one of the two.");
    if (clip.contains("body")) {
        if (auto ok = judge_body(w, who, clip, "body"); !ok)
            return ok;
        for (const auto& [key, value] : values.items()) {
            if (key == "lights") {
                if (auto ok = judge_whole(who, value, key, 0, 255); !ok)
                    return ok;
            } else if (key != "shown") {
                return refuse(who + ": a body has no value named '" + key +
                              "'. It takes lights and shown.");
            } else if (!value.is_boolean()) {
                return refuse(who + ": 'shown' must be true or false.");
            }
        }
        return {};
    }
    if (auto ok = judge_cockpit(w, who, clip); !ok)
        return ok;
    constexpr std::int64_t most = 2147483647;
    for (const auto& [key, value] : values.items()) {
        core::result<void> ok{};
        const bool none = value.is_boolean() && !value.get<bool>();
        if (key == "speed" || key == "throttle" || key == "fuel" || key == "missiles" ||
            key == "gun_wait")
            ok = judge_whole(who, value, key, -most - 1, most);
        else if (key == "hull" || key == "target_hull" || key == "charge")
            ok = judge_whole(who, value, key, 0, 100);
        else if (key == "shields")
            ok = value.is_array() && value.size() == 2 && whole(value[0]) && whole(value[1])
                     ? core::result<void>{}
                     : refuse(who + ": 'shields' must be two whole numbers, such as [80, 100].");
        else if (key == "flight_path")
            ok = none || three_whole(value)
                     ? core::result<void>{}
                     : refuse(who + ": 'flight_path' must be three whole numbers, or false.");
        else if (key == "lamps")
            ok = none || (value.is_array() &&
                          std::ranges::all_of(value, [](const json& v) { return v.is_boolean(); }))
                     ? core::result<void>{}
                     : refuse(who + ": 'lamps' must be a list of true and false, or false.");
        else if (key == "label_dim")
            ok = value.is_boolean() ? core::result<void>{}
                                    : refuse(who + ": 'label_dim' must be true or false.");
        else if (key == "message" || key == "label" || key == "target")
            ok = value.is_string() || none
                     ? core::result<void>{}
                     : refuse(who + ": '" + key + "' must be words, or false.");
        else if (key == "compass")
            ok = none ? core::result<void>{} : judge_compass(who, value);
        else
            ok = refuse(who + ": a cockpit has no value named '" + key +
                        "'. It takes speed, throttle, hull, shields, fuel, missiles, gun_wait, "
                        "target, target_hull, message, lamps, charge, flight_path, label, "
                        "label_dim and compass.");
        if (!ok)
            return ok;
    }
    return {};
}

/// The lamp a "light" clip is for, how bright it is to be, and its fades.
core::result<void> judge_lamp(const world& w, const std::string& who, const json& clip,
                              double beats) {
    const std::string body = clip.value("body", std::string());
    const auto found =
        std::ranges::find_if(w.set.bodies, [&](const auto& b) { return b.id == body; });
    if (found == w.set.bodies.end())
        return refuse(who + ": the scene has no body named '" + body + "' with lights. It has " +
                      ids_of_bodies(w) + ".");
    const std::string model = found->set + ":" + found->entry;
    const auto* const lamps = games::supply::look_of(w.looks.lamps, model);
    if (!lamps || lamps->empty())
        return refuse(who + ": the body '" + body + "' has no lights, because its model " + model +
                      " has none. The command light.add puts one on the model.");
    const std::string light = clip.value("light", std::string());
    std::string have;
    for (const auto& lamp : *lamps)
        have += (have.empty() ? "" : ", ") + lamp.id;
    if (std::ranges::none_of(*lamps, [&](const auto& lamp) { return lamp.id == light; }))
        return refuse(who + ": the body '" + body + "' has no light named '" + light +
                      "'. Its lights are " + have + ".");
    if (auto ok = judge_whole(who, clip.value("level", json()), "level", 0, 100); !ok)
        return ok;
    const double fades = clip.value("fade_in", 0.0) + clip.value("fade_out", 0.0);
    if (clip.contains("beats") ? before(beats, fades) : clip.contains("fade_out"))
        return refuse(who + ": its fades must fit in 'beats', and a fade out needs 'beats', "
                            "which says when the light is again as it was before.");
    return {};
}

/// The emitter a "particles" clip is for, and how strongly it is to run.
core::result<void> judge_emitter(const world& w, const std::string& who, const json& clip) {
    // (One that was there before is left: a scene written by hand, or before the studio looked at
    // these, can then be put right a clip at a time.)
    if (std::ranges::find(w.particles_before, clip) != w.particles_before.end())
        return {};
    const std::string body = clip.value("body", std::string());
    const auto found =
        std::ranges::find_if(w.set.bodies, [&](const auto& b) { return b.id == body; });
    if (found == w.set.bodies.end())
        return refuse(who + ": the scene has no body named '" + body +
                      "' that gives particles off. It has " + ids_of_bodies(w) + ".");
    const std::string model = found->set + ":" + found->entry;
    const auto* const emitters = games::supply::look_of(w.looks.emitters, model);
    if (!emitters || emitters->empty())
        return refuse(who + ": the body '" + body + "' gives no particles off, because its model " +
                      model + " has no emitters. The command emitter.add puts one on the model.");
    std::string have;
    for (const auto& one : *emitters)
        have += (have.empty() ? "" : ", ") + one.id;
    if (!clip.contains("emitter") || !clip["emitter"].is_string())
        return refuse(who + ": 'emitter' must name an emitter of the body's model, for example \"" +
                      emitters->front().id + "\". The emitters of '" + body + "' are " + have +
                      ".");
    const std::string emitter = clip["emitter"].get<std::string>();
    if (std::ranges::none_of(*emitters, [&](const auto& one) { return one.id == emitter; }))
        return refuse(who + ": the body '" + body + "' has no emitter named '" + emitter +
                      "'. Its emitters are " + have + ".");
    return judge_whole(who, clip.value("level", json()), "level", 0, 100);
}

/// The longest name and note of a clip, in letters.
constexpr std::size_t most_title = 60, most_note = 500;

/// The letters of a text, whatever bytes each takes.
std::size_t letters(const std::string& text) {
    return static_cast<std::size_t>(std::ranges::count_if(
        text, [](char c) { return (static_cast<unsigned char>(c) & 0xc0) != 0x80; }));
}

/// A clip's own name and note, which any kind may have.
core::result<void> judge_titles(const std::string& who, const json& clip) {
    for (const auto& [key, most, example] :
         {std::tuple{"title", most_title, "Her right flank"},
          std::tuple{"note", most_note, "Slow down before the airlock."}})
        if (clip.contains(key) && (!clip[key].is_string() || clip[key].get<std::string>().empty() ||
                                   letters(clip[key].get<std::string>()) > most))
            return refuse(who + ": '" + key + "' must be text of 1 to " + std::to_string(most) +
                          " letters, for example \"" + key + "\": \"" + example +
                          "\". To take it away, set it to null.");
    return {};
}

/// The arguments a clip is played for: {"arg": name, "is" or "is_not": value}.
core::result<void> judge_when(const std::string& who, const json& clip) {
    if (!clip.contains("when"))
        return {};
    const json& when = clip["when"];
    const auto value = [&](const char* key) {
        return when.contains(key) &&
               (when[key].is_boolean() || when[key].is_string() || whole(when[key]));
    };
    if (!when.is_object() || when.size() != 2 || !when.contains("arg") ||
        !when["arg"].is_string() || when["arg"] == "" || value("is") == value("is_not"))
        return refuse(who + ": 'when' must name an argument of the scene and one value it is or "
                            "is not (true, false, text or a whole number), for example "
                            "{\"arg\": \"replaced\", \"is\": true} or {\"arg\": \"outcome\", "
                            "\"is_not\": \"cast_off\"}.");
    return {};
}

/// Whether two clips are never both played, by their 'when'.
bool exclusive(const json& a, const json& b) {
    if (!a.contains("when") || !b.contains("when") || a["when"]["arg"] != b["when"]["arg"])
        return false;
    const json &x = a["when"], &y = b["when"];
    if (x.contains("is") && y.contains("is"))
        return x["is"] != y["is"];
    if (x.contains("is"))
        return y["is_not"] == x["is"];
    return y.contains("is") && x["is_not"] == y["is"];
}

/// One clip, within `length` beats (`inside`: a pattern's, which holds no pattern).
core::result<void> judge_clip(const world& w, const json& timeline, const json& clip, double length,
                              bool inside) {
    const double tempo = timeline["tempo"].get<double>();
    const std::string who = "Clip " + std::to_string(clip.value("id", std::int64_t{0}));
    if (auto ok = judge_types(who, clip); !ok)
        return ok;
    const std::string kind = clip.value("kind", std::string());
    const auto* const keys = keys_of_kind(kind);
    if (!keys || (inside && kind == "pattern"))
        return refuse(who + ": '" + kind +
                      "' is not a kind of clip here. The kinds are move, camera, camera_move, "
                      "cockpit, sound, music, words, choice, fade, values, glow, light, particles, "
                      "drive, blow, blast, shake, end and, outside a pattern, pattern.");
    for (const auto& [key, value] : clip.items())
        if (key != "id" && key != "at" && key != "kind" && key != "title" && key != "note" &&
            (key != "when" || kind == "pattern") && std::ranges::find(*keys, key) == keys->end()) {
            std::string takes = "id, at, kind, title, note";
            if (kind != "pattern")
                takes += ", when";
            for (const auto& one : *keys)
                takes += ", " + one;
            return refuse(who + ": a " + kind + " clip has no '" + key +
                          "'. The keys it takes are these: " + takes + ".");
        }
    if (auto ok = judge_titles(who, clip); !ok)
        return ok;
    if (auto ok = judge_when(who, clip); !ok)
        return ok;
    if (!clip.contains("at") || !timed(clip["at"], tempo))
        return refuse(who + ": 'at' must be a time in beats from 0, " + how_timed +
                      ", such as 4 or 2.25.");
    const double at = clip["at"].get<double>();
    // (How long it lasts may also be what is left to a quarter of a beat from a start on a tick.)
    const auto ends_on_time = [&](const std::string& key) {
        return key == "beats" && clip[key].is_number() && clip[key].get<double>() > 0 &&
               timed(json(at + clip[key].get<double>()), tempo);
    };
    for (const char* key : time_keys)
        if (clip.contains(key) && !timed(clip[key], tempo) && !ends_on_time(key))
            return refuse(who + ": '" + key + "' must be a number of beats, " + how_timed +
                          ", such as 4 or 0.5.");
    double beats = clip.value("beats", 0.0);
    if (kind == "pattern") {
        const std::string name = clip.value("pattern", std::string());
        if (!timeline["patterns"].contains(name))
            return refuse(who + ": the timeline has no pattern named '" + name + "'.");
        beats = timeline["patterns"][name]["beats"].get<double>();
    }
    // (A movement may be cut off by the end.)
    const bool moves = kind == "move" || kind == "camera_move";
    if (clip.contains("over") && clip["over"].get<double>() <= beats)
        return refuse(who + ": a movement that is cut short must take longer than the clip "
                            "lasts, so 'over' must be more than 'beats', for example 6 beside 5. "
                            "In the window, give 'Movement takes' more beats or untick 'Cut the "
                            "movement short'.");
    const double end = at + beats;
    if ((!moves && end > length && !same_beat(end, length)) || at >= length)
        return refuse(who + " would end at beat " + beats_text(at + beats) + ", after the " +
                      (inside ? "pattern" : "scene") + " ends at beat " + beats_text(length) +
                      ". Move or shorten it, or make the " + (inside ? "pattern" : "scene") +
                      " longer.");
    if ((moves || kind == "fade" || kind == "shake") && beats <= 0)
        return refuse(who + ": a " + kind + " clip needs 'beats', how long it lasts, such as 4.");
    if (moves) {
        const bool camera = kind == "camera_move";
        const std::string body = clip.value("body", std::string());
        if (!camera && !has_body(w, body))
            return refuse(who + ": the scene has no body named '" + body + "' to move. It has " +
                          ids_of_bodies(w) + ".");
        const std::string name = clip.value("movement", std::string());
        const auto version = clip.value("version", std::int64_t{1});
        const json* const movement = movement_of(w, name, version);
        if (!movement)
            return refuse(who + ": there is no movement named '" + name + "' of version " +
                          std::to_string(version) +
                          ". The command movement.list lists the movements.");
        if (((*movement)["moves"] == "camera") != camera)
            return refuse(who + ": the movement " + name +
                          (camera ? " moves a body, so it goes in a move clip, not in a "
                                    "camera_move clip."
                                  : " moves the camera, so it goes in a camera_move clip, which "
                                    "has no body."));
        const json params = clip.value("params", json::object());
        if (!params.is_object())
            return refuse(who + ": 'params' must be an object, such as {\"to\": [0, 0, 0]}.");
        return judge_params(w, who, *movement, params);
    }
    if (kind == "camera") {
        const std::string camera = clip.value("camera", std::string());
        std::string cameras;
        for (const auto& c : w.set.cameras) {
            if (c.id == camera)
                return {};
            cameras += (cameras.empty() ? "" : ", ") + c.id;
        }
        return refuse(who + ": the scene has no camera named '" + camera + "'. It has " +
                      (cameras.empty() ? "none" : cameras) + ".");
    }
    if (kind == "cockpit") {
        if (auto ok = judge_word(who, clip, "hud", {"layout", "plain", "none"}); !ok)
            return ok;
        return judge_cockpit(w, who, clip);
    }
    if (kind == "words") {
        if (auto ok = judge_text(who, clip, "text", true); !ok)
            return ok;
        return judge_text(who, clip, "speaker", false);
    }
    if (kind == "choice") {
        const json answers = clip.value("answers", json::array());
        if (!answers.is_array() || answers.empty() || answers.size() > 64 ||
            !std::ranges::all_of(answers, [](const json& a) {
                return a.is_string() && !a.get<std::string>().empty() &&
                       a.get<std::string>().size() <= 2000;
            }))
            return refuse(who + ": 'answers' must be a list of 1 to 64 answers, such as "
                                "[\"Yes\", \"No\"].");
        if (auto ok = judge_whole(who, clip.value("default", json()), "default", 1,
                                  static_cast<std::int64_t>(answers.size()));
            !ok)
            return ok;
        for (const char* key : {"words", "speaker"})
            if (auto ok = judge_text(who, clip, key, false); !ok)
                return ok;
        if (clip.contains("name") &&
            (!clip["name"].is_string() || !s3::scene_name(clip["name"].get<std::string>())))
            return refuse(who + ": 'name' must be 1 to 24 lower case letters, digits and '_', "
                                "starting with a letter.");
        return {};
    }
    if (kind == "fade") {
        if (auto ok = judge_word(who, clip, "fade", {"in", "out"}); !ok)
            return ok;
        return judge_word(who, clip, "to", {"black", "white"});
    }
    if (kind == "values")
        return judge_values(w, who, clip);
    if (kind == "glow") {
        if (auto ok = judge_body(w, who, clip, "body"); !ok)
            return ok;
        return judge_whole(who, clip.value("level", json()), "level", 0, 100);
    }
    if (kind == "light")
        return judge_lamp(w, who, clip, beats);
    if (kind == "particles")
        return judge_emitter(w, who, clip);
    if (kind == "drive") {
        if (auto ok = judge_word(who, clip, "ease", {"linear", "in", "out", "in_out"}); !ok)
            return ok;
        if (clip.contains("along"))
            if (auto ok = judge_body(w, who, clip, "along"); !ok)
                return ok;
        return judge_whole(who, clip.value("level", json()), "level", 0, 100);
    }
    if (kind == "blow") {
        if (auto ok = judge_body(w, who, clip, "body"); !ok)
            return ok;
        if (clip.contains("from"))
            if (auto ok = judge_body(w, who, clip, "from"); !ok)
                return ok;
        if (auto ok = judge_word(who, clip, "weapon", {"bolt", "missile", "ram", "beam", "ray"});
            !ok)
            return ok;
        if (clip.contains("damage"))
            if (auto ok = judge_whole(who, clip["damage"], "damage", 0, 1000000); !ok)
                return ok;
        return judge_word(who, clip, "result", {"hull", "shield", "turned"});
    }
    if (kind == "blast")
        return judge_body(w, who, clip, "body");
    if (kind == "shake")
        return judge_whole(who, clip.value("amount", json()), "amount", 0, 256);
    if (kind == "sound" || kind == "music") {
        const std::string cue = clip.value("cue", std::string());
        const bool music = kind == "music";
        const auto found = std::ranges::find(w.cues, std::pair{cue, music});
        if (found == w.cues.end()) {
            std::string have;
            int listed = 0;
            for (const auto& [name, is_music] : w.cues)
                if (is_music == music && listed++ < 8)
                    have += (have.empty() ? "" : ", ") + name;
            if (have.empty())
                return refuse(who + ": the pack has no " + (music ? "music" : "sound effects") +
                              ". Its cues.json names them.");
            return refuse(who + ": the pack has no " + (music ? "music" : "sound effect") +
                          " named '" + cue + "'. It has, for example, " + have +
                          ". The command sound.list lists them all.");
        }
        const double fades = clip.value("fade_in", 0.0) + clip.value("fade_out", 0.0);
        if (clip.contains("beats") ? fades > beats : clip.value("fade_out", 0.0) > 0)
            return refuse(who + ": its fades must fit in 'beats', and a fade out needs 'beats', "
                                "which says where the sound ends.");
    }
    return {};
}

/// The clips of the timeline with those of its patterns in their places.
std::vector<json> expanded(const json& timeline) {
    std::vector<json> out;
    for (const auto& clip : timeline["clips"]) {
        if (clip.value("kind", std::string()) != "pattern") {
            out.push_back(clip);
            continue;
        }
        const auto& pattern = timeline["patterns"][clip.value("pattern", std::string())];
        for (json inner : pattern["clips"]) {
            inner["at"] = beats_value(clip["at"].get<double>() + inner["at"].get<double>());
            out.push_back(std::move(inner));
        }
    }
    return out;
}

/// Nothing does two things at once: a body two movements, the music two tunes, two cuts at once.
core::result<void> judge_overlaps(const json& timeline) {
    const auto clips = expanded(timeline);
    // (A cut may start where a camera movement does, which then takes the camera; none may fall
    // inside one.)
    for (const auto& moving : clips) {
        if (moving["kind"] != "camera_move")
            continue;
        const double from = moving["at"].get<double>(), to = from + moving.value("beats", 0.0);
        for (const auto& cut : clips)
            if (const std::string kind = cut["kind"]; kind == "camera" || kind == "cockpit") {
                const double at = cut["at"].get<double>();
                if (before(from, at) && before(at, to) && !exclusive(moving, cut))
                    return refuse("At beat " + beats_text(at) +
                                  " a camera would be cut to in the middle of a camera movement "
                                  "(clips " +
                                  std::to_string(moving.value("id", std::int64_t{0})) + " and " +
                                  std::to_string(cut.value("id", std::int64_t{0})) +
                                  "). Move or shorten one of them.");
            }
    }
    for (std::size_t i = 0; i < clips.size(); ++i)
        for (std::size_t j = i + 1; j < clips.size(); ++j) {
            const json &a = clips[i], &b = clips[j];
            const auto kind_of = [](const json& c) {
                const std::string k = c["kind"];
                return k == "cockpit" ? std::string("camera") : k;
            };
            const std::string kind = kind_of(a);
            if (kind_of(b) != kind || exclusive(a, b))
                continue;
            const double from = a["at"].get<double>(), other = b["at"].get<double>();
            // (A light that stays as the clip sets it changes for its fade alone.)
            const auto lasts = [&](const json& c) {
                return kind == "light" && !c.contains("beats") ? c.value("fade_in", 0.0)
                                                               : c.value("beats", 0.0);
            };
            const double to = from + lasts(a), end = other + lasts(b);
            const bool across = before(from, end) && before(other, to),
                       together = same_beat(from, other);
            // (A glow or a drive set at once is what one that starts with it changes from.)
            const bool begins = together && a.contains("beats") != b.contains("beats");
            std::string why;
            if (kind == "move" && a["body"] == b["body"] && across)
                why = "the body '" + a["body"].get<std::string>() + "' would make two movements";
            else if (kind == "music" && (across || together))
                why = "two tunes would play";
            else if (kind == "camera" && together)
                why = "two cameras would be cut to";
            else if (kind == "camera_move" && across)
                why = "the camera would make two movements";
            else if (kind == "words" && (across || together))
                why = "two lines of words would be up";
            else if (kind == "fade" && (across || together))
                why = "the picture would make two fades";
            else if (kind == "glow" && a["body"] == b["body"] && !begins && (across || together))
                why = "the body '" + a["body"].get<std::string>() + "' would have two glows";
            else if (kind == "light" && a["body"] == b["body"] && a["light"] == b["light"] &&
                     (across || together))
                why = "the light '" + a["light"].get<std::string>() + "' of the body '" +
                      a["body"].get<std::string>() + "' would do two things";
            else if (kind == "particles" && a["body"] == b["body"] &&
                     a["emitter"] == b["emitter"] && !begins && (across || together))
                why = "the emitter '" + a["emitter"].get<std::string>() + "' of the body '" +
                      a["body"].get<std::string>() + "' would have two levels";
            else if (kind == "drive" && !begins && (across || together))
                why = "the drive would do two things";
            if (!why.empty())
                return refuse("At beat " + beats_text(std::max(from, other)) + " " + why +
                              " at once (clips " + std::to_string(a.value("id", std::int64_t{0})) +
                              " and " + std::to_string(b.value("id", std::int64_t{0})) +
                              "). Move or shorten one of them.");
        }
    return {};
}

result set_text_of(const project& pack, const std::string& scene, world& w) {
    const std::string path = s3::set_path(scene);
    const auto text = text_of(pack, path);
    if (!text)
        return std::unexpected(text.error());
    auto set = s3::read_set(*text, path);
    if (!set)
        return std::unexpected(set.error());
    w.set = std::move(*set);
    return json();
}

core::result<world> world_of(const project& pack, const std::string& scene) {
    world w;
    w.scene = scene;
    if (auto ok = set_text_of(pack, scene, w); !ok)
        return std::unexpected(ok.error());
    auto movements = movement_list(pack);
    if (!movements)
        return std::unexpected(movements.error());
    w.movements = std::move(*movements);
    auto cues = cues_of(pack);
    if (!cues)
        return std::unexpected(cues.error());
    w.cues = std::move(*cues);
    auto looks = looks_of(pack);
    if (!looks)
        return std::unexpected(looks.error());
    w.looks = std::move(*looks);
    if (const auto script = pack.read(script_path(scene)); script && *script)
        if (const auto now = read_timeline_script(**script)) {
            const auto look = [&](const json& clips) {
                for (const auto& clip : clips)
                    if (clip.is_object() && clip.value("kind", json()) == "particles")
                        w.particles_before.push_back(clip);
            };
            look((*now)["clips"]);
            for (const auto& [name, pattern] : (*now)["patterns"].items())
                look(pattern["clips"]);
        }
    return w;
}

core::result<void> judge_timeline(const world& w, const json& timeline) {
    const auto& tempo = timeline["tempo"];
    if (!tempo.is_number_integer() || tempo.get<std::int64_t>() < 30 ||
        tempo.get<std::int64_t>() > 300)
        return refuse("The tempo must be a whole number of beats a minute from 30 to 300, such as "
                      "120.");
    const auto& length = timeline["beats"];
    const double pace = tempo.get<double>();
    if (!timed(length, pace) || length.get<double>() <= 0)
        return refuse(std::string("The scene's length must be a number of beats above 0 and at "
                                  "most 4000, ") +
                      how_timed + ", such as 20.");
    if (timeline.contains("walk_args")) {
        const json& walk = timeline["walk_args"];
        if (!walk.is_array() || walk.empty() || walk.size() > 16 ||
            !std::ranges::all_of(walk,
                                 [](const json& one) { return one.is_object() && !one.empty(); }))
            return refuse("'walk_args' must be a list of 1 to 16 sets of arguments for the pack's "
                          "check to play the scene with, each with one argument or more, such as "
                          "[{\"replaced\": false}, "
                          "{\"replaced\": true}].");
    }
    // (Before the clips: one that places a pattern reads how long that is.)
    for (const auto& [name, pattern] : timeline["patterns"].items()) {
        if (auto ok = named(name, "a pattern"); !ok)
            return ok;
        if (!timed(pattern["beats"], pace) || pattern["beats"].get<double>() <= 0)
            return refuse("The pattern '" + name +
                          "' needs a length in beats above 0 and at most "
                          "4000, " +
                          how_timed + ", such as 4.");
    }
    for (const auto& clip : timeline["clips"])
        if (auto ok = judge_clip(w, timeline, clip, length.get<double>(), false); !ok)
            return ok;
    for (const auto& [name, pattern] : timeline["patterns"].items()) {
        for (const auto& clip : pattern["clips"])
            if (auto ok = judge_clip(w, timeline, clip, pattern["beats"].get<double>(), true); !ok)
                return ok;
    }
    return judge_overlaps(timeline);
}

/// The script of the timeline; refused where the studio could not read it back as it is, which
/// would leave a scene it can no longer change.
core::result<std::string> script_of(const std::string& scene, const json& timeline) {
    std::string script = timeline_script(scene, timeline);
    const auto read = read_timeline_script(script);
    if (!read || nlohmann::json(*read) != nlohmann::json(timeline))
        return refuse("The timeline was not changed, because the studio could not read the "
                      "script back as it was given. A timeline holds text, whole numbers, "
                      "beats such as 2.25, true and false, in lists and objects a few deep, with "
                      "no empty key and no null.");
    return script;
}

/// Holds the timeline as the scene's script, after it is judged.
result hold_timeline(studio_session& on, const std::string& command, const std::string& scene,
                     json timeline) {
    settle_times(timeline);
    const auto w = world_of(on.pack, scene);
    if (!w)
        return std::unexpected(w.error());
    if (auto ok = judge_timeline(*w, timeline); !ok)
        return std::unexpected(ok.error());
    auto script = script_of(scene, timeline);
    if (!script)
        return std::unexpected(script.error());
    return hold(on, command, {{script_path(scene), std::move(*script)}});
}

std::int64_t next_id(const json& timeline) {
    std::int64_t top = 0;
    const auto look = [&](const json& clips) {
        for (const auto& clip : clips)
            top = std::max(top, clip.value("id", std::int64_t{0}));
    };
    look(timeline["clips"]);
    for (const auto& [name, pattern] : timeline["patterns"].items())
        look(pattern["clips"]);
    return top + 1;
}

/// The clips of the pattern `name`, or the playlist's where `name` is empty.
core::result<json*> clips_of(json& timeline, const std::string& name) {
    if (name.empty())
        return &timeline["clips"];
    if (!timeline["patterns"].contains(name))
        return refuse("The timeline has no pattern named '" + name +
                      "'. The command timeline.show lists its patterns.");
    return &timeline["patterns"][name]["clips"];
}

/// The clip `id`, wherever it is: its list and its place in it.
core::result<std::pair<json*, std::size_t>> find_clip(json& timeline, std::int64_t id) {
    const auto in = [&](json& clips) -> std::optional<std::size_t> {
        for (std::size_t i = 0; i < clips.size(); ++i)
            if (clips[i].value("id", std::int64_t{0}) == id)
                return i;
        return std::nullopt;
    };
    if (const auto at = in(timeline["clips"]))
        return std::pair{&timeline["clips"], *at};
    for (auto& [name, pattern] : timeline["patterns"].items())
        if (const auto at = in(pattern["clips"]))
            return std::pair{&pattern["clips"], *at};
    return refuse("The timeline has no clip " + std::to_string(id) +
                  ". The command timeline.show lists its clips.");
}

/// A clip as it is written: its keys in one order, whole beats as whole numbers.
json tidy(const json& clip) {
    json out = json::object();
    for (const char* key :
         {"id",      "at",      "beats",    "over",    "kind",    "title",    "note",
          "when",    "body",    "movement", "version", "params",  "camera",   "blend",
          "cockpit", "hud",     "cue",      "light",   "fade_in", "fade_out", "row",
          "text",    "speaker", "words",    "answers", "default", "name",     "timeout",
          "fade",    "to",      "values",   "level",   "ease",    "along",    "weapon",
          "result",  "from",    "damage",   "amount",  "pattern", "emitter"})
        if (clip.contains(key) && !clip[key].is_null()) {
            const json& v = clip[key];
            const std::string_view name = key;
            const bool beats = std::ranges::find(time_keys, name) != std::end(time_keys);
            out[key] = beats && v.is_number() ? beats_value(v.get<double>()) : v;
        }
    // (What is not one of these is kept, so that the judge names it.)
    for (const auto& [key, value] : clip.items())
        if (!out.contains(key) && !value.is_null())
            out[key] = value;
    return out;
}

/// The first row of sounds with nothing at the time of `clip`.
std::int64_t free_row(const json& clips, const json& clip) {
    const auto number = [](const json& of, const char* key, double fallback) {
        return of.contains(key) && of[key].is_number() ? of[key].get<double>() : fallback;
    };
    const double at = number(clip, "at", 0), end = at + std::max(number(clip, "beats", 1), 0.25);
    for (std::int64_t row = 1;; ++row)
        if (std::ranges::none_of(clips, [&](const json& other) {
                const double from = number(other, "at", 0);
                return other.value("kind", std::string()) == "sound" &&
                       number(other, "row", 1) == static_cast<double>(row) && from < end &&
                       at < from + number(other, "beats", 1);
            }))
            return row;
}

// ---- timelines another program made ----------------------------------------------------------

/// The fingerprint of the timeline and its scene's set file: of their values, not their layout.
core::result<std::string> print_of(const project& pack, const std::string& scene, json timeline) {
    const auto text = text_of(pack, s3::set_path(scene));
    if (!text)
        return std::unexpected(text.error());
    const auto set = nlohmann::json::parse(*text, nullptr, false);
    timeline.erase("made_print");
    const std::string whole = nlohmann::json(timeline).dump() + "\n" + set.dump();
    return core::sha256_hex(
        std::span(reinterpret_cast<const std::uint8_t*>(whole.data()), whole.size()));
}

/// Whether the timeline or its set file is no longer as the program that made it left it.
core::result<bool> edited_since_made(const project& pack, const std::string& scene,
                                     const json& timeline) {
    const auto print = print_of(pack, scene, timeline);
    if (!print)
        return std::unexpected(print.error());
    return timeline.value("made_print", json()) != json(*print);
}

/// Whether timeline.new may start the scene `scene`, whose script is there, over for the program
/// `made_by`: what a person did to it since is given up only where `replace` says so.
core::result<void> may_make_again(const project& pack, const std::string& scene,
                                  const std::string& made_by, bool replace) {
    const auto timeline = timeline_of(pack, scene);
    if (!timeline)
        return std::unexpected(timeline.error());
    if (replace)
        return {};
    const std::string script = script_path(scene);
    if (timeline->value("made_by", std::string()) != made_by)
        return refuse(
            "The pack already has " + script + ", and " + made_by +
            " did not make it. Nothing was changed. Choose another name for the scene, or "
            "give replace=true to put a new timeline in its place.");
    const auto edited = edited_since_made(pack, scene, *timeline);
    if (!edited)
        return std::unexpected(edited.error());
    if (*edited)
        return refuse("The scene '" + scene + "' was changed after " + made_by + " made it, in " +
                      script + " or " + s3::set_path(scene) +
                      ". Nothing was changed, so that those changes are kept. Give replace=true to "
                      "lose them and make the scene again, or make it under another name to "
                      "compare the two.");
    return {};
}

// ---- the commands ----------------------------------------------------------------------------

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

const char* const new_set =
    "{\n  \"format\": 1,\n  \"sky\": {\"stars\": true, \"dust\": true},\n  \"bodies\": [],\n"
    "  \"cameras\": {\n    \"wide\": {\"at\": [0, -3600, 600], \"look_at\": [0, 0, 0], \"fov\": "
    "50}\n"
    "  }\n}\n";

result new_timeline(studio_session& on, const std::string& command, const json& args) {
    const std::string scene = text_arg(args, "scene"), from = text_arg(args, "from");
    const std::string made_by = text_arg(args, "made_by");
    const bool replace = args.value("replace", false);
    if (replace && made_by.empty())
        return refuse("'replace' is for a program that makes a scene again, which says who it is "
                      "with 'made_by', for example made_by=tools/my_scene.py replace=true.");
    if (made_by.size() > 200)
        return refuse("'made_by' must be at most 200 letters, for example tools/my_scene.py.");
    for (const std::string& name : {scene, from.empty() ? scene : from})
        if (auto ok = named(name, "a scene"); !ok)
            return std::unexpected(ok.error());
    if (scene.starts_with("room_"))
        return refuse("'" + scene +
                      "' cannot be a new scene's name, because names that start with room_ are "
                      "kept for the scripts of rooms. Choose another, for example fly_by.");
    const std::string set = s3::set_path(scene), script = script_path(scene);
    const auto had_script = on.pack.read(script);
    const auto had_set = on.pack.read(set);
    if (!had_script || !had_set)
        return std::unexpected(!had_script ? had_script.error() : had_set.error());
    const bool again = had_script->has_value() && !made_by.empty();
    if (*had_script && !again)
        return refuse("The pack already has " + script +
                      ". Choose another name for the new scene.");
    if (again)
        if (auto ok = may_make_again(on.pack, scene, made_by, replace); !ok)
            return std::unexpected(ok.error());
    const auto listed = run_command(on, "pack.list", {{"kind", "scenes"}});
    if (!listed)
        return std::unexpected(listed.error());
    for (const auto& one : (*listed)["scenes"])
        if (one.value("name", std::string()) == scene && one.contains("script") &&
            one["script"] != script)
            return refuse("The script " + one["script"].get<std::string>() +
                          " already registers a scene named '" + scene +
                          "'. To put it on a timeline, make a copy under another name: "
                          "timeline.new scene=NEW from=" +
                          scene + ".");
    std::vector<std::pair<std::string, std::string>> files;
    std::string set_text;
    if (!from.empty()) {
        if (*had_set && !again)
            return refuse("The pack already has " + set +
                          ". Choose another name, or leave 'from' "
                          "out to make a timeline for the set that is there.");
        const auto copied = text_of(on.pack, s3::set_path(from));
        if (!copied)
            return std::unexpected(copied.error());
        set_text = *copied;
        files.emplace_back(set, set_text);
    } else if (*had_set && !again) {
        set_text = **had_set;
    } else {
        set_text = new_set;
        files.emplace_back(set, set_text);
    }
    const auto read = s3::read_set(set_text, set);
    if (!read)
        return std::unexpected(read.error());
    json timeline{{"tempo", args.value("tempo", std::int64_t{120})},
                  {"beats", args.contains("beats") ? args["beats"] : json(beats_value(new_beats))},
                  {"clips", json::array()},
                  {"patterns", json::object()}};
    if (!made_by.empty())
        timeline["made_by"] = made_by;
    settle_times(timeline);
    if (!read->cameras.empty())
        timeline["clips"].push_back(
            {{"id", 1}, {"at", 0}, {"kind", "camera"}, {"camera", read->cameras.front().id}});
    world w;
    w.set = *read;
    w.movements = json::array();
    if (auto ok = judge_timeline(w, timeline); !ok)
        return std::unexpected(ok.error());
    auto written = script_of(scene, timeline);
    if (!written)
        return std::unexpected(written.error());
    files.emplace_back(script, std::move(*written));
    return hold(on, command, std::move(files));
}

result change_clip(studio_session& on, const std::string& command, const json& args) {
    const std::string scene = text_arg(args, "scene");
    auto timeline = timeline_of(on.pack, scene);
    if (!timeline)
        return timeline;
    std::int64_t id = 0;
    if (command == "clip.add") {
        auto clips = clips_of(*timeline, text_arg(args, "pattern"));
        if (!clips)
            return std::unexpected(clips.error());
        id = next_id(*timeline);
        json clip = args["clip"];
        clip["id"] = id;
        // (Keys given as null are left out, and the kinds are judged before they are read.)
        clip = tidy(clip);
        if (auto ok = judge_types("Clip " + std::to_string(id), clip); !ok)
            return std::unexpected(ok.error());
        if ((clip.value("kind", std::string()) == "move" ||
             clip.value("kind", std::string()) == "camera_move") &&
            !clip.contains("version")) {
            // (The newest version of the movement, kept from then on.)
            const auto movements = movement_list(on.pack);
            if (!movements)
                return std::unexpected(movements.error());
            std::int64_t newest = 1;
            for (const auto& m : *movements)
                if (clip.contains("movement") && m["name"] == clip["movement"])
                    newest = std::max(newest, m["version"].get<std::int64_t>());
            clip["version"] = newest;
        }
        // (A sound given no row goes on the first one that is free while it plays.)
        if (clip.value("kind", std::string()) == "sound" && !clip.contains("row"))
            clip["row"] = free_row(**clips, clip);
        (*clips)->push_back(tidy(clip));
    } else {
        id = args["id"].get<std::int64_t>();
        const auto found = find_clip(*timeline, id);
        if (!found)
            return std::unexpected(found.error());
        auto [clips, at] = *found;
        if (command == "clip.remove") {
            clips->erase(at);
        } else {
            json clip = (*clips)[at];
            for (const auto& [key, value] : args["values"].items()) {
                if (key == "id")
                    return refuse("A clip's id cannot be changed.");
                if (value.is_null())
                    clip.erase(key);
                else
                    clip[key] = value;
            }
            (*clips)[at] = tidy(clip);
        }
    }
    auto done = hold_timeline(on, command, scene, *timeline);
    if (done)
        (*done)["id"] = id;
    return done;
}

/// The resource as its kind is called in a sentence.
std::string kind_words(const std::string& kind) {
    if (kind == "scene")
        return "a scene";
    if (kind == "encounter")
        return "an encounter";
    return kind == "system" ? "a star system" : "a " + kind;
}

/// The name a body of the model `mesh` gets: the mesh's, made a name no body, camera or cockpit
/// has.
std::string body_id_for(const s3::set_record& set, const std::string& mesh) {
    std::string stem;
    for (const char c : mesh) {
        const auto small = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const bool letter = small >= 'a' && small <= 'z', digit = small >= '0' && small <= '9';
        if (letter || digit || small == '_')
            stem += small;
    }
    if (stem.empty() || !(stem.front() >= 'a' && stem.front() <= 'z'))
        stem = "ship" + stem;
    stem.resize(std::min<std::size_t>(stem.size(), 20));
    const auto taken = [&](const std::string& id) {
        return std::ranges::any_of(set.bodies, [&](const auto& b) { return b.id == id; }) ||
               std::ranges::any_of(set.cameras, [&](const auto& c) { return c.id == id; }) ||
               std::ranges::any_of(set.cockpits, [&](const auto& c) { return c.id == id; });
    };
    std::string id = stem;
    for (int n = 2; taken(id); ++n)
        id = stem + "_" + std::to_string(n);
    return id;
}

/// The pack's resource let go on the playlist at a time: the clip that plays it, and for a model
/// the body it becomes. All of it is one step.
result drop(studio_session& on, const std::string& command, const json& args) {
    const std::string scene = text_arg(args, "scene"), pattern = text_arg(args, "pattern");
    auto timeline = timeline_of(on.pack, scene);
    if (!timeline)
        return timeline;
    const auto list = resources_of(on);
    const auto what = resource_called(list, text_arg(args, "name"));
    if (!what)
        return std::unexpected(what.error());
    auto clips = clips_of(*timeline, pattern);
    if (!clips)
        return std::unexpected(clips.error());
    if (!args["at"].is_number() || args["at"].get<double>() < 0)
        return refuse("'at' must be a time in beats from 0, such as 4 or 2.25.");
    const double at = args["at"].get<double>();
    const double length =
        (pattern.empty() ? (*timeline)["beats"] : (*timeline)["patterns"][pattern]["beats"])
            .get<double>();
    if (at >= length)
        return refuse("Beat " + beats_text(at) + " is after the " +
                      (pattern.empty() ? "scene" : "pattern") + " ends, at beat " +
                      beats_text(length) + ". Give an earlier time, or make it longer.");
    const auto w = world_of(on.pack, scene);
    if (!w)
        return std::unexpected(w.error());
    const auto id = next_id(*timeline);
    const std::string body = text_arg(args, "body"), kind = what->kind;
    if (!body.empty() && kind != "particle" && (kind != "movement" || what->moves == "camera"))
        return refuse("Only a movement of a body and particles go on a body's row: leave 'body' "
                      "out for " +
                      what->id() + ".");
    if (args.contains("row") && kind != "sound")
        return refuse("Only a sound goes on a row of sounds: leave 'row' out for " + what->id() +
                      ".");
    json clip{{"id", id}, {"at", beats_value(at)}};
    json answer = json::object();
    std::vector<std::pair<std::string, std::string>> files;

    if (kind == "sound" || kind == "music") {
        if (std::ranges::none_of(w->cues, [&](const auto& cue) { return cue.first == what->name; }))
            return refuse(what->name + " cannot be put on a timeline yet, because no cue in the "
                                       "pack's cues.json names it. Give it a name there, for "
                                       "example \"effect.door\", and put that on the timeline.");
        clip["kind"] = kind;
        clip["cue"] = what->name;
        if (kind == "music") {
            // (A tune plays until the next one starts, or to the end.)
            double end = length;
            for (const auto& other : **clips)
                if (other.value("kind", std::string()) == "music" &&
                    before(at, other.value("at", 0.0)))
                    end = std::min(end, other.value("at", 0.0));
            clip["beats"] = beats_value(end - at);
            // (And one that still plays then ends where this one begins.)
            for (auto& other : **clips) {
                const double from = other.value("at", 0.0), lasts = other.value("beats", 0.0);
                if (other.value("kind", std::string()) != "music" || exclusive(other, clip) ||
                    !before(from, at) || !before(at, from + lasts))
                    continue;
                const double left = at - from;
                other["beats"] = beats_value(left);
                bool faded = false;
                const double in = other.value("fade_in", 0.0), out = other.value("fade_out", 0.0);
                if (before(left, in + out)) {
                    faded = true;
                    if (other.contains("fade_in"))
                        other["fade_in"] = beats_value(std::min(in, left));
                    if (other.contains("fade_out"))
                        other["fade_out"] = beats_value(std::max(left - in, 0.0));
                }
                answer["shortened"].push_back(other["id"]);
                answer["says"].push_back(
                    "The tune " + other.value("cue", std::string()) + " (clip " +
                    std::to_string(other.value("id", std::int64_t{0})) + ") now ends at beat " +
                    beats_text(at) + ", where " + what->name + " begins" +
                    (faded ? ", and its fades are shorter." : "."));
            }
        } else if (args.contains("row")) {
            clip["row"] = args["row"];
            if (auto ok = judge_types("The sound", clip); !ok)
                return std::unexpected(ok.error());
            // (Where that row is busy, the first that is free.)
            json others = json::array();
            for (const auto& other : **clips)
                if (other.value("row", json(1)) == args["row"])
                    others.push_back(other);
            for (auto& other : others)
                other["row"] = 1;
            if (free_row(others, clip) != 1)
                clip["row"] = free_row(**clips, clip);
        } else {
            clip["row"] = free_row(**clips, clip);
        }
    } else if (kind == "movement") {
        const bool camera = what->moves == "camera";
        const json* movement = nullptr; // (the newest version of it)
        for (const auto& m : w->movements)
            if (m["name"] == what->name && (!movement || (*movement)["version"] < m["version"]))
                movement = &m;
        if (!movement)
            return refuse("There is no movement named '" + what->name +
                          "'. The command movement.list lists the movements.");
        if (!camera && body.empty())
            return refuse("The movement " + what->name +
                          " moves a body: say which as 'body', for example body=tug. The scene "
                          "has " +
                          ids_of_bodies(*w) + ".");
        if (!camera && !has_body(*w, body))
            return refuse("The scene has no body named '" + body + "' to move. It has " +
                          ids_of_bodies(*w) + ".");
        double room = std::min(4.0, length - at);
        for (const auto& other : **clips)
            if (other.value("kind", std::string()) == (camera ? "camera_move" : "move") &&
                (camera || other.value("body", std::string()) == body) &&
                before(at, other.value("at", 0.0)))
                room = std::min(room, other.value("at", 0.0) - at);
        const auto set_text = text_of(on.pack, s3::set_path(scene));
        if (!set_text)
            return std::unexpected(set_text.error());
        clip["kind"] = camera ? "camera_move" : "move";
        if (!camera)
            clip["body"] = body;
        clip["beats"] = beats_value(room);
        clip["movement"] = what->name;
        clip["version"] = (*movement)["version"];
        clip["params"] =
            first_values(*movement, json::parse(*set_text, nullptr, false, true), body);
    } else if (kind == "particle") {
        if (body.empty() || !has_body(*w, body))
            return refuse((body.empty() ? "Say which body is to give the particles " + what->name +
                                              " off as 'body', for example body=tug."
                                        : "The scene has no body named '" + body + "'.") +
                          " It has " + ids_of_bodies(*w) + ".");
        const auto found =
            std::ranges::find_if(w->set.bodies, [&](const auto& b) { return b.id == body; });
        const std::string model = found->set + ":" + found->entry;
        const auto* const emitters = games::supply::look_of(w->looks.emitters, model);
        std::string emitter;
        if (emitters)
            for (const auto& one : *emitters)
                if (emitter.empty() && one.effect == what->name)
                    emitter = one.id;
        if (emitter.empty())
            return refuse("The body '" + body + "' cannot give the particles " + what->name +
                          " off, because no emitter of its model " + model +
                          " does. Put one on the model first with emitter.add, or by letting the "
                          "particles go on its hull in the preview.");
        // (At once, and until a later clip says otherwise.)
        clip["kind"] = "particles";
        clip["body"] = body;
        clip["emitter"] = emitter;
        clip["level"] = 100;
    } else if (kind == "model") {
        const auto path = s3::set_path(scene);
        const auto set_text = text_of(on.pack, path);
        if (!set_text)
            return std::unexpected(set_text.error());
        const auto mesh = what->name.substr(what->name.find(':') + 1);
        const auto name = body_id_for(w->set, mesh);
        // (Beside what is there: level with the first body, to the right of the one farthest
        // right.)
        std::int64_t across = 0, right = 0, ahead = 0, up = 0;
        const std::int64_t wide = std::max(what->radius, 50);
        for (const auto& other : w->set.bodies) {
            const auto* const model = list.find("model:" + other.set + ":" + other.entry);
            const std::int64_t reach =
                other.radius.value_or(model ? std::max(model->radius, 50) : 50);
            right = std::max(right, other.at[0] + reach);
        }
        if (!w->set.bodies.empty()) {
            across = std::min(right + wide + wide / 2, most_point);
            ahead = w->set.bodies.front().at[1];
            up = w->set.bodies.front().at[2];
        }
        const bool later = at > 0 || !pattern.empty();
        json made{{"id", name}, {"model", what->name}, {"at", json::array({across, ahead, up})}};
        // (Dropped later in the scene, it is first seen then.)
        if (later)
            made["shown"] = false;
        auto text = json::parse(*set_text, nullptr, false, true).contains("bodies")
                        ? core::result<std::string>(*set_text)
                        : json_set(*set_text, "bodies", json::array());
        if (text)
            text = json_set(*text, "bodies/-", made);
        if (!text)
            return std::unexpected(text.error());
        if (const auto read = s3::read_set(*text, path); !read)
            return std::unexpected(read.error());
        files.emplace_back(path, std::move(*text));
        answer["body"] = name;
        if (!later) {
            // (It is there from the start, so the set alone says it.)
            auto held = hold(on, command, std::move(files));
            if (held)
                (*held)["body"] = name;
            return held;
        }
        clip["kind"] = "values";
        clip["body"] = name;
        clip["values"] = {{"shown", true}};
    } else {
        std::string example = "effect.door", why;
        for (const auto& [cue, music] : w->cues)
            if (!music) {
                example = cue;
                break;
            }
        if (kind == "scene")
            why = " A scene is played by the game's scripts or an encounter, not inside another.";
        else if (kind == "picture" || kind == "sprite")
            why = " A 3D scene has no clip that shows a picture yet.";
        return refuse("A timeline cannot play " + kind_words(kind) +
                      ". What can be put on it is a sound, music, a movement, a model or "
                      "particles, for example name=sound:" +
                      example + "." + why);
    }

    (*clips)->push_back(tidy(clip));
    settle_times(*timeline);
    world after = *w;
    if (!files.empty()) {
        auto set = s3::read_set(files.front().second, files.front().first);
        if (!set)
            return std::unexpected(set.error());
        after.set = std::move(*set);
    }
    if (auto ok = judge_timeline(after, *timeline); !ok)
        return std::unexpected(ok.error());
    auto script = script_of(scene, *timeline);
    if (!script)
        return std::unexpected(script.error());
    files.emplace_back(script_path(scene), std::move(*script));
    auto held = hold(on, command, std::move(files));
    if (held) {
        (*held)["id"] = id;
        for (const auto& [key, value] : answer.items())
            (*held)[key] = value;
    }
    return held;
}

result change_pattern(studio_session& on, const std::string& command, const json& args) {
    const std::string scene = text_arg(args, "scene"), name = text_arg(args, "name");
    auto timeline = timeline_of(on.pack, scene);
    if (!timeline)
        return timeline;
    auto& patterns = (*timeline)["patterns"];
    const bool there = patterns.contains(name);
    if (command == "pattern.add") {
        if (there)
            return refuse("The timeline already has a pattern named '" + name + "'.");
        patterns[name] = {{"beats", args["beats"]}, {"clips", json::array()}};
    } else {
        if (!there)
            return refuse("The timeline has no pattern named '" + name +
                          "'. The command timeline.show lists its patterns.");
        if (command == "pattern.set") {
            patterns[name]["beats"] = args["beats"];
        } else if (command == "pattern.remove") {
            for (const auto& clip : (*timeline)["clips"])
                if (clip.value("pattern", std::string()) == name)
                    return refuse("The pattern '" + name + "' is still used by clip " +
                                  std::to_string(clip.value("id", std::int64_t{0})) +
                                  ". Remove its uses first.");
            patterns.erase(name);
        } else {
            const std::string to = text_arg(args, "to");
            if (patterns.contains(to))
                return refuse("The timeline already has a pattern named '" + to + "'.");
            json copy = patterns[name];
            std::int64_t id = next_id(*timeline);
            for (auto& clip : copy["clips"])
                clip["id"] = id++;
            patterns[to] = std::move(copy);
        }
    }
    return hold_timeline(on, command, scene, *timeline);
}

/// Moves the cut at the start of a shot: the movement that ends there and the shots that start
/// there change together.
result move_cut(studio_session& on, const std::string& command, const json& args) {
    const std::string scene = text_arg(args, "scene");
    auto timeline = timeline_of(on.pack, scene);
    if (!timeline)
        return timeline;
    const auto id = args["id"].get<std::int64_t>();
    const auto found = find_clip(*timeline, id);
    if (!found)
        return std::unexpected(found.error());
    json& clips = *found->first;
    double length = (*timeline)["beats"].get<double>();
    for (const auto& [name, pattern] : (*timeline)["patterns"].items())
        if (&pattern["clips"] == &clips)
            length = pattern["beats"].get<double>();
    const auto room = cut_of(clips, id, length);
    if (!room)
        return refuse("Clip " + std::to_string(id) +
                      " has no cut to move. Give the number of a shot (a camera, camera_move or "
                      "cockpit clip) that has another shot before it.");
    if (room->least > room->most)
        return refuse("The cut at beat " + beats_text(room->at) +
                      " cannot be moved, because there is no quarter of a beat free between the "
                      "shots before and after it. Move or shorten one of those first.");
    const double tempo = (*timeline)["tempo"].get<double>();
    const auto asked =
        args["at"].is_number() ? time_of(args["at"].get<double>(), tempo) : std::optional<double>();
    if (!asked || before(*asked, room->least) || before(room->most, *asked))
        return refuse("The cut at beat " + beats_text(room->at) + " can move to a beat from " +
                      beats_text(room->least) + " to " + beats_text(room->most) + ", " + how_timed +
                      ", such as " + beats_text(room->least) + ".");
    const double to = *asked;
    for (auto& clip : clips) {
        if (!is_shot(clip))
            continue;
        const double at = clip.value("at", 0.0);
        const bool moving = clip.value("kind", std::string()) == "camera_move";
        if (same_beat(at, room->at)) {
            clip["at"] = beats_value(to);
            if (moving)
                clip["beats"] = beats_value(at + clip.value("beats", 0.0) - to);
        } else if (moving && at < room->at && same_beat(at + clip.value("beats", 0.0), room->at)) {
            clip["beats"] = beats_value(to - at);
        }
    }
    return hold_timeline(on, command, scene, *timeline);
}

/// Marks the scene as it is now as what the program that makes it made.
result mark_made(studio_session& on, const std::string& command, const json& args) {
    const std::string scene = text_arg(args, "scene");
    auto timeline = timeline_of(on.pack, scene);
    if (!timeline)
        return timeline;
    if (!timeline->contains("made_by"))
        return refuse("The scene '" + scene +
                      "' was not begun by a program. A program begins one with the command "
                      "timeline.new and 'made_by', its own name, for example "
                      "made_by=tools/my_scene.py.");
    auto print = print_of(on.pack, scene, *timeline);
    if (!print)
        return std::unexpected(print.error());
    (*timeline)["made_print"] = std::move(*print);
    return hold_timeline(on, command, scene, *timeline);
}

result change_timeline(studio_session& on, const std::string& command, const json& args) {
    const std::string scene = text_arg(args, "scene");
    auto timeline = timeline_of(on.pack, scene);
    if (!timeline)
        return timeline;
    if (args.contains("tempo"))
        (*timeline)["tempo"] = args["tempo"];
    if (args.contains("beats"))
        (*timeline)["beats"] =
            args["beats"].is_number() ? beats_value(args["beats"].get<double>()) : args["beats"];
    if (args.contains("walk_args")) {
        if (args["walk_args"].is_null())
            timeline->erase("walk_args");
        else
            (*timeline)["walk_args"] = args["walk_args"];
    }
    return hold_timeline(on, command, scene, *timeline);
}

} // namespace

void add_timeline_commands(std::vector<command>& all) {
    const argument scene{"scene", type::text, true, "the 3D scene's name"};
    const argument pattern_name{"name", type::text, true, "the pattern's name"};
    const argument clip_id{"id", type::whole, true, "the clip's number"};
    all.push_back({"movement.list",
                   false,
                   "the movements and the values each takes",
                   {},
                   [](studio_session& on, const std::string&, const json&) -> result {
                       auto movements = movement_list(on.pack);
                       if (!movements)
                           return std::unexpected(movements.error());
                       return json{{"movements", std::move(*movements)}};
                   }});
    all.push_back({"sound.list",
                   false,
                   "the pack's sound effects and music, by name",
                   {},
                   [](studio_session& on, const std::string&, const json&) -> result {
                       const auto cues = cues_of(on.pack);
                       if (!cues)
                           return std::unexpected(cues.error());
                       json out{{"sounds", json::array()}, {"music", json::array()}};
                       for (const auto& [name, music] : *cues)
                           out[music ? "music" : "sounds"].push_back(name);
                       return out;
                   }});
    all.push_back({"timeline.show",
                   false,
                   "the clips and patterns of a timeline scene, and whether one a program made was "
                   "changed since",
                   {scene},
                   [](studio_session& on, const std::string&, const json& a) -> result {
                       const std::string name = text_arg(a, "scene");
                       auto timeline = timeline_of(on.pack, name);
                       if (!timeline)
                           return timeline;
                       json out{{"timeline", *timeline}};
                       if (timeline->contains("made_by")) {
                           const auto edited = edited_since_made(on.pack, name, *timeline);
                           if (!edited)
                               return std::unexpected(edited.error());
                           out["edited"] = *edited;
                       }
                       return out;
                   }});
    all.push_back({"timeline.new",
                   true,
                   "makes a new timeline scene, or one for a set that has no "
                   "script",
                   {scene,
                    {"from", type::text, false, "a scene whose set file is copied"},
                    {"tempo", type::whole, false, "beats a minute (120)"},
                    {"beats", type::any, false, "how long it lasts, in beats (20)"},
                    {"made_by", type::text, false,
                     "the program that makes the scene, which may make it again"},
                    {"replace", type::flag, false,
                     "makes it again though it was changed since, losing the changes"}},
                   new_timeline});
    all.push_back({"timeline.made",
                   true,
                   "says that the scene is now as the program that makes it wants it: a change "
                   "after this is a person's",
                   {scene},
                   mark_made});
    all.push_back({"timeline.set",
                   true,
                   "changes the tempo, the length or what the pack's check plays the scene with",
                   {scene,
                    {"tempo", type::whole, false, "beats a minute"},
                    {"beats", type::any, false, "how long it lasts, in beats"},
                    {"walk_args", type::any, false,
                     "a list of arguments the pack's check plays the scene with; null takes it "
                     "away"}},
                   change_timeline});
    all.push_back(
        {"clip.add",
         true,
         "adds a clip and answers its number",
         {scene,
          {"clip", type::object, true, "as {\"at\": 0, \"beats\": 8, \"kind\": \"move\", ...}"},
          {"pattern", type::text, false, "the pattern it goes in (else the playlist)"}},
         change_clip});
    all.push_back(
        {"clip.set",
         true,
         "changes a clip: moves it, resizes it, or its values",
         {scene, clip_id, {"values", type::object, true, "the keys to set; null takes one away"}},
         change_clip});
    all.push_back({"clip.move_cut",
                   true,
                   "moves the cut between two shots: the earlier one's end and the later one's "
                   "start together",
                   {scene,
                    {"id", type::whole, true, "the number of the shot that starts at the cut"},
                    {"at", type::any, true, "the beat the cut goes to"}},
                   move_cut});
    all.push_back(
        {"timeline.drop",
         true,
         "puts a sound, music, a movement, a model or particles of the pack on the timeline at a "
         "time; a model becomes a new body, first seen then, and particles leave an emitter the "
         "body has",
         {scene,
          {"name", type::text, true, "the resource, as sound:effect.door or model:ships:tug"},
          {"at", type::any, true, "the time, in beats"},
          {"body", type::text, false, "the body a movement moves, or that gives particles off"},
          {"row", type::whole, false, "the row of a sound, 1 to 32 (the first free one)"},
          {"pattern", type::text, false, "the pattern to put it in (the scene itself)"}},
         drop});
    all.push_back({"clip.remove", true, "takes a clip away", {scene, clip_id}, change_clip});
    all.push_back({"pattern.add",
                   true,
                   "a new, empty pattern",
                   {scene, pattern_name, {"beats", type::any, true, "how long it is, in beats"}},
                   change_pattern});
    all.push_back({"pattern.set",
                   true,
                   "changes how long a pattern is",
                   {scene, pattern_name, {"beats", type::any, true, "how long it is, in beats"}},
                   change_pattern});
    all.push_back({"pattern.copy",
                   true,
                   "a copy of a pattern under another name",
                   {scene, pattern_name, {"to", type::text, true, "the copy's name"}},
                   change_pattern});
    all.push_back({"pattern.remove",
                   true,
                   "takes away a pattern nothing uses",
                   {scene, pattern_name},
                   change_pattern});
}

} // namespace starspeed::studio
