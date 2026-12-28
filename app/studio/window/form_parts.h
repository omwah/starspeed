#pragma once
// What the forms of the Systems, Ships and Parts workspaces are put together from.

#include "studio/core/json_edit.h"
#include "studio/window/strings.h"
#include "studio/window/theme.h"

#include <algorithm>
#include <imgui.h>
#include <imgui_internal.h>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// Words over as many lines as they need in what is in sight. (By itself `ImGui::TextWrapped` keeps
/// to the widest a panel that scrolls both ways has been.)
inline void wrapped(const std::string& words) {
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() +
                           std::max(ImGui::GetContentRegionAvail().x, px(60)));
    ImGui::TextUnformatted(words.c_str());
    ImGui::PopTextWrapPos();
}

inline void coloured(ImU32 ink, const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, ink);
    wrapped(words);
    ImGui::PopStyleColor();
}

inline void dim(const std::string& words) {
    coloured(colour::dim, words);
}

/// A heading over a part of a panel, no wider than what is in sight: a panel that scrolls both
/// ways would keep the width it once had for `ImGui::SeparatorText`.
inline void heading(const std::string& words) {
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
inline ImVec2 row_size() {
    return {std::max(ImGui::GetContentRegionAvail().x, 1.0f), 0};
}

/// A label with room for a field after it, as the fields of fields.h have theirs.
inline void label(const std::string& words) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", words.c_str());
    const float wide = ImGui::CalcTextSize(words.c_str()).x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine(std::max(wide, std::min(px(150), ImGui::GetContentRegionAvail().x * .5f)));
    ImGui::SetNextItemWidth(-1);
}

/// A choice among `choices` (each a value and its words); true where `now` is another after it.
inline bool choice(const std::string& words, nlohmann::ordered_json& now,
                   const std::vector<std::pair<nlohmann::ordered_json, std::string>>& choices) {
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

/// Brings the panel `name` to the front of the tabs it is among, with the keys left to the panel
/// that has them. True once it is in front: ask again each frame until then. A panel that stands by
/// itself comes before the others.
inline bool in_front(const std::string& name) {
    auto* const window = ImGui::FindWindowByName(name.c_str());
    if (!window)
        return false;
    if (!window->DockNode && window->DockId == 0) {
        ImGui::BringWindowToDisplayFront(window);
        return true;
    }
    if (!window->DockNode || !window->DockNode->TabBar)
        return false;
    auto& tabs = *window->DockNode->TabBar;
    if (tabs.SelectedTabId == window->TabId)
        return true;
    // (The tab that has the keys stays in front, so where it is a neighbour, they go along.)
    const auto* const keys = ImGui::GetCurrentContext()->NavWindow;
    if (keys && keys->RootWindow->DockNode == window->DockNode)
        ImGui::FocusWindow(window);
    tabs.NextSelectedTabId = window->TabId;
    return false;
}

/// A name of the pack's files as words: "lance_emitter" is "lance emitter".
inline std::string plain_words(std::string name) {
    std::ranges::replace(name, '_', ' ');
    return name;
}

/// What a change did, in the command's own sentences: `told` is its answer.
inline void tell_changes(const nlohmann::ordered_json& told) {
    for (const auto& one : told.value("says", nlohmann::ordered_json::array()))
        wrapped(one.get<std::string>());
    const nlohmann::ordered_json still = told.value("still_say", nlohmann::ordered_json::array());
    if (!still.empty())
        heading(tr("systems.still_say"));
    for (const auto& one : still)
        dim(tr("systems.mention", {one["file"].get<std::string>(), one["line"].dump(),
                                   one["text"].get<std::string>()}));
    if (const nlohmann::ordered_json tools =
            told.value("run_again", nlohmann::ordered_json::array());
        !tools.empty()) {
        heading(tr("systems.run_again"));
        for (const auto& one : tools)
            dim(one.get<std::string>());
    }
    const nlohmann::ordered_json changes = told.value("changes", nlohmann::ordered_json::array());
    if (!changes.empty())
        heading(tr("systems.changed_values"));
    const auto words = [](const nlohmann::ordered_json& value) {
        return value.is_null()     ? tr("systems.no_value")
               : value.is_string() ? value.get<std::string>()
                                   : one_line(value);
    };
    for (const auto& one : changes)
        dim(tr("systems.changed", {one["file"].get<std::string>(), one["at"].get<std::string>(),
                                   words(one["was"]), words(one["now"])}));
}

} // namespace starspeed::studio
