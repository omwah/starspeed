#pragma once
// The window's look: dark, slightly violet greys and one colour for each kind of thing.

#include "core/error.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <imgui.h>
#include <optional>

namespace starspeed::studio {

constexpr ImU32 hex(unsigned value) {
    return IM_COL32((value >> 16) & 255, (value >> 8) & 255, value & 255, 255);
}

namespace colour {
inline constexpr ImU32 back = hex(0x15131A), panel = hex(0x1F1D27), raised = hex(0x292632),
                       control = hex(0x373344), line = hex(0x3D394A), text = hex(0xECE8F1),
                       dim = hex(0xADA6BA), faint = hex(0x7D7690), teal = hex(0x45C2B1),
                       teal_dark = hex(0x23514F), amber = hex(0xF2B544), cream = hex(0xFFF6E0),
                       camera = hex(0x7AA5F5), ship = hex(0xE58E5C), craft = hex(0xD6C15A),
                       sound = hex(0x7CC47F), effect = hex(0xB58CF0), words = hex(0xE8D9A8),
                       screen = hex(0x9AA6BD), bad = hex(0xF26D5E);
} // namespace colour

/// `c` with its opacity times `by`.
inline ImU32 faded(ImU32 c, float by) {
    const auto alpha = static_cast<ImU32>(static_cast<float>(c >> IM_COL32_A_SHIFT) * by);
    return (c & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
}

struct fonts {
    ImFont* text = nullptr;
    ImFont* bold = nullptr;
    ImFont* mono = nullptr;
};

// ---- the size of the whole interface ----------------------------------------------------------

/// The sizes the interface can be shown at, in per cent. 100 is the usual one.
inline constexpr std::array<int, 6> interface_sizes{75, 100, 125, 150, 175, 200};

/// The interface's size as a factor (1: the usual one). Text takes it by itself; every length
/// written in the window's code goes through `px` or `hit`.
inline float ui_scale() {
    return ImGui::GetStyle().FontScaleMain;
}
/// A length of the usual size at the interface's size.
inline float px(float length) {
    return length * ui_scale();
}
inline ImVec2 px(float x, float y) {
    return {px(x), px(y)};
}
/// How near the pointer must come: it grows with the interface, and is never less than usual.
inline float hit(float length) {
    return length * std::max(ui_scale(), 1.0f);
}
/// A font size for `PushFont` that is drawn no smaller than can be read.
inline float readable(float size) {
    return std::max(size, 11.0f / ui_scale());
}

/// The next of the sizes above or below `percent` (`by`: 1 or -1), no farther than the last.
int next_interface_size(int percent, int by);
/// The size for a display whose own scaling is `display` (1: none): the usual one up to a
/// quarter more, else the nearest of the sizes.
int size_for_display(float display);
/// The size kept in `dir`: none where none was chosen. A file that says none of the sizes is an
/// error.
core::result<std::optional<int>> read_interface_size(const std::filesystem::path& dir);
/// Keeps the choice in `dir` (none: the choice is forgotten).
core::result<void> write_interface_size(const std::filesystem::path& dir,
                                        std::optional<int> percent);

/// Sets the style at `percent` of the usual size.
void set_style(int percent);
/// Sets the style, and loads Noto Sans and DejaVu Sans Mono from `dir` (the fonts the studio
/// brings; where a file is not there, ImGui's own font serves).
fonts set_theme(const std::filesystem::path& dir, int percent = 100);

/// How much wider than usual the side panels are first laid out, in a window `width` wide: as the
/// interface is, but in a narrow window no wider than leaves the middle its room.
inline float panel_factor(float scale, float width) {
    return std::min(scale, std::max(1.0f, width / 1000));
}
/// A side panel's width of the usual size in such a window.
inline float panel_px(float length, float width) {
    return length * panel_factor(ui_scale(), width);
}

/// What a panel's rows say of how it is used: on the line where there is room, else below it over
/// as many lines as it needs; in a short panel, where the rest needs the room, behind a mark that
/// shows it when pointed at.
void usage_hint(const char* words);

// ---- rows that wrap ---------------------------------------------------------------------------

/// The width of a button, a check box or a radio button with these words.
inline float button_width(const char* words) {
    return ImGui::CalcTextSize(words, nullptr, true).x + 2 * ImGui::GetStyle().FramePadding.x;
}
inline float check_width(const char* words) {
    return ImGui::CalcTextSize(words, nullptr, true).x + ImGui::GetFrameHeight() +
           ImGui::GetStyle().ItemInnerSpacing.x;
}
/// Puts the next thing on the line of the last where `width` of it fits there, else on the next.
inline void same_line_if_fits(float width, float gap = -1) {
    if (gap < 0)
        gap = ImGui::GetStyle().ItemSpacing.x;
    // (After a thing, the cursor is at the start of the next line.)
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (ImGui::GetItemRectMax().x + gap + width <= right)
        ImGui::SameLine(0, gap);
}
/// The width of a field with its label after it, `label` of which is left for the label. In a
/// panel too narrow for both, the field keeps a usable width and the panel scrolls.
inline void item_width_beside(float label) {
    const float least = px(70);
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x - px(label) >= least ? -px(label)
                                                                               : least);
}

} // namespace starspeed::studio
