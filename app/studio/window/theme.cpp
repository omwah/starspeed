#include "studio/window/theme.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace starspeed::studio {

namespace {

ImFont* load(const std::vector<std::filesystem::path>& places, float size) {
    std::error_code error;
    for (const auto& place : places)
        if (std::filesystem::is_regular_file(place, error)) {
            const auto name = place.u8string();
            const std::string utf8(name.begin(), name.end());
            if (ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(utf8.c_str(), size))
                return font;
        }
    return nullptr;
}

std::vector<std::filesystem::path> named(const std::string& linux_path,
                                         const std::string& windows_name) {
    std::vector<std::filesystem::path> out{linux_path};
    if (const char* const windows = std::getenv("WINDIR"))
        out.push_back(std::filesystem::path(windows) / "Fonts" / windows_name);
    return out;
}

} // namespace

fonts set_theme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 5;
    s.ChildRounding = 4;
    s.FrameRounding = 4;
    s.TabRounding = 4;
    s.GrabRounding = 3;
    s.PopupRounding = 5;
    s.ScrollbarSize = 11;
    s.WindowBorderSize = 0;
    s.FrameBorderSize = 0;
    s.TabBarBorderSize = 0;
    s.TabBarOverlineSize = 2;
    s.DockingSeparatorSize = 4;
    s.WindowPadding = ImVec2(10, 8);
    s.FramePadding = ImVec2(8, 4);
    s.ItemSpacing = ImVec2(8, 5);
    s.WindowMenuButtonPosition = ImGuiDir_Right;
    const auto set = [&s](ImGuiCol at, ImU32 c) {
        s.Colors[at] = ImGui::ColorConvertU32ToFloat4(c);
    };
    using namespace colour;
    set(ImGuiCol_Text, text);
    set(ImGuiCol_TextDisabled, faint);
    set(ImGuiCol_WindowBg, panel);
    set(ImGuiCol_ChildBg, 0);
    set(ImGuiCol_PopupBg, raised);
    set(ImGuiCol_Border, line);
    set(ImGuiCol_FrameBg, control);
    set(ImGuiCol_FrameBgHovered, hex(0x443F54));
    set(ImGuiCol_FrameBgActive, hex(0x4D475F));
    set(ImGuiCol_TitleBg, back);
    set(ImGuiCol_TitleBgActive, back);
    set(ImGuiCol_TitleBgCollapsed, back);
    set(ImGuiCol_MenuBarBg, back);
    set(ImGuiCol_Tab, back);
    set(ImGuiCol_TabHovered, control);
    set(ImGuiCol_TabSelected, panel);
    set(ImGuiCol_TabSelectedOverline, teal);
    set(ImGuiCol_TabDimmed, back);
    set(ImGuiCol_TabDimmedSelected, panel);
    set(ImGuiCol_TabDimmedSelectedOverline, line);
    set(ImGuiCol_Button, control);
    set(ImGuiCol_ButtonHovered, hex(0x4A445B));
    set(ImGuiCol_ButtonActive, teal_dark);
    set(ImGuiCol_CheckMark, teal);
    set(ImGuiCol_SliderGrab, teal);
    set(ImGuiCol_SliderGrabActive, teal);
    set(ImGuiCol_Header, control);
    set(ImGuiCol_HeaderHovered, raised);
    set(ImGuiCol_HeaderActive, teal_dark);
    set(ImGuiCol_Separator, back);
    set(ImGuiCol_ScrollbarBg, 0);
    set(ImGuiCol_ScrollbarGrab, control);
    set(ImGuiCol_DockingPreview, faded(teal, .55f));
    set(ImGuiCol_DockingEmptyBg, back);

    fonts out;
    s.FontSizeBase = 15;
    out.text =
        load(named("/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "segoeui.ttf"), 15);
    if (!out.text)
        out.text = ImGui::GetIO().Fonts->AddFontDefault();
    out.bold = load(named("/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf", "segoeuib.ttf"), 15);
    out.mono =
        load(named("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", "consola.ttf"), 15);
    if (!out.bold)
        out.bold = out.text;
    if (!out.mono)
        out.mono = out.text;
    ImGui::GetIO().FontDefault = out.text;
    return out;
}

} // namespace starspeed::studio
