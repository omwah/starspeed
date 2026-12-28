#include "studio/window/ship_view.h"

#include "studio/core/behaviours.h"
#include "studio/core/fight_units.h"
#include "studio/core/trial.h"
#include "studio/window/app.h"
#include "studio/window/fight_feel.h"
#include "studio/window/form_parts.h"
#include "studio/window/layout_view.h"
#include "studio/window/resource_panel.h"
#include "studio/window/resource_picture.h"

#include <algorithm>
#include <cmath>
#include <imgui_internal.h>
#include <string_view>
#include <tuple>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// The first of a people's ships in its list of models, as the numbers of the ships count.
constexpr int first_fleet_model = 256;

/// A number as an answer has it, or a dash where there is none.
std::string cell(const json& row, const char* name) {
    return row.contains(name) ? row[name].dump() : std::string("-");
}

/// "heavy 80, 333 m, 1.7 s", one after the other.
std::string weapon_words(const json& row) {
    std::string out;
    for (const auto& one : row.value("weapons", json::array())) {
        out += (out.empty() ? "" : ";  ") + one["weapon"].get<std::string>() + " " +
               one["damage"].dump();
        if (one.contains("reach_metres"))
            out += ", " + tr("ships.metres", {one["reach_metres"].dump()});
        if (one.contains("seconds_between_shots"))
            out += ", " + tr("ships.seconds", {one["seconds_between_shots"].dump()});
    }
    return out.empty() ? tr("ships.no_weapon") : out;
}

} // namespace

std::string ship_view::entry::key() const {
    return what == of::player  ? "player"
           : what == of::craft ? "craft/" + name
                               : people + "/" + name;
}

ship_view::ship_view(app& owner, studio_session& on, SDL_Renderer* renderer)
    : owner_(owner), on_(on), renderer_(renderer),
      feel_(std::make_unique<fight_feel>(owner, on, *this)),
      layout_(std::make_unique<layout_view>(on.pack, renderer, owner.gpu())) {
    layout_->fix_player(true);
}

ship_view::~ship_view() {
    SDL_DestroyTexture(picture_);
}

// ---- which ship --------------------------------------------------------------------------------

std::string ship_view::ship() const {
    const auto* const one = shown();
    return one ? one->key() : std::string();
}

std::string ship_view::shown_name() const {
    const auto* const one = shown();
    return one ? one->words : std::string();
}

void ship_view::open(const std::string& name) {
    ++opened_;
    // (After an undo too: what is told there is no more so.)
    told_ = json();
    question_.reset();
    let_go();
    read();
    feel_->read(true);
    if (name.empty())
        return;
    const auto wanted = in_small_letters(name);
    for (const bool alone : {false, true})
        for (std::size_t i = 0; i < all_.size(); ++i)
            if (in_small_letters(alone ? all_[i].name : all_[i].key()) == wanted) {
                choose(i);
                return;
            }
    owner_.tell(tr("ships.no_such", {name}));
}

void ship_view::let_go() {
    moved_.reset();
    layout_->cancel();
    owner_.resources().drop_pick();
}

void ship_view::choose(std::size_t at) {
    if (at >= all_.size() || at == at_)
        return;
    const auto wanted = all_[at];
    put_moved(); // (a move by the keys is done, not dropped)
    let_go();
    // (The pack may have been read again, with other ships in the list.)
    const auto found = std::ranges::find(all_, wanted);
    if (found == all_.end())
        return;
    at = static_cast<std::size_t>(found - all_.begin());
    at_ = at;
    // (A ship placed in a fleet is one like it, until another kind is chosen there.)
    if (all_[at].what == of::people && !all_[at].name.empty())
        new_kind_ = all_[at].name;
    // (The fleets are those of the people whose ship is shown.)
    if (all_[at].what == of::people && all_[at].people != fleet_people_ &&
        fleets_.contains(all_[at].people)) {
        fleet_people_ = all_[at].people;
        fleet_ = 0;
        in_fleet_ = -1;
        layout_->fit();
    }
    read_fields();
}

void ship_view::read() {
    const auto was = shown() ? std::optional(all_[at_]) : std::nullopt;
    const auto fleet_was = std::tuple(fleet_people_, fleet_, plain_fleet());
    ++reads_;
    mesh_names_.clear();
    trouble_.clear();
    all_.clear();
    fields_.clear();
    fleets_.clear();
    encounters_.clear();
    own_ = craft_ = compared_ = peoples_ = behaviours_ = json();
    behaviours_trouble_.clear();
    game_.reset();
    moved_.reset();
    layout_->cancel();
    // (The viewer goes by the pack as it was: what is shown is drawn again.)
    if (viewer_)
        viewer_->renew();
    picture_of_.clear();
    picture_trouble_.clear();
    at_ = 0;
    auto game = read_game(on_.pack);
    if (!game) {
        trouble_ = game.error().message;
        in_fleet_ = -1;
        return;
    }
    game_ = std::move(*game);
    feel_->read(false);

    const auto own = player_ship_shown(*game_);
    if (own)
        own_ = *own;
    all_.push_back(
        {of::player, {}, "player", tr("ships.yours"), own ? std::string() : own.error().message});
    if (const auto craft = craft_shown(*game_)) {
        craft_ = *craft;
        for (const auto& one : craft_["craft"]) {
            // (A craft that no item launches has only its number.)
            const auto name = one["craft"].get<std::string>();
            const bool number = name.find_first_not_of("0123456789") == std::string::npos;
            all_.push_back({of::craft,
                            {},
                            name,
                            number ? tr("ships.craft_number", {name}) : plain_words(name),
                            {}});
        }
    }
    // (Null where no ship has one, or they cannot be read at all.)
    if (std::ranges::any_of(game_->data().fleet_ships.peoples,
                            [](const auto& one) { return flown_by_behaviours(one.second); })) {
        if (auto behaviours = read_behaviours(on_.pack, *game_, game_->data().fleet_ships)) {
            behaviours_ = std::move(*behaviours);
            for (const auto& one : behaviours_["unread"])
                behaviours_trouble_ +=
                    (behaviours_trouble_.empty() ? "" : "\n") + one.get<std::string>();
        } else {
            behaviours_trouble_ = behaviours.error().message;
        }
    }
    read_built();
    peoples_ = fleets_listed(*game_)["peoples"];
    for (const auto& people : peoples_) {
        const auto name = people["people"].get<std::string>();
        if (people["editable"] != true) {
            all_.push_back({of::people,
                            name,
                            {},
                            people["called"].get<std::string>(),
                            people["why"].get<std::string>()});
            continue;
        }
        for (const auto& kind : people["kinds"])
            all_.push_back({of::people,
                            name,
                            kind.get<std::string>(),
                            plain_words(kind.get<std::string>()),
                            {}});
        if (const auto fleet =
                fleet_shown(*game_, name, behaviours_.is_null() ? nullptr : &behaviours_))
            fleets_[name] = *fleet;
    }
    compared_ = ships_compared(*game_);
    if (was)
        if (const auto again = std::ranges::find(all_, *was); again != all_.end())
            at_ = static_cast<std::size_t>(again - all_.begin());

    if (!fleets_.contains(fleet_people_)) {
        fleet_people_ = fleets_.empty() ? std::string() : fleets_.begin()->first;
        fleet_ = 0;
        in_fleet_ = -1;
        layout_->fit();
    }
    if (const auto* const people = people_shown()) {
        fleet_ = std::min(fleet_, (*people)["fleets"].size() - 1);
    }
    // (A ship is known by its number alone: in another fleet the number is another ship's.)
    if (std::tuple(fleet_people_, fleet_, plain_fleet()) != fleet_was)
        in_fleet_ = -1;
    // (The layout draws each kind with the model it had when the game was loaded there.)
    std::string models;
    for (const auto& [name, people] : fleets_)
        for (const auto& [kind, ship] : people["ships"].items())
            models += name + "/" + kind + "=" + ship["model"].dump() + "\n";
    if (std::exchange(models_, models) != models)
        layout_->forget();

    constexpr std::string_view folder = "encounters/", ending = ".json";
    for (const auto& path : on_.pack.files())
        if (path.starts_with(folder) && path.ends_with(ending))
            encounters_.push_back(
                path.substr(folder.size(), path.size() - folder.size() - ending.size()));
    if (std::ranges::find(encounters_, try_name_) == encounters_.end())
        try_name_ = encounters_.empty() ? std::string() : encounters_.front();
    read_fields();
}

void ship_view::read_fields() {
    fields_.clear();
    const auto* const one = shown();
    if (!game_ || !one || !one->why.empty())
        return;
    const auto add = [&](std::string group, const named_value& value) {
        std::string why;
        if (from_program(*game_, value.file))
            why = copy_it_first(*game_, value.file);
        else if (!game_->texts->contains(value.file))
            why = tr("ships.no_file", {value.file});
        fields_.push_back({std::move(group), value, field_of(*game_, value), std::move(why)});
    };
    if (one->what == of::player) {
        for (const auto& value : player_ship_values(*game_))
            add(value.group, value.value);
        return;
    }
    // (In the groups the form shows them by.)
    const auto group_of = [](const std::string& name) -> std::string {
        static const std::vector<std::pair<std::string, std::vector<std::string_view>>> groups{
            {"hull", {"hull", "radius"}},
            {"flight", {"speed", "top_speed", "accel"}},
            {"turning", {"turn_rate", "hold_mass", "guidance", "turn_gain", "steer_after"}},
            {"weapon", {"damage", "parts"}},
            {"weight", {"mass", "missile_mass"}},
            {"looks", {"model"}},
            {"launch", {"launch_at", "eject_speed", "eject_frames", "eject_release_frames"}}};
        if (const auto dot = name.find('.'); dot != std::string::npos)
            return "weapon." + name.substr(0, dot);
        for (const auto& [group, names] : groups)
            if (std::ranges::find(names, name) != names.end())
                return group;
        return "hull";
    };
    std::vector<named_value> values;
    if (one->what == of::people) {
        values = fleet_ship_values(*game_, one->people, one->name);
    } else {
        for (std::size_t i = 0; i < craft_["craft"].size(); ++i)
            if (craft_["craft"][i]["craft"] == one->name)
                values = craft_values_of(*game_, i);
    }
    for (const auto& value : values)
        add(group_of(value.name), value);
    // (Those of a group stay together, whatever order the file's own is.)
    static const std::vector<std::string> order{"hull",   "flight", "turning", "weapon",
                                                "weight", "looks",  "launch"};
    std::ranges::stable_sort(fields_, {}, [](const form_field& field) {
        return std::ranges::find(order, field.group.substr(0, field.group.find('.'))) -
               order.begin();
    });
}

void ship_view::forget_layout() {
    layout_->forget();
}

// ---- changing it -------------------------------------------------------------------------------

bool ship_view::change(const std::string& command, const json& args) {
    const auto made = owner_.run(command, args);
    moved_.reset();
    if (!made) {
        layout_->cancel();
        if (const auto lacks = saves_lost_by(owner_.hint())) {
            question_ = question{command, args, *lacks};
            owner_.say(tr("ships.saves_title"));
        }
        return false;
    }
    told_ = *made;
    show_changes_ = true;
    // (A value put back to what it was changes nothing.)
    if ((*made)["changed"].empty()) {
        owner_.say(tr("systems.nothing_changed"));
        return false;
    }
    owner_.room_changed();
    read();
    return true;
}

void ship_view::changed_elsewhere() {
    ++opened_; // (what is being typed was meant for what was shown)
    let_go();
    owner_.room_changed();
    read();
    feel_->read(true);
    owner_.tell(tr("ships.changed_elsewhere"));
}

bool ship_view::set(const std::string& value, json now) {
    const auto* const one = shown();
    if (!one)
        return false;
    const json values{{value, std::move(now)}};
    switch (one->what) {
    case of::player:
        return change("ship.set", {{"values", values}});
    case of::craft:
        return change("craft.set", {{"craft", one->name}, {"values", values}});
    case of::people:
        break;
    }
    return change("fleet.set", {{"people", one->people}, {"kind", one->name}, {"values", values}});
}

void ship_view::answer(bool make_it) {
    if (!question_)
        return;
    auto asked = std::move(*question_);
    question_.reset();
    if (!make_it) {
        owner_.say(tr("ships.saves_kept"));
        return;
    }
    asked.args["breaks_saves"] = true;
    change(asked.command, asked.args);
}

void ship_view::saves_question() {
    const std::string title = tr("ships.saves_title") + "###ship_saves";
    if (question_ && !ImGui::IsPopupOpen(title.c_str()))
        ImGui::OpenPopup(title.c_str());
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(.5f, .5f));
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (!question_) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ImGui::PushTextWrapPos(px(460));
    ImGui::TextUnformatted(tr("ships.saves_words").c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextUnformatted(question_->lacks.c_str());
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    if (ImGui::Button(tr("ships.saves_no").c_str()) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        answer(false);
    same_line_if_fits(button_width(tr("ships.saves_yes").c_str()));
    if (ImGui::Button(tr("ships.saves_yes").c_str()))
        answer(true);
    if (!question_)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// ---- the panels --------------------------------------------------------------------------------

void ship_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(232, size.x) / size.x, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(380, size.x) / (size.x - panel_px(232, size.x)), nullptr,
        &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .26f, nullptr, &middle);
    resource_panel::dock(left, workspace::ship, "ships");
    for (const char* one :
         {"ship_model", "ship_compare", "fleets", "ship_phases", "fight_feel", "kept_sets"})
        ImGui::DockBuilderDockWindow(panel(one).c_str(), middle);
    for (const char* one : {"ship_changes", "try_fight"})
        ImGui::DockBuilderDockWindow(panel(one).c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("ship_inspector").c_str(), right);
}

void ship_view::frame() {
    // (The form first: a field being typed in is left by a click in another panel, and what was
    // typed is taken before that panel chooses another ship.)
    form_panel();
    list_panel();
    model_panel();
    compare_panel();
    phases_panel();
    fleet_panel();
    feel_->frame(game_ ? &*game_ : nullptr, trouble_);
    // (The last to be drawn the first time is in front.)
    changes_panel();
    try_panel();
    saves_question();
    const bool asked = show_next_.has_value();
    if (const auto which = std::exchange(show_next_, std::nullopt))
        ImGui::SetWindowFocus(panel(*which == tab::model     ? "ship_model"
                                    : *which == tab::compare ? "ship_compare"
                                    : *which == tab::feel    ? "fight_feel"
                                    : *which == tab::kept    ? "kept_sets"
                                    : *which == tab::phases  ? "ship_phases"
                                                             : "fleets")
                                  .c_str());
    // (The arrow keys go from ship to ship from the start.)
    if (std::exchange(first_, false) && !ImGui::GetIO().WantTextInput && !asked)
        ImGui::SetWindowFocus(panel("ships").c_str());
    if (show_changes_ && in_front(panel("ship_changes")))
        show_changes_ = false;
}

const char* ship_view::hint() const {
    return fleet_seen_ ? "ships.fleet_hint" : feel_->seen() ? "ships.feel_hint" : "ships.hint";
}

ImU32 ship_view::ink_of(const entry& one) const {
    if (one.what == of::player)
        return colour::ship;
    if (one.what == of::craft)
        return colour::craft;
    constexpr ImU32 inks[] = {colour::camera, colour::effect, colour::sound, colour::words,
                              colour::teal};
    std::size_t i = 0;
    while (i < peoples_.size() && peoples_[i]["people"] != one.people)
        ++i;
    return inks[i % std::size(inks)];
}

std::optional<ImVec2> ship_view::row_place(const std::string& ship, bool compared) const {
    const auto found = rows_.find({ship, compared});
    return found == rows_.end() ? std::nullopt : std::optional(found->second);
}

std::string ship_view::whose(const entry& one) const {
    if (one.what != of::people)
        return tr(one.what == of::player ? "ships.list.yours" : "ships.list.craft");
    for (const auto& people : peoples_)
        if (people["people"] == one.people)
            return people["called"].get<std::string>();
    return one.people;
}

void ship_view::list_panel() {
    ImGui::Begin(panel("ships").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    std::erase_if(rows_, [](const auto& one) { return !one.first.second; });
    if (!game_)
        coloured(colour::bad, trouble_);
    std::size_t next = at_;
    std::string under;
    for (std::size_t i = 0; i < all_.size(); ++i) {
        const auto& one = all_[i];
        const auto over = whose(one);
        if (over != under)
            heading(under = over);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        rows_[{one.key(), false}] = ImVec2(at.x + px(30), at.y + ImGui::GetTextLineHeight() / 2);
        ImGui::PushStyleColor(ImGuiCol_Text, one.why.empty() ? colour::text : colour::faint);
        const auto words = one.name.empty() ? tr("ships.not_here") : one.words;
        if (ImGui::Selectable(("      " + words + "##" + std::to_string(i)).c_str(), i == at_, 0,
                              row_size()))
            next = i;
        ImGui::PopStyleColor();
        // (Chosen by a key or from elsewhere, it is brought into sight.)
        if (i == at_ && listed_ != one.key()) {
            listed_ = one.key();
            if (!ImGui::IsItemVisible())
                ImGui::SetScrollHereY();
        }
        const ImVec2 mark(at.x + px(10), at.y + ImGui::GetTextLineHeight() / 2);
        if (one.why.empty())
            ImGui::GetWindowDrawList()->AddCircleFilled(mark, px(4), ink_of(one));
        else
            ImGui::GetWindowDrawList()->AddCircle(mark, px(4), colour::faint);
        if (!one.why.empty() && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", one.why.c_str());
    }
    if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && at_ > 0)
            next = at_ - 1;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && at_ + 1 < all_.size())
            next = at_ + 1;
    }
    choose(next);
    ImGui::End();
}

const json* ship_view::compared(const entry& one) const {
    if (!compared_.is_object())
        return nullptr;
    const char* const kind = one.what == of::player  ? "player"
                             : one.what == of::craft ? "craft"
                                                     : "people";
    for (const auto& row : compared_["ships"])
        if (row["of"] == kind && row["ship"] == one.name &&
            (one.what != of::people || row["people"] == one.people))
            return &row;
    return nullptr;
}

/// All ships side by side. A row clicked, or gone to with the arrow keys, is the ship shown.
void ship_view::compare_panel() {
    if (!ImGui::Begin(panel("ship_compare").c_str())) {
        ImGui::End();
        return;
    }
    std::erase_if(rows_, [](const auto& one) { return one.first.second; });
    wrapped(tr("ships.compare_words"));
    constexpr const char* columns[] = {"ship",  "whose",   "takes", "radius", "mass",
                                       "speed", "seconds", "turns", "weapons"};
    std::vector<std::size_t> in_table;
    if (ImGui::BeginTable("compared", static_cast<int>(std::size(columns)),
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                              ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY |
                              ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupScrollFreeze(1, 1);
        for (const char* const one : columns)
            ImGui::TableSetupColumn(tr("ships.column." + std::string(one)).c_str());
        ImGui::TableHeadersRow();
        std::size_t next = at_;
        for (std::size_t i = 0; i < all_.size(); ++i) {
            const auto* const row = compared(all_[i]);
            if (!row)
                continue;
            in_table.push_back(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            rows_[{all_[i].key(), true}] =
                ImVec2(at.x + px(20), at.y + ImGui::GetTextLineHeight() / 2);
            ImGui::PushStyleColor(ImGuiCol_Text, ink_of(all_[i]));
            if (ImGui::Selectable((all_[i].words + "##" + std::to_string(i)).c_str(), i == at_,
                                  ImGuiSelectableFlags_SpanAllColumns))
                next = i;
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(whose(all_[i]).c_str());
            for (const char* const name :
                 {"gone_after_damage", "radius_metres", "mass", "metres_a_second",
                  "seconds_to_top_speed", "degrees_a_second"}) {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(cell(*row, name).c_str());
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(weapon_words(*row).c_str());
        }
        ImGui::EndTable();
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) &&
            !ImGui::GetIO().WantTextInput) {
            const auto now = std::ranges::find(in_table, at_);
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && now != in_table.end() &&
                now != in_table.begin())
                next = *(now - 1);
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && !in_table.empty() &&
                (now == in_table.end() || now + 1 != in_table.end()))
                next = now == in_table.end() ? in_table.front() : *(now + 1);
        }
        choose(next);
    }
    ImGui::End();
}

// ---- the model ---------------------------------------------------------------------------------

const ship_view::meshes& ship_view::meshes_of(const std::string& set) const {
    const auto found = mesh_names_.find(set);
    return found != mesh_names_.end()
               ? found->second
               : mesh_names_.emplace(set, game_->content->mesh_names(set)).first->second;
}

std::string ship_view::model_id(const std::string& set, int number) const {
    if (!game_ || set.empty() || number < 0)
        return {};
    const auto& names = meshes_of(set);
    return static_cast<std::size_t>(number) < names.size()
               ? "model:" + set + ":" + names[static_cast<std::size_t>(number)].first
               : std::string();
}

std::string ship_view::model_of(const entry& one) const {
    if (!game_ || one.name.empty())
        return {};
    if (one.what == of::player)
        return model_id("ships", 1);
    if (one.what == of::people) {
        const auto people = fleets_.find(one.people);
        return people == fleets_.end()
                   ? std::string()
                   : model_id(fleet_model_set(*game_, one.people),
                              people->second["ships"][one.name]["model"].get<int>() -
                                  first_fleet_model);
    }
    for (const auto& craft : craft_["craft"])
        if (craft["craft"] == one.name)
            if (const json number = craft["values"]["model"].value("value", json());
                number.is_number_integer())
                return model_id("ships", number.get<int>());
    return {};
}

bool ship_view::has_model(const std::string& id) const {
    const auto* const one = shown();
    if (!one)
        return false;
    if (model_of(*one) == id)
        return true;
    const auto people = fleets_.find(one->people);
    if (one->what != of::people || one->name.empty() || people == fleets_.end())
        return false;
    for (const auto& [name, weapon] : people->second["ships"][one->name]["weapons"].items())
        if (model_id("ships", weapon["model"].get<int>()) == id)
            return true;
    return false;
}

/// The ship's own model, turned by dragging it or by the arrow keys, nearer and farther by the
/// wheel.
void ship_view::model_panel() {
    const bool seen =
        ImGui::Begin(panel("ship_model").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    const auto* const one = shown();
    if (!seen || !one) {
        ImGui::End();
        return;
    }
    const auto id = model_of(*one);
    const auto* const model = id.empty() ? nullptr : owner_.resources().find(id);
    if (!model) {
        dim(one->why.empty() ? tr("ships.no_model") : one->why);
        ImGui::End();
        return;
    }
    if (ImGui::Button(tr("ships.show_model").c_str()))
        owner_.resources().ask_for(id);
    usage_hint(tr("ships.model_hint").c_str());
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsWindowFocused() && !io.WantTextInput) {
        constexpr double step = 10;
        yaw_ += (ImGui::IsKeyPressed(ImGuiKey_RightArrow) ? step : 0) -
                (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ? step : 0);
        down_ += (ImGui::IsKeyPressed(ImGuiKey_UpArrow) ? step : 0) -
                 (ImGui::IsKeyPressed(ImGuiKey_DownArrow) ? step : 0);
    }
    yaw_ = std::fmod(yaw_, 360.0);
    down_ = std::clamp(down_, -89.0, 89.0);
    const std::string of =
        id + "/" + std::to_string(yaw_) + "/" + std::to_string(down_) + "/" + std::to_string(away_);
    if (picture_of_ != of) {
        picture_of_ = of;
        picture_trouble_.clear();
        // (What the game or the standard library throws is an error like another.)
        try {
            if (!viewer_)
                viewer_ = std::make_unique<resource_viewer>(on_.pack, owner_.gpu());
            const auto drawn = viewer_->picture(*model, {960, yaw_, down_, away_, -1});
            if (!drawn) {
                picture_trouble_ = drawn.error().message;
            } else if (drawn->format == content::pixel_format::rgba8 && drawn->width > 0) {
                if (!picture_ || picture_width_ != drawn->width ||
                    picture_height_ != drawn->height) {
                    SDL_DestroyTexture(picture_);
                    picture_width_ = drawn->width;
                    picture_height_ = drawn->height;
                    picture_ =
                        SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                          SDL_TEXTUREACCESS_STATIC, drawn->width, drawn->height);
                }
                if (picture_)
                    SDL_UpdateTexture(picture_, nullptr, drawn->pixels.data(), drawn->width * 4);
            }
        } catch (const std::exception& thrown) {
            picture_trouble_ = tr("assets.error.failed", {thrown.what()});
        }
    }
    if (!picture_trouble_.empty() || !picture_) {
        dim(picture_trouble_);
        ImGui::End();
        return;
    }
    const ImVec2 room = ImGui::GetContentRegionAvail(), at = ImGui::GetCursorScreenPos();
    const ImVec2 size(std::max(room.x, px(64)), std::max(room.y, px(64)));
    ImGui::InvisibleButton("turned", size);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), colour::back, px(4));
    const float by = std::min(size.x / static_cast<float>(picture_width_),
                              size.y / static_cast<float>(picture_height_));
    const ImVec2 extent(static_cast<float>(picture_width_) * by,
                        static_cast<float>(picture_height_) * by);
    const ImVec2 from(at.x + (size.x - extent.x) / 2, at.y + (size.y - extent.y) / 2);
    d->AddImage(reinterpret_cast<ImTextureID>(picture_), from,
                ImVec2(from.x + extent.x, from.y + extent.y));
    if (ImGui::IsItemActive()) {
        yaw_ += static_cast<double>(io.MouseDelta.x) * .5;
        down_ += static_cast<double>(io.MouseDelta.y) * .4;
    }
    if (ImGui::IsItemHovered() && io.MouseWheel != 0)
        away_ = std::clamp(away_ * std::pow(.85, static_cast<double>(io.MouseWheel)), .3, 4.0);
    ImGui::End();
}

// ---- below the middle --------------------------------------------------------------------------

/// What the last change did, in the command's own sentences.
void ship_view::changes_panel() {
    ImGui::Begin(panel("ship_changes").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (told_.is_object())
        tell_changes(told_);
    else
        dim(tr("systems.no_change_yet"));
    ImGui::End();
}

void ship_view::choose_fight(const std::string& people, int size) {
    try_encounter_ = false;
    try_people_ = people;
    try_size_ = size;
}

void ship_view::choose_fight(const std::string& encounter) {
    try_encounter_ = true;
    try_name_ = encounter;
}

std::string ship_view::why_not_tried() const {
    if (!game_)
        return tr("ships.try.no_game", {trouble_});
    if (on_.trials && on_.trials->playing())
        return tr("ships.try.playing");
    if (try_encounter_)
        return try_name_.empty() ? tr("ships.try.no_encounter") : std::string();
    return std::ranges::any_of(game_->data().species_list,
                               [](const auto& one) { return !one.fight.empty(); })
               ? std::string()
               : tr("ships.try.nobody");
}

void ship_view::try_it(const std::string& set) {
    if (const auto why = why_not_tried(); !why.empty()) {
        owner_.tell(why);
        return;
    }
    // (A move by the keys is part of what is tried.)
    if (!put_moved())
        return;
    json args;
    std::string name = try_name_;
    if (try_encounter_) {
        args["encounter"] = try_name_;
    } else {
        // (The people whose ships are shown, until another is chosen.)
        name = try_people_;
        const auto& all = game_->data().species_list;
        const auto fights = [&](const std::string& who) {
            return std::ranges::any_of(
                all, [&](const auto& one) { return one.name == who && !one.fight.empty(); });
        };
        if (!fights(name))
            name = fights(fleet_people_) ? fleet_people_
                                         : std::ranges::find_if(all, [](const auto& one) {
                                               return !one.fight.empty();
                                           })->name;
        args = {{"against", name}, {"size", try_size_}};
    }
    if (!set.empty())
        args["set"] = set;
    if (owner_.run("ship.try", args))
        owner_.say(tr("ships.try.started", {name}));
}

void ship_view::try_panel() {
    ImGui::Begin(panel("try_fight").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (!game_) {
        dim(trouble_);
        ImGui::End();
        return;
    }
    if (ImGui::RadioButton(tr("ships.try.practice").c_str(), !try_encounter_))
        try_encounter_ = false;
    same_line_if_fits(check_width(tr("ships.try.encounter").c_str()));
    if (ImGui::RadioButton(tr("ships.try.encounter").c_str(), try_encounter_))
        try_encounter_ = true;
    if (try_encounter_) {
        json name = try_name_;
        std::vector<std::pair<json, std::string>> names;
        for (const auto& one : encounters_)
            names.emplace_back(one, one);
        if (choice(tr("ships.try.which"), name, names))
            try_name_ = name.get<std::string>();
    } else {
        std::vector<std::pair<json, std::string>> names;
        for (const auto& one : game_->data().species_list)
            if (!one.fight.empty())
                names.emplace_back(one.name, people_words(*game_, one.number));
        const auto listed = [&](const std::string& who) {
            return std::ranges::any_of(names, [&](const auto& one) { return one.first == who; });
        };
        json name = listed(try_people_)     ? json(try_people_)
                    : listed(fleet_people_) ? json(fleet_people_)
                    : names.empty()         ? json()
                                            : names.front().first;
        if (choice(tr("ships.try.against"), name, names)) {
            try_people_ = name.get<std::string>();
            try_size_ = 1;
        }
        const auto people =
            name.is_string() ? fleets_.find(name.get<std::string>()) : fleets_.end();
        const std::size_t sizes = people == fleets_.end() ? 2 : people->second["fleets"].size();
        json size = std::min(try_size_, static_cast<int>(sizes));
        std::vector<std::pair<json, std::string>> all;
        for (int i = 1; i <= static_cast<int>(sizes); ++i)
            all.emplace_back(i, i == 1   ? tr("ships.fleet.small")
                                : i == 2 ? tr("ships.fleet.full")
                                         : tr("ships.fleet.number", {std::to_string(i)}));
        choice(tr("ships.try.size"), size, all);
        try_size_ = size.get<int>();
    }
    const auto why = why_not_tried();
    ImGui::BeginDisabled(!why.empty());
    ImGui::PushStyleColor(ImGuiCol_Button, colour::cream);
    ImGui::PushStyleColor(ImGuiCol_Text, colour::back);
    if (ImGui::Button(tr("ships.try.start").c_str()))
        try_it();
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    dim(why.empty() ? tr("ships.try.words") : why);
    ImGui::End();
}

} // namespace starspeed::studio
