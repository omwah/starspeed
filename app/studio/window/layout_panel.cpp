// The Encounter view's middle panel: the layout views, and what their pointer asks for done by the
// `encounter.` commands.

#include "studio/window/app.h"
#include "studio/window/body_panel.h"
#include "studio/window/encounter_view.h"
#include "studio/window/layout_view.h"
#include "studio/window/strings.h"

#include <imgui.h>

namespace starspeed::studio {

namespace {

constexpr int turn = 65536;
using json = nlohmann::ordered_json;

} // namespace

void encounter_view::map_panel() {
    ImGui::Begin(panel("map").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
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
    ImGui::SameLine(0, px(14));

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
        bodies_->choose({});
    if (!edit.pressed.empty())
        bodies_->choose(edit.pressed);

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
