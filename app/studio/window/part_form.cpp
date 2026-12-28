// The Parts workspace's panels of the part shown: what it does by how many are fitted, the sockets
// that take it, and the form of its values and of who uses it.

#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"
#include "studio/window/part_view.h"
#include "studio/window/resource_panel.h"
#include "studio/window/system_view.h"
#include "studio/window/value_field.h"

#include <algorithm>
#include <imgui_stdlib.h>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

ImVec2 middle_of_item() {
    return {(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
            (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2};
}

/// Whether a value counts only as a new game begins.
bool of_new_games(const named_value& value) {
    return value.file == starting_goods_file || value.at.starts_with("new_ship/");
}

} // namespace

// ---- what it does -------------------------------------------------------------------------------

void part_view::does_panel() {
    if (!ImGui::Begin(panel("part_does").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar) ||
        !shown_.is_object()) {
        ImGui::End();
        return;
    }
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(shown()->name.c_str());
    ImGui::PopFont();
    for (const auto& job : shown_["jobs"])
        wrapped(tr("parts.job." + job.get<std::string>()));
    if (shown_.contains("craft")) {
        wrapped(tr("parts.craft_elsewhere"));
        if (ImGui::Button(tr("parts.open_craft").c_str())) {
            const auto id = part(); // (the view may go as the other opens)
            ImGui::End();
            owner_.open_ships(id);
            return;
        }
    }
    const int before = reads_;
    results_table();
    extras();
    if (reads_ == before && !shown_["player_reads"].empty()) {
        heading(tr("parts.player_reads"));
        for (const auto& one : shown_["player_reads"]) {
            wrapped(one["words"].get<std::string>());
            dim(tr("ships.lies_in",
                   {one["file"].get<std::string>(), one["at"].get<std::string>()}));
        }
        dim(tr("parts.words_stay"));
    }
    ImGui::End();
}

/// The parts of the list `ids` by name, each once and with how many of it there are.
std::string part_view::names_of(const json& ids) const {
    std::vector<std::pair<std::string, int>> all;
    for (const auto& one : ids) {
        const auto name = name_of(one.get<std::string>());
        const auto held =
            std::ranges::find(all, name, [](const auto& known) -> auto& { return known.first; });
        if (held == all.end())
            all.emplace_back(name, 1);
        else
            ++held->second;
    }
    std::string out;
    for (const auto& [name, count] : all)
        out += (out.empty() ? "" : ", ") + (count > 1 ? std::to_string(count) + " " : "") + name;
    return out;
}

/// A row for each number of the part fitted, a column for each thing it changes.
void part_view::results_table() {
    const auto& rows = shown_["with_so_many_fitted"];
    if (rows.empty()) {
        if (shown_["jobs"].empty())
            dim(tr("parts.no_results"));
        return;
    }
    heading(tr("parts.results"));
    wrapped(tr("parts.results_words"));
    const auto& first = rows.front()["gives"];
    const auto words = [](const json& value) {
        return value.is_boolean() ? tr(value == true ? "ships.yes" : "ships.no")
               : value.is_null()  ? tr("parts.cannot")
                                  : value.dump();
    };
    if (ImGui::BeginTable("results", static_cast<int>(first.size()) + 1,
                          ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuter |
                              ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) {
        ImGui::TableSetupColumn(tr("parts.column.fitted").c_str());
        for (const auto& [name, value] : first.items())
            ImGui::TableSetupColumn(tr("parts.result." + name).c_str());
        ImGui::TableHeadersRow();
        for (const auto& row : rows) {
            const bool usual = row["new_ship"].get<bool>();
            ImGui::TableNextRow();
            if (usual)
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, colour::teal_dark);
            ImGui::TableNextColumn();
            std::string fitted =
                usual ? tr("parts.new_ship_has", {row["fitted"].dump()}) : row["fitted"].dump();
            if (row.contains("in_place_of"))
                fitted = tr("parts.in_place_of", {fitted, names_of(row["in_place_of"])});
            ImGui::TextUnformatted(fitted.c_str());
            for (const auto& [name, value] : row["gives"].items()) {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(words(value).c_str());
            }
        }
        ImGui::EndTable();
    }
    if (rows.back().contains("in_place_of"))
        wrapped(tr("parts.replaces"));
    if (shown_.contains("table_stops_at"))
        wrapped(tr("parts.table_stops",
                   {shown_["table_stops_at"].dump(), shown_["fits_sockets"].dump()}));
    std::string from;
    for (const auto& one : fields_)
        if (one.value.group == "parts" || one.value.group == "extra parts" ||
            one.value.group == "flight")
            from += (from.empty() ? "" : ", ") + words_of_value(one.value.value.name);
    const bool of_its_own = std::ranges::any_of(
        fields_, [](const form_field& one) { return one.value.group != "stores"; });
    dim(!from.empty() ? tr("parts.by_rules", {from})
        : of_its_own  ? tr("parts.by_values")
                      : tr("parts.by_rules_alone"));
}

/// What more of the part than usual may add to: a box for each of the five.
void part_view::extras() {
    if (shown_["fits_sockets"] == 0)
        return;
    heading(tr("parts.extras"));
    dim(tr("parts.extras_words"));
    const auto held = shown_["extra_parts"];
    const auto id = part();
    for (const auto& role : extra_roles()) {
        const std::string name = role.name;
        const bool given = held.contains(name);
        const auto by = given ? held[name]["part"].get<std::string>() : std::string();
        bool on = by == id;
        std::string words = tr("parts.extra." + name);
        if (given && !on)
            words += " " + tr("parts.extra_by", {name_of(by)});
        const bool changed = ImGui::Checkbox((words + "###extra_" + name).c_str(), &on);
        places_["extra_" + name] = middle_of_item();
        if (!changed)
            continue;
        json args{{"adds_to", name}};
        const auto kept = kept_extras_.find(id + "/" + name);
        if (on) {
            args["part"] = id;
            // (Ticked again, it is as it was before the box was cleared.)
            if (!given && kept != kept_extras_.end())
                for (const char* const key : {"above", "percent"})
                    args[key] = kept->second[key];
        } else {
            kept_extras_[id + "/" + name] = held[name];
        }
        change("part.bonus", args);
        return;
    }
}

// ---- its sockets --------------------------------------------------------------------------------

void part_view::sockets_panel() {
    if (!ImGui::Begin(panel("part_sockets").c_str(), nullptr,
                      ImGuiWindowFlags_HorizontalScrollbar) ||
        !shown_.is_object()) {
        ImGui::End();
        return;
    }
    const auto id = part();
    const std::string name = shown()->name;
    wrapped(tr("parts.sockets_words", {name}));
    // (Those that take it first. A copy: a change reads the part anew.)
    std::vector<json> bays(shown_["bays"].begin(), shown_["bays"].end());
    std::ranges::stable_partition(bays, [](const json& bay) {
        return std::ranges::any_of(bay["sockets"],
                                   [](const json& one) { return one["takes_it"] == true; });
    });
    for (const auto& bay : bays) {
        const auto bay_name = bay["bay"].get<std::string>();
        const auto& sockets = bay["sockets"];
        const auto number = bay_called(*game_, bay_name);
        heading(number ? bay_title(*game_, *number) : bay_name);
        ImGui::PushID((std::to_string(opened_) + "/" + bay_name).c_str());
        std::optional<std::size_t> taken, fitted;
        bool takes = false;
        json now;
        if (ImGui::BeginTable("sockets", 3,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                  ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn(tr("parts.column.takes", {name}).c_str());
            ImGui::TableSetupColumn(tr("parts.column.new_ship").c_str(),
                                    ImGuiTableColumnFlags_WidthFixed, px(170));
            ImGui::TableSetupColumn(tr("parts.column.others").c_str());
            ImGui::TableHeadersRow();
            for (std::size_t s = 0; s < sockets.size(); ++s) {
                const auto& socket = sockets[s];
                ImGui::PushID(static_cast<int>(s));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                bool on = socket["takes_it"].get<bool>();
                const bool sole = on && socket["takes"].size() == 1;
                ImGui::BeginDisabled(sole);
                if (ImGui::Checkbox(tr("parts.socket", {std::to_string(s + 1)}).c_str(), &on)) {
                    taken = s;
                    takes = on;
                }
                ImGui::EndDisabled();
                if (sole && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("%s", tr("parts.socket_sole").c_str());
                places_[bay_name + " " + std::to_string(s + 1)] = middle_of_item();
                ImGui::TableNextColumn();
                const auto words = [&](const json& part) {
                    return part.is_null() ? tr("encounter.empty_socket")
                                          : name_of(part.get<std::string>());
                };
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##fitted", words(socket["new_ship"]).c_str())) {
                    json all = json::array({nullptr});
                    for (const auto& one : socket["takes"])
                        all.push_back(one);
                    for (const auto& one : all)
                        // (Two parts may be called the same.)
                        if (ImGui::Selectable(
                                (words(one) + "##" + (one.is_null() ? "" : one.get<std::string>()))
                                    .c_str(),
                                one == socket["new_ship"]) &&
                            one != socket["new_ship"]) {
                            fitted = s;
                            now = one;
                        }
                    ImGui::EndCombo();
                }
                ImGui::TableNextColumn();
                std::string others;
                for (const auto& one : socket["takes"])
                    if (one != id)
                        others += (others.empty() ? "" : ", ") + name_of(one.get<std::string>());
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(others.c_str());
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopID();
        if (taken || fitted) {
            if (taken)
                take(bay_name, *taken, takes);
            else
                fit(bay_name, *fitted, now);
            break;
        }
    }
    dim(tr("parts.sockets_reach"));
    ImGui::End();
}

// ---- the form -----------------------------------------------------------------------------------

void part_view::form_panel() {
    ImGui::Begin(panel("part_inspector").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (owner_.resources().inspecting()) {
        owner_.resources().inspector();
        ImGui::End();
        return;
    }
    if (!shown() || !shown_.is_object()) {
        ImGui::End();
        return;
    }
    const auto one = *shown();
    const int before = reads_;
    ImGui::PushID(one.id.c_str());
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(one.name.c_str());
    ImGui::PopFont();
    dim(tr("systems.id", {one.id}));
    json name = one.name;
    if (held_value(tr("systems.name").c_str(), name, [](json& v) {
            std::string typed = v.get<std::string>();
            if (!ImGui::InputText("##v", &typed))
                return false;
            v = typed;
            return true;
        }))
        change("part.rename", {{"part", one.id}, {"name", name}});
    places_["name"] = middle_of_item();
    if (reads_ == before && !outline_.empty())
        outline_field();
    if (reads_ == before)
        fields();
    if (reads_ == before)
        uses();
    ImGui::PopID();
    ImGui::End();
}

/// The outline of the plain picture, for a part that has none of its own.
void part_view::outline_field() {
    const auto chosen = outline_choice(owner_, on_.pack, *game_, pictures_, outlines_, outline_,
                                       "outline ", places_);
    dim(tr("items.outline_words"));
    if (chosen && *chosen != outline_)
        set_outline(*chosen);
}

void part_view::fields() {
    std::string group = "-", why;
    for (const auto& one : fields_) {
        if (one.value.group != group) {
            group = one.value.group;
            heading(group == "stores" ? tr("parts.stores") : words_of_group(group));
            why.clear();
        }
        if (one.why != why) {
            why = one.why;
            if (!why.empty())
                coloured(colour::amber, why);
        }
        const auto now = value_field(std::to_string(opened_), one.value.value, one.field, one.why,
                                     one.flies, places_);
        if (of_new_games(one.value.value))
            dim(tr("parts.new_games_only"));
        if (now) {
            const std::string name = one.value.value.name; // (the fields are read again)
            set(name, *now);
            return;
        }
    }
}

/// Who has the part and who trades it.
void part_view::uses() {
    heading(tr("parts.uses"));
    if (shown_["fits_sockets"] == 0)
        wrapped(tr("parts.uses.loose"));
    else
        wrapped(tr(shown_["fits_sockets"] == 1 ? "parts.uses.new_ship.one" : "parts.uses.new_ship",
                   {shown_["in_new_ship"].dump(), shown_["fits_sockets"].dump()}));
    for (const auto& one : shown_["encounters"]) {
        const auto name = one.get<std::string>();
        wrapped(tr("parts.uses.encounter", {name}));
    }
    dim(tr("parts.uses.others"));
    heading(tr("parts.prices"));
    if (shown_["prices"].empty())
        dim(tr("parts.not_traded"));
    for (const auto& one : shown_["prices"]) {
        const auto people = one["people"].get<std::string>();
        if (one["sells"] != 0)
            wrapped(tr("parts.sells", {people, one["sells"].dump()}));
        if (one["buys"] != 0)
            wrapped(tr("parts.buys", {people, one["buys"].dump()}));
    }
    if (ImGui::Button(tr("parts.open_goods").c_str(), ImVec2(-1, 0))) {
        owner_.open_system({});
        owner_.systems()->show(system_view::tab::goods);
        return;
    }
    heading(tr("parts.remove"));
    if (ImGui::Button(tr("systems.look_for_mentions").c_str(), ImVec2(-1, 0)))
        ask_removal();
    dim(tr("parts.remove_words"));
}

} // namespace starspeed::studio
