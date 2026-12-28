#include "studio/window/item_parts.h"

#include "studio/window/app.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_picture.h"

#include <SDL3/SDL_render.h>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

trade_pictures::~trade_pictures() {
    SDL_DestroyTexture(sheet_);
}

void trade_pictures::draw(app& owner, const project& pack, const held_game& game, int item,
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
    const auto at = static_cast<std::size_t>(item);
    if (!page || !sheet_ || !there_ || at >= page->page.layout.item_picture.size()) {
        ImGui::Dummy(ImVec2(side, side));
        return;
    }
    const auto& layout = page->page.layout;
    const auto cut = layout.item_cuts[static_cast<std::size_t>(layout.item_picture[at])];
    const float w = static_cast<float>(width_), h = static_cast<float>(height_);
    ImGui::Image(
        reinterpret_cast<ImTextureID>(sheet_), ImVec2(side, side),
        ImVec2(static_cast<float>(cut.x) / w, static_cast<float>(cut.y) / h),
        ImVec2(static_cast<float>(cut.x + cut.w) / w, static_cast<float>(cut.y + cut.h) / h));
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
