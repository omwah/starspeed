// The playlist: what the scene does, track by track, on a ruler of bars. For a scene that is no
// timeline of the studio's it is read only (the timeline's own playlist is editor.cpp).

#include "studio/window/app.h"
#include "studio/window/resource_panel.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui_internal.h>

namespace starspeed::studio {

namespace {

// (In the usual size's points.)
constexpr float usual_names_width = 190, usual_ruler_height = 30, usual_row_height = 34;

ImU32 colour_of(const timeline_track& track, const json& set) {
    switch (track.kind) {
    case track_kind::camera:
        return colour::camera;
    case track_kind::sound:
        return colour::sound;
    case track_kind::effect:
        return colour::effect;
    case track_kind::words:
        return colour::words;
    case track_kind::screen:
        return colour::screen;
    case track_kind::body:
        break;
    }
    if (set.is_object())
        for (const auto& body : set.value("bodies", json::array()))
            if (body.value("id", std::string()) == track.name &&
                body.value("owner", std::string()) == "player")
                return colour::ship;
    return colour::craft;
}

} // namespace

void app::playlist() {
    ImGui::Begin(panel("playlist").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    playlist_rows_.clear();
    // (A scene that is no timeline of the studio's takes nothing: that is said.)
    if (const ImVec2 at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
        model_.is_null() && resources_->dragged() &&
        ImGui::BeginDragDropTargetCustom(ImRect(at, ImVec2(at.x + size.x, at.y + size.y)),
                                         ImGui::GetID("drop"))) {
        ImGui::SetTooltip("%s", tr("assets.drop.read_only").c_str());
        if (ImGui::AcceptDragDropPayload(resource_payload))
            tell(tr("assets.drop.read_only"));
        ImGui::EndDragDropTarget();
    }
    const float names_width = px(usual_names_width), ruler_height = px(usual_ruler_height),
                row_height = px(usual_row_height);
    if (!model_.is_null() && timeline_trouble_.empty()) {
        timeline_playlist();
        ImGui::End();
        return;
    }
    if (!timeline_trouble_.empty()) {
        ImGui::TextWrapped("%s", tr("playlist.no_timeline", {timeline_trouble_}).c_str());
        ImGui::End();
        return;
    }
    if (timeline_.length <= 0) {
        ImGui::End();
        return;
    }
    ImGui::TextColored(
        ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
        tr("playlist.header", {seconds(timeline_.length, 1),
                               timeline_.ends ? std::string() : tr("playlist.still_playing")})
            .c_str());

    ImGui::BeginChild("tracks", ImVec2(0, std::max(ImGui::GetContentRegionAvail().y, px(100))),
                      ImGuiChildFlags_None,
                      ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const float view = ImGui::GetContentRegionAvail().x - names_width - px(24);
    const float fitted = std::max(view, px(100)) / static_cast<float>(timeline_.length);
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsWindowHovered() && io.MouseWheel != 0) {
        if (io.KeyCtrl)
            zoom_ = std::clamp((zoom_ > 0 ? zoom_ : fitted) * std::pow(1.2f, io.MouseWheel), fitted,
                               std::max(px(20), fitted));
        else if (io.KeyShift)
            ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseWheel * px(80));
        else
            ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseWheel * row_height);
    }
    const float scale = zoom_ > 0 ? zoom_ : fitted;
    const float width = names_width + static_cast<float>(timeline_.length) * scale + px(24);
    const float height =
        ruler_height + row_height * static_cast<float>(timeline_.tracks.size()) + px(4);

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float scroll_x = ImGui::GetScrollX(), scroll_y = ImGui::GetScrollY();
    ImGui::InvisibleButton("area",
                           ImVec2(width, std::max(height, ImGui::GetContentRegionAvail().y)));
    const bool hovered = ImGui::IsItemHovered(), dragged = ImGui::IsItemActive();
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 corner = ImGui::GetWindowPos();
    const float bottom = corner.y + ImGui::GetWindowHeight();
    const float right = corner.x + ImGui::GetWindowWidth();
    const float grid_left = origin.x + scroll_x + names_width; // (the names stay as it scrolls)
    const auto x_of = [&](std::int64_t tick) {
        return origin.x + names_width + static_cast<float>(tick) * scale;
    };
    const float top = origin.y + scroll_y;

    d->PushClipRect(ImVec2(grid_left, top), ImVec2(right, bottom), true);
    d->AddRectFilled(ImVec2(grid_left, top), ImVec2(right, bottom), colour::back);
    d->AddRectFilled(ImVec2(grid_left, top), ImVec2(right, top + ruler_height), colour::panel);
    // beats and bars
    const double beat = ticks_a_second * 60.0 / std::max(beats_a_minute_, 1.0f);
    const bool beats_shown = beat * scale >= px(6);
    for (int b = 0; static_cast<double>(b) * beat <= static_cast<double>(timeline_.length); ++b) {
        const bool bar = b % 4 == 0;
        if (!bar && !beats_shown)
            continue;
        const float x = x_of(std::llround(b * beat));
        d->AddLine(ImVec2(x, top + (bar ? px(4) : ruler_height - px(8))), ImVec2(x, bottom),
                   bar ? colour::line : colour::raised);
        if (bar && (beat * 4 * scale >= px(28) || b % 16 == 0)) {
            char number[16];
            std::snprintf(number, sizeof number, "%d", b / 4 + 1);
            d->AddText(ImVec2(x + px(5), top + px(6)), colour::text, number);
        }
    }
    d->AddRectFilled(ImVec2(x_of(timeline_.length), top + ruler_height), ImVec2(right, bottom),
                     faded(colour::panel, .7f));

    bool on_item = false;
    for (std::size_t t = 0; t < timeline_.tracks.size(); ++t) {
        const auto& track = timeline_.tracks[t];
        const float y = origin.y + ruler_height + row_height * static_cast<float>(t);
        const ImU32 mark = colour_of(track, set_);
        d->PushClipRect(ImVec2(grid_left, top + ruler_height), ImVec2(right, bottom), true);
        d->AddLine(ImVec2(grid_left, y + row_height), ImVec2(right, y + row_height),
                   colour::raised);
        for (std::size_t i = 0; i < track.items.size(); ++i) {
            const auto& item = track.items[i];
            const float a = x_of(item.tick);
            const bool moment = item.end <= item.tick;
            const float b = moment ? a + px(9) : std::max(x_of(item.end), a + px(4));
            const bool chosen =
                chosen_.what == selection::kind::call && chosen_.track == t && chosen_.item == i;
            const bool under = hovered && io.MousePos.x >= a - (moment ? hit(5) : 0) &&
                               io.MousePos.x < b && io.MousePos.y >= y + px(3) &&
                               io.MousePos.y < y + row_height - px(3) &&
                               io.MousePos.y > top + ruler_height && io.MousePos.x > grid_left;
            if (moment) {
                const ImVec2 c(a, y + row_height / 2);
                d->AddQuadFilled(ImVec2(c.x, c.y - px(6)), ImVec2(c.x + px(6), c.y),
                                 ImVec2(c.x, c.y + px(6)), ImVec2(c.x - px(6), c.y),
                                 chosen ? colour::cream : mark);
            } else {
                d->AddRectFilled(ImVec2(a + 1, y + px(3)), ImVec2(b - 1, y + row_height - px(3)),
                                 faded(mark, under ? .42f : .28f), px(4));
                d->AddRectFilled(ImVec2(a + 1, y + px(3)),
                                 ImVec2(a + px(4), y + row_height - px(3)), mark, px(2));
                if (chosen)
                    d->AddRect(ImVec2(a + 1, y + px(2)), ImVec2(b - 1, y + row_height - px(2)),
                               colour::cream, px(4), px(2));
            }
            // a name, where there is room before the next
            const float next = i + 1 < track.items.size() ? x_of(track.items[i + 1].tick) : right;
            const float room = (moment ? next : std::min(b, next)) - a - px(12);
            if (room > px(18)) {
                const ImVec4 clip(a, y, a + px(8) + room, y + row_height);
                d->AddText(nullptr, 0, ImVec2(a + px(9), y + px(9)), colour::text,
                           item.label.c_str(), nullptr, 0, &clip);
            }
            if (under) {
                on_item = true;
                ImGui::SetTooltip(
                    "%s", tr("playlist.tick_call", {std::to_string(item.tick), item.call}).c_str());
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    chosen_ = {selection::kind::call, {}, t, i};
                    playing_ = false;
                    seek(item.tick);
                }
            }
        }
        d->PopClipRect();
    }

    // the moment shown
    const float head = x_of(tick_);
    d->AddLine(ImVec2(head, top + px(4)), ImVec2(head, bottom), colour::cream, px(2));
    d->AddTriangleFilled(ImVec2(head - px(7), top + px(2)), ImVec2(head + px(7), top + px(2)),
                         ImVec2(head, top + px(14)), colour::cream);
    d->PopClipRect();

    // the names
    d->PushClipRect(ImVec2(corner.x, top), ImVec2(right, bottom), true);
    d->AddRectFilled(ImVec2(origin.x + scroll_x, top), ImVec2(grid_left, bottom), colour::panel);
    d->AddText(ImVec2(origin.x + scroll_x + px(12), top + px(6)), colour::dim,
               tr("playlist.tracks").c_str());
    d->PushClipRect(ImVec2(corner.x, top + ruler_height), ImVec2(grid_left, bottom), true);
    for (std::size_t t = 0; t < timeline_.tracks.size(); ++t) {
        const auto& track = timeline_.tracks[t];
        const float y = origin.y + ruler_height + row_height * static_cast<float>(t);
        d->AddRectFilled(ImVec2(origin.x + scroll_x, y + 1),
                         ImVec2(grid_left - px(2), y + row_height - 1), colour::raised);
        d->AddRectFilled(ImVec2(origin.x + scroll_x, y + 1),
                         ImVec2(origin.x + scroll_x + px(4), y + row_height - 1),
                         colour_of(track, set_));
        d->AddText(font.bold, px(readable(15)), ImVec2(origin.x + scroll_x + px(14), y + px(8)),
                   colour::text, track_name(track).c_str());
    }
    d->PopClipRect();
    d->PopClipRect();

    // dragging on the ruler, or on an empty place, moves the moment
    if (dragged && !on_item && io.MouseClickedPos[0].x >= grid_left) {
        playing_ = false;
        seek(std::llround((io.MousePos.x - origin.x - names_width) / scale));
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace starspeed::studio
