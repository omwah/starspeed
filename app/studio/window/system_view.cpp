#include "studio/window/system_view.h"

#include "studio/core/json_edit.h"
#include "studio/core/system_mentions.h"
#include "studio/window/app.h"
#include "studio/window/body_panel.h"
#include "studio/window/fields.h"
#include "studio/window/layout_view.h"
#include "studio/window/resource_panel.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <iterator>
#include <string_view>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr int farthest = 32767; ///< of a system's place on the chart

/// Words over as many lines as they need in what is in sight. (By itself `ImGui::TextWrapped` keeps
/// to the widest a panel that scrolls both ways has been.)
void wrapped(const std::string& words) {
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() +
                           std::max(ImGui::GetContentRegionAvail().x, px(60)));
    ImGui::TextUnformatted(words.c_str());
    ImGui::PopTextWrapPos();
}

void coloured(ImU32 ink, const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, ink);
    wrapped(words);
    ImGui::PopStyleColor();
}

void dim(const std::string& words) {
    coloured(colour::dim, words);
}

/// A heading over a part of a panel, no wider than what is in sight: a panel that scrolls both
/// ways would keep the width it once had for `ImGui::SeparatorText`.
void heading(const std::string& words) {
    ImGui::Dummy(px(0, 6));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float end = at.x + ImGui::GetContentRegionAvail().x,
                y = at.y + ImGui::GetTextLineHeight() / 2,
                from = at.x + ImGui::CalcTextSize(words.c_str()).x + px(8);
    ImGui::TextUnformatted(words.c_str());
    if (from < end)
        ImGui::GetWindowDrawList()->AddLine(ImVec2(from, y), ImVec2(end, y), colour::line, px(2));
    ImGui::Dummy(px(0, 1));
}

/// The size of a row as wide as what is in sight, for the same reason.
ImVec2 row_size() {
    return {std::max(ImGui::GetContentRegionAvail().x, 1.0f), 0};
}

/// A label with room for a field after it, as the fields of fields.h have theirs.
void label(const std::string& words) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", words.c_str());
    const float wide = ImGui::CalcTextSize(words.c_str()).x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine(std::max(wide, std::min(px(150), ImGui::GetContentRegionAvail().x * .5f)));
    ImGui::SetNextItemWidth(-1);
}

/// A choice among `choices` (each a value and its words); true where `now` is another after it.
bool choice(const std::string& words, json& now,
            const std::vector<std::pair<json, std::string>>& choices) {
    label(words);
    const auto found =
        std::ranges::find_if(choices, [&](const auto& one) { return one.first == now; });
    bool changed = false;
    if (ImGui::BeginCombo(("##" + words).c_str(),
                          found == choices.end() ? "" : found->second.c_str())) {
        for (std::size_t i = 0; i < choices.size(); ++i)
            if (ImGui::Selectable((choices[i].second + "##" + std::to_string(i)).c_str(),
                                  choices[i].first == now) &&
                choices[i].first != now) {
                now = choices[i].first;
                changed = true;
            }
        ImGui::EndCombo();
    }
    return changed;
}

/// The words for an empty, home or colony system, as the commands name them.
const char* kind_of(const content::star_system& system) {
    return system.trailer[5] == 2 ? "home" : system.trailer[5] == 1 ? "colony" : "empty";
}

} // namespace

system_view::system_view(app& owner, studio_session& on, SDL_Renderer* renderer)
    : owner_(owner), on_(on),
      layout_(std::make_unique<layout_view>(on.pack, renderer, owner.gpu())),
      bodies_(std::make_unique<body_panel>(owner, *layout_, "layout",
                                           [this] { bodies_stale_ = true; })) {
    layout_->set_bodies(listed_bodies(*bodies_));
    layout_->fix_ships(true);
}

system_view::~system_view() = default;

// ---- which system ------------------------------------------------------------------------------

const system_place* system_view::place() const {
    return game_ && at_ < places_.size() ? &places_[at_] : nullptr;
}

const content::star_system* system_view::shown() const {
    const auto* const at = place();
    return at ? &at->in(*game_) : nullptr;
}

std::string system_view::system() const {
    const auto* const one = shown();
    return one ? one->key() : std::string();
}

std::string system_view::shown_name() const {
    const auto* const one = shown();
    return one ? one->name : std::string();
}

json system_view::naming(const system_place& of) const {
    json out{{"system", of.in(*game_).key()}};
    // (The cluster is said only where there is more than one, as a person would.)
    if (game_->clusters.size() > 1)
        out["cluster"] = of.cluster;
    return out;
}

void system_view::choose(std::size_t at) {
    if (at >= places_.size() || at == at_)
        return;
    // (Another cluster is another chart.)
    if (places_[at].cluster != places_[at_].cluster)
        fit_ = true;
    at_ = at;
    shown_anew();
}

void system_view::shown_anew() {
    files_ = json();
    mentions_ = json();
    numbers_checked_ = false;
    bodies_->choose({});
    bodies_stale_ = true;
    layout_->lock(true);
    layout_->fit();
}

void system_view::open(const std::string& name) {
    read();
    // (After an undo too: what is told there is no more so.)
    told_ = json();
    if (name.empty())
        return;
    const auto wanted = in_small_letters(name);
    for (const bool by_name : {false, true})
        for (std::size_t i = 0; i < places_.size(); ++i) {
            const auto& one = places_[i].in(*game_);
            if (in_small_letters(by_name ? one.name : one.key()) == wanted) {
                choose(i);
                return;
            }
        }
}

void system_view::read() {
    // (Whichever is shown is found again by its number, which never changes.)
    const auto was = place() ? std::optional(places_[at_]) : std::nullopt;
    ++reads_;
    trouble_.clear();
    places_.clear();
    game_.reset();
    moved_.reset();
    grip_ = grip::none;
    by_keys_ = false;
    edited_ = files_ = mentions_ = json();
    numbers_checked_ = false;
    bodies_stale_ = true;
    if (auto game = read_game(on_.pack)) {
        game_ = std::move(*game);
        places_ = systems_of(*game_);
    } else {
        trouble_ = game.error().message;
    }
    at_ = 0;
    const auto again = std::ranges::find_if(places_, [&](const system_place& one) {
        return was && one.cluster == was->cluster && one.index == was->index;
    });
    if (again != places_.end()) {
        at_ = static_cast<std::size_t>(again - places_.begin());
    } else {
        // (It is gone, as after an undo of adding it: another is shown.)
        fit_ = true;
        shown_anew();
    }
    // (A new system cannot look like one that is gone or taken out.)
    if (game_ && std::ranges::none_of(places_, [&](const system_place& one) {
            return !one.in(*game_).retired && one.in(*game_).key() == new_like_;
        }))
        new_like_.clear();
    if (game_ && (cell_.item < 0 || cell_.item >= static_cast<int>(game_->data().items->size())))
        cell_ = {};
}

void system_view::forget_layout() {
    layout_->forget();
}

// ---- changing it -------------------------------------------------------------------------------

std::optional<json> system_view::change(const std::string& command, const json& args) {
    auto made = owner_.run(command, args);
    if (!made) {
        // (The game is as it was read, but what was being dragged goes back.)
        moved_.reset();
        by_keys_ = false;
        return std::nullopt;
    }
    told_ = *made;
    show_changes_ = true;
    // (A value put back to what it was changes nothing.)
    if (!(*made)["changed"].empty()) {
        owner_.room_changed();
        read();
        layout_->forget();
    } else {
        moved_.reset();
        by_keys_ = false;
        owner_.say(tr("systems.nothing_changed"));
    }
    return made;
}

bool system_view::set(const json& who, const std::string& name, json value) {
    json args = who;
    args["values"] = {{name, std::move(value)}};
    return change("system.set", args).has_value();
}

// ---- the panels --------------------------------------------------------------------------------

void system_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(232, size.x) / size.x, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(380, size.x) / (size.x - panel_px(232, size.x)), nullptr,
        &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .24f, nullptr, &middle);
    resource_panel::dock(left, workspace::system, "systems");
    for (const char* one : {"chart", "goods", "system_bodies"})
        ImGui::DockBuilderDockWindow(panel(one).c_str(), middle);
    for (const char* one : {"system_changes", "system_mentions"})
        ImGui::DockBuilderDockWindow(panel(one).c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("system_inspector").c_str(), right);
}

void system_view::frame() {
    // (The form first: a field being typed in is left by a click in another panel, and what was
    // typed is taken before that panel chooses another system.)
    form_panel();
    list_panel();
    chart_panel();
    goods_panel();
    bodies_panel();
    // (The last to be drawn the first time is in front.)
    mentions_panel();
    changes_panel();
    // (A panel is brought to the front once it has been drawn: before, there is none to bring.)
    if (const auto which = std::exchange(show_next_, std::nullopt))
        ImGui::SetWindowFocus(panel(*which == tab::chart   ? "chart"
                                    : *which == tab::goods ? "goods"
                                                           : "system_bodies")
                                  .c_str());
    for (auto [wanted, name] : {std::pair{&show_mentions_, "system_mentions"},
                                std::pair{&show_changes_, "system_changes"}})
        if (*wanted)
            if (const auto* const window = ImGui::FindWindowByName(panel(name).c_str());
                window && window->DockNode && window->DockNode->TabBar) {
                // (To the front of its own place, with the keys left to the panel that has them.)
                window->DockNode->TabBar->NextSelectedTabId = window->TabId;
                *wanted = false;
            }
    if (const json go = std::exchange(go_to_, json()); go.is_string())
        owner_.resources().open(go.get<std::string>());
}

/// The colour of who holds a system: one for each people, in the order the game has them.
ImU32 system_view::holder_ink(int people) const {
    constexpr ImU32 inks[] = {colour::craft,  colour::effect, colour::sound,
                              colour::camera, colour::words,  colour::amber};
    if (people == 0)
        return colour::faint;
    const auto& all = game_->data().species_list;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].number == people)
            return inks[i % std::size(inks)];
    return colour::ship; // (the player's people)
}

std::string system_view::holder_words(int people) const {
    return people == 0   ? tr("systems.nobody")
           : people == 1 ? tr("systems.players")
                         : people_words(*game_, people);
}

void system_view::list_panel() {
    ImGui::Begin(panel("systems").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (!game_) {
        coloured(colour::bad, trouble_);
        ImGui::End();
        return;
    }
    if (places_.empty())
        dim(tr("systems.none"));
    std::size_t next = at_;
    int cluster = 0;
    for (std::size_t i = 0; i < places_.size(); ++i) {
        const auto& one = places_[i].in(*game_);
        if (game_->clusters.size() > 1 && places_[i].cluster != cluster) {
            cluster = places_[i].cluster;
            heading(tr("systems.cluster", {std::to_string(cluster)}));
        }
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::PushStyleColor(ImGuiCol_Text, one.retired ? colour::faint : colour::text);
        const std::string words =
            "      " + (one.retired ? tr("systems.taken_out", {one.name}) : one.name);
        if (ImGui::Selectable((words + "##" + std::to_string(i)).c_str(), i == at_, 0, row_size()))
            next = i;
        ImGui::PopStyleColor();
        const ImVec2 mark(at.x + px(10), at.y + ImGui::GetTextLineHeight() / 2);
        if (one.retired)
            ImGui::GetWindowDrawList()->AddCircle(mark, px(4), colour::faint);
        else
            ImGui::GetWindowDrawList()->AddCircleFilled(mark, px(4), holder_ink(one.species));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", holder_words(one.species).c_str());
    }
    if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && at_ > 0)
            next = at_ - 1;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && at_ + 1 < places_.size())
            next = at_ + 1;
    }
    choose(next);
    if (!game_->clusters.empty())
        new_system();
    ImGui::End();
}

/// What a new system is called and looks like; it is put where the chart is then clicked.
void system_view::new_system() {
    heading(tr("systems.new"));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##new", tr("systems.new_name").c_str(), &new_name_,
                                 ImGuiInputTextFlags_EnterReturnsTrue) &&
        !new_name_.empty())
        place_new(new_name_, new_like_);
    dim(tr("systems.like"));
    std::vector<std::pair<json, std::string>> looks{{"", tr("systems.like_none")}};
    for (const auto& one : places_)
        if (!one.in(*game_).retired)
            looks.emplace_back(one.in(*game_).key(), one.in(*game_).name);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##like", [&] {
            const auto found =
                std::ranges::find_if(looks, [&](const auto& l) { return l.first == new_like_; });
            return found == looks.end() ? looks[0].second.c_str() : found->second.c_str();
        }())) {
        for (const auto& [key, words] : looks)
            if (ImGui::Selectable((words + "##" + key.get<std::string>()).c_str(),
                                  key == new_like_))
                new_like_ = key.get<std::string>();
        ImGui::EndCombo();
    }
    ImGui::BeginDisabled(new_name_.empty() && !adding_);
    if (ImGui::Button(tr(adding_ ? "systems.stop_placing" : "systems.place").c_str(),
                      ImVec2(-1, 0))) {
        if (adding_)
            adding_ = false;
        else
            place_new(new_name_, new_like_);
    }
    ImGui::EndDisabled();
}

void system_view::place_new(const std::string& name, const std::string& like) {
    new_name_ = name;
    new_like_ = like;
    adding_ = true;
    add_at_.reset();
    show(tab::chart);
}

// ---- the form ----------------------------------------------------------------------------------

void system_view::form_panel() {
    ImGui::Begin(panel("system_inspector").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (owner_.resources().inspecting()) {
        owner_.resources().inspector();
        ImGui::End();
        return;
    }
    const auto* const system = shown();
    if (!system) {
        ImGui::End();
        return;
    }
    // (What a field changes is read again within it: each stops the form where it did.)
    const content::star_system one = *system;
    const json who = naming(*place());
    ImGui::PushID((std::to_string(place()->cluster) + "/" + one.key()).c_str());
    if (bodies_seen_) {
        ImGui::PushFont(owner_.font.bold, 17);
        ImGui::TextUnformatted(one.name.c_str());
        ImGui::PopFont();
        dim(tr("layout.system_words"));
        const json file =
            bodies_->list().is_object() ? bodies_->list().value("layout", json()) : json();
        if (file.is_object() && !file.value("editable", true))
            coloured(colour::amber,
                     tr("layout.system_by_hand", {file.value("file", std::string())}));
        if (bodies_->rows()) {
            ImGui::Separator();
            bodies_->inspector();
        } else {
            dim(bodies_trouble_.empty() ? tr("layout.no_bodies") : bodies_trouble_);
        }
        bodies_->problems();
        heading(tr("layout.stays_behind"));
        dim(tr("layout.stays_behind_words"));
        ImGui::PopID();
        ImGui::End();
        return;
    }

    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(one.name.c_str());
    ImGui::PopFont();
    if (!one.id.empty())
        dim(tr("systems.id", {one.id}));
    const int before = reads_;
    const auto same = [&] { return reads_ == before; };
    json name = one.name;
    if (held_value(tr("systems.name").c_str(), name, [](json& v) {
            std::string typed = v.get<std::string>();
            if (!ImGui::InputText("##v", &typed))
                return false;
            v = typed;
            return true;
        })) {
        json args = who;
        args["name"] = name;
        if (change("system.rename", args))
            owner_.resources().read();
    }
    if (one.retired) {
        coloured(colour::amber, tr("systems.is_taken_out"));
        if (same() && ImGui::Button(tr("systems.restore").c_str(), ImVec2(-1, 0)))
            change("system.restore", who);
    }
    if (same())
        place_fields(who, one);
    if (same())
        deposit_fields(who, one);
    if (same())
        words_field(who);
    if (same())
        elsewhere(one);
    if (same())
        removal(one);
    ImGui::PopID();
    ImGui::End();
}

/// Where it is, who holds it, and what a new game begins with.
void system_view::place_fields(const json& who, const content::star_system& system) {
    json at{system.x, system.y, system.z};
    if (held_value(tr("systems.position").c_str(), at, [](json& v) {
            int numbers[3] = {v[0].get<int>(), v[1].get<int>(), v[2].get<int>()};
            if (!ImGui::DragInt3("##v", numbers, 1, -farthest - 1, farthest, "%d",
                                 ImGuiSliderFlags_AlwaysClamp))
                return false;
            v = {numbers[0], numbers[1], numbers[2]};
            return true;
        })) {
        set(who, "position", at);
        return;
    }
    const auto& data = game_->data();
    std::vector<std::pair<json, std::string>> peoples{{0, holder_words(0)}, {1, holder_words(1)}};
    for (const auto& people : data.species_list)
        if (people.number > 1)
            peoples.emplace_back(people.number, holder_words(people.number));
    json holder = static_cast<int>(system.species);
    if (choice(tr("systems.holder"), holder, peoples)) {
        // (By name, as a person would type it.)
        const int number = holder.get<int>();
        set(who, "holder",
            number == 0   ? json("nobody")
            : number == 1 ? json("player")
                          : json(game_->species_name(number)));
        return;
    }
    json kind = kind_of(system);
    if (choice(tr("systems.kind"), kind,
               {{"home", tr("systems.kind.home")},
                {"colony", tr("systems.kind.colony")},
                {"empty", tr("systems.kind.empty")}})) {
        set(who, "kind", kind);
        return;
    }
    heading(tr("systems.begins"));
    for (const auto& [name, byte] :
         {std::pair{"surveyed", std::size_t{2}}, std::pair{"visited", std::size_t{1}},
          std::pair{"taken", std::size_t{3}}}) {
        bool on = system.trailer[byte] != 0;
        if (ImGui::Checkbox(tr("systems.begins." + std::string(name)).c_str(), &on)) {
            set(who, name, on);
            return;
        }
    }
    if (data.systems.fields.empty())
        return;
    heading(tr("systems.facts"));
    for (const auto& field : data.systems.fields) {
        const auto held = system.fields.find(field.name);
        json value = held == system.fields.end() ? 0 : held->second;
        if (held_value(field.name.c_str(), value, [&](json& v) {
                int number = v.get<int>();
                if (!ImGui::DragInt("##v", &number, .2f, field.least, field.most, "%d",
                                    ImGuiSliderFlags_AlwaysClamp))
                    return false;
                v = number;
                return true;
            })) {
            set(who, field.name, value);
            return;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("systems.fact_range",
                                       {std::to_string(field.least), std::to_string(field.most)})
                                        .c_str());
    }
}

/// What can be mined there: each deposit's kind and whether it is mined out already.
void system_view::deposit_fields(const json& who, const content::star_system& system) {
    const auto& layout = game_->data().systems;
    heading(tr("systems.deposits"));
    std::vector<std::pair<json, std::string>> kinds;
    for (std::size_t i = 0; i < layout.kinds.size(); ++i)
        kinds.emplace_back(layout.declared ? json(layout.kinds[i].name) : json(i),
                           layout.declared ? layout.kinds[i].name
                                           : tr("systems.deposit_kind", {std::to_string(i)}));
    // (As the command takes them, with the empty places left out.)
    json deposits = json::array();
    for (const auto one : system.deposits)
        if (one != 0xFF && static_cast<std::size_t>(one & 0x0F) < kinds.size())
            deposits.push_back({{"type", kinds[one & 0x0F].first}, {"mined", (one & 0x10) != 0}});
    bool changed = false;
    std::optional<std::size_t> gone;
    for (std::size_t i = 0; i < deposits.size(); ++i) {
        auto& one = deposits[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetNextItemWidth(px(110));
        const auto found = std::ranges::find_if(
            kinds, [&](const auto& kind) { return kind.first == one["type"]; });
        if (ImGui::BeginCombo("##type", found == kinds.end() ? "" : found->second.c_str())) {
            for (const auto& [kind, words] : kinds)
                if (ImGui::Selectable(words.c_str(), kind == one["type"]) && kind != one["type"]) {
                    one["type"] = kind;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        bool mined = one["mined"].get<bool>();
        same_line_if_fits(check_width(tr("systems.mined").c_str()));
        if (ImGui::Checkbox(tr("systems.mined").c_str(), &mined)) {
            one["mined"] = mined;
            changed = true;
        }
        same_line_if_fits(button_width(tr("systems.remove").c_str()));
        if (ImGui::Button(tr("systems.remove").c_str()))
            gone = i;
        ImGui::PopID();
    }
    if (deposits.empty())
        dim(tr("systems.no_deposits"));
    if (gone) {
        deposits.erase(*gone);
        changed = true;
    }
    ImGui::BeginDisabled(kinds.empty() || deposits.size() >= layout.places);
    if (ImGui::Button(tr("systems.add_deposit").c_str(), ImVec2(-1, 0))) {
        // (Of the kind of the last: a system often has several of one.)
        deposits.push_back({{"type", deposits.empty() ? kinds[0].first : deposits.back()["type"]},
                            {"mined", false}});
        changed = true;
    }
    ImGui::EndDisabled();
    if (!changed && deposits.size() >= layout.places)
        dim(tr("systems.deposits_full", {std::to_string(layout.places)}));
    if (changed) {
        json args = who;
        args["deposits"] = deposits;
        change("system.set_deposits", args);
    }
}

void system_view::words_field(const json& who) {
    heading(tr("systems.words"));
    const auto line = page_line(*game_, place()->index);
    const std::string id = "words/" + who.dump();
    std::string typed = edited_.is_object() && edited_.value("id", std::string()) == id
                            ? edited_.value("value", std::string())
                            : line;
    ImGui::InputTextMultiline("##words", &typed, ImVec2(-1, px(64)), ImGuiInputTextFlags_WordWrap);
    if (ImGui::IsItemActive())
        edited_ = json{{"id", id}, {"value", typed}};
    if (!ImGui::IsItemDeactivatedAfterEdit())
        return;
    edited_ = json();
    // (The page has one line, however it is typed.)
    std::ranges::replace(typed, '\n', ' ');
    if (typed == line)
        return;
    json args = who;
    args["text"] = typed;
    change("system.set_words", args);
}

/// What other files have of it, and the journeys from it.
void system_view::elsewhere(const content::star_system& system) {
    const auto key = in_small_letters(system.key());
    if (files_.is_null()) {
        files_ = {{"encounters", json::array()}, {"ports", json::array()}, {"picture", json()}};
        const auto here = [&](const json& at) {
            return at.is_string() && in_small_letters(at.get<std::string>()) == key;
        };
        constexpr std::string_view folder = "encounters/", ending = ".json";
        for (const auto& path : on_.pack.files()) {
            if (!path.starts_with(folder) || !path.ends_with(ending))
                continue;
            const auto text = on_.pack.read(path);
            const auto doc = text && *text ? parse_json(**text) : core::result<json>(json());
            const json at = doc && doc->is_object() ? doc->value("at", json()) : json();
            if (here(at) || (at.is_array() && std::ranges::any_of(at, here)))
                files_["encounters"].push_back(
                    path.substr(folder.size(), path.size() - folder.size() - ending.size()));
        }
        if (const auto text = on_.pack.read("rules/ports.json"); text && *text)
            if (const auto doc = json_at(**text, "ports"); doc && doc->is_object())
                for (const auto& [name, terms] : doc->items())
                    if (in_small_letters(name).starts_with(key + "."))
                        files_["ports"].push_back(name);
        const auto picture = page_picture_of(on_.pack, *game_, system.key());
        files_["picture_path"] = picture.path;
        if (picture.there && owner_.resources().find("picture:" + picture.path))
            files_["picture"] = "picture:" + picture.path;
    }
    const auto row = [](const std::string& words, ImU32 ink) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const bool pressed = ImGui::Selectable(("      " + words).c_str(), false, 0, row_size());
        const float y = at.y + ImGui::GetTextLineHeight() / 2;
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x + px(6), y - px(4)),
                                                  ImVec2(at.x + px(14), y + px(4)), ink, px(2));
        return pressed;
    };
    heading(tr("systems.encounters"));
    if (files_["encounters"].empty())
        dim(tr("systems.no_encounters"));
    for (const auto& one : files_["encounters"]) {
        const auto name = one.get<std::string>();
        if (row(name, resource_colour("encounter")))
            go_to_ = "encounter:" + name;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("systems.open_encounter").c_str());
    }
    heading(tr("systems.ports"));
    if (files_["ports"].empty())
        dim(tr("systems.no_ports"));
    for (const auto& one : files_["ports"])
        ImGui::TextUnformatted(one.get<std::string>().c_str());
    heading(tr("systems.picture"));
    if (files_["picture"].is_null())
        dim(tr("systems.no_picture", {files_["picture_path"].get<std::string>()}));
    else if (row(files_["picture"].get<std::string>().substr(8), resource_colour("picture")))
        owner_.resources().ask_for(files_["picture"].get<std::string>());

    if (system.retired)
        return;
    heading(tr("systems.journeys"));
    for (const auto& other : places_) {
        const auto& to = other.in(*game_);
        if (other.cluster != place()->cluster || other.index == place()->index || to.retired)
            continue;
        const int legs = journey_legs_between(*game_, other.cluster, system, to);
        dim(tr(legs == 1 ? "systems.journey_one" : "systems.journey",
               {to.name, std::to_string(legs), std::to_string(journey_length(system, to))}));
    }
}

void system_view::removal(const content::star_system& system) {
    if (system.retired)
        return;
    heading(tr("systems.take_out"));
    if (place()->index == 0) {
        dim(tr("systems.first", {system.name}));
        return;
    }
    if (ImGui::Button(tr("systems.look_for_mentions").c_str(), ImVec2(-1, 0)))
        ask_removal();
    dim(tr("systems.take_out_words"));
}

void system_view::ask_removal() {
    if (!place())
        return;
    numbers_checked_ = false;
    if (const auto found = owner_.run("system.mentions", naming(*place()))) {
        mentions_ = *found;
        show_mentions_ = true;
    }
}

// ---- below the middle --------------------------------------------------------------------------

/// What the last change did, in the command's own sentences.
void system_view::changes_panel() {
    ImGui::Begin(panel("system_changes").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (!told_.is_object()) {
        dim(tr("systems.no_change_yet"));
        ImGui::End();
        return;
    }
    for (const auto& one : told_.value("says", json::array()))
        wrapped(one.get<std::string>());
    const json still = told_.value("still_say", json::array());
    if (!still.empty())
        heading(tr("systems.still_say"));
    for (const auto& one : still)
        dim(tr("systems.mention", {one["file"].get<std::string>(), one["line"].dump(),
                                   one["text"].get<std::string>()}));
    if (const json tools = told_.value("run_again", json::array()); !tools.empty()) {
        heading(tr("systems.run_again"));
        for (const auto& one : tools)
            dim(one.get<std::string>());
    }
    const json changes = told_.value("changes", json::array());
    if (!changes.empty())
        heading(tr("systems.changed_values"));
    const auto words = [](const json& value) {
        return value.is_null()     ? tr("systems.no_value")
               : value.is_string() ? value.get<std::string>()
                                   : one_line(value);
    };
    for (const auto& one : changes)
        dim(tr("systems.changed", {one["file"].get<std::string>(), one["at"].get<std::string>(),
                                   words(one["was"]), words(one["now"])}));
    ImGui::End();
}

/// Where the pack mentions the system, and what takes it out of new games.
void system_view::mentions_panel() {
    ImGui::Begin(panel("system_mentions").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    const auto* const system = shown();
    if (!system || !mentions_.is_object()) {
        dim(tr("systems.mentions_not_asked"));
        ImGui::End();
        return;
    }
    const json who = naming(*place());
    const std::string name = system->name;
    const auto lines = [&](const char* list, const char* words, ImU32 ink) {
        const json& all = mentions_[list];
        if (all.empty())
            return;
        heading(tr(words, {std::to_string(all.size())}));
        ImGui::PushStyleColor(ImGuiCol_Text, ink);
        for (const auto& one : all)
            wrapped(tr("systems.mention", {one["file"].get<std::string>(), one["line"].dump(),
                                           one["text"].get<std::string>()}));
        ImGui::PopStyleColor();
    };
    const bool numbers = mentions_["needs_numbers_checked"].get<bool>();
    const bool free = mentions_["can_be_removed"].get<bool>();
    if (!system->retired && place()->index != 0) {
        if (free)
            coloured(colour::sound, tr("systems.nothing_mentions", {name}));
        else if (!numbers)
            coloured(colour::amber, tr("systems.still_mentioned", {name}));
        else {
            coloured(colour::amber, tr("systems.only_numbers"));
            ImGui::Checkbox(tr("systems.numbers_checked", {name}).c_str(), &numbers_checked_);
        }
        ImGui::BeginDisabled(!free && !(numbers && numbers_checked_));
        const bool take = ImGui::Button(tr("systems.take_it_out", {name}).c_str());
        ImGui::EndDisabled();
        if (take) {
            json args = who;
            if (numbers)
                args["numbers_checked"] = true;
            change("system.remove", args);
            ImGui::End();
            return;
        }
    }
    lines("found_by", "systems.found_by", colour::text);
    lines("said_in_words", "systems.said_in_words", colour::text);
    lines("numbers", "systems.numbers", colour::text);
    lines("written_by_tools", "systems.written_by_tools", colour::dim);
    lines("its_own", "systems.its_own", colour::dim);
    ImGui::Separator();
    for (const int other : clusters_with_another(*game_, *place()))
        dim(tr("systems.another_cluster", {std::to_string(other), system->key()}));
    dim(not_looked_for());
    ImGui::End();
}

// ---- the sun and worlds ------------------------------------------------------------------------

void system_view::bodies_panel() {
    // (Not asked for while another panel is over it: the first time takes a while.)
    bodies_seen_ =
        ImGui::Begin(panel("system_bodies").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse) &&
        shown() != nullptr;
    if (!bodies_seen_) {
        ImGui::End();
        return;
    }
    const std::string key = system();
    if (std::exchange(bodies_stale_, false)) {
        const std::string said = owner_.hint();
        bodies_trouble_.clear();
        bodies_->about({{"system", key}});
        if (!bodies_->read()) {
            // (The checker they are asked of goes by the files as they are saved.)
            bodies_trouble_ = on_.pack.unsaved() ? tr("systems.bodies_save_first") : owner_.hint();
            owner_.say(said);
        }
        if (own_size_ == 0) {
            own_size_ = 300;
            if (const auto options = owner_.run("encounter.options", json::object(), false))
                own_size_ = static_cast<int>(options->value("player_size", 300LL));
        }
    }
    if (!bodies_trouble_.empty()) {
        dim(bodies_trouble_);
        ImGui::End();
        return;
    }
    // (Only the player's ship, where ships arrive, to judge the sun and worlds by.)
    layout_item own;
    own.label = tr("layout.arrival");
    own.ink = colour::ship;
    own.size = own_size_;
    int none = -1;
    const layout_edit edit = layout_->frame({own}, key, bodies_->editable(), none);
    ImGui::End();
    if (!edit.pressed.empty())
        bodies_->choose(edit.pressed);
    if (edit.kind != layout_edit::what::body)
        return;
    std::string why;
    if (bodies_->move(edit.body, edit.to, why))
        bodies_stale_ = true;
    else
        owner_.tell(why);
}

} // namespace starspeed::studio
