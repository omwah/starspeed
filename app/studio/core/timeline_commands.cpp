// The commands of timeline scenes: a scene whose script is a table of clips the studio writes
// (timeline_script.h) and `starspeed.timeline` plays. Every change is judged whole, against the
// scene's set, the movements and the pack's sounds, before it is held.

#include "core/sha256.h"
#include "games/wide/pack/pack_manifest.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_hold.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "studio/core/command_table.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/movements.h"
#include "studio/core/ownership.h"
#include "studio/core/resources.h"
#include "studio/core/strings.h"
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

core::result<void> named(const std::string& name, const std::string& what) {
    if (!s3::scene_name(name))
        return refuse(tr("timeline.cannot_name_name_has_1", {name, what}));
    return {};
}

/// The timeline of the scene `scene`; an error where its script is none of the studio's timelines.
result timeline_of(const project& pack, const std::string& scene) {
    if (auto ok = named(scene, tr("timeline.scene")); !ok)
        return std::unexpected(ok.error());
    const auto text = pack.read(script_path(scene));
    if (!text)
        return std::unexpected(text.error());
    if (*text && owner_of(**text) == script_owner::studio)
        if (auto timeline = read_timeline_script(**text))
            return std::move(*timeline);
    return refuse(tr("timeline.scene_has_no_timeline_studio", {scene, script_path(scene)}));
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
        return refuse(tr("timeline.studio_cannot_read_packs_cues"));
    for (const auto& [name, cue] : read["cues"].items()) {
        const bool control = name.starts_with("control.");
        if (control)
            continue;
        if (cue.is_object() && cue.contains("class") && !cue["class"].is_string())
            return refuse(tr("timeline.studio_cannot_read_packs_cues_json", {name}));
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
    std::vector<json> clips_before; ///< the clips of particles and of models the script has now
    /// What of the models of its bodies can be moved, by the model; and the pack's format.
    std::map<std::string, core::result<games::supply::model_moves>> moves;
    int format = 0;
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
    const std::string examples = tr("timeline.place_three_whole_numbers_such");
    const auto read = s3::read_place(nlohmann::json(value), who, key);
    if (!read)
        return refuse(
            tr("timeline.cannot_used_place_reason", {who, key, examples, read.error().message}));
    if (!read->body.empty() && value.contains("dock") == false && !read->optional &&
        !has_body(w, read->body) && !read->body.starts_with("sys."))
        return refuse(
            tr("timeline.found_from_body_named_which", {who, key, read->body, ids_of_bodies(w)}));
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
            return refuse(tr("timeline.movement_has_no_value_named",
                             {who, name, key, (takes.empty() ? tr("timeline.none") : takes)}));
        }
        const std::string kind = (*param)["type"];
        if (kind == "number") {
            if (!whole(value))
                return refuse(tr("timeline.must_whole_number_300", {who, key}));
            const auto number = value.get<std::int64_t>();
            const bool low = param->contains("min") && number < (*param)["min"].get<std::int64_t>();
            const bool high =
                param->contains("max") && number > (*param)["max"].get<std::int64_t>();
            if (low || high)
                return refuse(tr("timeline.which_out_range_must_from",
                                 {who, key, std::to_string(number),
                                  param->value("min", json(std::int64_t{-4000000})).dump(),
                                  param->value("max", json(std::int64_t{4000000})).dump()}));
        } else if (kind == "choice") {
            const json& choices = (*param)["choices"];
            if (std::ranges::find(choices, value) == choices.end())
                return refuse(tr("timeline.must_one", {who, key, choices.dump()}));
        } else if (kind == "flag") {
            if (!value.is_boolean())
                return refuse(tr("timeline.must_true_false", {who, key}));
        } else if (kind == "body") {
            if (!value.is_string() ||
                (!has_body(w, value) && !value.get<std::string>().starts_with("sys.")))
                return refuse(
                    tr("timeline.must_name_body_scene_scene", {who, key, ids_of_bodies(w)}));
        } else if (kind == "point") {
            if (!three_whole(value) || !std::ranges::all_of(value, [](const json& n) {
                    const auto at = n.get<std::int64_t>();
                    return at >= -most_point && at <= most_point;
                }))
                return refuse(tr("timeline.must_three_whole_numbers_from", {who, key}));
        } else if (auto ok = judge_place(w, who, key, value); !ok) {
            return ok;
        }
    }
    for (const auto& p : movement["params"])
        if (!p.contains("default") && !p.value("optional", false) &&
            !given.contains(p["name"].get<std::string>()))
            return refuse(
                tr("timeline.movement_needs_value", {who, name, p["name"].get<std::string>()}));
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
constexpr const char* how_timed = "timeline.how_timed";

/// The kinds of clip, with the keys each may have beside `id`, `at` and `kind`.
const std::vector<std::string>* keys_of_kind(const std::string& kind) {
    static const std::map<std::string, std::vector<std::string>> kinds{
        {"move", {"beats", "over", "body", "movement", "version", "params"}},
        {"camera", {"camera", "blend"}},
        {"camera_move", {"beats", "movement", "version", "params"}},
        {"cockpit", {"cockpit", "hud"}},
        {"sound", {"beats", "cue", "fade_in", "fade_out", "row"}},
        {"music", {"beats", "cue", "fade_in", "fade_out", "row"}},
        {"words", {"beats", "text", "speaker", "body", "letters_per_second"}},
        {"choice",
         {"answers", "default", "words", "speaker", "name", "timeout", "body",
          "letters_per_second"}},
        {"fade", {"beats", "fade", "to"}},
        {"values", {"beats", "cockpit", "body", "values"}},
        {"glow", {"beats", "body", "level"}},
        {"light", {"beats", "body", "light", "level", "fade_in", "fade_out"}},
        {"particles", {"beats", "body", "emitter", "level"}},
        {"animate", {"beats", "body", "clip", "loop", "speed", "blend"}},
        {"express", {"beats", "body", "expression", "level", "blend"}},
        {"hold", {"body", "by", "part", "offset", "turn"}},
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
        return refuse(tr("timeline.scene_has_no_body_named", {who, body, ids_of_bodies(w)}));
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
    return refuse(
        tr("timeline.scene_has_no_cockpit_named",
           {who, cockpit,
            (have.empty() ? tr("timeline.set_file_has_none_add") : tr("timeline.has", {have}))}));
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
    return refuse(tr("timeline.must_one", {who, key, list}));
}

core::result<void> judge_whole(const std::string& who, const json& value, const std::string& key,
                               std::int64_t least, std::int64_t most) {
    if (whole(value) && value.get<std::int64_t>() >= least && value.get<std::int64_t>() <= most)
        return {};
    return refuse(tr("timeline.must_whole_number_from",
                     {who, key, std::to_string(least), std::to_string(most)}));
}

core::result<void> judge_text(const std::string& who, const json& clip, const char* key,
                              bool needed) {
    if (!clip.contains(key) && !needed)
        return {};
    if (!clip.contains(key) || !clip[key].is_string() || clip[key].get<std::string>().empty() ||
        clip[key].get<std::string>().size() > 2000)
        return refuse(tr("timeline.must_words_from_1_2000", {who, key}));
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
        {"along", "tug"},       {"light", "work"},
        {"clip", "Walk"},       {"by", "crew"},
        {"part", "hand_r"},     {"expression", "happy"}};
    for (const auto& [key, example] : texts)
        if (clip.contains(key) && !clip[key].is_string())
            return refuse(tr("timeline.must_text", {who, key, example}));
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
        return refuse(tr("timeline.compass_false_object_such_bearing", {who, why}));
    };
    if (!value.is_object() || value.contains("name") == value.contains("from_arg"))
        return wrong(tr("timeline.compass_needs_either_name_from"));
    for (const auto& [key, held] : value.items()) {
        if (key == "name" || key == "from_arg") {
            if (!held.is_string() || held.get<std::string>().empty() ||
                held.get<std::string>().size() > 200)
                return wrong(tr("timeline.compasss_must_text_1_200", {key}));
        } else if (key == "bearing" || key == "elevation") {
            const std::int64_t most = key == "bearing" ? 360 : 90;
            if (!whole(held) || held.get<std::int64_t>() < -most || held.get<std::int64_t>() > most)
                return wrong(tr("timeline.compasss_must_whole_number_from",
                                {key, std::to_string(-most), std::to_string(most)}));
        } else if (key == "in_sight") {
            if (!held.is_boolean())
                return wrong(tr("timeline.compasss_sight_must_true_false"));
        } else {
            return wrong(tr("timeline.compass_has_nothing_named", {key}));
        }
    }
    return {};
}

/// What a "values" clip gives a cockpit's instruments, or a body.
core::result<void> judge_values(const world& w, const std::string& who, const json& clip) {
    const json values = clip.value("values", json::object());
    if (!values.is_object() || values.empty())
        return refuse(tr("timeline.values_must_object_such_speed", {who}));
    if (clip.contains("body") == clip.contains("cockpit"))
        return refuse(tr("timeline.values_clip_cockpit_body_one", {who}));
    if (clip.contains("body")) {
        if (auto ok = judge_body(w, who, clip, "body"); !ok)
            return ok;
        for (const auto& [key, value] : values.items()) {
            if (key == "lights") {
                if (auto ok = judge_whole(who, value, key, 0, 255); !ok)
                    return ok;
            } else if (key != "shown") {
                return refuse(tr("timeline.body_has_no_value_named", {who, key}));
            } else if (!value.is_boolean()) {
                return refuse(tr("timeline.shown_must_true_false", {who}));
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
                     : refuse(tr("timeline.shields_must_two_whole_numbers", {who}));
        else if (key == "flight_path")
            ok = none || three_whole(value)
                     ? core::result<void>{}
                     : refuse(tr("timeline.flight_path_must_three_whole", {who}));
        else if (key == "lamps")
            ok = none || (value.is_array() &&
                          std::ranges::all_of(value, [](const json& v) { return v.is_boolean(); }))
                     ? core::result<void>{}
                     : refuse(tr("timeline.lamps_must_list_true_false", {who}));
        else if (key == "label_dim")
            ok = value.is_boolean() ? core::result<void>{}
                                    : refuse(tr("timeline.label_dim_must_true_false", {who}));
        else if (key == "message" || key == "label" || key == "target")
            ok = value.is_string() || none ? core::result<void>{}
                                           : refuse(tr("timeline.must_words_false", {who, key}));
        else if (key == "compass")
            ok = none ? core::result<void>{} : judge_compass(who, value);
        else
            ok = refuse(tr("timeline.cockpit_has_no_value_named", {who, key}));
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
        return refuse(tr("timeline.scene_has_no_body_named_lights", {who, body, ids_of_bodies(w)}));
    const std::string model = found->set + ":" + found->entry;
    const auto* const lamps = games::supply::look_of(w.looks.lamps, model);
    if (!lamps || lamps->empty())
        return refuse(tr("timeline.body_has_no_lights_because", {who, body, model}));
    const std::string light = clip.value("light", std::string());
    std::string have;
    for (const auto& lamp : *lamps)
        have += (have.empty() ? "" : ", ") + lamp.id;
    if (std::ranges::none_of(*lamps, [&](const auto& lamp) { return lamp.id == light; }))
        return refuse(tr("timeline.body_has_no_light_named", {who, body, light, have}));
    if (auto ok = judge_whole(who, clip.value("level", json()), "level", 0, 100); !ok)
        return ok;
    const double fades = clip.value("fade_in", 0.0) + clip.value("fade_out", 0.0);
    if (clip.contains("beats") ? before(beats, fades) : clip.contains("fade_out"))
        return refuse(tr("timeline.fades_must_fit_beats_fade", {who}));
    return {};
}

/// The emitter a "particles" clip is for, and how strongly it is to run.
core::result<void> judge_emitter(const world& w, const std::string& who, const json& clip) {
    // (One that was there before is left: a scene written by hand, or before the studio looked at
    // these, can then be put right a clip at a time.)
    if (std::ranges::find(w.clips_before, clip) != w.clips_before.end())
        return {};
    const std::string body = clip.value("body", std::string());
    const auto found =
        std::ranges::find_if(w.set.bodies, [&](const auto& b) { return b.id == body; });
    if (found == w.set.bodies.end())
        return refuse(tr("timeline.scene_has_no_body_named_gives", {who, body, ids_of_bodies(w)}));
    const std::string model = found->set + ":" + found->entry;
    const auto* const emitters = games::supply::look_of(w.looks.emitters, model);
    if (!emitters || emitters->empty())
        return refuse(tr("timeline.body_gives_no_particles_off", {who, body, model}));
    std::string have;
    for (const auto& one : *emitters)
        have += (have.empty() ? "" : ", ") + one.id;
    if (!clip.contains("emitter") || !clip["emitter"].is_string())
        return refuse(tr("timeline.emitter_must_name_emitter_bodys",
                         {who, emitters->front().id, body, have}));
    const std::string emitter = clip["emitter"].get<std::string>();
    if (std::ranges::none_of(*emitters, [&](const auto& one) { return one.id == emitter; }))
        return refuse(tr("timeline.body_has_no_emitter_named", {who, body, emitter, have}));
    return judge_whole(who, clip.value("level", json()), "level", 0, 100);
}

/// The clip of its body's model that an "animate" clip plays, and how.
core::result<void> judge_animation(const world& w, const std::string& who, const json& clip) {
    if (std::ranges::find(w.clips_before, clip) != w.clips_before.end())
        return {}; // (as an emitter's)
    if (auto ok = judge_body(w, who, clip, "body"); !ok)
        return ok;
    const std::string body = clip["body"].get<std::string>();
    const auto found =
        std::ranges::find_if(w.set.bodies, [&](const auto& b) { return b.id == body; });
    if (found == w.set.bodies.end())
        return refuse(tr("timeline.system_body_plays_no_clip", {who, body}));
    const std::string model = found->set + ":" + found->entry;
    const auto moves = w.moves.find(model);
    if (moves == w.moves.end())
        return {};
    if (!moves->second)
        return std::unexpected(moves->second.error());
    std::string have;
    for (const auto& one : moves->second->clips)
        have += (have.empty() ? "" : ", ") + one.name;
    if (have.empty())
        return refuse(tr("timeline.model_has_no_clips", {who, body, model}));
    const std::string played = clip.value("clip", std::string());
    if (!moves->second->clip_of(played))
        return refuse(tr("timeline.model_has_no_clip_named", {who, body, played, have}));
    if (clip.contains("loop") && !clip["loop"].is_boolean())
        return refuse(tr("timeline.loop_must_true_false", {who}));
    if (clip.contains("speed")) {
        constexpr int most = s3::clip_order::most_speed;
        if (auto ok = judge_whole(who, clip["speed"], "speed", -most, most); !ok)
            return ok;
        if (clip["speed"] == 0)
            return refuse(tr("timeline.speed_must_not_0", {who}));
    }
    if (w.format < games::pack::animation_format)
        return refuse(tr("timeline.animate_needs_format",
                         {who, std::to_string(games::pack::animation_format)}));
    return {};
}

/// The expression of its body's model that an "express" clip gives its face.
core::result<void> judge_expression(const world& w, const std::string& who, const json& clip) {
    if (std::ranges::find(w.clips_before, clip) != w.clips_before.end())
        return {}; // (as an emitter's)
    if (auto ok = judge_body(w, who, clip, "body"); !ok)
        return ok;
    const std::string body = clip["body"].get<std::string>();
    const auto found =
        std::ranges::find_if(w.set.bodies, [&](const auto& b) { return b.id == body; });
    if (found == w.set.bodies.end())
        return refuse(tr("timeline.system_body_has_no_face", {who, body}));
    const std::string model = found->set + ":" + found->entry;
    const auto moves = w.moves.find(model);
    if (moves == w.moves.end())
        return {};
    if (!moves->second)
        return std::unexpected(moves->second.error());
    const std::string name = clip.value("expression", std::string());
    if (!moves->second->has(games::supply::moved_kind::expression, name))
        return refuse(who + ": " +
                      games::supply::not_of_model(*moves->second, model, name,
                                                  games::supply::moved_kind::expression) +
                      ".");
    if (clip.contains("level"))
        if (auto ok = judge_whole(who, clip["level"], "level", -100000, 100000); !ok)
            return ok;
    if (w.format < games::pack::animation_format)
        return refuse(
            tr("timeline.faces_need_format", {who, std::to_string(games::pack::animation_format)}));
    return {};
}

/// The body that says a clip's words, and how fast they are typed out.
core::result<void> judge_spoken(const world& w, const std::string& who, const json& clip) {
    if (!clip.contains("body") && !clip.contains("letters_per_second"))
        return {};
    if (clip.contains("body"))
        if (auto ok = judge_body(w, who, clip, "body"); !ok)
            return ok;
    if (clip.contains("letters_per_second"))
        if (auto ok = judge_whole(who, clip["letters_per_second"], "letters_per_second", 0, 1000);
            !ok)
            return ok;
    if (w.format < games::pack::animation_format)
        return refuse(
            tr("timeline.faces_need_format", {who, std::to_string(games::pack::animation_format)}));
    return {};
}

/// Which part of which other body's model a "hold" clip has the body held by.
core::result<void> judge_hold(const world& w, const std::string& who, const json& clip) {
    if (std::ranges::find(w.clips_before, clip) != w.clips_before.end())
        return {}; // (as an emitter's)
    for (const char* key : {"body", "by"})
        if (auto ok = judge_body(w, who, clip, key); !ok)
            return ok;
    const auto model_of = [&](const std::string& body) -> const s3::body_record* {
        const auto found =
            std::ranges::find_if(w.set.bodies, [&](const auto& b) { return b.id == body; });
        return found == w.set.bodies.end() ? nullptr : &*found;
    };
    const std::string body = clip["body"].get<std::string>(), by = clip["by"].get<std::string>();
    const auto* const holder = model_of(by);
    if (!model_of(body) || !holder || body == by)
        return refuse(tr("timeline.hold_needs_two_bodies", {who, body, by}));
    json given = clip;
    for (const auto& [key, value] : clip.items())
        if (key != "by" && key != "part" && key != "offset" && key != "turn")
            given.erase(key);
    if (const auto read = s3::read_hold(given, who); !read)
        return std::unexpected(read.error());
    const std::string model = holder->set + ":" + holder->entry;
    const std::string part = clip["part"].get<std::string>();
    if (const auto moves = w.moves.find(model); moves != w.moves.end()) {
        if (!moves->second)
            return std::unexpected(moves->second.error());
        if (!moves->second->has_part(part)) {
            std::string have;
            for (const auto& one : moves->second->parts)
                have += (have.empty() ? "" : ", ") + one;
            return refuse(tr("timeline.model_has_no_part_named", {who, by, part, have}));
        }
    }
    if (w.format < games::pack::animation_format)
        return refuse(tr("timeline.animate_needs_format",
                         {who, std::to_string(games::pack::animation_format)}));
    return {};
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
            return refuse(
                tr("timeline.must_text_1_letters_take", {who, key, std::to_string(most), example}));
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
        return refuse(tr("timeline.when_must_name_argument_scene", {who}));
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
    const std::string who =
        tr("timeline.clip", {std::to_string(clip.value("id", std::int64_t{0}))});
    if (auto ok = judge_types(who, clip); !ok)
        return ok;
    const std::string kind = clip.value("kind", std::string());
    const auto* const keys = keys_of_kind(kind);
    if (!keys || (inside && kind == "pattern"))
        return refuse(tr("timeline.not_kind_clip_here_kinds", {who, kind}));
    for (const auto& [key, value] : clip.items())
        if (key != "id" && key != "at" && key != "kind" && key != "title" && key != "note" &&
            (key != "when" || kind == "pattern") && std::ranges::find(*keys, key) == keys->end()) {
            std::string takes = tr("timeline.id_kind_title_note");
            if (kind != "pattern")
                takes += tr("timeline.when");
            for (const auto& one : *keys)
                takes += ", " + one;
            return refuse(tr("timeline.clip_has_no_keys_takes", {who, kind, key, takes}));
        }
    if (auto ok = judge_titles(who, clip); !ok)
        return ok;
    if (auto ok = judge_when(who, clip); !ok)
        return ok;
    if (!clip.contains("at") || !timed(clip["at"], tempo))
        return refuse(tr("timeline.must_time_beats_from_0", {who, tr(how_timed)}));
    const double at = clip["at"].get<double>();
    // (How long it lasts may also be what is left to a quarter of a beat from a start on a tick.)
    const auto ends_on_time = [&](const std::string& key) {
        return key == "beats" && clip[key].is_number() && clip[key].get<double>() > 0 &&
               timed(json(at + clip[key].get<double>()), tempo);
    };
    for (const char* key : time_keys)
        if (clip.contains(key) && !timed(clip[key], tempo) && !ends_on_time(key))
            return refuse(tr("timeline.must_number_beats_such_4", {who, key, tr(how_timed)}));
    double beats = clip.value("beats", 0.0);
    if (kind == "pattern") {
        const std::string name = clip.value("pattern", std::string());
        if (!timeline["patterns"].contains(name))
            return refuse(tr("timeline.timeline_has_no_pattern_named", {who, name}));
        beats = timeline["patterns"][name]["beats"].get<double>();
    }
    // (A movement may be cut off by the end.)
    const bool moves = kind == "move" || kind == "camera_move";
    if (clip.contains("over") && clip["over"].get<double>() <= beats)
        return refuse(tr("timeline.movement_cut_short_must_take", {who}));
    const double end = at + beats;
    if ((!moves && end > length && !same_beat(end, length)) || at >= length)
        return refuse(
            tr("timeline.would_end_beat_after_ends",
               {who, beats_text(at + beats),
                (inside ? tr("timeline.pattern") : tr("timeline.scene_2")), beats_text(length)}));
    if ((moves || kind == "fade" || kind == "shake") && beats <= 0)
        return refuse(tr("timeline.clip_needs_beats_how_long", {who, kind}));
    if (moves) {
        const bool camera = kind == "camera_move";
        const std::string body = clip.value("body", std::string());
        if (!camera && !has_body(w, body))
            return refuse(
                tr("timeline.scene_has_no_body_named_move", {who, body, ids_of_bodies(w)}));
        const std::string name = clip.value("movement", std::string());
        const auto version = clip.value("version", std::int64_t{1});
        const json* const movement = movement_of(w, name, version);
        if (!movement)
            return refuse(tr("timeline.there_no_movement_named_version",
                             {who, name, std::to_string(version)}));
        if (((*movement)["moves"] == "camera") != camera)
            return refuse(
                tr("timeline.movement", {who, name,
                                         (camera ? tr("timeline.moves_body_goes_move_clip")
                                                 : tr("timeline.moves_camera_goes_camera_move"))}));
        const json params = clip.value("params", json::object());
        if (!params.is_object())
            return refuse(tr("timeline.params_must_object_such_0", {who}));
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
        return refuse(tr("timeline.scene_has_no_camera_named",
                         {who, camera, (cameras.empty() ? tr("timeline.none") : cameras)}));
    }
    if (kind == "cockpit") {
        if (auto ok = judge_word(who, clip, "hud", {"layout", "plain", "none"}); !ok)
            return ok;
        return judge_cockpit(w, who, clip);
    }
    if (kind == "words") {
        if (auto ok = judge_text(who, clip, "text", true); !ok)
            return ok;
        if (auto ok = judge_text(who, clip, "speaker", false); !ok)
            return ok;
        return judge_spoken(w, who, clip);
    }
    if (kind == "choice") {
        const json answers = clip.value("answers", json::array());
        if (!answers.is_array() || answers.empty() || answers.size() > 64 ||
            !std::ranges::all_of(answers, [](const json& a) {
                return a.is_string() && !a.get<std::string>().empty() &&
                       a.get<std::string>().size() <= 2000;
            }))
            return refuse(tr("timeline.answers_must_list_1_64", {who}));
        if (auto ok = judge_whole(who, clip.value("default", json()), "default", 1,
                                  static_cast<std::int64_t>(answers.size()));
            !ok)
            return ok;
        for (const char* key : {"words", "speaker"})
            if (auto ok = judge_text(who, clip, key, false); !ok)
                return ok;
        if (clip.contains("name") &&
            (!clip["name"].is_string() || !s3::scene_name(clip["name"].get<std::string>())))
            return refuse(tr("timeline.name_must_1_24_lower", {who}));
        return judge_spoken(w, who, clip);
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
    if (kind == "animate")
        return judge_animation(w, who, clip);
    if (kind == "express")
        return judge_expression(w, who, clip);
    if (kind == "hold")
        return judge_hold(w, who, clip);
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
                return refuse(
                    tr("timeline.pack_has_no_cues_json",
                       {who, (music ? tr("timeline.music") : tr("timeline.sound_effects"))}));
            return refuse(
                tr("timeline.pack_has_no_named_has",
                   {who, (music ? tr("timeline.music") : tr("timeline.sound_effect")), cue, have}));
        }
        const double fades = clip.value("fade_in", 0.0) + clip.value("fade_out", 0.0);
        if (clip.contains("beats") ? fades > beats : clip.value("fade_out", 0.0) > 0)
            return refuse(tr("timeline.fades_must_fit_beats_fade_out", {who}));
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
                    return refuse(
                        tr("timeline.beat_camera_would_cut_middle",
                           {beats_text(at), std::to_string(moving.value("id", std::int64_t{0})),
                            std::to_string(cut.value("id", std::int64_t{0}))}));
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
                why = tr("timeline.body_would_make_two_movements", {a["body"].get<std::string>()});
            else if (kind == "music" && (across || together))
                why = tr("timeline.two_tunes_would_play");
            else if (kind == "camera" && together)
                why = tr("timeline.two_cameras_would_cut");
            else if (kind == "camera_move" && across)
                why = tr("timeline.camera_would_make_two_movements");
            else if (kind == "words" && (across || together))
                why = tr("timeline.two_lines_words_would_up");
            else if (kind == "fade" && (across || together))
                why = tr("timeline.picture_would_make_two_fades");
            else if (kind == "glow" && a["body"] == b["body"] && !begins && (across || together))
                why = tr("timeline.body_would_have_two_glows", {a["body"].get<std::string>()});
            else if (kind == "light" && a["body"] == b["body"] && a["light"] == b["light"] &&
                     (across || together))
                why = tr("timeline.light_body_would_do_two",
                         {a["light"].get<std::string>(), a["body"].get<std::string>()});
            else if (kind == "particles" && a["body"] == b["body"] &&
                     a["emitter"] == b["emitter"] && !begins && (across || together))
                why = tr("timeline.emitter_body_would_have_two",
                         {a["emitter"].get<std::string>(), a["body"].get<std::string>()});
            else if (kind == "animate" && a["body"] == b["body"] && together)
                why = tr("timeline.model_would_play_two_clips", {a["body"].get<std::string>()});
            else if (kind == "express" && a["body"] == b["body"] && together)
                why = tr("timeline.face_would_come_to_two", {a["body"].get<std::string>()});
            else if (kind == "hold" && a["body"] == b["body"] && together)
                why = tr("timeline.body_would_be_held_twice", {a["body"].get<std::string>()});
            else if (kind == "drive" && !begins && (across || together))
                why = tr("timeline.drive_would_do_two_things");
            if (!why.empty())
                return refuse(tr("timeline.beat_once_clips_move_shorten",
                                 {beats_text(std::max(from, other)), why,
                                  std::to_string(a.value("id", std::int64_t{0})),
                                  std::to_string(b.value("id", std::int64_t{0}))}));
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
    w.format = format_of(pack);
    for (const auto& body : w.set.bodies)
        if (const std::string model = body.set + ":" + body.entry; !w.moves.contains(model))
            w.moves.emplace(model, moves_of_model(pack, model));
    if (const auto script = pack.read(script_path(scene)); script && *script)
        if (const auto now = read_timeline_script(**script)) {
            const auto look = [&](const json& clips) {
                for (const auto& clip : clips)
                    if (clip.is_object() && (clip.value("kind", json()) == "particles" ||
                                             clip.value("kind", json()) == "animate" ||
                                             clip.value("kind", json()) == "express" ||
                                             clip.value("kind", json()) == "hold"))
                        w.clips_before.push_back(clip);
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
        return refuse(tr("timeline.tempo_must_whole_number_beats"));
    const auto& length = timeline["beats"];
    const double pace = tempo.get<double>();
    if (!timed(length, pace) || length.get<double>() <= 0)
        return refuse(tr("timeline.scenes_length_must_number_beats", {tr(how_timed)}));
    if (timeline.contains("walk_args")) {
        const json& walk = timeline["walk_args"];
        if (!walk.is_array() || walk.empty() || walk.size() > 16 ||
            !std::ranges::all_of(walk,
                                 [](const json& one) { return one.is_object() && !one.empty(); }))
            return refuse(tr("timeline.walk_args_must_list_1"));
    }
    // (Before the clips: one that places a pattern reads how long that is.)
    for (const auto& [name, pattern] : timeline["patterns"].items()) {
        if (auto ok = named(name, tr("timeline.pattern_2")); !ok)
            return ok;
        if (!timed(pattern["beats"], pace) || pattern["beats"].get<double>() <= 0)
            return refuse(tr("timeline.pattern_needs_length_beats_above", {name, tr(how_timed)}));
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
        return refuse(tr("timeline.timeline_not_changed_because_studio"));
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
        return refuse(tr("timeline.timeline_has_no_pattern_named_command", {name}));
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
    return refuse(tr("timeline.timeline_has_no_clip_command", {std::to_string(id)}));
}

/// A clip as it is written: its keys in one order, whole beats as whole numbers.
json tidy(const json& clip) {
    json out = json::object();
    for (const char* key : {"id",      "at",     "beats",   "over",       "kind",
                            "title",   "note",   "when",    "body",       "movement",
                            "version", "params", "camera",  "blend",      "cockpit",
                            "hud",     "cue",    "light",   "fade_in",    "fade_out",
                            "row",     "text",   "speaker", "words",      "answers",
                            "default", "name",   "timeout", "fade",       "to",
                            "values",  "level",  "ease",    "along",      "weapon",
                            "result",  "from",   "damage",  "amount",     "pattern",
                            "emitter", "clip",   "loop",    "speed",      "by",
                            "part",    "offset", "turn",    "expression", "letters_per_second"})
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
        return refuse(tr("timeline.pack_already_has_did_not", {script, made_by}));
    const auto edited = edited_since_made(pack, scene, *timeline);
    if (!edited)
        return std::unexpected(edited.error());
    if (*edited)
        return refuse(tr("timeline.scene_changed_after_made_nothing",
                         {scene, made_by, script, s3::set_path(scene)}));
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
        return refuse(tr("timeline.replace_program_makes_scene_again"));
    if (made_by.size() > 200)
        return refuse(tr("timeline.made_must_most_200_letters"));
    for (const std::string& name : {scene, from.empty() ? scene : from})
        if (auto ok = named(name, tr("timeline.scene")); !ok)
            return std::unexpected(ok.error());
    if (scene.starts_with("room_"))
        return refuse(tr("timeline.cannot_new_scenes_name_because", {scene}));
    const std::string set = s3::set_path(scene), script = script_path(scene);
    const auto had_script = on.pack.read(script);
    const auto had_set = on.pack.read(set);
    if (!had_script || !had_set)
        return std::unexpected(!had_script ? had_script.error() : had_set.error());
    const bool again = had_script->has_value() && !made_by.empty();
    if (*had_script && !again)
        return refuse(tr("timeline.pack_already_has_choose_another", {script}));
    if (again)
        if (auto ok = may_make_again(on.pack, scene, made_by, replace); !ok)
            return std::unexpected(ok.error());
    const auto listed = run_command(on, "pack.list", {{"kind", "scenes"}});
    if (!listed)
        return std::unexpected(listed.error());
    for (const auto& one : (*listed)["scenes"])
        if (one.value("name", std::string()) == scene && one.contains("script") &&
            one["script"] != script)
            return refuse(tr("timeline.script_already_registers_scene_named",
                             {one["script"].get<std::string>(), scene}));
    std::vector<std::pair<std::string, std::string>> files;
    std::string set_text;
    if (!from.empty()) {
        if (*had_set && !again)
            return refuse(tr("timeline.pack_already_has_choose_another_name", {set}));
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
        if (auto ok = judge_types(tr("timeline.clip", {std::to_string(id)}), clip); !ok)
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
                    return refuse(tr("timeline.clips_id_cannot_changed"));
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
        return tr("timeline.scene");
    if (kind == "encounter")
        return tr("timeline.encounter");
    return kind == "system" ? tr("timeline.star_system") : "a " + kind;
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
        return refuse(tr("timeline.must_time_beats_from_0_such"));
    const double at = args["at"].get<double>();
    const double length =
        (pattern.empty() ? (*timeline)["beats"] : (*timeline)["patterns"][pattern]["beats"])
            .get<double>();
    if (at >= length)
        return refuse(
            tr("timeline.beat_after_ends_beat_give",
               {beats_text(at), (pattern.empty() ? tr("timeline.scene_2") : tr("timeline.pattern")),
                beats_text(length)}));
    const auto w = world_of(on.pack, scene);
    if (!w)
        return std::unexpected(w.error());
    const auto id = next_id(*timeline);
    const std::string body = text_arg(args, "body"), kind = what->kind;
    if (!body.empty() && kind != "particle" && (kind != "movement" || what->moves == "camera"))
        return refuse(tr("timeline.only_movement_body_particles_go", {what->id()}));
    if (args.contains("row") && kind != "sound")
        return refuse(tr("timeline.only_sound_goes_on_row", {what->id()}));
    json clip{{"id", id}, {"at", beats_value(at)}};
    json answer = json::object();
    std::vector<std::pair<std::string, std::string>> files;

    if (kind == "sound" || kind == "music") {
        if (std::ranges::none_of(w->cues, [&](const auto& cue) { return cue.first == what->name; }))
            return refuse(tr("timeline.cannot_put_on_timeline_yet", {what->name}));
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
                    tr("timeline.tune_clip_now_ends_beat",
                       {other.value("cue", std::string()),
                        std::to_string(other.value("id", std::int64_t{0})), beats_text(at),
                        what->name, (faded ? tr("timeline.fades_shorter") : ".")}));
            }
        } else if (args.contains("row")) {
            clip["row"] = args["row"];
            if (auto ok = judge_types(tr("timeline.sound"), clip); !ok)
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
            return refuse(tr("timeline.there_no_movement_named_command", {what->name}));
        if (!camera && body.empty())
            return refuse(
                tr("timeline.movement_moves_body_say_which", {what->name, ids_of_bodies(*w)}));
        if (!camera && !has_body(*w, body))
            return refuse(
                tr("timeline.scene_has_no_body_named_move_has", {body, ids_of_bodies(*w)}));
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
            return refuse(
                tr("timeline.has_2",
                   {(body.empty() ? tr("timeline.say_which_body_give_particles", {what->name})
                                  : tr("timeline.scene_has_no_body_named_2", {body})),
                    ids_of_bodies(*w)}));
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
            return refuse(tr("timeline.body_cannot_give_particles_off", {body, what->name, model}));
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
            why = tr("timeline.scene_played_games_scripts_encounter");
        else if (kind == "picture" || kind == "sprite")
            why = tr("timeline.3d_scene_has_no_clip");
        return refuse(
            tr("timeline.timeline_cannot_play_what_can", {kind_words(kind), example, why}));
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
        for (const auto& [key, value] : answer.items()) {
            if (key != "says" || !held->contains(key)) {
                (*held)[key] = value;
                continue;
            }
            // (What was said of the pack's ledgers stays.)
            for (const auto& sentence : value)
                (*held)[key].push_back(sentence);
        }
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
            return refuse(tr("timeline.timeline_already_has_pattern_named", {name}));
        patterns[name] = {{"beats", args["beats"]}, {"clips", json::array()}};
    } else {
        if (!there)
            return refuse(tr("timeline.timeline_has_no_pattern_named_command", {name}));
        if (command == "pattern.set") {
            patterns[name]["beats"] = args["beats"];
        } else if (command == "pattern.remove") {
            for (const auto& clip : (*timeline)["clips"])
                if (clip.value("pattern", std::string()) == name)
                    return refuse(tr("timeline.pattern_still_used_clip_remove",
                                     {name, std::to_string(clip.value("id", std::int64_t{0}))}));
            patterns.erase(name);
        } else {
            const std::string to = text_arg(args, "to");
            if (patterns.contains(to))
                return refuse(tr("timeline.timeline_already_has_pattern_named", {to}));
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
        return refuse(tr("timeline.clip_has_no_cut_move", {std::to_string(id)}));
    if (room->least > room->most)
        return refuse(tr("timeline.cut_beat_cannot_moved_because", {beats_text(room->at)}));
    const double tempo = (*timeline)["tempo"].get<double>();
    const auto asked =
        args["at"].is_number() ? time_of(args["at"].get<double>(), tempo) : std::optional<double>();
    if (!asked || before(*asked, room->least) || before(room->most, *asked))
        return refuse(
            tr("timeline.cut_beat_can_move_beat", {beats_text(room->at), beats_text(room->least),
                                                   beats_text(room->most), tr(how_timed)}));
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
        return refuse(tr("timeline.scene_not_begun_program_program", {scene}));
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
    const argument scene{"scene", type::text, true, tr("timeline.3d_scenes_name")};
    const argument pattern_name{"name", type::text, true, tr("timeline.patterns_name")};
    const argument clip_id{"id", type::whole, true, tr("timeline.clips_number")};
    all.push_back({"movement.list",
                   false,
                   tr("timeline.movements_values_each_takes"),
                   {},
                   [](studio_session& on, const std::string&, const json&) -> result {
                       auto movements = movement_list(on.pack);
                       if (!movements)
                           return std::unexpected(movements.error());
                       return json{{"movements", std::move(*movements)}};
                   }});
    all.push_back({"sound.list",
                   false,
                   tr("timeline.packs_sound_effects_music_name"),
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
                   tr("timeline.clips_patterns_timeline_scene_whether"),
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
    all.push_back(
        {"timeline.new",
         true,
         tr("timeline.makes_new_timeline_scene_one"),
         {scene,
          {"from", type::text, false, tr("timeline.scene_whose_set_file_copied")},
          {"tempo", type::whole, false, tr("timeline.beats_minute_120")},
          {"beats", type::any, false, tr("timeline.how_long_lasts_beats_20")},
          {"made_by", type::text, false, tr("timeline.program_makes_scene_which_may")},
          {"replace", type::flag, false, tr("timeline.makes_again_though_changed_since")}},
         new_timeline});
    all.push_back(
        {"timeline.made", true, tr("timeline.says_scene_now_program_makes"), {scene}, mark_made});
    all.push_back(
        {"timeline.set",
         true,
         tr("timeline.changes_tempo_length_what_packs"),
         {scene,
          {"tempo", type::whole, false, tr("timeline.beats_minute")},
          {"beats", type::any, false, tr("timeline.how_long_lasts_beats")},
          {"walk_args", type::any, false, tr("timeline.list_arguments_packs_check_plays")}},
         change_timeline});
    all.push_back({"clip.add",
                   true,
                   tr("timeline.adds_clip_answers_number"),
                   {scene,
                    {"clip", type::object, true, tr("timeline.0_beats_8_kind_move")},
                    {"pattern", type::text, false, tr("timeline.pattern_goes_else_playlist")}},
                   change_clip});
    all.push_back(
        {"clip.set",
         true,
         tr("timeline.changes_clip_moves_resizes_values"),
         {scene, clip_id, {"values", type::object, true, tr("timeline.keys_set_null_takes_one")}},
         change_clip});
    all.push_back({"clip.move_cut",
                   true,
                   tr("timeline.moves_cut_between_two_shots"),
                   {scene,
                    {"id", type::whole, true, tr("timeline.number_shot_starts_cut")},
                    {"at", type::any, true, tr("timeline.beat_cut_goes")}},
                   move_cut});
    all.push_back({"timeline.drop",
                   true,
                   tr("timeline.puts_sound_music_movement_model"),
                   {scene,
                    {"name", type::text, true, tr("timeline.resource_sound_effect_door_model")},
                    {"at", type::any, true, tr("timeline.time_beats")},
                    {"body", type::text, false, tr("timeline.body_movement_moves_gives_particles")},
                    {"row", type::whole, false, tr("timeline.row_sound_1_32_first")},
                    {"pattern", type::text, false, tr("timeline.pattern_put_scene_itself")}},
                   drop});
    all.push_back(
        {"clip.remove", true, tr("timeline.takes_clip_away"), {scene, clip_id}, change_clip});
    all.push_back({"pattern.add",
                   true,
                   tr("timeline.new_empty_pattern"),
                   {scene, pattern_name, {"beats", type::any, true, tr("timeline.how_long_beats")}},
                   change_pattern});
    all.push_back({"pattern.set",
                   true,
                   tr("timeline.changes_how_long_pattern"),
                   {scene, pattern_name, {"beats", type::any, true, tr("timeline.how_long_beats")}},
                   change_pattern});
    all.push_back({"pattern.copy",
                   true,
                   tr("timeline.copy_pattern_under_another_name"),
                   {scene, pattern_name, {"to", type::text, true, tr("timeline.copys_name")}},
                   change_pattern});
    all.push_back({"pattern.remove",
                   true,
                   tr("timeline.takes_away_pattern_nothing_uses"),
                   {scene, pattern_name},
                   change_pattern});
}

} // namespace starspeed::studio
