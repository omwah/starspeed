#include "studio/window/layout_view.h"

#include "studio/window/strings.h"
#include "studio/window/theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui_internal.h>
#include <numbers>

namespace starspeed::studio {

namespace {

using layout::lens;
using layout::vec3;

constexpr int turn = 65536;
constexpr double farthest = 1000000; ///< the game's own limit of a place
constexpr double wide_enough = 1100; ///< a panel this wide has room for both kinds of view
constexpr double near_by = 100000;   ///< a world this near is shown where only they are laid out
constexpr double far_off = 1e30;     ///< (no limit)

vec3 at_of(const layout_item& one) {
    return {static_cast<double>(one.place[0]), static_cast<double>(one.place[1]),
            static_cast<double>(one.place[2])};
}

vec3 at_of(const layout_body& one) {
    return {one.at[0], one.at[1], one.at[2]};
}

/// Degrees of a 16-bit angle, from -180 to 180.
double degrees(int angle) {
    return static_cast<std::int16_t>(angle & (turn - 1)) * 360.0 / turn;
}

/// The angle of `deg` degrees, to the nearest 5.
int snapped(double deg) {
    const int out = static_cast<int>(std::lround(deg / 5)) * 5;
    return static_cast<int>(std::lround(((out % 360) + 360) % 360 * (turn / 360.0)));
}

/// A distance to the nearest 10 units, as the maps have always put ships.
double tens(double v) {
    return std::round(v / 10) * 10;
}

std::string whole(double v) {
    char out[32];
    std::snprintf(out, sizeof out, "%.0f", v);
    return out;
}

/// How far something is, in words short enough for a map.
std::string distance_words(double v) {
    const auto short_of = [](double n) {
        char out[32];
        std::snprintf(out, sizeof out, n < 100 ? "%.1f" : "%.0f", n);
        return std::string(out);
    };
    if (v >= 1e9)
        return tr("layout.thousand_millions", {short_of(v / 1e9)});
    if (v >= 1e6)
        return tr("layout.millions", {short_of(v / 1e6)});
    return whole(v);
}

/// A round distance for the grid's lines, `about` or more.
double round_step(double about) {
    double step = 500;
    while (step < about)
        step *= 2;
    return step;
}

/// Words with a shadow, over several lines where they are wider than `wrap` (0: never).
void words(ImDrawList* d, ImVec2 at, ImU32 ink, const std::string& text, float wrap = 0) {
    d->AddText(nullptr, 0, ImVec2(at.x + 1, at.y + 1), colour::back, text.c_str(), nullptr, wrap);
    d->AddText(nullptr, 0, at, ink, text.c_str(), nullptr, wrap);
}

/// Puts words in `room`, as near to `at` as they lie over none of those `taken`, and adds them to
/// those: beside, above or below, each time a line further. (Where none is free: at `at`.)
void words_clear(ImDrawList* d, ImVec2 at, ImU32 ink, const std::string& text, const ImRect& room,
                 std::vector<ImRect>& taken) {
    const ImVec2 size = ImGui::CalcTextSize(text.c_str());
    const auto held = [&](ImVec2 p) {
        return ImVec2(std::max(std::min(p.x, room.Max.x - size.x), room.Min.x),
                      std::max(std::min(p.y, room.Max.y - size.y), room.Min.y));
    };
    const auto box = [&](ImVec2 p) {
        return ImRect(p.x - px(3), p.y, p.x + size.x + px(3), p.y + size.y);
    };
    ImVec2 best = held(at);
    float least = 1e30f;
    const float line = size.y / 2;
    for (int down = -40; down <= 40; ++down)
        for (const float across : {0.0f, -size.x / 2, -size.x - px(10), size.x / 2}) {
            const ImVec2 p = held(ImVec2(at.x + across, at.y + static_cast<float>(down) * line));
            const float far = std::hypot((p.x - at.x) / 2, p.y - at.y);
            if (far < least &&
                std::ranges::none_of(taken, [&](const ImRect& r) { return r.Overlaps(box(p)); }))
                best = p, least = far;
        }
    taken.push_back(box(best));
    words(d, best, ink, text);
}

/// Words over the bottom of a view from `at` to `end`, as many lines as they need.
void words_below(ImDrawList* d, ImVec2 at, ImVec2 end, ImU32 ink, const std::string& text) {
    const float wrap = std::max(end.x - at.x - px(16), px(40));
    const float tall = ImGui::CalcTextSize(text.c_str(), nullptr, false, wrap).y;
    words(d, ImVec2(at.x + px(8), end.y - tall - px(5)), ink, text, wrap);
}

bool near_to(ImVec2 a, ImVec2 b, float within) {
    return std::hypot(a.x - b.x, a.y - b.y) <= within;
}

std::string body_words(const std::string& id) {
    return tr(id == "sys.sun"     ? "layout.sun"
              : id == "sys.world" ? "layout.world"
                                  : "layout.second");
}

ImU32 body_ink(const std::string& id) {
    return id == "sys.sun" ? colour::amber : colour::words;
}

} // namespace

layout_view::layout_view(const project& pack, SDL_Renderer* renderer,
                         std::shared_ptr<render::gpu_surface> gpu)
    : pack_(pack), renderer_(renderer), gpu_(std::move(gpu)) {
    maps_[1].from = view_from::side;
    maps_[1].plane = layout::from_side;
}

layout_view::~layout_view() {
    SDL_DestroyTexture(texture_);
}

void layout_view::fit() {
    fit_space_ = true;
    seat_ = false;
    for (auto& one : maps_)
        one.fit = true;
}

void layout_view::cancel() {
    grip_ = grip::none;
    held_ = -1;
    by_ = {};
}

void layout_view::forget() {
    cancel();
    scene_.reset();
    tried_ = false;
    shown_ = -1;
}

void layout_view::place_bodies(const games::supply::body_places& places) {
    if (places == places_)
        return;
    places_ = places;
    forget();
}

void layout_view::look(view_from from) {
    seat_ = from == view_from::seat;
    if (from == view_from::above)
        orbit_.yaw = 0, orbit_.down = 89;
    else if (from == view_from::side)
        orbit_.yaw = -90, orbit_.down = 4;
    else if (from == view_from::front)
        orbit_.yaw = 180, orbit_.down = 4;
}

std::optional<ImVec2> layout_view::handle(grip what, int who, bool map) const {
    for (const auto& one : marks_)
        if (one.what == what && one.who == who && one.map == map)
            return one.at;
    return std::nullopt;
}

void layout_view::load(const std::string& system) {
    if (tried_ && system == scene_system_)
        return;
    tried_ = true;
    scene_system_ = system;
    scene_.reset();
    scene_trouble_.clear();
    shown_ = -1;
    if (auto made = layout_scene::open(pack_, system, places_, gpu_))
        scene_ = std::move(*made);
    else
        scene_trouble_ = made.error().message;
}

std::vector<layout_item> layout_view::dragged(const std::vector<layout_item>& items) const {
    auto out = items;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int who = static_cast<int>(i);
        if ((grip_ == grip::move || grip_ == grip::raise) && picked_.contains(who))
            for (std::size_t k = 0; k < 3; ++k)
                out[i].place[k] = static_cast<int>(
                    std::clamp(out[i].place[k] + by_[k], -farthest, farthest));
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

/// A click on the ship `who`: with Shift or Ctrl it joins or leaves those chosen; else it is the
/// one chosen, and alone unless it was among them already (so that they can be dragged together).
void layout_view::choose(int who, int& chosen) {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyShift || io.KeyCtrl) {
        if (picked_.contains(who) && picked_.size() > 1) {
            picked_.erase(who);
            if (chosen == who)
                chosen = *picked_.begin();
        } else {
            picked_.insert(who);
            chosen = who;
        }
    } else {
        if (!picked_.contains(who))
            picked_ = {who};
        chosen = who;
    }
    last_chosen_ = chosen;
}

void layout_view::release(layout_edit& out) {
    const bool went = moved_ && (by_[0] != 0 || by_[1] != 0 || by_[2] != 0);
    if (went && (grip_ == grip::move || grip_ == grip::raise)) {
        out.kind = layout_edit::what::move;
        out.who.assign(picked_.begin(), picked_.end());
        for (std::size_t k = 0; k < 3; ++k)
            out.by[k] = static_cast<int>(by_[k]);
    } else if (went && grip_ == grip::body) {
        out.kind = layout_edit::what::body;
        out.body = body_.id;
        for (std::size_t k = 0; k < 3; ++k)
            out.to[k] = body_.at[k] + by_[k];
    } else if (moved_ && (grip_ == grip::heading || grip_ == grip::pitch)) {
        out.kind =
            grip_ == grip::heading ? layout_edit::what::heading : layout_edit::what::pitch;
        out.who = {held_};
        out.value = angle_;
    }
    cancel();
}

void layout_view::fit_space(const std::vector<layout_item>& items) {
    vec3 low = at_of(items.front()), high = low;
    for (const auto& one : items) {
        const vec3 p = at_of(one);
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    // (Where only the sun and worlds are laid out, the near ones are shown too.)
    if (ships_fixed_)
        for (const auto& one : bodies()) {
            const vec3 p = at_of(one);
            if (layout::length(p) > near_by)
                continue;
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
    orbit_.target = (low + high) * .5;
    orbit_.distance = std::clamp(layout::length(high - low) * 1.25 + 5000, 4000.0, 2000000.0);
    orbit_.yaw = 25;
    orbit_.down = 32;
}

layout_edit layout_view::frame(const std::vector<layout_item>& items, const std::string& system,
                               bool editable, int& chosen) {
    layout_edit out;
    if (items.empty())
        return out;
    // (A ship chosen elsewhere, in the inspector's list, is the only one chosen here.)
    if (chosen != last_chosen_ || (chosen >= 0 && !picked_.contains(chosen))) {
        picked_.clear();
        if (chosen >= 0)
            picked_.insert(chosen);
        last_chosen_ = chosen;
    }
    std::erase_if(picked_, [&](int who) { return who >= static_cast<int>(items.size()); });
    if (held_ >= static_cast<int>(items.size()))
        cancel();

    now_ = mode_.value_or(ImGui::GetContentRegionAvail().x >= px(wide_enough) ? mode::both
                                                                              : mode::space);
    bar();
    const ImVec2 left = ImGui::GetContentRegionAvail();
    marks_.clear();
    load(system);

    const float gap = px(6);
    if (now_ == mode::space) {
        space(left, items, editable, chosen, out);
    } else if (now_ == mode::maps) {
        const float above = std::floor(left.y * .62f);
        map(0, ImVec2(left.x, above), items, editable, chosen, out);
        map(1, ImVec2(left.x, std::max(px(60), left.y - above - gap)), items, editable, chosen,
            out);
    } else {
        const float wide = std::floor(left.x * .62f);
        ImGui::BeginGroup();
        space(ImVec2(wide, left.y), items, editable, chosen, out);
        ImGui::EndGroup();
        ImGui::SameLine(0, gap);
        ImGui::BeginGroup();
        const float above = std::floor(left.y * .58f);
        map(0, ImVec2(left.x - wide - gap, above), items, editable, chosen, out);
        map(1, ImVec2(left.x - wide - gap, std::max(px(60), left.y - above - gap)), items, editable,
            chosen, out);
        ImGui::EndGroup();
    }
    return out;
}

void layout_view::bar() {
    bool first_pick = true;
    const auto pick = [&](const char* key, mode m) {
        if (!first_pick)
            same_line_if_fits(check_width(tr(key).c_str()));
        first_pick = false;
        if (ImGui::RadioButton(tr(key).c_str(), now_ == m))
            mode_ = now_ = m;
    };
    pick("layout.space", mode::space);
    pick("layout.maps", mode::maps);
    pick("layout.both", mode::both);
    same_line_if_fits(button_width(tr("encounter.fit").c_str()), px(14));
    if (ImGui::Button(tr("encounter.fit").c_str()))
        fit();
    if (!player_fixed_) {
        same_line_if_fits(check_width(tr("layout.lock").c_str()));
        ImGui::Checkbox(tr("layout.lock").c_str(), &locked_);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("layout.lock_tip").c_str());
    }
    if (now_ != mode::maps) {
        bool first = true;
        const auto button = [&](const char* key, view_from from) {
            if (!first)
                same_line_if_fits(button_width(tr(key).c_str()));
            first = false;
            if (ImGui::Button(tr(key).c_str()))
                look(from);
        };
        button("layout.above", view_from::above);
        button("layout.side", view_from::side);
        button("layout.front", view_from::front);
        button("layout.seat", view_from::seat);
    }
}

// ---- the 3D view ------------------------------------------------------------------------------

void layout_view::space(ImVec2 size, const std::vector<layout_item>& items, bool editable,
                        int& chosen, layout_edit& out) {
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    size.x = std::max(size.x, px(64));
    size.y = std::max(size.y, px(64));
    ImGui::InvisibleButton("##space", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered(), activated = ImGui::IsItemActivated(),
               let_go = ImGui::IsItemDeactivated();
    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->AddRectFilled(corner, ImVec2(corner.x + size.x, corner.y + size.y), colour::back, px(4));
    const auto trouble = [&](const std::string& what) {
        d->AddText(nullptr, 0, ImVec2(corner.x + px(10), corner.y + px(10)), colour::amber,
                   what.c_str(), nullptr, size.x - px(20));
    };
    if (!scene_) {
        trouble(scene_trouble_);
        return;
    }
    if (fit_space_ && grip_ == grip::none) {
        fit_space(items);
        fit_space_ = false;
    }
    ImGuiIO& io = ImGui::GetIO();
    const auto shown = dragged(items);

    // The camera: orbiting, or in the player's seat.
    vec3 eye = orbit_.eye(), forward = orbit_.forward(), right = orbit_.right(), up = orbit_.up();
    double far = orbit_.distance;
    if (seat_) {
        const auto& own = shown.front();
        const double h = degrees(own.heading), p = degrees(own.pitch);
        forward = layout::nose(h, p);
        right = {std::cos(layout::rad(h)), -std::sin(layout::rad(h)), 0};
        up = layout::nose(h, p + 90);
        eye = at_of(own) + forward * (own.size * .5) + up * (own.size * .2);
        far = 10000;
    }

    layout_shot shot;
    for (std::size_t i = 0; i < shown.size(); ++i) {
        const auto& one = shown[i];
        shot.ships.push_back({one.species, one.kind, one.place, one.heading, one.pitch,
                              !(seat_ && i == 0)});
    }
    const auto round = [](const vec3& v) {
        return std::array<int, 3>{static_cast<int>(std::lround(v.x)),
                                  static_cast<int>(std::lround(v.y)),
                                  static_cast<int>(std::lround(v.z))};
    };
    shot.eye = round(eye);
    shot.aim = round(eye + forward * std::max(1000.0, far));
    const content::image* const picture = scene_->picture(shot);
    if (!picture) {
        trouble(scene_->trouble());
        return;
    }
    if (shown_ != scene_->drawn() || !texture_) {
        shown_ = scene_->drawn();
        if (!texture_ || texture_w_ != picture->width || texture_h_ != picture->height) {
            SDL_DestroyTexture(texture_);
            texture_w_ = picture->width;
            texture_h_ = picture->height;
            texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                         SDL_TEXTUREACCESS_STATIC, texture_w_, texture_h_);
        }
        if (texture_ && picture->format == content::pixel_format::rgba8)
            SDL_UpdateTexture(texture_, nullptr, picture->pixels.data(), picture->width * 4);
    }
    // The picture, as large as fits, in the middle.
    const float by = std::min(size.x / static_cast<float>(picture->width),
                              size.y / static_cast<float>(picture->height));
    const ImVec2 extent(static_cast<float>(picture->width) * by,
                        static_cast<float>(picture->height) * by);
    const ImVec2 at(corner.x + (size.x - extent.x) / 2, corner.y + (size.y - extent.y) / 2);
    const ImVec2 end(at.x + extent.x, at.y + extent.y);
    if (texture_)
        d->AddImage(reinterpret_cast<ImTextureID>(texture_), at, end);

    const lens view{eye, right, up, forward, extent.x, extent.y, scene_->squash()};
    const auto screen = [&](const vec3& p) -> std::optional<ImVec2> {
        const auto q = view.project(p);
        if (!q)
            return std::nullopt;
        return ImVec2(at.x + static_cast<float>(q->x), at.y + static_cast<float>(q->y));
    };
    const auto line = [&](vec3 a, vec3 b, ImU32 ink, float thick = 1) {
        // (A line that passes behind the camera is cut where it does.)
        const double da = layout::dot(a - eye, forward), db = layout::dot(b - eye, forward);
        constexpr double near = lens::near * 2;
        if (da < near && db < near)
            return;
        if (da < near)
            a = a + (b - a) * ((near - da) / (db - da));
        if (db < near)
            b = b + (a - b) * ((near - db) / (da - db));
        const auto p = screen(a), q = screen(b);
        if (p && q)
            d->AddLine(*p, *q, ink, px(thick));
    };
    d->PushClipRect(at, end, true);

    // The grid, level, at height 0.
    double reach = 8000;
    for (const auto& one : shown)
        reach = std::max({reach, std::abs(one.place[0] - orbit_.target.x) + 3000,
                          std::abs(one.place[1] - orbit_.target.y) + 3000});
    const double step = round_step(reach / 8);
    const double cx = std::round(orbit_.target.x / step) * step,
                 cy = std::round(orbit_.target.y / step) * step,
                 half = std::ceil(reach / step) * step;
    for (double v = -half; v <= half + 1; v += step) {
        const double x = cx + v, y = cy + v;
        line({x, cy - half, 0}, {x, cy + half, 0},
             faded(colour::dim, std::abs(x) < 1 ? .55f : .22f));
        line({cx - half, y, 0}, {cx + half, y, 0},
             faded(colour::dim, std::abs(y) < 1 ? .55f : .22f));
    }

    // The distances round the player's ship, on its level.
    std::vector<std::optional<ImVec2>> ring_at;
    std::vector<ImRect> taken; // (by words and ships, which no distance's words lie over)
    for (std::size_t i = 0; i < rings_.size() && !seat_; ++i) {
        const auto& ring = rings_[i];
        const vec3 middle = at_of(shown.front());
        constexpr int parts = 72;
        const auto along = [&](int part) {
            const double angle = layout::rad(part * 360.0 / parts);
            return middle + vec3{std::sin(angle) * ring.radius, std::cos(angle) * ring.radius, 0};
        };
        for (int part = 0; part < parts; ++part)
            line(along(part), along(part + 1), faded(ring.ink, .8f), 1.5f);
        // (Each at another place round. Their words come after the ships' own.)
        ring_at.push_back(screen(along(static_cast<int>(5 + i * 7) % parts)));
    }

    const ImVec2 mouse = io.MousePos;
    int under = -1;
    grip on = grip::none;
    const auto handle_at = [&](grip what, int who, ImVec2 p, float within) {
        marks_.push_back({what, who, false, p});
        if (near_to(mouse, p, hit(within)))
            under = who, on = what;
    };

    // The sun and worlds, marked while they may be dragged (the picture itself shows them).
    const auto worlds = bodies();
    if (!locked_ && !seat_)
        for (std::size_t i = 0; i < worlds.size(); ++i) {
            const auto c = screen(at_of(worlds[i]));
            if (!c)
                continue;
            const ImU32 ink = body_ink(worlds[i].id);
            d->AddCircle(*c, px(9), ink, 0, px(2));
            words(d, ImVec2(c->x + px(12), c->y - px(7)), ink, body_words(worlds[i].id));
            if (editable)
                handle_at(grip::body, static_cast<int>(i), *c, 12);
        }

    for (std::size_t i = 0; i < shown.size(); ++i) {
        const int who = static_cast<int>(i);
        const auto& one = shown[i];
        if (seat_ && who == 0)
            continue;
        const vec3 p = at_of(one), foot{p.x, p.y, 0};
        const bool picked = picked_.contains(who);
        const ImU32 ink = one.wrong ? colour::bad : one.ink;
        // Its drop line to the grid.
        line(p, foot, faded(ink, .8f), 1.5f);
        line(foot - vec3{step * .06, 0, 0}, foot + vec3{step * .06, 0, 0}, ink, 2);
        line(foot - vec3{0, step * .06, 0}, foot + vec3{0, step * .06, 0}, ink, 2);
        const auto seen = view.project(p);
        if (!seen)
            continue;
        const ImVec2 c(at.x + static_cast<float>(seen->x), at.y + static_cast<float>(seen->y));
        const float r = std::max(px(9), static_cast<float>(one.size * view.focal() / seen->depth));
        if (picked)
            d->AddCircle(c, r + px(3), colour::cream, 0, px(2));
        if (who == 0 || one.wrong || r < px(12))
            d->AddCircle(c, r, ink, 0, px(1.5f));
        std::string label = (one.wrong ? "! " : "") + one.label;
        if (one.place[2] != 0)
            label += "  " + tr(one.place[2] > 0 ? "layout.up_by" : "layout.down_by",
                               {whole(std::abs(one.place[2]))});
        const ImVec2 beside(c.x + std::min(r, px(60)) * .7f + px(6), c.y + px(6));
        words(d, beside, picked ? colour::cream : ink, label);
        const ImVec2 long_as = ImGui::CalcTextSize(label.c_str());
        taken.emplace_back(beside.x, beside.y, beside.x + long_as.x, beside.y + long_as.y);
        taken.emplace_back(c.x - std::min(r, px(60)), c.y - std::min(r, px(60)),
                           c.x + std::min(r, px(60)), c.y + std::min(r, px(60)));
        // Its nose.
        if (const auto tip = screen(p + layout::nose(degrees(one.heading), degrees(one.pitch)) *
                                            std::max(one.size * 1.6, 400.0)))
            d->AddLine(c, *tip, ink, px(2));
        // (A ship that stays where it is takes no hold from a world behind it.)
        if (!ships_fixed_ && !(player_fixed_ && who == 0))
            // (`handle_at` takes a usual size's reach.)
            handle_at(grip::move, who, c, std::min(r, px(40)) / std::max(ui_scale(), 1.0f));
    }

    for (std::size_t i = 0; i < ring_at.size(); ++i)
        if (ring_at[i])
            words_clear(d, ImVec2(ring_at[i]->x + px(5), ring_at[i]->y - px(7)), rings_[i].ink,
                        rings_[i].label,
                        ImRect(at.x + px(4), at.y + px(24), end.x - px(4), end.y - px(24)), taken);

    // The handles of the ship chosen.
    const int main = chosen;
    if (editable && !ships_fixed_ && main >= 0 && main < static_cast<int>(shown.size()) &&
        !(seat_ && main == 0)) {
        const auto& one = shown[static_cast<std::size_t>(main)];
        const vec3 p = at_of(one);
        if (const auto seen = view.project(p)) {
            const ImVec2 c(at.x + static_cast<float>(seen->x), at.y + static_cast<float>(seen->y));
            // (64 points of the usual size, at any zoom.)
            const double ring = static_cast<double>(px(64)) * seen->depth / view.focal();
            const double h = degrees(one.heading);
            // Turning: a level ring with a knob where the nose is.
            for (int a = 0; a < 360; a += 10)
                line(p + layout::nose(a, 0) * ring, p + layout::nose(a + 10, 0) * ring,
                     faded(colour::camera, .7f), 1.5f);
            // Nose up or down: a half circle, outside the ring.
            for (int a = -90; a < 90; a += 10)
                line(p + layout::nose(h, a) * (ring * 1.5),
                     p + layout::nose(h, a + 10) * (ring * 1.5), faded(colour::words, .7f), 1.5f);
            if (const auto k = screen(p + layout::nose(h, 0) * ring)) {
                d->AddCircleFilled(*k, px(7), colour::camera);
                d->AddCircle(*k, px(7), colour::back);
                handle_at(grip::heading, main, *k, 10);
            }
            if (const auto k = screen(p + layout::nose(h, degrees(one.pitch)) * (ring * 1.5))) {
                d->AddRectFilled(ImVec2(k->x - px(6), k->y - px(6)),
                                 ImVec2(k->x + px(6), k->y + px(6)), colour::words, px(2));
                handle_at(grip::pitch, main, *k, 10);
            }
            // Up and down: a double arrow above the ship.
            const ImVec2 a(c.x, c.y - px(52));
            d->AddLine(c, ImVec2(a.x, a.y + px(14)), faded(colour::cream, .6f));
            d->AddRectFilled(ImVec2(a.x - px(9), a.y - px(15)), ImVec2(a.x + px(9), a.y + px(15)),
                             faded(colour::back, .85f), px(4));
            d->AddTriangleFilled(ImVec2(a.x, a.y - px(13)), ImVec2(a.x - px(7), a.y - px(3)),
                                 ImVec2(a.x + px(7), a.y - px(3)), colour::cream);
            d->AddTriangleFilled(ImVec2(a.x, a.y + px(13)), ImVec2(a.x + px(7), a.y + px(3)),
                                 ImVec2(a.x - px(7), a.y + px(3)), colour::cream);
            handle_at(grip::raise, main, a, 14);
        }
    }
    words(d, ImVec2(at.x + px(8), at.y + px(6)), colour::dim,
          seat_ ? tr("layout.seat_words") : tr("layout.grid_words", {whole(step)}),
          std::max(end.x - at.x - px(16), px(40)));
    words_below(d, at, end, colour::dim,
                tr(editable && !ships_fixed_ ? "layout.space_hint" : "layout.space_hint_read"));
    if (grip_ == grip::none && hovered) {
        if (on == grip::raise)
            ImGui::SetTooltip("%s", tr("layout.raise_tip").c_str());
        else if (on == grip::heading)
            ImGui::SetTooltip("%s", tr("layout.heading_tip").c_str());
        else if (on == grip::pitch)
            ImGui::SetTooltip("%s", tr("layout.pitch_tip").c_str());
    }
    d->PopClipRect();

    // ---- the pointer ----
    if (hovered && io.MouseWheel != 0 && !seat_)
        orbit_.distance = std::clamp(orbit_.distance * std::pow(.85, io.MouseWheel), 600.0,
                                     4000000.0);
    if (activated) {
        pane_ = -1;
        moved_ = false;
        by_ = {};
        from_screen_ = mouse;
        if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            grip_ = grip::pan;
        } else if (on == grip::none) {
            grip_ = grip::orbit;
        } else if (on == grip::body) {
            body_ = worlds[static_cast<std::size_t>(under)];
            out.pressed = body_.id;
            grip_ = grip::body;
            held_ = -1;
            const auto hit = view.on_level(mouse.x - at.x, mouse.y - at.y, body_.at[2]);
            from_ = hit ? *hit : at_of(body_);
        } else {
            if (on == grip::move)
                choose(under, chosen);
            held_ = under;
            grip_ = editable && !ships_fixed_ && picked_.contains(under) ? on : grip::none;
            if (grip_ != grip::none) {
                const auto& one = items[static_cast<std::size_t>(under)];
                angle_ = on == grip::pitch ? one.pitch : one.heading;
                const auto hit = view.on_level(mouse.x - at.x, mouse.y - at.y, one.place[2]);
                from_ = hit ? *hit : at_of(one);
            }
        }
    }
    const bool mine = grip_ != grip::none && pane_ == -1;
    if (mine) {
        moved_ = moved_ || !near_to(mouse, from_screen_, 3);
        const ImVec2 delta = io.MouseDelta;
        // (A move across the level: by the crossing of the pointer's way with it; seen level,
        // where the grid is a line, across the picture only.)
        const auto across = [&](const vec3& p) {
            const auto hit = view.on_level(mouse.x - at.x, mouse.y - at.y, p.z);
            const auto start = view.on_level(from_screen_.x - at.x, from_screen_.y - at.y, p.z);
            if (hit && start) {
                by_ = {tens(hit->x - start->x), tens(hit->y - start->y), 0};
            } else {
                const double depth = std::max(lens::near, layout::dot(p - eye, forward));
                const double went = (mouse.x - from_screen_.x) * depth / view.focal();
                by_ = {tens(right.x * went), tens(right.y * went), 0};
            }
        };
        if (grip_ == grip::orbit && moved_) {
            seat_ = false;
            orbit_.yaw = std::fmod(orbit_.yaw + delta.x * .35, 360.0);
            orbit_.down = std::clamp(orbit_.down + delta.y * .35, -89.0, 89.0);
        } else if (grip_ == grip::pan && moved_) {
            seat_ = false;
            const double per = orbit_.distance / view.focal();
            orbit_.target = orbit_.target - orbit_.right() * (delta.x * per) +
                            orbit_.up() * (delta.y * per);
        } else if (grip_ == grip::body && moved_) {
            across(at_of(body_));
        } else if (held_ >= 0 && moved_) {
            const auto& one = items[static_cast<std::size_t>(held_)];
            const vec3 p = at_of(one);
            const double depth = std::max(lens::near, layout::dot(p - eye, forward));
            if (grip_ == grip::move) {
                across(p);
            } else if (grip_ == grip::raise) {
                const double level = std::max(.35, std::abs(up.z));
                by_ = {0, 0,
                       tens((from_screen_.y - mouse.y) * depth / view.focal() / level)};
            } else {
                // The angle whose knob is nearest the pointer; of two as near, the one nearer
                // to what it was.
                const double ring = static_cast<double>(px(64)) * depth / view.focal();
                const bool heading = grip_ == grip::heading;
                double best = 1e30;
                const int was = angle_;
                for (int a = heading ? 0 : -90; a <= (heading ? 355 : 90); a += 5) {
                    const auto k = screen(
                        p + (heading ? layout::nose(a, 0) * ring
                                     : layout::nose(degrees(one.heading), a) * (ring * 1.5)));
                    if (!k)
                        continue;
                    const int value = snapped(a);
                    const int apart = std::abs(static_cast<std::int16_t>(value - was));
                    const double score =
                        std::hypot(mouse.x - k->x, mouse.y - k->y) + apart * .0001;
                    if (score < best)
                        best = score, angle_ = value;
                }
            }
        }
    }
    if (hovered && editable && !ships_fixed_ && on == grip::none &&
        ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        if (const auto hit = view.on_level(mouse.x - at.x, mouse.y - at.y, 0)) {
            out.kind = layout_edit::what::add;
            out.by = {static_cast<int>(tens(hit->x)), static_cast<int>(tens(hit->y)), 0};
            cancel();
            return;
        }
    }
    if (let_go && mine) {
        // (A click on nothing, not a drag, chooses the encounter itself.)
        if (grip_ == grip::orbit && !moved_) {
            picked_.clear();
            chosen = last_chosen_ = -1;
        }
        release(out);
    }
}

// ---- the flat maps ----------------------------------------------------------------------------

void layout_view::map(int number, ImVec2 size, const std::vector<layout_item>& items,
                      bool editable, int& chosen, layout_edit& out) {
    flat& m = maps_[static_cast<std::size_t>(number)];
    ImGui::PushID(number);
    // Which way it is looked at.
    const float began = ImGui::GetCursorPosY();
    constexpr const char* names[] = {"layout.above", "layout.side", "layout.front"};
    constexpr layout::plane planes[] = {layout::from_above, layout::from_side,
                                        layout::from_front};
    const auto name =
        m.free ? tr("layout.any_angle") : tr(names[static_cast<std::size_t>(m.from)]);
    ImGui::SetNextItemWidth(px(120));
    if (ImGui::BeginCombo("##from", name.c_str())) {
        for (int i = 0; i < 3; ++i)
            if (ImGui::Selectable(tr(names[i]).c_str(),
                                  !m.free && static_cast<int>(m.from) == i)) {
                m.from = static_cast<view_from>(i);
                m.plane = planes[i];
                m.free = false;
                m.fit = true;
            }
        if (ImGui::Selectable(tr("layout.any_angle").c_str(), m.free)) {
            m.free = true;
            m.plane = {30, 45};
            m.fit = true;
        }
        ImGui::EndCombo();
    }
    bool everything = false;
    if (!player_fixed_) {
        same_line_if_fits(button_width(tr("layout.everything").c_str()));
        everything = ImGui::Button(tr("layout.everything").c_str());
    }
    if (m.free) {
        float t = static_cast<float>(m.plane.turn), l = static_cast<float>(m.plane.tilt);
        const float wide = std::max(px(60), (size.x - px(90)) / 2);
        ImGui::SetNextItemWidth(wide);
        if (ImGui::SliderFloat((tr("layout.turn") + "##turn").c_str(), &t, -180, 180, "%.0f"))
            m.plane.turn = t;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(wide);
        if (ImGui::SliderFloat((tr("layout.tilt") + "##tilt").c_str(), &l, 0, 90, "%.0f"))
            m.plane.tilt = l;
    }
    size.y = std::max(px(40), size.y - (ImGui::GetCursorPosY() - began));
    size.x = std::max(size.x, px(64));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##map", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered(), activated = ImGui::IsItemActivated(),
               let_go = ImGui::IsItemDeactivated();
    ImGui::PopID();
    ImGuiIO& io = ImGui::GetIO();
    const vec3 right = m.plane.right(), up = m.plane.up();
    const auto shown = dragged(items);
    const auto worlds = bodies();

    // (Every frame until moved by hand, as the panel finds its size only after a few.)
    // (The ships, and the sun and worlds that are no farther than `reach` from the middle.)
    const auto fit_to = [&](double reach) {
        std::vector<vec3> all;
        for (const auto& one : shown)
            all.push_back(at_of(one));
        for (const auto& b : worlds)
            if (layout::length(at_of(b)) <= reach)
                all.push_back(at_of(b));
        for (const auto& ring : rings_)
            for (const vec3& way : {right, up})
                for (const double far : {ring.radius, -ring.radius})
                    all.push_back(at_of(shown.front()) + way * far);
        double lx = 1e30, hx = -1e30, ly = 1e30, hy = -1e30;
        for (const auto& p : all) {
            lx = std::min(lx, layout::dot(p, right)), hx = std::max(hx, layout::dot(p, right));
            ly = std::min(ly, layout::dot(p, up)), hy = std::max(hy, layout::dot(p, up));
        }
        m.middle = right * ((lx + hx) / 2) + up * ((ly + hy) / 2);
        m.scale = std::min(size.x / std::max(8000.0, (hx - lx) * 1.1 + 5000),
                           size.y / std::max(8000.0, (hy - ly) * 1.1 + 5000));
    };
    if (everything) {
        fit_to(far_off);
        m.fit = false;
    } else if (m.fit && grip_ == grip::none) {
        fit_to(ships_fixed_ ? near_by : 0);
    }

    const ImVec2 centre(at.x + size.x / 2, at.y + size.y / 2);
    const auto screen = [&](const vec3& p) {
        const vec3 off = p - m.middle;
        return ImVec2(centre.x + static_cast<float>(layout::dot(off, right) * m.scale),
                      centre.y - static_cast<float>(layout::dot(off, up) * m.scale));
    };
    const auto world = [&](ImVec2 p) {
        return m.middle + right * ((p.x - centre.x) / m.scale) +
               up * ((centre.y - p.y) / m.scale);
    };

    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 end(at.x + size.x, at.y + size.y);
    d->AddRectFilled(at, end, colour::back, px(4));
    d->PushClipRect(at, end, true);
    // a grid of round distances, about 80 points apart
    const double step = round_step(px(70) / m.scale);
    for (int axis = 0; axis < 2; ++axis) {
        const double middle = layout::dot(m.middle, axis == 0 ? right : up);
        const double half = (axis == 0 ? size.x : size.y) / 2 / m.scale;
        for (double v = std::ceil((middle - half) / step) * step; v <= middle + half; v += step) {
            const auto off = static_cast<float>((v - middle) * m.scale);
            const ImU32 ink = std::abs(v) < step / 2 ? colour::line : faded(colour::line, .45f);
            if (axis == 0)
                d->AddLine(ImVec2(centre.x + off, at.y), ImVec2(centre.x + off, end.y), ink);
            else
                d->AddLine(ImVec2(at.x, centre.y - off), ImVec2(end.x, centre.y - off), ink);
        }
    }
    words(d, ImVec2(at.x + px(8), at.y + px(6)), colour::faint,
          tr("layout.map_grid", {distance_words(step)}));

    // The distances round the player's ship: the same from every side. (Their words come after the
    // ships' own, and lie over none of them.)
    std::vector<ImVec2> ring_at;
    std::vector<ImRect> taken;
    for (std::size_t i = 0; i < rings_.size(); ++i) {
        const auto& ring = rings_[i];
        const ImVec2 c = screen(at_of(shown.front()));
        const auto r = static_cast<float>(ring.radius * m.scale);
        d->AddCircle(c, r, faded(ring.ink, .8f), 0, px(1.5f));
        const auto angle = static_cast<float>(layout::rad(25 + 35.0 * static_cast<double>(i)));
        ring_at.emplace_back(c.x + r * std::sin(angle) + px(5), c.y - r * std::cos(angle) - px(7));
    }

    const ImVec2 mouse = io.MousePos;
    int under = -1, under_body = -1;
    bool on_tip = false;
    // The star system's sun and worlds: where they are, or at the map's edge the way to them,
    // with how far they are from your ship.
    std::vector<ImVec4> written; // (where their words are, so that none lies over another)
    for (std::size_t i = 0; i < worlds.size(); ++i) {
        const auto& b = worlds[i];
        ImVec2 c = screen(at_of(b));
        const bool off = c.x < at.x + px(10) || c.x > end.x - px(10) || c.y < at.y + px(10) ||
                         c.y > end.y - px(10);
        const ImU32 ink = body_ink(b.id);
        if (off) {
            const float dx = c.x - centre.x, dy = c.y - centre.y;
            const float k = std::min((size.x / 2 - px(12)) / std::max(std::abs(dx), 1e-3f),
                                     (size.y / 2 - px(12)) / std::max(std::abs(dy), 1e-3f));
            c = ImVec2(centre.x + dx * k, centre.y + dy * k);
            const float length = std::max(std::hypot(dx, dy), 1e-3f);
            const ImVec2 u(dx / length, dy / length);
            d->AddTriangleFilled(ImVec2(c.x + u.x * px(9), c.y + u.y * px(9)),
                                 ImVec2(c.x - u.y * px(6), c.y + u.x * px(6)),
                                 ImVec2(c.x + u.y * px(6), c.y - u.x * px(6)), ink);
        } else {
            const float r = std::max(px(6), static_cast<float>(b.radius * m.scale));
            d->AddCircle(c, r, ink, 0, px(locked_ ? 2.0f : 3.0f));
            if (number == 0)
                marks_.push_back({grip::body, static_cast<int>(i), true, c});
            if (!locked_ && near_to(mouse, c, std::min(std::max(r, hit(9)), px(40))))
                under_body = static_cast<int>(i);
        }
        const std::string label =
            body_words(b.id) + "  " +
            distance_words(layout::length(at_of(b) - at_of(shown.front())));
        const ImVec2 text = ImGui::CalcTextSize(label.c_str());
        ImVec2 where(
            std::clamp(c.x + px(10), at.x + px(4), std::max(at.x + px(4), end.x - text.x - px(4))),
            std::clamp(c.y - px(7), at.y + px(22),
                       std::max(at.y + px(22), end.y - text.y - px(22))));
        const float way = where.y > centre.y ? -1.0f : 1.0f;
        for (std::size_t k = 0; k < written.size(); ++k)
            for (const auto& r : written)
                if (where.x < r.z && where.x + text.x > r.x && where.y < r.w &&
                    where.y + text.y > r.y)
                    where.y = way > 0 ? r.w + 1 : r.y - text.y - 1;
        written.push_back({where.x, where.y, where.x + text.x, where.y + text.y});
        words(d, where, ink, label);
    }

    const bool turns = m.plane.tilt < 60; // (a heading is turned where the map shows it)
    for (std::size_t i = 0; i < shown.size(); ++i) {
        const int who = static_cast<int>(i);
        const auto& one = shown[i];
        const ImVec2 c = screen(at_of(one));
        const float r = std::max(px(4), static_cast<float>(one.size * m.scale));
        const ImU32 ink = one.wrong ? colour::bad : one.ink;
        const bool picked = picked_.contains(who);
        d->AddCircleFilled(c, r, faded(ink, .28f), 0);
        d->AddCircle(c, r, ink, 0, px(picked ? 3.0f : 1.5f));
        if (one.wrong) // (not by colour alone)
            d->AddText(ImVec2(c.x - px(3), c.y - px(7)), colour::cream, "!");
        const vec3 n = layout::nose(degrees(one.heading), degrees(one.pitch));
        const auto nx = static_cast<float>(layout::dot(n, right)),
                   ny = static_cast<float>(layout::dot(n, up));
        const float length = std::max(r + px(14), px(20));
        const ImVec2 tip(c.x + nx * length, c.y - ny * length);
        d->AddLine(c, tip, ink, px(2));
        d->AddCircleFilled(tip, px(who == chosen && turns ? 5.0f : 2.5f), ink);
        const ImVec2 beside(c.x + r + px(4), c.y + px(2));
        words(d, beside, picked ? colour::cream : colour::dim, one.label);
        const ImVec2 long_as = ImGui::CalcTextSize(one.label.c_str());
        taken.emplace_back(beside.x, beside.y, beside.x + long_as.x, beside.y + long_as.y);
        taken.emplace_back(c.x - r, c.y - r, c.x + r, c.y + r);
        if (number == 0 && !(player_fixed_ && who == 0)) {
            marks_.push_back({grip::move, who, true, c});
            if (who == chosen && turns)
                marks_.push_back({grip::heading, who, true, tip});
        }
        if (ships_fixed_ || (player_fixed_ && who == 0))
            continue;
        if (near_to(mouse, c, std::max(r, hit(9))))
            under = who, on_tip = false;
        else if (turns && who == chosen && near_to(mouse, tip, hit(8)))
            under = who, on_tip = true;
    }
    for (const auto& r : written)
        taken.emplace_back(r.x, r.y, r.z, r.w);
    for (std::size_t i = 0; i < ring_at.size(); ++i)
        words_clear(d, ring_at[i], rings_[i].ink, rings_[i].label,
                    ImRect(at.x + px(4), at.y + px(24), end.x - px(4), end.y - px(24)), taken);
    if (grip_ == grip::box && pane_ == number)
        d->AddRect(ImVec2(std::min(from_screen_.x, mouse.x), std::min(from_screen_.y, mouse.y)),
                   ImVec2(std::max(from_screen_.x, mouse.x), std::max(from_screen_.y, mouse.y)),
                   colour::cream);
    words_below(d, at, end, colour::faint,
                tr(editable && !ships_fixed_ ? "layout.map_hint" : "layout.map_hint_read"));
    d->PopClipRect();

    if (hovered && io.MouseWheel != 0) {
        m.fit = false;
        m.scale = std::clamp(m.scale * std::pow(1.2, io.MouseWheel), 1e-10, 2.0);
    }
    if (activated) {
        pane_ = number;
        moved_ = false;
        by_ = {};
        from_screen_ = mouse;
        from_ = world(mouse);
        if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            grip_ = grip::pan;
        } else if (on_tip && editable && !ships_fixed_) {
            grip_ = grip::heading;
            held_ = under;
            angle_ = items[static_cast<std::size_t>(under)].heading;
        } else if (under >= 0) {
            choose(under, chosen);
            held_ = under;
            grip_ = editable && !ships_fixed_ && picked_.contains(under) ? grip::move : grip::none;
        } else if (under_body >= 0 && editable) {
            body_ = worlds[static_cast<std::size_t>(under_body)];
            out.pressed = body_.id;
            held_ = -1;
            grip_ = grip::body;
        } else if (io.KeyShift || io.KeyCtrl) {
            grip_ = grip::box;
        } else {
            picked_.clear();
            chosen = last_chosen_ = -1;
        }
    }
    const bool mine = grip_ != grip::none && pane_ == number;
    if (mine) {
        moved_ = moved_ || !near_to(mouse, from_screen_, 3);
        if (grip_ == grip::pan) {
            m.fit = false;
            m.middle = m.middle - right * (io.MouseDelta.x / m.scale) +
                       up * (io.MouseDelta.y / m.scale);
        } else if ((grip_ == grip::move || grip_ == grip::body) && moved_) {
            // (The map stays as it is while something is put in its place.)
            m.fit = false;
            const vec3 way = world(mouse) - from_;
            by_ = {tens(way.x), tens(way.y), tens(way.z)};
        } else if (grip_ == grip::heading && moved_) {
            const ImVec2 c = screen(at_of(items[static_cast<std::size_t>(held_)]));
            // (The pointer's way, from the map's plane back to a heading over the level.)
            const vec3 way = right * (mouse.x - c.x) + up * (c.y - mouse.y);
            angle_ = snapped(std::atan2(way.x, way.y) * 180 / std::numbers::pi);
        }
    }
    if (editable && !ships_fixed_ && hovered && under < 0 && !m.free &&
        m.from == view_from::above && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        const vec3 p = world(mouse);
        out.kind = layout_edit::what::add;
        out.by = {static_cast<int>(tens(p.x)), static_cast<int>(tens(p.y)), 0};
        cancel();
        return;
    }
    if (let_go && mine) {
        if (grip_ == grip::box) {
            for (std::size_t i = player_fixed_ ? 1 : 0; i < shown.size(); ++i) {
                const ImVec2 c = screen(at_of(shown[i]));
                if (c.x >= std::min(from_screen_.x, mouse.x) &&
                    c.x <= std::max(from_screen_.x, mouse.x) &&
                    c.y >= std::min(from_screen_.y, mouse.y) &&
                    c.y <= std::max(from_screen_.y, mouse.y)) {
                    picked_.insert(static_cast<int>(i));
                    if (!picked_.contains(chosen))
                        chosen = static_cast<int>(i);
                    last_chosen_ = chosen;
                }
            }
        }
        release(out);
    }
}

} // namespace starspeed::studio
