// The window's frame and its panels other than the playlist.

#include "studio/window/app.h"
#include "studio/window/encounter_view.h"
#include "studio/window/strings.h"
#include "studio/window/talk_view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <system_error>

namespace starspeed::studio {

namespace {

constexpr float top_height = 46, hint_height = 26;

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
    d->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), back, 5);
    const float x = at.x + size.x / 2, y = at.y + size.y / 2;
    if (what == icon::play)
        d->AddTriangleFilled(ImVec2(x - 5, y - 7), ImVec2(x + 7, y), ImVec2(x - 5, y + 7), ink);
    else if (what == icon::pause) {
        d->AddRectFilled(ImVec2(x - 6, y - 7), ImVec2(x - 2, y + 7), ink);
        d->AddRectFilled(ImVec2(x + 2, y - 7), ImVec2(x + 6, y + 7), ink);
    } else if (what == icon::start) {
        d->AddRectFilled(ImVec2(x - 6, y - 6), ImVec2(x - 3, y + 6), ink);
        d->AddTriangleFilled(ImVec2(x + 6, y - 6), ImVec2(x + 6, y + 6), ImVec2(x - 3, y), ink);
    } else {
        d->PathArcTo(ImVec2(x, y), 6.5f, 0.5f, 5.6f);
        d->PathStroke(ink, 2.0f);
        d->AddTriangleFilled(ImVec2(x + 2, y - 4), ImVec2(x + 9, y - 6), ImVec2(x + 7, y + 1), ink);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tip);
    return pressed;
}

/// A heading of the inspector.
void heading(const fonts& font, const char* words) {
    ImGui::Dummy(ImVec2(0, 4));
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

bool matches(const std::string& name, const std::string& find) {
    return find.empty() ||
           std::search(name.begin(), name.end(), find.begin(), find.end(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) ==
                      std::tolower(static_cast<unsigned char>(b));
           }) != name.end();
}

std::string leaf(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

ImU32 body_colour(const json& body) {
    return body.value("owner", std::string()) == "player" ? colour::ship : colour::craft;
}

/// A row of the browser: a mark in the kind's colour and a name.
bool row(const std::string& label, const std::string& id, ImU32 mark, bool chosen) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::Selectable(("      " + label + "##" + id).c_str(), chosen);
    const float y = at.y + ImGui::GetTextLineHeight() / 2;
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x + 6, y - 4), ImVec2(at.x + 14, y + 4),
                                              mark, 2);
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
            ImGui::EndMenu();
        }
        // the workspaces
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() / 2 - 150));
        if (ImGui::MenuItem(tr("workspace.scene").c_str(), nullptr, space_ == workspace::scene))
            space_ = workspace::scene;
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
        std::string where = pack_name_;
        if (space_ == workspace::talk && !talk_->chosen().empty())
            where += "   dialog/" + talk_->chosen();
        else if (space_ == workspace::room && !room_->room().empty())
            where += "   rooms/" + room_->room();
        else if (space_ == workspace::encounter && !encounters_->system().empty())
            where += "   " + encounters_->system();
        else if (space_ == workspace::encounter && !encounters_->encounter().empty())
            where += "   encounters/" + encounters_->encounter();
        else if (space_ == workspace::scene && !scene_.empty())
            where += "   scenes/3d/" + scene_;
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - ImGui::CalcTextSize(where.c_str()).x - 12);
        ImGui::TextUnformatted(where.c_str());
        ImGui::EndMainMenuBar();
    }

    const ImGuiViewport* const view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->WorkPos);
    ImGui::SetNextWindowSize(ImVec2(view->WorkSize.x, top_height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("##transport", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    constexpr float h = 30;
    const bool timed = space_ == workspace::scene;
    // (The transport and the tempo are the scene's: a talk and a room have neither.)
    ImGui::BeginGroup();
    if (space_ == workspace::talk) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::cream), "%s",
                           tr("talk.title").c_str());
        ImGui::SameLine(0, 24);
    } else if (timed) {
        if (sign_button("start", icon::start, ImVec2(34, h), false,
                        tr("transport.to_start").c_str())) {
            playing_ = false;
            seek(0);
        }
        ImGui::SameLine(0, 4);
        if (sign_button("play", playing_ ? icon::pause : icon::play, ImVec2(50, h), playing_,
                        tr("transport.play").c_str()))
            play_or_pause();
        ImGui::SameLine(0, 4);
        if (sign_button("loop", icon::loop, ImVec2(34, h), loop_, tr("transport.loop").c_str()))
            loop_ = !loop_;
        ImGui::SameLine(0, 8);
        bool sound = !muted_;
        if (ImGui::Checkbox(tr("transport.sound").c_str(), &sound))
            muted_ = !sound;

        // the moment: bar, beat and tick of the beat
        const double beat = ticks_a_second * 60.0 / std::max(beats_a_minute_, 1.0f);
        const auto beats = static_cast<long long>(std::floor(static_cast<double>(tick_) / beat));
        const auto rest = tick_ - std::llround(static_cast<double>(beats) * beat);
        ImGui::SameLine(0, 16);
        ImGui::PushFont(font.mono, 22);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::cream), "%lld.%lld.%02lld",
                           beats / 4 + 1, beats % 4 + 1,
                           static_cast<long long>(std::max<std::int64_t>(rest, 0)));
        ImGui::PopFont();
        ImGui::SameLine(0, 12);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                           tr("transport.moment", {seconds(tick_), std::to_string(tick_),
                                                   std::to_string(timeline_.length)})
                               .c_str());
        ImGui::SameLine(0, 24);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                           tr("transport.tempo").c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(56);
        ImGui::DragFloat("##tempo", &beats_a_minute_, 1, 30, 240, "%.0f");
        // (A timeline scene's tempo is its own, and is changed in it.)
        if (ImGui::IsItemDeactivatedAfterEdit() && !model_.is_null())
            edit("timeline.set", {{"tempo", std::llround(beats_a_minute_)}});
        ImGui::SameLine(0, 24);
    }
    ImGui::BeginDisabled(!can_undo_);
    if (ImGui::Button(tr("button.undo").c_str(), ImVec2(0, h - 2)))
        undo();
    ImGui::EndDisabled();
    ImGui::SameLine(0, 4);
    ImGui::BeginDisabled(!can_redo_);
    if (ImGui::Button(tr("button.redo").c_str(), ImVec2(0, h - 2)))
        redo();
    ImGui::EndDisabled();
    ImGui::EndGroup();

    // on the right: saving, the checker, the game
    const std::string checked = problems_.empty()
                                    ? tr("check.good")
                                    : tr(problems_.size() == 1 ? "check.one" : "check.many",
                                         {std::to_string(problems_.size())});
    const float right = ImGui::CalcTextSize(checked.c_str()).x +
                        ImGui::CalcTextSize(tr("button.play_in_game").c_str()).x +
                        ImGui::CalcTextSize(tr("button.save").c_str()).x + 100;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - right));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(
        ImGui::ColorConvertU32ToFloat4(problems_.empty() ? colour::sound : colour::amber), "%s",
        checked.c_str());
    if (!problems_.empty() && ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        for (const auto& one : problems_)
            ImGui::TextUnformatted(one.c_str());
        ImGui::EndTooltip();
    }
    ImGui::SameLine(0, 16);
    const bool unsaved = on_.pack.unsaved();
    ImGui::BeginDisabled(!unsaved);
    if (unsaved) {
        ImGui::PushStyleColor(ImGuiCol_Button, colour::amber);
        ImGui::PushStyleColor(ImGuiCol_Text, colour::back);
    }
    if (ImGui::Button(tr("button.save").c_str(), ImVec2(0, h - 2)))
        save();
    if (unsaved)
        ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    ImGui::SameLine(0, 8);
    const bool nothing = space_ == workspace::talk   ? true
                         : space_ == workspace::room ? room_->room().empty()
                         : space_ == workspace::encounter
                             ? encounters_->encounter().empty() || !encounters_->system().empty()
                             : scene_.empty();
    ImGui::BeginDisabled(unsaved || nothing);
    ImGui::PushStyleColor(ImGuiCol_Button, colour::cream);
    ImGui::PushStyleColor(ImGuiCol_Text, colour::back);
    if (ImGui::Button(tr("button.play_in_game").c_str(), ImVec2(0, h - 2))) {
        if (space_ == workspace::room)
            room_->play_in_game();
        else if (space_ == workspace::encounter)
            encounters_->try_it();
        else
            play_in_game();
    }
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    ImGui::End();
}

void app::hint_bar() {
    const ImGuiViewport* const view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(view->WorkPos.x, view->WorkPos.y + view->WorkSize.y - hint_height));
    ImGui::SetNextWindowSize(ImVec2(view->WorkSize.x, hint_height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(8, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 3));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, colour::back);
    ImGui::Begin("##hint", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    std::string hint = hint_;
    std::replace(hint.begin(), hint.end(), '\n', ' ');
    if (hint.empty())
        hint = tr(space_ == workspace::talk   ? "talk.hint.start"
                  : space_ == workspace::room ? "rooms.hint"
                  : space_ == workspace::encounter
                      ? (encounters_->system().empty() ? "encounter.hint" : "layout.system_hint")
                      : "hint.start");
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(hint_bad_ ? colour::bad : colour::text), "%s",
                       hint.c_str());
    if (!last_command_.empty()) {
        std::string command = last_command_;
        if (command.size() > 90)
            command = command.substr(0, 87) + "...";
        ImGui::PushFont(font.mono, 13);
        const float width = ImGui::CalcTextSize(command.c_str()).x;
        const std::string& last = tr("hint.last_command");
        ImGui::SameLine(ImGui::GetWindowWidth() - width - ImGui::CalcTextSize(last.c_str()).x - 24);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::faint), "%s", last.c_str());
        ImGui::SameLine(ImGui::GetWindowWidth() - width - 12);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::teal), "%s", command.c_str());
        ImGui::PopFont();
    }
    ImGui::End();
}

void app::arrange_scene(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 264 / size.x, nullptr, &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .44f, nullptr, &middle);
    const ImGuiID right =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 332 / (size.x - 264), nullptr, &middle);
    ImGui::DockBuilderDockWindow(panel("browser").c_str(), left);
    ImGui::DockBuilderDockWindow(panel("playlist").c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("inspector").c_str(), right);
    ImGui::DockBuilderDockWindow(panel("preview").c_str(), middle);
}

void app::dock() {
    const ImGuiViewport* const view = ImGui::GetMainViewport();
    const ImVec2 at(view->WorkPos.x, view->WorkPos.y + top_height);
    const ImVec2 size(view->WorkSize.x, view->WorkSize.y - top_height - hint_height);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 2));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, colour::back);
    ImGui::Begin("##host", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    // (In the order of `workspace`.)
    const ImGuiID spaces[] = {ImGui::GetID("dock"), ImGui::GetID("dock_talk"),
                              ImGui::GetID("dock_room"), ImGui::GetID("dock_encounter")};
    const ImGuiID space = spaces[static_cast<int>(space_)];
    // (The other workspaces' arrangements are kept while they are not shown. One not made yet is
    // left alone: keeping it would make it empty, and its panels would then float.)
    for (const ImGuiID other : spaces)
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
            encounter_view::arrange(space, size);
        else
            arrange_scene(space, size);
        ImGui::DockBuilderFinish(space);
    }
    ImGui::DockSpace(space, ImVec2(0, 0), ImGuiDockNodeFlags_NoWindowMenuButton);
    ImGui::End();
}

void app::browser() {
    ImGui::Begin(panel("browser").c_str());
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##find", tr("browser.find").c_str(), &find_);
    const auto section = [this](const char* key, std::size_t count, bool open) {
        ImGui::SetNextItemOpen(open || !find_.empty(),
                               find_.empty() ? ImGuiCond_Once : ImGuiCond_Always);
        ImGui::PushFont(font.bold, 0);
        const bool shown = ImGui::TreeNodeEx(
            key, ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth,
            "%s  (%zu)", tr(key).c_str(), count);
        ImGui::PopFont();
        return shown;
    };

    if (section("browser.scenes", scenes_.size(), true))
        for (const auto& one : scenes_)
            if (matches(one.name, find_) &&
                row(one.name, "scene" + one.name, colour::screen, one.name == scene_) &&
                one.name != scene_)
                open_scene(one.name);
    ImGui::BeginDisabled(on_.pack.unsaved());
    if (ImGui::Button(tr("browser.new_timeline").c_str(), ImVec2(-1, 0))) {
        naming_ = true;
        new_name_.clear();
        copy_set_ = !scene_.empty();
    }
    ImGui::EndDisabled();

    if (set_.is_object()) {
        const json bodies = set_.value("bodies", json::array());
        const json cameras = set_.value("cameras", json::object());
        if (section("browser.bodies", bodies.size(), true))
            for (const auto& body : bodies) {
                const auto id = body.value("id", std::string());
                if (matches(id, find_) &&
                    row(id + "   " + body.value("model", std::string()), "body" + id,
                        body_colour(body),
                        chosen_.what == selection::kind::body && chosen_.name == id))
                    chosen_ = {selection::kind::body, id};
            }
        if (section("browser.cameras", cameras.size(), true))
            for (const auto& [id, camera] : cameras.items())
                if (matches(id, find_) &&
                    row(id, "camera" + id, colour::camera,
                        chosen_.what == selection::kind::camera && chosen_.name == id))
                    chosen_ = {selection::kind::camera, id};
    }

    struct kind {
        const char* name;
        ImU32 mark;
    };
    for (const kind k :
         {kind{"browser.models", colour::ship}, kind{"browser.pictures", colour::effect},
          kind{"browser.sounds", colour::sound}, kind{"browser.rooms", colour::words},
          kind{"browser.conversations", hex(0xEE7E9B)}, kind{"browser.scripts", colour::faint}}) {
        const auto found = assets_.find(k.name);
        const std::size_t count = found == assets_.end() ? 0 : found->second.size();
        if (!section(k.name, count, false) || found == assets_.end())
            continue;
        for (const auto& path : found->second)
            if (matches(path, find_) &&
                row(leaf(path), path, k.mark,
                    chosen_.what == selection::kind::asset && chosen_.name == path))
                chosen_ = {selection::kind::asset, path};
    }
    ImGui::End();
}

void app::preview() {
    ImGui::Begin(panel("preview").c_str(), nullptr, ImGuiWindowFlags_NoScrollbar);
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
        } else {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                               tr("preview.own_cameras").c_str());
        }
        ImGui::SameLine(0, 20);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                           tr("preview.given").c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::max(120.0f, ImGui::GetContentRegionAvail().x - 260));
        std::string typed = given_;
        if (ImGui::InputTextWithHint("##given", tr("preview.given_hint").c_str(), &typed,
                                     ImGuiInputTextFlags_EnterReturnsTrue)) {
            given_ = typed;
            read_scene();
        }
        ImGui::SameLine(0, 20);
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
    const ImVec2 room = ImGui::GetContentRegionAvail();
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
        if (stage_ && stage_->looking_from())
            camera_over_preview(at, size);
    }
    ImGui::End();
}

void app::inspector() {
    ImGui::Begin(panel("inspector").c_str());
    const auto title = [this](ImU32 mark, const std::string& name, const std::string& sub) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x, at.y + 3),
                                                  ImVec2(at.x + 4, at.y + 36), mark, 2);
        ImGui::Indent(12);
        ImGui::PushFont(font.bold, 17);
        ImGui::TextUnformatted(name.c_str());
        ImGui::PopFont();
        dim(sub);
        ImGui::Unindent(12);
        ImGui::Dummy(ImVec2(0, 4));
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
            ImGui::Indent(14);
            for (const auto& [inner, held] : value.items())
                self(self, inner, held, at + "/" + inner);
            ImGui::Unindent(14);
            ImGui::PopID();
            return;
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", key.c_str());
        ImGui::SameLine(112);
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
            if (ImGui::InputText("##v", &text))
                now = text, touched = true;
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
        ImGui::Dummy(ImVec2(0, 6));
        dim(tr("inspector.held"));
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
        ImGui::Dummy(ImVec2(0, 6));
        dim(tr("inspector.read_only"));
    } else if (chosen_.what == selection::kind::asset) {
        title(colour::effect, leaf(chosen_.name), chosen_.name);
        std::error_code error;
        const auto bytes = std::filesystem::file_size(
            on_.pack.dir() /
                std::filesystem::path(std::u8string(chosen_.name.begin(), chosen_.name.end())),
            error);
        if (!error)
            ImGui::TextUnformatted(tr("inspector.bytes", {std::to_string(bytes)}).c_str());
        if (chosen_.name.ends_with(".png")) {
            if (asset_shown_ != chosen_.name) {
                asset_shown_ = chosen_.name;
                if (!picture_file(asset_, chosen_.name))
                    asset_shown_.clear();
            }
            if (asset_.held && asset_shown_ == chosen_.name) {
                ImGui::Text("%d x %d", asset_.width, asset_.height);
                const float wide = ImGui::GetContentRegionAvail().x;
                const float scale = std::min(wide / static_cast<float>(asset_.width),
                                             320.0f / static_cast<float>(asset_.height));
                ImGui::Image(reinterpret_cast<ImTextureID>(asset_.held),
                             ImVec2(static_cast<float>(asset_.width) * scale,
                                    static_cast<float>(asset_.height) * scale));
            }
        }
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
                if (key != "bodies" && key != "cameras" && key != "format")
                    field(field, key, value, key);
        } else {
            dim(set_trouble_.empty() ? tr("inspector.no_set") : set_trouble_);
        }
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
    if (!ImGui::BeginPopupModal((tr("close.title") + "###close").c_str(), nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize))
        return;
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
    ImGui::SameLine();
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
