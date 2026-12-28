#pragma once
// The fields the inspectors share: each keeps what is being dragged or typed until it is left, so
// that one change of a value is one command.

#include "studio/window/theme.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::studio {

/// A field that keeps what is being dragged or typed until it is left: true when `value` is then
/// another than it was. While it is held, `live` (if any) has what it stands at. An empty label
/// leaves the field the whole width; tell such fields apart with `ImGui::PushID`.
template <typename Draw>
bool held_value(const char* label, nlohmann::ordered_json& value, Draw&& draw,
                nlohmann::ordered_json* live = nullptr) {
    static nlohmann::ordered_json editing;
    static ImGuiID editing_id = 0;
    if (*label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", label);
        const float words = ImGui::CalcTextSize(label).x + ImGui::GetStyle().ItemSpacing.x;
        ImGui::SameLine(std::max(words, std::min(px(150), ImGui::GetContentRegionAvail().x * .5f)));
    }
    ImGui::SetNextItemWidth(-1);
    ImGui::PushID(label);
    const ImGuiID id = ImGui::GetID("v");
    nlohmann::ordered_json now = editing_id == id ? editing : value;
    const bool touched = draw(now);
    bool changed = false;
    if (touched || ImGui::IsItemActivated()) {
        editing = now;
        editing_id = id;
    }
    if (ImGui::IsItemDeactivatedAfterEdit() && editing_id == id) {
        changed = editing != value;
        value = editing;
        editing_id = 0;
    } else if (ImGui::IsItemDeactivated() && editing_id == id) {
        editing_id = 0;
    }
    if (live && editing_id == id)
        *live = editing;
    ImGui::PopID();
    return changed;
}

/// A slider of whole numbers. One typed (Ctrl and a click) is held to the ends too.
inline bool slider(const char* label, nlohmann::ordered_json& value, int low, int high,
                   bool finer_low = false, nlohmann::ordered_json* live = nullptr) {
    return held_value(
        label, value,
        [&](nlohmann::ordered_json& v) {
            int number = static_cast<int>(std::lround(v.get<double>()));
            if (!ImGui::SliderInt("##v", &number, low, high, "%d",
                                  ImGuiSliderFlags_AlwaysClamp |
                                      (finer_low ? ImGuiSliderFlags_Logarithmic : 0)))
                return false;
            v = number;
            return true;
        },
        live);
}

/// `number` to three places that count, as a whole number where it is one.
inline nlohmann::ordered_json rounded(double number) {
    if (number == 0)
        return 0;
    const double step = std::pow(10, std::floor(std::log10(std::abs(number))) - 2);
    // (Divided by a whole number, so that 0.3 is written as 0.3.)
    const double out = step >= 1 ? std::round(number / step) * step
                                 : std::round(number / step) / std::round(1 / step);
    if (out == std::floor(out) && std::abs(out) < 1e9)
        return static_cast<std::int64_t>(out);
    return out;
}

/// A slider of any numbers, `count` of them beside each other (a list, where more than one).
inline bool number_slider(const char* label, nlohmann::ordered_json& value, int count, float low,
                          float high, bool finer_low, nlohmann::ordered_json* live = nullptr) {
    return held_value(
        label, value,
        [&](nlohmann::ordered_json& v) {
            float numbers[2]{};
            for (int i = 0; i < count; ++i)
                numbers[i] = (count == 1 ? v : v[static_cast<std::size_t>(i)]).get<float>();
            if (!ImGui::SliderScalarN(
                    "##v", ImGuiDataType_Float, numbers, count, &low, &high, "%.4g",
                    ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoRoundToFormat |
                        (finer_low ? ImGuiSliderFlags_Logarithmic : 0)))
                return false;
            const auto held = [&](float number) {
                return rounded(std::clamp(static_cast<double>(number), static_cast<double>(low),
                                          static_cast<double>(high)));
            };
            v = count == 1 ? held(numbers[0])
                           : nlohmann::ordered_json::array({held(numbers[0]), held(numbers[1])});
            return true;
        },
        live);
}

/// Whole numbers dragged, `count` of them (a list, where more than one).
inline bool whole_numbers(const char* label, nlohmann::ordered_json& value, int count) {
    return held_value(label, value, [&](nlohmann::ordered_json& v) {
        int numbers[4]{};
        for (int i = 0; i < count; ++i)
            numbers[i] = (count == 1 ? v : v[static_cast<std::size_t>(i)]).get<int>();
        if (!ImGui::DragScalarN("##v", ImGuiDataType_S32, numbers, count))
            return false;
        v = nlohmann::ordered_json::array();
        for (int i = 0; i < count; ++i)
            v.push_back(numbers[i]);
        if (count == 1)
            v = numbers[0];
        return true;
    });
}

/// Three numbers dragged, as a place or a way.
inline bool three_numbers(const char* label, nlohmann::ordered_json& value, float step,
                          const char* form) {
    return held_value(label, value, [&](nlohmann::ordered_json& v) {
        double three[3] = {v[0].get<double>(), v[1].get<double>(), v[2].get<double>()};
        if (!ImGui::DragScalarN("##v", ImGuiDataType_Double, three, 3, step, nullptr, nullptr,
                                form))
            return false;
        v = nlohmann::ordered_json::array();
        for (const double one : three)
            v.push_back(one == std::floor(one)
                            ? nlohmann::ordered_json(static_cast<std::int64_t>(one))
                            : nlohmann::ordered_json(one));
        return true;
    });
}

} // namespace starspeed::studio
