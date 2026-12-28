// The editing boxes of the layout views: the 3D grid and the flat ones. Both show the world through
// a `pane`, so that what the pointer does is written once for all of them.

#include "studio/window/layout_draw.h"
#include "studio/window/layout_view.h"
#include "studio/window/strings.h"
#include "studio/window/theme.h"
#include "studio/window/view_controls.h"

#include <algorithm>
#include <cmath>
#include <imgui_internal.h>
#include <iterator>
#include <numbers>
#include <optional>

namespace starspeed::studio {

using namespace drawn;
using layout::lens;
using layout::vec3;

namespace {

constexpr float lowest_box = 180;     ///< a box is never lower than this where there are two
constexpr float two_wide = 396;       ///< two boxes need a panel this wide
constexpr double near_by = 100000;    ///< a world this near is shown where only they are laid out
constexpr double far_off = 1e30;      ///< (no limit)
constexpr double beyond_yours = 6000; ///< where a ship is placed with none chosen to go by
constexpr double seat_sees = 10000;   ///< how far ahead a look from the seat turns about

constexpr const char* box_names[] = {"layout.space", "layout.above", "layout.side", "layout.front",
                                     "layout.composed_edit"};

} // namespace

struct layout_view::pane {
    int number = 0;
    box kind = box::grid;
    ImVec2 at, end; ///< the part of the box that shows the world
    vec3 right, up, forward;
    // the 3D grid
    lens view;
    float by = 1; ///< points of the screen for one of the picture
    // a flat one
    vec3 middle;
    double scale = 1;
    ImVec2 centre;

    bool flat() const { return kind != box::grid; }
    ImVec2 mouse; ///< the pointer

    std::optional<ImVec2> screen(const vec3& p) const {
        if (flat()) {
            const vec3 off = p - middle;
            return ImVec2(centre.x + static_cast<float>(layout::dot(off, right) * scale),
                          centre.y - static_cast<float>(layout::dot(off, up) * scale));
        }
        const auto q = view.project(p);
        if (!q)
            return std::nullopt;
        return ImVec2(at.x + static_cast<float>(q->x) * by, at.y + static_cast<float>(q->y) * by);
    }
    /// Units of the world that a point of the screen takes at `p`.
    double per(const vec3& p) const {
        if (flat())
            return 1 / scale;
        return std::max(lens::near, layout::dot(p - view.eye, forward)) / (view.focal() * by);
    }
    /// A flat box's place under the screen's point, on the plane through its middle.
    vec3 under(ImVec2 p) const {
        return middle + right * ((p.x - centre.x) / scale) + up * ((centre.y - p.y) / scale);
    }
    /// Where the way through the screen's point crosses the level `z` (the 3D grid's).
    std::optional<vec3> on_level(ImVec2 p, double z) const {
        return view.on_level(static_cast<double>((p.x - at.x) / by),
                             static_cast<double>((p.y - at.y) / by), z);
    }
    /// How far what is at `held` goes when the pointer goes from `a` to `b`: over the level in the
    /// 3D grid (seen level, where the grid is a line, across the picture only), in the plane of a
    /// flat box.
    std::array<double, 3> across(ImVec2 a, ImVec2 b, const vec3& held) const {
        if (flat()) {
            const vec3 way = right * ((b.x - a.x) / scale) + up * ((a.y - b.y) / scale);
            return {tens(way.x), tens(way.y), tens(way.z)};
        }
        const auto start = on_level(a, held.z), to = on_level(b, held.z);
        if (start && to)
            return {tens(to->x - start->x), tens(to->y - start->y), 0};
        const double went = (b.x - a.x) * per(held);
        return {tens(right.x * went), tens(right.y * went), 0};
    }
    /// How far it goes up when the pointer goes `points` up.
    double raised(float points, const vec3& held) const {
        const double steep = std::abs(up.z);
        // (From above, where height is not seen, a point is a point.)
        const double level = flat() && steep < .35 ? 1 : std::max(.35, steep);
        return tens(static_cast<double>(points) * per(held) / level);
    }
    void line(ImDrawList* d, vec3 a, vec3 b, ImU32 ink, float thick = 1) const {
        if (!flat()) {
            // (A line that passes behind the camera is cut where it does.)
            const double da = layout::dot(a - view.eye, forward),
                         db = layout::dot(b - view.eye, forward);
            constexpr double near = lens::near * 2;
            if (da < near && db < near)
                return;
            if (da < near)
                a = a + (b - a) * ((near - da) / (db - da));
            if (db < near)
                b = b + (a - b) * ((near - db) / (da - db));
        }
        const auto p = screen(a), q = screen(b);
        if (p && q)
            d->AddLine(*p, *q, ink, px(thick));
    }
    ImRect inside() const { return {at.x + px(4), at.y + px(4), end.x - px(4), end.y - px(4)}; }
    bool has(ImVec2 p, float within = 0) const {
        return p.x > at.x + within && p.x < end.x - within && p.y > at.y + within &&
               p.y < end.y - within;
    }
    bool has_ball() const {
        return (kind == box::grid || kind == box::composed) && end.x - at.x > px(260) &&
               end.y - at.y > px(140);
    }
    ImVec2 ball() const { return {end.x - ball_radius() - px(10), at.y + ball_radius() + px(10)}; }
};

// ---- the panel
// --------------------------------------------------------------------------------------

void layout_view::bar() {
    if (ImGui::Button(tr("encounter.fit").c_str()))
        fit();
    if (!player_fixed_) {
        same_line_if_fits(check_width(tr("layout.lock").c_str()));
        ImGui::Checkbox(tr("layout.lock").c_str(), &locked_);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("layout.lock_tip").c_str());
    }
}

void layout_view::boxes() {
    if (items_.empty())
        return;
    bar();
    if (!scene_) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::amber);
        ImGui::TextWrapped("%s", scene_trouble_.c_str());
        ImGui::PopStyleColor();
        return;
    }
    const ImVec2 room = ImGui::GetContentRegionAvail();
    // (Said once under the boxes.)
    std::string hint = tr(can_edit()     ? "layout.edit_hint"
                          : ships_fixed_ ? "layout.bodies_hint"
                                         : "layout.read_hint");
    const auto shows_composed = [&](int count) {
        for (int i = 0; i < count; ++i)
            if (boxes_[static_cast<std::size_t>(i)].kind == box::composed)
                return true;
        return false;
    };
    const float gap = px(6), across_gap = px(10);
    const auto tall_of = [&](const std::string& text) {
        return ImGui::CalcTextSize(text.c_str(), nullptr, false, room.x).y;
    };
    const auto left_of = [&](const std::string& text) {
        return room.y - tall_of(text) - ImGui::GetStyle().ItemSpacing.y;
    };
    float left = left_of(hint);
    // Two boxes, under each other or in a wide and low panel beside each other; else one.
    const bool beside = room.x >= 2 * px(two_wide) && room.x > left * 1.5f;
    const bool two = beside || (room.x >= px(two_wide) && left >= 2 * px(lowest_box) + gap);
    boxes_shown_ = two ? 2 : 1;
    if (with_composed() && from_ == from::cockpit && shows_composed(boxes_shown_)) {
        hint += " " + tr("layout.seat_hint");
        left = left_of(hint);
    }
    if (beside) {
        const float wide = std::floor((room.x - across_gap) / 2);
        for (int i = 0; i < 2; ++i) {
            if (i > 0)
                ImGui::SameLine(0, across_gap);
            ImGui::BeginGroup();
            one_box(i, ImVec2(wide, left));
            ImGui::EndGroup();
        }
    } else if (two) {
        const float tall = std::floor((left - gap) / 2);
        one_box(0, ImVec2(room.x, tall));
        one_box(1, ImVec2(room.x, tall));
    } else {
        one_box(0, ImVec2(room.x, left));
    }
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", hint.c_str());
    ImGui::PopStyleColor();
}

/// The plane of a flat box. The last kind faces the way the composed view looks; where there is
/// none, any way it is turned.
layout::plane layout_view::plane_of(const shown_box& b) const {
    return b.kind == box::above  ? layout::from_above
           : b.kind == box::side ? layout::from_side
           : b.kind == box::front
               ? layout::from_front
               : layout::facing(with_composed() ? plane_sight_.forward : b.eye.forward());
}

void layout_view::look_from_seat(int number) {
    auto& b = boxes_[static_cast<std::size_t>(number)];
    if (items_.empty())
        return;
    const auto& own = items_.front();
    const double h = degrees(own.heading), up = degrees(own.pitch);
    b.eye.yaw = h, b.eye.down = std::clamp(-up, -89.0, 89.0);
    b.eye.distance = seat_sees;
    b.eye.target =
        at_of(own) + b.eye.forward() * (own.size * .5 + seat_sees) + b.eye.up() * (own.size * .2);
    b.fit = false, b.seat = true;
}

// ---- how a box sees the world
// -------------------------------------------------------------------------

void layout_view::fit_box(int number, ImVec2 size) {
    auto& b = boxes_[static_cast<std::size_t>(number)];
    // (The ships, the distances shown round yours, what the composed view is seen from, and the sun
    // and worlds that are no farther than `reach` from the middle.)
    const double reach = b.everything ? far_off : ships_fixed_ ? near_by : 0;
    const vec3 own = at_of(items_.front());
    std::vector<vec3> all;
    for (const auto& one : items_)
        all.push_back(at_of(one));
    for (const auto& one : worlds_)
        if (layout::length(at_of(one)) <= reach)
            all.push_back(at_of(one));
    if (with_composed() && !ships_fixed_ && layout::length(plane_sight_.eye - own) < 30000)
        all.push_back(plane_sight_.eye);
    if (b.kind == box::grid) {
        vec3 low = all.front(), high = low;
        for (const auto& p : all) {
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
        double wide = layout::length(high - low);
        for (const auto& ring : rings_)
            wide = std::max(wide, ring.radius * 1.4);
        b.eye.target = (low + high) * .5;
        b.eye.distance = std::clamp(wide * 1.05 + 3800, 4000.0, 4e6);
        keep_in_reach(b.eye);
        return;
    }
    const auto plane = plane_of(b);
    const vec3 right = plane.right(), up = plane.up();
    for (const auto& ring : rings_)
        for (const vec3& way : {right, up})
            for (const double far : {ring.radius, -ring.radius})
                all.push_back(own + way * far);
    double lx = 1e30, hx = -1e30, ly = 1e30, hy = -1e30;
    for (const auto& p : all) {
        lx = std::min(lx, layout::dot(p, right)), hx = std::max(hx, layout::dot(p, right));
        ly = std::min(ly, layout::dot(p, up)), hy = std::max(hy, layout::dot(p, up));
    }
    // (As far in as the ships are, so that it turns about them.)
    vec3 centre;
    for (const auto& one : items_)
        centre = centre + at_of(one) * (1.0 / static_cast<double>(items_.size()));
    const vec3 in{up.y * right.z - up.z * right.y, up.z * right.x - up.x * right.z,
                  up.x * right.y - up.y * right.x};
    b.middle = right * ((lx + hx) / 2) + up * ((ly + hy) / 2) + in * layout::dot(centre, in);
    b.scale = std::min(size.x / std::max(8000.0, (hx - lx) * 1.1 + 5000),
                       size.y / std::max(6000.0, (hy - ly) * 1.1 + 4000));
}

layout_view::pane layout_view::pane_of(int number, ImVec2 at, ImVec2 size) {
    auto& b = boxes_[static_cast<std::size_t>(number)];
    // (Every frame until moved by hand, as the panel finds its size only after a few.)
    if (b.fit && grip_ == grip::none)
        b.seat = false, fit_box(number, size);
    pane p;
    p.number = number;
    p.kind = b.kind;
    p.at = at;
    p.end = ImVec2(at.x + size.x, at.y + size.y);
    p.mouse = ImGui::GetIO().MousePos;
    if (p.flat()) {
        const auto plane = plane_of(b);
        p.right = plane.right(), p.up = plane.up();
        p.forward = {p.up.y * p.right.z - p.up.z * p.right.y,
                     p.up.z * p.right.x - p.up.x * p.right.z,
                     p.up.x * p.right.y - p.up.y * p.right.x};
        p.middle = b.middle;
        p.scale = b.scale;
        p.centre = ImVec2(at.x + size.x / 2, at.y + size.y / 2);
        return p;
    }
    // (While its picture is held back, the marks go by what that picture was drawn from.)
    b.eye.target.x = std::clamp<double>(b.eye.target.x, -farthest_look, farthest_look);
    b.eye.target.y = std::clamp<double>(b.eye.target.y, -farthest_look, farthest_look);
    b.eye.target.z = std::clamp<double>(b.eye.target.z, -farthest_look, farthest_look);
    keep_in_reach(b.eye);
    if (b.drawn_items.empty() || !holds_back(b.took, b.drawn_at))
        b.drawn_eye = b.eye, b.drawn_items = now_, b.drawn_at = ImGui::GetTime();
    const auto& eye = b.drawn_eye;
    p.right = eye.right(), p.up = eye.up(), p.forward = eye.forward();
    p.view = {eye.eye(), p.right, p.up, p.forward};
    p.view.squash = scene_->squash();
    return p;
}

// ---- drawing
// ------------------------------------------------------------------------------------------

void layout_view::draw_grid(const pane& p, ImDrawList* d, std::vector<ImRect>& taken) {
    const auto said = [&](const std::string& text, ImU32 ink, float wrap) {
        const ImVec2 at(p.at.x + px(8), p.at.y + px(6)),
            size = ImGui::CalcTextSize(text.c_str(), nullptr, false, wrap);
        words(d, at, ink, text, wrap);
        taken.emplace_back(at.x, at.y, at.x + size.x, at.y + size.y);
    };
    if (p.flat()) {
        // (Round distances, about 80 points apart.)
        const double step = round_step(px(70) / p.scale);
        const ImVec2 size(p.end.x - p.at.x, p.end.y - p.at.y);
        for (int axis = 0; axis < 2; ++axis) {
            const double middle = layout::dot(p.middle, axis == 0 ? p.right : p.up);
            const double half = (axis == 0 ? size.x : size.y) / 2 / p.scale;
            for (double v = std::ceil((middle - half) / step) * step; v <= middle + half;
                 v += step) {
                const auto off = static_cast<float>((v - middle) * p.scale);
                const ImU32 ink = std::abs(v) < step / 2 ? colour::line : faded(colour::line, .45f);
                if (axis == 0)
                    d->AddLine(ImVec2(p.centre.x + off, p.at.y), ImVec2(p.centre.x + off, p.end.y),
                               ink);
                else
                    d->AddLine(ImVec2(p.at.x, p.centre.y - off), ImVec2(p.end.x, p.centre.y - off),
                               ink);
            }
        }
        std::string text = tr("layout.map_grid", {distance_words(step)});
        if (p.kind == box::composed && with_composed())
            text += "   " + tr("layout.faces");
        const float wrap = std::max(
            p.end.x - p.at.x - px(16) - (p.has_ball() ? 2 * ball_radius() + px(16) : 0), px(40));
        said(text, colour::faint, wrap);
        return;
    }
    // Level, at height 0.
    const auto& eye = boxes_[static_cast<std::size_t>(p.number)].eye;
    double reach = 8000;
    for (const auto& one : now_)
        reach = std::max({reach, std::abs(one.place[0] - eye.target.x) + 3000,
                          std::abs(one.place[1] - eye.target.y) + 3000});
    const double step = round_step(reach / 8);
    const double cx = std::round(eye.target.x / step) * step,
                 cy = std::round(eye.target.y / step) * step, half = std::ceil(reach / step) * step;
    for (double v = -half; v <= half + 1; v += step) {
        const double x = cx + v, y = cy + v;
        p.line(d, {x, cy - half, 0}, {x, cy + half, 0},
               faded(colour::dim, std::abs(x) < 1 ? .55f : .22f));
        p.line(d, {cx - half, y, 0}, {cx + half, y, 0},
               faded(colour::dim, std::abs(y) < 1 ? .55f : .22f));
    }
    said(tr("layout.map_grid", {distance_words(step)}), colour::dim, 0);
}

/// Where the composed view is seen from, and how much it sees.
void layout_view::draw_camera(const pane& p, ImDrawList* d, std::vector<ImRect>& taken) {
    if (!with_composed())
        return;
    const ImU32 ink = colour::camera;
    if (p.kind == box::composed) {
        // (The line it looks along is a point here.)
        if (const auto c = p.screen(plane_sight_.eye)) {
            d->AddLine(ImVec2(c->x - px(12), c->y), ImVec2(c->x + px(12), c->y), ink, px(2));
            d->AddLine(ImVec2(c->x, c->y - px(12)), ImVec2(c->x, c->y + px(12)), ink, px(2));
        }
        return;
    }
    const auto eye = p.screen(sight_.eye);
    const auto corners = sight_.corners();
    if (p.flat()) {
        // The widest that the corners' ways are apart in this plane.
        if (!eye)
            return;
        const double fx = layout::dot(sight_.forward, p.right),
                     fy = layout::dot(sight_.forward, p.up);
        double least = 1, most = -1;
        bool open = std::hypot(fx, fy) > .35;
        for (const auto& way : corners) {
            const double x = layout::dot(way, p.right), y = layout::dot(way, p.up);
            const double on = x * fx + y * fy, off = x * fy - y * fx;
            open = open && on > .05;
            const double angle = std::atan2(off, on);
            least = std::min(least, angle), most = std::max(most, angle);
        }
        if (open) {
            const float far = 4 * std::max(p.end.x - p.at.x, p.end.y - p.at.y) +
                              std::hypot(eye->x - p.centre.x, eye->y - p.centre.y);
            const double turned = std::atan2(fx, fy);
            const auto side = [&](double angle) {
                return ImVec2(eye->x + far * static_cast<float>(std::sin(turned + angle)),
                              eye->y - far * static_cast<float>(std::cos(turned + angle)));
            };
            const ImVec2 a = side(least), b = side(most);
            d->AddTriangleFilled(*eye, a, b, faded(ink, .10f));
            d->AddLine(*eye, a, faded(ink, .8f), px(1.5f));
            d->AddLine(*eye, b, faded(ink, .8f), px(1.5f));
        }
    } else {
        // The four edges of what it sees, and a small frame before it.
        const double far = 60000, near = 60 * p.per(sight_.eye);
        std::array<vec3, 4> frame{};
        for (std::size_t i = 0; i < 4; ++i) {
            const vec3 way = corners[i] * (1 / layout::length(corners[i]));
            p.line(d, sight_.eye, sight_.eye + way * far, faded(ink, .55f), 1.5f);
            frame[i] = sight_.eye + way * near;
        }
        for (std::size_t i = 0; i < 4; ++i) {
            p.line(d, frame[i], frame[(i + 1) % 4], ink, 2);
            p.line(d, sight_.eye, frame[i], ink, 2);
        }
    }
    // (In the cockpit it stands on your ship, which has its own mark.)
    if (!eye || from_ == from::cockpit || !p.has(*eye))
        return;
    d->AddCircleFilled(*eye, px(6), ink);
    taken.emplace_back(eye->x - px(8), eye->y - px(8), eye->x + px(8), eye->y + px(8));
    words_clear(d, ImVec2(eye->x + px(12), eye->y - px(2)), ink, tr("layout.camera"), p.inside(),
                taken);
}

double layout_view::ring_of(const pane& p, const layout_item& one) const {
    // (As large at any zoom; more round a ship that is drawn larger.)
    const double per = p.per(at_of(one));
    return std::max(static_cast<double>(px(p.flat() ? 46 : 64)) * per,
                    one.size * (p.flat() ? 1 : drawn_size) + static_cast<double>(px(18)) * per);
}

bool layout_view::has_handle(const pane& p, grip what, const layout_item& one) const {
    if (!p.flat())
        return true;
    // (A ring or an arc seen edge-on is only a line.)
    if (what == grip::heading)
        return std::abs(p.forward.z) > .35;
    if (what == grip::pitch) {
        const vec3 across = layout::nose(degrees(one.heading) + 90, 0);
        return std::abs(layout::dot(p.forward, across)) > .35;
    }
    return p.up.z > .5;
}

void layout_view::draw_handles(const pane& p, ImDrawList* d, std::vector<ImRect>& taken) {
    const int main = *chosen_;
    if (main < 0 || main >= static_cast<int>(now_.size()) || !can_move(main))
        return;
    const auto& one = now_[static_cast<std::size_t>(main)];
    const vec3 at = at_of(one);
    const auto c = p.screen(at);
    if (!c)
        return;
    const auto keep = [&](ImVec2 q, float by) {
        taken.emplace_back(q.x - by, q.y - by, q.x + by, q.y + by);
    };
    const auto mark = [&](grip what, ImVec2 q) { marks_.push_back({what, main, p.number, q}); };
    const double ring = ring_of(p, one), h = degrees(one.heading);
    if (has_handle(p, grip::heading, one)) {
        // Turning: a level ring with a knob where the nose is.
        for (int a = 0; a < 360; a += 10) {
            p.line(d, at + layout::nose(a, 0) * ring, at + layout::nose(a + 10, 0) * ring,
                   faded(colour::camera, .7f), 1.5f);
            if (const auto q = p.screen(at + layout::nose(a, 0) * ring))
                keep(*q, px(4));
        }
        if (const auto k = p.screen(at + layout::nose(h, 0) * ring)) {
            d->AddCircleFilled(*k, px(7), colour::camera);
            d->AddCircle(*k, px(7), colour::back);
            mark(grip::heading, *k);
            keep(*k, px(9));
        }
    }
    if (has_handle(p, grip::pitch, one)) {
        // Nose up or down: a half circle, outside the ring.
        const double arc = ring * (p.flat() ? 1.25 : 1.5);
        for (int a = -90; a < 90; a += 10) {
            p.line(d, at + layout::nose(h, a) * arc, at + layout::nose(h, a + 10) * arc,
                   faded(colour::words, .7f), 1.5f);
            if (const auto q = p.screen(at + layout::nose(h, a) * arc))
                keep(*q, px(4));
        }
        if (const auto k = p.screen(at + layout::nose(h, degrees(one.pitch)) * arc)) {
            d->AddRectFilled(ImVec2(k->x - px(6), k->y - px(6)), ImVec2(k->x + px(6), k->y + px(6)),
                             colour::words, px(2));
            mark(grip::pitch, *k);
            keep(*k, px(9));
        }
    }
    if (has_handle(p, grip::raise, one)) {
        // Up and down: a double arrow above the ship.
        const float r = static_cast<float>(one.size * (p.flat() ? 1 : drawn_size) / p.per(at));
        const ImVec2 a(c->x, c->y - std::max(px(52), r + px(24)));
        d->AddLine(*c, ImVec2(a.x, a.y + px(14)), faded(colour::cream, .6f));
        d->AddRectFilled(ImVec2(a.x - px(9), a.y - px(15)), ImVec2(a.x + px(9), a.y + px(15)),
                         faded(colour::back, .85f), px(4));
        d->AddTriangleFilled(ImVec2(a.x, a.y - px(13)), ImVec2(a.x - px(7), a.y - px(3)),
                             ImVec2(a.x + px(7), a.y - px(3)), colour::cream);
        d->AddTriangleFilled(ImVec2(a.x, a.y + px(13)), ImVec2(a.x + px(7), a.y + px(3)),
                             ImVec2(a.x - px(7), a.y + px(3)), colour::cream);
        mark(grip::raise, a);
        keep(a, px(16));
    }
}

void layout_view::one_box(int number, ImVec2 size) {
    auto& b = boxes_[static_cast<std::size_t>(number)];
    ImGui::PushID(number);
    const float began = ImGui::GetCursorPosY();
    const auto name_of = [&](int kind) {
        return tr(static_cast<box>(kind) == box::composed && !with_composed() ? "layout.any_angle"
                                                                              : box_names[kind]);
    };
    float list = 0;
    for (int i = 0; i < static_cast<int>(std::size(box_names)); ++i)
        list = std::max(list, ImGui::CalcTextSize(name_of(i).c_str()).x);
    ImGui::SetNextItemWidth(list + ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().FramePadding.x +
                            px(4));
    if (ImGui::BeginCombo("##shows", name_of(static_cast<int>(b.kind)).c_str())) {
        for (int i = 0; i < static_cast<int>(std::size(box_names)); ++i) {
            const auto kind = static_cast<box>(i);
            if (ImGui::Selectable(name_of(i).c_str(), b.kind == kind))
                show(number, kind);
        }
        ImGui::EndCombo();
    }
    if (!player_fixed_) {
        same_line_if_fits(button_width(tr("layout.everything").c_str()));
        if (ImGui::Button(tr("layout.everything").c_str()))
            b.fit = b.everything = true;
    } else if (b.kind == box::grid) {
        same_line_if_fits(button_width(tr("layout.seat").c_str()));
        if (ImGui::Button(tr("layout.seat").c_str()))
            look_from_seat(number);
    }
    draw_box(number, ImVec2(size.x, size.y - (ImGui::GetCursorPosY() - began)));
    ImGui::PopID();
}

void layout_view::draw_box(int number, ImVec2 size) {
    auto& b = boxes_[static_cast<std::size_t>(number)];
    size.y = std::max(px(40), size.y);
    size.x = std::max(size.x, px(64));
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##box", size, view_buttons);
    const bool hovered = ImGui::IsItemHovered(), activated = ImGui::IsItemActivated(),
               let_go = ImGui::IsItemDeactivated();
    if (hovered)
        over_ = number;

    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 far(corner.x + size.x, corner.y + size.y);
    d->AddRectFilled(corner, far, colour::back, px(4));
    pane p = pane_of(number, corner, size);
    if (!p.flat()) {
        layout_shot shot;
        for (const auto& one : b.drawn_items)
            shot.ships.push_back({one.species, one.kind, one.place, one.heading, one.pitch});
        shot.ships.front().shown = !b.seat;
        const auto round = [](const vec3& v) {
            return std::array<int, 3>{static_cast<int>(std::lround(v.x)),
                                      static_cast<int>(std::lround(v.y)),
                                      static_cast<int>(std::lround(v.z))};
        };
        shot.eye = round(p.view.eye);
        shot.aim = round(p.view.eye + p.forward * std::max(1000.0, b.drawn_eye.distance));
        const int before = scene_->drawn(number);
        const auto* const picture = scene_->picture(shot, number);
        if (scene_->drawn(number) != before)
            b.took = scene_->took();
        SDL_Texture* const texture = put_picture(picture, number);
        if (!picture || !texture) {
            words(d, ImVec2(corner.x + px(10), corner.y + px(10)), colour::amber, scene_->trouble(),
                  size.x - px(20));
            return;
        }
        // The picture, as large as fits, in the middle.
        p.view.width = picture->width, p.view.height = picture->height;
        p.by = std::min(size.x / static_cast<float>(picture->width),
                        size.y / static_cast<float>(picture->height));
        const ImVec2 extent(static_cast<float>(picture->width) * p.by,
                            static_cast<float>(picture->height) * p.by);
        p.at = ImVec2(corner.x + (size.x - extent.x) / 2, corner.y + (size.y - extent.y) / 2);
        p.end = ImVec2(p.at.x + extent.x, p.at.y + extent.y);
        drawn::picture(d, reinterpret_cast<ImTextureID>(texture), p.at, p.end);
    }
    d->PushClipRect(p.at, p.end, true);
    std::vector<ImRect> taken; // (by marks and words, which no words lie over)
    draw_grid(p, d, taken);
    if (p.has_ball()) {
        const ImVec2 c = p.ball();
        const float r = ball_radius();
        taken.emplace_back(c.x - r, c.y - r, c.x + r, c.y + r);
    }
    // The distances round the player's ship: on its level in the 3D grid, the same from every side
    // in a flat box. (Their words come after the ships' own.)
    const vec3 own = at_of(now_.front());
    std::vector<std::optional<ImVec2>> ring_at;
    const bool from_seat = !p.flat() && b.seat; // (your own ship is not in the picture then)
    for (std::size_t i = 0; i < rings_.size() && !from_seat; ++i) {
        const auto& ring = rings_[i];
        constexpr int parts = 72;
        const auto along = [&](double degrees_round) {
            const double a = layout::rad(degrees_round);
            const vec3 way = p.flat() ? p.right * std::sin(a) + p.up * std::cos(a)
                                      : vec3{std::sin(a), std::cos(a), 0};
            return own + way * ring.radius;
        };
        for (int part = 0; part < parts; ++part)
            p.line(d, along(part * 360.0 / parts), along((part + 1) * 360.0 / parts),
                   faded(ring.ink, .8f), 1.5f);
        ring_at.push_back(p.screen(along(25 + 35.0 * static_cast<double>(i))));
    }
    struct words_for {
        ImVec2 at;
        ImU32 ink;
        std::string text;
        std::optional<ImVec2> ship; // (whose name it is)
    };
    std::vector<words_for> labels;
    std::vector<ImVec2> ships;
    draw_camera(p, d, taken);

    // The sun and worlds: where they are, or at a flat box's edge the way to them, with how far
    // they are from your ship. (The 3D grid's picture shows them itself, so they are marked there
    // only while they may be dragged or have been asked for.)
    for (std::size_t i = 0; i < worlds_.size(); ++i) {
        const auto& w = worlds_[i];
        const auto seen = p.screen(at_of(w));
        if (!seen)
            continue;
        ImVec2 c = *seen;
        const ImU32 ink = body_ink(w.id);
        const std::string text =
            body_words(w.id) + "  " + distance_words(layout::length(at_of(w) - own));
        const bool off = !p.has(c, px(10));
        const float r =
            std::max(px(p.flat() ? 6 : 9), static_cast<float>(w.radius / p.per(at_of(w))));
        if (off) {
            if (!p.flat())
                continue;
            const float dx = c.x - p.centre.x, dy = c.y - p.centre.y;
            const float k =
                std::min(((p.end.x - p.at.x) / 2 - px(12)) / std::max(std::abs(dx), 1e-3f),
                         ((p.end.y - p.at.y) / 2 - px(12)) / std::max(std::abs(dy), 1e-3f));
            c = ImVec2(p.centre.x + dx * k, p.centre.y + dy * k);
            arrow_head(d, c, dx, dy, ink);
            // (A world's circle that reaches into the box is drawn all the same.)
            if (r > px(12))
                d->AddCircle(*seen, r, ink, 0, px(locked_ ? 2.0f : 3.0f));
            taken.emplace_back(c.x - px(9), c.y - px(9), c.x + px(9), c.y + px(9));
            labels.push_back({ImVec2(c.x + px(14), c.y - px(7)), ink, text, {}});
            continue;
        }
        marks_.push_back({grip::body, static_cast<int>(i), number, c});
        const bool under = hovered && near_to(p.mouse, c, std::min(std::max(r, hit(9)), px(40)));
        if (!p.flat() && locked_ && !b.everything && !under)
            continue;
        d->AddCircle(c, r, ink, 0, px(locked_ ? 2.0f : 3.0f));
        taken.emplace_back(c.x - px(8), c.y - px(8), c.x + px(8), c.y + px(8));
        labels.push_back({ImVec2(c.x + px(12), c.y - px(7)), ink, text, {}});
    }

    // The ships.
    const double foot = round_step(8000 / 8.0) * .06;
    for (std::size_t i = 0; i < now_.size(); ++i) {
        const int who = static_cast<int>(i);
        if (from_seat && who == 0)
            continue;
        const auto& one = now_[i];
        const vec3 at = at_of(one);
        const ImU32 ink = one.wrong ? colour::bad : one.ink;
        if (!p.flat()) {
            // (Its drop line to the grid.)
            const vec3 down{at.x, at.y, 0};
            p.line(d, at, down, faded(ink, .8f), 1.5f);
            p.line(d, down - vec3{foot, 0, 0}, down + vec3{foot, 0, 0}, ink, 2);
            p.line(d, down - vec3{0, foot, 0}, down + vec3{0, foot, 0}, ink, 2);
        }
        const auto seen = p.screen(at);
        if (!seen)
            continue;
        const ImVec2 c = *seen;
        const bool picked = picked_.contains(who);
        const float r =
            p.flat() ? std::max(px(4), static_cast<float>(one.size / p.per(at)))
                     : std::max(px(9), static_cast<float>(one.size * drawn_size / p.per(at)));
        const bool hollow = p.kind == box::composed && with_composed() &&
                            layout::dot(at - plane_sight_.eye, plane_sight_.forward) < 0;
        if (p.flat()) {
            if (!hollow)
                d->AddCircleFilled(c, r, faded(ink, .28f), 0);
            d->AddCircle(c, r, ink, 0, px(1.5f));
        } else if (who == 0 || one.wrong || r < px(12)) {
            d->AddCircle(c, r, ink, 0, px(1.5f));
        }
        if (picked)
            d->AddCircle(c, r + px(4), colour::cream, 0, px(2));
        else if (who == pointed_)
            d->AddCircle(c, r + px(4), faded(colour::cream, .5f), 0, px(2));
        if (one.wrong) // (not by colour alone)
            d->AddText(ImVec2(c.x - px(3), c.y - px(7)), colour::cream, "!");
        // Its nose.
        const vec3 nose = layout::nose(degrees(one.heading), degrees(one.pitch));
        const double long_as =
            p.flat() ? std::max(r + px(14), px(20)) * p.per(at) : std::max(one.size * 1.6, 400.0);
        if (const auto tip = p.screen(at + nose * long_as)) {
            d->AddLine(c, *tip, ink, px(2));
            if (p.flat()) {
                d->AddCircleFilled(*tip, px(2.5f), ink);
                taken.emplace_back(std::min(c.x, tip->x) - px(3), std::min(c.y, tip->y) - px(3),
                                   std::max(c.x, tip->x) + px(3), std::max(c.y, tip->y) + px(3));
            }
        }
        std::string text = (one.wrong ? "! " : "") + one.label;
        if (one.place[2] != 0 && !p.flat())
            text += "  " + tr(one.place[2] > 0 ? "layout.up_by" : "layout.down_by",
                              {whole(std::abs(one.place[2]))});
        const float beside = std::min(r, px(60));
        taken.emplace_back(c.x - beside, c.y - beside, c.x + beside, c.y + beside);
        const float wide = ImGui::CalcTextSize(text.c_str()).x;
        if (p.has(c))
            labels.push_back({p.flat() ? ImVec2(c.x + r + px(8), c.y + px(2))
                                       : ImVec2(c.x - wide / 2, c.y + r + px(10)),
                              picked     ? colour::cream
                              : p.flat() ? colour::dim
                                         : ink,
                              text, c});
        ships.push_back(c);
        marks_.push_back({grip::move, who, number, c});
    }
    draw_handles(p, d, taken);
    for (const auto& one : labels)
        words_clear(d, one.at, one.ink, one.text, p.inside(), taken,
                    one.ship ? &*one.ship : nullptr, ships);
    for (std::size_t i = 0; i < ring_at.size(); ++i)
        if (ring_at[i])
            words_clear(d, ImVec2(ring_at[i]->x + px(5), ring_at[i]->y - px(7)), rings_[i].ink,
                        rings_[i].label, p.inside(), taken);
    if (p.has_ball())
        draw_ball(d, p.ball(), p.right, p.up, p.forward,
                  hovered && on_ball(p.ball(), p.mouse) &&
                      !(p.kind == box::composed && from_ == from::cockpit));
    if (grip_ == grip::choose && pane_ == number && moved_)
        d->AddRect(ImVec2(std::min(from_screen_.x, p.mouse.x), std::min(from_screen_.y, p.mouse.y)),
                   ImVec2(std::max(from_screen_.x, p.mouse.x), std::max(from_screen_.y, p.mouse.y)),
                   colour::cream);
    d->PopClipRect();
    take_pointer(p, hovered, activated, let_go);
}

// ---- the pointer
// ----------------------------------------------------------------------------------------

void layout_view::take_pointer(pane& p, bool hovered, bool activated, bool let_go) {
    auto& b = boxes_[static_cast<std::size_t>(p.number)];
    const auto& io = ImGui::GetIO();

    // What is under it: a handle before a ship, a ship before a world, the nearest of each.
    grip on = grip::none;
    int under = -1;
    float nearest = 1e30f;
    const auto look_at = [&](grip what, float within) {
        for (const auto& one : marks_) {
            if (one.number != p.number || one.what != what)
                continue;
            float reach = hit(within);
            if (what == grip::move) {
                const auto& ship = now_[static_cast<std::size_t>(one.who)];
                const float r = static_cast<float>(ship.size / p.per(at_of(ship)));
                reach = p.flat() ? std::max(r, reach) : std::clamp(r, reach, px(40));
            }
            const float far = std::hypot(p.mouse.x - one.at.x, p.mouse.y - one.at.y);
            if (far <= reach && far < nearest)
                nearest = far, on = what, under = one.who;
        }
    };
    const bool balled = hovered && p.has_ball() && on_ball(p.ball(), p.mouse);
    if (hovered && !balled) {
        for (const auto& [what, within] :
             {std::pair{grip::raise, 14.0f}, {grip::heading, 10.0f}, {grip::pitch, 10.0f}})
            look_at(what, within);
        // (A ship that stays where it is takes no hold from a world behind it.)
        if (on == grip::none && !ships_fixed_)
            look_at(grip::move, 9);
        if (on == grip::none)
            look_at(grip::body, 12);
    }
    if (on == grip::move)
        pointing_ = under;
    if (grip_ == grip::none && hovered) {
        if (on == grip::raise)
            ImGui::SetTooltip("%s", tr("layout.raise_tip").c_str());
        else if (on == grip::heading)
            ImGui::SetTooltip("%s", tr("layout.heading_tip").c_str());
        else if (on == grip::pitch)
            ImGui::SetTooltip("%s", tr("layout.pitch_tip").c_str());
        else if (balled)
            ImGui::SetTooltip("%s", tr("layout.ball_tip").c_str());
    }

    if (hovered && io.MouseWheel != 0) {
        // (What is under the pointer stays there.)
        const double nearer = nearer_by(io.MouseWheel);
        b.fit = false;
        if (p.flat()) {
            const double was = b.scale;
            b.scale = std::clamp(b.scale * nearer, 1e-10, 2.0);
            b.middle = b.middle + (p.under(p.mouse) - b.middle) * (1 - was / b.scale);
        } else {
            const auto before = b.eye;
            const double was = b.eye.distance;
            b.seat = false;
            b.eye.distance = std::clamp(was / nearer, 600.0, 4e6);
            const vec3 at =
                p.view.eye + p.view.ray(static_cast<double>((p.mouse.x - p.at.x) / p.by),
                                        static_cast<double>((p.mouse.y - p.at.y) / p.by)) *
                                 was;
            b.eye.target = b.eye.target + (at - b.eye.target) * (1 - b.eye.distance / was);
            // (No farther than a scene holds the eye.)
            if (!in_reach(b.eye.eye()))
                b.eye = before;
        }
    }

    if (activated) {
        pane_ = p.number;
        moved_ = false;
        by_ = {};
        from_screen_ = p.mouse;
        held_ = -1;
        held_add_ = io.KeyShift || io.KeyCtrl;
        held_picked_ = false;
        const auto button = pull_of_click();
        if (put_nudged()) {
            // (What the keys moved is given first; the pointer takes hold at the next press.)
            if (button == pull::hold && on == grip::move)
                click(under, false);
            grip_ = grip::none;
        } else if (button == pull::slide) {
            grip_ = grip::slide;
        } else if (button == pull::turn) {
            grip_ = grip::turn;
        } else if (balled) {
            grip_ = grip::ball;
        } else if (on == grip::body) {
            body_ = worlds_[static_cast<std::size_t>(under)];
            out_.pressed = body_.id;
            grip_ = locked_ || !editable_ ? grip::press : grip::body;
        } else if (on == grip::move) {
            grip_ = grip::press;
            held_ = under;
            held_picked_ = picked_.contains(under);
            // (With Shift or Ctrl it is told only at the end whether it was a click.)
            if (!held_add_)
                click(under, false);
        } else if (on != grip::none) {
            held_ = under;
            grip_ = on;
            const auto& one = items_[static_cast<std::size_t>(under)];
            angle_ = on == grip::pitch ? one.pitch : one.heading;
        } else {
            grip_ = grip::choose;
            if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) == 1)
                chosen_before_ = *chosen_;
        }
    }
    const bool mine = grip_ != grip::none && pane_ == p.number;
    if (mine) {
        moved_ = moved_ || !near_to(p.mouse, from_screen_, drag_begins);
        if (moved_)
            drag(p);
    }
    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !balled) {
        if (on == grip::move) {
            centre_on(under);
        } else if (on == grip::none && can_edit()) {
            // Another ship there: what the box cannot show is as your ship has it, and in one that
            // faces as the composed view looks, as far off as the ship chosen.
            const vec3 own = at_of(items_.front());
            std::optional<vec3> to;
            if (!p.flat()) {
                to = p.on_level(p.mouse, 0);
            } else {
                vec3 by = own;
                if (p.kind == box::composed)
                    by = chosen_before_ > 0 && chosen_before_ < static_cast<int>(items_.size())
                             ? at_of(items_[static_cast<std::size_t>(chosen_before_)])
                             : own + p.forward * beyond_yours;
                const vec3 at = p.under(p.mouse);
                to = at + p.forward * layout::dot(by - at, p.forward);
            }
            if (to) {
                cancel();
                out_.kind = layout_edit::what::add;
                const auto place = [](double v) {
                    // (Too far is refused, not put at the edge.)
                    return static_cast<int>(std::clamp(tens(v), -farthest_shown, farthest_shown));
                };
                out_.by = {place(to->x), place(to->y), place(to->z)};
                return;
            }
        }
    }
    if (!let_go || !mine)
        return;
    if (grip_ == grip::press && !moved_ && held_ >= 0) {
        if (held_add_)
            click(held_, true);
        else if (held_picked_)
            picked_ = {held_};
    } else if (grip_ == grip::ball && !moved_) {
        if (const auto end = ball_end(p.ball(), p.right, p.up, p.forward, p.mouse)) {
            if (p.kind == box::composed && with_composed()) {
                look_from_end(*end);
            } else {
                b.seat = false;
                const auto to = seen_from_end(*end, b.eye.yaw);
                b.eye.yaw = to.yaw, b.eye.down = to.down;
            }
        }
    } else if (grip_ == grip::choose && !moved_) {
        // (A click on nothing chooses the encounter itself.)
        if (!held_add_)
            choose_none();
    } else if (grip_ == grip::choose) {
        if (!held_add_)
            choose_none();
        const ImRect in(std::min(from_screen_.x, p.mouse.x), std::min(from_screen_.y, p.mouse.y),
                        std::max(from_screen_.x, p.mouse.x), std::max(from_screen_.y, p.mouse.y));
        for (std::size_t i = player_fixed_ ? 1 : 0; i < now_.size() && !ships_fixed_; ++i) {
            const auto c = p.screen(at_of(now_[i]));
            if (!c || !in.Contains(*c))
                continue;
            picked_.insert(static_cast<int>(i));
            if (!picked_.contains(*chosen_))
                *chosen_ = static_cast<int>(i);
        }
        last_chosen_ = *chosen_;
    }
    release();
}

/// Goes on with what is held, the pointer having moved.
void layout_view::drag(pane& p) {
    auto& b = boxes_[static_cast<std::size_t>(p.number)];
    const auto& io = ImGui::GetIO();
    if (grip_ == grip::press && held_ >= 0) {
        if (held_add_ && !picked_.contains(held_))
            click(held_, !io.KeyShift);
        *chosen_ = last_chosen_ = held_;
        if (can_move(held_))
            grip_ = io.KeyShift ? grip::raise : grip::move;
        // (The box stays as it is while something is put in its place.)
        b.fit = false;
    }
    const auto sideways = static_cast<double>(io.MouseDelta.x),
               downwards = static_cast<double>(io.MouseDelta.y);
    if (grip_ == grip::slide) {
        b.fit = b.seat = false;
        if (p.flat())
            b.middle = b.middle - p.right * (sideways / b.scale) + p.up * (downwards / b.scale);
        else
            b.eye.target = b.eye.target -
                           p.right * (sideways * b.eye.distance / (p.view.focal() * p.by)) +
                           p.up * (downwards * b.eye.distance / (p.view.focal() * p.by));
    } else if (grip_ == grip::turn || grip_ == grip::ball) {
        if (p.kind == box::composed && with_composed()) {
            turn_composed(sideways * degrees_a_point, downwards * degrees_a_point);
        } else if (p.kind == box::grid || p.kind == box::composed) {
            b.seat = false;
            b.eye.yaw = std::fmod(b.eye.yaw + sideways * degrees_a_point, 360.0);
            b.eye.down = std::clamp(b.eye.down + downwards * degrees_a_point, -89.0, 89.0);
        }
    } else if (grip_ == grip::body) {
        b.fit = false;
        const vec3 at = at_of(body_);
        if (io.KeyShift)
            by_ = {0, 0, p.raised(from_screen_.y - p.mouse.y, at)};
        else
            by_ = p.across(from_screen_, p.mouse, at);
    } else if (held_ >= 0 && (grip_ == grip::move || grip_ == grip::raise)) {
        const vec3 at = at_of(items_[static_cast<std::size_t>(held_)]);
        if (grip_ == grip::raise)
            by_ = {0, 0, p.raised(from_screen_.y - p.mouse.y, at)};
        else
            by_ = p.across(from_screen_, p.mouse, at);
        for (double& one : by_)
            one = std::clamp(one, -2 * farthest_shown, 2 * farthest_shown);
        b.fit = false;
    } else if (held_ >= 0 && (grip_ == grip::heading || grip_ == grip::pitch)) {
        // The angle whose knob is nearest the pointer; of two as near, the one nearer to what it
        // was.
        const auto& one = items_[static_cast<std::size_t>(held_)];
        const vec3 at = at_of(one);
        const bool heading = grip_ == grip::heading;
        const double ring = ring_of(p, one) * (heading ? 1 : p.flat() ? 1.25 : 1.5);
        double best = 1e30;
        const int was = angle_;
        for (int a = heading ? 0 : -90; a <= (heading ? 355 : 90); a += 5) {
            const auto k = p.screen(
                at + (heading ? layout::nose(a, 0) : layout::nose(degrees(one.heading), a)) * ring);
            if (!k)
                continue;
            const int value = snapped(a);
            const int apart = std::abs(static_cast<std::int16_t>(value - was));
            const double score =
                static_cast<double>(std::hypot(p.mouse.x - k->x, p.mouse.y - k->y)) + apart * .0001;
            if (score < best)
                best = score, angle_ = value;
        }
    }
}

} // namespace starspeed::studio
