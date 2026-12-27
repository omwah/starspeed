#include "studio/window/body_panel.h"

#include "studio/window/app.h"
#include "studio/window/layout_view.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <numbers>

namespace starspeed::studio {

namespace {

using json = nlohmann::ordered_json;

std::string body_name(const std::string& id) {
    return tr(id == "sys.sun"     ? "layout.sun"
              : id == "sys.world" ? "layout.world"
                                  : "layout.second");
}

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

/// A number typed into a field (`held` keeps it while it is typed); true where the field is left
/// changed, with the number in `value`.
bool typed(const char* label, double& value, const char* form, json& held) {
    const std::string id = std::to_string(ImGui::GetID(label));
    double shown = held.is_object() && held.value("id", std::string()) == id
                       ? held.value("value", value)
                       : value;
    ImGui::InputDouble(label, &shown, 0, 0, form);
    if (ImGui::IsItemActive())
        held = json{{"id", id}, {"value", shown}};
    if (!ImGui::IsItemDeactivatedAfterEdit())
        return false;
    held = json();
    const bool changed = shown != value;
    value = shown;
    return changed;
}

/// The sun and worlds as the studio's commands list them: what the views show and drag.
class from_commands final : public layout_bodies {
public:
    explicit from_commands(body_panel& panel) : panel_(panel) {}
    std::vector<layout_body> get(const std::vector<layout_body>& game) const override {
        const json& list = panel_.list();
        if (!list.is_object())
            return game;
        std::vector<layout_body> out;
        for (const auto& one : list["bodies"]) {
            const auto& at = one["place"];
            out.push_back({one["id"].get<std::string>(),
                           {at[0].get<double>(), at[1].get<double>(), at[2].get<double>()},
                           one["radius"].get<double>()});
        }
        return out;
    }
    bool move(const std::string&, const std::string& id, const std::array<double, 3>& to,
              std::string& why) override {
        return panel_.move(id, to, why);
    }

private:
    body_panel& panel_;
};

} // namespace

std::unique_ptr<layout_bodies> listed_bodies(body_panel& panel) {
    return std::make_unique<from_commands>(panel);
}

body_panel::body_panel(app& owner, layout_view& layout, std::string kept_in,
                       std::function<void()> changed)
    : owner_(owner), layout_(layout), kept_in_(std::move(kept_in)), changed_(std::move(changed)) {}

bool body_panel::read() {
    list_ = json();
    edit_ = json();
    if (subject_.is_object())
        if (const auto made = owner_.run("body.list", subject_, false))
            list_ = *made;
    // (The picture has them where the pack puts them, but for those moved.)
    games::supply::body_places moved;
    if (list_.is_object())
        for (const auto& one : list_["bodies"])
            if (one["from"] != "scenery")
                moved[one["id"].get<std::string>()] = {one["place"][0].get<int>(),
                                                       one["place"][1].get<int>(),
                                                       one["place"][2].get<int>()};
    layout_.place_bodies(moved);
    return list_.is_object();
}

bool body_panel::editable() const {
    return list_.is_object() && list_.contains(kept_in_) && list_[kept_in_]["editable"].get<bool>();
}

bool body_panel::move(const std::string& id, const std::array<double, 3>& to, std::string& why) {
    json args = subject_;
    args["body"] = id;
    json place = json::array();
    for (const double v : to)
        place.push_back(static_cast<long long>(std::llround(std::clamp(v, -1e9, 1e9))));
    args["place"] = place;
    if (!owner_.run("body.move", args)) {
        why = owner_.hint();
        return false;
    }
    owner_.room_changed();
    return true;
}

bool body_panel::rows() {
    if (!list_.is_object() || list_["bodies"].empty())
        return false;
    ImGui::SeparatorText(tr("layout.bodies").c_str());
    for (const auto& one : list_["bodies"]) {
        const auto id = one["id"].get<std::string>();
        if (ImGui::Selectable(body_name(id).c_str(), chosen_ == id))
            chosen_ = id;
    }
    return true;
}

void body_panel::inspector() {
    if (!list_.is_object())
        return;
    const json* found = nullptr;
    for (const auto& one : list_["bodies"])
        if (one["id"] == chosen_)
            found = &one;
    if (!found)
        return;
    const json body = *found;
    const std::string id = chosen_;
    const double x = body["place"][0].get<double>(), y = body["place"][1].get<double>(),
                 z = body["place"][2].get<double>();
    constexpr double degree = std::numbers::pi / 180;
    double distance = std::sqrt(x * x + y * y + z * z);
    double bearing = std::atan2(x, y) / degree;
    double above = distance > 0 ? std::asin(std::clamp(z / distance, -1.0, 1.0)) / degree : 0;
    // (Rounded as they are shown, so that a field left as it was moves nothing.)
    distance = std::round(distance);
    bearing = std::round(bearing * 1000) / 1000;
    above = std::round(above * 1000) / 1000;

    if (layout_.locked())
        dim(tr("layout.locked_words"));
    ImGui::PushID(id.c_str());
    item_width_beside(190);
    ImGui::BeginDisabled(layout_.locked() || !editable());
    bool changed = typed(tr("layout.distance").c_str(), distance, "%.0f", edit_);
    changed |= typed(tr("layout.round").c_str(), bearing, "%.3f", edit_);
    changed |= typed(tr("layout.above_level").c_str(), above, "%.3f", edit_);
    const auto from = body["from"].get<std::string>();
    ImGui::BeginDisabled(from != kept_in_);
    const bool back = ImGui::Button(tr("layout.put_back").c_str(), ImVec2(-1, 0));
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::PopItemWidth();
    ImGui::PopID();
    dim(tr("layout.from_" + from));
    dim(tr("encounter.size", {std::to_string(body["radius"].get<long long>())}));

    if (changed) {
        const double r = std::clamp(distance, 1.0, games::supply::farthest_body - 1.0),
                     b = bearing * degree, e = std::clamp(above, -90.0, 90.0) * degree;
        std::string why;
        if (move(id,
                 {r * std::cos(e) * std::sin(b), r * std::cos(e) * std::cos(b), r * std::sin(e)},
                 why))
            changed_();
        else
            owner_.tell(why);
    } else if (back) {
        json args = subject_;
        args["body"] = id;
        if (owner_.run("body.reset", args)) {
            owner_.room_changed();
            changed_();
        }
    }
}

void body_panel::problems() const {
    const json found = list_.is_object() ? list_.value("problems", json::array()) : json::array();
    if (!found.empty())
        ImGui::SeparatorText(tr("encounter.problems").c_str());
    for (const auto& one : found) {
        const bool warning = one["warning"].get<bool>();
        ImGui::PushStyleColor(ImGuiCol_Text, warning ? colour::amber : colour::bad);
        ImGui::TextWrapped("%s",
                           tr(warning ? "encounter.warning" : "encounter.wrong",
                              {one["place"].get<std::string>(), one["what"].get<std::string>()})
                               .c_str());
        ImGui::PopStyleColor();
    }
}

} // namespace starspeed::studio
