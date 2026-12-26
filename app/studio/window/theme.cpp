#include "studio/window/theme.h"

#include "studio/window/strings.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <system_error>

namespace starspeed::studio {

namespace {

ImFont* load(const std::filesystem::path& file, float size) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error))
        return nullptr;
    const auto name = file.u8string();
    const std::string utf8(name.begin(), name.end());
    return ImGui::GetIO().Fonts->AddFontFromFileTTF(utf8.c_str(), size);
}

constexpr const char* size_file = "interface.json";

std::string utf8(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

} // namespace

int next_interface_size(int percent, int by) {
    if (by > 0) {
        for (const int one : interface_sizes)
            if (one > percent)
                return one;
        return interface_sizes.back();
    }
    for (auto one = interface_sizes.rbegin(); one != interface_sizes.rend(); ++one)
        if (*one < percent)
            return *one;
    return interface_sizes.front();
}

int size_for_display(float display) {
    if (!(display >= 1.2f))
        return 100;
    int best = 100;
    for (const int one : interface_sizes)
        if (std::abs(display * 100 - static_cast<float>(one)) <
            std::abs(display * 100 - static_cast<float>(best)))
            best = one;
    return best;
}

core::result<std::optional<int>> read_interface_size(const std::filesystem::path& dir) {
    const auto file = dir / size_file;
    std::ifstream in(file, std::ios::binary);
    std::error_code error;
    if (!in && !std::filesystem::exists(file, error))
        return std::optional<int>();
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto read = nlohmann::json::parse(text, nullptr, false);
    if (read.is_object() && read.contains("interface_size") &&
        read["interface_size"].is_number_integer())
        for (const int one : interface_sizes)
            if (read["interface_size"] == one)
                return std::optional<int>(one);
    return core::fail(core::errc::bad_format, tr("error.size_file", {utf8(file)}));
}

core::result<void> write_interface_size(const std::filesystem::path& dir,
                                        std::optional<int> percent) {
    const auto file = dir / size_file;
    std::error_code error;
    if (!percent) {
        std::filesystem::remove(file, error);
    } else {
        std::filesystem::create_directories(dir, error);
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << nlohmann::json{{"interface_size", *percent}}.dump() << '\n';
        out.close();
        if (!out)
            error = std::make_error_code(std::errc::io_error);
    }
    if (error)
        return core::fail(core::errc::io, tr("error.size_not_kept", {utf8(file), error.message()}));
    return {};
}

void set_style(int percent) {
    // (Made afresh each time: scaling a scaled style again would gather its rounding.)
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    ImGui::StyleColorsDark();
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

    const float by = static_cast<float>(percent) / 100;
    s.ScaleAllSizes(by);
    // (Made smaller, the thin lines are still there, and so is the pointer ImGui draws.)
    s.MouseCursorScale = 1;
    s.PopupBorderSize = std::max(s.PopupBorderSize, 1.0f);
    s.ChildBorderSize = std::max(s.ChildBorderSize, 1.0f);
    s.SeparatorSize = std::max(s.SeparatorSize, 1.0f);
    s.SeparatorTextBorderSize = std::max(s.SeparatorTextBorderSize, 1.0f);
    // (Dear ImGui draws each letter at the size it is shown at, so text stays sharp.)
    s.FontSizeBase = 15;
    s.FontScaleMain = by;
}

void usage_hint(const char* words) {
    if (ImGui::GetWindowHeight() >= px(300)) {
        same_line_if_fits(ImGui::CalcTextSize(words).x, px(20));
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextWrapped("%s", words);
        ImGui::PopStyleColor();
        return;
    }
    same_line_if_fits(ImGui::CalcTextSize("(?)").x, px(20));
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(px(360));
        ImGui::TextUnformatted(words);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

fonts set_theme(const std::filesystem::path& dir, int percent) {
    set_style(percent);
    fonts out;
    out.text = load(dir / "NotoSans-Regular.ttf", 15);
    if (!out.text)
        out.text = ImGui::GetIO().Fonts->AddFontDefault();
    out.bold = load(dir / "NotoSans-Bold.ttf", 15);
    out.mono = load(dir / "DejaVuSansMono.ttf", 15);
    if (!out.bold)
        out.bold = out.text;
    if (!out.mono)
        out.mono = out.text;
    ImGui::GetIO().FontDefault = out.text;
    return out;
}

} // namespace starspeed::studio
