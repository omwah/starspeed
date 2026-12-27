// The Ships workspace's form: what the ship shown comes to in a fight, what is fitted in it, and
// each of its values with its unit, what it may be and what it usually is.

#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_panel.h"
#include "studio/window/ship_view.h"

#include <algorithm>
#include <imgui_stdlib.h>
#include <limits>
#include <string_view>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// The unit a value is written in, as the key of its words (empty: it counts something).
std::string unit_of(std::string name, const std::string& file) {
    // (A weapon's value has the weapon's name before it.)
    if (const auto dot = name.find('.'); dot != std::string::npos)
        name = name.substr(dot + 1);
    const auto ends = [&](std::initializer_list<std::string_view> all) {
        return std::ranges::any_of(all, [&](std::string_view one) { return name.ends_with(one); });
    };
    const auto is = [&](std::initializer_list<std::string_view> all) {
        return std::ranges::find(all, name) != all.end();
    };
    if (name == "missile_mass")
        return "mass_thousandths";
    if (file == "rules/fight_world.json" && name == "reverse_fraction")
        return "thousandths";
    if (file == "rules/fight_world.json" &&
        (is({"thrust_accel", "throttle_catch_up", "thrust_cancel", "drift_decay",
             "unpowered_drift_decay", "craft_thruster_sway", "craft_thruster_heave",
             "craft_thruster_surge"})))
        return "fine";
    if (is({"throttle_spool", "thruster_ramp", "cooldown", "life", "steer_after"}) ||
        ends({"_frames"}))
        return "frames";
    if (ends({"_ticks", "_delay", "_life_extra"}) || name == "delay_per_emitter")
        return "ticks";
    if (ends({"_percent"}) || is({"hull_low", "gunner_lead", "wingman_lead"}))
        return "percent";
    if (ends({"turn_rate"}))
        return "turn_rate";
    if (is({"gunner_turn", "gunner_error", "gunner_fire_within", "wingman_turn", "wingman_error",
            "wingman_fire_within", "sight_cone"}))
        return "angle";
    if (name == "accel")
        return "speed_a_frame";
    if (ends({"speed", "thruster_top"}))
        return "speed";
    if (is({"radius", "reach", "launch_at", "gun_ahead", "bolt_side", "probe_ahead",
            "craft_station", "recall_tolerance", "recall_standoff", "wingman_guard",
            "wingman_clear"}) ||
        ends({"_radius", "_range", "_drop", "_distance", "gunner_reach"}))
        return "units";
    if (is({"damage", "blaster_damage", "cannon_damage", "heavy_cannon_damage"}))
        return "points";
    return {};
}

std::string with_a_capital(std::string words) {
    if (!words.empty() && words.front() >= 'a' && words.front() <= 'z')
        words.front() = static_cast<char>(words.front() - 'a' + 'A');
    return words;
}

/// The name of a value as the form has it: its own words, else its name in the file.
std::string words_of(const std::string& name) {
    const auto dot = name.find('.');
    const auto own = dot == std::string::npos ? name : name.substr(dot + 1);
    if (const auto key = "ships.value." + own; has_words(key))
        return tr(key);
    return with_a_capital(plain_words(own));
}

std::string words_of_group(const std::string& group) {
    constexpr std::string_view weapon = "weapon.";
    if (group.starts_with(weapon))
        return tr("ships.group.weapon_named", {plain_words(group.substr(weapon.size()))});
    auto key = "ships.group." + group;
    std::ranges::replace(key, ' ', '_');
    return tr(key);
}

int limit(const std::optional<double>& given, int otherwise) {
    return given && std::abs(*given) < 2e9 ? static_cast<int>(*given) : otherwise;
}

} // namespace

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
    for (std::size_t i = 0; i < fields_.size(); ++i) {
        const auto& one = fields_[i];
        if (i == 0 || one.group != group) {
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

bool ship_view::field(const form_field& one) {
    const auto& name = one.value.name;
    if (!one.field)
        return false;
    const auto& f = *one.field;
    // (Those of a pack read again for another reason than a change made here are new ones: what is
    // being typed or dragged never goes to what an undo brought.)
    ImGui::PushID((std::to_string(opened_) + "/" + name).c_str());
    ImGui::BeginDisabled(!one.why.empty());
    const auto words = words_of(name);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    json now = f.value;
    bool changed = false;
    const int low = limit(f.least, std::numeric_limits<int>::min() / 2),
              high = limit(f.most, std::numeric_limits<int>::max() / 2);
    if (name == "model" || name.ends_with(".model")) {
        changed = model_field(one);
        ImGui::EndDisabled();
        ImGui::PopID();
        return changed;
    }
    if (!f.one_of.empty()) {
        std::vector<std::pair<json, std::string>> all;
        for (const auto& value : f.one_of)
            all.emplace_back(value, value.is_string() ? plain_words(value.get<std::string>())
                                                      : value.dump());
        changed = choice(words, now, all);
    } else if (f.kind == "whole number") {
        if (!now.is_number())
            now = std::max(low, 0);
        const json was = now;
        changed = held_value(words.c_str(), now, [&](json& v) {
            int number = v.get<int>();
            const float pull = std::max(.2f, static_cast<float>(std::abs(number)) / 200);
            if (!ImGui::DragInt("##v", &number, pull, low, high, "%d",
                                ImGuiSliderFlags_AlwaysClamp))
                return false;
            v = number;
            return true;
        });
        field_places_[name] = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
                                     (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
    } else if (now.is_array() && now.size() == 3 &&
               std::ranges::all_of(now, [](const json& v) { return v.is_number_integer(); })) {
        changed = whole_numbers(words.c_str(), now, 3);
    } else {
        // (Not one of the kinds the form has a field for.)
        label(words);
        dim(now.is_null() ? tr("ships.not_given")
                          : (now.is_string() ? now.get<std::string>() : now.dump()));
    }
    // What it is in, what it may be, and what it is where the file leaves it out.
    std::string about;
    const auto add = [&](const std::string& what) {
        if (!what.empty())
            about += (about.empty() ? "" : ". ") + what;
    };
    if (const auto unit = unit_of(name, one.value.file); !unit.empty())
        add(tr("ships.unit." + unit));
    if (f.least && f.most)
        add(tr("ships.from_to", {whole_or_not(*f.least).dump(), whole_or_not(*f.most).dump()}));
    if (!f.usual.is_null())
        add(tr("ships.usually", {f.usual.dump()}));
    else if (!f.there && !f.needed)
        add(tr("ships.left_out"));
    bool usual = false;
    if (!about.empty())
        dim(about);
    if (f.there && !f.needed && !f.usual.is_null() && f.value != f.usual && one.why.empty()) {
        same_line_if_fits(button_width(tr("ships.back_to_usual").c_str()));
        usual = ImGui::SmallButton(tr("ships.back_to_usual").c_str());
    }
    ImGui::EndDisabled();
    if (ImGui::IsMouseHoveringRect(
            at, ImVec2(at.x + ImGui::GetContentRegionAvail().x, ImGui::GetCursorScreenPos().y)) &&
        ImGui::IsWindowHovered() && ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(px(360));
        if (!f.meaning.empty())
            ImGui::TextUnformatted(f.meaning.c_str());
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextUnformatted(tr("ships.lies_in", {one.value.file, one.value.at}).c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    ImGui::PopID();
    if (changed || usual) {
        const std::string value = name; // (the field goes as the pack is read again)
        // (Refused, the value stays as it was; the form is drawn as before.)
        set(value, usual ? json() : now);
        return true;
    }
    return false;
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
        label(words_of(name));
        dim(tr("ships.no_model_list", {now.dump()}));
        return false;
    }
    const bool changed = choice(words_of(name), now, models);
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
            words_of(name), {"model"},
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
