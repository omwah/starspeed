// The window's frame and its panels other than the playlist.

#include "studio/core/strings.h"
#include "studio/window/app.h"
#include "studio/window/encounter_view.h"
#include "studio/window/item_view.h"
#include "studio/window/part_view.h"
#include "studio/window/resource_panel.h"
#include "studio/window/ship_view.h"
#include "studio/window/sound_view.h"
#include "studio/window/system_view.h"
#include "studio/window/talk_view.h"
#include "studio/window/word_view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <system_error>

namespace starspeed::studio {

namespace {

constexpr float top_height = 46, hint_height = 26, button_height = 30;

enum class icon { start, play, pause, loop };

/// A button with a drawn sign, so that no font of signs is needed.
bool sign_button(const char* id, icon what, ImVec2 size, bool on, const char* tip) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(id, size);
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImU32 back = what == icon::play || what == icon::pause ? colour::teal
                       : on                                      ? colour::teal_dark
                       : ImGui::IsItemHovered()                  ? colour::line
                                                                 : colour::control;
    const ImU32 ink = what == icon::play || what == icon::pause ? colour::back
                      : on                                      ? colour::teal
                                                                : colour::text;
    d->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), back, px(5));
    const float x = at.x + size.x / 2, y = at.y + size.y / 2;
    // (The signs are drawn in the usual size's points from the middle.)
    const auto p = [x, y](float dx, float dy) { return ImVec2(x + px(dx), y + px(dy)); };
    if (what == icon::play)
        d->AddTriangleFilled(p(-5, -7), p(7, 0), p(-5, 7), ink);
    else if (what == icon::pause) {
        d->AddRectFilled(p(-6, -7), p(-2, 7), ink);
        d->AddRectFilled(p(2, -7), p(6, 7), ink);
    } else if (what == icon::start) {
        d->AddRectFilled(p(-6, -6), p(-3, 6), ink);
        d->AddTriangleFilled(p(6, -6), p(6, 6), p(-3, 0), ink);
    } else {
        d->PathArcTo(ImVec2(x, y), px(6.5f), 0.5f, 5.6f);
        d->PathStroke(ink, px(2));
        d->AddTriangleFilled(p(2, -4), p(9, -6), p(7, 1), ink);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tip);
    return pressed;
}

/// A heading of the inspector.
void heading(const fonts& font, const char* words) {
    ImGui::Dummy(px(0, 4));
    ImGui::PushFont(font.bold, 0);
    ImGui::TextUnformatted(words);
    ImGui::PopFont();
    ImGui::Separator();
}

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

ImU32 body_colour(const json& body) {
    return body.value("owner", std::string()) == "player" ? colour::ship : colour::craft;
}

/// A row of the browser: a mark in the kind's colour and a name.
bool row(const std::string& label, const std::string& id, ImU32 mark, bool chosen) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::Selectable(("      " + label + "##" + id).c_str(), chosen);
    const float y = at.y + ImGui::GetTextLineHeight() / 2;
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x + px(6), y - px(4)),
                                              ImVec2(at.x + px(14), y + px(4)), mark, px(2));
    return pressed;
}

} // namespace

void app::menu_and_transport() {
    if (ImGui::BeginMainMenuBar()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::teal), "%s",
                           tr("app.name").c_str());
        if (ImGui::BeginMenu(tr("menu.file").c_str())) {
            if (ImGui::MenuItem(tr("menu.save").c_str(), "Ctrl+S", false, on_.pack.unsaved()))
                save();
            if (ImGui::MenuItem(tr("menu.read_again").c_str(), "F5"))
                reload();
            if (ImGui::MenuItem(tr("menu.close").c_str()))
                close_asked();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(tr("menu.edit").c_str())) {
            if (ImGui::MenuItem(tr("button.undo").c_str(), "Ctrl+Z", false, can_undo_))
                undo();
            if (ImGui::MenuItem(tr("button.redo").c_str(), "Ctrl+Y", false, can_redo_))
                redo();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(tr("menu.view").c_str())) {
            if (ImGui::MenuItem(tr("menu.reset_layout").c_str()))
                reset_layout_ = true;
            if (ImGui::BeginMenu(tr("menu.size").c_str())) {
                for (const int one : interface_sizes)
                    if (ImGui::MenuItem(tr("menu.size_percent", {std::to_string(one)}).c_str(),
                                        nullptr, size_ == one))
                        choose_size(one);
                ImGui::Separator();
                if (ImGui::MenuItem(tr("menu.size_larger").c_str(), "Ctrl+Plus", false,
                                    size_ < interface_sizes.back()))
                    choose_size(next_interface_size(size_, 1));
                if (ImGui::MenuItem(tr("menu.size_smaller").c_str(), "Ctrl+Minus", false,
                                    size_ > interface_sizes.front()))
                    choose_size(next_interface_size(size_, -1));
                if (ImGui::MenuItem(tr("menu.size_usual").c_str(), "Ctrl+0"))
                    choose_size(std::nullopt);
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        // the workspaces
        ImGui::SetCursorPosX(
            std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() / 2 - px(150)));
        if (ImGui::MenuItem(tr("workspace.scene").c_str(), nullptr, space_ == workspace::scene))
            show_scene();
        if (ImGui::MenuItem(tr("workspace.talk").c_str(), nullptr, space_ == workspace::talk) &&
            space_ != workspace::talk)
            show_talk();
        if (ImGui::MenuItem(tr("workspace.room").c_str(), nullptr, space_ == workspace::room) &&
            space_ != workspace::room)
            open_room({});
        if (ImGui::MenuItem(tr("workspace.encounter").c_str(), nullptr,
                            space_ == workspace::encounter) &&
            space_ != workspace::encounter)
            open_encounter({});
        if (ImGui::MenuItem(tr("workspace.system").c_str(), nullptr, space_ == workspace::system) &&
            space_ != workspace::system)
            open_system({});
        if (ImGui::MenuItem(tr("workspace.ship").c_str(), nullptr, space_ == workspace::ship) &&
            space_ != workspace::ship)
            open_ships({});
        if (ImGui::MenuItem(tr("workspace.part").c_str(), nullptr, space_ == workspace::part) &&
            space_ != workspace::part)
            open_parts({});
        if (ImGui::MenuItem(tr("workspace.words").c_str(), nullptr, space_ == workspace::words) &&
            space_ != workspace::words)
            open_words({});
        if (ImGui::MenuItem(tr("workspace.sound").c_str(), nullptr, space_ == workspace::sound) &&
            space_ != workspace::sound)
            open_sounds({});
        if (ImGui::MenuItem(tr("workspace.item").c_str(), nullptr, space_ == workspace::item) &&
            space_ != workspace::item)
            open_items({});
        std::string where = pack_name_;
        if (space_ == workspace::talk && !talk_->chosen().empty())
            where += "   dialog/" + talk_->chosen();
        else if (space_ == workspace::room && !room_->room().empty())
            where += "   rooms/" + room_->room();
        else if (space_ == workspace::system && !systems_->shown_name().empty())
            where += "   " + systems_->shown_name();
        else if (space_ == workspace::ship)
            where += "   " + ships_->shown_name();
        else if (space_ == workspace::part)
            where += "   " + parts_->shown_name();
        else if (space_ == workspace::words)
            where += "   " + words_->place();
        else if (space_ == workspace::sound)
            where += "   " + sound_view_->sound();
        else if (space_ == workspace::item)
            where += "   " + items_->shown_name();
        else if (space_ == workspace::encounter && !encounters_->encounter().empty())
            where += "   encounters/" + encounters_->encounter();
        else if (space_ == workspace::scene && !scene_.empty())
            where += "   scenes/3d/" + scene_;
        // (Where it does not fit, its end is shown, and the whole when pointed at.)
        const float space = ImGui::GetWindowWidth() - ImGui::GetCursorPosX() - px(12);
        std::string shown = where;
        std::size_t cut = 0;
        while (cut < where.size() && ImGui::CalcTextSize(shown.c_str()).x > space) {
            do
                ++cut;
            while (cut < where.size() && (static_cast<unsigned char>(where[cut]) & 0xC0) == 0x80);
            shown = "..." + where.substr(cut);
        }
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - ImGui::CalcTextSize(shown.c_str()).x -
                             px(12));
        ImGui::TextUnformatted(shown.c_str());
        if (cut > 0 && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", where.c_str());
        ImGui::EndMainMenuBar();
    }

    const ImGuiViewport* const view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->WorkPos);
    // (As tall as its rows were the last time.)
    ImGui::SetNextWindowSize(ImVec2(view->WorkSize.x, std::max(px(top_height), top_height_)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("##transport", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    const float h = px(button_height);
    const auto words_width = [](const std::string& words) {
        return ImGui::CalcTextSize(words.c_str()).x;
    };
    const bool timed = space_ == workspace::scene;
    const std::string checked = problems_.empty()
                                    ? tr("check.good")
                                    : tr(problems_.size() == 1 ? "check.one" : "check.many",
                                         {std::to_string(problems_.size())});
    const std::string at = tr("transport.moment", {seconds(tick_), std::to_string(tick_),
                                                   std::to_string(timeline_.length)});
    // Where it would not all go on one line, what a tooltip can say is left to one.
    const float undo_redo =
        button_width(tr("button.undo").c_str()) + px(4) + button_width(tr("button.redo").c_str());
    const float on_the_right =
        button_width(tr("button.play_in_game").c_str()) + button_width(tr("button.save").c_str()) +
        px(40) +
        (space_ == workspace::scene ? px(8) + button_width(tr("button.make_video").c_str()) : 0.0f);
    float wide = undo_redo + on_the_right + words_width(checked) + px(32);
    if (timed)
        wide += px(130) + check_width(tr("transport.sound").c_str()) + px(130) + words_width(at) +
                words_width(tr("transport.tempo")) + px(64);
    else if (space_ == workspace::talk)
        wide += words_width(tr("talk.title")) + px(24);
    const bool compact = wide > ImGui::GetContentRegionAvail().x;
    // (The transport and the tempo are the scene's: a talk and a room have neither.)
    ImGui::BeginGroup();
    if (space_ == workspace::talk) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::cream), "%s",
                           tr("talk.title").c_str());
    } else if (timed) {
        if (sign_button("start", icon::start, ImVec2(px(34), h), false,
                        tr("transport.to_start").c_str())) {
            playing_ = false;
            seek(0);
        }
        ImGui::SameLine(0, px(4));
        if (sign_button("play", playing_ ? icon::pause : icon::play, ImVec2(px(50), h), playing_,
                        tr("transport.play").c_str()))
            play_or_pause();
        ImGui::SameLine(0, px(4));
        if (sign_button("loop", icon::loop, ImVec2(px(34), h), loop_, tr("transport.loop").c_str()))
            loop_ = !loop_;
        ImGui::SameLine(0, px(8));
        bool sound = !muted_;
        if (ImGui::Checkbox(compact ? "##sound" : tr("transport.sound").c_str(), &sound))
            muted_ = !sound;
        if (compact && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("transport.sound").c_str());

        // the moment: bar, beat and tick of the beat
        const double beat = ticks_a_second * 60.0 / std::max(beats_a_minute_, 1.0f);
        const auto beats = static_cast<long long>(std::floor(static_cast<double>(tick_) / beat));
        const auto rest = tick_ - std::llround(static_cast<double>(beats) * beat);
        ImGui::PushFont(font.mono, readable(22));
        char moment[64];
        std::snprintf(moment, sizeof moment, "%lld.%lld.%02lld", beats / 4 + 1, beats % 4 + 1,
                      static_cast<long long>(std::max<std::int64_t>(rest, 0)));
        same_line_if_fits(words_width(moment), px(12));
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::cream), "%s", moment);
        ImGui::PopFont();
        if (compact) {
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", at.c_str());
            same_line_if_fits(px(56), px(12));
        } else {
            same_line_if_fits(words_width(at), px(12));
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", at.c_str());
            same_line_if_fits(words_width(tr("transport.tempo")) + ImGui::GetStyle().ItemSpacing.x +
                                  px(56),
                              px(24));
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                               tr("transport.tempo").c_str());
            ImGui::SameLine();
        }
        ImGui::SetNextItemWidth(px(56));
        ImGui::DragFloat("##tempo", &beats_a_minute_, 1, 30, 240, "%.0f");
        // (A timeline scene's tempo is its own, and is changed in it.)
        if (ImGui::IsItemDeactivatedAfterEdit() && !model_.is_null())
            edit("timeline.set", {{"tempo", std::llround(beats_a_minute_)}});
        else if (compact && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("transport.tempo").c_str());
    }
    if (space_ == workspace::talk || timed)
        same_line_if_fits(undo_redo, px(compact ? 8 : 24));
    ImGui::BeginDisabled(!can_undo_);
    if (ImGui::Button(tr("button.undo").c_str(), ImVec2(0, h - px(2))))
        undo();
    ImGui::EndDisabled();
    ImGui::SameLine(0, px(4));
    ImGui::BeginDisabled(!can_redo_);
    if (ImGui::Button(tr("button.redo").c_str(), ImVec2(0, h - px(2))))
        redo();
    ImGui::EndDisabled();
    ImGui::EndGroup();

    // on the right: saving, the checker, the game
    // (Short, the count alone: what the problems are is shown when it is pointed at.)
    const std::string count = !compact            ? checked
                              : problems_.empty() ? std::string()
                                                  : "! " + std::to_string(problems_.size());
    // (On the right of the line where there is room, else at the start of the next.)
    const float right = words_width(count) + on_the_right;
    const float line_ends = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (ImGui::GetItemRectMax().x + px(8) + right <= line_ends)
        ImGui::SameLine(std::max(0.0f, ImGui::GetWindowWidth() - right));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(
        ImGui::ColorConvertU32ToFloat4(problems_.empty() ? colour::sound : colour::amber), "%s",
        count.c_str());
    if (!problems_.empty() && ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        if (compact)
            ImGui::TextUnformatted(checked.c_str());
        for (const auto& one : problems_)
            ImGui::TextUnformatted(one.c_str());
        ImGui::EndTooltip();
    }
    ImGui::SameLine(0, px(compact ? 8 : 16));
    const bool unsaved = on_.pack.unsaved();
    ImGui::BeginDisabled(!unsaved);
    if (unsaved) {
        ImGui::PushStyleColor(ImGuiCol_Button, colour::amber);
        ImGui::PushStyleColor(ImGuiCol_Text, colour::back);
    }
    if (ImGui::Button(tr("button.save").c_str(), ImVec2(0, h - px(2))))
        save();
    if (unsaved)
        ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    ImGui::SameLine(0, px(8));
    const std::string not_played = why_not_played();
    ImGui::BeginDisabled(!not_played.empty());
    ImGui::PushStyleColor(ImGuiCol_Button, colour::cream);
    ImGui::PushStyleColor(ImGuiCol_Text, colour::back);
    if (ImGui::Button(tr("button.play_in_game").c_str(), ImVec2(0, h - px(2)))) {
        if (space_ == workspace::room)
            room_->play_in_game();
        else if (space_ == workspace::encounter)
            encounters_->try_it();
        else if (space_ == workspace::talk)
            talk_->play_in_game();
        else if (space_ == workspace::ship)
            ships_->try_it();
        else
            play_in_game();
    }
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    play_button_ = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
    if (!not_played.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(px(360));
        ImGui::TextUnformatted(not_played.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    if (space_ == workspace::scene) {
        // (A video is of the scene as it is here, changes not yet saved included.)
        ImGui::SameLine(0, px(8));
        ImGui::BeginDisabled(scene_.empty());
        if (ImGui::Button(tr("button.make_video").c_str(), ImVec2(0, h - px(2))))
            make_video();
        ImGui::EndDisabled();
    }
    top_height_ =
        std::max(px(top_height), ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y +
                                     ImGui::GetStyle().WindowPadding.y);
    ImGui::End();
}

std::string app::why_not_played() const {
    switch (space_) {
    case workspace::talk:
        if (talk_->name().empty() || !talk_->why_not_played().empty())
            return talk_->why_not_played();
        break;
    case workspace::room:
        if (room_->room().empty())
            return tr("play.no_room");
        break;
    case workspace::encounter:
        if (encounters_->encounter().empty())
            return tr("play.no_encounter");
        break;
    case workspace::system:
        return tr("play.a_system");
    case workspace::part:
        return tr("play.a_part");
    case workspace::words:
        return tr("play.words");
    case workspace::sound:
        return tr("play.a_sound");
    case workspace::item:
        return tr("play.an_item");
    case workspace::ship:
        // (On a copy with the changes held: nothing needs to be saved.)
        return ships_->why_not_tried();
    default:
        if (scene_.empty())
            return tr("play.no_scene");
    }
    return on_.pack.unsaved() ? tr("play.save_first") : std::string();
}

void app::hint_bar() {
    const ImGuiViewport* const view = ImGui::GetMainViewport();
    std::string hint = hint_;
    std::replace(hint.begin(), hint.end(), '\n', ' ');
    if (hint.empty())
        hint = tr(space_ == workspace::talk        ? "talk.hint.start"
                  : space_ == workspace::room      ? "rooms.hint"
                  : space_ == workspace::encounter ? "encounter.hint"
                  : space_ == workspace::system ? (systems_->showing_bodies() ? "layout.system_hint"
                                                   : systems_->showing_map()  ? "systems.map.hint"
                                                                              : "systems.hint")
                  : space_ == workspace::ship   ? ships_->hint()
                  : space_ == workspace::part   ? "parts.hint"
                  : space_ == workspace::words  ? "all_words.hint"
                  : space_ == workspace::sound  ? "sounds.hint"
                  : space_ == workspace::item   ? "items.hint"
                                                : "hint.start");
    std::string command = last_command_;
    if (command.size() > 90)
        command = command.substr(0, 87) + "...";
    const std::string& last = tr("hint.last_command");

    // (A long message goes on over more lines, and the command goes below it where there is no
    // room beside it: the bar is as tall as they are.)
    const float inner = view->WorkSize.x - 2 * px(12);
    const ImVec2 said = ImGui::CalcTextSize(hint.c_str(), nullptr, false, inner);
    float last_width = 0, command_width = 0, command_height = 0;
    if (!command.empty()) {
        ImGui::PushFont(font.mono, readable(13));
        const ImVec2 size = ImGui::CalcTextSize(command.c_str(), nullptr, false, inner);
        command_width = size.x;
        command_height = size.y;
        last_width = ImGui::CalcTextSize(last.c_str()).x;
        ImGui::PopFont();
    }
    const bool beside = !command.empty() && said.y < 1.5f * ImGui::GetTextLineHeight() &&
                        said.x + last_width + command_width + px(36) <= inner;
    const float below =
        command.empty() || beside ? 0 : command_height + ImGui::GetStyle().ItemSpacing.y;
    hint_height_ = std::min(std::max(px(hint_height), said.y + below + 2 * px(3) + px(2)),
                            view->WorkSize.y / 3);

    ImGui::SetNextWindowPos(
        ImVec2(view->WorkPos.x, view->WorkPos.y + view->WorkSize.y - hint_height_));
    ImGui::SetNextWindowSize(ImVec2(view->WorkSize.x, hint_height_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, px(8, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, px(12, 3));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, colour::back);
    ImGui::Begin("##hint", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    ImGui::PushStyleColor(ImGuiCol_Text, hint_bad_ ? colour::bad : colour::text);
    ImGui::TextWrapped("%s", hint.c_str());
    ImGui::PopStyleColor();
    if (!command.empty()) {
        ImGui::PushFont(font.mono, readable(13));
        if (beside)
            ImGui::SameLine(ImGui::GetWindowWidth() - command_width - last_width - px(24));
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::faint), "%s", last.c_str());
        if (beside)
            ImGui::SameLine(ImGui::GetWindowWidth() - command_width - px(12));
        else
            same_line_if_fits(command_width);
        ImGui::PushStyleColor(ImGuiCol_Text, colour::teal);
        ImGui::TextWrapped("%s", command.c_str());
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
    ImGui::End();
}

void app::arrange_scene(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(264, size.x) / size.x, nullptr, &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .44f, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(332, size.x) / (size.x - panel_px(264, size.x)), nullptr,
        &middle);
    resource_panel::dock(left, workspace::scene, "contents");
    ImGui::DockBuilderDockWindow(panel("playlist").c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("inspector").c_str(), right);
    ImGui::DockBuilderDockWindow(panel("preview").c_str(), middle);
}

namespace {

/// The dockspaces' names, in the order of `workspace`; the last is the Encounter workspace's in a
/// window too narrow for its panels beside each other.
constexpr const char* dock_names[] = {"dock_scene_2",
                                      "dock_talk_2",
                                      "dock_room_2",
                                      "dock_encounter_3",
                                      "dock_system_3",
                                      "dock_ship_3",
                                      "dock_part_2",
                                      "dock_words_2",
                                      "dock_sound_2",
                                      "dock_item_2",
                                      "dock_encounter_3_narrow"};

void widen(ImGuiDockNode* node, float by) {
    for (ImGuiDockNode* const child : node->ChildNodes)
        if (child) {
            // (The middle takes what the others leave, whatever it says.)
            if (!child->IsCentralNode())
                child->SizeRef.x = std::floor(child->SizeRef.x * by);
            widen(child, by);
        }
}

} // namespace

void app::widen_panels(float by) const {
    for (const ImGuiID space : dock_spaces_)
        if (ImGuiDockNode* const node = space ? ImGui::DockBuilderGetNode(space) : nullptr)
            widen(node, by);
}

void app::dock() {
    const ImGuiViewport* const view = ImGui::GetMainViewport();
    const ImVec2 at(view->WorkPos.x, view->WorkPos.y + top_height_);
    const ImVec2 size(view->WorkSize.x, view->WorkSize.y - top_height_ - hint_height_);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, px(4, 2));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, colour::back);
    ImGui::Begin("##host", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    // (In the order of `workspace`.)
    static_assert(std::size(dock_names) == std::tuple_size_v<decltype(dock_spaces_)>);
    std::ranges::transform(dock_names, dock_spaces_.begin(),
                           [](const char* name) { return ImGui::GetID(name); });
    narrow_ = space_ == workspace::encounter && encounter_view::narrow(size);
    const ImGuiID space =
        narrow_ ? dock_spaces_.back() : dock_spaces_[static_cast<std::size_t>(space_)];
    // (The other workspaces' arrangements are kept while they are not shown. One not made yet is
    // left alone: keeping it would make it empty, and its panels would then float.)
    for (const ImGuiID other : dock_spaces_)
        if (other != space && ImGui::DockBuilderGetNode(other))
            ImGui::DockSpace(other, ImVec2(0, 0), ImGuiDockNodeFlags_KeepAliveOnly);
    // (A layout the player arranged is kept; else, and when asked, the first one is made.)
    if (reset_layout_ || !ImGui::DockBuilderGetNode(space)) {
        reset_layout_ = false;
        ImGui::DockBuilderRemoveNode(space);
        ImGui::DockBuilderAddNode(space, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(space, size);
        if (space_ == workspace::talk)
            talk_view::arrange(space, size);
        else if (space_ == workspace::room)
            room_view::arrange(space, size);
        else if (space_ == workspace::encounter)
            encounters_->arrange(space, size, narrow_);
        else if (space_ == workspace::system)
            system_view::arrange(space, size);
        else if (space_ == workspace::ship)
            ship_view::arrange(space, size);
        else if (space_ == workspace::part)
            part_view::arrange(space, size);
        else if (space_ == workspace::words)
            word_view::arrange(space, size);
        else if (space_ == workspace::sound)
            sound_view::arrange(space, size);
        else if (space_ == workspace::item)
            item_view::arrange(space, size);
        else
            arrange_scene(space, size);
        ImGui::DockBuilderFinish(space);
    }
    if (space_ == workspace::encounter && !narrow_)
        encounters_->keep_shares(space, size);
    ImGui::DockSpace(space, ImVec2(0, 0), ImGuiDockNodeFlags_NoWindowMenuButton);
    ImGui::End();
}

/// What the scene shown has, below the browser.
void app::scene_contents() {
    ImGui::Begin(panel("contents").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::BeginDisabled(on_.pack.unsaved());
    if (ImGui::Button(tr("browser.new_timeline").c_str(), ImVec2(-1, 0))) {
        naming_ = true;
        new_name_.clear();
        copy_set_ = !scene_.empty();
    }
    ImGui::EndDisabled();
    const auto section = [this](const char* key, std::size_t count) {
        ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        ImGui::PushFont(font.bold, 0);
        const bool shown = ImGui::TreeNodeEx(
            key, ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth,
            "%s  (%zu)", tr(key).c_str(), count);
        ImGui::PopFont();
        return shown;
    };
    if (set_.is_object()) {
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##find", tr("browser.find_here").c_str(), &find_here_);
        json bodies = json::array(), cameras = json::object();
        for (const auto& body : set_.value("bodies", json::array()))
            if (matches(body.value("id", std::string()), find_here_) ||
                matches(body.value("model", std::string()), find_here_))
                bodies.push_back(body);
        for (const auto whole = set_.value("cameras", json::object());
             const auto& [id, camera] : whole.items())
            if (matches(id, find_here_))
                cameras[id] = camera;
        if (bodies.empty() && cameras.empty() && !find_here_.empty())
            dim(tr("assets.none_found"));
        if (section("browser.bodies", bodies.size()))
            for (const auto& body : bodies) {
                const auto id = body.value("id", std::string());
                if (row(id + "   " + body.value("model", std::string()), "body" + id,
                        body_colour(body),
                        chosen_.what == selection::kind::body && chosen_.name == id))
                    chosen_ = {selection::kind::body, id};
            }
        if (section("browser.cameras", cameras.size()))
            for (const auto& [id, camera] : cameras.items())
                if (row(id, "camera" + id, colour::camera,
                        chosen_.what == selection::kind::camera && chosen_.name == id))
                    chosen_ = {selection::kind::camera, id};
    }
    ImGui::End();
}

void app::preview() {
    // (A scrollbar only where its rows leave the picture too little room.)
    ImGui::Begin(panel("preview").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    if (!scene_.empty()) {
        ImGui::AlignTextToFramePadding();
        // (With a movement of the camera chosen: its path from outside, or the scene's cameras.)
        if (chosen_.what == selection::kind::clip && !model_.is_null() &&
            (path_shown() || !path_view_.on)) {
            ImGui::Checkbox(tr(path_shown() && path_shown()->value("kind", std::string()) == "move"
                                   ? "preview.outside_ship"
                                   : "preview.outside")
                                .c_str(),
                            &path_view_.on);
        } else if (lights_shown()) {
            ImGui::Checkbox(tr("lights.around").c_str(), &lights_.around);
        } else {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                               tr("preview.own_cameras").c_str());
        }
        if ((path_shown() && path_view_.on) || (lights_shown() && lights_.around)) {
            same_line_if_fits(button_width(tr("encounter.fit").c_str()));
            if (ImGui::Button(tr("encounter.fit").c_str()))
                show_all_outside();
        }
        lights_choice();
        // (The ways a timeline scene says it is played can be picked beside the field.)
        const json ways =
            model_.is_null() ? json::array() : model_.value("walk_args", json::array());
        const float arrow = ways.empty() ? 0 : ImGui::GetFrameHeight() + px(4);
        same_line_if_fits(ImGui::CalcTextSize(tr("preview.given").c_str()).x + px(128) + arrow,
                          px(20));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                           tr("preview.given").c_str());
        ImGui::SameLine();
        // (In a narrow panel the field gives way, so that the arrow beside it is in reach.)
        const float line = ImGui::GetContentRegionAvail().x - arrow;
        ImGui::SetNextItemWidth(
            std::max(px(40), std::min(std::max(px(120), line - px(260)), line)));
        std::string typed = given_;
        if (ImGui::InputTextWithHint("##given", tr("preview.given_hint").c_str(), &typed,
                                     ImGuiInputTextFlags_EnterReturnsTrue)) {
            given_ = typed;
            read_scene();
        }
        if (!ways.empty()) {
            ImGui::SameLine(0, px(4));
            if (ImGui::BeginCombo("##ways", nullptr, ImGuiComboFlags_NoPreview)) {
                std::string chosen;
                for (const auto& way : ways) {
                    std::string words;
                    for (const auto& [name, value] : way.items())
                        words += (words.empty() ? "" : ", ") + name + " = " +
                                 (value.is_string() ? value.get<std::string>() : value.dump());
                    if (ImGui::Selectable(words.c_str())) {
                        // (What else is given, such as the system, is kept.)
                        json now = json::parse(given_, nullptr, false);
                        if (!now.is_object())
                            now = json::object();
                        now.update(way);
                        chosen = now.dump();
                    }
                }
                ImGui::EndCombo();
                if (!chosen.empty()) {
                    given_ = chosen;
                    read_scene();
                }
            }
        }
        same_line_if_fits(ImGui::CalcTextSize(tr("preview.answers").c_str()).x + px(88), px(20));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                           tr("preview.answers").c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        std::string answers = answers_;
        if (ImGui::InputTextWithHint("##answers", tr("preview.answers_hint").c_str(), &answers,
                                     ImGuiInputTextFlags_EnterReturnsTrue)) {
            answers_ = answers;
            read_scene();
        }
    }
    refresh_picture();
    ImVec2 room = ImGui::GetContentRegionAvail();
    room.y = std::max(room.y, px(120));
    if (!stage_trouble_.empty() || scene_.empty()) {
        dim(scene_.empty() ? tr("preview.no_scene") : stage_trouble_);
    } else if (picture_.held && room.x > 0 && room.y > 0) {
        const float scale = std::min(room.x / static_cast<float>(picture_.width),
                                     room.y / static_cast<float>(picture_.height));
        const ImVec2 size(std::floor(static_cast<float>(picture_.width) * scale),
                          std::floor(static_cast<float>(picture_.height) * scale));
        const ImVec2 cursor = ImGui::GetCursorPos();
        ImGui::SetCursorPos(
            ImVec2(cursor.x + (room.x - size.x) / 2, cursor.y + (room.y - size.y) / 2));
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Image(reinterpret_cast<ImTextureID>(picture_.held), size);
        if (stage_ && lights_shown())
            lights_over_preview(at, size);
        else if (stage_ && stage_->looking_from())
            camera_over_preview(at, size);
    }
    ImGui::End();
}

void app::inspector() {
    ImGui::Begin(panel("inspector").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (resources_->inspecting()) {
        resources_->inspector();
        ImGui::End();
        return;
    }
    const auto title = [this](ImU32 mark, const std::string& name, const std::string& sub) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float tall = ImGui::GetTextLineHeight() * 2 + px(6);
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x, at.y + px(3)),
                                                  ImVec2(at.x + px(4), at.y + tall), mark, px(2));
        ImGui::Indent(px(12));
        ImGui::PushFont(font.bold, 17);
        ImGui::TextUnformatted(name.c_str());
        ImGui::PopFont();
        dim(sub);
        ImGui::Unindent(px(12));
        ImGui::Dummy(px(0, 4));
    };

    // One value of the set file, at `at`: a field that writes it with `set.set` when left.
    bool wrote = false;
    const std::string file = "scenes/3d/" + scene_ + ".json";
    const auto write = [&](const std::string& at, const json& value) {
        if (run("set.set", {{"file", file}, {"at", at}, {"value", value}}))
            wrote = true;
    };
    const auto field = [&](const auto& self, const std::string& key, const json& value,
                           const std::string& at) -> void {
        ImGui::PushID(at.c_str());
        if (value.is_object()) {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", key.c_str());
            ImGui::Indent(px(14));
            for (const auto& [inner, held] : value.items())
                self(self, inner, held, at + "/" + inner);
            ImGui::Unindent(px(14));
            ImGui::PopID();
            return;
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", key.c_str());
        ImGui::SameLine(px(112));
        ImGui::SetNextItemWidth(-1);
        // (A field keeps what is typed in it until it is left; the file is written then.)
        static json editing;
        static std::string editing_at;
        const bool held_here = editing_at == file + at;
        json now = held_here ? editing : value;
        bool touched = false;
        if (now.is_boolean()) {
            bool on = now.get<bool>();
            // (A click is the whole edit: written once, with no value held until it is left.)
            if (ImGui::Checkbox("##v", &on))
                write(at, on);
            ImGui::PopID();
            return;
        } else if (now.is_number_integer()) {
            auto number = now.get<std::int64_t>();
            if (ImGui::DragScalar("##v", ImGuiDataType_S64, &number, 1.0f))
                now = number, touched = true;
        } else if (now.is_number()) {
            double number = now.get<double>();
            if (ImGui::DragScalar("##v", ImGuiDataType_Double, &number, 0.1f, nullptr, nullptr,
                                  "%.3f"))
                now = number, touched = true;
        } else if (now.is_string()) {
            std::string text = now.get<std::string>();
            const bool model = key == "model" && at.starts_with("bodies/");
            if (model)
                ImGui::SetNextItemWidth(std::max(
                    ImGui::GetContentRegionAvail().x - button_width("...") - px(4), px(60)));
            if (ImGui::InputText("##v", &text))
                now = text, touched = true;
            // (A model is also chosen in the browser, or dragged here from it.)
            if (model) {
                const bool edited = ImGui::IsItemDeactivatedAfterEdit(),
                           entered = ImGui::IsItemActivated();
                if (const auto let_go = resources_->dropped_here("model")) {
                    write(at, let_go->name);
                    ImGui::PopID();
                    return;
                }
                ImGui::SameLine(0, px(4));
                if (ImGui::Button("..."))
                    resources_->pick(
                        key, {"model"}, text,
                        [this, file, at](const resource& r) {
                            if (run("set.set", {{"file", file}, {"at", at}, {"value", r.name}})) {
                                const auto command = last_command_;
                                changed();
                                last_command_ = command;
                                can_undo_ = true;
                                hint_ = tr("hint.changed");
                            }
                        },
                        [this, scene = scene_, body = chosen_.name, text] {
                            if (space_ != workspace::scene || scene_ != scene ||
                                chosen_.what != selection::kind::body || chosen_.name != body)
                                return false;
                            const json bodies = set_.value("bodies", json::array());
                            return std::ranges::any_of(bodies, [&](const json& one) {
                                return one.value("id", std::string()) == body &&
                                       one.value("model", std::string()) == text;
                            });
                        });
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", tr("assets.pick_model").c_str());
                if (touched || entered) {
                    editing = now;
                    editing_at = file + at;
                }
                if (edited && editing_at == file + at) {
                    write(at, editing);
                    editing_at.clear();
                }
                ImGui::PopID();
                return;
            }
        } else if (now.is_array() && !now.empty() && now.size() <= 4 &&
                   std::all_of(now.begin(), now.end(),
                               [](const json& n) { return n.is_number_integer(); })) {
            std::int64_t numbers[4]{};
            for (std::size_t i = 0; i < now.size(); ++i)
                numbers[i] = now[i].get<std::int64_t>();
            if (ImGui::DragScalarN("##v", ImGuiDataType_S64, numbers, static_cast<int>(now.size()),
                                   10.0f)) {
                for (std::size_t i = 0; i < now.size(); ++i)
                    now[i] = numbers[i];
                touched = true;
            }
        } else {
            dim(now.dump());
        }
        if (touched || ImGui::IsItemActivated()) {
            editing = now;
            editing_at = file + at;
        }
        if (ImGui::IsItemDeactivatedAfterEdit() && editing_at == file + at) {
            write(at, editing);
            editing_at.clear();
        } else if (ImGui::IsItemDeactivated() && editing_at == file + at) {
            editing_at.clear();
        }
        ImGui::PopID();
    };

    const json* member = nullptr;
    json held;
    if (chosen_.what == selection::kind::body && set_.is_object()) {
        for (const auto& body : set_.value("bodies", json::array()))
            if (body.value("id", std::string()) == chosen_.name)
                held = body, member = &held;
    } else if (chosen_.what == selection::kind::camera && set_.is_object()) {
        const json cameras = set_.value("cameras", json::object());
        if (cameras.contains(chosen_.name))
            held = cameras[chosen_.name], member = &held;
    }

    if (chosen_.what == selection::kind::clip && !model_.is_null()) {
        clip_inspector();
    } else if (member) {
        const bool camera = chosen_.what == selection::kind::camera;
        title(camera ? colour::camera : body_colour(*member), chosen_.name,
              tr(camera ? "inspector.camera_of" : "inspector.body_of", {scene_}));
        const std::string at = (camera ? "cameras/" : "bodies/") + chosen_.name;
        for (const auto& [key, value] : member->items())
            if (key != "id")
                field(field, key, value, at + "/" + key);
        ImGui::Dummy(px(0, 6));
        dim(tr("inspector.held"));
        if (!camera && !wrote) {
            lights_inspector();
            emitters_inspector();
        }
    } else if (chosen_.what == selection::kind::call && chosen_.track < timeline_.tracks.size() &&
               chosen_.item < timeline_.tracks[chosen_.track].items.size()) {
        const auto& track = timeline_.tracks[chosen_.track];
        const auto& item = track.items[chosen_.item];
        const ImU32 mark = track.kind == track_kind::camera   ? colour::camera
                           : track.kind == track_kind::sound  ? colour::sound
                           : track.kind == track_kind::effect ? colour::effect
                           : track.kind == track_kind::words  ? colour::words
                           : track.kind == track_kind::screen ? colour::screen
                                                              : colour::craft;
        title(mark, item.label, track_name(track));
        ImGui::TextUnformatted(
            tr("inspector.from_tick", {std::to_string(item.tick), seconds(item.tick)}).c_str());
        if (item.end > item.tick)
            ImGui::TextUnformatted(
                tr("inspector.to_tick", {std::to_string(item.end), seconds(item.end)}).c_str());
        heading(font, tr("inspector.the_call").c_str());
        dim(item.call);
        ImGui::Dummy(px(0, 6));
        dim(tr("inspector.read_only"));
    } else if (!scene_.empty()) {
        title(colour::screen, scene_, tr("inspector.scene").c_str());
        for (const auto& one : scenes_) {
            if (one.name != scene_)
                continue;
            heading(font, tr("inspector.its_script").c_str());
            if (one.script.empty())
                dim(tr("inspector.no_script"));
            else {
                dim(one.script);
                dim(tr(one.script_is == "studio" ? "inspector.script_studio"
                                                 : "inspector.script_hand"));
            }
        }
        heading(font, tr("inspector.its_set").c_str());
        dim(file);
        if (set_.is_object()) {
            for (const auto& [key, value] : set_.items())
                if (key != "bodies" && key != "cameras" && key != "format" && key != "light")
                    field(field, key, value, key);
        } else {
            dim(set_trouble_.empty() ? tr("inspector.no_set") : set_trouble_);
        }
        if (set_.is_object() && !wrote)
            strengths_inspector();
    }
    ImGui::End();
    if (wrote) {
        const auto command = last_command_;
        changed();
        last_command_ = command;
        can_undo_ = true;
        hint_ = tr("hint.changed");
    }
}

void app::close_question() {
    if (asking_)
        ImGui::OpenPopup("###close");
    const ImVec2 middle = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(middle, ImGuiCond_Appearing, ImVec2(.5f, .5f));
    if (!ImGui::BeginPopupModal(
            (tr(video_.making() ? "close.video_title" : "close.title") + "###close").c_str(),
            nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    // (A video being made is asked about first: closing would give it up.)
    if (video_.making()) {
        ImGui::TextUnformatted(tr("close.video").c_str());
        if (ImGui::Button(tr("close.give_up_video").c_str())) {
            video_.give_up();
            if (!on_.pack.unsaved()) {
                asking_ = false;
                open_ = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("close.stay").c_str())) {
            asking_ = false;
            video_.show_again();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return;
    }
    ImGui::TextUnformatted(tr("close.words").c_str());
    const auto done = [this](bool close) {
        asking_ = false;
        open_ = !close;
        ImGui::CloseCurrentPopup();
    };
    if (ImGui::Button(tr("close.save").c_str())) {
        save();
        done(!on_.pack.unsaved());
    }
    same_line_if_fits(button_width(tr("close.discard").c_str()));
    if (ImGui::Button(tr("close.discard").c_str())) {
        run("discard", json::object());
        done(true);
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("close.stay").c_str()))
        done(false);
    ImGui::EndPopup();
}

} // namespace starspeed::studio
