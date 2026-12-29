#include "studio/window/fight_feel.h"

#include "studio/core/json_edit.h"
#include "studio/window/app.h"
#include "studio/window/form_parts.h"
#include "studio/window/ship_view.h"
#include "studio/window/value_field.h"

#include <algorithm>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <string_view>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// Puts the panel that is begun next beside the panels of the middle, where the person arranged
/// the workspace before there was such a panel.
void beside_the_others() {
    if (const auto* const other = ImGui::FindWindowByName(panel("ship_compare").c_str());
        other && other->DockId)
        ImGui::SetNextWindowDockID(other->DockId, ImGuiCond_FirstUseEver);
}

/// The widest a form is drawn: a field as wide as the window is no easier to use.
float form_width() {
    return std::min(ImGui::GetContentRegionAvail().x, px(620));
}

} // namespace

void fight_feel::read(bool anew) {
    if (anew)
        ++opened_;
    stale_ = sets_stale_ = compared_stale_ = true;
    forgets_ = false;
}

void fight_feel::frame(const held_game* game, const std::string& trouble) {
    seen_ = false;
    feel_panel(game, trouble);
    kept_panel(game, trouble);
}

std::optional<ImVec2> fight_feel::field_place(const std::string& value) const {
    const auto found = places_.find(value);
    return found == places_.end() ? std::nullopt : std::optional(found->second);
}

// ---- the numbers -------------------------------------------------------------------------------

void fight_feel::read_fields(const held_game& game) {
    fields_.clear();
    felt_ = feel_comes_to(game);
    care_ = fight_troubles(game);
    // (All of a file at once: one by one, each would read the file again.)
    std::map<std::pair<std::string, std::string>, data_field> there;
    for (const char* const file : {fight_numbers_file, fight_world_file})
        if (const auto text = game.texts->find(file); text != game.texts->end())
            for (auto& one : data_fields(file, json::parse(text->second, nullptr, false)))
                if (one.there)
                    there.emplace(std::pair(file, one.at), std::move(one));
    for (const auto& [group, value] : feel_values()) {
        form_field one{group, value, std::nullopt, number_as_flown(game, value), {}, {}};
        const auto given = there.find({value.file, value.at});
        one.field = given != there.end() ? std::optional(given->second) : field_of(game, value);
        if (!one.field)
            continue;
        if (from_program(game, value.file))
            one.why = copy_it_first(game, value.file);
        else if (!game.texts->contains(value.file))
            one.why = tr("ships.no_file", {value.file});
        else if (group == idle_group)
            one.why = tr("ships.idle_words");
        one.search = in_small_letters(words_of_value(value.name) + "\n" + value.name + "\n" +
                                      words_of_group(group) + "\n" + one.field->meaning);
        fields_.push_back(std::move(one));
    }
}

void fight_feel::feel_panel(const held_game* game, const std::string& trouble) {
    beside_the_others();
    places_.clear();
    if (!ImGui::Begin(panel("fight_feel").c_str(), nullptr)) {
        ImGui::End();
        return;
    }
    seen_ = true;
    if (!game || !flies_fights(*game)) {
        coloured(colour::amber, game ? std::string(tr(no_fights_words)) : trouble);
        ImGui::End();
        return;
    }
    if (std::exchange(stale_, false))
        read_fields(*game);
    ImGui::SetNextItemWidth(form_width());
    ImGui::InputTextWithHint("##find", tr("ships.feel.find").c_str(), &find_);
    ImGui::BeginChild("form", ImVec2(form_width(), 0));
    if (find_.empty()) {
        dim(tr("ships.feel.words"));
        for (const auto& one : felt_)
            wrapped(tr("ships.felt." + one.name, {whole_or_not(one.is.amount).dump()}));
        for (const auto& one : care_)
            coloured(colour::amber, with_a_capital(one.words));
    }
    const auto wanted = in_small_letters(find_);
    std::string group, why;
    bool open = false, any = false;
    for (const auto& one : fields_) {
        if (!wanted.empty() && one.search.find(wanted) == std::string::npos)
            continue;
        any = true;
        if (one.group != group) {
            group = one.group;
            why.clear();
            ImGui::Dummy(px(0, 4));
            // (What is looked for is shown at once; else a person opens what they came for.)
            if (wanted.empty())
                ImGui::SetNextItemOpen(group == "pace", ImGuiCond_Once);
            else
                ImGui::SetNextItemOpen(true, ImGuiCond_Always);
            ImGui::PushFont(owner_.font.bold, 0);
            open =
                ImGui::TreeNodeEx(((wanted.empty() ? "group/" : "found/") + group).c_str(),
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
        const std::string name = one.value.name; // (the field goes as the pack is read again)
        if (const auto now = value_field("feel" + std::to_string(opened_), one.value, *one.field,
                                         one.why, one.flies, places_)) {
            ships_.change("fight.set", {{"values", {{name, *now}}}});
            break;
        }
    }
    if (!any)
        dim(tr("ships.feel.none_found", {find_}));
    ImGui::EndChild();
    ImGui::End();
}

// ---- the sets kept -----------------------------------------------------------------------------

const kept_set* fight_feel::set_named(const std::string& name) const {
    const auto found = std::ranges::find_if(sets_, [&](const kept_set& one) {
        return in_small_letters(one.name) == in_small_letters(name);
    });
    return found == sets_.end() ? nullptr : &*found;
}

void fight_feel::read_sets(const held_game& game) {
    // (An agent may keep one meanwhile, so they are looked at again now and then.)
    const double now = ImGui::GetTime();
    if (!std::exchange(sets_stale_, false) && now >= looked_at_ && now < looked_at_ + 1)
        return;
    looked_at_ = now;
    unread_.clear();
    auto sets = kept_sets(on_.pack, &unread_);
    if (sets != sets_)
        compared_stale_ = true;
    sets_ = std::move(sets);
    differs_.clear();
    for (const auto& one : sets_)
        differs_.push_back(differs_in(game, one));
    if (!set_named(chosen_))
        chosen_.clear();
    if (!set_named(with_))
        with_.clear();
}

void fight_feel::read_comparison(const held_game& game) {
    if (!std::exchange(compared_stale_, false))
        return;
    compared_ = json();
    compare_trouble_.clear();
    if (chosen_.empty())
        return;
    auto told =
        sets_compared(on_, game, chosen_, with_.empty() ? std::nullopt : std::optional(with_));
    if (told)
        compared_ = std::move(*told);
    else
        compare_trouble_ = told.error().message;
}

bool fight_feel::keep(const std::string& name) {
    json args{{"name", name}};
    if (set_named(name))
        args["replace"] = true;
    if (!owner_.run("fight.keep", args))
        return false;
    owner_.say(tr("ships.kept.done", {name}));
    sets_stale_ = compared_stale_ = true;
    choose(name);
    return true;
}

bool fight_feel::use() {
    return !chosen_.empty() && ships_.change("fight.use", {{"name", chosen_}});
}

bool fight_feel::forget() {
    forgets_ = false;
    if (chosen_.empty() || !owner_.run("fight.forget", {{"name", chosen_}}))
        return false;
    owner_.say(tr("ships.kept.forgotten", {chosen_}));
    sets_stale_ = true;
    choose({});
    return true;
}

void fight_feel::choose(const std::string& set, const std::string& with) {
    chosen_ = set;
    with_ = with;
    forgets_ = false;
    compared_stale_ = true;
}

void fight_feel::keep_row() {
    heading(tr("ships.kept.keep_heading"));
    dim(tr("ships.kept.keep_words"));
    const bool there = set_named(new_name_) != nullptr;
    const auto& words = tr(there ? "ships.kept.replace" : "ships.kept.keep");
    ImGui::SetNextItemWidth(std::max(px(120), form_width() - button_width(words.c_str()) - px(12)));
    const bool typed = ImGui::InputTextWithHint("##name", tr("ships.kept.name").c_str(), &new_name_,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::BeginDisabled(new_name_.empty());
    const bool pressed = ImGui::Button((words + "###keep").c_str());
    ImGui::EndDisabled();
    // (Return keeps a new set. One that is there is replaced by its button only.)
    if ((pressed || (typed && !there)) && !new_name_.empty() && keep(new_name_))
        new_name_.clear();
}

void fight_feel::set_rows() {
    heading(tr("ships.kept.sets"));
    for (const auto& one : unread_)
        coloured(colour::amber, one);
    if (sets_.empty())
        dim(tr("ships.kept.none"));
    std::optional<std::string> next;
    for (std::size_t i = 0; i < sets_.size(); ++i) {
        const auto& name = sets_[i].name;
        const auto words = differs_[i] == 0 ? tr("ships.kept.same")
                           : differs_[i] == 1
                               ? tr("ships.kept.differs.one")
                               : tr("ships.kept.differs", {std::to_string(differs_[i])});
        if (ImGui::Selectable((name + "##" + std::to_string(i)).c_str(), name == chosen_, 0,
                              ImVec2(form_width(), 0)))
            next = name == chosen_ ? std::string() : name;
        const float right = ImGui::GetItemRectMin().x + form_width();
        const ImVec2 size = ImGui::CalcTextSize(words.c_str());
        const float from =
            std::max(right - size.x - px(8),
                     ImGui::GetItemRectMin().x + ImGui::CalcTextSize(name.c_str()).x + px(12));
        ImGui::GetWindowDrawList()->AddText(ImVec2(from, ImGui::GetItemRectMin().y + px(2)),
                                            colour::dim, words.c_str());
    }
    if (next)
        choose(*next);
}

void fight_feel::set_buttons() {
    ImGui::Dummy(px(0, 4));
    if (forgets_) {
        wrapped(tr("ships.kept.forget_words", {chosen_}));
        if (ImGui::Button(tr("ships.kept.forget_no").c_str()))
            forgets_ = false;
        same_line_if_fits(button_width(tr("ships.kept.forget_yes").c_str()));
        if (ImGui::Button(tr("ships.kept.forget_yes").c_str()))
            forget();
        return;
    }
    if (ImGui::Button(tr("ships.kept.use").c_str())) {
        use();
        return;
    }
    same_line_if_fits(button_width(tr("ships.kept.try").c_str()));
    const auto why = ships_.why_not_tried();
    ImGui::BeginDisabled(!why.empty());
    if (ImGui::Button(tr("ships.kept.try").c_str()))
        ships_.try_it(chosen_);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", (why.empty() ? tr("ships.kept.try_tip") : why).c_str());
    same_line_if_fits(button_width(tr("ships.kept.forget").c_str()));
    if (ImGui::Button(tr("ships.kept.forget").c_str()))
        forgets_ = true;
}

void fight_feel::comparison() {
    ImGui::BeginChild("with", ImVec2(form_width(), 0), ImGuiChildFlags_AutoResizeY);
    json with = with_;
    std::vector<std::pair<json, std::string>> all{{"", tr("ships.kept.the_pack")}};
    for (const auto& one : sets_)
        if (one.name != chosen_)
            all.emplace_back(one.name, one.name);
    if (choice(tr("ships.kept.compare_with"), with, all))
        choose(chosen_, with.get<std::string>());
    ImGui::EndChild();
    if (!compare_trouble_.empty())
        coloured(colour::amber, compare_trouble_);
    if (!compared_.is_object())
        return;
    const auto other = with_.empty() ? tr("ships.kept.the_pack") : with_;
    if (compared_["differ"].empty()) {
        dim(tr("ships.kept.no_difference"));
        return;
    }
    constexpr auto flags =
        ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("differ", 3, flags))
        return;
    ImGui::TableSetupColumn(tr("ships.kept.value").c_str(), 0, 1.3f);
    ImGui::TableSetupColumn(chosen_.c_str());
    ImGui::TableSetupColumn((other + "##other").c_str());
    ImGui::TableHeadersRow();
    const auto cell = [](const std::string& words, bool strong) {
        ImGui::TableNextColumn();
        strong ? wrapped(words) : dim(words);
    };
    // (First what a player notices, then the numbers it comes from.)
    for (const auto& row : compared_["comes_to"]) {
        if (row["a"] == row["b"])
            continue;
        ImGui::TableNextRow();
        cell(tr("ships.felt_name." + row["name"].get<std::string>()), true);
        for (const char* const which : {"a", "b"})
            cell(row[which].is_string() ? row[which].get<std::string>() : std::string("-"), true);
    }
    for (const auto& row : compared_["differ"]) {
        ImGui::TableNextRow();
        cell(words_of_group(row["group"].get<std::string>()) + ": " +
                 words_of_value(row["value"].get<std::string>()),
             false);
        for (const char* const which : {"a", "b"}) {
            const auto known = std::string(which) + "_comes_to";
            cell(one_line(row[which]) +
                     (row.contains(known) ? " (" + row[known].get<std::string>() + ")" : ""),
                 false);
        }
    }
    ImGui::EndTable();
}

void fight_feel::kept_panel(const held_game* game, const std::string& trouble) {
    beside_the_others();
    if (!ImGui::Begin(panel("kept_sets").c_str(), nullptr)) {
        ImGui::End();
        return;
    }
    seen_ = true;
    if (!game || !flies_fights(*game)) {
        coloured(colour::amber, game ? std::string(tr(no_fights_words)) : trouble);
        ImGui::End();
        return;
    }
    read_sets(*game);
    read_comparison(*game);
    keep_row();
    set_rows();
    if (set_named(chosen_)) {
        const auto was = chosen_;
        set_buttons();
        if (chosen_ == was)
            comparison();
    }
    ImGui::End();
}

} // namespace starspeed::studio
