// The Encounter view's middle panel: the layout views, and what their pointer asks for done by the
// `encounter.` commands.

#include "studio/window/app.h"
#include "studio/window/encounter_view.h"
#include "studio/window/layout_view.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <numbers>

namespace starspeed::studio {

namespace {

constexpr int turn = 65536;
using json = nlohmann::ordered_json;

std::string body_name(const std::string& id) {
    return tr(id == "sys.sun"     ? "layout.sun"
              : id == "sys.world" ? "layout.world"
                                  : "layout.second");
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
    explicit from_commands(encounter_view& view) : view_(view) {}
    std::vector<layout_body> get(const std::vector<layout_body>& game) const override {
        const json& list = view_.body_list();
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
        return view_.move_body(id, to, why);
    }

private:
    encounter_view& view_;
};

} // namespace

std::unique_ptr<layout_bodies> listed_bodies(encounter_view& view) {
    return std::make_unique<from_commands>(view);
}

json encounter_view::body_subject() const {
    return system_.empty() ? json{{"encounter", name_}} : json{{"system", system_}};
}

bool encounter_view::bodies_editable() const {
    if (!bodies_.is_object())
        return false;
    if (!system_.empty())
        return bodies_["layout"]["editable"].get<bool>();
    return editable_;
}

void encounter_view::read_bodies() {
    bodies_ = json();
    body_edit_ = json();
    if (system_.empty() && name_.empty())
        return;
    const std::string said = owner_.hint();
    if (const auto made = owner_.run("body.list", body_subject(), false))
        bodies_ = *made;
    else if (system_.empty())
        owner_.say(said); // (what is wrong with the encounter is told by itself)
    // (The picture has them where the pack puts them, but for those moved.)
    games::supply::body_places moved;
    if (bodies_.is_object())
        for (const auto& one : bodies_["bodies"])
            if (one["from"] != "scenery")
                moved[one["id"].get<std::string>()] = {one["place"][0].get<int>(),
                                                       one["place"][1].get<int>(),
                                                       one["place"][2].get<int>()};
    layout_->place_bodies(moved);
}

void encounter_view::open_system(const std::string& system) {
    if (options_.is_null())
        if (const auto made = owner_.run("encounter.options", json::object(), false))
            options_ = *made;
    if (system != system_) {
        body_.clear();
        layout_->lock(true);
        layout_->fit();
    }
    system_ = system;
    chosen_ = the_encounter;
    read();
}

bool encounter_view::move_body(const std::string& id, const std::array<double, 3>& to,
                               std::string& why) {
    json args = body_subject();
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

void encounter_view::body_rows() {
    if (!bodies_.is_object() || bodies_["bodies"].empty()) {
        if (!system_.empty())
            ImGui::TextWrapped("%s", tr("layout.no_bodies").c_str());
        return;
    }
    ImGui::SeparatorText(tr("layout.bodies").c_str());
    for (const auto& one : bodies_["bodies"]) {
        const auto id = one["id"].get<std::string>();
        if (ImGui::Selectable(body_name(id).c_str(), body_ == id))
            body_ = id;
    }
}

void encounter_view::body_inspector() {
    if (!bodies_.is_object())
        return;
    const json* found = nullptr;
    for (const auto& one : bodies_["bodies"])
        if (one["id"] == body_)
            found = &one;
    if (!found)
        return;
    const json body = *found;
    const std::string id = body_;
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

    if (layout_->locked()) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextWrapped("%s", tr("layout.locked_words").c_str());
        ImGui::PopStyleColor();
    }
    ImGui::PushID(id.c_str());
    ImGui::PushItemWidth(-190);
    ImGui::BeginDisabled(layout_->locked() || !bodies_editable());
    bool changed = typed(tr("layout.distance").c_str(), distance, "%.0f", body_edit_);
    changed |= typed(tr("layout.round").c_str(), bearing, "%.3f", body_edit_);
    changed |= typed(tr("layout.above_level").c_str(), above, "%.3f", body_edit_);
    const auto from = body["from"].get<std::string>();
    ImGui::BeginDisabled(from != (system_.empty() ? "encounter" : "layout"));
    const bool back = ImGui::Button(tr("layout.put_back").c_str(), ImVec2(-1, 0));
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::PopItemWidth();
    ImGui::PopID();
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", tr("layout.from_" + from).c_str());
    ImGui::TextWrapped(
        "%s", tr("encounter.size", {std::to_string(body["radius"].get<long long>())}).c_str());
    ImGui::PopStyleColor();

    if (changed) {
        const double r = std::clamp(distance, 1.0, games::supply::farthest_body - 1.0),
                     b = bearing * degree, e = std::clamp(above, -90.0, 90.0) * degree;
        std::string why;
        if (move_body(
                id, {r * std::cos(e) * std::sin(b), r * std::cos(e) * std::cos(b), r * std::sin(e)},
                why))
            read();
        else
            owner_.tell(why);
    } else if (back) {
        json args = body_subject();
        args["body"] = id;
        change("body.reset", args);
    }
}

void encounter_view::map_panel() {
    ImGui::Begin(panel("map").c_str(), nullptr,
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (!system_.empty()) {
        // (Only the player's ship, where ships arrive, to judge the sun and worlds by.)
        layout_item own;
        own.label = tr("layout.arrival");
        own.ink = colour::ship;
        own.size = static_cast<int>(options_.value("player_size", 300LL));
        int none = -1;
        const layout_edit edit = layout_->frame({own}, system_, bodies_editable(), none);
        ImGui::End();
        if (!edit.pressed.empty())
            body_ = edit.pressed;
        if (edit.kind == layout_edit::what::body) {
            std::string why;
            if (move_body(edit.body, edit.to, why))
                read();
            else
                owner_.tell(why);
        }
        return;
    }
    if (info_.is_null()) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextWrapped("%s", (name_.empty() ? tr("encounter.none") : trouble_).c_str());
        ImGui::PopStyleColor();
        ImGui::End();
        return;
    }
    ImGui::BeginDisabled(!editable_);
    if (ImGui::Button(tr("encounter.add_ship").c_str())) {
        // (Ahead of the player, each further along the row than the last.)
        const auto from = place_of(the_player);
        const int along = static_cast<int>(ships()) * 1600;
        add_ship(from[0] + along, from[1] + 6000);
    }
    ImGui::EndDisabled();
    if (!editable_) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextUnformatted(tr("encounter.read_only_short").c_str());
        ImGui::PopStyleColor();
    }
    ImGui::SameLine(0, 14);

    std::vector<layout_item> items;
    for (std::size_t i = 0; i <= ships(); ++i) {
        const int who = static_cast<int>(i);
        const json empty = json::object();
        const json& stand = who == the_player
                                ? (doc_.contains("player") ? doc_["player"] : empty)
                                : doc_["ships"][i - 1];
        layout_item one;
        one.place = place_of(who);
        one.heading = stand.value("heading", 0) & (turn - 1);
        one.pitch = stand.value("pitch", 0) & (turn - 1);
        if (who == the_player) {
            one.label = tr("encounter.your_ship");
            one.ink = colour::ship;
            one.size = static_cast<int>(options_.value("player_size", 300LL));
        } else {
            one.species = stand.value("species", std::string());
            one.kind = stand.value("kind", std::string());
            one.label = std::to_string(who) + "  " + one.species + " " + one.kind;
            one.ink = species_ink(one.species);
            one.size = static_cast<int>(size_of(stand));
        }
        one.wrong = wrong(who);
        items.push_back(std::move(one));
    }
    const json where = doc_.value("at", json());
    const std::string system = where.is_string() ? where.get<std::string>()
                               : where.is_array() && !where.empty() && where[0].is_string()
                                   ? where[0].get<std::string>()
                                   : std::string();
    const int before = chosen_;
    const layout_edit edit = layout_->frame(items, system, editable_, chosen_);
    ImGui::End();
    // (A ship clicked takes the inspector from a sun or world, and the other way round.)
    if (chosen_ != before)
        body_.clear();
    if (!edit.pressed.empty())
        body_ = edit.pressed;

    switch (edit.kind) {
    case layout_edit::what::none:
        break;
    case layout_edit::what::add:
        add_ship(edit.by[0], edit.by[1]);
        break;
    case layout_edit::what::move:
        change("encounter.move", {{"name", name_},
                                  {"ships", edit.who},
                                  {"by", {edit.by[0], edit.by[1], edit.by[2]}}});
        break;
    case layout_edit::what::body: {
        std::string why;
        if (layout_->bodies_source().move(name_, edit.body, edit.to, why))
            read();
        else
            owner_.tell(why);
        break;
    }
    case layout_edit::what::heading:
    case layout_edit::what::pitch: {
        const char* const key = edit.kind == layout_edit::what::heading ? "heading" : "pitch";
        // (A pitch below the level is written as a turn the other way, as the inspector does.)
        const int value = edit.kind == layout_edit::what::pitch && edit.value > turn / 2
                              ? edit.value - turn
                              : edit.value;
        const int who = edit.who.front();
        if (who != the_player) {
            change("encounter.set_ship",
                   {{"name", name_}, {"ship", who}, {"values", {{key, value}}}});
        } else if (!doc_.value("player", json::object()).contains("place")) {
            const auto p = place_of(the_player);
            set("player", json{{"place", {p[0], p[1], p[2]}}, {key, value}});
        } else {
            set_player(key, value);
        }
        break;
    }
    }
}

} // namespace starspeed::studio
