// What a model does in flight (`moves` of its mesh), in the Inspector under the model's picture:
// the list, each movement played on the picture, and a form that adds and changes them.
#include "games/common/supply/model_moves.h"
#include "studio/core/strings.h"
#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/resource_panel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <imgui_stdlib.h>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// A choice of `names`, each called by the words `<key><name>`; true where it was changed.
template <typename Names>
bool choice(const char* id, std::string& now, const Names& names, const std::string& key) {
    bool changed = false;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo(id, tr(key + now).c_str())) {
        for (const auto& name : names)
            if (const std::string one(name); ImGui::Selectable(tr(key + one).c_str(), one == now))
                now = one, changed = true;
        ImGui::EndCombo();
    }
    return changed;
}

void words(const char* key) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", tr(key).c_str());
    ImGui::SameLine(px(110));
    ImGui::SetNextItemWidth(-1);
}

void whole(const char* key, json& form, const char* name, int usual, int least, int most) {
    words(key);
    int now = form.value(name, usual);
    ImGui::PushID(name);
    if (ImGui::DragInt("##v", &now, 1, least, most, "%d", ImGuiSliderFlags_AlwaysClamp))
        form[name] = now;
    ImGui::PopID();
}

void three(const char* key, json& form, const char* name, bool parts) {
    words(key);
    const auto had = form.value(name, std::array<double, 3>{});
    ImGui::PushID(name);
    if (parts) {
        std::array<float, 3> now{};
        for (std::size_t k = 0; k < 3; ++k)
            now[k] = static_cast<float>(had[k]);
        if (ImGui::DragFloat3("##v", now.data(), .1f, -100000, 100000, "%.2f"))
            for (std::size_t k = 0; k < 3; ++k)
                form[name][k] = std::round(static_cast<double>(now[k]) * 100) / 100;
    } else {
        std::array<int, 3> now{};
        for (std::size_t k = 0; k < 3; ++k)
            now[k] = static_cast<int>(had[k]);
        if (ImGui::DragInt3("##v", now.data(), 1, -3600, 3600))
            form[name] = now;
    }
    ImGui::PopID();
}

/// A movement in a few words.
std::string told(const json& move) {
    const bool clip = move.contains("clip");
    std::string what = move.value(clip ? "clip" : "part", std::string());
    what = clip ? tr("moves.plays", {what})
                : tr(move.contains("spin") ? "moves.turns_on" : "moves.goes", {what});
    for (const char* how : {"while", "on"})
        if (move.contains(how))
            return what + ", " +
                   tr(std::string("moves.") + how + "." + move.value(how, std::string()));
    return what + ", " + tr("moves.when.always");
}

/// What the form holds as the file has it: only what its kind of movement takes, and what is not
/// as it would be without.
json written(const json& form) {
    json out = json::object();
    const auto keep = [&](const char* key, const json& usual) {
        if (form.contains(key) && form[key] != usual)
            out[key] = form[key];
    };
    const json none = {0, 0, 0};
    const auto still = [&](const char* key) {
        return !form.contains(key) ||
               std::ranges::all_of(form[key], [](const json& n) { return n.get<double>() == 0; });
    };
    const std::string when = form.value("when", std::string("always"));
    keep("id", "");
    if (form.contains("clip")) {
        out["clip"] = form["clip"];
        keep("loop", when == "always");
        keep("speed", 100);
        keep("blend", 0);
    } else {
        out["part"] = form.value("part", std::string());
        if (form.value("spins", false)) {
            out["spin"] = form.value("spin", none);
        } else {
            if (!still("turn") || still("slide"))
                out["turn"] = form.value("turn", none);
            if (!still("slide"))
                out["slide"] = form["slide"];
            keep("ticks", 0);
            keep("ease", "linear");
        }
    }
    if (when != "always") {
        const auto cue = form.value("cue", std::string("script"));
        out[when] = cue;
        if (when == "on" && form.value("holds", false))
            out["hold"] = form.value("hold", 70);
        if (cue == "damaged")
            keep("above", 50);
    }
    return out;
}

json form_of(const json& move) {
    json form = move;
    form["spins"] = move.contains("spin");
    form["holds"] = move.contains("hold");
    form["when"] = "always";
    for (const char* how : {"while", "on"})
        if (move.contains(how))
            form["when"] = how, form["cue"] = move[how];
    return form;
}

} // namespace

/// What the model does in flight.
void resource_panel::flight_of_model(const resource& one) {
    const json moves = moves_.value("moves", json::array()),
               clips = moves_.value("clips", json::array()),
               parts = moves_.value("parts", json::array());
    if ((clips.empty() && parts.empty() && moves.empty()) ||
        !ImGui::TreeNodeEx(tr("moves.in_flight").c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        return;
    for (std::size_t n = 0; n < moves.size(); ++n) {
        ImGui::PushID(static_cast<int>(n));
        const int index = static_cast<int>(n);
        ImGui::PushTextWrapPos(0);
        ImGui::BulletText("%s", told(moves[n]).c_str());
        ImGui::PopTextWrapPos();
        const bool plays = look_.move == index;
        if (ImGui::SmallButton(tr(plays ? "moves.stop" : "assets.play").c_str()))
            play_move(plays ? -1 : index);
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("moves.change").c_str()))
            move_form_ = form_of(moves[n]), form_index_ = index;
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("moves.remove").c_str()) &&
            app_.run("model.remove_move", {{"name", one.id()}, {"index", n}})) {
            move_form_ = nullptr;
            play_move(-1);
            make_again();
        }
        ImGui::PopID();
    }
    if (move_form_.is_null()) {
        if (ImGui::Button(tr("moves.add").c_str())) {
            move_form_ = json::object();
            if (!parts.empty())
                move_form_["part"] = parts.front(), move_form_["spins"] = true;
            else if (!clips.empty())
                move_form_["clip"] = clips.front()["clip"];
            form_index_ = -1;
        }
    } else {
        move_form(one, clips, parts);
    }
    ImGui::TreePop();
}

/// Plays a movement over and over on the picture (-1: none).
void resource_panel::play_move(int index) {
    look_.move = index;
    look_.clip.clear();
    running_ = index >= 0 || !look_.says.empty(); // (its mouth may speak on)
    look_.tick = running_ ? 0 : -1;
    ticks_ = 0;
}

/// The form of one movement.
void resource_panel::move_form(const resource& one, const json& clips, const json& parts) {
    json& form = move_form_;
    ImGui::Separator();
    const bool clip = form.contains("clip");
    words("moves.what");
    const std::string now = form.value(clip ? "clip" : "part", std::string());
    if (ImGui::BeginCombo("##what", tr(clip ? "moves.a_clip" : "moves.a_part", {now}).c_str())) {
        const auto offer = [&](const char* kind, const char* other, const std::string& name) {
            if (ImGui::Selectable(
                    tr(kind == std::string_view("clip") ? "moves.a_clip" : "moves.a_part", {name})
                        .c_str())) {
                form.erase(other);
                form[kind] = name;
            }
        };
        for (const auto& each : clips)
            offer("clip", "part", each.value("clip", std::string()));
        for (const auto& each : parts)
            offer("part", "clip", each.get<std::string>());
        ImGui::EndCombo();
    }
    std::string when = form.value("when", std::string("always"));
    if (form.contains("clip")) {
        bool loop = form.value("loop", when == "always");
        words("moves.loops");
        if (ImGui::Checkbox("##loop", &loop))
            form["loop"] = loop;
        whole("moves.speed", form, "speed", 100, -1000, 1000);
        whole("moves.blend", form, "blend", 0, 0, 7000);
    } else {
        std::string does = form.value("spins", false) ? "spin" : "go";
        words("moves.does");
        if (choice("##does", does, std::array{"spin", "go"}, "moves.does."))
            form["spins"] = does == "spin";
        if (does == "spin") {
            three("moves.spin", form, "spin", false);
        } else {
            three("moves.turn", form, "turn", false);
            three("moves.slide", form, "slide", true);
            whole("moves.ticks", form, "ticks", 0, 0, 7000);
            std::string ease = form.value("ease", std::string("linear"));
            words("moves.ease");
            if (choice("##ease", ease, games::supply::move_ease_names, "moves.ease."))
                form["ease"] = ease;
        }
    }
    words("moves.when");
    if (choice("##when", when, std::array{"always", "while", "on"}, "moves.when."))
        form["when"] = when;
    if (when != "always") {
        std::string cue = form.value("cue", std::string("script"));
        std::vector<std::string_view> cues;
        for (std::size_t k = 0; k < games::supply::flight_cue_names.size(); ++k)
            if (when == "on" || games::supply::lasts(static_cast<games::supply::flight_cue>(k)))
                cues.push_back(games::supply::flight_cue_names[k]);
        if (std::ranges::find(cues, cue) == cues.end())
            cue = cues.front();
        words("moves.cue");
        choice("##cue", cue, cues, "moves." + when + ".");
        form["cue"] = cue;
        if (cue == "damaged")
            whole("moves.above", form, "above", 50, 0, 100);
        if (when == "on") {
            bool holds = form.value("holds", false);
            words("moves.holds");
            if (ImGui::Checkbox("##holds", &holds))
                form["holds"] = holds;
            if (holds)
                whole("moves.hold", form, "hold", 70, 0, 70000);
        }
    }
    std::string id = form.value("id", std::string());
    words("moves.id");
    if (ImGui::InputText("##id", &id))
        form["id"] = id;
    if (ImGui::Button(tr(form_index_ < 0 ? "moves.add" : "moves.apply").c_str())) {
        json args{{"name", one.id()}, {"move", written(form)}};
        if (form_index_ >= 0)
            args["index"] = form_index_;
        if (app_.run("model.set_move", args)) {
            const int index = form_index_ >= 0
                                  ? form_index_
                                  : static_cast<int>(moves_.value("moves", json::array()).size());
            form = nullptr;
            make_again();
            play_move(index);
            return;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("moves.cancel").c_str()))
        form = nullptr;
}

} // namespace starspeed::studio
