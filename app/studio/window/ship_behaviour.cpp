// The Ships workspace's form for how a people's ship behaves in a fight: which of the pack's
// behaviours it has, those it cannot have with the reason, and the values of its own. And the
// distances of it that the fleets' view draws round the player's ship.

#include "studio/core/behaviours.h"
#include "studio/core/built_behaviours.h"
#include "studio/window/app.h"
#include "studio/window/form_parts.h"
#include "studio/window/layout_view.h"
#include "studio/window/ship_view.h"
#include "studio/window/value_field.h"

#include <algorithm>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// A script's unit as value_units.h names it.
std::string studio_unit(const std::string& unit) {
    return unit == "distance" ? "units" : unit;
}

/// The value `param` of a behaviour as the forms take values: `now` is what it is, `given` whether
/// the file gives it.
data_field field_of_param(const json& param, const json& now, bool given, const json& weapons,
                          const json& kinds, const std::string& kind) {
    data_field out;
    out.title = param["title"].get<std::string>();
    out.unit = studio_unit(param.value("unit", std::string()));
    out.meaning = param.value("about", std::string());
    out.value = now;
    out.there = given;
    out.usual = param.value("default", json());
    const auto type = param["type"].get<std::string>();
    if (type == "number") {
        out.kind = "whole number";
        out.least = param["min"].get<double>();
        out.most = param["max"].get<double>();
    } else if (type == "flag") {
        out.kind = "true or false";
    } else {
        out.kind = "text";
        out.needed = type != "choice"; // (it is never left to anything)
        if (type == "choice")
            for (const auto& one : param["choices"])
                out.one_of.push_back(one);
        for (const auto& [name, its] : (type == "weapon" ? weapons : kinds).items())
            if (type != "choice" && (type == "weapon" || name != kind))
                out.one_of.emplace_back(name);
    }
    return out;
}

} // namespace

bool ship_view::behave(const std::string& behaviour, int version) {
    const auto* const one = shown();
    return one && one->what == of::people &&
           change("fleet.set_behaviour", {{"people", one->people},
                                          {"kind", one->name},
                                          {"behaviour", behaviour},
                                          {"version", version}});
}

bool ship_view::set_behaviour_value(const std::string& value, json now) {
    const auto* const one = shown();
    return one && one->what == of::people &&
           change("fleet.set_behaviour", {{"people", one->people},
                                          {"kind", one->name},
                                          {"values", {{value, std::move(now)}}}});
}

std::string ship_view::why_barred(const json& each, const std::string& title) const {
    const auto kind = plain_words(shown()->name);
    const auto lacks = each.value("lacks", std::string());
    const auto key = "ships.behaviour.lacks." + lacks;
    if (lacks.empty() || !has_words(key))
        return each["why"].get<std::string>();
    return tr(key, {title, kind, words_of_value(lacks)});
}

std::string ship_view::why_not(const std::string& behaviour) const {
    const auto* const one = shown();
    if (!one || one->what != of::people || behaviours_.is_null())
        return {};
    for (const auto& each : behaviours_["peoples"][one->people]["can"][one->name])
        if (each["name"] == behaviour && each.contains("why"))
            return why_barred(each, behaviour_words(each));
    return {};
}

std::string ship_view::behaviour_words(const json& each) const {
    const auto& all = behaviours_["behaviours"];
    const auto* const def = behaviour_of(all, each["name"], each["version"].get<int>());
    const auto* const newest = behaviour_of(all, each["name"]);
    const auto words = def ? (*def)["title"].get<std::string>() : each["name"].get<std::string>();
    return def && def == newest && each["version"] == 1
               ? words
               : tr("ships.behaviour.version", {words, each["version"].dump()});
}

/// The behaviours to choose from, with why the ship cannot have some of them.
bool ship_view::behaviour_choice(const json& ship) {
    const auto& own = ship["behaviour"];
    const auto one = *shown();
    const json can = behaviours_["peoples"][one.people]["can"][one.name];
    // (Of a behaviour with several versions, the newest and the one the ship has.)
    const auto newest = [&](const json& each) {
        return (*behaviour_of(behaviours_["behaviours"], each["name"]))["version"] ==
               each["version"];
    };
    label(tr("ships.behaviour.does"));
    const bool open = ImGui::BeginCombo("##behaviour", behaviour_words(own).c_str());
    field_places_["behaviour"] =
        ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
               (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
    if (!open)
        return false;
    std::optional<std::pair<std::string, int>> taken;
    for (const auto& each : can) {
        const bool now = each["name"] == own["name"] && each["version"] == own["version"];
        if (!now && !newest(each))
            continue;
        const bool barred = !now && each.contains("why");
        const auto words = behaviour_words(each);
        ImGui::BeginDisabled(barred);
        if (ImGui::Selectable((words + "##" + each["name"].get<std::string>()).c_str(), now) &&
            !now)
            taken = {each["name"].get<std::string>(), each["version"].get<int>()};
        ImGui::EndDisabled();
        if (barred && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) &&
            ImGui::BeginTooltip()) {
            ImGui::PushTextWrapPos(px(360));
            ImGui::TextUnformatted(why_barred(each, words).c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }
    ImGui::EndCombo();
    return taken && behave(taken->first, taken->second);
}

bool ship_view::behaviour_group() {
    const auto one = *shown();
    const auto found = fleets_.find(one.people);
    if (found == fleets_.end())
        return false;
    ImGui::Dummy(px(0, 4));
    ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    ImGui::PushFont(owner_.font.bold, 0);
    const bool open =
        ImGui::TreeNodeEx("group/behaviour",
                          ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth |
                              ImGuiTreeNodeFlags_Framed,
                          "%s", words_of_group("behaviour").c_str());
    ImGui::PopFont();
    if (!open)
        return false;
    // (A change reads the ships anew.)
    const json people = found->second;
    const json ship = people["ships"][one.name];
    const auto& own = ship["behaviour"];
    if (!own.is_object()) {
        dim(tr("ships.behaviour.in_script"));
        return false;
    }
    if (!behaviours_trouble_.empty())
        coloured(colour::amber, behaviours_trouble_);
    if (behaviours_.is_null()) {
        coloured(colour::amber, tr("ships.behaviour.not_read"));
        return false;
    }
    // (A ship that cannot do as the file says may be given another behaviour.)
    ImGui::PushID((std::to_string(opened_) + "/behaviour").c_str());
    const bool swapped = behaviour_choice(ship);
    ImGui::PopID();
    if (swapped)
        return true;
    if (own.contains("wrong"))
        coloured(colour::amber, own["wrong"].get<std::string>());
    const auto* const def =
        own.contains("values")
            ? behaviour_of(behaviours_["behaviours"], own["name"], own["version"].get<int>())
            : nullptr;
    if (!def)
        return false;
    const json params = (*def)["params"];
    if (def->contains("about"))
        dim((*def)["about"].get<std::string>());
    // (One made of phases is changed in a panel of its own, and any can be put by for one.)
    const bool built = !built_of_ship().empty();
    if (ImGui::Button(tr(built ? "phases.edit" : "phases.build").c_str())) {
        show(tab::phases);
        if (built)
            built_ = built_of_ship();
    }
    field_places_["behaviour.phases"] =
        ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
               (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
    for (const auto& note : own.value("notes", json::array()))
        coloured(colour::amber, note.get<std::string>());
    const auto& given =
        game_->data().fleet_ships.peoples.at(one.people).ships.at(one.name).behaviour;
    const json as_flown = own.value("as_flown", json::object());
    for (const auto& param : params) {
        const auto name = param["name"].get<std::string>();
        const auto field = field_of_param(param, own["values"][name], given->values.contains(name),
                                          ship["weapons"], people["ships"], one.name);
        const named_value value{"behaviour." + name, "rules/fleet_ships.json",
                                "peoples/" + one.people + "/ships/" + one.name +
                                    "/behaviour/values/" + name};
        // (Where there is nothing to choose, there is nothing to ask.)
        if (field.one_of.size() == 1 && param["type"] != "choice") {
            label(field.title);
            ImGui::TextUnformatted(plain_words(field.value.get<std::string>()).c_str());
            continue;
        }
        const auto flies =
            as_flown.contains(name) ? std::optional(as_flown[name].get<int>()) : std::nullopt;
        // (Another behaviour's value of the same name is another field.)
        if (const auto now =
                value_field(std::to_string(opened_) + "/" + own["name"].get<std::string>(), value,
                            field, {}, flies, field_places_)) {
            set_behaviour_value(name, *now);
            return true;
        }
    }
    return false;
}

std::vector<layout_ring> ship_view::rings_of(const std::string& people,
                                             const std::string& kind) const {
    std::vector<layout_ring> out;
    const auto found = fleets_.find(people);
    if (found == fleets_.end() || !found->second["ships"].contains(kind))
        return out;
    const auto& ship = found->second["ships"][kind];
    const auto& own = ship["behaviour"];
    if (!own.is_object() || !own.contains("values"))
        return out;
    const auto* const def =
        behaviour_of(behaviours_["behaviours"], own["name"], own["version"].get<int>());
    if (!def)
        return out;
    // (A gap is what lies between the two ships: their radii less than between their middles.)
    const double radii = ship["radius"].get<int>() + game_->data().fight_numbers.player_radius;
    constexpr ImU32 inks[] = {colour::sound, colour::words, colour::teal, colour::effect};
    const auto add = [&](const std::string& title, int gap) {
        if (gap > 0)
            out.push_back({gap + radii,
                           title + "  " + tr("ships.behaviour.gap", {std::to_string(gap)}),
                           inks[out.size() % std::size(inks)]});
    };
    for (const auto& param : (*def)["params"]) {
        const auto name = param["name"].get<std::string>();
        const auto& value = own["values"][name];
        if (param["type"] == "weapon")
            add(tr("ships.behaviour.fires_from"),
                ship["weapons"][value.get<std::string>()]["as_flown"]["reach"].get<int>());
        else if (param.value("around", false))
            add(param["title"].get<std::string>(),
                own.contains("as_flown") && own["as_flown"].contains(name)
                    ? own["as_flown"][name].get<int>()
                    : value.get<int>());
    }
    // (Of one made of phases, the gaps its phases keep and those that end them.)
    const auto& people_ships = game_->data().fleet_ships;
    const auto built = people_ships.behaviours.find(built_name(own["name"].get<std::string>()));
    if (!def->contains("odd") || built == people_ships.behaviours.end())
        return out;
    const auto flown = [&](int written) {
        return behaviour_value_flown(*game_, people_ships.peoples.at(people),
                                     {{"unit", "distance"}}, written)
            .value_or(written);
    };
    for (const auto& phase : built->second.phases) {
        const auto called = with_a_capital(plain_words(phase.name));
        for (const auto& value : games::combat::phase_kind_named(phase.does)->values)
            if (value.around)
                add(called + ": " + std::string(value.title),
                    flown(std::get<std::int32_t>(phase.values.at(std::string(value.name)))));
        for (const auto& end : phase.ends)
            if (end.when == "nearer_than" || end.when == "farther_than")
                add(tr("phases.ring", {called}), flown(end.value));
    }
    return out;
}

} // namespace starspeed::studio
