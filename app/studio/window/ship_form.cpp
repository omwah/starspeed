// The Ships workspace's form: what the ship shown comes to in a fight, what is fitted in it, and
// each of its values with its unit, what it may be and what it usually is.

#include "studio/window/app.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_panel.h"
#include "studio/window/ship_view.h"
#include "studio/window/value_field.h"

#include <algorithm>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

std::optional<ImVec2> ship_view::field_place(const std::string& value) const {
    const auto found = field_places_.find(value);
    return found == field_places_.end() ? std::nullopt : std::optional(found->second);
}

void ship_view::form_panel() {
    field_places_.clear();
    ImGui::Begin(panel("ship_inspector").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (owner_.resources().inspecting()) {
        owner_.resources().inspector();
        ImGui::End();
        return;
    }
    const auto* const one = shown();
    if (!one) {
        ImGui::End();
        return;
    }
    // (Each ship's fields are its own.)
    ImGui::PushID(fleet_seen_ ? "fleet" : one->key().c_str());
    if (fleet_seen_) {
        fleet_form();
        ImGui::PopID();
        ImGui::End();
        return;
    }
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(one->words.c_str());
    ImGui::PopFont();
    if (!one->why.empty()) {
        coloured(colour::amber, one->why);
        ImGui::PopID();
        ImGui::End();
        return;
    }
    in_a_fight();
    const int before = reads_;
    if (one->what == of::player)
        sockets();
    if (reads_ == before)
        fields();
    ImGui::PopID();
    ImGui::End();
}

/// What the ship comes to as it is flown.
void ship_view::in_a_fight() {
    const auto& one = *shown();
    const auto* const row = compared(one);
    if (!row)
        return;
    heading(tr("ships.in_a_fight"));
    const auto line = [&](const char* key, const char* name) {
        if (row->contains(name))
            wrapped(tr(key, {(*row)[name].dump()}));
    };
    line("ships.fight.speed", "metres_a_second");
    if (row->contains("seconds_to_top_speed"))
        line("ships.fight.seconds", "seconds_to_top_speed");
    else if (one.what != of::craft)
        wrapped(tr("ships.fight.no_thrust"));
    line("ships.fight.turns", "degrees_a_second");
    line("ships.fight.takes", "gone_after_damage");
    line("ships.fight.radius", "radius_metres");
    for (const auto& weapon : row->value("weapons", json::array())) {
        std::string words = tr("ships.fight.weapon",
                               {with_a_capital(plain_words(weapon["weapon"].get<std::string>())),
                                weapon["damage"].dump()});
        if (weapon.contains("reach_metres"))
            words += " " + tr("ships.fight.weapon_reach", {weapon["reach_metres"].dump()});
        if (weapon.contains("seconds_between_shots"))
            words += " " + tr("ships.fight.weapon_wait", {weapon["seconds_between_shots"].dump()});
        wrapped(words);
    }
    if (one.what != of::player)
        return;
    const auto& comes_to = own_["comes_to"];
    for (const char* const name : {"power", "shield_front", "shield_back", "radar_percent",
                                   "drive_parts_working", "fuel_for_a_whole_leg"})
        if (comes_to.contains(name))
            wrapped(tr("ships.comes_to." + std::string(name), {comes_to[name].dump()}));
}

bool ship_view::fit(const std::string& bay, std::size_t socket, json part) {
    // (The whole bay is written: what something else fitted in it since it was read stays.)
    const auto now = read_game(on_.pack);
    const auto held = now ? player_ship_shown(*now) : std::unexpected(now.error());
    if (!held || (*held)["bays"] != own_["bays"]) {
        changed_elsewhere();
        return false;
    }
    json parts = json::array();
    for (const auto& one : own_["bays"])
        if (one["bay"] == bay)
            for (const auto& each : one["sockets"])
                parts.push_back(parts.size() == socket ? part : each["new_ship"]);
    return change("ship.fit", {{"bay", bay}, {"parts", std::move(parts)}});
}

/// The parts of a new game's ship, a choice for each socket.
void ship_view::sockets() {
    heading(tr("ships.fitted"));
    dim(tr("ships.fitted_words"));
    const auto bays = own_["bays"]; // (a change reads the ship anew)
    for (const auto& bay : bays) {
        const auto name = bay["bay"].get<std::string>();
        ImGui::PushID((std::to_string(opened_) + "/" + name).c_str());
        for (std::size_t s = 0; s < bay["sockets"].size(); ++s) {
            const auto& socket = bay["sockets"][s];
            std::vector<std::pair<json, std::string>> parts{
                {nullptr, tr("encounter.empty_socket")}};
            for (const auto& part : socket["takes"])
                parts.emplace_back(part, plain_words(part.get<std::string>()));
            json fitted = socket["new_ship"];
            if (!choice(with_a_capital(plain_words(name)) + " " + std::to_string(s + 1), fitted,
                        parts))
                continue;
            fit(name, s, fitted);
            ImGui::PopID();
            return;
        }
        ImGui::PopID();
    }
    dim(tr("ships.sockets_fixed"));
}

void ship_view::fields() {
    std::string group, why;
    bool open = false;
    // (How a people's ship behaves comes after how it flies, before its weapons.)
    bool behaves = shown()->what == of::people;
    for (std::size_t i = 0; i < fields_.size(); ++i) {
        const auto& one = fields_[i];
        if (i == 0 || one.group != group) {
            if (behaves && one.group != "hull" && one.group != "flight" && one.group != "turning") {
                behaves = false;
                if (behaviour_group())
                    return;
            }
            group = one.group;
            why.clear();
            // (The player's ship has many groups: the first are open.)
            ImGui::Dummy(px(0, 4));
            ImGui::SetNextItemOpen(shown()->what != of::player || group == "hull" ||
                                       group == "body" || group == "flight" || group == "turning",
                                   ImGuiCond_Once);
            ImGui::PushFont(owner_.font.bold, 0);
            open =
                ImGui::TreeNodeEx(("group/" + group).c_str(),
                                  ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                      ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_Framed,
                                  "%s", words_of_group(group).c_str());
            ImGui::PopFont();
        }
        if (!open)
            continue;
        if (one.why != why) {
            why = one.why;
            if (!why.empty())
                coloured(colour::amber, why);
        }
        if (field(one))
            return; // (the fields are others now)
    }
}

/// The number a fight has for a value of the ship shown, where that is another.
std::optional<int> ship_view::flown_as(const named_value& value) const {
    const auto& one = *shown();
    const auto people = fleets_.find(one.people);
    if (one.what != of::people || people == fleets_.end())
        return number_as_flown(*game_, value);
    // (A people's ships are taken at the pace by its script.)
    json at = people->second["ships"][one.name];
    auto name = value.name;
    if (const auto dot = name.find('.'); dot != std::string::npos) {
        at = json(at["weapons"][name.substr(0, dot)]);
        name = name.substr(dot + 1);
    }
    const json flown = at.value("as_flown", json::object());
    if (!flown.contains(name) || flown[name] == at[name])
        return std::nullopt;
    return flown[name].get<int>();
}

bool ship_view::field(const form_field& one) {
    if (!one.field)
        return false;
    // (Those of a pack read again for another reason than a change made here are new ones: what is
    // being typed or dragged never goes to what an undo brought.)
    const std::string value = one.value.name; // (the field goes as the pack is read again)
    if (value == "model" || value.ends_with(".model")) {
        ImGui::PushID((std::to_string(opened_) + "/" + value).c_str());
        ImGui::BeginDisabled(!one.why.empty());
        const bool changed = model_field(one);
        ImGui::EndDisabled();
        ImGui::PopID();
        return changed;
    }
    const auto now = value_field(std::to_string(opened_), one.value, *one.field, one.why,
                                 flown_as(one.value), field_places_);
    // (Refused, the value stays as it was; the form is drawn as before.)
    if (now)
        set(value, *now);
    return now.has_value();
}

/// A model, by its name in the list it is drawn from: chosen in a list, in the Browser, or
/// dragged from it.
bool ship_view::model_field(const form_field& one) {
    const auto& ship = *shown();
    const std::string name = one.value.name;
    // (A people's ships are drawn from a list of its own, whose first model is 256.)
    const bool of_fleet = ship.what == of::people && name == "model";
    const int first = of_fleet ? 256 : 0;
    const std::string set_name = of_fleet ? fleet_model_set(*game_, ship.people) : "ships";
    std::vector<std::pair<json, std::string>> models;
    for (const auto& [mesh, radius] : meshes_of(set_name))
        models.emplace_back(first + static_cast<int>(models.size()), plain_words(mesh));
    json now = one.field->value;
    if (models.empty()) {
        label(words_of_value(name));
        dim(tr("ships.no_model_list", {now.dump()}));
        return false;
    }
    const bool changed = choice(words_of_value(name), now, models);
    std::optional<int> taken;
    const auto number_of = [set_name, first, this](const std::string& model) -> std::optional<int> {
        const auto& names = meshes_of(set_name);
        for (std::size_t i = 0; i < names.size(); ++i)
            if (model == set_name + ":" + names[i].first)
                return first + static_cast<int>(i);
        owner_.tell(tr("ships.other_list", {model, set_name}));
        return std::nullopt;
    };
    if (const auto dropped = owner_.resources().dropped_here("model"))
        taken = number_of(dropped->name);
    if (ImGui::SmallButton(tr("assets.pick_model").c_str())) {
        // (It is for this ship: another shown, or the pack read again, drops the choice.)
        const auto key = ship.key();
        const int opened = opened_;
        const auto still = [this, key, opened] {
            return shown() && this->ship() == key && opened_ == opened && !fleet_seen_;
        };
        owner_.resources().pick(
            words_of_value(name), {"model"},
            model_id(set_name, now.is_number_integer() ? now.get<int>() - first : -1),
            [this, still, number_of, name](const resource& model) {
                if (!still())
                    return;
                if (const auto number = number_of(model.name))
                    set(name, *number);
            },
            still);
    }
    if (taken)
        now = *taken;
    if (!changed && !taken)
        return false;
    set(name, now);
    return true;
}

} // namespace starspeed::studio
