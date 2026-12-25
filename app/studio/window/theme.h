#pragma once
// The window's look: dark, slightly violet greys and one colour for each kind of thing.

#include <filesystem>
#include <imgui.h>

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

/// Sets the style, and loads Noto Sans and DejaVu Sans Mono from `dir` (the fonts the studio
/// brings; where a file is not there, ImGui's own font serves).
fonts set_theme(const std::filesystem::path& dir);

} // namespace starspeed::studio
