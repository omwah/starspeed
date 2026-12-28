#include "studio/window/layout_view.h"

#include "studio/window/layout_draw.h"
#include "studio/window/strings.h"
#include "studio/window/theme.h"
#include "studio/window/view_controls.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <imgui_internal.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <system_error>

namespace starspeed::studio {

using namespace drawn;
using layout::vec3;

namespace {

constexpr double nudge_wait = .6;   ///< seconds after the last arrow key until the move is made
constexpr double slow_wait = .15;   ///< a slow picture is drawn only so often (seconds)
constexpr float beside_least = 560; ///< a panel this wide has room for the composed view as well
constexpr const char* look_words[] = {"behind", "cockpit", "free"};
constexpr const char* look_file = "composed_view.json";

} // namespace

std::optional<layout_view::box> box_called(std::string_view word) {
    constexpr std::string_view all[] = {"grid", "above", "side", "front", "composed_edit"};
    const auto at = std::ranges::find(all, word);
    if (at == std::end(all))
        return std::nullopt;
    return static_cast<layout_view::box>(at - std::begin(all));
}

std::optional<layout_view::from> look_called(std::string_view word) {
    for (int i = 0; i < 3; ++i)
        if (word == look_words[i])
            return static_cast<layout_view::from>(i);
    return std::nullopt;
}

layout_view::layout_view(const project& pack, SDL_Renderer* renderer,
                         std::shared_ptr<render::gpu_surface> gpu)
    : pack_(pack), renderer_(renderer), gpu_(std::move(gpu)) {
    boxes_[1].kind = box::above;
}

layout_view::~layout_view() {
    for (const auto& one : pictures_)
        SDL_DestroyTexture(one.texture);
}

void layout_view::fit() {
    for (auto& one : boxes_)
        one.fit = true, one.everything = false;
}

void layout_view::fit_composed() {
    turn_ = tip_ = 0;
    zoom_ = 1;
    free_set_ = false;
}

void layout_view::cancel() {
    grip_ = grip::none;
    held_ = -1;
    by_ = {};
    nudged_ = {};
}

void layout_view::forget() {
    cancel();
    scene_.reset();
    tried_ = false;
    for (auto& one : pictures_)
        one.drawn = -1;
    composed_items_.clear();
    for (auto& one : boxes_)
        one.drawn_items.clear();
}

void layout_view::place_bodies(const games::supply::body_places& places) {
    if (places == places_)
        return;
    places_ = places;
    forget();
}

void layout_view::show(int number, box kind) {
    auto& one = boxes_[static_cast<std::size_t>(number)];
    if (one.kind == kind)
        return;
    if (pane_ == number)
        cancel();
    one.kind = kind;
    one.fit = true;
}

void layout_view::look(from where) {
    still_asked_ = false;
    if (from_ == where)
        return;
    // (The free view begins from where the last one stood.)
    if (where == from::free && !free_set_ && !items_.empty() && scene_) {
        const auto was = sight_of(items_.front());
        look_freely(was.eye, was.eye + was.forward * 1000);
    }
    from_ = where;
    if (kept_in_.empty())
        return;
    // (Not being able to keep it costs nothing but the choice at the next start.)
    std::error_code error;
    std::filesystem::create_directories(kept_in_, error);
    std::ofstream out(kept_in_ / look_file, std::ios::binary | std::ios::trunc);
    out << nlohmann::json{{"composed_view", look_words[static_cast<int>(where)]}}.dump() << '\n';
}

void layout_view::remember_in(const std::filesystem::path& dir) {
    kept_in_ = dir;
    if (dir.empty())
        return;
    std::ifstream in(dir / look_file, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto read = nlohmann::json::parse(text, nullptr, false);
    if (read.is_object() && read.contains("composed_view") && read["composed_view"].is_string())
        if (const auto kept = look_called(read["composed_view"].get<std::string>()))
            from_ = *kept;
}

void layout_view::look_freely(const vec3& eye, const vec3& aim) {
    const vec3 way = aim - eye;
    const double far = std::max(layout::length(way), 1.0);
    const auto to = seen_from_end(way * (-1 / far), free_.yaw);
    free_.yaw = to.yaw;
    free_.down = to.down;
    // (It turns about a place as far off as your ship.)
    const double about =
        items_.empty() ? far
                       : std::clamp(layout::length(at_of(items_.front()) - eye), 1500.0, 2000000.0);
    free_.distance = about;
    free_.target = eye + free_.forward() * about;
    free_set_ = true;
}

std::optional<ImVec2> layout_view::handle(grip what, int who, int number) const {
    for (const auto& one : marks_)
        if (one.what == what && one.who == who && one.number == number)
            return one.at;
    return std::nullopt;
}

void layout_view::load(const std::string& system) {
    if (tried_ && system == scene_system_)
        return;
    forget();
    tried_ = true;
    scene_system_ = system;
    scene_trouble_.clear();
    if (auto made = layout_scene::open(pack_, system, places_, gpu_))
        scene_ = std::move(*made);
    else
        scene_trouble_ = made.error().message;
}

std::vector<layout_item> layout_view::dragged() const {
    auto out = items_;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int who = static_cast<int>(i);
        const bool dragging = grip_ == grip::move || grip_ == grip::raise;
        if (picked_.contains(who) && !(player_fixed_ && who == 0))
            for (std::size_t k = 0; k < 3; ++k)
                out[i].place[k] = static_cast<int>(std::clamp(
                    out[i].place[k] + (dragging ? by_[k] : 0.0) + static_cast<double>(nudged_[k]),
                    -farthest_shown, farthest_shown));
        if (moved_ && who == held_ && grip_ == grip::heading)
            out[i].heading = angle_;
        if (moved_ && who == held_ && grip_ == grip::pitch)
            out[i].pitch = angle_;
    }
    return out;
}

std::vector<layout_body> layout_view::bodies() const {
    if (!scene_)
        return {};
    auto out = source_->get(scene_->bodies());
    if (grip_ == grip::body)
        for (auto& one : out)
            if (one.id == body_.id)
                for (std::size_t k = 0; k < 3; ++k)
                    one.at[k] = body_.at[k] + by_[k];
    return out;
}

// ---- where the composed view looks from
// -----------------------------------------------------------

layout::sight layout_view::sight_of(const layout_item& own) const {
    layout::sight out;
    if (!scene_)
        return out;
    out.squash = scene_->squash();
    const auto& cockpit = scene_->cockpit();
    if (cockpit) {
        out.width = cockpit->through.width;
        out.height = cockpit->through.height;
    }
    const auto whole_picture = [&](double fov) {
        out.left = out.top = 0;
        out.wide = out.width, out.high = out.height;
        out.cx = out.width / 2, out.cy = out.height / 2;
        out.focal = out.width / 2 / std::tan(layout::rad(fov) / 2);
    };
    const layout::ship_axes ship(degrees(own.heading), degrees(own.pitch));
    const vec3 at = at_of(own);
    if (from_ == from::cockpit) {
        out.right = ship.right, out.up = ship.up, out.forward = ship.ahead;
        if (cockpit) {
            const auto& through = cockpit->through;
            out.eye = at + ship.out({cockpit->eye[0], cockpit->eye[1], cockpit->eye[2]});
            out.left = through.left, out.top = through.top;
            out.wide = through.wide, out.high = through.high;
            out.cx = through.cx, out.cy = through.cy;
            out.focal = through.focal;
        } else {
            out.eye = at;
            whole_picture(90);
        }
        return out;
    }
    if (from_ == from::free) {
        whole_picture(layout::lens::fov);
        out.eye = free_.eye();
        out.look(free_.forward());
        return out;
    }
    const auto rig = scene_->behind(own.size);
    whole_picture(rig.fov);
    const vec3 eye{rig.at[0], rig.at[1], rig.at[2]},
        aim{rig.look_at[0], rig.look_at[1], rig.look_at[2]};
    // (Tipped about the level across the view, then turned about the ship's own up.)
    layout::sight still;
    still.look((aim - eye) * (1 / std::max(layout::length(aim - eye), 1.0)));
    const auto put = [&](const vec3& own_place) {
        return ship.out(layout::turned_about(layout::turned_about(own_place, still.right, -tip_),
                                             {0, 0, 1}, -turn_)) *
               zoom_;
    };
    const vec3 from_at = put(eye), way = put(aim) - from_at;
    out.eye = at + from_at * part_in_reach(at, from_at);
    out.look(way * (1 / std::max(layout::length(way), 1.0)));
    return out;
}

void layout_view::turn_composed(double yaw, double down) {
    if (from_ == from::free) {
        free_.yaw = std::fmod(free_.yaw + yaw, 360.0);
        free_.down = std::clamp(free_.down + down, -89.0, 89.0);
        return;
    }
    if (from_ != from::behind || !scene_ || items_.empty())
        return;
    turn_ = std::fmod(turn_ + yaw, 360.0);
    const auto rig = scene_->behind(items_.front().size);
    const vec3 way{rig.look_at[0] - rig.at[0], rig.look_at[1] - rig.at[1],
                   rig.look_at[2] - rig.at[2]};
    const double level =
        -std::asin(std::clamp(way.z / std::max(layout::length(way), 1.0), -1.0, 1.0)) * 180 /
        std::numbers::pi;
    tip_ = std::clamp(tip_ + down, -85 - level, 85 - level);
}

/// Has the composed view look from the end `way` of the ball to its middle.
void layout_view::look_from_end(const vec3& way) {
    if (from_ == from::free) {
        const auto to = seen_from_end(way, free_.yaw);
        free_.yaw = to.yaw, free_.down = to.down;
        return;
    }
    if (from_ != from::behind || !scene_ || items_.empty())
        return;
    const auto& own = items_.front();
    const layout::ship_axes ship(degrees(own.heading), degrees(own.pitch));
    const auto rig = scene_->behind(own.size);
    const vec3 still{rig.look_at[0] - rig.at[0], rig.look_at[1] - rig.at[1],
                     rig.look_at[2] - rig.at[2]};
    const auto was = seen_from_end(still * (-1 / std::max(layout::length(still), 1.0)), 0);
    const auto to = seen_from_end(ship.in(way), was.yaw + turn_);
    turn_ = to.yaw - was.yaw;
    tip_ = 0;
    turn_composed(0, to.down - was.down);
}

void layout_view::home(bool in_composed) {
    if (!in_composed) {
        fit();
        return;
    }
    if (from_ == from::free)
        free_fit_ = true;
    else
        turn_ = tip_ = 0, zoom_ = 1;
}

void layout_view::centre_on(int who) {
    if (who < 0 || who >= static_cast<int>(now_.size()))
        return;
    const vec3 at = at_of(now_[static_cast<std::size_t>(who)]);
    for (auto& one : boxes_) {
        one.fit = one.seat = false;
        one.eye.target = at;
        one.middle = at;
    }
}

// ---- choosing
// ---------------------------------------------------------------------------------------

/// A click on the ship `who`: with `add` it joins or leaves those chosen; else it is the one
/// chosen, and alone unless it was among them already (so that they can be dragged together).
void layout_view::click(int who, bool add) {
    if (!add) {
        if (!picked_.contains(who))
            picked_ = {who};
        *chosen_ = who;
    } else if (picked_.contains(who) && picked_.size() > 1) {
        picked_.erase(who);
        if (*chosen_ == who)
            *chosen_ = *picked_.begin();
    } else {
        picked_.insert(who);
        *chosen_ = who;
    }
    last_chosen_ = *chosen_;
}

/// Whether a picture that took `took` milliseconds and was drawn at `at` is left as it is while
/// something is dragged.
bool layout_view::holds_back(double took, double at) const {
    return grip_ != grip::none && took > slow_ && ImGui::GetTime() - at < slow_wait;
}

void layout_view::choose_none() {
    picked_.clear();
    *chosen_ = last_chosen_ = -1;
}

bool layout_view::put_nudged() {
    const auto by = std::exchange(nudged_, {});
    if (by == std::array<int, 3>{})
        return false;
    out_.kind = layout_edit::what::move;
    out_.by = by;
    out_.who.assign(picked_.begin(), picked_.end());
    if (player_fixed_)
        std::erase(out_.who, 0);
    return true;
}

layout_edit layout_view::take_nudged() {
    const auto kept = std::exchange(out_, {});
    put_nudged();
    return std::exchange(out_, kept);
}

void layout_view::release() {
    const bool went = moved_ && (by_[0] != 0 || by_[1] != 0 || by_[2] != 0);
    if (went && (grip_ == grip::move || grip_ == grip::raise)) {
        out_.kind = layout_edit::what::move;
        out_.who.assign(picked_.begin(), picked_.end());
        if (player_fixed_)
            std::erase(out_.who, 0);
        for (std::size_t k = 0; k < 3; ++k)
            out_.by[k] = static_cast<int>(by_[k]);
    } else if (went && grip_ == grip::body) {
        out_.kind = layout_edit::what::body;
        out_.body = body_.id;
        for (std::size_t k = 0; k < 3; ++k)
            out_.to[k] = body_.at[k] + by_[k];
    } else if (moved_ && (grip_ == grip::heading || grip_ == grip::pitch)) {
        out_.kind = grip_ == grip::heading ? layout_edit::what::heading : layout_edit::what::pitch;
        out_.who = {held_};
        out_.value = angle_;
    }
    cancel();
}

// ---- a frame
// ----------------------------------------------------------------------------------------

void layout_view::begin(const std::vector<layout_item>& items, const std::string& system,
                        bool editable, int& chosen) {
    out_ = {};
    chosen_ = &chosen;
    editable_ = editable;
    items_ = items;
    marks_.clear();
    pointed_ = std::exchange(pointing_, -1);
    over_ = -1;
    drawn_composed_ = false;
    // (A ship chosen elsewhere, in the inspector's list, is the only one chosen here.)
    if (chosen != last_chosen_ || (chosen >= 0 && !picked_.contains(chosen))) {
        put_nudged(); // (of those that were chosen)
        picked_.clear();
        if (chosen >= 0)
            picked_.insert(chosen);
        last_chosen_ = chosen;
    }
    const int count = static_cast<int>(items_.size());
    std::erase_if(picked_, [&](int who) { return who >= count; });
    if (held_ >= count)
        cancel();
    if (items_.empty())
        return;
    load(system);
    now_ = dragged();
    if (scene_ && with_composed()) {
        if (from_ == from::free && (free_fit_ || !free_set_)) {
            // (All the ships, seen a little from above and the left.)
            vec3 low = at_of(items_.front()), high = low;
            for (const auto& one : items_) {
                const vec3 p = at_of(one);
                low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
                high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
            }
            if (!free_set_)
                free_.yaw = 25, free_.down = 20;
            free_.target = (low + high) * .5;
            free_.distance = layout::length(high - low) * 1.2 + 3000;
            free_set_ = true;
        }
        free_fit_ = false;
        keep_in_reach(free_);
        plane_sight_ = sight_of(items_.front());
        sight_ = sight_of(now_.front());
    }
    worlds_ = bodies();
}

layout_edit layout_view::end() {
    if (!items_.empty())
        keys();
    chosen_ = &nobody_;
    return std::exchange(out_, {});
}

layout_edit layout_view::frame(const std::vector<layout_item>& items, const std::string& system,
                               bool editable, int& chosen) {
    begin(items, system, editable, chosen);
    if (items_.empty())
        return end();
    const ImVec2 room = ImGui::GetContentRegionAvail();
    if (!with_composed()) {
        boxes();
    } else if (room.x >= px(beside_least)) {
        const float gap = px(10), wide = std::floor((room.x - gap) * .52f);
        ImGui::BeginChild("##composed", ImVec2(wide, 0), 0, ImGuiWindowFlags_NoScrollWithMouse);
        composed();
        ImGui::EndChild();
        ImGui::SameLine(0, gap);
        ImGui::BeginChild("##boxes", ImVec2(0, 0), 0, ImGuiWindowFlags_NoScrollWithMouse);
        boxes();
        ImGui::EndChild();
    } else if (ImGui::BeginTabBar("##views")) {
        if (ImGui::BeginTabItem(tr("panel.edit").c_str())) {
            boxes();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr("panel.composed").c_str())) {
            composed();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    return end();
}

SDL_Texture* layout_view::put_picture(const content::image* picture, int view) {
    auto& kept = pictures_[static_cast<std::size_t>(view)];
    if (!picture || picture->format != content::pixel_format::rgba8)
        return nullptr;
    if (kept.drawn == scene_->drawn(view) && kept.texture)
        return kept.texture;
    kept.drawn = scene_->drawn(view);
    if (!kept.texture || kept.width != picture->width || kept.height != picture->height) {
        SDL_DestroyTexture(kept.texture);
        kept.width = picture->width;
        kept.height = picture->height;
        kept.texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                         SDL_TEXTUREACCESS_STATIC, kept.width, kept.height);
    }
    if (kept.texture)
        SDL_UpdateTexture(kept.texture, nullptr, picture->pixels.data(), picture->width * 4);
    return kept.texture;
}

// ---- the keys
// -----------------------------------------------------------------------------------------

void layout_view::keys() {
    const auto& io = ImGui::GetIO();
    if (over_ < 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        used_ = -1;
    if (over_ >= 0 && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
                       ImGui::IsMouseClicked(ImGuiMouseButton_Right) ||
                       ImGui::IsMouseClicked(ImGuiMouseButton_Middle)))
        used_ = over_;
    const int where = over_ >= 0 ? over_ : used_;
    const bool here =
        where >= 0 && !io.WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
    if (here) // (else the studio's own fields would take it)
        ImGui::SetKeyOwner(ImGuiKey_Tab, ImGui::GetID("##layout_keys"));
    const auto key = [](ImGuiKey one, bool again = false) {
        return ImGui::IsKeyPressed(one, again);
    };
    // What the arrows have moved is given once they rest, or before anything else is done.
    const bool pending = nudged_ != std::array<int, 3>{};
    if (pending) {
        nudge_left_ -= static_cast<double>(io.DeltaTime);
        if (nudge_left_ <= 0 || !here || io.KeyCtrl) {
            if (out_.kind == layout_edit::what::none)
                put_nudged();
            return;
        }
    }
    if (!here || io.KeyCtrl || io.KeyAlt || io.KeySuper)
        return;
    if (key(ImGuiKey_Escape)) {
        if (grip_ != grip::none || pending)
            cancel();
        else
            choose_none();
        return;
    }
    if (grip_ != grip::none || out_.kind != layout_edit::what::none)
        return;
    const int count = static_cast<int>(items_.size()), first = player_fixed_ ? 1 : 0;
    if (key(ImGuiKey_Tab, true) && !ships_fixed_ && count > first) {
        if (put_nudged())
            return;
        const int way = io.KeyShift ? -1 : 1, many = count - first;
        const int next = *chosen_ < first ? (way > 0 ? first : count - 1)
                                          : (*chosen_ - first + way + many) % many + first;
        picked_ = {next};
        *chosen_ = last_chosen_ = next;
        return;
    }
    if (key(ImGuiKey_F) && *chosen_ >= 0)
        centre_on(*chosen_);
    if (key(ImGuiKey_Home))
        home(where == composed_view);
    if (key(ImGuiKey_C) && with_composed())
        look(static_cast<from>((static_cast<int>(from_) + 1) % 3));
    if (!can_edit() || picked_.empty())
        return;
    if (key(ImGuiKey_Delete)) {
        out_.who.clear();
        for (const int who : picked_)
            if (who > 0) // (the player's ship stays)
                out_.who.push_back(who);
        nudged_ = {};
        if (!out_.who.empty())
            out_.kind = layout_edit::what::remove;
        return;
    }
    const auto way = [&](ImGuiKey more, ImGuiKey less) {
        return (key(more, true) ? 1 : 0) - (key(less, true) ? 1 : 0);
    };
    const std::array<int, 3> by{way(ImGuiKey_RightArrow, ImGuiKey_LeftArrow),
                                way(ImGuiKey_UpArrow, ImGuiKey_DownArrow),
                                way(ImGuiKey_PageUp, ImGuiKey_PageDown)};
    if (by == std::array<int, 3>{} || (picked_.size() == 1 && !can_move(*picked_.begin())))
        return;
    for (std::size_t k = 0; k < 3; ++k)
        nudged_[k] += by[k] * (io.KeyShift ? 100 : 10);
    nudge_left_ = nudge_wait;
}

} // namespace starspeed::studio
