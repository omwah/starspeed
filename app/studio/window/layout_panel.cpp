// The Encounter view's composed view and editing boxes, and what their pointer and keys ask for
// done by the `encounter.` commands.

#include "studio/window/app.h"
#include "studio/window/body_panel.h"
#include "studio/window/encounter_picture.h"
#include "studio/window/encounter_view.h"
#include "studio/window/layout_view.h"
#include "studio/window/strings.h"
#include "studio/window/theme.h"

#include <imgui.h>

namespace starspeed::studio {

namespace {

constexpr int turn = 65536;
using json = nlohmann::ordered_json;

} // namespace

void encounter_view::move_ships(const layout_edit& edit) {
    change("encounter.move",
           {{"name", name_}, {"ships", edit.who}, {"by", {edit.by[0], edit.by[1], edit.by[2]}}});
}

void encounter_view::put_waiting() {
    if (const auto moved = layout_->take_nudged(); moved.kind == layout_edit::what::move)
        move_ships(moved);
}

void encounter_view::begin_layout() {
    // (Either a ship is chosen or a sun or world: the keys are for what the inspector shows.)
    if (!bodies_->chosen().empty())
        chosen_ = the_encounter;
    before_ = chosen_;
    if (info_.is_null()) {
        layout_->begin({}, {}, false, chosen_);
        return;
    }
    layout_->begin(encounter_items(info_, options_), encounter_system(doc_), editable_, chosen_);
}

void encounter_view::composed_panel() {
    const bool shown =
        ImGui::Begin(named("composed").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    if (info_.is_null()) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextWrapped("%s", (name_.empty() ? tr("encounter.none") : trouble_).c_str());
        ImGui::PopStyleColor();
    } else if (shown) {
        if (layout_->still_again() || (layout_->still_asked() && draw_picture_))
            draw_still();
        layout_->show_still({picture_, picture_w_, picture_h_, picture_old_, picture_trouble_});
        layout_->composed();
    }
    ImGui::End();
}

void encounter_view::edit_panel() {
    const bool shown =
        ImGui::Begin(named("edit").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    if (!info_.is_null() && shown) {
        ImGui::BeginDisabled(!editable_);
        if (ImGui::Button(tr("encounter.add_ship").c_str())) {
            // (Ahead of the player, each further along the row than the last.)
            auto at = place_of(the_player);
            at[0] += static_cast<int>(ships()) * 1600;
            at[1] += 6000;
            at[2] = 0;
            add_ship(at);
        }
        ImGui::EndDisabled();
        if (!editable_) {
            const auto words = tr("encounter.read_only_short");
            same_line_if_fits(ImGui::CalcTextSize(words.c_str()).x);
            ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
            ImGui::TextUnformatted(words.c_str());
            ImGui::PopStyleColor();
        }
        same_line_if_fits(button_width(tr("encounter.fit").c_str()));
        layout_->boxes();
    }
    ImGui::End();
}

void encounter_view::end_layout() {
    const layout_edit edit = layout_->end();
    // (A ship clicked takes the inspector from a sun or world, and the other way round.)
    if (chosen_ != before_)
        bodies_->choose({});
    if (!edit.pressed.empty())
        bodies_->choose(edit.pressed);
    if ((chosen_ != before_ && chosen_ >= 0) || !edit.pressed.empty())
        front_ = named("encounter_inspector");

    switch (edit.kind) {
    case layout_edit::what::none:
        break;
    case layout_edit::what::add:
        add_ship(edit.by);
        break;
    case layout_edit::what::move:
        move_ships(edit);
        break;
    case layout_edit::what::remove:
        chosen_ = the_encounter;
        change("encounter.remove_ship", {{"name", name_}, {"ships", edit.who}});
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
