// The Talk workspace's graph: a box for each state, with what it says and its answers, and a
// line from each answer to where it leads. The boxes are placed by the studio until they are
// dragged; where they were put is kept in the graph file.

#include "studio/core/strings.h"
#include "studio/window/talk_view.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <imgui_stdlib.h>

namespace starspeed::studio {

namespace {

constexpr float box_width = 250, title_height = 26, row_height = 22, column = 330, gap = 22;

/// `text` cut to `width`, with three dots where it was longer.
std::string cut(const std::string& text, float width_usual) {
    const float width = px(width_usual);
    if (ImGui::CalcTextSize(text.c_str()).x <= width)
        return text;
    std::string out = text;
    while (!out.empty() && ImGui::CalcTextSize((out + "...").c_str()).x > width)
        out.pop_back();
    return out + "...";
}

float height_of(const json& state) {
    const auto rows = state.value("answers", json::array()).size() +
                      (state.contains("switch") ? state["switch"].size() : 0) +
                      (state.contains("text") ? 1 : 0);
    return title_height + row_height * static_cast<float>(std::max<std::size_t>(rows, 1)) + 8;
}

struct pin {
    ImVec2 from;
    std::string target;
    bool conditional = false;
};

} // namespace

void talk_view::graph() {
    ImGui::Begin(panel("graph").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    if (!talk_) {
        ImGui::TextWrapped("%s", trouble_.empty() ? tr("talk.none").c_str() : trouble_.c_str());
        ImGui::End();
        return;
    }
    const json& states = shown_["states"];

    // the toolbar: a new state
    if (ImGui::Button(tr("talk.new_state").c_str())) {
        new_name_.clear();
        new_words_.clear();
        ImGui::OpenPopup("new_state");
    }
    bool add = false;
    if (ImGui::BeginPopup("new_state")) {
        ImGui::SetNextItemWidth(px(320));
        ImGui::InputTextWithHint("##name", tr("talk.new_name").c_str(), &new_name_);
        ImGui::SetNextItemWidth(px(320));
        ImGui::InputTextWithHint("##words", tr("talk.new_words").c_str(), &new_words_);
        if (ImGui::Button(tr("talk.add").c_str())) {
            add = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    same_line_if_fits(button_width(tr("talk.tidy").c_str()));
    const bool tidy = ImGui::Button(tr("talk.tidy").c_str());
    if (tidy) {
        boxes_.clear();
        shown_["boxes"] = json::object();
    }
    usage_hint(tr("talk.graph_hint").c_str());

    // where the boxes are
    if (boxes_.empty()) {
        std::map<std::string, int> depth;
        std::deque<std::string> next;
        for (const auto& rule : shown_["start"]) {
            const auto name = rule.value("state", std::string());
            if (depth.try_emplace(name, 1).second)
                next.push_back(name);
        }
        while (!next.empty()) {
            const auto name = next.front();
            next.pop_front();
            const json* const one = state(name);
            if (!one)
                continue;
            std::vector<std::string> targets;
            for (const auto& a : one->value("answers", json::array()))
                targets.push_back(a.value("target", std::string()));
            for (const auto& b : one->value("switch", json::array()))
                targets.push_back(b.value("target", std::string()));
            targets.push_back(one->value("continue", std::string()));
            for (const auto& target : targets)
                if (state(target) && depth.try_emplace(target, depth[name] + 1).second)
                    next.push_back(target);
        }
        std::map<int, float> used;
        for (const auto& one : states) {
            const auto name = one.value("name", std::string());
            const int at = depth.contains(name) ? depth[name] : 1;
            boxes_[name] = ImVec2(static_cast<float>(at) * column, used[at]);
            used[at] += height_of(one) + gap;
        }
        for (const auto& [name, at] : shown_["boxes"].items())
            if (boxes_.contains(name) && at.is_array() && at.size() == 2)
                boxes_[name] = ImVec2(at[0].get<float>(), at[1].get<float>());
    }

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    size.x = std::max(size.x, px(50));
    size.y = std::max(size.y, px(120));
    // (The boxes' places are kept in the usual size's points, as the graph file has them.)
    const float by = ui_scale();
    if (frame_state_ && boxes_.contains(state_)) {
        const ImVec2 at = boxes_[state_];
        const ImVec2 now(at.x + scroll_.x, at.y + scroll_.y);
        if (now.x < 0 || now.y < 0 || px(now.x + box_width) > size.x || px(now.y + 120) > size.y)
            scroll_ = ImVec2(size.x / by / 2 - at.x - box_width / 2, size.y / by / 3 - at.y);
    }
    frame_state_ = false;

    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    d->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), colour::back);
    for (float x = std::fmod(px(scroll_.x), px(32)); x < size.x; x += px(32))
        for (float y = std::fmod(px(scroll_.y), px(32)); y < size.y; y += px(32))
            d->AddRectFilled(ImVec2(origin.x + x, origin.y + y),
                             ImVec2(origin.x + x + px(2), origin.y + y + px(2)), colour::raised);
    const auto at_screen = [&](ImVec2 at) {
        return ImVec2(origin.x + px(scroll_.x + at.x), origin.y + px(scroll_.y + at.y));
    };
    const bool hovered = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(
                             origin, ImVec2(origin.x + size.x, origin.y + size.y));
    const ImGuiIO& io = ImGui::GetIO();

    // the lines, under the boxes
    std::vector<pin> pins;
    float low = 0;
    for (const auto& one : states) {
        const auto name = one.value("name", std::string());
        const ImVec2 at = at_screen(boxes_[name]);
        float y =
            at.y + px(title_height + (one.contains("text") ? row_height : 0) + row_height / 2);
        for (const auto& a : one.value("answers", json::array())) {
            pins.push_back({ImVec2(at.x + px(box_width), y), a.value("target", std::string()),
                            a.contains("when")});
            y += px(row_height);
        }
        for (const auto& b : one.value("switch", json::array())) {
            pins.push_back({ImVec2(at.x + px(box_width), y), b.value("target", std::string()),
                            b.contains("when")});
            y += px(row_height);
        }
        low = std::min(low, boxes_[name].y);
    }
    // the box of the start rules
    const ImVec2 start_at = at_screen(ImVec2(0, 0));
    {
        const auto& rules = shown_["start"];
        const float high = title_height + row_height * static_cast<float>(rules.size()) + 8;
        d->AddRectFilled(start_at, ImVec2(start_at.x + px(box_width), start_at.y + px(high)),
                         colour::panel, px(6));
        d->AddRectFilled(start_at,
                         ImVec2(start_at.x + px(box_width), start_at.y + px(title_height)),
                         colour::teal_dark, px(6), ImDrawFlags_RoundCornersTop);
        d->AddText(ImVec2(start_at.x + px(8), start_at.y + px(5)), colour::text,
                   tr("talk.where_it_starts").c_str());
        float y = start_at.y + px(title_height + 4);
        for (const auto& rule : rules) {
            std::string when;
            for (const auto& c : rule.value("when", json::array()))
                when += (when.empty() ? "" : ", ") + c.value("var", std::string()) + " " +
                        c.value("op", std::string()) + " " +
                        (c.contains("value") ? c["value"].dump() : c.value("other", std::string()));
            d->AddText(ImVec2(start_at.x + px(8), y + px(3)), colour::dim,
                       cut(when.empty() ? tr("talk.otherwise") : when, box_width - 24).c_str());
            pins.push_back({ImVec2(start_at.x + px(box_width), y + px(row_height / 2)),
                            rule.value("state", std::string()), false});
            y += px(row_height);
        }
    }
    for (const auto& p : pins) {
        if (!boxes_.contains(p.target))
            continue;
        const ImVec2 to = at_screen(boxes_[p.target]);
        const ImVec2 end(to.x, to.y + px(title_height / 2));
        const float reach = std::max(px(60), std::abs(end.x - p.from.x) / 2);
        d->AddBezierCubic(p.from, ImVec2(p.from.x + reach, p.from.y), ImVec2(end.x - reach, end.y),
                          end,
                          p.target == state_ ? colour::teal
                          : p.conditional    ? faded(colour::amber, .55f)
                                             : faded(colour::dim, .45f),
                          px(p.target == state_ ? 2.5f : 1.5f));
    }

    std::string clicked;
    bool over_box = false;
    for (const auto& one : states) {
        const auto name = one.value("name", std::string());
        const ImVec2 at = at_screen(boxes_[name]);
        const float high = height_of(one);
        const ImVec2 end(at.x + px(box_width), at.y + px(high));
        if (hovered && ImGui::IsMouseHoveringRect(at, end)) {
            over_box = true;
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                clicked = name;
        }
        d->AddRectFilled(at, end, colour::panel, px(6));
        d->AddRectFilled(at, ImVec2(end.x, at.y + px(title_height)),
                         name == state_ ? colour::line : colour::raised, px(6),
                         ImDrawFlags_RoundCornersTop);
        d->AddRectFilled(at, ImVec2(at.x + px(4), at.y + px(title_height)), colour::words, px(2));
        d->AddText(ImVec2(at.x + px(10), at.y + px(5)), colour::text, name.c_str());
        if (one.contains("actions") && !one["actions"].empty()) {
            const auto what = cut(one["actions"][0].get<std::string>(), 110);
            d->AddText(ImVec2(end.x - ImGui::CalcTextSize(what.c_str()).x - px(8), at.y + px(5)),
                       colour::effect, what.c_str());
        }
        if (name == state_)
            d->AddRect(at, end, colour::cream, px(6), px(2));
        float y = at.y + px(title_height + 3);
        if (one.contains("text")) {
            d->AddText(ImVec2(at.x + px(8), y + px(1)), colour::dim,
                       cut((one.contains("speaker") ? one.value("speaker", std::string()) + ": "
                                                    : std::string()) +
                               one.value("text", std::string()),
                           box_width - 16)
                           .c_str());
            y += px(row_height);
        }
        const auto row = [&](const std::string& text, const std::string& target, ImU32 ink) {
            std::string label = text;
            if (target == "$end" || target.empty())
                label += "  " + tr("talk.ends");
            else if (target == "$previous")
                label += "  " + tr("talk.back");
            d->AddText(ImVec2(at.x + px(8), y + px(2)), ink, cut(label, box_width - 20).c_str());
            d->AddCircleFilled(ImVec2(end.x, y + px(row_height / 2 - 3)), px(4), ink);
            y += px(row_height);
        };
        for (const auto& a : one.value("answers", json::array()))
            row(a.contains("from") ? tr("talk.script_row", {a.value("from", std::string())})
                                   : a.value("text", std::string()),
                a.value("target", std::string()),
                a.contains("when") ? colour::amber : colour::text);
        for (const auto& b : one.value("switch", json::array()))
            row(tr(b.contains("when") ? "talk.if" : "talk.otherwise"),
                b.value("target", std::string()), colour::dim);
    }

    // dragging a box, or the whole page
    if (!clicked.empty()) {
        dragged_ = clicked;
        if (clicked != state_)
            select(clicked);
    }
    bool placed = false;
    if (!dragged_.empty()) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4)) {
            boxes_[dragged_].x += io.MouseDelta.x / by;
            boxes_[dragged_].y += io.MouseDelta.y / by;
        }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            const ImVec2 moved = io.MouseClickedPos[0];
            placed = std::hypot(io.MousePos.x - moved.x, io.MousePos.y - moved.y) > 4;
        }
    } else if (hovered && ((!over_box && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2)) ||
                           ImGui::IsMouseDragging(ImGuiMouseButton_Right, 2))) {
        scroll_.x += io.MouseDelta.x / by;
        scroll_.y += io.MouseDelta.y / by;
    }
    if (hovered) {
        scroll_.x += io.MouseWheelH * 48;
        scroll_.y += io.MouseWheel * 48;
    }
    d->PopClipRect();
    // (The canvas takes its room, so that the panel scrolls to it where the rows leave too little.)
    ImGui::Dummy(size);
    ImGui::End();

    if (tidy) {
        // (Where the studio puts them is kept, or the next change would bring the old places back.)
        json all = json::object();
        for (const auto& [name, at] : boxes_)
            all[name] = {static_cast<int>(at.x), static_cast<int>(at.y)};
        change("talk.place", {{"boxes", all}});
    } else if (placed) {
        const std::string name = dragged_;
        const ImVec2 at = boxes_[name];
        dragged_.clear();
        change("talk.place", {{"boxes", {{name, {static_cast<int>(at.x), static_cast<int>(at.y)}}}}});
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        dragged_.clear();
    }
    if (add && change("talk.add_state",
                      {{"state", new_name_}, {"text", new_words_}, {"then", "$end"}})) {
        select(new_name_);
        frame_state_ = true;
    }
}

} // namespace starspeed::studio
