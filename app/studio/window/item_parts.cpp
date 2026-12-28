#include "studio/window/item_parts.h"

#include "studio/window/app.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_picture.h"
#include "studio/window/value_field.h"

#include <SDL3/SDL_render.h>
#include <algorithm>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

trade_pictures::~trade_pictures() {
    SDL_DestroyTexture(sheet_);
}

void trade_pictures::draw(app& owner, const project& pack, const held_game& game, int item,
                          float side) {
    const auto& page = game.content->trading().page;
    const auto at = static_cast<std::size_t>(item);
    draw_cut(owner, pack, game,
             page && at < page->page.layout.item_picture.size() ? page->page.layout.item_picture[at]
                                                                : -1,
             side);
}

void trade_pictures::draw_cut(app& owner, const project& pack, const held_game& game, int number,
                              float side) {
    const auto& page = game.content->trading().page;
    if (page && !std::exchange(read_, true)) {
        const auto from = picture_in(pack, "pictures/" + page->page.layout.sheet + ".png");
        if (from) {
            texture held{sheet_, width_, height_};
            owner.upload(held, *from);
            sheet_ = held.held, width_ = held.width, height_ = held.height;
        }
        there_ = from.has_value();
    }
    const auto at = static_cast<std::size_t>(number);
    if (!page || !sheet_ || !there_ || at >= page->page.layout.item_cuts.size()) {
        ImGui::Dummy(ImVec2(side, side));
        return;
    }
    const auto cut = page->page.layout.item_cuts[at];
    const float w = static_cast<float>(width_), h = static_cast<float>(height_);
    ImGui::Image(
        reinterpret_cast<ImTextureID>(sheet_), ImVec2(side, side),
        ImVec2(static_cast<float>(cut.x) / w, static_cast<float>(cut.y) / h),
        ImVec2(static_cast<float>(cut.x + cut.w) / w, static_cast<float>(cut.y + cut.h) / h));
}

std::optional<std::string> outline_choice(app& owner, const project& pack, const held_game& game,
                                          trade_pictures& pictures, const plain_outlines& outlines,
                                          const std::string& now, const std::string& from,
                                          std::map<std::string, ImVec2>& places) {
    std::optional<std::string> chosen;
    const float side = px(48);
    float wide = side;
    for (const auto& one : outlines.all)
        wide = std::max(wide, ImGui::CalcTextSize(with_a_capital(plain_words(one.name)).c_str()).x);
    const ImVec2 box(wide, side + ImGui::GetTextLineHeightWithSpacing());
    dim(tr("items.outline"));
    ImGui::PushID("outline");
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(.5f, 1));
    for (const auto& one : outlines.all) {
        if (&one != &outlines.all.front())
            same_line_if_fits(wide);
        // (The picture is drawn over the box that is clicked, with the name under it.)
        ImGui::BeginGroup();
        const ImVec2 at = ImGui::GetCursorPos();
        ImGui::PushID(one.name.c_str());
        if (ImGui::Selectable(with_a_capital(plain_words(one.name)).c_str(), one.name == now, 0,
                              box))
            chosen = one.name;
        places[from + one.name] = middle_of_last();
        ImGui::SetCursorPos(ImVec2(at.x + (wide - side) / 2, at.y));
        pictures.draw_cut(owner, pack, game, one.cut.value_or(-1), side);
        ImGui::SetCursorPos(at);
        ImGui::Dummy(box);
        ImGui::PopID();
        ImGui::EndGroup();
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    return chosen;
}

std::string bay_title(const held_game& game, std::size_t bay) {
    return with_a_capital(plain_words(in_small_letters(bay_words(game, bay))));
}

void socket_boxes::start_as(const held_game& game, const std::string& like) {
    auto takes = sockets_that_take(game, like.empty() ? -1 : game.data().items->find(like));
    const auto& bays = game.data().ship.bays;
    if (like_ == like && ticked_.size() == bays.size()) {
        for (std::size_t b = 0; b < bays.size(); ++b) {
            for (std::size_t s = 0; s < bays[b].sockets.size(); ++s)
                if (takes[b].contains(s) != like_takes_[b].contains(s))
                    tick(b, s, takes[b].contains(s));
            // (A socket the bay has no more has no box to clear.)
            std::erase_if(ticked_[b], [&](std::size_t s) { return s >= bays[b].sockets.size(); });
        }
        like_takes_ = std::move(takes);
        return;
    }
    like_ = like;
    anew_ = true;
    ticked_ = takes;
    like_takes_ = std::move(takes);
}

void socket_boxes::tick(std::size_t bay, std::size_t socket, bool on) {
    if (bay >= ticked_.size())
        return;
    if (on)
        ticked_[bay].insert(socket);
    else
        ticked_[bay].erase(socket);
}

void socket_boxes::draw(const held_game& game, std::map<std::string, ImVec2>& places) {
    dim(tr("parts.goes_in"));
    const auto& bays = game.data().ship.bays;
    const auto name = [&](const std::string& id) {
        const int item = game.data().items->find(id);
        return item < 0 || game.data().items->at(item).name.empty()
                   ? plain_words(id)
                   : game.data().items->at(item).name;
    };
    bool any = false;
    for (std::size_t b = 0; b < ticked_.size() && b < bays.size(); ++b) {
        const auto& sockets = bays[b].sockets;
        any = any || !ticked_[b].empty();
        ImGui::PushID(static_cast<int>(b));
        // (A bay with a tick is open from the start; the others show how many they have.)
        if (anew_)
            ImGui::SetNextItemOpen(!ticked_[b].empty());
        const bool open = ImGui::TreeNodeEx(
            "bay", ImGuiTreeNodeFlags_NoTreePushOnOpen, "%s",
            tr("parts.goes_in_bay", {bay_title(game, b), std::to_string(ticked_[b].size()),
                                     std::to_string(sockets.size())})
                .c_str());
        places["new " + bays[b].name] = middle_of_last();
        for (std::size_t s = 0; open && s < sockets.size(); ++s) {
            std::string takes;
            for (const auto& one : sockets[s].takes)
                takes += (takes.empty() ? "" : ", ") + name(one);
            ImGui::PushID(static_cast<int>(s));
            bool on = ticked_[b].contains(s);
            if (ImGui::Checkbox(tr("parts.goes_in_socket", {std::to_string(s + 1), takes}).c_str(),
                                &on))
                tick(b, s, on);
            places["new " + bays[b].name + " " + std::to_string(s + 1)] = middle_of_last();
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    anew_ = false;
    if (any)
        dim(tr("parts.goes_in_words"));
    else
        coloured(colour::amber, tr("parts.goes_in_none"));
}

json socket_boxes::chosen(const held_game& game) const {
    json out = json::object();
    for (std::size_t b = 0; b < ticked_.size() && b < game.data().ship.bays.size(); ++b)
        for (const auto socket : ticked_[b])
            out[game.data().ship.bays[b].name].push_back(socket + 1);
    return out;
}

std::optional<bool> mentions_shown(const json& mentions, const std::string& name, bool& checked) {
    const bool free = mentions["can_be_removed"].get<bool>();
    const bool to_check = mentions["needs_mentions_checked"].get<bool>();
    if (free || to_check) {
        if (free) {
            coloured(colour::sound, tr("parts.nothing_mentions", {name}));
        } else {
            coloured(colour::amber, tr("parts.still_mentioned", {name}));
            ImGui::Checkbox(tr("parts.mentions_checked", {name}).c_str(), &checked);
        }
        ImGui::BeginDisabled(!free && !checked);
        const bool take = ImGui::Button(tr("parts.remove_it", {name}).c_str());
        ImGui::EndDisabled();
        if (take)
            return to_check;
    }
    // (Why it cannot be removed at all is the first of them.)
    bool first = !free && !to_check;
    for (const auto& one : mentions["says"]) {
        coloured(first ? colour::amber : colour::dim, one.get<std::string>());
        first = false;
    }
    const auto lines = [&](const char* list, const char* words, ImU32 ink) {
        const json& all = mentions[list];
        if (all.empty())
            return;
        heading(tr(words, {std::to_string(all.size())}));
        ImGui::PushStyleColor(ImGuiCol_Text, ink);
        for (const auto& one : all)
            wrapped(tr("systems.mention", {one["file"].get<std::string>(), one["line"].dump(),
                                           one["text"].get<std::string>()}));
        ImGui::PopStyleColor();
    };
    lines("found_by", "parts.found_by", colour::text);
    lines("said_in_words", "systems.said_in_words", colour::text);
    lines("written_by_tools", "systems.written_by_tools", colour::dim);
    lines("goes_with_it", "parts.goes_with_it", colour::dim);
    return std::nullopt;
}

std::optional<bool> saves_asked(const char* id, const std::optional<std::string>& lacks) {
    const std::string title = tr("ships.saves_title") + "###" + id;
    if (lacks && !ImGui::IsPopupOpen(title.c_str()))
        ImGui::OpenPopup(title.c_str());
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(.5f, .5f));
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return std::nullopt;
    std::optional<bool> answered;
    if (lacks) {
        ImGui::PushTextWrapPos(px(460));
        ImGui::TextUnformatted(tr("ships.saves_words").c_str());
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextUnformatted(lacks->c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        if (ImGui::Button(tr("ships.saves_no").c_str()) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            answered = false;
        same_line_if_fits(button_width(tr("ships.saves_yes").c_str()));
        if (ImGui::Button(tr("ships.saves_yes").c_str()))
            answered = true;
    }
    if (!lacks || answered)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return answered;
}

ImVec2 middle_of_last() {
    return {(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
            (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2};
}

} // namespace starspeed::studio
