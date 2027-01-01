// Lighting in the scene's workspace: how the preview draws it, the strengths of the scene or the
// pack, a body's lamps, its parts' shine and its emitters of particles in the inspector, and the
// lamps and emitters over the preview, where one is put on the hull with a click and moved along
// it.

#include "studio/core/held_game.h"
#include "studio/core/looks.h"
#include "studio/core/strings.h"
#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/particle_view.h"
#include "studio/window/resource_panel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace starspeed::studio {

namespace {

constexpr float usual_handle_size = 7; ///< in the usual size's points
constexpr float usual_direction = 60;  ///< how long the line of a cone's way is, in points
constexpr int view_fov = 50;

double dot(const stage_point& a, const stage_point& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
stage_point minus(const stage_point& a, const stage_point& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
stage_point plus(const stage_point& a, const stage_point& b, double times) {
    return {a[0] + b[0] * times, a[1] + b[1] * times, a[2] + b[2] * times};
}
stage_point of_length_one(const stage_point& a) {
    const double length = std::sqrt(dot(a, a));
    return length > 0 ? stage_point{a[0] / length, a[1] / length, a[2] / length}
                      : stage_point{0, 0, 1};
}
stage_point point_of(const json& three) {
    return {three[0].get<double>(), three[1].get<double>(), three[2].get<double>()};
}

/// A place in the axes of `frame` as a place of the world, and back.
stage_point in_world(const stage_frame& frame, const stage_point& p) {
    return plus(plus(plus(frame.origin, frame.right, p[0]), frame.ahead, p[1]), frame.up, p[2]);
}
stage_point in_body(const stage_frame& frame, const stage_point& p) {
    const auto from = minus(p, frame.origin);
    return {dot(from, frame.right), dot(from, frame.ahead), dot(from, frame.up)};
}

/// A place and a way as the file is to have them: whole units, and hundredths.
json whole_place(const stage_point& p) {
    return json::array({std::llround(p[0]), std::llround(p[1]), std::llround(p[2])});
}
json short_way(const stage_point& way) {
    json out = json::array();
    for (const double part : of_length_one(way)) {
        const double hundredths = std::round(part * 100) / 100;
        out.push_back(hundredths == std::floor(hundredths)
                          ? json(static_cast<std::int64_t>(hundredths))
                          : json(hundredths));
    }
    return out;
}

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

void heading(const fonts& font, const std::string& words) {
    ImGui::Dummy(px(0, 4));
    ImGui::PushFont(font.bold, 0);
    ImGui::TextUnformatted(words.c_str());
    ImGui::PopFont();
    ImGui::Separator();
}

} // namespace

// ---- what is known of it ---------------------------------------------------------------------

void app::read_lights() {
    const std::string body = chosen_.what == selection::kind::body ? chosen_.name : std::string();
    if (!lights_.read) {
        lights_.read = true;
        lights_.told = json::object();
        lights_.trouble.clear();
        lights_.of.clear();
        if (!scene_.empty() && set_.is_object()) {
            if (auto told = run("lighting.show", {{"scene", scene_}}, false))
                lights_.told = std::move(*told);
            else
                lights_.trouble = hint_;
        }
    }
    if (body == lights_.of)
        return;
    if (body != lights_.last) {
        lights_.last = body;
        lights_.light.clear();
        lights_.emitter.clear();
        lights_.adding = lights_.adding_emitter = false;
    }
    lights_.of = body;
    lights_.model.clear();
    lights_.lights = json::array();
    lights_.parts = json::array();
    lights_.emitters = json::array();
    lights_.scenes = 0;
    lights_.shape = {};
    lights_.held.clear();
    if (body.empty() || !lit())
        return;
    for (const auto& one : set_.value("bodies", json::array()))
        if (one.value("id", std::string()) == body)
            lights_.model = one.value("model", std::string());
    const auto game = read_game(on_.pack);
    if (!game)
        return;
    // (A body of a model that is not the pack's own mesh takes no lamps: nothing is offered.)
    auto shape = shape_of(*game, lights_.model);
    if (!shape) {
        lights_.model.clear();
        return;
    }
    lights_.shape = std::move(*shape);
    if (const auto told = run("light.list", {{"model", lights_.model}}, false)) {
        lights_.lights = told->value("lights", json::array());
        lights_.scenes = told->value("scenes", json::array()).size();
    }
    if (const auto told = run("shine.list", {{"model", lights_.model}}, false))
        lights_.parts = told->value("parts", json::array());
    if (const auto told = run("emitter.list", {{"model", lights_.model}}, false))
        lights_.emitters = told->value("emitters", json::array());
}

bool app::lit() const {
    return lights_.told.value("asks", false);
}

/// Changes the lighting by a command, and shows it.
bool app::edit_light(const std::string& command, const json& args) {
    if (!run(command, args))
        return false;
    const auto typed = last_command_;
    const auto light = lights_.light, emitter = lights_.emitter;
    changed();
    lights_.light = light;
    lights_.emitter = emitter;
    last_command_ = typed;
    can_undo_ = true;
    say(tr("hint.changed"));
    return true;
}

std::vector<std::string> app::lights_of_body(const std::string& body) const {
    return pieces_of_body(body, "lights");
}
std::vector<std::string> app::emitters_of_body(const std::string& body) const {
    return pieces_of_body(body, "emitters");
}

const app::moved_names* app::moves_of_body(const std::string& body) const {
    std::string model;
    if (set_.is_object())
        for (const auto& one : set_.value("bodies", json::array()))
            if (one.value("id", std::string()) == body)
                model = one.value("model", std::string());
    if (model.empty())
        return nullptr;
    const auto [at, fresh] = model_moves_.try_emplace(model);
    if (fresh)
        if (const auto moves = moves_of_model(on_.pack, model)) {
            for (const auto& clip : moves->clips)
                at->second.clips.push_back(clip.name);
            at->second.parts = moves->parts;
            at->second.expressions = moves->expression_names();
        }
    return &at->second;
}

std::vector<std::string> app::clips_of_body(const std::string& body) const {
    const auto* const moves = moves_of_body(body);
    return moves ? moves->clips : std::vector<std::string>{};
}

std::vector<std::string> app::expressions_of_body(const std::string& body) const {
    const auto* const moves = moves_of_body(body);
    return moves ? moves->expressions : std::vector<std::string>{};
}

std::vector<std::string> app::parts_of_body(const std::string& body) const {
    const auto* const moves = moves_of_body(body);
    return moves ? moves->parts : std::vector<std::string>{};
}

std::vector<std::string> app::holders_of(const std::string& body) const {
    std::vector<std::string> out;
    for (const auto& one : set_.value("bodies", json::array()))
        if (const auto id = one.value("id", std::string());
            id != body && !parts_of_body(id).empty())
            out.push_back(id);
    return out;
}

std::vector<std::string> app::pieces_of_body(const std::string& body, const char* list) const {
    std::vector<std::string> out;
    for (const auto& one : lights_.told.value("bodies", json::array()))
        if (one.value("body", std::string()) == body)
            for (const auto& piece : one[list])
                out.push_back(piece.get<std::string>());
    return out;
}

// ---- how the preview draws it ----------------------------------------------------------------

std::string app::lights_drawn() const {
    return lights_.way.empty() ? gpu_ ? "medium" : "no-card" : lights_.way;
}

void app::draw_lights(const std::string& way) {
    if (way == lights_drawn())
        return;
    lights_.way = way;
    open_stage();
    read_scene();
}

void app::lights_choice() {
    read_lights();
    if (!lit())
        return;
    const auto words = [](const std::string& way) {
        return tr(way == "no-card" ? "lights.no_card" : "lights." + way);
    };
    const float label = ImGui::CalcTextSize(tr("lights.drawn").c_str()).x;
    same_line_if_fits(label + px(190), px(20));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                       tr("lights.drawn").c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(170));
    const std::string now = lights_drawn();
    std::string chosen;
    if (ImGui::BeginCombo("##lights", words(now).c_str())) {
        for (const char* way : {"off", "medium", "high", "no-card"}) {
            // (Only a graphics card draws lighting.)
            const bool none = !gpu_ && std::string_view(way) != "no-card";
            ImGui::BeginDisabled(none);
            if (ImGui::Selectable(words(way).c_str(), now == way))
                chosen = way;
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    if (!gpu_ && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("lights.needs_card").c_str());
    if (!chosen.empty())
        draw_lights(chosen);
}

// ---- the inspector ---------------------------------------------------------------------------

void app::strengths_inspector() {
    read_lights();
    heading(font, tr("lights.strengths"));
    if (!lights_.trouble.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::bad);
        ImGui::TextWrapped("%s", lights_.trouble.c_str());
        ImGui::PopStyleColor();
        return;
    }
    if (!lit()) {
        dim(tr("lights.not_asked"));
        if (ImGui::Button(tr("lights.ask").c_str()))
            edit_light("lighting.set", {{"values", json::object()}});
        return;
    }
    if (ImGui::RadioButton(tr("lights.this_scene").c_str(), !lights_.whole_pack))
        lights_.whole_pack = false;
    same_line_if_fits(check_width(tr("lights.whole_pack").c_str()));
    if (ImGui::RadioButton(tr("lights.whole_pack").c_str(), lights_.whole_pack))
        lights_.whole_pack = true;
    const json strengths = lights_.told.value("strengths", json::object());
    std::optional<std::pair<std::string, json>> change;
    for (const char* key :
         {"sun", "shade", "flight_shade", "lamps", "shine", "particles", "shadow_edge"}) {
        // (The flight's shade is the pack's alone.)
        if (!strengths.contains(key) ||
            (!lights_.whole_pack && key == std::string_view("flight_shade")))
            continue;
        const json& one = strengths[key];
        if (!one["value"].is_number() || !one["of_pack"].is_number())
            continue;
        const std::string label = tr(std::string("lights.") + key);
        ImGui::PushID(key);
        if (lights_.whole_pack) {
            json value = one["of_pack"];
            if (slider(label.c_str(), value, 0, 200))
                change = {key, value};
        } else {
            // (The box says whether the scene has a strength of its own.)
            bool own = one["from"] == "scene";
            if (ImGui::Checkbox("##own", &own))
                change = {key, own ? one["value"] : json()};
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tr("lights.own").c_str());
            ImGui::SameLine();
            ImGui::BeginDisabled(one["from"] != "scene");
            json value = one["value"];
            if (slider(label.c_str(), value, 0, 200))
                change = {key, value};
            ImGui::EndDisabled();
        }
        ImGui::PopID();
    }
    dim(tr(lights_.whole_pack ? "lights.whole_pack_note" : "lights.own_note"));
    for (const auto& sentence : lights_.told.value("says", json::array()))
        dim(sentence.get<std::string>());
    if (!change)
        return;
    json args{{"values", {{change->first, change->second}}}};
    if (!lights_.whole_pack)
        args["scene"] = scene_;
    edit_light("lighting.set", args);
}

void app::lights_inspector() {
    read_lights();
    if (!lit() || lights_.model.empty())
        return;
    heading(font, tr("lights.lights"));
    for (const auto& light : lights_.lights) {
        const std::string id = light.value("id", std::string());
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable(("      " + id + "##light").c_str(), lights_.light == id)) {
            lights_.light = lights_.light == id ? std::string() : id;
            lights_.emitter.clear();
            lights_.adding = lights_.adding_emitter = false;
        }
        const json& ink = light["colour"];
        ImGui::GetWindowDrawList()->AddCircleFilled(
            ImVec2(at.x + px(10), at.y + ImGui::GetTextLineHeight() / 2), px(5),
            IM_COL32(ink[0].get<int>(), ink[1].get<int>(), ink[2].get<int>(), 255));
    }
    if (lights_.lights.empty())
        dim(tr("lights.none"));
    if (ImGui::Button(tr(lights_.adding ? "lights.stop_adding" : "lights.add").c_str())) {
        lights_.adding = !lights_.adding;
        lights_.adding_emitter = false;
        lights_.light.clear();
    }
    if (lights_.adding)
        dim(tr("lights.add_how"));
    if (lights_.lights.size() > lamps_a_body_medium)
        dim(tr("lights.too_many",
               {std::to_string(lights_.lights.size()), std::to_string(lamps_a_body_medium),
                std::to_string(lamps_a_body_high)}));

    json values = json::object();
    bool remove = false;
    for (const auto& light : lights_.lights) {
        if (light.value("id", std::string()) != lights_.light)
            continue;
        ImGui::PushID(lights_.light.c_str());
        ImGui::Dummy(px(0, 4));
        json ink = light["colour"];
        if (held_value(tr("lights.colour").c_str(), ink, [](json& v) {
                float three[3] = {v[0].get<float>() / 255, v[1].get<float>() / 255,
                                  v[2].get<float>() / 255};
                if (!ImGui::ColorEdit3("##v", three))
                    return false;
                v = json::array({std::lround(three[0] * 255), std::lround(three[1] * 255),
                                 std::lround(three[2] * 255)});
                return true;
            }))
            values["colour"] = ink;
        json strength = light.value("strength", json(100));
        if (slider(tr("lights.strength").c_str(), strength, 0, 200))
            values["strength"] = strength;
        json reach = light["reach"];
        const int far =
            std::max(lights_.shape.radius * 8, static_cast<int>(std::ceil(reach.get<double>())));
        if (slider(tr("lights.reach").c_str(), reach, 1, std::min(std::max(far, 100), 1000000),
                   true))
            values["reach"] = reach;
        bool round = !light.contains("cone");
        if (ImGui::Checkbox(tr("lights.all_round").c_str(), &round)) {
            values["cone"] = round ? json() : json(40);
            // (It points away from the middle of the hull until it is turned.)
            values["facing"] = round ? json() : short_way(point_of(light["at"]));
        }
        if (light.contains("cone")) {
            json cone = light["cone"];
            if (slider(tr("lights.cone").c_str(), cone, 1, 90))
                values["cone"] = cone;
            json facing = light["facing"];
            if (three_numbers(tr("lights.facing").c_str(), facing, 0.01f, "%.2f"))
                values["facing"] = facing;
        }
        json halo = light.value("halo", json(0));
        if (slider(tr("lights.halo").c_str(), halo, 0,
                   std::max(100, static_cast<int>(std::ceil(halo.get<double>())))))
            values["halo"] = halo;
        json at = light["at"];
        if (three_numbers(tr("lights.at").c_str(), at, 1, "%.0f"))
            values["at"] = at;
        remove = ImGui::Button(tr("lights.remove").c_str());
        ImGui::PopID();
    }

    // The parts that shine.
    std::optional<std::pair<std::string, json>> shine;
    if (std::ranges::any_of(lights_.parts, [](const json& p) { return p.contains("shine"); })) {
        heading(font, tr("lights.parts"));
        for (const auto& part : lights_.parts) {
            if (!part.contains("shine"))
                continue; // (a lamp, which cannot)
            const std::string name = part.value("part", std::string());
            json value = part["shine"];
            if (slider(name.c_str(), value, 0, 100))
                shine = {name, value};
        }
    }
    ImGui::Dummy(px(0, 4));
    dim(tr("lights.of_model", {lights_.model, std::to_string(lights_.scenes)}));

    if (shine) {
        edit_light("shine.set",
                   {{"model", lights_.model}, {"part", shine->first}, {"shine", shine->second}});
    } else if (remove) {
        const std::string id = lights_.light;
        if (edit_light("light.remove", {{"model", lights_.model}, {"id", id}}))
            lights_.light.clear();
    } else if (!values.empty()) {
        edit_light("light.set",
                   {{"model", lights_.model}, {"id", lights_.light}, {"values", values}});
    }
}

namespace {

/// What the particles of `emitter` leave from: one place, or a nozzle and its size. What is changed
/// goes into `values`.
void nozzle_inspector(const json& emitter, json& values) {
    const std::string has = !emitter.contains("nozzle")    ? "none"
                            : emitter["nozzle"].is_array() ? "square"
                                                           : "round";
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                       tr("particles.nozzle").c_str());
    ImGui::SameLine(std::min(px(150), ImGui::GetContentRegionAvail().x * .5f));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##nozzle", tr("particles.nozzle." + has).c_str())) {
        for (const std::string form : {"none", "round", "square"})
            if (ImGui::Selectable(tr("particles.nozzle." + form).c_str(), has == form) &&
                has != form) {
                // (As large as it was, where it was one of the other form.)
                const json size = has == "none"     ? json(20)
                                  : has == "square" ? emitter["nozzle"][0]
                                                    : emitter["nozzle"];
                values["nozzle"] = form == "none"    ? json()
                                   : form == "round" ? size
                                                     : json::array({size, size});
            }
        ImGui::EndCombo();
    }
    if (has == "none")
        return;
    json size = emitter["nozzle"];
    const bool square = has == "square";
    if (number_slider(tr(square ? "particles.nozzle_sides" : "particles.nozzle_radius").c_str(),
                      size, square ? 2 : 1, 0.1f, 1000, true))
        values["nozzle"] = size;
}

} // namespace

/// The emitters of the body chosen: what each gives off, where and when.
void app::emitters_inspector() {
    if (!lit() || lights_.model.empty())
        return;
    heading(font, tr("particles.emitters"));
    for (const auto& emitter : lights_.emitters) {
        const std::string id = emitter.value("id", std::string());
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable(("      " + id + "##emitter").c_str(), lights_.emitter == id)) {
            lights_.emitter = lights_.emitter == id ? std::string() : id;
            lights_.light.clear();
            lights_.adding = lights_.adding_emitter = false;
        }
        ImGui::GetWindowDrawList()->AddNgonFilled(
            ImVec2(at.x + px(10), at.y + ImGui::GetTextLineHeight() / 2), px(6),
            particles_->ink(emitter.value("effect", std::string())), 4);
    }
    if (lights_.emitters.empty())
        dim(tr("particles.no_emitters"));
    if (!particles_->any_steady()) {
        particles_->first_kind();
        return;
    }
    if (ImGui::Button(
            tr(lights_.adding_emitter ? "particles.stop_adding" : "particles.add").c_str())) {
        lights_.adding_emitter = !lights_.adding_emitter;
        lights_.adding = false;
        lights_.emitter.clear();
    }
    if (lights_.adding_emitter)
        dim(tr("particles.add_how"));
    if (const auto way = lights_drawn(); way == "off" || way == "no-card")
        dim(tr("particles.not_drawn"));

    json values = json::object();
    bool remove = false;
    for (const auto& emitter : lights_.emitters) {
        if (emitter.value("id", std::string()) != lights_.emitter)
            continue;
        ImGui::PushID(lights_.emitter.c_str());
        ImGui::Dummy(px(0, 4));
        std::string effect = emitter.value("effect", std::string());
        const float room = ImGui::GetContentRegionAvail().x;
        particles_->moving(effect, ImVec2(room, std::floor(room * .4f)));
        if (particles_->choice(tr("particles.effect").c_str(), effect))
            values["effect"] = effect;
        if (ImGui::Button(tr("particles.change").c_str()))
            resources_->ask_for("particle:" + emitter.value("effect", std::string()));

        // When it runs: always, with the drive, or once the hull is damaged.
        const std::string runs = emitter.value("drive", false)     ? "drive"
                                 : emitter.contains("from_damage") ? "damage"
                                                                   : "always";
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                           tr("particles.runs").c_str());
        ImGui::SameLine(std::min(px(150), room * .5f));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##runs", tr("particles.runs." + runs).c_str())) {
            for (const char* way : {"always", "drive", "damage"})
                if (ImGui::Selectable(tr(std::string("particles.runs.") + way).c_str(),
                                      runs == way) &&
                    runs != way) {
                    for (const char* key : {"drive", "from_damage"})
                        if (emitter.contains(key))
                            values[key] = nullptr;
                    if (std::string_view(way) == "drive")
                        values["drive"] = true;
                    else if (std::string_view(way) == "damage")
                        values["from_damage"] = 40;
                }
            ImGui::EndCombo();
        }
        if (emitter.contains("from_damage")) {
            json from = emitter["from_damage"];
            if (slider(tr("particles.from_damage").c_str(), from, 1, 100))
                values["from_damage"] = from;
            dim(tr("particles.damage_note"));
        }
        json facing = emitter["facing"];
        if (three_numbers(tr("particles.facing").c_str(), facing, 0.01f, "%.2f"))
            values["facing"] = facing;
        nozzle_inspector(emitter, values);
        json at = emitter["at"];
        if (three_numbers(tr("particles.at").c_str(), at, 1, "%.0f"))
            values["at"] = at;
        remove = ImGui::Button(tr("particles.remove").c_str());
        ImGui::PopID();
    }
    ImGui::Dummy(px(0, 4));
    dim(tr("particles.of_model", {lights_.model, std::to_string(lights_.scenes)}));
    if (remove) {
        const std::string id = lights_.emitter;
        if (edit_light("emitter.remove", {{"model", lights_.model}, {"id", id}}))
            lights_.emitter.clear();
    } else if (!values.empty()) {
        edit_light("emitter.set",
                   {{"model", lights_.model}, {"id", lights_.emitter}, {"values", values}});
    }
}

// ---- over the preview ------------------------------------------------------------------------

bool app::lights_shown() const {
    return chosen_.what == selection::kind::body && !playing_ && lit() &&
           lights_.of == chosen_.name && !lights_.model.empty();
}

bool app::aim_at_lights() {
    if (!lights_.around || !lights_shown())
        return false;
    const auto frame = stage_->body(chosen_.name);
    if (!frame)
        return false;
    // Fitted once to a body, so that nothing shifts under the pointer as its lamps are changed.
    if (const auto now = scene_ + "\n" + chosen_.name + "\n" + lights_.model;
        lights_.fitted != now) {
        lights_.fitted = now;
        lights_.distance = std::max(lights_.shape.radius, 20) * 2.6;
        lights_.centre = {};
    }
    const double yaw = lights_.yaw * std::numbers::pi / 180,
                 down = lights_.down * std::numbers::pi / 180;
    const auto& at = lights_.centre;
    const stage_point eye{at[0] - std::sin(yaw) * std::cos(down) * lights_.distance,
                          at[1] - std::cos(yaw) * std::cos(down) * lights_.distance,
                          at[2] + std::sin(down) * lights_.distance};
    stage_->look_from(stage_viewpoint{in_world(*frame, eye), in_world(*frame, at), view_fov});
    return true;
}

/// Where on the hull the place `share` of the picture is, and the way the hull faces there, both
/// in the body's axes.
std::optional<app::hull_place> app::hull_under(const std::array<double, 2>& share) {
    const auto frame = stage_->body(chosen_.name);
    const auto eye = stage_->eye();
    if (!frame || !eye)
        return std::nullopt;
    std::optional<hull_place> best;
    double nearest = 0;
    for (const auto& face : lights_.shape.faces) {
        std::array<stage_point, 3> at{};
        std::array<std::array<double, 2>, 3> seen{};
        std::array<double, 3> depth{};
        bool whole = true;
        for (std::size_t k = 0; whole && k < 3; ++k) {
            at[k] = {face[k][0], face[k][1], face[k][2]};
            const auto world = in_world(*frame, at[k]);
            depth[k] = dot(minus(world, eye->origin), eye->ahead);
            const auto on = stage_->on_picture(world);
            whole = on && depth[k] > 1;
            if (whole)
                seen[k] = *on;
        }
        if (!whole)
            continue;
        const auto side = [](const std::array<double, 2>& a, const std::array<double, 2>& b,
                             const std::array<double, 2>& c) {
            return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
        };
        const double area = side(seen[0], seen[1], seen[2]);
        if (std::abs(area) < 1e-12)
            continue;
        const std::array<double, 3> part{side(seen[1], seen[2], share) / area,
                                         side(seen[2], seen[0], share) / area,
                                         side(seen[0], seen[1], share) / area};
        if (part[0] < 0 || part[1] < 0 || part[2] < 0)
            continue;
        // (Shares of the picture are not shares of the face: what is farther takes less of it.)
        const double over = part[0] / depth[0] + part[1] / depth[1] + part[2] / depth[2];
        if (best && 1 / over >= nearest)
            continue;
        nearest = 1 / over;
        hull_place found;
        for (std::size_t k = 0; k < 3; ++k)
            found.at = plus(found.at, at[k], part[k] / depth[k] / over);
        const auto a = minus(at[1], at[0]), b = minus(at[2], at[0]);
        found.out = of_length_one(
            {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]});
        if (dot(found.out, minus(in_body(*frame, eye->origin), found.at)) < 0)
            found.out = {-found.out[0], -found.out[1], -found.out[2]};
        best = found;
    }
    return best;
}

/// Puts a lamp there, or an emitter of the kind `effect` (empty: the first there is).
void app::put_on_hull(const hull_place& place, const std::string& effect) {
    const bool emitter = lights_.adding_emitter || !effect.empty();
    lights_.adding = lights_.adding_emitter = false;
    json args{{"model", lights_.model}};
    if (emitter) {
        // (Just off the hull, which would hide what is inside it.)
        json made{{"at", whole_place(plus(place.at, place.out, 1))},
                  {"facing", short_way(place.out)}};
        if (!effect.empty())
            made["effect"] = effect;
        args["emitter"] = made;
    } else {
        // (A lamp stands a little off the hull, so that the hull throws no shadow on all of it.)
        const double off = std::clamp(lights_.shape.radius / 60.0, 1.0, 12.0);
        args["light"] = {{"at", whole_place(plus(place.at, place.out, off))},
                         {"reach", std::max(lights_.shape.radius * 2, 100)},
                         {"cone", 40},
                         {"facing", short_way(place.out)},
                         {"halo", static_cast<int>(std::ceil(off))}};
    }
    const auto done = run(emitter ? "emitter.add" : "light.add", args);
    if (!done)
        return;
    const auto typed = last_command_;
    changed();
    last_command_ = typed;
    can_undo_ = true;
    say(tr("hint.changed"));
    const auto id = done->value("id", std::string());
    lights_.light = emitter ? std::string() : id;
    lights_.emitter = emitter ? id : std::string();
}

void app::lights_over_preview(ImVec2 at, ImVec2 size) {
    preview_handles_.clear();
    const auto frame = stage_->body(chosen_.name);
    const auto eye = stage_->eye();
    if (!frame || !eye)
        return;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetCursorScreenPos(at);
    ImGui::InvisibleButton("##lamps", size, view_buttons);
    bool hovered = ImGui::IsItemHovered();
    // The view around the body takes the pointer first where it is on the ball.
    if (lights_.around && stage_->looking_from()) {
        if (hovered && !io.WantTextInput) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                lights_.held.clear();
                lights_.moved = json::object();
            }
            if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
                const std::string id = lights_.light.empty() ? lights_.emitter : lights_.light;
                if (id.empty())
                    show_all_outside();
                for (const auto& piece : lights_.light.empty() ? lights_.emitters : lights_.lights)
                    if (!id.empty() && piece.value("id", std::string()) == id)
                        lights_.centre = point_of(piece["at"]);
            }
        }
        const auto window = stage_->seen_through();
        if (look_about({lights_.yaw, lights_.down, lights_.distance, lights_.centre, lights_.pulled,
                        std::max(lights_.shape.radius, 20) * .3,
                        lights_.shape.radius * 40.0 + 2000},
                       hovered, at, size, window ? window->focal * size.x / window->width : size.x))
            hovered = false;
    }
    // (Particles held over the hull are let go on it as an emitter of theirs.)
    const auto* const dragged = resources_->dragged();
    const bool bringing = dragged && dragged->kind == "particle" &&
                          ImGui::IsMouseHoveringRect(at, ImVec2(at.x + size.x, at.y + size.y));
    const auto let_go = resources_->dropped_here("particle");
    const ImVec2 mouse = io.MousePos;
    const std::array<double, 2> pointed{static_cast<double>((mouse.x - at.x) / size.x),
                                        static_cast<double>((mouse.y - at.y) / size.y)};
    const auto seen = [&](const stage_point& p) -> std::optional<ImVec2> {
        const auto share = stage_->on_picture(in_world(*frame, p));
        if (!share)
            return std::nullopt;
        return ImVec2(at.x + static_cast<float>((*share)[0]) * size.x,
                      at.y + static_cast<float>((*share)[1]) * size.y);
    };
    // (A lamp stands a little off the hull, so that the hull throws no shadow on all of it.)
    const double off = std::clamp(lights_.shape.radius / 60.0, 1.0, 12.0);
    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->PushClipRect(at, ImVec2(at.x + size.x, at.y + size.y), true);
    const float handle = px(usual_handle_size);
    // (How far along its way the end of a cone's line is, so that it is as long at any distance.)
    const auto length_at = [&](const stage_point& p) {
        const auto a = seen(p),
                   b = seen(plus(p, in_body(*frame, plus(frame->origin, eye->right, 1)),
                                 lights_.shape.radius * .1));
        const double points = a && b ? std::hypot(b->x - a->x, b->y - a->y) : 0;
        return points > .01
                   ? lights_.shape.radius * .1 * static_cast<double>(px(usual_direction)) / points
                   : lights_.shape.radius * .2;
    };
    bool over_handle = false;
    const auto mark = [&](const json& light, bool emitter) {
        const std::string id = light.value("id", std::string()),
                          key = (emitter ? "emitter:" : "light:") + id;
        const bool held = lights_.held == key;
        const stage_point place =
            point_of(held && lights_.moved.contains("at") ? lights_.moved["at"] : light["at"]);
        const auto c = seen(place);
        if (!c)
            return;
        const bool chosen = (emitter ? lights_.emitter : lights_.light) == id;
        const json colours = light.value("colour", json());
        const ImU32 ink = emitter ? particles_->ink(light.value("effect", std::string()))
                                  : IM_COL32(colours[0].get<int>(), colours[1].get<int>(),
                                             colours[2].get<int>(), 255);
        if (light.contains("facing")) {
            const auto way = of_length_one(point_of(held && lights_.moved.contains("facing")
                                                        ? lights_.moved["facing"]
                                                        : light["facing"]));
            const double length = length_at(place);
            const auto tip = plus(place, way, length);
            if (const auto e = seen(tip)) {
                d->AddLine(*c, *e, chosen ? colour::cream : faded(ink, .7f), px(chosen ? 2 : 1));
                if (chosen) {
                    preview_handles_[(emitter ? "emitter_way:" : "way:") + id] = *e;
                    const bool under =
                        hovered && lights_.held.empty() &&
                        std::hypot(mouse.x - e->x, mouse.y - e->y) <= hit(usual_handle_size + 3);
                    d->AddRectFilled(ImVec2(e->x - px(5), e->y - px(5)),
                                     ImVec2(e->x + px(5), e->y + px(5)),
                                     under ? colour::cream : ink);
                    d->AddRect(ImVec2(e->x - px(5), e->y - px(5)),
                               ImVec2(e->x + px(5), e->y + px(5)), colour::back);
                    over_handle = over_handle || under;
                    if (under && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                        lights_.held = key;
                        lights_.turning = true;
                        lights_.tip_depth =
                            dot(minus(in_world(*frame, tip), eye->origin), eye->ahead);
                        lights_.moved = json::object();
                    }
                }
            }
        }
        preview_handles_[key] = *c;
        const bool under = hovered && lights_.held.empty() && !over_handle &&
                           std::hypot(mouse.x - c->x, mouse.y - c->y) <= hit(usual_handle_size + 3);
        over_handle = over_handle || under;
        // (A lamp is round, an emitter stands on its corner.)
        const int sides = emitter ? 4 : 24;
        const float reach = emitter ? handle * 1.2f : handle;
        d->AddNgonFilled(*c, reach, ink, sides);
        d->AddNgon(*c, reach, chosen || under ? colour::cream : colour::back, sides,
                   px(chosen ? 2.5f : 1.5f));
        d->AddText(ImVec2(c->x + handle + px(3), c->y - px(8)), colour::text, id.c_str());
        if (under && !lights_.adding && !lights_.adding_emitter &&
            ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            lights_.light = emitter ? std::string() : id;
            lights_.emitter = emitter ? id : std::string();
            lights_.held = key;
            lights_.turning = false;
            lights_.moved = json::object();
        }
    };
    for (const auto& light : lights_.lights)
        mark(light, false);
    for (const auto& emitter : lights_.emitters)
        mark(emitter, true);

    // Putting a new one on the hull.
    if (bringing || (hovered && (lights_.adding || lights_.adding_emitter))) {
        const auto place = hull_under(pointed);
        ImGui::SetMouseCursor(place ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_NotAllowed);
        if (let_go && !place)
            tell(tr("particles.add_how"));
        if (place) {
            const auto from = seen(place->at),
                       to = seen(plus(place->at, place->out, length_at(place->at)));
            if (from && to)
                d->AddLine(*from, *to, colour::cream, px(2));
            d->AddCircle(mouse, handle, colour::cream, 0, px(2));
            if (let_go || (!bringing && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
                d->PopClipRect();
                put_on_hull(*place, let_go ? let_go->name : std::string());
                return;
            }
        }
    }
    const std::string hint = tr(lights_.adding             ? "lights.add_how"
                                : lights_.adding_emitter   ? "particles.add_how"
                                : lights_.emitters.empty() ? "lights.over"
                                                           : "particles.over");
    d->AddText(nullptr, 0, ImVec2(at.x + px(8), at.y + px(6)), colour::dim, hint.c_str(), nullptr,
               size.x - px(32) - (lights_.around ? 2 * ball_radius() : 0));
    d->PopClipRect();

    if (lights_.held.empty())
        return;
    const bool of_emitter = lights_.held.starts_with("emitter:");
    const std::string held_id = lights_.held.substr(lights_.held.find(':') + 1);
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2)) {
        if (!lights_.turning) {
            if (const auto place = hull_under(pointed))
                lights_.moved["at"] =
                    whole_place(plus(place->at, place->out, of_emitter ? 1 : off));
        } else {
            // The place under the pointer as deep in the picture as the line's end was.
            const auto middle = plus(eye->origin, eye->ahead, lights_.tip_depth);
            const auto here = stage_->on_picture(middle);
            const double step = std::max(lights_.tip_depth / 4, 8.0);
            const auto beside = stage_->on_picture(plus(middle, eye->right, step)),
                       above = stage_->on_picture(plus(middle, eye->up, step));
            if (here && beside && above && (*beside)[0] != (*here)[0] &&
                (*above)[1] != (*here)[1]) {
                const auto end =
                    plus(plus(middle, eye->right,
                              (pointed[0] - (*here)[0]) / ((*beside)[0] - (*here)[0]) * step),
                         eye->up, (pointed[1] - (*here)[1]) / ((*above)[1] - (*here)[1]) * step);
                for (const auto& piece : of_emitter ? lights_.emitters : lights_.lights)
                    if (piece.value("id", std::string()) == held_id) {
                        const auto way = minus(in_body(*frame, end), point_of(piece["at"]));
                        if (dot(way, way) > 1)
                            lights_.moved["facing"] = short_way(way);
                    }
            }
        }
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const json moved = lights_.moved;
        lights_.held.clear();
        lights_.moved = json::object();
        if (!moved.empty())
            edit_light(of_emitter ? "emitter.set" : "light.set",
                       {{"model", lights_.model}, {"id", held_id}, {"values", moved}});
    }
}

} // namespace starspeed::studio
