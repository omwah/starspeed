// The Ships workspace's fleets: which ships a people sends in a small and in a full fleet, and
// where each starts from the player's ship, placed in the 3D view and on the flat maps. Places are
// shown as they are flown; the file's own numbers are in the form.

#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"
#include "studio/window/layout_view.h"
#include "studio/window/ship_view.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr int turn = 65536;
/// Ships face the player unless the file says another heading.
constexpr int usual_heading = 0x8000;
constexpr std::size_t most_fleets = 4;
/// How far an arrow key moves a ship, as it is flown.
constexpr int key_step = 100;

/// A ship as the file is to have it: without what it need not say.
json plain_ship(const json& ship) {
    json out{{"kind", ship["kind"]}, {"place", ship["place"]}};
    if (ship.value("heading", usual_heading) != usual_heading)
        out["heading"] = ship["heading"];
    if (ship.value("pitch", 0) != 0)
        out["pitch"] = ship["pitch"];
    return out;
}

int degrees_of(int angle) {
    return static_cast<int>(std::lround(angle * 360.0 / turn));
}
int angle_of(int degrees) {
    return static_cast<int>(std::lround(degrees * (turn / 360.0)));
}

} // namespace

const json* ship_view::people_shown() const {
    const auto found = fleets_.find(fleet_people_);
    return found == fleets_.end() || found->second["fleets"].empty() ? nullptr : &found->second;
}

json ship_view::fleet_ships() const {
    const auto* const people = people_shown();
    return people && fleet_ < (*people)["fleets"].size() ? (*people)["fleets"][fleet_]["ships"]
                                                         : json::array();
}

int ship_view::pace() const {
    const auto* const people = people_shown();
    return people && (*people)["paced"] == true
               ? std::max(game_->data().fight_world.pace_percent, 1)
               : 100;
}

std::array<int, 3> ship_view::written(const std::array<long long, 3>& flown) const {
    std::array<int, 3> out{};
    for (std::size_t k = 0; k < 3; ++k)
        out[k] = static_cast<int>(std::lround(
            static_cast<double>(std::clamp(flown[k], -1000000LL, 1000000LL)) * 100 / pace()));
    return out;
}

void ship_view::show_fleet(std::size_t fleet) {
    const auto* const people = people_shown();
    if (!people || fleet >= (*people)["fleets"].size() || fleet == fleet_)
        return;
    if (!put_moved())
        return;
    layout_->cancel();
    fleet_ = fleet;
    in_fleet_ = -1;
    layout_->fit();
}

json ship_view::plain_fleet() const {
    json out = json::array();
    for (const auto& one : fleet_ships())
        out.push_back(plain_ship(one));
    return out;
}

bool ship_view::put_fleet(json ships, std::size_t fleet) {
    // (The whole fleet is written: what something else made of it since it was read stays.)
    const auto now = read_game(on_.pack);
    const auto held = now ? fleet_shown(*now, fleet_people_) : std::unexpected(now.error());
    const auto* const people = people_shown();
    if (!held || !people || (*held)["fleets"] != (*people)["fleets"]) {
        changed_elsewhere();
        return false;
    }
    for (auto& one : ships)
        one = plain_ship(one);
    const int chosen = in_fleet_;
    if (!change("fleet.set_ships",
                {{"people", fleet_people_}, {"size", fleet + 1}, {"ships", std::move(ships)}}))
        return false;
    // (The fleet is another now, by a change of the chosen ship's own.)
    in_fleet_ = chosen <= static_cast<int>(fleet_ships().size()) ? chosen : -1;
    return true;
}

bool ship_view::put_moved() {
    const auto by = std::exchange(moved_, std::nullopt);
    auto ships = fleet_ships();
    if (!by || *by == std::array<int, 3>{} || in_fleet_ < 1 ||
        in_fleet_ > static_cast<int>(ships.size()))
        return true;
    auto& ship = ships[static_cast<std::size_t>(in_fleet_) - 1];
    std::array<long long, 3> to{};
    for (std::size_t k = 0; k < 3; ++k)
        to[k] = ship["place_as_flown"][k].get<long long>() + (*by)[k];
    ship["place"] = written(to);
    return put_fleet(std::move(ships), fleet_);
}

void ship_view::add_ship(int across, int ahead) {
    const auto* const people = people_shown();
    if (!people)
        return;
    auto ships = fleet_ships();
    // (The kind chosen beside the button.)
    const auto& kinds = (*people)["ships"];
    const auto kind = kinds.contains(new_kind_) ? new_kind_ : kinds.begin().key();
    ships.push_back({{"kind", kind}, {"place", written({across, ahead, 0})}});
    const auto count = static_cast<int>(ships.size());
    if (put_fleet(std::move(ships), fleet_))
        in_fleet_ = count;
}

void ship_view::remove_ship() {
    auto ships = fleet_ships();
    if (in_fleet_ < 1 || in_fleet_ > static_cast<int>(ships.size()))
        return;
    if (ships.size() == 1) {
        owner_.tell(tr("ships.last_ship"));
        return;
    }
    ships.erase(static_cast<std::size_t>(in_fleet_) - 1);
    if (put_fleet(std::move(ships), fleet_))
        in_fleet_ = -1;
}

void ship_view::turn_ship(int who, const char* which, int angle) {
    auto ships = fleet_ships();
    if (who < 1 || who > static_cast<int>(ships.size()))
        return;
    ships[static_cast<std::size_t>(who) - 1][which] = angle;
    put_fleet(std::move(ships), fleet_);
}

/// Which people's fleets are shown, which of them, and what adds to it.
void ship_view::fleet_bar() {
    std::vector<std::pair<std::string, std::string>> peoples;
    for (const auto& [name, people] : fleets_)
        peoples.emplace_back(name, people["called"].get<std::string>());
    ImGui::SetNextItemWidth(px(130));
    if (ImGui::BeginCombo("##people",
                          fleets_.at(fleet_people_)["called"].get<std::string>().c_str())) {
        for (const auto& [name, words] : peoples)
            if (ImGui::Selectable((words + "##" + name).c_str(), name == fleet_people_) &&
                name != fleet_people_)
                // (Its first ship is the one shown: the list and the fleets go together.)
                for (std::size_t i = 0; i < all_.size(); ++i)
                    if (all_[i].what == of::people && all_[i].people == name) {
                        choose(i);
                        break;
                    }
        ImGui::EndCombo();
    }
    const auto* const people = people_shown();
    if (!people)
        return;
    const std::size_t count = (*people)["fleets"].size();
    for (std::size_t i = 0; i < count; ++i) {
        const auto words = i == 0   ? tr("ships.fleet.small")
                           : i == 1 ? tr("ships.fleet.full")
                                    : tr("ships.fleet.number", {std::to_string(i + 1)});
        same_line_if_fits(check_width(words.c_str()));
        if (ImGui::RadioButton(words.c_str(), fleet_ == i))
            show_fleet(i);
    }
    if (count < most_fleets) {
        same_line_if_fits(button_width(tr("ships.fleet.larger").c_str()));
        if (ImGui::Button(tr("ships.fleet.larger").c_str())) {
            // (It begins as the largest there is.)
            if (put_moved() && put_fleet((*people_shown())["fleets"][count - 1]["ships"], count))
                show_fleet(count);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("ships.fleet.larger_tip").c_str());
    }
    const auto* const there = people_shown(); // (read again by a change)
    if (!there)
        return;
    const auto& kinds = (*there)["ships"];
    if (!kinds.contains(new_kind_))
        new_kind_ = kinds.begin().key();
    same_line_if_fits(px(110) + button_width(tr("encounter.add_ship").c_str()), px(14));
    ImGui::SetNextItemWidth(px(100));
    if (ImGui::BeginCombo("##kind", plain_words(new_kind_).c_str())) {
        for (const auto& [kind, ship] : kinds.items())
            if (ImGui::Selectable(plain_words(kind).c_str(), kind == new_kind_))
                new_kind_ = kind;
        ImGui::EndCombo();
    }
    same_line_if_fits(button_width(tr("encounter.add_ship").c_str()));
    if (ImGui::Button(tr("encounter.add_ship").c_str())) {
        // (Ahead of the player, each further along the row than the last.)
        if (put_moved())
            add_ship(static_cast<int>(fleet_ships().size()) * 1600, 6000);
    }
}

/// The arrow keys: the next or the last ship, or with Shift the ship chosen moved that way, which
/// is one change once Shift is let go or the pointer takes hold of something.
void ship_view::fleet_keys() {
    const auto& io = ImGui::GetIO();
    const bool here = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !io.WantTextInput;
    if (here && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        moved_.reset();
        layout_->cancel();
    }
    if (moved_ && (!here || !io.KeyShift || ImGui::IsAnyMouseDown()))
        put_moved();
    if (!here || io.KeyCtrl || io.KeyAlt || ImGui::IsAnyMouseDown())
        return;
    const int count = static_cast<int>(fleet_ships().size());
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) && in_fleet_ >= 1) {
        if (put_moved())
            remove_ship();
        return;
    }
    const int across = (ImGui::IsKeyPressed(ImGuiKey_RightArrow) ? 1 : 0) -
                       (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ? 1 : 0);
    const int ahead = (ImGui::IsKeyPressed(ImGuiKey_UpArrow) ? 1 : 0) -
                      (ImGui::IsKeyPressed(ImGuiKey_DownArrow) ? 1 : 0);
    const int up = (ImGui::IsKeyPressed(ImGuiKey_PageUp) ? 1 : 0) -
                   (ImGui::IsKeyPressed(ImGuiKey_PageDown) ? 1 : 0);
    if (across == 0 && ahead == 0 && up == 0)
        return;
    if (io.KeyShift) {
        if (in_fleet_ < 1)
            return;
        auto by = moved_.value_or(std::array<int, 3>{});
        by[0] += across * key_step;
        by[1] += ahead * key_step;
        by[2] += up * key_step;
        moved_ = by;
        return;
    }
    const int way = across != 0 ? across : -ahead;
    if (count > 0 && way != 0)
        in_fleet_ = in_fleet_ < 1 ? 1 : (in_fleet_ - 1 + way + count) % count + 1;
}

void ship_view::fleet_panel() {
    // (Not made ready while another panel is over it: the first time takes a while.)
    fleet_seen_ =
        ImGui::Begin(panel("fleets").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse) &&
        game_.has_value();
    if (!fleet_seen_) {
        // (A move by the keys ends with the panel out of sight too.)
        put_moved();
        ImGui::End();
        return;
    }
    if (!people_shown()) {
        dim(tr("ships.no_fleets"));
        ImGui::End();
        return;
    }
    fleet_keys();
    if (people_shown())
        fleet_bar();
    if (!people_shown()) { // (something else took them out of the pack)
        ImGui::End();
        return;
    }
    const auto ships = fleet_ships();
    std::vector<layout_item> items(1);
    items[0].label = tr("encounter.your_ship");
    items[0].ink = colour::ship;
    items[0].size = game_->data().fight_numbers.player_radius;
    const json people = *people_shown();
    for (std::size_t i = 0; i < ships.size(); ++i) {
        const auto& ship = ships[i];
        layout_item one;
        one.species = fleet_people_;
        one.kind = ship["kind"].get<std::string>();
        one.label = std::to_string(i + 1) + "  " + plain_words(one.kind);
        for (std::size_t k = 0; k < 3; ++k)
            one.place[k] = ship["place_as_flown"][k].get<int>() +
                           (moved_ && in_fleet_ == static_cast<int>(i) + 1 ? (*moved_)[k] : 0);
        one.heading = ship["heading"].get<int>() & (turn - 1);
        one.pitch = ship["pitch"].get<int>() & (turn - 1);
        one.size = people["ships"][one.kind]["radius"].get<int>();
        one.ink = ink_of({of::people, fleet_people_, one.kind, {}, {}});
        items.push_back(std::move(one));
    }
    // (Of the ship chosen in the fleet, else of the one the list shows.)
    if (in_fleet_ >= 1 && in_fleet_ <= static_cast<int>(ships.size()))
        layout_->set_rings(
            rings_of(fleet_people_,
                     ships[static_cast<std::size_t>(in_fleet_) - 1]["kind"].get<std::string>()));
    else if (shown() && shown()->what == of::people && shown()->people == fleet_people_)
        layout_->set_rings(rings_of(fleet_people_, shown()->name));
    else
        layout_->set_rings({});
    const layout_edit edit = layout_->frame(items, {}, true, in_fleet_);
    ImGui::End();
    switch (edit.kind) {
    case layout_edit::what::none:
    case layout_edit::what::body:
        break;
    case layout_edit::what::add:
        add_ship(edit.by[0], edit.by[1]);
        break;
    case layout_edit::what::move: {
        auto to = ships;
        for (const int who : edit.who) {
            if (who < 1 || who > static_cast<int>(to.size()))
                continue; // (the player's ship is where the fleet is measured from)
            auto& ship = to[static_cast<std::size_t>(who) - 1];
            std::array<long long, 3> place{};
            for (std::size_t k = 0; k < 3; ++k)
                place[k] = ship["place_as_flown"][k].get<long long>() + edit.by[k];
            ship["place"] = written(place);
        }
        put_fleet(std::move(to), fleet_);
        break;
    }
    case layout_edit::what::heading:
        turn_ship(edit.who.front(), "heading", edit.value);
        break;
    case layout_edit::what::pitch:
        // (A pitch below the level is written as a turn the other way.)
        turn_ship(edit.who.front(), "pitch",
                  edit.value > turn / 2 ? edit.value - turn : edit.value);
        break;
    }
}

/// The fleet shown in the inspector: its ships, and the one chosen with its numbers.
void ship_view::fleet_form() {
    const auto* const people = people_shown();
    if (!people) {
        dim(tr("ships.no_fleets"));
        return;
    }
    const auto ships = fleet_ships();
    const auto size = fleet_ == 0   ? tr("ships.fleet.small")
                      : fleet_ == 1 ? tr("ships.fleet.full")
                                    : tr("ships.fleet.number", {std::to_string(fleet_ + 1)});
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(
        tr("ships.fleet.title", {(*people)["called"].get<std::string>(), size}).c_str());
    ImGui::PopFont();
    dim(tr(fleet_ < 2 ? "ships.fleet.words" : "ships.fleet.beyond_words"));
    if ((*people).contains("most_in_a_fleet"))
        for (const auto& [kind, most] : (*people)["most_in_a_fleet"].items())
            dim(tr("ships.fleet.most", {plain_words(kind), most.dump()}));
    for (std::size_t i = 0; i < ships.size(); ++i) {
        const int who = static_cast<int>(i) + 1;
        if (ImGui::Selectable((std::to_string(who) + "  " +
                               plain_words(ships[i]["kind"].get<std::string>()) + "##ship")
                                  .c_str(),
                              in_fleet_ == who, 0, row_size())) {
            if (put_moved())
                in_fleet_ = who;
            return;
        }
    }
    if (in_fleet_ < 1 || in_fleet_ > static_cast<int>(ships.size())) {
        dim(tr("ships.fleet.choose"));
        return;
    }
    const auto at = static_cast<std::size_t>(in_fleet_) - 1;
    const json& ship = ships[at];
    // (The fields are of this ship of this fleet alone.)
    ImGui::PushID((std::to_string(opened_) + "/" + fleet_people_ + "/" + std::to_string(fleet_) +
                   "/" + std::to_string(in_fleet_) + "/" + std::to_string(ships.size()))
                      .c_str());
    heading(tr("ships.fleet.ship", {std::to_string(in_fleet_)}));
    auto to = ships;
    bool changed = false;
    std::vector<std::pair<json, std::string>> kinds;
    for (const auto& [kind, its] : (*people)["ships"].items())
        kinds.emplace_back(kind, plain_words(kind));
    json kind = ship["kind"];
    if (choice(tr("ships.fleet.kind"), kind, kinds)) {
        to[at]["kind"] = kind;
        changed = true;
    }
    json place = ship["place"];
    if (whole_numbers(tr("ships.fleet.place").c_str(), place, 3) && !changed) {
        to[at]["place"] = place;
        changed = true;
    }
    if (pace() != 100)
        dim(tr("ships.fleet.as_flown",
               {ship["place_as_flown"][0].dump(), ship["place_as_flown"][1].dump(),
                ship["place_as_flown"][2].dump(), std::to_string(pace())}));
    json heading_now = degrees_of(ship["heading"].get<int>() & (turn - 1)) % 360;
    if (slider(tr("encounter.heading").c_str(), heading_now, 0, 359) && !changed) {
        to[at]["heading"] = angle_of(heading_now.get<int>());
        changed = true;
    }
    json pitch_now = degrees_of(ship["pitch"].get<int>());
    if (slider(tr("encounter.pitch").c_str(), pitch_now, -90, 90) && !changed) {
        to[at]["pitch"] = angle_of(pitch_now.get<int>());
        changed = true;
    }
    dim(tr("ships.fleet.heading_words"));
    ImGui::BeginDisabled(ships.size() < 2);
    const bool gone = ImGui::Button(tr("encounter.remove_ship").c_str(), ImVec2(-1, 0));
    ImGui::EndDisabled();
    if (ships.size() < 2)
        dim(tr("ships.last_ship"));
    ImGui::PopID();
    if (changed)
        put_fleet(std::move(to), fleet_);
    else if (gone)
        remove_ship();
}

} // namespace starspeed::studio
