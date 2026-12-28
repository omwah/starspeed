// The Ships workspace's panel Behaviours: a behaviour put together from phases, with no script.
// Each phase is a card with what the ship does, its values and what ends it, and the row at the
// top shows how one leads to another. Every change is one of the `behaviour.` commands
// (built_commands.cpp), and what is odd about the behaviour is told in the library's own words.

#include "studio/core/behaviours.h"
#include "studio/core/built_behaviours.h"
#include "studio/core/value_units.h"
#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"
#include "studio/window/ship_view.h"
#include "studio/window/value_field.h"

#include <algorithm>
#include <cmath>
#include <imgui_stdlib.h>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
namespace combat = games::combat;

namespace {

constexpr const char* ships_file = "rules/fleet_ships.json";

ImU32 ink_of_kind(const std::string& does) {
    constexpr ImU32 inks[] = {colour::ship,  colour::camera, colour::bad,  colour::craft,
                              colour::sound, colour::teal,   colour::faint};
    const auto kinds = combat::phase_kinds();
    for (std::size_t i = 0; i < kinds.size(); ++i)
        if (kinds[i].name == does)
            return inks[i % std::size(inks)];
    return colour::dim;
}

/// Places of the phases an end leads to: by name, or the next in the list.
std::size_t leads_to(const json& phases, std::size_t from, const json& end) {
    if (end.contains("go"))
        for (std::size_t i = 0; i < phases.size(); ++i)
            if (phases[i]["name"] == end["go"])
                return i;
    return (from + 1) % phases.size();
}

ImVec2 middle_of_item() {
    return {(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
            (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2};
}

/// A choice in a line of a sentence.
bool small_choice(const char* id, float width, std::string& now,
                  const std::vector<std::pair<std::string, std::string>>& choices) {
    ImGui::SetNextItemWidth(width);
    const auto found = std::ranges::find(choices, now, &std::pair<std::string, std::string>::first);
    bool changed = false;
    if (ImGui::BeginCombo(id, found == choices.end() ? "" : found->second.c_str())) {
        for (const auto& [value, words] : choices)
            if (ImGui::Selectable((words + "##" + value).c_str(), value == now) && value != now) {
                now = value;
                changed = true;
            }
        ImGui::EndCombo();
    }
    return changed;
}

/// A number in a line of a sentence, kept until it is left. True when it is then another.
bool small_number(const char* id, float width, int& now, int least, int most) {
    static int editing = 0;
    static ImGuiID held = 0;
    ImGui::SetNextItemWidth(width);
    const ImGuiID own = ImGui::GetID(id);
    int number = held == own ? editing : now;
    const float pull = std::max(.2f, static_cast<float>(std::abs(number)) / 200);
    if (ImGui::DragInt(id, &number, pull, least, most, "%d", ImGuiSliderFlags_AlwaysClamp) ||
        ImGui::IsItemActivated()) {
        editing = number;
        held = own;
    }
    if (!ImGui::IsItemDeactivated() || held != own)
        return false;
    held = 0;
    if (!ImGui::IsItemDeactivatedAfterEdit() || editing == now)
        return false;
    now = editing;
    return true;
}

} // namespace

void ship_view::read_built() {
    built_all_ = json::object();
    if (!game_)
        return;
    if (const auto text = game_->texts->find(ships_file); text != game_->texts->end())
        if (const auto held = json_at(text->second, "behaviours"); held && held->is_object())
            built_all_ = *held;
    if (!built_all_.contains(built_))
        built_ = built_all_.empty() ? std::string() : built_all_.begin().key();
}

std::string ship_view::built_of_ship() const {
    const auto* const one = shown();
    const auto found = one && one->what == of::people ? fleets_.find(one->people) : fleets_.end();
    if (found == fleets_.end())
        return {};
    const auto& own = found->second["ships"][one->name]["behaviour"];
    const auto name = own.is_object() ? own["name"].get<std::string>() : std::string();
    return name.starts_with(combat::built_prefix) ? built_name(name) : std::string();
}

bool ship_view::may_be_given_one() const {
    const auto* const one = shown();
    if (!game_ || !one || one->what != of::people || one->name.empty())
        return false;
    const auto people = game_->data().fleet_ships.peoples.find(one->people);
    return people != game_->data().fleet_ships.peoples.end() &&
           people->second.ships.at(one->name).behaviour.has_value();
}

void ship_view::show_built(const std::string& name) {
    if (built_all_.contains(built_name(name)))
        built_ = built_name(name);
}

bool ship_view::build_one(bool for_ship, const std::string& copy) {
    const auto before = built_all_;
    json args{{"title", tr("phases.new_title")}};
    if (!copy.empty()) {
        args["copy"] = copy;
        args["title"] = tr("phases.copy_title", {before[copy]["title"].get<std::string>()});
    }
    if (for_ship && may_be_given_one()) {
        args["people"] = shown()->people;
        args["kind"] = shown()->name;
        if (copy.empty())
            args["title"] = tr("phases.title_for", {shown()->words});
    }
    if (!change("behaviour.new", args))
        return false;
    for (const auto& [name, one] : built_all_.items())
        if (!before.contains(name))
            built_ = name;
    return true;
}

bool ship_view::change_built(const std::string& command, json args) {
    // (Lists are written whole: what something else put in them since they were read stays.)
    const auto text = text_of(on_.pack, ships_file);
    const auto held =
        text ? json_at(*text, "behaviours/" + place_part(built_)) : std::unexpected(text.error());
    if (!held || *held != built_all_[built_]) {
        changed_elsewhere();
        return false;
    }
    args["behaviour"] = std::string(combat::built_prefix) + built_;
    return change(command, args);
}

void ship_view::phases_panel() {
    // (A window arranged before there was this panel has no place for it: it goes with the model.)
    if (const auto* const beside = ImGui::FindWindowByName(panel("ship_model").c_str());
        beside && beside->DockId != 0)
        ImGui::SetNextWindowDockID(beside->DockId, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(panel("ship_phases").c_str())) {
        ImGui::End();
        return;
    }
    std::erase_if(field_places_, [](const auto& one) { return one.first.starts_with("phase."); });
    if (!game_) {
        dim(trouble_);
        ImGui::End();
        return;
    }
    // (The behaviour of the ship shown comes with it.)
    const auto of_ship = built_of_ship();
    if (const auto now = ship() + "/" + of_ship; now != built_seen_) {
        built_seen_ = now;
        if (!of_ship.empty())
            built_ = of_ship;
    }
    ImGui::PushID((std::to_string(opened_) + "/" + built_).c_str());
    const auto wanted = built_bar(of_ship);
    const auto asked = wanted || built_.empty() ? wanted : built_form();
    ImGui::PopID();
    ImGui::End();
    // (Made once everything is drawn: a change reads the ships anew.)
    if (asked)
        (*asked)();
}

/// Which behaviour is shown, and what can be done with the whole of it.
ship_view::asked_for ship_view::built_bar(const std::string& of_ship) {
    asked_for asked;
    const bool can = may_be_given_one();
    const bool any = std::ranges::any_of(game_->data().fleet_ships.peoples, [](const auto& one) {
        return flown_by_behaviours(one.second);
    });
    if (!any) {
        dim(tr("phases.scripts_fly"));
        return asked;
    }
    if (built_all_.empty())
        wrapped(tr("phases.none"));
    else {
        std::vector<std::pair<json, std::string>> all;
        for (const auto& [name, one] : built_all_.items())
            all.emplace_back(name, one["title"].get<std::string>());
        json now = built_;
        if (choice(tr("phases.which"), now, all))
            built_ = now.get<std::string>();
    }
    bool first = true;
    const auto button = [&](const std::string& words, const char* place) {
        if (!std::exchange(first, false))
            same_line_if_fits(button_width(words.c_str()));
        const bool pressed = ImGui::Button(words.c_str());
        field_places_[place] = middle_of_item();
        return pressed;
    };
    if (can && of_ship.empty() && button(tr("phases.new_for", {shown()->words}), "phase.new_for"))
        asked = [this] { build_one(true); };
    if (button(tr("phases.new"), "phase.new"))
        asked = [this] { build_one(false); };
    if (built_.empty())
        return asked;
    if (button(tr("phases.copy"), "phase.copy"))
        asked = [this] { build_one(false, built_); };
    std::vector<std::string> has;
    for (const auto& [people, its] : game_->data().fleet_ships.peoples)
        for (const auto& [kind, ship] : its.ships)
            if (ship.behaviour && built_name(ship.behaviour->name) == built_ &&
                ship.behaviour->name.starts_with(combat::built_prefix))
                has.push_back(plain_words(kind));
    ImGui::BeginDisabled(!has.empty());
    if (button(tr("phases.remove"), "phase.remove"))
        asked = [this] { change_built("behaviour.remove", json::object()); };
    ImGui::EndDisabled();
    if (!has.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", tr("phases.remove_why", {listed(has)}).c_str());
    if (can && of_ship != built_) {
        const auto whole = std::string(combat::built_prefix) + built_;
        const auto why = why_not(whole);
        ImGui::BeginDisabled(!why.empty());
        if (button(tr("phases.give", {shown()->words}), "phase.give"))
            asked = [this, whole] { behave(whole, 1); };
        ImGui::EndDisabled();
        if (!why.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", why.c_str());
    }
    dim(has.empty() ? tr("phases.nobody") : tr("phases.has_it", {listed(has)}));
    return asked;
}

ship_view::asked_for ship_view::built_form() {
    asked_for asked;
    const auto& one = built_all_[built_];
    for (const char* const key : {"title", "about"}) {
        json words = one.value(key, std::string());
        if (held_value(tr(std::string("phases.") + key).c_str(), words, [&](json& v) {
                std::string typed = v.get<std::string>();
                if (!ImGui::InputText("##v", &typed))
                    return false;
                v = typed;
                return true;
            }))
            asked = [this, key, words] { change_built("behaviour.set", {{key, words}}); };
        field_places_[std::string("phase.") + key] = middle_of_item();
    }
    // What is odd about it: of the ship shown where that has it, else by itself.
    json odd = json::array();
    if (const auto* const ship = shown(); ship && built_of_ship() == built_)
        odd = fleets_.at(ship->people)["ships"][ship->name]["behaviour"].value("notes",
                                                                               json::array());
    else if (!behaviours_.is_null())
        if (const auto* const def =
                behaviour_of(behaviours_["behaviours"], std::string(combat::built_prefix) + built_))
            odd = def->value("odd", json::array());
    for (const auto& note : odd)
        coloured(colour::amber, note.get<std::string>());

    phase_row(one["phases"], one.value("always", json::array()));
    for (std::size_t i = 0; i < one["phases"].size(); ++i)
        if (auto from_card = phase_card(one["phases"], i))
            asked = std::move(from_card);

    ImGui::BeginDisabled(one["phases"].size() >= combat::most_phases);
    ImGui::SetNextItemWidth(px(260));
    if (ImGui::BeginCombo("##add", tr("phases.add").c_str())) {
        for (const auto& kind : combat::phase_kinds()) {
            const std::string does(kind.name);
            if (ImGui::Selectable((std::string(kind.title) + "##" + does).c_str()))
                asked = [this, does] {
                    if (change_built("behaviour.add_phase", {{"do", does}}))
                        open_phase_ = built_all_[built_]["phases"].back()["name"];
                };
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", std::string(kind.about).c_str());
        }
        ImGui::EndCombo();
    }
    field_places_["phase.add"] = middle_of_item();
    ImGui::EndDisabled();

    heading(tr("phases.always"));
    dim(tr("phases.always_words"));
    if (auto from_ends = ends_rows(one.value("always", json::array()), one["phases"], {}))
        asked = std::move(from_ends);

    heading(tr("phases.in_words"));
    if (const auto found = game_->data().fleet_ships.behaviours.find(built_);
        found != game_->data().fleet_ships.behaviours.end())
        for (const auto& sentence : built_in_words(found->second))
            dim(sentence);
    return asked;
}

/// The phases beside each other, with a line from each to those its ends lead to. A click opens the
/// card of one.
void ship_view::phase_row(const json& phases, const json& always) {
    const auto count = static_cast<float>(phases.size());
    const float room = std::max(ImGui::GetContentRegionAvail().x, px(120)),
                gap = std::min(px(34), room / count / 3), high = ImGui::GetFrameHeight();
    float wide = px(60);
    for (const auto& one : phases)
        wide = std::max(wide,
                        ImGui::CalcTextSize(plain_words(one["name"].get<std::string>()).c_str()).x +
                            px(34));
    wide = std::min(wide, (room - gap * (count - 1)) / count);
    ImGui::Dummy(px(0, 4));
    ImVec2 from = ImGui::GetCursorScreenPos();
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const auto left = [&](std::size_t i) { return from.x + static_cast<float>(i) * (wide + gap); };
    // (A line that goes further than to the next goes under the row, the further the lower.)
    float lowest = 0;
    const auto arrow = [&](ImVec2 at, ImVec2 way, ImU32 ink) {
        const ImVec2 across(-way.y, way.x);
        d->AddTriangleFilled(at,
                             ImVec2(at.x - way.x * px(7) + across.x * px(4),
                                    at.y - way.y * px(7) + across.y * px(4)),
                             ImVec2(at.x - way.x * px(7) - across.x * px(4),
                                    at.y - way.y * px(7) - across.y * px(4)),
                             ink);
    };
    // (What is looked at in every phase leads in from above.)
    if (!always.empty()) {
        const auto words = tr("phases.from_any");
        const float above = ImGui::GetTextLineHeight() + px(4);
        for (std::size_t i = 0; i < phases.size(); ++i) {
            if (std::ranges::none_of(
                    always, [&](const json& end) { return end["go"] == phases[i]["name"]; }))
                continue;
            const float x = left(i) + px(12);
            d->AddLine(ImVec2(x, from.y), ImVec2(x, from.y + above), colour::dim, px(2));
            arrow(ImVec2(x, from.y + above), ImVec2(0, 1), colour::dim);
            d->AddText(ImVec2(x + px(8), from.y), colour::dim, words.c_str());
        }
        from.y += above;
    }
    for (std::size_t i = 0; i < phases.size(); ++i) {
        std::vector<std::size_t> to;
        for (const auto& end : phases[i].value("ends", json::array()))
            to.push_back(leads_to(phases, i, end));
        if (phases[i]["do"] == "keep_formation")
            to.push_back((i + 1) % phases.size());
        std::ranges::sort(to);
        to.erase(std::ranges::unique(to).begin(), to.end());
        const ImU32 ink = ink_of_kind(phases[i]["do"].get<std::string>());
        for (const auto next : to) {
            if (next == i + 1) {
                const ImVec2 end(left(next), from.y + high / 2);
                d->AddLine(ImVec2(left(i) + wide, end.y), end, ink, px(2));
                arrow(end, ImVec2(1, 0), ink);
                continue;
            }
            const float apart = std::abs(static_cast<float>(next) - static_cast<float>(i)),
                        low = px(9) + px(6) * std::min(apart, 6.0f) + px(2) * (i % 2 ? 1.f : 0.f);
            lowest = std::max(lowest, low);
            const float x = left(i) + wide * .65f, to_x = left(next) + wide * .35f,
                        y = from.y + high;
            const ImVec2 line[] = {{x, y}, {x, y + low}, {to_x, y + low}, {to_x, y + px(1)}};
            d->AddPolyline(line, 4, ink, 0, px(2));
            arrow(line[3], ImVec2(0, -1), ink);
        }
    }
    for (std::size_t i = 0; i < phases.size(); ++i) {
        const auto name = phases[i]["name"].get<std::string>();
        const ImU32 ink = ink_of_kind(phases[i]["do"].get<std::string>());
        ImGui::SetCursorScreenPos(ImVec2(left(i), from.y));
        if (ImGui::InvisibleButton(("row/" + name).c_str(), ImVec2(wide, high)))
            open_phase_ = name;
        field_places_["phase.row." + name] = middle_of_item();
        const ImVec2 at(left(i), from.y), end(left(i) + wide, from.y + high);
        d->AddRectFilled(at, end, ImGui::IsItemHovered() ? colour::control : colour::raised, px(5));
        d->AddRect(at, end, ink, px(5), 0, px(i == 0 ? 2.5f : 1.5f));
        d->PushClipRect(at, ImVec2(end.x - px(4), end.y), true);
        d->AddText(ImVec2(at.x + px(8), at.y + (high - ImGui::GetTextLineHeight()) / 2),
                   colour::text, (std::to_string(i + 1) + "  " + plain_words(name)).c_str());
        d->PopClipRect();
    }
    ImGui::SetCursorScreenPos(ImVec2(from.x, from.y + high + lowest));
    ImGui::Dummy(px(0, 6));
}

ship_view::asked_for ship_view::phase_card(const json& phases, std::size_t index) {
    asked_for asked;
    const auto& phase = phases[index];
    const auto name = phase["name"].get<std::string>(), does = phase["do"].get<std::string>();
    const auto* const kind = combat::phase_kind_named(does);
    if (!kind)
        return asked;
    ImGui::PushID(name.c_str());
    if (open_phase_ == name) {
        ImGui::SetNextItemOpen(true);
        ImGui::SetScrollHereY(0);
        open_phase_.clear();
    }
    ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    ImGui::PushFont(owner_.font.bold, 0);
    ImGui::PushStyleColor(ImGuiCol_Text, ink_of_kind(does));
    const bool open = ImGui::TreeNodeEx(
        "card",
        ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth |
            ImGuiTreeNodeFlags_Framed,
        "%s", (std::to_string(index + 1) + "  " + with_a_capital(plain_words(name))).c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
    if (!open) {
        ImGui::PopID();
        return asked;
    }
    const auto set = [&](json args) {
        args["phase"] = name;
        asked = [this, args] { change_built("behaviour.set_phase", args); };
    };
    const bool beside = ImGui::GetContentRegionAvail().x > px(640);
    if (beside && ImGui::BeginTable("halves", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
    }
    // What the ship does in it.
    json now = does;
    std::vector<std::pair<json, std::string>> kinds;
    for (const auto& one : combat::phase_kinds())
        kinds.emplace_back(std::string(one.name), std::string(one.title));
    if (choice(tr("phases.does"), now, kinds))
        set({{"do", now}});
    field_places_["phase." + name + ".do"] = middle_of_item();
    dim(std::string(kind->about));
    // (Distances and the like as the people of the ship shown fly them.)
    const auto* const ship = shown();
    const auto& peoples = game_->data().fleet_ships.peoples;
    const auto people =
        ship && peoples.contains(ship->people) ? peoples.find(ship->people) : peoples.begin();
    const bool fires = [&] {
        const json values = phase.value("values", json::object());
        return values.value("fires", true);
    }();
    for (const auto& value : kind->values) {
        const std::string called(value.name);
        // (How it aims is nothing to a phase that does not fire.)
        if (called == "fire_within" && !fires)
            continue;
        data_field field;
        field.title = std::string(value.title);
        field.meaning = std::string(value.about);
        field.unit = value.unit == "distance" ? "units" : std::string(value.unit);
        std::visit([&](const auto& v) { field.usual = v; }, combat::usual_setting(value));
        const json given = phase.value("values", json::object());
        field.there = given.contains(called);
        field.value = field.there ? given[called] : field.usual;
        if (value.kind == combat::phase_value::type::number) {
            field.kind = "whole number";
            field.least = value.least;
            field.most = value.most;
        } else if (value.kind == combat::phase_value::type::flag) {
            field.kind = "true or false";
        } else {
            field.kind = "text";
            for (const auto side : combat::phase_sides)
                field.one_of.emplace_back(std::string(side));
        }
        const auto flies =
            people == peoples.end()
                ? std::nullopt
                : behaviour_value_flown(*game_, people->second, {{"unit", std::string(value.unit)}},
                                        field.value);
        const named_value own{"phase." + name + "." + called, ships_file,
                              "behaviours/" + built_ + "/phases/" + name + "/values/" + called};
        if (const auto is = value_field(std::to_string(opened_), own, field, {},
                                        flies != field.value ? flies : std::nullopt, field_places_))
            set({{"values", {{called, *is}}}});
    }
    if (beside)
        ImGui::TableNextColumn();
    // What ends it.
    if (does == "run") {
        dim(tr("phases.run_has_no_end"));
    } else {
        ImGui::TextUnformatted(tr("phases.ends").c_str());
        if (auto from_ends = ends_rows(phase.value("ends", json::array()), phases, index))
            asked = std::move(from_ends);
        if (does == "keep_formation")
            dim(tr("phases.formation_ends"));
    }
    ImGui::Dummy(px(0, 4));
    json typed = name;
    if (held_value(tr("phases.name").c_str(), typed, [](json& v) {
            std::string words = plain_words(v.get<std::string>());
            if (!ImGui::InputText("##v", &words))
                return false;
            v = words;
            return true;
        }))
        if (const auto to = name_from_title(typed.get<std::string>()); to != name)
            set({{"name", to}});
    bool first = true;
    const auto button = [&](const char* words, bool can) {
        if (!std::exchange(first, false))
            same_line_if_fits(button_width(tr(words).c_str()));
        ImGui::BeginDisabled(!can);
        const bool pressed = ImGui::SmallButton(tr(words).c_str());
        field_places_["phase." + name + "." + words] = middle_of_item();
        ImGui::EndDisabled();
        return pressed;
    };
    const auto move = [&](std::size_t to) {
        const json args{{"phase", name}, {"to", to}};
        asked = [this, args] { change_built("behaviour.move_phase", args); };
    };
    if (button("phases.earlier", index > 0))
        move(index);
    if (button("phases.later", index + 1 < phases.size()))
        move(index + 2);
    if (button("phases.take_out", phases.size() > 1))
        asked = [this, name] { change_built("behaviour.remove_phase", {{"phase", name}}); };
    if (beside)
        ImGui::EndTable();
    ImGui::Dummy(px(0, 4));
    ImGui::PopID();
    return asked;
}

/// The ends of the phase `phase` (none: those looked at in all), each a line that reads as a
/// sentence.
ship_view::asked_for ship_view::ends_rows(const json& ends, const json& phases,
                                          std::optional<std::size_t> phase) {
    asked_for asked;
    const auto put = [&](json now) {
        json args{{"ends", std::move(now)}};
        if (phase)
            args["phase"] = phases[*phase]["name"];
        asked = [this, args] { change_built("behaviour.set_ends", args); };
    };
    const std::string whose =
        "phase." + (phase ? phases[*phase]["name"].get<std::string>() : std::string("always"));
    const bool formation = phase && phases[*phase]["do"] == "keep_formation";
    // (Whether what ends any phase leads out of this one.)
    const json always = phase ? built_all_[built_].value("always", json::array()) : json::array();
    const bool left_by_any = std::ranges::any_of(always, [&](const json& one) {
        return one.value("go", std::string()) != phases[*phase]["name"].get<std::string>();
    });
    // (What can end it. A value of the one before does not go over: each has its own.)
    std::vector<std::pair<std::string, std::string>> kinds;
    for (const auto& one : combat::phase_end_kinds())
        if ((one.name != "leader_gone" || formation) && (one.name != "has_fired" || phase))
            kinds.emplace_back(one.name, one.title);
    std::vector<std::pair<std::string, std::string>> targets;
    if (phase)
        targets.emplace_back("", tr("phases.next"));
    for (const auto& one : phases)
        targets.emplace_back(one["name"].get<std::string>(),
                             plain_words(one["name"].get<std::string>()));
    const auto fresh = [&](const std::string& when) {
        const auto& one = *combat::phase_end_kind_named(when);
        json made{{"when", when}};
        if (!one.unit.empty())
            made["value"] = one.usual;
        return made;
    };
    ImGui::PushID("ends");
    for (std::size_t i = 0; i < ends.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const std::string place = whose + ".end." + std::to_string(i + 1);
        auto when = ends[i]["when"].get<std::string>();
        const auto& kind = *combat::phase_end_kind_named(when);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("phases.when").c_str());
        ImGui::SameLine();
        if (small_choice("##when", px(150), when, kinds)) {
            json now = ends;
            now[i] = fresh(when);
            if (ends[i].contains("go"))
                now[i]["go"] = ends[i]["go"];
            put(now);
        }
        field_places_[place + ".when"] = middle_of_item();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", std::string(kind.about).c_str());
        if (!kind.unit.empty()) {
            same_line_if_fits(px(80));
            int value = ends[i]["value"].get<int>();
            if (small_number("##value", px(80), value, kind.least, kind.most)) {
                json now = ends;
                now[i]["value"] = value;
                put(now);
            }
            field_places_[place + ".value"] = middle_of_item();
            const std::string unit = kind.unit == "distance" ? "units" : std::string(kind.unit);
            if (const auto known = in_known_units(unit, flown_distance(unit, value))) {
                const auto words = known_words(*known);
                same_line_if_fits(ImGui::CalcTextSize(words.c_str()).x);
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                                   words.c_str());
            } else if (kind.unit == "percent") {
                ImGui::SameLine(0, px(3));
                ImGui::TextUnformatted("%");
            }
        }
        const auto goes = tr("phases.goes_on");
        same_line_if_fits(ImGui::CalcTextSize(goes.c_str()).x + px(150));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(goes.c_str());
        ImGui::SameLine();
        auto go = ends[i].value("go", std::string());
        if (small_choice("##go", px(130), go, targets)) {
            json now = ends;
            now[i].erase("go");
            if (!go.empty())
                now[i]["go"] = go;
            put(now);
        }
        field_places_[place + ".go"] = middle_of_item();
        same_line_if_fits(button_width(tr("phases.drop_end").c_str()));
        if (ImGui::SmallButton(tr("phases.drop_end").c_str())) {
            json now = ends;
            now.erase(i);
            put(now);
        }
        field_places_[place + ".drop"] = middle_of_item();
        ImGui::PopID();
    }
    if (ends.empty())
        dim(tr(!phase        ? "phases.no_always"
               : left_by_any ? "phases.no_end_but_any"
                             : "phases.no_end"));
    if (ends.size() < combat::most_phase_ends) {
        if (ImGui::SmallButton(tr("phases.add_end").c_str())) {
            json now = ends;
            now.push_back(fresh(phase ? "after" : "hull_under"));
            if (!phase) {
                // (To where a ship that gives up goes, if there is a phase for that.)
                const auto run = std::ranges::find_if(
                    phases, [](const json& one) { return one["do"] == "run"; });
                now.back()["go"] = (run != phases.end() ? *run : phases.back())["name"];
            }
            put(now);
        }
        field_places_[whose + ".add_end"] = middle_of_item();
    }
    ImGui::PopID();
    return asked;
}

int ship_view::flown_distance(const std::string& unit, int value) const {
    const auto* const ship = shown();
    const auto& peoples = game_->data().fleet_ships.peoples;
    const auto people = ship ? peoples.find(ship->people) : peoples.end();
    if (unit != "units" || people == peoples.end())
        return value;
    return behaviour_value_flown(*game_, people->second, {{"unit", "distance"}}, value)
        .value_or(value);
}

} // namespace starspeed::studio
