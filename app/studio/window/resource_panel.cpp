#include "studio/window/resource_panel.h"

#include "core/sha256.h"
#include "studio/core/json_edit.h"
#include "studio/core/strings.h"
#include "studio/core/timeline_script.h"
#include "studio/window/app.h"
#include "studio/window/encounter_view.h"
#include "studio/window/particle_view.h"
#include "studio/window/ship_view.h"
#include "studio/window/sound_view.h"
#include "studio/window/system_view.h"
#include "studio/window/talk_view.h"
#include "studio/window/theme.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <iterator>
#include <system_error>

namespace starspeed::studio {

namespace fs = std::filesystem;
using clock_type = std::chrono::steady_clock;

namespace {

/// The width there is in the panel being drawn, with room left for its scroll bar. (What a panel
/// that scrolls sideways calls free is as wide as what it last held, and so would never grow
/// narrower again.)
float panel_width() {
    const auto& style = ImGui::GetStyle();
    return std::max(ImGui::GetWindowWidth() - 2 * style.WindowPadding.x - style.ScrollbarSize,
                    px(80));
}

/// The small pictures' longer side as they are kept, and drawn in a grid, in points.
constexpr int kept_size = 128;
constexpr float usual_cell = 74;
/// The longer side of the Inspector's picture.
constexpr int big_size = 640;
/// Kept pictures are drawn again when how they are drawn changes: this is then made another.
constexpr const char* drawing_version = "1";
/// How long the pointer and the keys rest before a picture that takes the game is drawn.
constexpr auto idle = std::chrono::milliseconds(350);
/// The most small pictures kept beside the undo history, and how often that is seen to.
constexpr std::size_t most_kept = 2000, kept_between = 64;
/// How often the files of the resource shown are looked at for a change made by something else.
constexpr auto between_looks = std::chrono::milliseconds(700);

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::PushTextWrapPos(ImGui::GetStyle().WindowPadding.x + panel_width());
    ImGui::TextUnformatted(words.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

bool has(const std::vector<std::string>& list, const std::string& one) {
    return std::ranges::find(list, one) != list.end();
}

fs::path path_of(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

/// Whether the game's engine draws the picture, which takes a while.
bool takes_the_game(const std::string& kind) {
    return kind == "scene" || kind == "model" || kind == "room" || kind == "conversation" ||
           kind == "encounter" || kind == "system";
}

/// Whether a kind has a picture (the others have a drawn sign).
bool pictured(const std::string& kind) {
    return takes_the_game(kind) || kind == "picture" || kind == "sprite" || kind == "particle";
}

/// The strings of `value` that may be models, as `ships:tug`.
void collect_models(const json& value, std::set<std::string>& into) {
    if (value.is_string()) {
        if (const auto& text = value.get_ref<const std::string&>();
            text.find(':') != std::string::npos)
            into.insert("model:" + text);
    } else if (value.is_structured()) {
        for (const auto& inner : value)
            collect_models(inner, into);
    }
}

} // namespace

bool matches(const std::string& name, const std::string& find) {
    return std::search(name.begin(), name.end(), find.begin(), find.end(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) ==
                      std::tolower(static_cast<unsigned char>(b));
           }) != name.end();
}

ImU32 resource_colour(const std::string& kind) {
    return kind == "scene" || kind == "system"     ? colour::screen
           : kind == "model"                       ? colour::ship
           : kind == "picture" || kind == "sprite" ? colour::effect
           : kind == "sound" || kind == "music"    ? colour::sound
           : kind == "movement"                    ? colour::craft
           : kind == "particle"                    ? colour::amber
           : kind == "room"                        ? colour::words
           : kind == "conversation"                ? hex(0xEE7E9B)
           : kind == "encounter"                   ? colour::bad
                                                   : colour::faint;
}

resource_panel::resource_panel(app& owner, studio_session& on, SDL_Renderer* renderer,
                               std::shared_ptr<render::gpu_surface> gpu, bool shown)
    : app_(owner), on_(on), renderer_(renderer), gpu_(std::move(gpu)), heard_(shown),
      last_(clock_type::now()), busy_(last_), player_(shown) {}

resource_panel::~resource_panel() {
    for (auto& [id, one] : small_)
        SDL_DestroyTexture(one.now.held);
    SDL_DestroyTexture(big_.held);
    SDL_DestroyTexture(sprite_form_.picture.held);
    for (auto* const old : retired_)
        SDL_DestroyTexture(old);
}

/// Does what is no command of the studio's: what it throws, as the standard library does, is told
/// and the window goes on.
template <typename Do> bool resource_panel::guarded(Do&& what) {
    try {
        what();
        return true;
    } catch (const std::exception& thrown) {
        app_.tell(tr("assets.error.failed", {thrown.what()}));
        return false;
    }
}

/// A texture done with, which what is drawn in this frame may still name.
void resource_panel::retire(held_picture& one) {
    if (one.held)
        retired_.push_back(one.held);
    one = {};
}

/// What the Inspector shows is made again from the files as they are, an error included.
void resource_panel::make_again() {
    if (viewer_)
        viewer_->renew();
    trouble_.clear();
    frames_ = nullptr;
    moves_ = nullptr;
    sprite_form_.drawn_from = nullptr;
    big_of_.clear();
    player_.forget();
    stamp_ = stamp_of(chosen_);
    stamped_ = clock_type::now();
}

/// What says whether the files of a resource were changed.
std::string resource_panel::stamp_of(const std::string& id) const {
    std::string out;
    if (const auto* const one = list_.find(id))
        for (const auto& file : one->files) {
            std::error_code error;
            const auto path = on_.pack.dir() / path_of(file);
            out += std::to_string(fs::file_size(path, error)) + " " +
                   std::to_string(fs::last_write_time(path, error).time_since_epoch().count()) +
                   "\n";
        }
    return out;
}

void resource_panel::read() {
    guarded([&] {
        list_ = resources_of(on_);
        if (auto marks = read_marks(on_.pack))
            marks_ = std::move(*marks);
        else
            app_.tell(marks.error().message);
    });
    uses_.reset();
    make_again(); // (the game is loaded anew with the pack as it is now)
    // (Each small picture is looked up again, and shown as it was until then.)
    for (auto& [id, one] : small_) {
        one.tried = false;
        one.wanted.clear();
    }
    if (!chosen_.empty() && !list_.find(chosen_))
        forget();
}

const std::map<std::string, std::vector<std::string>>& resource_panel::uses() {
    if (!uses_ && !guarded([&] { uses_ = uses_of(on_.pack, list_); }))
        uses_.emplace(); // (told once, and not tried again in each frame)
    return *uses_;
}

std::string resource_panel::shown_here() const {
    switch (app_.space_) {
    case workspace::scene:
        return "scene:" + app_.scene_;
    case workspace::talk:
        return "conversation:" + app_.talk_->name();
    case workspace::room:
        return "room:" + (app_.room_ ? app_.room_->room() : std::string());
    case workspace::system:
        return "system:" + (app_.systems_ ? app_.systems_->system() : std::string());
    case workspace::ship: // (a ship is no resource: `in_tab` asks its view)
    case workspace::part:
    case workspace::words:
    case workspace::item:
    case workspace::sound: // (likewise)
        return {};
    case workspace::encounter:
        break;
    }
    return "encounter:" + (app_.encounters_ ? app_.encounters_->encounter() : std::string());
}

std::string resource_panel::window_name(workspace which, bool narrow) {
    // (A window is docked in one place: each workspace has the panel under an id of its own.)
    constexpr const char* ids[] = {
        "Browser",      "Browser talk", "Browser room",  "Browser encounter", "Browser system",
        "Browser ship", "Browser part", "Browser words", "Browser sound",     "Browser item"};
    return tr("panel.browser") + "###" + ids[static_cast<int>(which)] + (narrow ? " narrow" : "");
}

void resource_panel::dock(ImGuiID left, workspace which, const char* list) {
    ImGuiID below = 0;
    const ImGuiID above = ImGui::DockBuilderSplitNode(left, ImGuiDir_Up, .58f, nullptr, &below);
    ImGui::DockBuilderDockWindow(window_name(which).c_str(), above);
    ImGui::DockBuilderDockWindow(panel(list).c_str(), below);
}

bool resource_panel::in_tab(const resource& one) {
    switch (tab_) {
    case tab::all:
        return true;
    case tab::starred:
        return has(marks_.starred, one.id());
    case tab::recent:
        return has(marks_.recent, one.id());
    case tab::here:
        break;
    }
    if (app_.space_ == workspace::ship)
        return app_.ships_ && app_.ships_->has_model(one.id());
    if (app_.space_ == workspace::sound)
        return app_.sound_view_ && one.name == app_.sound_view_->sound();
    const auto found = uses().find(one.id());
    return found != uses().end() && has(found->second, shown_here());
}

// ---- the browser --------------------------------------------------------------------------------

void resource_panel::browser() {
    over_ = false;
    places_.clear();
    waiting_.clear();
    ImGui::Begin(window_name(app_.space_, app_.narrow_).c_str(), nullptr,
                 ImGuiWindowFlags_HorizontalScrollbar);
    if (picking()) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::amber);
        ImGui::TextWrapped("%s", tr("assets.pick", {pick_for_}).c_str());
        ImGui::PopStyleColor();
        if (ImGui::Button(tr("assets.pick_cancel").c_str()) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            drop_pick();
    }
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##find", tr("browser.find").c_str(), &find_);
    const std::pair<tab, const char*> tabs[] = {{tab::all, "assets.all"},
                                                {tab::here, "assets.here"},
                                                {tab::starred, "assets.starred"},
                                                {tab::recent, "assets.recent"}};
    for (const auto& [which, words] : tabs) {
        if (which != tab::all)
            same_line_if_fits(button_width(tr(words).c_str()), px(3));
        const bool on = tab_ == which;
        ImGui::PushStyleColor(ImGuiCol_Button, on ? colour::teal_dark : colour::control);
        if (ImGui::Button(tr(words).c_str()))
            tab_ = which;
        ImGui::PopStyleColor();
    }
    if (!picking()) {
        ImGui::SetNextItemWidth(px(124));
        if (ImGui::BeginCombo(
                "##kind",
                tr(kind_.empty() ? "assets.every_kind" : "assets.many." + kind_).c_str())) {
            if (ImGui::Selectable(tr("assets.every_kind").c_str(), kind_.empty()))
                kind_.clear();
            for (const auto one : resource_kinds)
                if (ImGui::Selectable(tr("assets.many." + std::string(one)).c_str(), kind_ == one))
                    kind_ = one;
            ImGui::EndCombo();
        }
        same_line_if_fits(check_width(tr("assets.pictures").c_str()));
    }
    ImGui::Checkbox(tr("assets.pictures").c_str(), &pictures_);

    std::map<std::string, std::vector<const resource*>> found;
    for (const auto& one : list_.all) {
        const bool fits =
            picking() ? has(pick_kinds_, one.kind) : kind_.empty() || one.kind == kind_;
        // (A recording no cue names is no sound a field can have.)
        if (!fits || (picking() && !one.files.empty() && one.files.front() == one.name &&
                      (one.kind == "sound" || one.kind == "music")))
            continue;
        if ((find_.empty() || matches(one.title, find_) || matches(one.id(), find_)) && in_tab(one))
            found[one.kind].push_back(&one);
    }
    if (tab_ == tab::recent)
        for (auto& [kind, all] : found)
            std::ranges::stable_sort(all, {}, [this](const resource* one) {
                return std::ranges::find(marks_.recent, one->id()) - marks_.recent.begin();
            });
    if (found.empty())
        dim(tr(!find_.empty()         ? "assets.none_found"
               : tab_ == tab::here    ? "assets.none_here"
               : tab_ == tab::starred ? "assets.none_starred"
               : tab_ == tab::recent  ? "assets.none_recent"
                                      : "assets.none"));
    for (const auto kind : resource_kinds) {
        const auto of = found.find(std::string(kind));
        if (of == found.end())
            continue;
        const bool alone = found.size() == 1 || !find_.empty() || tab_ != tab::all;
        ImGui::SetNextItemOpen(alone || kind == "scene", alone ? ImGuiCond_Always : ImGuiCond_Once);
        ImGui::PushFont(app_.font.bold, 0);
        const bool open = ImGui::TreeNodeEx(
            (std::string(kind) + (alone ? "#" : "")).c_str(),
            ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth, "%s  (%zu)",
            tr("assets.many." + std::string(kind)).c_str(), of->second.size());
        ImGui::PopFont();
        if (!open)
            continue;
        if (pictures_) {
            const float cell = px(usual_cell), gap = px(6);
            const int across = std::max(1, static_cast<int>((panel_width() + gap) / (cell + gap)));
            for (std::size_t i = 0; i < of->second.size(); ++i) {
                if (i % static_cast<std::size_t>(across) != 0)
                    ImGui::SameLine(0, gap);
                item(*of->second[i], cell);
            }
        } else {
            for (const auto* const one : of->second)
                item(*one, 0);
        }
    }
    over_ = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows |
                                   ImGuiHoveredFlags_AllowWhenBlockedByActiveItem |
                                   ImGuiHoveredFlags_AllowWhenBlockedByPopup);
    ImGui::End();
    draw_waiting();
}

/// What a click asked for, before anything of the next frame is drawn.
void resource_panel::act() {
    for (auto* const old : std::exchange(retired_, {}))
        SDL_DestroyTexture(old);
    // (What a resource was to be chosen for may have gone, or another be shown.)
    if (take_ && still_ && !still_())
        drop_pick();
    if (const auto id = std::exchange(open_next_, {}); !id.empty())
        open(id);
    else if (const auto shown = std::exchange(choose_next_, {}); !shown.empty())
        choose(shown);
    if (const auto one = std::exchange(picked_, std::nullopt); one && take_) {
        const auto take = take_;
        drop_pick();
        take(*one);
    }
    if (const auto id = std::exchange(use_next_, {}); !id.empty()) {
        const double beat = ticks_a_second * 60.0 / std::max(app_.beats_a_minute_, 1.0f);
        app_.drop_resource(id, {}, static_cast<double>(app_.tick_) / beat);
    }
}

/// A row of the list, or (`cell` more than 0) a square of the grid.
void resource_panel::item(const resource& one, float cell) {
    const std::string id = one.id();
    const bool grid = cell > 0;
    const float side = grid ? cell : ImGui::GetTextLineHeight() + px(8);
    const float wide = grid ? cell : side * 1.6f; // (of the picture)
    const ImVec2 size(grid ? cell : panel_width(),
                      grid ? cell + ImGui::GetTextLineHeight() + px(2) : side);
    ImGui::PushID(id.c_str());
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool chosen = picking() ? pick_now_ == one.name : chosen_ == id;
    if (ImGui::Selectable("##it", chosen, ImGuiSelectableFlags_AllowDoubleClick, size)) {
        if (picking())
            picked_ = one;
        else if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            open_next_ = id;
        else
            choose_next_ = id;
    }
    const bool hovered = ImGui::IsItemHovered();
    if (!ImGui::IsRectVisible(at, ImVec2(at.x + size.x, at.y + size.y))) {
        ImGui::PopID();
        return;
    }
    places_[id] = ImVec2(at.x + side / 2, at.y + side / 2);
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(resource_payload, id.data(), id.size());
        sign(one, ImGui::GetCursorScreenPos(), px(48, 48));
        ImGui::Dummy(px(48, 48));
        ImGui::TextUnformatted(one.title.c_str());
        ImGui::EndDragDropSource();
    } else if (hovered) {
        ImGui::SetTooltip("%s\n%s", one.name.c_str(), tr("assets.one." + one.kind).c_str());
    }
    if (ImGui::BeginPopupContextItem("menu")) {
        menu(one);
        ImGui::EndPopup();
    }
    sign(one, ImVec2(at.x + px(1), at.y + px(1)), ImVec2(wide - px(2), side - px(2)));
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 words = grid ? ImVec2(at.x + px(2), at.y + side + px(1))
                              : ImVec2(at.x + wide + px(6), at.y + px(4));
    // (A name too long for its place fades at the edge; pointed at, it is told whole.)
    const float ends = at.x + size.x - (grid ? 0 : px(16));
    ImGui::PushClipRect(ImVec2(words.x, at.y), ImVec2(ends, at.y + size.y), true);
    d->AddText(words, colour::text, one.title.c_str());
    ImGui::PopClipRect();
    if (has(marks_.starred, id)) {
        const ImVec2 middle(at.x + size.x - px(8), at.y + (grid ? px(9) : side / 2));
        ImVec2 points[10];
        for (int i = 0; i < 10; ++i) {
            const float turn = static_cast<float>(i) * 0.6283185f - 1.5707963f;
            const float reach = px(i % 2 == 0 ? 6.5f : 2.8f);
            points[i] =
                ImVec2(middle.x + std::cos(turn) * reach, middle.y + std::sin(turn) * reach);
        }
        d->AddConcavePolyFilled(points, 10, colour::amber);
    }
    ImGui::PopID();
}

void resource_panel::menu(const resource& one) {
    const std::string id = one.id();
    if (ImGui::MenuItem(tr("assets.menu.show").c_str()))
        choose_next_ = id;
    const bool opens = one.kind == "scene" || one.kind == "room" || one.kind == "conversation" ||
                       one.kind == "encounter" || one.kind == "system";
    if (opens && ImGui::MenuItem(tr("assets.menu.open").c_str()))
        open_next_ = id;
    const bool placed = one.kind == "sound" || one.kind == "music" || one.kind == "model" ||
                        (one.kind == "movement" && one.moves == "camera");
    if (placed && app_.space_ == workspace::scene && !app_.model_.is_null() &&
        ImGui::MenuItem(tr("assets.menu.use_here").c_str()))
        use_next_ = id;
    if (ImGui::MenuItem(
            tr(has(marks_.starred, id) ? "assets.menu.unstar" : "assets.menu.star").c_str()))
        star(id);
    if (!one.files.empty() && ImGui::MenuItem(tr("assets.menu.file").c_str()))
        show_file(one);
}

void resource_panel::star(const std::string& id) {
    if (app_.run("resource.star", {{"name", id}, {"on", !has(marks_.starred, id)}}))
        if (auto marks = read_marks(on_.pack))
            marks_ = std::move(*marks);
}

void resource_panel::show_file(const resource& one) {
    const auto folder = (on_.pack.dir() / path_of(one.files.front())).parent_path();
    app_.say(tr("assets.file_at", {one.files.front()}));
    if (heard_)
        SDL_OpenURL(("file://" + std::string(folder.string().starts_with('/') ? "" : "/") +
                     utf8(folder.generic_u8string()))
                        .c_str());
}

/// The small picture of `one`, or the drawn sign of its kind.
void resource_panel::sign(const resource& one, ImVec2 at, ImVec2 room) {
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 to(at.x + room.x, at.y + room.y);
    d->AddRectFilled(at, to, colour::back, px(3));
    if (const auto* const picture = picture_of(one); picture && picture->now.held) {
        const float scale = std::min(room.x / static_cast<float>(picture->now.width),
                                     room.y / static_cast<float>(picture->now.height));
        const float wide = static_cast<float>(picture->now.width) * scale,
                    tall = static_cast<float>(picture->now.height) * scale;
        const ImVec2 from(at.x + (room.x - wide) / 2, at.y + (room.y - tall) / 2);
        d->AddImage(reinterpret_cast<ImTextureID>(picture->now.held), from,
                    ImVec2(from.x + wide, from.y + tall));
        return;
    }
    // (A drawn sign is square, in the middle.)
    const float size = std::min(room.x, room.y);
    at = ImVec2(at.x + (room.x - size) / 2, at.y + (room.y - size) / 2);
    const ImU32 ink = resource_colour(one.kind);
    const auto p = [&](float x, float y) { return ImVec2(at.x + size * x, at.y + size * y); };
    const float thick = std::max(size * .07f, 1.0f);
    if (one.kind == "sound") {
        constexpr float bars[] = {.18f, .5f, .8f, .35f, .6f, .22f};
        for (int i = 0; i < 6; ++i) {
            const float x = .15f + .14f * static_cast<float>(i);
            d->AddLine(p(x, .5f - bars[i] / 2), p(x, .5f + bars[i] / 2), ink, thick);
        }
    } else if (one.kind == "music") {
        d->AddCircleFilled(p(.32f, .72f), size * .12f, ink);
        d->AddCircleFilled(p(.70f, .64f), size * .12f, ink);
        d->AddLine(p(.42f, .72f), p(.42f, .24f), ink, thick);
        d->AddLine(p(.80f, .64f), p(.80f, .16f), ink, thick);
        d->AddLine(p(.42f, .24f), p(.80f, .16f), ink, thick * 1.6f);
    } else if (one.kind == "movement") {
        const ImU32 of = one.moves == "camera" ? colour::camera : ink;
        d->AddBezierQuadratic(p(.14f, .80f), p(.30f, .22f), p(.72f, .32f), of, thick);
        d->AddTriangleFilled(p(.68f, .16f), p(.90f, .38f), p(.62f, .48f), of);
    } else if (one.kind == "script") {
        constexpr float ends[] = {.80f, .62f, .74f, .50f};
        for (int i = 0; i < 4; ++i) {
            const float y = .24f + .17f * static_cast<float>(i);
            d->AddLine(p(i % 2 ? .32f : .20f, y), p(ends[i], y), ink, thick);
        }
    } else {
        d->AddRectFilled(p(.28f, .28f), p(.72f, .72f), ink, px(2));
    }
}

// ---- the small pictures
// ---------------------------------------------------------------------------

/// A name for the small picture of `one` that is another when what it is made from is.
std::string resource_panel::key_of(const resource& one) const {
    std::string of = std::string(drawing_version) + "\n" + one.id() + "\n";
    auto files = one.files;
    if (!one.backdrop.empty())
        files.push_back(one.backdrop);
    if (takes_the_game(one.kind))
        for (const char* more :
             {"content/lighting.json", "content/model_looks.json", "content/particles.json"})
            files.emplace_back(more);
    // (And of the models its files name, as those of a scene's bodies.)
    if (takes_the_game(one.kind) && one.kind != "model") {
        std::set<std::string> models;
        for (const auto& file : one.files)
            if (file.ends_with(".json"))
                if (const auto text = on_.pack.read(file); text && *text)
                    if (const auto doc = parse_json(**text))
                        collect_models(*doc, models);
        for (const auto& id : models)
            if (const auto* const model = list_.find(id))
                files.insert(files.end(), model->files.begin(), model->files.end());
    }
    for (const auto& file : files) {
        of += file + "\n";
        if (file.ends_with(".json") || file.ends_with(".lua")) {
            if (const auto text = on_.pack.read(file); text && *text)
                of += **text;
            continue;
        }
        std::error_code error;
        const auto path = on_.pack.dir() / path_of(file);
        of += std::to_string(fs::file_size(path, error)) + " " +
              std::to_string(fs::last_write_time(path, error).time_since_epoch().count()) + "\n";
    }
    return core::sha256_hex(
        core::byte_view(reinterpret_cast<const std::uint8_t*>(of.data()), of.size()));
}

resource_panel::small_picture* resource_panel::picture_of(const resource& one) {
    if (!pictured(one.kind))
        return nullptr;
    const auto id = one.id();
    const auto found = small_.find(id);
    if (found != small_.end() && found->second.tried)
        return &found->second;
    if (!has(waiting_, id))
        waiting_.push_back(id);
    return found != small_.end() && found->second.now.held ? &found->second : nullptr;
}

/// Draws some of the small pictures wanted: those kept or read from a file at once, a few a frame,
/// and one that takes the game when nothing else is going on.
void resource_panel::draw_waiting() {
    const auto now = clock_type::now();
    const ImGuiIO& io = ImGui::GetIO();
    if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || ImGui::IsAnyMouseDown() ||
        io.WantTextInput || app_.playing_ || running_)
        busy_ = now;
    int quick = 0;
    for (const auto& id : waiting_) {
        const auto* const one = list_.find(id);
        if (!one || (quick >= 4 && !at_once_))
            continue;
        auto& into = small_[id];
        const bool slow = takes_the_game(one->kind);
        // (With no window to rest in, as in a test, only what is quick is drawn.)
        const bool may_draw = !slow || at_once_ || (heard_ && now - busy_ >= idle);
        const bool looked = !into.wanted.empty();
        if (looked && !may_draw)
            continue; // (none is kept: that was seen when it was first wanted)
        content::image image;
        const bool done = guarded([&] {
            if (!looked)
                into.wanted = key_of(*one);
            if (into.key == into.wanted)
                return;
            const auto kept = on_.pack.state_dir() / "pictures" / (into.wanted + ".png");
            std::error_code error;
            if (!looked && fs::exists(kept, error)) {
                std::ifstream in(kept, std::ios::binary);
                const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                                      std::istreambuf_iterator<char>()};
                if (auto read = formats::decode_png(bytes))
                    image = std::move(*read);
                // (Those looked at last are kept longest.)
                fs::last_write_time(kept, fs::file_time_type::clock::now(), error);
            }
            if (image.width > 0 || !may_draw)
                return;
            if (!viewer_)
                viewer_ = std::make_unique<resource_viewer>(on_.pack, gpu_);
            resource_look look;
            look.size = slow ? 480 : kept_size;
            // (The Inspector's picture is drawn again: the viewer goes on to another.)
            if (slow)
                big_of_.clear();
            if (auto drawn = viewer_->picture(*one, look)) {
                image = smaller(*drawn, kept_size, one->kind == "model" || one->kind == "system");
                fs::create_directories(kept.parent_path(), error);
                // (One not kept is drawn again another time: no more is lost.)
                static_cast<void>(write_picture(image, kept));
                if (kept_++ % kept_between == 0)
                    keep_newest(kept.parent_path(), most_kept);
            }
        });
        if (done && into.key == into.wanted) {
            into.tried = true;
            continue;
        }
        if (done && image.width == 0 && !may_draw)
            continue; // (it waits until nothing else goes on)
        into.tried = true;
        into.key = into.wanted;
        retire(into.now);
        if (image.width > 0)
            upload(into.now, image);
        ++quick;
        if (slow && !at_once_)
            break;
    }
}

void resource_panel::upload(held_picture& into, const content::image& from) {
    if (from.format != content::pixel_format::rgba8 || from.width <= 0 || from.height <= 0)
        return;
    if (!into.held || into.width != from.width || into.height != from.height) {
        retire(into);
        into = {SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                  from.width, from.height),
                from.width, from.height};
        if (!into.held)
            return;
        SDL_SetTextureBlendMode(into.held, SDL_BLENDMODE_BLEND);
    }
    SDL_UpdateTexture(into.held, nullptr, from.pixels.data(), from.width * 4);
}

std::optional<ImVec2> resource_panel::place_of(const std::string& id) const {
    const auto found = places_.find(id);
    return found == places_.end() ? std::nullopt : std::optional(found->second);
}

// ---- what is done with one
// -------------------------------------------------------------------------

void resource_panel::choose(const std::string& id) {
    const auto* const one = list_.find(id);
    if (!one)
        return;
    const bool again = chosen_ == id;
    // (One that could not be shown is tried again.)
    if (again && !trouble_.empty())
        make_again();
    app_.chosen_ = {}; // (nothing of the scene is chosen that is not seen: Delete takes out none)
    if (!again) {
        player_.stop();
        chosen_ = id;
        look_ = {};
        look_.size = big_size;
        look_name_.clear();
        turning_ = true;
        running_ = false;
        ticks_ = 0;
        trouble_.clear();
        frames_ = nullptr;
        moves_ = nullptr;
        move_form_ = nullptr;
        big_of_.clear();
        stamp_ = stamp_of(id);
        stamped_ = clock_type::now();
        guarded([&] {
            if (auto marks = looked_at(on_.pack, id))
                marks_ = std::move(*marks);
            else
                app_.tell(marks.error().message);
        });
    }
    if (one->kind == "sound" || one->kind == "music") {
        player_.play(id, [&] { return made_of(*one); });
    }
}

void resource_panel::open(const std::string& id) {
    const auto* const found = list_.find(id);
    if (!found)
        return;
    const resource one = *found; // (opening a workspace may read the pack again)
    if (one.kind == "scene") {
        if (app_.space_ != workspace::scene || app_.scene_ != one.name)
            app_.open_scene(one.name);
        app_.show_scene();
    } else if (one.kind == "conversation") {
        app_.show_talk(one.name);
    } else if (one.kind == "room") {
        app_.open_room(one.name);
    } else if (one.kind == "encounter") {
        app_.open_encounter(one.name);
    } else if (one.kind == "system") {
        // (By what files call it, which stays its own through a new name.)
        app_.open_system(one.name);
    } else if (one.kind == "sound" || one.kind == "music") {
        app_.open_sounds(one.name);
    } else {
        choose(id);
        app_.say(tr("assets.no_editor", {tr("assets.one." + one.kind)}));
        return;
    }
    forget();
}

void resource_panel::forget() {
    chosen_.clear();
    running_ = false;
    player_.stop();
}

void resource_panel::end_frame(float top) {
    if (inspecting() && !over_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        ImGui::GetIO().MousePos.y > top &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
        forget();
}

void resource_panel::pick(std::string what, std::vector<std::string> kinds, std::string now,
                          std::function<void(const resource&)> take, std::function<bool()> still) {
    pick_for_ = std::move(what);
    pick_kinds_ = std::move(kinds);
    pick_now_ = std::move(now);
    take_ = std::move(take);
    still_ = std::move(still);
    picked_.reset();
    tab_ = tab::all;
    find_.clear();
}

void resource_panel::drop_pick() {
    take_ = {};
    still_ = {};
    picked_.reset();
}

const resource* resource_panel::dragged() const {
    const auto* const held = ImGui::GetDragDropPayload();
    if (!held || !held->IsDataType(resource_payload))
        return nullptr;
    return list_.find(std::string(static_cast<const char*>(held->Data),
                                  static_cast<std::size_t>(held->DataSize)));
}

std::optional<resource> resource_panel::dropped_here(const std::string& kind) {
    const auto* const one = dragged();
    if (!one || one->kind != kind || !ImGui::BeginDragDropTarget())
        return std::nullopt;
    std::optional<resource> out;
    if (ImGui::AcceptDragDropPayload(resource_payload))
        out = *one;
    ImGui::EndDragDropTarget();
    return out;
}

// ---- the Inspector
// -----------------------------------------------------------------------------------

void resource_panel::links(const char* heading_key, const std::vector<std::string>& ids) {
    ImGui::Dummy(px(0, 4));
    ImGui::PushFont(app_.font.bold, 0);
    ImGui::TextUnformatted(tr(heading_key).c_str());
    ImGui::PopFont();
    ImGui::Separator();
    if (ids.empty())
        dim(tr("assets.nothing"));
    for (const auto& id : ids) {
        const auto* const one = list_.find(id);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float side = ImGui::GetTextLineHeight();
        if (!one) {
            dim(id);
            continue;
        }
        if (ImGui::Selectable(
                ("      " + one->title + "   " + tr("assets.one." + one->kind) + "##" + id).c_str(),
                false, ImGuiSelectableFlags_AllowDoubleClick)) {
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                open_next_ = id;
            else
                choose_next_ = id;
        }
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x + px(4), at.y + side / 2 - px(4)),
                                                  ImVec2(at.x + px(12), at.y + side / 2 + px(4)),
                                                  resource_colour(one->kind), px(2));
    }
}

void resource_panel::inspector() {
    const auto* const found = list_.find(chosen_);
    if (!found)
        return;
    const resource one = *found;
    // (A file repaired or changed by something else is shown as it is now.)
    if (const auto now = clock_type::now(); now - stamped_ >= between_looks) {
        stamped_ = now;
        if (stamp_of(chosen_) != stamp_)
            make_again();
    }
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float tall = ImGui::GetTextLineHeight() * 2 + px(6);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x, at.y + px(3)),
                                              ImVec2(at.x + px(4), at.y + tall),
                                              resource_colour(one.kind), px(2));
    ImGui::Indent(px(12));
    ImGui::PushFont(app_.font.bold, 17);
    ImGui::TextUnformatted(one.title.c_str());
    ImGui::PopFont();
    dim(tr("assets.one." + one.kind) + (one.title == one.name ? "" : "   " + one.name));
    ImGui::Unindent(px(12));
    ImGui::Dummy(px(0, 2));
    if (one.kind == "scene" || one.kind == "room" || one.kind == "conversation" ||
        one.kind == "encounter" || one.kind == "system") {
        if (ImGui::Button(tr("assets.open_it").c_str()))
            open_next_ = one.id();
        same_line_if_fits(button_width(tr("assets.menu.unstar").c_str()));
    }
    if (ImGui::Button(
            tr(has(marks_.starred, one.id()) ? "assets.menu.unstar" : "assets.menu.star").c_str()))
        star(one.id());
    same_line_if_fits(button_width(tr("assets.close").c_str()));
    const bool close = ImGui::Button(tr("assets.close").c_str());
    ImGui::Dummy(px(0, 4));

    preview(one);

    if (!one.files.empty()) {
        ImGui::Dummy(px(0, 4));
        ImGui::PushFont(app_.font.bold, 0);
        ImGui::TextUnformatted(tr("assets.files").c_str());
        ImGui::PopFont();
        ImGui::Separator();
        for (const auto& file : one.files) {
            std::error_code error;
            const auto bytes = fs::file_size(on_.pack.dir() / path_of(file), error);
            dim(error ? file : file + "   " + tr("inspector.bytes", {std::to_string(bytes)}));
        }
    }
    const auto users = uses().find(one.id());
    links("assets.used_by", users == uses().end() ? std::vector<std::string>{} : users->second);
    std::vector<std::string> used;
    for (const auto& [id, by] : uses())
        if (has(by, one.id()))
            used.push_back(id);
    if (!used.empty())
        links("assets.uses", used);
    over_ = over_ || ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows |
                                            ImGuiHoveredFlags_AllowWhenBlockedByActiveItem |
                                            ImGuiHoveredFlags_AllowWhenBlockedByPopup);
    if (close)
        forget();
}

core::result<void> resource_panel::draw_big(const resource& one, const resource_look& look) {
    // (What the game or the standard library throws is an error like another.)
    try {
        if (!viewer_)
            viewer_ = std::make_unique<resource_viewer>(on_.pack, gpu_);
        const auto drawn = viewer_->picture(one, look);
        if (!drawn)
            return std::unexpected(drawn.error());
        upload(big_, *drawn);
    } catch (const std::exception& thrown) {
        return core::fail(core::errc::io, tr("assets.error.failed", {thrown.what()}));
    }
    big_of_ = one.id();
    drawn_ = look;
    return {};
}

namespace {

/// The size a picture has in the Inspector: as wide as the panel, and no taller than wide.
ImVec2 fitted(int width, int height, bool larger) {
    const float room = panel_width();
    float scale = std::min(room / static_cast<float>(width), room / static_cast<float>(height));
    if (!larger)
        scale = std::min(scale, 4 * ui_scale());
    return {std::floor(static_cast<float>(width) * scale),
            std::floor(static_cast<float>(height) * scale)};
}

} // namespace

void resource_panel::preview(const resource& one) {
    const auto now = clock_type::now();
    // (A long wait, as while the game is loaded, is not made up for.)
    const double passed =
        std::min(std::chrono::duration<double>(now - std::exchange(last_, now)).count(), .1);
    if (running_)
        ticks_ += passed * ticks_a_second;
    if (one.kind == "sound" || one.kind == "music") {
        // (As loud as it is in the game already: see `resource_sound`.)
        player_.draw(one.id(), [&] { return made_of(one); }, {}, panel_width(), px(84), at_once_);
        return;
    }
    if (one.kind == "particle") {
        // (Its own sliders; a copy just made is shown next.)
        if (const auto copy = app_.particles().editor(one.name))
            choose_next_ = "particle:" + *copy;
        else
            dim(tr("particles.change_note"));
        return;
    }
    if (one.kind == "script") {
        if (const auto text = on_.pack.read(one.name); text && *text) {
            // (The start of a long one: it is read here, not written.)
            const std::string shown = (**text).substr(0, 6000);
            ImGui::BeginChild("text", ImVec2(0, px(320)), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_HorizontalScrollbar);
            ImGui::PushFont(app_.font.mono, readable(13));
            ImGui::TextUnformatted(shown.c_str(), shown.c_str() + shown.size());
            ImGui::PopFont();
            ImGui::EndChild();
        }
        return;
    }
    if (!trouble_.empty()) {
        dim(trouble_);
        return;
    }
    if (one.kind == "model" || one.kind == "system") {
        if (turning_ && gpu_ && one.kind == "model")
            look_.yaw = std::fmod(look_.yaw + passed * 24, 360.0);
        if (!look_.clip.empty() || !look_.says.empty() || look_.move >= 0)
            look_.tick = static_cast<std::int64_t>(ticks_);
        turning_preview(one);
        if (one.kind == "model") {
            clips_of_model(one);
            face_of_model(one);
            sprite_maker(one, passed);
        }
    } else if (one.kind == "scene" || one.kind == "movement") {
        moving_preview(one);
    } else if (one.kind == "sprite") {
        ticks_ += running_ ? 0 : passed * ticks_a_second;
        sprite_preview(one);
    } else {
        if (big_of_ != one.id())
            if (const auto ok = draw_big(one, look_); !ok) {
                trouble_ = ok.error().message;
                return;
            }
        if (one.kind == "picture")
            ImGui::Image(reinterpret_cast<ImTextureID>(big_.held),
                         fitted(big_.width, big_.height, false));
        else
            ImGui::Image(reinterpret_cast<ImTextureID>(big_.held),
                         fitted(big_.width, big_.height, true));
    }
}

/// A model or a star system: turned by dragging it, nearer and farther by the wheel.
void resource_panel::turning_preview(const resource& one) {
    const bool same = big_of_ == one.id() && drawn_.yaw == look_.yaw && drawn_.down == look_.down &&
                      drawn_.away == look_.away && drawn_.clip == look_.clip &&
                      drawn_.shapes == look_.shapes && drawn_.says == look_.says &&
                      drawn_.move == look_.move && drawn_.tick == look_.tick;
    if (!same)
        if (const auto ok = draw_big(one, look_); !ok) {
            trouble_ = ok.error().message;
            return;
        }
    const ImVec2 size = fitted(big_.width, big_.height, true);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("turned", size);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(big_.held), at,
                                         ImVec2(at.x + size.x, at.y + size.y));
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsItemActive() && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        turning_ = false;
        look_.yaw = std::fmod(look_.yaw + static_cast<double>(io.MouseDelta.x) * .5, 360.0);
        look_.down =
            std::clamp(look_.down + static_cast<double>(io.MouseDelta.y) * .4, -89.0, 89.0);
    }
    if (ImGui::IsItemHovered() && io.MouseWheel != 0)
        look_.away =
            std::clamp(look_.away * std::pow(.88, static_cast<double>(io.MouseWheel)), .3, 6.0);
    dim(tr("assets.turn_hint"));
    if (gpu_ && one.kind == "model")
        ImGui::Checkbox(tr("assets.turns").c_str(), &turning_);
    if (one.radius > 0)
        dim(tr("assets.radius", {std::to_string(one.radius)}));
}

/// The clips of a model, of which one is played, and the names of its parts.
void resource_panel::clips_of_model(const resource& one) {
    if (moves_.is_null()) {
        const auto told = run_command(on_, "resource.show", {{"name", one.id()}});
        moves_ = told ? *told : json::object();
    }
    const json clips = moves_.value("clips", json::array()),
               parts = moves_.value("parts", json::array());
    if (!clips.empty()) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("assets.clip").c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(px(190));
        if (ImGui::BeginCombo("##clip", look_.clip.empty() ? tr("assets.at_rest").c_str()
                                                           : look_.clip.c_str())) {
            const auto choose = [&](const std::string& name) {
                look_.clip = name;
                look_.move = -1;
                look_.tick = name.empty() ? -1 : 0;
                ticks_ = 0;
                running_ = !name.empty();
            };
            if (ImGui::Selectable(tr("assets.at_rest").c_str(), look_.clip.empty()))
                choose({});
            for (const auto& clip : clips) {
                const std::string name = clip.value("clip", std::string());
                const std::string line =
                    name + "   " +
                    tr("assets.at", {seconds(static_cast<std::int64_t>(clip.value("seconds", 0.0) *
                                                                       ticks_a_second),
                                             2)});
                if (ImGui::Selectable(line.c_str(), look_.clip == name))
                    choose(name);
            }
            ImGui::EndCombo();
        }
        if (!look_.clip.empty()) {
            ImGui::SameLine();
            if (ImGui::Button(tr(running_ ? "assets.pause" : "assets.play").c_str()))
                running_ = !running_;
            // (Where the clip is from, and its named moments with what is heard at them.)
            for (const auto& clip : clips) {
                if (clip.value("clip", std::string()) != look_.clip)
                    continue;
                if (clip.contains("from"))
                    dim(tr("assets.shared_clip", {clip["from"].get<std::string>()}));
                for (const auto& mark : clip.value("marks", json::array())) {
                    const auto at = seconds(
                        static_cast<std::int64_t>(mark.value("at", 0.0) * ticks_a_second), 2);
                    const auto name = mark.value("name", std::string());
                    dim(mark.contains("sound")
                            ? tr("assets.mark_heard", {at, name, mark["sound"].get<std::string>()})
                            : tr("assets.mark", {at, name}));
                }
            }
        }
    }
    if (!parts.empty() && ImGui::TreeNode(tr("assets.parts").c_str())) {
        for (const auto& part : parts)
            ImGui::BulletText("%s", part.get<std::string>().c_str());
        ImGui::TreePop();
    }
    for (const auto& why : moves_.value("says", json::array()))
        dim(why.get<std::string>());
    flight_of_model(one);
}

/// The shapes of a model's face, each on a slider, its expressions, and its mouth.
void resource_panel::face_of_model(const resource& one) {
    const json shapes = moves_.value("shapes", json::array()),
               looks = moves_.value("expressions", json::object());
    const bool mouth = moves_.contains("mouth");
    if (shapes.empty() && !mouth)
        return;
    if (!shapes.empty()) {
        const auto none = tr("assets.no_expression");
        ImGui::SetNextItemWidth(px(150));
        if (!looks.empty() &&
            ImGui::BeginCombo(tr("assets.expression").c_str(),
                              looks.contains(look_name_) ? look_name_.c_str() : none.c_str())) {
            if (ImGui::Selectable(none.c_str(), !looks.contains(look_name_)))
                look_name_.clear(), look_.shapes.clear();
            for (const auto& [name, of] : looks.items()) {
                if (!ImGui::Selectable(name.c_str(), name == look_name_))
                    continue;
                look_name_ = name;
                look_.shapes.clear();
                for (const auto& [shape, level] : of.items())
                    look_.shapes.emplace_back(shape, level.get<int>());
            }
            ImGui::EndCombo();
        }
        if (ImGui::TreeNodeEx(tr("assets.shapes").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            for (const auto& shape : shapes) {
                const auto name = shape.get<std::string>();
                const auto at =
                    std::ranges::find(look_.shapes, name, &std::pair<std::string, int>::first);
                int level = at == look_.shapes.end() ? 0 : at->second;
                ImGui::SetNextItemWidth(px(150));
                // (Farther than these it goes by typing.)
                if (!ImGui::SliderInt(name.c_str(), &level, 0, 100, "%d%%"))
                    continue;
                level = std::clamp(level, -100000, 100000);
                if (at == look_.shapes.end())
                    look_.shapes.emplace_back(name, level);
                else
                    at->second = level;
            }
            ImGui::TreePop();
        }
        ImGui::SetNextItemWidth(px(150));
        ImGui::InputTextWithHint("##look", tr("assets.expression_name").c_str(), &look_name_);
        ImGui::SameLine();
        ImGui::BeginDisabled(look_name_.empty());
        if (ImGui::Button(tr("assets.save_expression").c_str())) {
            json of = json::object();
            for (const auto& [shape, level] : look_.shapes)
                if (level != 0)
                    of[shape] = level;
            app_.run("resource.expression",
                     {{"name", one.id()}, {"expression", look_name_}, {"shapes", std::move(of)}});
            moves_ = nullptr;
        }
        ImGui::EndDisabled();
    }
    if (!mouth) {
        dim(tr("assets.no_mouth"));
        return;
    }
    bool talks = !look_.says.empty();
    if (ImGui::Checkbox(tr("assets.talks").c_str(), &talks)) {
        look_.says = talks ? tr("assets.talk_line") : std::string();
        running_ = talks || !look_.clip.empty() || look_.move >= 0;
        ticks_ = 0;
        if (!running_)
            look_.tick = -1;
    }
}

/// A scene or a movement, played as the game plays it.
void resource_panel::moving_preview(const resource& one) {
    if (running_)
        look_.tick = static_cast<std::int64_t>(ticks_);
    if (big_of_ != one.id() || drawn_.tick != look_.tick)
        if (const auto ok = draw_big(one, look_); !ok) {
            trouble_ = ok.error().message;
            return;
        }
    if (running_ && viewer_->ended()) {
        running_ = false;
        ticks_ = 0;
    }
    ImGui::Image(reinterpret_cast<ImTextureID>(big_.held), fitted(big_.width, big_.height, true));
    if (ImGui::Button(tr(running_ ? "assets.pause" : "assets.play").c_str()))
        running_ = !running_;
    ImGui::SameLine();
    if (ImGui::Button(tr("assets.from_start").c_str())) {
        ticks_ = 0;
        running_ = true;
    }
    if (look_.tick >= 0) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("assets.at", {seconds(look_.tick, 1)}).c_str());
    }
    if (one.kind == "movement")
        dim(tr(one.moves == "camera" ? "assets.moves_camera" : "assets.moves_body"));
}

/// A sprite, its frames one after another as its file times them.
void resource_panel::sprite_preview(const resource& one) {
    if (frames_.is_null()) {
        const auto text = on_.pack.read(one.files.front());
        const auto doc = text && *text ? json_at(**text, "frames") : core::result<json>(json());
        frames_ = doc && doc->is_array() ? *doc : json::array();
    }
    if (big_of_ != one.id()) {
        // (The whole sheet, of which a frame at a time is shown.)
        if (one.files.size() < 2 || frames_.empty()) {
            trouble_ = tr("assets.error.nothing_drawn");
            return;
        }
        const resource sheet{"picture", one.files[1], {}, {one.files[1]}, 0, {}, {}};
        resource_look whole;
        whole.size = 16384;
        if (const auto ok = draw_big(sheet, whole); !ok) {
            trouble_ = ok.error().message;
            return;
        }
        big_of_ = one.id();
    }
    const auto lasts = [](const json& frame) {
        const auto ticks = frame.is_object() ? frame.find("ticks") : frame.end();
        return frame.is_object() && ticks != frame.end() && ticks->is_number()
                   ? std::max(ticks->get<double>(), 1.0)
                   : 7.0;
    };
    double whole = 0;
    for (const auto& frame : frames_)
        whole += lasts(frame);
    double left = std::fmod(ticks_, whole);
    std::size_t shown = 0;
    while (shown + 1 < frames_.size() && left >= lasts(frames_[shown]))
        left -= lasts(frames_[shown++]);
    const json cut = frames_[shown].is_object() ? frames_[shown].value("cut", json()) : json();
    if (cut.is_array() && cut.size() == 4 &&
        std::ranges::all_of(cut, [](const json& n) { return n.is_number(); })) {
        const float x = cut[0].get<float>(), y = cut[1].get<float>(), w = cut[2].get<float>(),
                    h = cut[3].get<float>();
        const float wide = static_cast<float>(big_.width), high = static_cast<float>(big_.height);
        if (w >= 1 && h >= 1)
            ImGui::Image(reinterpret_cast<ImTextureID>(big_.held),
                         fitted(static_cast<int>(w), static_cast<int>(h), false),
                         ImVec2(x / wide, y / high), ImVec2((x + w) / wide, (y + h) / high));
    }
    dim(tr("assets.frame", {std::to_string(shown + 1), std::to_string(frames_.size())}));
}

// ---- its sound
// ----------------------------------------------------------------------------------------

/// What makes the sound ready. (With a project of its own: the panel's goes on being changed.)
sound_player::maker resource_panel::made_of(const resource& one) const {
    return [pack = on_.pack, one] { return resource_sound(pack, one); };
}

double resource_panel::sound_seconds() const {
    return player_.seconds(chosen_);
}

const std::string& resource_panel::trouble() const {
    const auto& of_sound = player_.trouble(chosen_);
    return of_sound.empty() ? trouble_ : of_sound;
}

} // namespace starspeed::studio
