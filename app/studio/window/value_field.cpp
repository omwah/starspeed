#include "studio/window/value_field.h"

#include "studio/core/value_units.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

std::string with_a_capital(std::string words) {
    if (!words.empty() && words.front() >= 'a' && words.front() <= 'z')
        words.front() = static_cast<char>(words.front() - 'a' + 'A');
    return words;
}

/// The name of a value as the form has it: its own words, else its name in the file.
std::string words_of_value(const std::string& name) {
    const auto dot = name.find('.');
    const auto own = dot == std::string::npos ? name : name.substr(dot + 1);
    if (const auto key = "ships.value." + own; has_words(key))
        return tr(key);
    return with_a_capital(plain_words(own));
}

std::string words_of_group(const std::string& group) {
    constexpr std::string_view weapon = "weapon.";
    if (group.starts_with(weapon))
        return tr("ships.group.weapon_named", {plain_words(group.substr(weapon.size()))});
    auto key = "ships.group." + group;
    std::ranges::replace(key, ' ', '_');
    return tr(key);
}

namespace {

int limit(const std::optional<double>& given, int otherwise) {
    return given && std::abs(*given) < 2e9 ? static_cast<int>(*given) : otherwise;
}

/// Whether the value is 1 for yes and 0 for no.
bool is_yes_or_no(const data_field& f) {
    return f.kind == "whole number" && f.one_of.empty() && f.least == 0.0 && f.most == 1.0;
}

/// The unit, what the value may be, what it usually is and what it comes to.
std::string about(const named_value& value, const data_field& f, const json& now,
                  std::optional<int> flies) {
    std::string out;
    const auto add = [&](const std::string& what) {
        if (!what.empty())
            out += (out.empty() ? "" : ". ") + what;
    };
    const auto unit = f.title.empty() ? unit_of(value.name, value.file) : f.unit;
    // (Told of what the file has: while it is dragged, the pace is not known.)
    if (now.is_number() && now == f.value)
        if (const auto known = in_known_units(unit, flies ? *flies : now.get<double>()))
            add(tr("ships.known." + known->unit + (known->amount == 1 ? ".one" : ""),
                   {whole_or_not(known->amount).dump()}));
    if (!unit.empty())
        add(tr("ships.unit." + unit));
    if (is_yes_or_no(f))
        add(tr("ships.ticked"));
    else if (f.least && f.most && f.one_of.empty())
        add(tr("ships.from_to", {whole_or_not(*f.least).dump(), whole_or_not(*f.most).dump()}));
    if (!f.usual.is_null())
        add(tr("ships.usually",
               {f.usual.is_boolean() || is_yes_or_no(f)
                    ? tr(f.usual == true || f.usual == 1 ? "ships.yes" : "ships.no")
                    : f.usual.dump()}));
    else if (!f.there && !f.needed)
        add(tr("ships.left_out"));
    return out;
}

} // namespace

std::optional<json> value_field(const std::string& reading, const named_value& value,
                                const data_field& f, const std::string& why,
                                std::optional<int> flies, std::map<std::string, ImVec2>& places) {
    ImGui::PushID((reading + "/" + value.name).c_str());
    ImGui::BeginDisabled(!why.empty());
    const auto words = f.title.empty() ? words_of_value(value.name) : f.title;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    json now = f.value;
    bool changed = false;
    const int low = limit(f.least, std::numeric_limits<int>::min() / 2),
              high = limit(f.most, std::numeric_limits<int>::max() / 2);
    const auto place = [&] {
        places[value.name] = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
                                    (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
    };
    if (!f.one_of.empty()) {
        std::vector<std::pair<json, std::string>> all;
        for (const auto& one : f.one_of)
            all.emplace_back(one,
                             one.is_string() ? plain_words(one.get<std::string>()) : one.dump());
        changed = choice(words, now, all);
        place();
    } else if (f.kind == "true or false") {
        bool on = now.is_boolean() ? now.get<bool>() : f.usual == true;
        label(words);
        if (ImGui::Checkbox("##v", &on)) {
            now = on;
            changed = true;
        }
        place();
    } else if (is_yes_or_no(f)) {
        bool on = now == 1;
        label(words);
        if (ImGui::Checkbox("##v", &on)) {
            now = on ? 1 : 0;
            changed = true;
        }
        place();
    } else if (f.kind == "whole number") {
        if (!now.is_number())
            now = std::max(low, 0);
        changed = held_value(words.c_str(), now, [&](json& v) {
            int number = v.get<int>();
            const float pull = std::max(.2f, static_cast<float>(std::abs(number)) / 200);
            if (!ImGui::DragInt("##v", &number, pull, low, high, "%d",
                                ImGuiSliderFlags_AlwaysClamp))
                return false;
            v = number;
            return true;
        });
        place();
    } else if (now.is_array() && now.size() == 3 &&
               std::ranges::all_of(now, [](const json& v) { return v.is_number_integer(); })) {
        changed = whole_numbers(words.c_str(), now, 3);
    } else {
        // (Not one of the kinds the form has a field for.)
        label(words);
        dim(now.is_null() ? tr("ships.not_given")
                          : (now.is_string() ? now.get<std::string>() : now.dump()));
    }
    if (const auto line = about(value, f, now, flies); !line.empty())
        dim(line);
    bool usual = false;
    if (f.there && !f.needed && !f.usual.is_null() && f.value != f.usual && why.empty()) {
        same_line_if_fits(button_width(tr("ships.back_to_usual").c_str()));
        usual = ImGui::SmallButton(tr("ships.back_to_usual").c_str());
    }
    ImGui::EndDisabled();
    if (ImGui::IsMouseHoveringRect(
            at, ImVec2(at.x + ImGui::GetContentRegionAvail().x, ImGui::GetCursorScreenPos().y)) &&
        ImGui::IsWindowHovered() && ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(px(360));
        if (!f.meaning.empty())
            ImGui::TextUnformatted(f.meaning.c_str());
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextUnformatted(tr("ships.lies_in", {value.file, value.at}).c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    ImGui::PopID();
    if (usual)
        return json();
    return changed ? std::optional(now) : std::nullopt;
}

} // namespace starspeed::studio
