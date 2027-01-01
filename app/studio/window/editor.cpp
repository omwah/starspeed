// A timeline scene in the window: the playlist whose clips are moved and changed, the inspector of
// a clip, the question for a new scene, and the preview's sound. Every change is one of the
// commands of studio/core/timeline_commands.cpp.

#include "studio/core/movements.h"
#include "studio/core/strings.h"
#include "studio/core/timeline_script.h"
#include "studio/window/app.h"
#include "studio/window/resource_panel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <utility>

namespace starspeed::studio {

namespace {

// (In the usual size's points.)
constexpr float usual_names_width = 150, usual_ruler_height = 24, usual_row_height = 30,
                usual_edge_grab = 7;
/// How much of a cut shows before a camera movement that starts with it.
constexpr float usual_cut_sliver = 12;

/// Where the fields of the inspector start: past the label, and no farther than half the panel
/// where the panel is narrow.
void field_column(const char* label) {
    const float words = ImGui::CalcTextSize(label).x + ImGui::GetStyle().ItemSpacing.x;
    const float wide = ImGui::GetContentRegionAvail().x;
    ImGui::SameLine(std::max(words, std::min(px(150), wide * .5f)));
}

/// The last part of a cue's or a movement's name, which is what tells it from the others.
std::string short_name(const std::string& name) {
    const auto dot = name.find('.');
    return dot == std::string::npos ? name : name.substr(dot + 1);
}

std::string beats_said(double beats) {
    char out[32];
    std::snprintf(out, sizeof out, "%.2f", beats);
    return out;
}

const json* movement_of(const json& movements, const json& clip) {
    for (const auto& m : movements)
        if (m["name"] == clip.value("movement", std::string()) &&
            m["version"] == clip.value("version", std::int64_t{1}))
            return &m;
    return nullptr;
}

std::string row_of(const json& clip) {
    const std::string kind = clip.value("kind", std::string());
    if (kind == "move")
        return "body:" + clip.value("body", std::string());
    if (kind == "glow" || kind == "light" || kind == "particles" || kind == "blow" ||
        kind == "animate" || kind == "express" || kind == "hold" || kind == "blast" ||
        (kind == "values" && clip.contains("body")))
        return "fx:" + clip.value("body", std::string());
    if (kind == "values")
        return "values:" + clip.value("cockpit", std::string());
    if (kind == "sound")
        return "sound:" + std::to_string(clip.value("row", std::int64_t{1}));
    if (kind == "cockpit" || kind == "camera_move")
        return "camera";
    if (kind == "choice")
        return "words";
    // (The scene's early end goes beside the fades: most scenes have none, and it needs no row.)
    if (kind == "end")
        return "fade";
    return kind;
}

/// How long a clip is shown as, among the clips of its list (`length`: the list's).
double shown_beats(const json& clips, const json& clip, const json& patterns, double length) {
    const std::string kind = clip.value("kind", std::string());
    const double at = clip.value("at", 0.0);
    if (kind == "pattern") {
        const std::string name = clip.value("pattern", std::string());
        return patterns.contains(name) ? patterns[name].value("beats", 1.0) : 1.0;
    }
    // (A cut lasts until the next one, words with no end until the next words.)
    if (kind == "camera" || kind == "cockpit" || (kind == "words" && !clip.contains("beats"))) {
        double end = length;
        for (const auto& other : clips)
            if (row_of(other) == row_of(clip) && other.value("at", 0.0) > at)
                end = std::min(end, other.value("at", 0.0));
        return end - at;
    }
    if (kind == "sound" || kind == "music")
        return clip.value("beats", 1.0);
    if (kind == "light" && !clip.contains("beats"))
        return std::max(clip.value("fade_in", 0.0), 0.5);
    return clip.value("beats", 0.5);
}

/// A field that keeps what is being typed or dragged until it is left: true when `value` is then
/// another than it was.
template <typename Draw> bool held_field(const char* label, json& value, Draw&& draw) {
    static json editing;
    static ImGuiID editing_id = 0;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", label);
    field_column(label);
    ImGui::SetNextItemWidth(-1);
    ImGui::PushID(label);
    const ImGuiID id = ImGui::GetID("v");
    json now = editing_id == id ? editing : value;
    const bool touched = draw(now);
    bool changed = false;
    if (touched || ImGui::IsItemActivated()) {
        editing = now;
        editing_id = id;
    }
    if (ImGui::IsItemDeactivatedAfterEdit() && editing_id == id) {
        changed = editing != value;
        value = editing;
        editing_id = 0;
    } else if (ImGui::IsItemDeactivated() && editing_id == id) {
        editing_id = 0;
    }
    ImGui::PopID();
    return changed;
}

bool beats_field(const char* label, json& value) {
    return held_field(label, value, [](json& v) {
        float beats = v.get<float>();
        if (!ImGui::DragFloat("##v", &beats, 0.05f, 0, 4000, "%.2f"))
            return false;
        v = std::round(static_cast<double>(beats) * 4) / 4;
        return true;
    });
}

void field_label(const char* label) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", label);
    field_column(label);
    ImGui::SetNextItemWidth(-1);
}

/// Words, over several lines where `tall`.
bool words_field(const char* label, json& value, bool tall = false) {
    return held_field(label, value, [tall](json& v) {
        std::string text = v.is_string() ? v.get<std::string>() : std::string();
        if (!(tall ? ImGui::InputTextMultiline("##v", &text, ImVec2(-1, px(70)))
                   : ImGui::InputText("##v", &text)))
            return false;
        v = text;
        return true;
    });
}

/// Any value, typed as the file has it: what reads as JSON is that, anything else words.
bool typed_field(const char* label, json& value) {
    return held_field(label, value, [](json& v) {
        std::string text = v.is_string() ? v.get<std::string>() : v.dump();
        if (!ImGui::InputText("##v", &text))
            return false;
        const json read = json::parse(text, nullptr, false);
        v = read.is_discarded() ? json(text) : read;
        return true;
    });
}

bool whole_number_field(const char* label, json& value) {
    return held_field(label, value, [](json& v) {
        auto number = v.is_number_integer() ? v.get<std::int64_t>() : std::int64_t{0};
        if (!ImGui::DragScalar("##v", ImGuiDataType_S64, &number, 1.0f))
            return false;
        v = number;
        return true;
    });
}

/// The value typed as `text`: true, false or a whole number, what is between quotes as text, and
/// anything else as the text it is.
json typed_value(const std::string& text) {
    const json read = json::parse(text, nullptr, false);
    return read.is_boolean() || read.is_number_integer() || read.is_string() ? read : json(text);
}

/// A value as the window says it, which typed gives the value again: text as it is, but between
/// quotes where it would be taken for something else; anything else as the file has it.
std::string said(const json& value) {
    if (value.is_string() && typed_value(value.get<std::string>()) == value)
        return value.get<std::string>();
    return value.dump();
}

/// A field that can be typed in or picked from, with an arrow beside it: true when `value` is
/// then another than it was.
bool picked_field(const char* label, json& value, const json& known) {
    bool changed = held_field(label, value, [&known](json& v) {
        std::string text = said(v);
        ImGui::SetNextItemWidth(known.empty() ? -1 : -ImGui::GetFrameHeight() - px(2));
        if (!ImGui::InputText("##v", &text))
            return false;
        v = typed_value(text);
        return true;
    });
    if (known.empty())
        return changed;
    ImGui::SameLine(0, px(2));
    ImGui::PushID(label);
    if (ImGui::BeginCombo("##known", nullptr, ImGuiComboFlags_NoPreview)) {
        for (const auto& one : known)
            if (ImGui::Selectable(said(one).c_str(), one == value) && one != value) {
                value = one;
                changed = true;
            }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

bool choice_field(const char* label, std::string& value,
                  const std::vector<std::pair<std::string, std::string>>& choices) {
    field_label(label);
    ImGui::PushID(label);
    std::string shown = value;
    for (const auto& [key, words] : choices)
        if (key == value)
            shown = words;
    bool changed = false;
    if (ImGui::BeginCombo("##v", shown.c_str())) {
        for (const auto& [key, words] : choices)
            if (ImGui::Selectable(words.c_str(), key == value) && key != value) {
                value = key;
                changed = true;
            }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

} // namespace

std::optional<ImVec2> app::cut_line(std::int64_t id) const {
    const auto found = cut_lines_.find(id);
    if (found == cut_lines_.end())
        return std::nullopt;
    return found->second;
}

void app::read_model() {
    model_ = json();
    movements_ = json::array();
    sounds_ = json{{"sounds", json::array()}, {"music", json::array()}};
    for (const auto& one : scenes_) {
        if (one.name != scene_ || one.script_is != "studio" ||
            !one.script.starts_with("scripts/studio/"))
            continue;
        // (A studio script of another kind, as a list of shots, is no timeline: nothing is said.)
        const auto shown = run_command(on_, "timeline.show", {{"scene", scene_}});
        if (!shown)
            return;
        model_ = (*shown)["timeline"];
        if (const auto list = run("movement.list", json::object(), false))
            movements_ = (*list)["movements"];
        if (const auto list = run("sound.list", json::object(), false))
            sounds_ = *list;
    }
    if (!model_.is_null() && !pattern_.empty() && !model_["patterns"].contains(pattern_))
        pattern_.clear();
}

std::optional<json> app::edit(const std::string& command, json args) {
    args["scene"] = scene_;
    auto done = run(command, args);
    if (!done)
        return done;
    const auto typed = last_command_;
    changed();
    last_command_ = typed;
    can_undo_ = true;
    hint_ = tr("hint.changed");
    hint_bad_ = false;
    return done;
}

bool app::new_timeline(const std::string& name, const std::string& from) {
    json args{{"scene", name}};
    if (!from.empty())
        args["from"] = from;
    if (!run("timeline.new", args))
        return false;
    // (Saved at once: the game finds a scene's script among the pack's files.)
    if (!run("save", json::object()))
        return false;
    can_undo_ = true;
    open_stage();
    read_pack();
    open_scene(name);
    return true;
}

double app::snapped(double beats) const {
    const double step = static_cast<double>(snap_) / 4;
    return std::max(0.0, std::round(beats / step) * step);
}

/// The preview's sound: the ticks run while it plays go to the speakers, others nowhere.
void app::hear() {
    if (!stage_)
        return;
    const bool heard =
        playing_ && !muted_ && window_ && tick_ >= stage_->at() && tick_ - stage_->at() <= 70;
    if (heard && !device_ && SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, preview_rate};
        device_ =
            SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (device_)
            SDL_ResumeAudioStreamDevice(device_);
    }
    if (!heard || !device_) {
        stage_->listen({});
        if (!playing_ && device_)
            SDL_ClearAudioStream(device_);
        return;
    }
    constexpr int bytes_a_second = preview_rate * 4;
    // (A little silence ahead, so that a late frame does not break the sound; and no more than
    // half a second waiting, so that it does not run behind the picture.)
    const int queued = SDL_GetAudioStreamQueued(device_);
    if (queued > bytes_a_second / 2)
        SDL_ClearAudioStream(device_);
    else if (queued == 0) {
        const std::vector<std::int16_t> quiet(static_cast<std::size_t>(preview_rate) / 8);
        SDL_PutAudioStreamData(device_, quiet.data(), static_cast<int>(quiet.size() * 2));
    }
    stage_->listen([to = device_](std::span<const std::int16_t> samples) {
        SDL_PutAudioStreamData(to, samples.data(), static_cast<int>(samples.size_bytes()));
    });
}

void app::drop_resource(const std::string& id, const std::string& row, double beat) {
    const auto* const one = resources_->find(id);
    if (!one)
        return;
    if (model_.is_null()) {
        tell(tr("assets.drop.read_only"));
        return;
    }
    const bool inside = !pattern_.empty();
    const double length = inside ? model_["patterns"][pattern_]["beats"].get<double>()
                                 : model_["beats"].get<double>();
    json args{{"name", id}, {"at", std::clamp(snapped(beat), 0.0, std::max(length - 0.25, 0.0))}};
    if (inside)
        args["pattern"] = pattern_;
    if ((one->kind == "movement" && one->moves != "camera") || one->kind == "particle") {
        if (row.starts_with("body:"))
            args["body"] = row.substr(5);
        else if (row.starts_with("fx:"))
            args["body"] = row.substr(3);
    } else if (one->kind == "sound" && row.starts_with("sound:")) {
        args["row"] = std::stoll(row.substr(6));
    }
    if (const auto done = edit("timeline.drop", args)) {
        resources_->forget();
        for (const auto& words : done->value("says", json::array()))
            say(words.get<std::string>());
        if (done->contains("id"))
            chosen_ = {selection::kind::clip, {}, 0, 0, done->value("id", std::int64_t{0})};
        else if (done->contains("body"))
            chosen_ = {selection::kind::body, done->value("body", std::string())};
    }
}

std::optional<ImVec2> app::playlist_place(const std::string& row, double beat) const {
    const auto found = playlist_rows_.find(row);
    if (found == playlist_rows_.end())
        return std::nullopt;
    return ImVec2(playlist_left_ + static_cast<float>(beat) * playlist_scale_, found->second);
}

/// A resource dragged over the playlist: the rows that can take it are lit, a line stands at the
/// time it would be put at, and let go it is put there. `at` is where beat 0 of the first row is.
void app::drop_on_playlist(const std::vector<std::pair<std::string, std::string>>& rows, ImVec2 at,
                           float scale, double length) {
    playlist_rows_.clear();
    playlist_left_ = at.x;
    playlist_scale_ = scale;
    const float row_height = px(usual_row_height);
    for (std::size_t r = 0; r < rows.size(); ++r)
        playlist_rows_[rows[r].first] = at.y + row_height * (static_cast<float>(r) + .5f);
    const auto* const one = resources_->dragged();
    if (!one)
        return;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const auto under = static_cast<int>(std::floor((mouse.y - at.y) / row_height));
    const std::string row = under >= 0 && under < static_cast<int>(rows.size())
                                ? rows[static_cast<std::size_t>(under)].first
                                : std::string();
    const bool moves_body = one->kind == "movement" && one->moves != "camera";
    const bool given_off = one->kind == "particle";
    const auto takes = [&](const std::string& key) {
        return one->kind == "sound"      ? key.starts_with("sound:")
               : one->kind == "music"    ? key == "music"
               : moves_body              ? key.starts_with("body:")
               : one->kind == "movement" ? key == "camera"
               : given_off               ? key.starts_with("fx:")
                                         : false;
    };
    const ImVec2 corner = ImGui::GetWindowPos();
    const ImVec2 end(corner.x + ImGui::GetWindowWidth(), corner.y + ImGui::GetWindowHeight());
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const float left = std::max(at.x, corner.x + px(usual_names_width));
    ImGui::PushClipRect(ImVec2(left, corner.y + px(usual_ruler_height)), end, true);
    for (std::size_t r = 0; r < rows.size(); ++r)
        if (takes(rows[r].first)) {
            const float y = at.y + row_height * static_cast<float>(r);
            const bool here = rows[r].first == row;
            d->AddRectFilled(ImVec2(left, y + 1), ImVec2(end.x, y + row_height - 1),
                             faded(colour::teal, here ? .38f : .16f));
        }
    ImGui::PopClipRect();
    if (!ImGui::BeginDragDropTargetCustom(ImRect(corner, end), ImGui::GetID("drop")))
        return;
    const bool on_body = row.starts_with("body:") || row.starts_with("fx:");
    const bool listed = one->kind == "sound" || one->kind == "music" || one->kind == "movement" ||
                        one->kind == "model" || given_off;
    const double beat = std::clamp(snapped(static_cast<double>((mouse.x - at.x) / scale)), 0.0,
                                   std::max(length - 0.25, 0.0));
    const std::string words = !listed ? tr("assets.drop.never", {tr("assets.one." + one->kind)})
                              : moves_body && !on_body ? tr("assets.drop.on_body")
                              : given_off && !on_body  ? tr("assets.drop.on_emitter")
                              : one->kind == "model"   ? tr("assets.drop.model", {beats_said(beat)})
                                                       : tr("assets.drop.at", {beats_said(beat)});
    const bool good = listed && ((!moves_body && !given_off) || on_body);
    if (good) {
        const float x = at.x + static_cast<float>(beat) * scale;
        d->AddLine(ImVec2(x, corner.y), ImVec2(x, end.y), colour::teal, px(2));
    }
    ImGui::SetTooltip("%s\n%s", one->title.c_str(), words.c_str());
    const std::string id = one->id();
    const bool let_go =
        ImGui::AcceptDragDropPayload(resource_payload,
                                     ImGuiDragDropFlags_AcceptNoDrawDefaultRect) != nullptr;
    ImGui::EndDragDropTarget();
    if (!let_go)
        return;
    if (!good)
        tell(words);
    else
        dropped_ = {id, row, beat};
}

void app::add_menu(const std::string& row, double beat) {
    const bool inside = !pattern_.empty();
    const json& list = inside ? model_["patterns"][pattern_]["clips"] : model_["clips"];
    const double length = inside ? model_["patterns"][pattern_]["beats"].get<double>()
                                 : model_["beats"].get<double>();
    // (A new clip is 4 beats long, or as long as there is room for on its row.)
    double room = length - beat;
    for (const auto& clip : list)
        if (row_of(clip) == row && clip.value("at", 0.0) > beat)
            room = std::min(room, clip.value("at", 0.0) - beat);
    const double beats = std::clamp(room, 0.25, 4.0);
    const auto add = [&](json clip) {
        clip["at"] = beat;
        json args{{"clip", clip}};
        if (inside)
            args["pattern"] = pattern_;
        if (const auto done = edit("clip.add", args))
            chosen_ = {selection::kind::clip, {}, 0, 0, done->value("id", std::int64_t{0})};
    };
    if (row.starts_with("body:")) {
        const std::string body = row.substr(5);
        if (ImGui::BeginMenu(tr("add.move").c_str())) {
            for (const auto& m : movements_)
                if (m.value("moves", std::string()) != "camera" &&
                    ImGui::MenuItem(m.value("title", std::string()).c_str()))
                    add({{"kind", "move"},
                         {"body", body},
                         {"movement", m["name"]},
                         {"version", m["version"]},
                         {"beats", beats},
                         {"params", first_values(m, set_, body)}});
            ImGui::EndMenu();
        }
    } else if (row == "camera") {
        if (ImGui::BeginMenu(tr("add.camera_move").c_str())) {
            for (const auto& m : movements_)
                if (m.value("moves", std::string()) == "camera" &&
                    ImGui::MenuItem(m.value("title", std::string()).c_str()))
                    add({{"kind", "camera_move"},
                         {"movement", m["name"]},
                         {"version", m["version"]},
                         {"beats", beats},
                         {"params", first_values(m, set_, {})}});
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(tr("add.camera").c_str())) {
            for (const auto whole = set_.value("cameras", json::object());
                 const auto& [id, camera] : whole.items())
                if (ImGui::MenuItem(id.c_str()))
                    add({{"kind", "camera"}, {"camera", id}});
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(tr("add.cockpit").c_str())) {
            const json cockpits = set_.value("cockpits", json::object());
            if (cockpits.empty())
                ImGui::TextUnformatted(tr("add.none").c_str());
            for (const auto& [id, cockpit] : cockpits.items())
                if (ImGui::MenuItem(id.c_str()))
                    add({{"kind", "cockpit"}, {"cockpit", id}});
            ImGui::EndMenu();
        }
    } else if (row.starts_with("fx:")) {
        const std::string body = row.substr(3);
        if (ImGui::MenuItem(tr("add.glow").c_str()))
            add({{"kind", "glow"}, {"body", body}, {"level", 100}});
        if (const auto lights = lights_of_body(body);
            !lights.empty() && ImGui::BeginMenu(tr("add.light").c_str())) {
            for (const auto& id : lights)
                if (ImGui::MenuItem(id.c_str()))
                    add({{"kind", "light"},
                         {"body", body},
                         {"light", id},
                         {"level", 0},
                         {"beats", beats}});
            ImGui::EndMenu();
        }
        if (const auto emitters = emitters_of_body(body);
            !emitters.empty() && ImGui::BeginMenu(tr("add.particles").c_str())) {
            for (const auto& id : emitters)
                if (ImGui::MenuItem(id.c_str()))
                    add({{"kind", "particles"}, {"body", body}, {"emitter", id}, {"level", 100}});
            ImGui::EndMenu();
        }
        if (const auto clips = clips_of_body(body);
            !clips.empty() && ImGui::BeginMenu(tr("add.animate").c_str())) {
            for (const auto& id : clips)
                if (ImGui::MenuItem(id.c_str()))
                    add({{"kind", "animate"}, {"body", body}, {"clip", id}, {"beats", beats}});
            ImGui::EndMenu();
        }
        if (const auto looks = expressions_of_body(body);
            !looks.empty() && ImGui::BeginMenu(tr("add.express").c_str())) {
            for (const auto& id : looks)
                if (ImGui::MenuItem(id.c_str()))
                    add({{"kind", "express"},
                         {"body", body},
                         {"expression", id},
                         {"beats", beats},
                         {"blend", 0.5}});
            ImGui::EndMenu();
        }
        // (Held by a part of another body whose model has any.)
        if (const auto holders = holders_of(body);
            !holders.empty() && ImGui::BeginMenu(tr("add.hold").c_str())) {
            for (const auto& by : holders)
                if (ImGui::BeginMenu(by.c_str())) {
                    for (const auto& part : parts_of_body(by))
                        if (ImGui::MenuItem(part.c_str()))
                            add({{"kind", "hold"}, {"body", body}, {"by", by}, {"part", part}});
                    ImGui::EndMenu();
                }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem(tr("add.blow").c_str()))
            add({{"kind", "blow"}, {"body", body}});
        if (ImGui::MenuItem(tr("add.blast").c_str()))
            add({{"kind", "blast"}, {"body", body}});
        if (ImGui::MenuItem(tr("add.lights").c_str()))
            add({{"kind", "values"}, {"body", body}, {"values", {{"lights", 255}}}});
    } else if (row.starts_with("values:")) {
        if (ImGui::MenuItem(tr("add.values").c_str()))
            add({{"kind", "values"}, {"cockpit", row.substr(7)}, {"values", {{"speed", 0}}}});
    } else if (row == "words") {
        if (ImGui::MenuItem(tr("add.words").c_str()))
            add({{"kind", "words"}, {"text", tr("new.words")}, {"beats", beats}});
        if (ImGui::MenuItem(tr("add.choice").c_str()))
            add({{"kind", "choice"},
                 {"answers", json::array({tr("new.yes"), tr("new.no")})},
                 {"default", 1}});
    } else if (row == "fade") {
        if (ImGui::MenuItem(tr("add.fade_out").c_str()))
            add({{"kind", "fade"}, {"fade", "out"}, {"beats", beats}});
        if (ImGui::MenuItem(tr("add.fade_in").c_str()))
            add({{"kind", "fade"}, {"fade", "in"}, {"beats", beats}});
    } else if (row == "drive") {
        if (ImGui::MenuItem(tr("add.drive").c_str()))
            add({{"kind", "drive"}, {"level", 100}});
    } else if (row == "shake") {
        if (ImGui::MenuItem(tr("add.shake").c_str()))
            add({{"kind", "shake"}, {"amount", 80}, {"beats", std::min(beats, 1.0)}});
    } else if (row.starts_with("sound:") || row == "music") {
        const bool music = row == "music";
        if (ImGui::BeginMenu(tr(music ? "add.music" : "add.sound").c_str())) {
            const json& cues = sounds_[music ? "music" : "sounds"];
            if (cues.empty())
                ImGui::TextUnformatted(tr("add.none").c_str());
            for (const auto& cue : cues)
                if (ImGui::MenuItem(cue.get<std::string>().c_str())) {
                    if (music)
                        add({{"kind", "music"}, {"cue", cue}, {"beats", std::max(room, 0.25)}});
                    else
                        add({{"kind", "sound"}, {"cue", cue}, {"row", std::stoll(row.substr(6))}});
                }
            ImGui::EndMenu();
        }
    } else if (row == "pattern") {
        if (ImGui::BeginMenu(tr("add.pattern").c_str())) {
            if (model_["patterns"].empty())
                ImGui::TextUnformatted(tr("add.none").c_str());
            for (const auto& [name, pattern] : model_["patterns"].items())
                if (ImGui::MenuItem(name.c_str()))
                    add({{"kind", "pattern"}, {"pattern", name}});
            ImGui::EndMenu();
        }
    }
}

void app::timeline_playlist() {
    // ---- what is shown, the snap and the length
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr("edit.showing").c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(170));
    const std::string shown =
        pattern_.empty() ? tr("edit.the_scene") : tr("edit.pattern", {pattern_});
    if (ImGui::BeginCombo("##showing", shown.c_str())) {
        if (ImGui::Selectable(tr("edit.the_scene").c_str(), pattern_.empty()))
            pattern_.clear();
        for (const auto& [name, pattern] : model_["patterns"].items())
            if (ImGui::Selectable(tr("edit.pattern", {name}).c_str(), pattern_ == name))
                pattern_ = name;
        ImGui::EndCombo();
    }
    same_line_if_fits(button_width(tr("edit.new_pattern").c_str()));
    if (ImGui::Button(tr("edit.new_pattern").c_str())) {
        std::string name = "pattern1";
        for (int i = 2; model_["patterns"].contains(name); ++i)
            name = "pattern" + std::to_string(i);
        if (edit("pattern.add", {{"name", name}, {"beats", 4}}))
            pattern_ = name;
    }
    same_line_if_fits(ImGui::CalcTextSize(tr("edit.snap").c_str()).x + px(138), px(20));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr("edit.snap").c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(130));
    const char* const snaps[] = {"edit.snap_quarter", "edit.snap_beat", "edit.snap_bar"};
    const int quarters[] = {1, 4, 16};
    int at_snap = snap_ == 16 ? 2 : snap_ == 4 ? 1 : 0;
    if (ImGui::BeginCombo("##snap", tr(snaps[at_snap]).c_str())) {
        for (int i = 0; i < 3; ++i)
            if (ImGui::Selectable(tr(snaps[i]).c_str(), i == at_snap))
                snap_ = quarters[i];
        ImGui::EndCombo();
    }
    same_line_if_fits(ImGui::CalcTextSize(tr("edit.length").c_str()).x + px(88), px(20));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr("edit.length").c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(80));
    const bool inside = !pattern_.empty();
    const json& patterns = model_["patterns"];
    const json list = inside ? patterns[pattern_]["clips"] : model_["clips"];
    const double length =
        inside ? patterns[pattern_]["beats"].get<double>() : model_["beats"].get<double>();
    float typed_length = static_cast<float>(length);
    ImGui::InputFloat("##length", &typed_length, 0, 0, "%g", ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::IsItemDeactivatedAfterEdit() && typed_length != static_cast<float>(length)) {
        if (inside)
            edit("pattern.set", {{"name", pattern_}, {"beats", typed_length}});
        else
            edit("timeline.set", {{"beats", typed_length}});
        return; // (the timeline has been read again)
    }
    usage_hint(tr("edit.hint").c_str());

    // ---- the rows
    std::vector<std::pair<std::string, std::string>> rows; // key, words
    rows.emplace_back("camera", tr("row.camera"));
    for (const auto& body : set_.value("bodies", json::array())) {
        const auto id = body.value("id", std::string());
        rows.emplace_back("body:" + id, id);
        rows.emplace_back("fx:" + id, tr("row.effects", {id}));
    }
    for (const auto whole = set_.value("cockpits", json::object());
         const auto& [id, cockpit] : whole.items())
        rows.emplace_back("values:" + id, tr("row.instruments", {id}));
    if (!inside)
        rows.emplace_back("pattern", tr("row.patterns"));
    for (const char* key : {"words", "fade", "drive", "shake"})
        rows.emplace_back(key, tr(std::string("row.") + key));
    std::int64_t sound_rows = 2;
    for (const auto& clip : list)
        if (clip.value("kind", std::string()) == "sound")
            sound_rows = std::max(sound_rows, clip.value("row", std::int64_t{1}) + 1);
    for (std::int64_t i = 1; i <= std::min<std::int64_t>(sound_rows, 32); ++i)
        rows.emplace_back("sound:" + std::to_string(i), tr("row.sound", {std::to_string(i)}));
    rows.emplace_back("music", tr("row.music"));

    ImGui::BeginChild("clips", ImVec2(0, std::max(ImGui::GetContentRegionAvail().y, px(100))),
                      ImGuiChildFlags_None,
                      ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGuiIO& io = ImGui::GetIO();
    const float names_width = px(usual_names_width), ruler_height = px(usual_ruler_height),
                row_height = px(usual_row_height), edge_grab = hit(usual_edge_grab),
                cut_sliver = px(usual_cut_sliver);
    const float view = ImGui::GetContentRegionAvail().x - names_width - px(24);
    const float fitted = std::max(view, px(100)) / static_cast<float>(length);
    if (ImGui::IsWindowHovered() && io.MouseWheel != 0) {
        if (io.KeyCtrl)
            zoom_ = std::clamp((zoom_ > 0 ? zoom_ : fitted) * std::pow(1.2f, io.MouseWheel), fitted,
                               std::max(px(400), fitted));
        else if (io.KeyShift)
            ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseWheel * px(80));
        else
            ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseWheel * row_height);
    }
    const float scale = zoom_ > 0 ? zoom_ : fitted; // points a beat
    const float height = ruler_height + row_height * static_cast<float>(rows.size()) + px(4);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("area",
                           ImVec2(names_width + static_cast<float>(length) * scale + px(24),
                                  std::max(height, ImGui::GetContentRegionAvail().y)),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 corner = ImGui::GetWindowPos();
    const float bottom = corner.y + ImGui::GetWindowHeight();
    const float right = corner.x + ImGui::GetWindowWidth();
    const float left = origin.x + names_width;
    const float top = origin.y + ImGui::GetScrollY();
    const float names = origin.x + ImGui::GetScrollX();
    const auto x_of = [&](double beat) { return left + static_cast<float>(beat) * scale; };
    const auto beat_of = [&](float x) { return static_cast<double>((x - left) / scale); };
    const auto y_of = [&](std::size_t row) {
        return origin.y + ruler_height + row_height * static_cast<float>(row);
    };
    const int row_under =
        static_cast<int>(std::floor((io.MousePos.y - origin.y - ruler_height) / row_height));
    const bool on_ruler = io.MousePos.y < top + ruler_height;

    d->AddRectFilled(ImVec2(left, top), ImVec2(right, bottom), colour::back);
    for (std::size_t r = 0; r < rows.size(); ++r)
        d->AddLine(ImVec2(left, y_of(r) + row_height), ImVec2(right, y_of(r) + row_height),
                   colour::raised);
    for (int b = 0; static_cast<double>(b) <= length; ++b) {
        const bool bar = b % 4 == 0;
        if (!bar && scale < px(9))
            continue;
        const float x = x_of(b);
        d->AddLine(ImVec2(x, top + (bar ? px(2) : ruler_height - px(7))), ImVec2(x, bottom),
                   bar ? colour::line : colour::raised);
        if (bar && (scale * 4 >= px(28) || b % 16 == 0))
            d->AddText(ImVec2(x + px(4), top + px(3)), colour::text,
                       std::to_string(b / 4 + 1).c_str());
    }
    d->AddRectFilled(ImVec2(x_of(length), top + ruler_height), ImVec2(right, bottom),
                     faded(colour::panel, .7f));

    // ---- the clips
    std::int64_t under = 0, cut_under = 0;
    bool under_edge = false;
    // (Camera movements are drawn over the cuts, which last until the next thing on their row.)
    std::vector<const json*> drawn;
    for (const auto& clip : list)
        drawn.push_back(&clip);
    std::ranges::stable_partition(drawn, [](const json* clip) {
        return clip->value("kind", std::string()) != "camera_move";
    });
    const json given = json::parse(given_, nullptr, false);
    for (const json* const one : drawn) {
        const json& clip = *one;
        const auto id = clip.value("id", std::int64_t{0});
        const std::string kind = clip.value("kind", std::string());
        std::string row = row_of(clip);
        double at = clip.value("at", 0.0);
        double beats = shown_beats(list, clip, patterns, length);
        if (drag_.clip == id && drag_.moved && !drag_.cut) {
            at = drag_.at;
            row = drag_.row;
            if (drag_.resize)
                beats = drag_.beats;
        }
        if (drag_.cut && drag_.moved && is_shot(clip)) {
            // (The shots at both sides of the cut as they will be.)
            const auto room = cut_of(list, drag_.clip, length);
            const bool moving = kind == "camera_move";
            if (room && same_beat(at, room->at)) {
                if (moving)
                    beats += at - drag_.at;
                at = drag_.at;
                if (!moving)
                    beats = shown_beats(list, clip, patterns, length) + room->at - drag_.at;
            } else if (room && at < room->at && same_beat(at + beats, room->at)) {
                beats = drag_.at - at;
            }
        }
        const auto found =
            std::ranges::find_if(rows, [&](const auto& r) { return r.first == row; });
        if (found == rows.end())
            continue;
        const float y = y_of(static_cast<std::size_t>(found - rows.begin()));
        float a = x_of(at), b = std::max(x_of(at + beats), a + hit(8));
        // (Where a cut starts with a camera movement, the cut keeps a sliver at the front, so
        // that it can still be taken.)
        const bool shares = std::ranges::any_of(list, [&](const json& other) {
            const std::string is = other.value("kind", std::string());
            return row == "camera" && other.value("at", 0.0) == clip.value("at", 0.0) &&
                   (kind == "camera_move" ? is == "camera" || is == "cockpit"
                                          : is == "camera_move") &&
                   drag_.clip != id;
        });
        if (shares && kind == "camera_move")
            a += cut_sliver;
        else if (shares)
            b = a + cut_sliver;
        const bool resizes = clip.contains("beats") || kind == "move" || kind == "music";
        const bool over = hovered && !on_ruler && io.MousePos.x >= a && io.MousePos.x < b &&
                          io.MousePos.y >= y + px(2) && io.MousePos.y < y + row_height - px(2);
        if (over) {
            under = id;
            under_edge = resizes && io.MousePos.x > b - edge_grab;
        }
        const ImU32 mark =
            kind == "camera" || kind == "cockpit" || kind == "camera_move" ? colour::camera
            : kind == "move"                                               ? colour::craft
            : kind == "sound"                                              ? colour::sound
            : kind == "words" || kind == "choice" || kind == "pattern"     ? colour::words
                                                                           : colour::effect;
        const ImVec2 from(a + 1, y + px(3)), to(b - 1, y + row_height - px(3));
        // (A clip that what the script is given now leaves out is drawn pale.)
        const bool left_out = !played_with(clip, given);
        const float strength = left_out ? .35f : 1.0f;
        d->AddRectFilled(from, to, faded(mark, (over ? .45f : .3f) * strength), px(4));
        d->AddRectFilled(from, ImVec2(a + px(4), to.y), faded(mark, strength), px(2));
        // (A clip of one way the scene is played: a dashed line along its top and foot, of which
        // only what is in sight is drawn: a long scene drawn near has many dashes.)
        if (clip.contains("when")) {
            const float dash = px(8), hidden = std::max(left - a, 0.0f);
            for (float x = a + px(2) + dash * std::floor(hidden / dash);
                 x < std::min(b - px(2), right); x += dash) {
                const float until = std::min(x + dash / 2, b - px(2));
                d->AddLine(ImVec2(x, from.y), ImVec2(until, from.y), colour::amber, px(1.5f));
                d->AddLine(ImVec2(x, to.y), ImVec2(until, to.y), colour::amber, px(1.5f));
            }
        }
        // (A movement cut short: a torn end.)
        if (clip.contains("over"))
            for (float h = from.y; h + px(6) <= to.y + .5f; h += px(6)) {
                d->AddLine(ImVec2(b - px(2), h), ImVec2(b - px(7), h + px(3)), colour::amber,
                           px(1.5f));
                d->AddLine(ImVec2(b - px(7), h + px(3)), ImVec2(b - px(2), h + px(6)),
                           colour::amber, px(1.5f));
            }
        // (The fades of a sound, as slopes at its ends.)
        const float in = static_cast<float>(clip.value("fade_in", 0.0)) * scale;
        const float out = static_cast<float>(clip.value("fade_out", 0.0)) * scale;
        if (in > 0)
            d->AddLine(ImVec2(a + 1, to.y - 1), ImVec2(a + in, from.y + 1), mark, px(2));
        if (out > 0)
            d->AddLine(ImVec2(b - out, from.y + 1), ImVec2(b - 1, to.y - 1), mark, px(2));
        if (chosen_.what == selection::kind::clip && chosen_.clip == id)
            d->AddRect(ImVec2(a + 1, y + px(2)), ImVec2(b - 1, y + row_height - px(2)),
                       colour::cream, px(4), px(2));
        std::string label;
        if (kind == "move" || kind == "camera_move") {
            const json* const m = movement_of(movements_, clip);
            label = m ? m->value("title", std::string()) : clip.value("movement", std::string());
        } else if (kind == "camera") {
            label = clip.value("camera", std::string());
        } else if (kind == "pattern") {
            label = clip.value("pattern", std::string());
        } else if (kind == "sound" || kind == "music") {
            label = short_name(clip.value("cue", std::string()));
        } else if (kind == "cockpit") {
            label = clip.value("cockpit", std::string());
        } else if (kind == "words") {
            label = clip.value("text", std::string());
        } else if (kind == "choice") {
            for (const auto& answer : clip.value("answers", json::array()))
                label += (label.empty() ? "" : " / ") + answer.get<std::string>();
        } else if (kind == "values") {
            for (const auto whole = clip.value("values", json::object());
                 const auto& [key, value] : whole.items())
                label += (label.empty() ? "" : ", ") + key;
        } else if (kind == "fade") {
            label = tr(clip.value("fade", std::string("out")) == "in" ? "label.fade_in"
                                                                      : "label.fade_out");
        } else {
            label = kind == "light"       ? clip.value("light", std::string())
                    : kind == "particles" ? clip.value("emitter", std::string())
                    : kind == "animate"   ? clip.value("clip", std::string())
                    : kind == "express"   ? clip.value("expression", std::string())
                    : kind == "hold"
                        ? clip.value("by", std::string()) + ": " + clip.value("part", std::string())
                        : tr("label." + kind);
            if (clip.contains("level"))
                label += " " + clip["level"].dump();
        }
        if (const std::string title = clip.value("title", std::string()); !title.empty())
            label = title;
        std::vector<std::string> tips;
        if (clip.contains("when")) {
            const json& when = clip["when"];
            const bool is = when.contains("is");
            tips.push_back(tr(is ? "clip.tip_when" : "clip.tip_except",
                              {when.value("arg", std::string()),
                               said(when.value(is ? "is" : "is_not", json()))}));
            if (left_out)
                tips.push_back(tr("clip.tip_left_out"));
        }
        if (clip.contains("over"))
            tips.push_back(tr("clip.tip_cut", {beats_said(clip.value("over", 0.0))}));
        if (clip.contains("note"))
            tips.push_back(clip.value("note", std::string()));
        if (over && drag_.clip == 0 && !tips.empty()) {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(px(360));
            for (const auto& tip : tips)
                ImGui::TextUnformatted(tip.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        const ImVec4 room(a, y, b - px(3), y + row_height);
        if (b - a > cut_sliver)
            d->AddText(nullptr, 0, ImVec2(a + px(8), y + px(7)), colour::text, label.c_str(),
                       nullptr, 0, &room);
    }
    // (The cut between two shots, taken by its line; with Shift, the clip under the pointer is.)
    if (hovered && !on_ruler && !io.KeyShift && drag_.clip == 0 && row_under == 0) {
        float nearest = edge_grab;
        for (const auto& clip : list) {
            const auto id = clip.value("id", std::int64_t{0});
            const auto room = cut_of(list, id, length);
            if (room && std::abs(io.MousePos.x - x_of(room->at)) <= nearest) {
                nearest = std::abs(io.MousePos.x - x_of(room->at));
                cut_under = id;
            }
        }
    }
    if (under_edge || cut_under != 0 || (drag_.clip != 0 && (drag_.resize || drag_.cut)))
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);

    cut_lines_.clear();
    for (const auto& clip : list)
        if (const auto id = clip.value("id", std::int64_t{0}); cut_of(list, id, length))
            cut_lines_[id] = ImVec2(x_of(cut_of(list, id, length)->at), y_of(0) + row_height / 2);

    // ---- the moment shown
    if (!inside) {
        const double beat = ticks_a_second * 60.0 / std::max(beats_a_minute_, 1.0f);
        const float head = x_of(static_cast<double>(tick_) / beat);
        d->AddLine(ImVec2(head, top + px(2)), ImVec2(head, bottom), colour::cream, px(2));
        d->AddTriangleFilled(ImVec2(head - px(6), top), ImVec2(head + px(6), top),
                             ImVec2(head, top + px(11)), colour::cream);
    }

    // ---- the names, which stay as it scrolls
    d->AddRectFilled(ImVec2(names, top), ImVec2(names + names_width, bottom), colour::panel);
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const float y = y_of(r);
        if (y < top + ruler_height - px(4))
            continue;
        d->AddRectFilled(ImVec2(names, y + 1),
                         ImVec2(names + names_width - px(2), y + row_height - 1), colour::raised);
        d->AddText(font.bold, px(readable(15)), ImVec2(names + px(10), y + px(7)), colour::text,
                   rows[r].second.c_str());
    }

    // ---- the pointer
    const std::string row = row_under >= 0 && row_under < static_cast<int>(rows.size())
                                ? rows[static_cast<std::size_t>(row_under)].first
                                : std::string();
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && cut_under != 0) {
        const auto room = cut_of(list, cut_under, length);
        drag_ = {cut_under, false, true, room->at, 0, "camera", io.MousePos.x, false};
        chosen_ = {selection::kind::clip, {}, 0, 0, cut_under};
    } else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && under != 0) {
        for (const auto& clip : list)
            if (clip.value("id", std::int64_t{0}) == under) {
                drag_ = {under,
                         under_edge,
                         false,
                         clip.value("at", 0.0),
                         clip.value("beats", 1.0),
                         row_of(clip),
                         io.MousePos.x,
                         false};
                chosen_ = {selection::kind::clip, {}, 0, 0, under};
                if (!inside) {
                    playing_ = false;
                    const double beat = ticks_a_second * 60.0 / std::max(beats_a_minute_, 1.0f);
                    seek(std::llround(clip.value("at", 0.0) * beat));
                }
            }
    } else if (active && drag_.clip == 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left) && !inside &&
               io.MouseClickedPos[0].x >= left) {
        playing_ = false;
        const double beat = ticks_a_second * 60.0 / std::max(beats_a_minute_, 1.0f);
        seek(std::llround(std::max(0.0, beat_of(io.MousePos.x)) * beat));
    }
    bool dropped = false;
    if (drag_.clip != 0) {
        if (std::abs(io.MousePos.x - drag_.from) > px(3))
            drag_.moved = true;
        for (const auto& clip : list) {
            if (clip.value("id", std::int64_t{0}) != drag_.clip || !drag_.moved)
                continue;
            const double moved = static_cast<double>((io.MousePos.x - drag_.from) / scale);
            if (drag_.cut) {
                if (const auto room = cut_of(list, drag_.clip, length))
                    drag_.at = std::clamp(snapped(room->at + moved), room->least,
                                          std::max(room->least, room->most));
            } else if (drag_.resize) {
                drag_.beats = std::max(0.25, snapped(clip.value("beats", 1.0) + moved));
            } else {
                drag_.at = snapped(clip.value("at", 0.0) + moved);
                // (A movement may go to another body, a sound to another row.)
                const std::string kind = clip.value("kind", std::string());
                const std::string now = row_of(clip);
                const auto colon = now.find(':');
                if (colon != std::string::npos && row.starts_with(now.substr(0, colon + 1)))
                    drag_.row = row;
            }
        }
        dropped = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    }
    // (A cut lasts until the next thing, so the camera's row is added to over it too.)
    const bool over_cut = row == "camera" && std::ranges::any_of(list, [&](const json& clip) {
                              const std::string kind = clip.value("kind", std::string());
                              return clip.value("id", std::int64_t{0}) == under &&
                                     (kind == "camera" || kind == "cockpit");
                          });
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && (under == 0 || over_cut) &&
        !row.empty()) {
        menu_row_ = row;
        menu_beat_ = std::min(snapped(beat_of(io.MousePos.x) - static_cast<double>(snap_) / 8),
                              std::max(0.0, length - 0.25));
        ImGui::OpenPopup("add");
    }
    drop_on_playlist(rows, ImVec2(left, origin.y + ruler_height), scale, length);
    ImGui::EndChild();
    if (dropped_) {
        const auto [id, onto, beat] = *std::exchange(dropped_, std::nullopt);
        drop_resource(id, onto, beat);
        return; // (the timeline has been read again)
    }
    if (dropped) {
        const clip_drag held = drag_;
        drag_ = {};
        if (held.cut && held.moved) {
            const auto room = cut_of(list, held.clip, length);
            if (room && room->at != held.at)
                edit("clip.move_cut", {{"id", held.clip}, {"at", held.at}});
            return;
        }
        if (held.moved) {
            json values = json::object();
            if (held.resize) {
                values["beats"] = held.beats;
            } else {
                values["at"] = held.at;
                if (held.row.starts_with("body:"))
                    values["body"] = held.row.substr(5);
                else if (held.row.starts_with("fx:"))
                    values["body"] = held.row.substr(3);
                else if (held.row.starts_with("values:"))
                    values["cockpit"] = held.row.substr(7);
                else if (held.row.starts_with("sound:"))
                    values["row"] = std::stoll(held.row.substr(6));
            }
            edit("clip.set", {{"id", held.clip}, {"values", values}});
            return;
        }
    }
    // (The menu belongs to the child window it was opened in.)
    ImGui::BeginChild("clips");
    if (ImGui::BeginPopup("add")) {
        add_menu(menu_row_, menu_beat_);
        ImGui::EndPopup();
    }
    ImGui::EndChild();
}

/// The clip chosen and the pattern it is in (empty: the scene itself); null where none is.
std::pair<const json*, std::string> app::chosen_clip() const {
    if (chosen_.what != selection::kind::clip || model_.is_null())
        return {};
    for (const auto& clip : model_["clips"])
        if (clip.value("id", std::int64_t{0}) == chosen_.clip)
            return {&clip, {}};
    for (const auto& [name, pattern] : model_["patterns"].items())
        for (const auto& clip : pattern["clips"])
            if (clip.value("id", std::int64_t{0}) == chosen_.clip)
                return {&clip, name};
    return {};
}

void app::clip_inspector() {
    const auto [found, inside] = chosen_clip();
    if (!found)
        return;
    const json clip = *found;
    const std::string kind = clip.value("kind", std::string());
    ImGui::PushFont(font.bold, 17);
    ImGui::TextUnformatted(kind == "move" ? tr("clip.move", {clip.value("body", "")}).c_str()
                                          : tr("clip." + kind).c_str());
    ImGui::PopFont();
    ImGui::Separator();

    json values = json::object(); // what is to be changed
    bool remove = false, open = false, copy = false;
    std::optional<path_edit> dragged; // by a handle of the path
    // (A clip's name is at the top; its note, which is tall, below what is changed more often.)
    const auto own_words = [&](const char* key, const char* label, bool tall) {
        json text = clip.value(key, std::string());
        if (words_field(tr(label).c_str(), text, tall))
            values[key] = text.get<std::string>().empty() ? json() : text;
    };
    own_words("title", "clip.title", false);
    json at = clip.value("at", 0.0);
    if (beats_field(tr("clip.at").c_str(), at))
        values["at"] = at;
    if (kind == "sound" || kind == "music") {
        bool to_end = !clip.contains("beats");
        if (ImGui::Checkbox(tr("clip.to_its_end").c_str(), &to_end)) {
            values["beats"] = to_end ? json() : json(1);
            if (to_end)
                values["fade_out"] = json();
        }
    }
    if (kind == "words" || kind == "glow" || kind == "particles" || kind == "values" ||
        kind == "drive") {
        bool over_time = clip.contains("beats");
        if (ImGui::Checkbox(tr(kind == "words" ? "clip.has_end" : "clip.over_time").c_str(),
                            &over_time))
            values["beats"] = over_time ? json(1) : json();
    }
    if (kind == "light" || kind == "animate" || kind == "express") {
        bool goes_back = clip.contains("beats");
        if (ImGui::Checkbox(tr("clip.goes_back").c_str(), &goes_back)) {
            // (Long enough for its fade.)
            values["beats"] = goes_back ? json(std::max(clip.value("fade_in", 0.0), 1.0)) : json();
            if (!goes_back)
                values["fade_out"] = json();
        }
    }
    if (kind == "move") {
        movement_length_fields(clip, values);
    } else if (clip.contains("beats") && kind != "pattern") {
        json beats = clip.value("beats", 1.0);
        if (beats_field(tr("clip.beats").c_str(), beats))
            values["beats"] = beats;
    }
    // (A pattern's use is played as a whole: its own clips can say when.)
    if (kind != "pattern")
        when_fields(clip, values);

    if (kind == "move" || kind == "camera_move") {
        const bool camera = kind == "camera_move";
        std::vector<std::pair<std::string, std::string>> choices;
        for (const auto& m : movements_)
            if ((m.value("moves", std::string()) == "camera") == camera)
                choices.emplace_back(m["name"].get<std::string>() + "@" + m["version"].dump(),
                                     m.value("title", std::string()) + " (" +
                                         m["name"].get<std::string>() + " " + m["version"].dump() +
                                         ")");
        std::string now = clip.value("movement", std::string()) + "@" +
                          std::to_string(clip.value("version", std::int64_t{1}));
        if (choice_field(tr("clip.movement").c_str(), now, choices))
            for (const auto& m : movements_)
                if (m["name"].get<std::string>() + "@" + m["version"].dump() == now) {
                    values["movement"] = m["name"];
                    values["version"] = m["version"];
                    values["params"] = first_values(m, set_, clip.value("body", std::string()));
                }
        const json* const movement = movement_of(movements_, clip);
        json params = clip.value("params", json::object());
        dragged = movement ? inspector_path(clip, *movement) : std::nullopt;
        bool params_changed = false;
        for (const auto& param : movement ? (*movement)["params"] : json::array()) {
            const std::string name = param["name"], type = param["type"];
            const bool given = params.contains(name);
            if (!given && !param.contains("default")) {
                // (A value that may be left out: a box that puts it in.)
                if (ImGui::Button((tr("clip.set") + " " + name).c_str())) {
                    params[name] =
                        type == "number" ? json(std::int64_t{0}) : json::array({0, 0, 0});
                    params_changed = true;
                }
                continue;
            }
            json value = given ? params[name] : param["default"];
            bool changed = false;
            if (type == "number") {
                changed = held_field(name.c_str(), value, [](json& v) {
                    auto number = v.get<std::int64_t>();
                    if (!ImGui::DragScalar("##v", ImGuiDataType_S64, &number, 5.0f))
                        return false;
                    v = number;
                    return true;
                });
            } else if (type == "body") {
                std::vector<std::pair<std::string, std::string>> bodies;
                for (const auto& body : set_.value("bodies", json::array()))
                    bodies.emplace_back(body.value("id", ""), body.value("id", ""));
                // (And those of its star system that the scene has.)
                for (const char* id : {"sys.world", "sys.world_still", "sys.second", "sys.sun"})
                    if (stage_ && stage_->body(id))
                        bodies.emplace_back(id, id);
                std::string body = value.is_string() ? value.get<std::string>() : std::string();
                if ((changed = choice_field(name.c_str(), body, bodies)))
                    value = body;
            } else if (type == "choice") {
                std::vector<std::pair<std::string, std::string>> words;
                for (const auto& word : param.value("choices", json::array()))
                    words.emplace_back(word.get<std::string>(), word.get<std::string>());
                std::string now = value.is_string() ? value.get<std::string>() : std::string();
                if ((changed = choice_field(name.c_str(), now, words)))
                    value = now;
            } else if (type == "flag") {
                bool on = value.is_boolean() && value.get<bool>();
                if ((changed = ImGui::Checkbox(name.c_str(), &on)))
                    value = on;
            } else if (value.is_array() && value.size() == 3) {
                changed = held_field(name.c_str(), value, [](json& v) {
                    std::int64_t three[3] = {v[0].get<std::int64_t>(), v[1].get<std::int64_t>(),
                                             v[2].get<std::int64_t>()};
                    if (!ImGui::DragScalarN("##v", ImGuiDataType_S64, three, 3, 10.0f))
                        return false;
                    v = json::array({three[0], three[1], three[2]});
                    return true;
                });
            } else {
                // (A place found from a body, typed as the set file has it.)
                changed = held_field(name.c_str(), value, [](json& v) {
                    std::string text = v.is_string() ? v.get<std::string>() : v.dump();
                    if (!ImGui::InputText("##v", &text))
                        return false;
                    const json read = json::parse(text, nullptr, false);
                    v = read.is_discarded() ? json(text) : read;
                    return true;
                });
            }
            if (changed) {
                params[name] = value;
                params_changed = true;
            }
        }
        if (params_changed)
            values["params"] = params;
    } else if (kind == "camera") {
        std::vector<std::pair<std::string, std::string>> cameras;
        for (const auto whole = set_.value("cameras", json::object());
             const auto& [id, camera] : whole.items())
            cameras.emplace_back(id, id);
        std::string camera = clip.value("camera", std::string());
        if (choice_field(tr("clip.camera_name").c_str(), camera, cameras))
            values["camera"] = camera;
        json blend = clip.value("blend", 0.0);
        if (beats_field(tr("clip.blend").c_str(), blend))
            values["blend"] = blend;
    } else if (kind == "sound" || kind == "music") {
        std::vector<std::pair<std::string, std::string>> cues;
        for (const auto& cue : sounds_[kind == "music" ? "music" : "sounds"])
            cues.emplace_back(cue.get<std::string>(), cue.get<std::string>());
        std::string cue = clip.value("cue", std::string());
        if (choice_field(tr("clip.cue").c_str(), cue, cues))
            values["cue"] = cue;
        if (ImGui::Button(tr("assets.pick_cue").c_str()))
            resources_->pick(
                tr("clip.cue"), {kind}, cue,
                [this, id = clip["id"], scene = scene_](const resource& r) {
                    if (scene_ == scene)
                        edit("clip.set", {{"id", id}, {"values", {{"cue", r.name}}}});
                },
                [this, clip, scene = scene_] {
                    const auto* const now = chosen_clip().first;
                    return space_ == workspace::scene && scene_ == scene && now &&
                           std::ranges::all_of(
                               std::array{"id", "kind", "cue"}, [&](const char* key) {
                                   return now->value(key, json()) == clip.value(key, json());
                               });
                });
        if (const auto let_go = resources_->dropped_here(kind))
            values["cue"] = let_go->name;
        for (const char* key : {"fade_in", "fade_out"}) {
            if (std::string_view(key) == "fade_out" && !clip.contains("beats"))
                continue;
            json fade = clip.value(key, 0.0);
            if (beats_field(tr(std::string("clip.") + key).c_str(), fade))
                values[key] = fade;
        }
    } else if (kind == "pattern") {
        std::vector<std::pair<std::string, std::string>> names;
        for (const auto& [name, pattern] : model_["patterns"].items())
            names.emplace_back(name, name);
        std::string name = clip.value("pattern", std::string());
        if (choice_field(tr("clip.pattern_name").c_str(), name, names))
            values["pattern"] = name;
        open = ImGui::Button(tr("clip.open_pattern").c_str());
        same_line_if_fits(button_width(tr("clip.own_copy").c_str()));
        copy = ImGui::Button(tr("clip.own_copy").c_str());
    } else {
        other_clip_fields(clip, values);
    }
    ImGui::Dummy(px(0, 8));
    own_words("note", "clip.note", true);
    remove = ImGui::Button(tr("clip.remove").c_str());

    // (A change reads the timeline again: nothing of the one drawn is used after it.)
    const auto id = chosen_.clip;
    if (remove) {
        chosen_ = {};
        edit("clip.remove", {{"id", id}});
    } else if (open) {
        pattern_ = clip.value("pattern", std::string());
    } else if (copy) {
        const std::string from = clip.value("pattern", std::string());
        std::string to = from.substr(0, 20) + "_2";
        for (int i = 3; model_["patterns"].contains(to); ++i)
            to = from.substr(0, 20) + "_" + std::to_string(i);
        if (edit("pattern.copy", {{"name", from}, {"to", to}}))
            edit("clip.set", {{"id", id}, {"values", {{"pattern", to}}}});
    } else if (!values.empty()) {
        edit("clip.set", {{"id", id}, {"values", values}});
    } else if (dragged) {
        edit(dragged->first, dragged->second);
    }
}

/// How long a movement lasts, and whether it is cut short before it is over.
void app::movement_length_fields(const json& clip, json& values) const {
    const double at = clip.value("at", 0.0), beats = clip.value("beats", 1.0);
    bool cut = clip.contains("over");
    if (ImGui::Checkbox(tr("clip.cut_short").c_str(), &cut)) {
        if (!cut) {
            values["over"] = json();
        } else if (beats > 0.25) {
            // (The movement stays as it is timed, and ends a quarter of a beat sooner.)
            values["over"] = beats;
            values["beats"] = (std::ceil(beats * 4) - 1) / 4;
        } else {
            values["over"] = (std::floor(beats * 4) + 1) / 4;
        }
    }
    if (!clip.contains("over")) {
        json length = beats;
        if (beats_field(tr("clip.beats").c_str(), length))
            values["beats"] = length;
        return;
    }
    json end = at + beats;
    if (beats_field(tr("clip.cut_at").c_str(), end))
        values["beats"] = end.get<double>() - at;
    json over = clip.value("over", beats);
    if (beats_field(tr("clip.over").c_str(), over))
        values["over"] = over;
}

/// Which of the ways the scene is played the clip is in.
void app::when_fields(const json& clip, json& values) const {
    const json when = clip.value("when", json());
    const json given = json::parse(given_, nullptr, false);
    const json known = scene_arguments(model_, set_, given);
    const std::string key = when.contains("is_not") ? "is_not" : "is";
    std::string now = when.is_null() ? "" : key;
    if (choice_field(tr("clip.plays").c_str(), now,
                     {{"", tr("clip.plays_always")},
                      {"is", tr("clip.plays_when")},
                      {"is_not", tr("clip.plays_except")}})) {
        if (now.empty()) {
            values["when"] = json();
            return;
        }
        // (A first choice: the argument and value the scene is best known to be given.)
        std::string arg = when.value("arg", std::string());
        json value = when.value(key, json());
        if (when.is_null()) {
            for (const auto& [name, held] : known.items())
                if (arg.empty() || (value.is_null() && !held.empty())) {
                    arg = name;
                    value = held.empty() ? json() : held.front();
                }
            if (arg.empty())
                arg = "variant";
        }
        values["when"] = {{"arg", arg}, {now, value.is_null() ? json(true) : value}};
        return;
    }
    if (when.is_null())
        return;
    json names = json::array();
    for (const auto& [name, held] : known.items())
        names.push_back(name);
    const std::string arg = when.value("arg", std::string());
    json name = arg;
    if (picked_field(tr("clip.argument").c_str(), name, names))
        values["when"] = {{"arg", name.is_string() ? name.get<std::string>() : name.dump()},
                          {key, when.value(key, json(true))}};
    json value = when.value(key, json());
    if (picked_field(tr("clip.argument_value").c_str(), value, known.value(arg, json::array())))
        values["when"] = {{"arg", arg}, {key, value}};
}

/// The fields of the kinds of clip that are neither movements, shots, sounds nor patterns: what is
/// changed is put in `values`.
void app::other_clip_fields(const json& clip, json& values) const {
    const std::string kind = clip.value("kind", std::string());
    const auto pick = [&](const char* key, const char* label,
                          std::vector<std::pair<std::string, std::string>> choices,
                          const std::string& unset, bool optional,
                          const char* without = "clip.none") {
        if (optional)
            choices.insert(choices.begin(), {"", tr(without)});
        std::string now = clip.value(key, unset);
        if (choice_field(tr(label).c_str(), now, choices))
            values[key] = now.empty() ? json() : json(now);
    };
    const auto words_of = [](std::initializer_list<const char*> keys) {
        std::vector<std::pair<std::string, std::string>> out;
        for (const char* key : keys)
            out.emplace_back(key, key);
        return out;
    };
    const auto ids = [&](const char* list) {
        std::vector<std::pair<std::string, std::string>> out;
        const json held = set_.value(list, json());
        if (held.is_array())
            for (const auto& one : held)
                out.emplace_back(one.value("id", ""), one.value("id", ""));
        else if (held.is_object())
            for (const auto& [id, one] : held.items())
                out.emplace_back(id, id);
        return out;
    };
    const auto text = [&](const char* key, const char* label, bool tall, bool optional) {
        json now = clip.value(key, std::string());
        if (words_field(tr(label).c_str(), now, tall))
            values[key] = optional && now.get<std::string>().empty() ? json() : now;
    };
    const auto whole = [&](const char* key, const char* label, std::int64_t unset) {
        json now = clip.value(key, unset);
        if (whole_number_field(tr(label).c_str(), now))
            values[key] = now;
    };
    // Whose mouth moves for the words, and how fast they are typed out.
    const auto spoken = [&] {
        pick("body", "clip.spoken_by", ids("bodies"), "", true, "clip.nobody");
        whole("letters_per_second", "clip.letters_per_second", 0);
    };
    if (kind == "words") {
        text("text", "clip.words", true, false);
        text("speaker", "clip.speaker", false, true);
        spoken();
    } else if (kind == "choice") {
        text("words", "clip.question", true, true);
        text("speaker", "clip.speaker", false, true);
        spoken();
        std::string lines;
        for (const auto& answer : clip.value("answers", json::array()))
            lines += (lines.empty() ? "" : "\n") + answer.get<std::string>();
        json answers = lines;
        if (words_field(tr("clip.answers").c_str(), answers, true)) {
            json list = json::array();
            std::string line;
            for (const char c : answers.get<std::string>() + "\n") {
                if (c != '\n') {
                    line += c;
                } else if (!line.empty()) {
                    list.push_back(line);
                    line.clear();
                }
            }
            values["answers"] = list;
        }
        whole("default", "clip.default", 1);
        text("name", "clip.choice_name", false, true);
        json timeout = clip.value("timeout", 0.0);
        if (beats_field(tr("clip.timeout").c_str(), timeout))
            values["timeout"] = timeout.get<double>() > 0 ? timeout : json();
    } else if (kind == "fade") {
        pick("fade", "clip.direction", words_of({"out", "in"}), "out", false);
        pick("to", "clip.colour", words_of({"black", "white"}), "black", false);
    } else if (kind == "cockpit") {
        pick("cockpit", "clip.cockpit_name", ids("cockpits"), "", false);
        pick("hud", "clip.hud", words_of({"layout", "plain", "none"}), "", true, "clip.as_set");
    } else if (kind == "values") {
        const bool body = clip.contains("body");
        if (body)
            pick("body", "clip.body", ids("bodies"), "", false);
        else
            pick("cockpit", "clip.cockpit_name", ids("cockpits"), "", false);
        json held = clip.value("values", json::object());
        bool changed = false;
        for (const auto whole = clip.value("values", json::object());
             const auto& [key, value] : whole.items()) {
            json now = value;
            if (typed_field(key.c_str(), now)) {
                // (A value emptied is taken away.)
                if (now.is_string() && now.get<std::string>().empty())
                    held.erase(key);
                else
                    held[key] = now;
                changed = true;
            }
        }
        if (!body) {
            std::string added;
            std::vector<std::pair<std::string, std::string>> more;
            for (const char* key : {"speed", "throttle", "hull", "shields", "fuel", "missiles",
                                    "gun_wait", "target", "target_hull", "message", "lamps",
                                    "charge", "flight_path", "label", "label_dim", "compass"})
                if (!held.contains(key))
                    more.emplace_back(key, key);
            if (choice_field(tr("clip.add_value").c_str(), added, more)) {
                if (added == "shields")
                    held[added] = json::array({100, 100});
                else if (added == "message" || added == "label" || added == "target" ||
                         added == "lamps" || added == "flight_path" || added == "compass" ||
                         added == "label_dim")
                    held[added] = false;
                else
                    held[added] = 0;
                changed = true;
            }
        }
        if (changed)
            values["values"] = held;
    } else if (kind == "glow") {
        pick("body", "clip.body", ids("bodies"), "", false);
        whole("level", "clip.level", 100);
    } else if (kind == "animate") {
        // A clip of the body's model, of the bodies whose models have any.
        std::vector<std::pair<std::string, std::string>> bodies, clips;
        for (const auto& [id, words] : ids("bodies"))
            if (!clips_of_body(id).empty())
                bodies.emplace_back(id, words);
        std::string body = clip.value("body", std::string());
        for (const auto& id : clips_of_body(body))
            clips.emplace_back(id, id);
        std::string played = clip.value("clip", std::string());
        if (choice_field(tr("clip.body").c_str(), body, bodies)) {
            values["body"] = body;
            const auto there = clips_of_body(body);
            if (std::ranges::find(there, played) == there.end())
                values["clip"] = there.front();
        }
        if (choice_field(tr("clip.animation").c_str(), played, clips))
            values["clip"] = played;
        bool loop = clip.value("loop", false);
        if (ImGui::Checkbox(tr("clip.loop").c_str(), &loop))
            values["loop"] = loop ? json(true) : json();
        whole("speed", "clip.speed", 100);
        json blend = clip.value("blend", 0.0);
        if (beats_field(tr("clip.blend").c_str(), blend))
            values["blend"] = blend.get<double>() > 0 ? blend : json();
    } else if (kind == "express") {
        // An expression of the face of a body whose model has any.
        std::vector<std::pair<std::string, std::string>> bodies, looks;
        for (const auto& [id, words] : ids("bodies"))
            if (!expressions_of_body(id).empty())
                bodies.emplace_back(id, words);
        std::string body = clip.value("body", std::string());
        for (const auto& id : expressions_of_body(body))
            looks.emplace_back(id, id);
        std::string look = clip.value("expression", std::string());
        if (choice_field(tr("clip.body").c_str(), body, bodies)) {
            values["body"] = body;
            const auto there = expressions_of_body(body);
            if (std::ranges::find(there, look) == there.end())
                values["expression"] = there.front();
        }
        if (choice_field(tr("clip.expression").c_str(), look, looks))
            values["expression"] = look;
        whole("level", "clip.level", 100);
        json blend = clip.value("blend", 0.0);
        if (beats_field(tr("clip.blend").c_str(), blend))
            values["blend"] = blend.get<double>() > 0 ? blend : json();
    } else if (kind == "hold") {
        // Who holds the body, by which part, and where and how it is there.
        const std::string body = clip.value("body", std::string());
        std::vector<std::pair<std::string, std::string>> holders, parts;
        for (const auto& id : holders_of(body))
            holders.emplace_back(id, id);
        std::string by = clip.value("by", std::string());
        for (const auto& name : parts_of_body(by))
            parts.emplace_back(name, name);
        std::string part = clip.value("part", std::string());
        if (choice_field(tr("clip.held_by").c_str(), by, holders)) {
            values["by"] = by;
            const auto there = parts_of_body(by);
            if (std::ranges::find(there, part) == there.end())
                values["part"] = there.front();
        }
        if (choice_field(tr("clip.part").c_str(), part, parts))
            values["part"] = part;
        const auto three = [&](const char* key, const char* label, float pace, int most) {
            json value = clip.value(key, json::array({0, 0, 0}));
            const bool changed = held_field(tr(label).c_str(), value, [&](json& v) {
                float now[3] = {v[0].get<float>(), v[1].get<float>(), v[2].get<float>()};
                const auto edge = static_cast<float>(most);
                if (!ImGui::DragFloat3("##v", now, pace, -edge, edge, pace < 1 ? "%.2f" : "%.0f",
                                       ImGuiSliderFlags_AlwaysClamp))
                    return false;
                for (std::size_t k = 0; k < 3; ++k) {
                    // (A whole number is written as one.)
                    const double read = std::round(static_cast<double>(now[k]) * 100) / 100;
                    v[k] = read == std::round(read) ? json(static_cast<std::int64_t>(read))
                                                    : json(read);
                }
                return true;
            });
            if (changed)
                values[key] = value == json::array({0, 0, 0}) ? json() : value;
        };
        three("turn", "clip.held_turn", 1.0f, 360);
        three("offset", "clip.held_offset", 0.25f, 100000);
    } else if (kind == "light" || kind == "particles") {
        // A lamp or an emitter of a body, and how strongly it is to run.
        const bool lamp = kind == "light";
        const char* const key = lamp ? "light" : "emitter";
        const auto of_body = [&](const std::string& body) {
            return lamp ? lights_of_body(body) : emitters_of_body(body);
        };
        std::vector<std::pair<std::string, std::string>> bodies, pieces;
        for (const auto& [id, words] : ids("bodies"))
            if (!of_body(id).empty())
                bodies.emplace_back(id, words);
        std::string body = clip.value("body", std::string());
        for (const auto& id : of_body(body))
            pieces.emplace_back(id, id);
        std::string piece = clip.value(key, std::string());
        if (choice_field(tr("clip.body").c_str(), body, bodies)) {
            values["body"] = body;
            // (Another body may have none of the name: its first is taken.)
            const auto there = of_body(body);
            if (std::ranges::find(there, piece) == there.end())
                values[key] = there.front();
        }
        if (choice_field(tr(lamp ? "clip.light_name" : "clip.emitter").c_str(), piece, pieces))
            values[key] = piece;
        whole("level", "clip.level", 100);
        if (!lamp)
            return;
        for (const char* end : {"fade_in", "fade_out"}) {
            if (std::string_view(end) == "fade_out" && !clip.contains("beats"))
                continue;
            json fade = clip.value(end, 0.0);
            if (beats_field(tr(std::string("clip.") + end).c_str(), fade))
                values[end] = fade.get<double>() > 0 ? fade : json();
        }
    } else if (kind == "drive") {
        whole("level", "clip.level", 100);
        pick("ease", "clip.ease", words_of({"linear", "in", "out", "in_out"}), "linear", false);
        pick("along", "clip.along", ids("bodies"), "", true);
    } else if (kind == "blow") {
        pick("body", "clip.body", ids("bodies"), "", false);
        pick("weapon", "clip.weapon", words_of({"bolt", "missile", "ram", "beam", "ray"}), "bolt",
             false);
        pick("result", "clip.result", words_of({"hull", "shield", "turned"}), "hull", false);
        pick("from", "clip.from", ids("bodies"), "", true);
        whole("damage", "clip.damage", 0);
    } else if (kind == "blast") {
        pick("body", "clip.body", ids("bodies"), "", false);
    } else if (kind == "shake") {
        whole("amount", "clip.amount", 80);
    }
}

void app::new_scene_question() {
    if (naming_)
        ImGui::OpenPopup("###new");
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(.5f, .5f));
    if (!ImGui::BeginPopupModal((tr("new.title") + "###new").c_str(), nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImGui::SetNextItemWidth(px(320));
    ImGui::InputTextWithHint(tr("new.name").c_str(), tr("new.name_hint").c_str(), &new_name_);
    if (!scene_.empty())
        ImGui::Checkbox(tr("new.copy_set", {scene_}).c_str(), &copy_set_);
    // (Why it was not made is said here as well as in the hint bar, which the question covers.)
    if (hint_bad_) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::bad);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + px(420));
        ImGui::TextUnformatted(hint_.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
    if (ImGui::Button(tr("new.make").c_str()) &&
        new_timeline(new_name_, copy_set_ && !scene_.empty() ? scene_ : std::string())) {
        naming_ = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("new.cancel").c_str())) {
        naming_ = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace starspeed::studio
