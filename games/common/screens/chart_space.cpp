// The star chart in three dimensions (the layout's mode `space`): what the keys, the pointer and a
// gamepad do on it, and its drawing over the page's picture. The sums and the drawing of the
// cluster are star_map_view.h's; what a journey takes, says and refuses is the chart's own.

#include "games/common/screens/chart_screen.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace starspeed::games::screens {

namespace {
constexpr double key_turn = 1.2, key_tip = .8; ///< degrees a tick a key held turns and tips by
constexpr double key_slide = 1 / 160.0;        ///< and the part of the window it slides by
constexpr double key_zoom = 1.015, wheel_zoom = 1.12;
constexpr int click_slack = 4; ///< units (of 640) a click may move before it is a drag
} // namespace

star_map::window starmap_screen::space_window() const {
    const auto& v = layout_.view;
    return {v.x,
            v.y,
            v.width,
            v.height,
            static_cast<double>(layout_.centre.x),
            static_cast<double>(layout_.centre.y),
            star_map::squash_of(layout_.space.shape)};
}

render::rect starmap_screen::turning_sign() const {
    // (In the view's top right corner.)
    const double unit = layout_.view.width / 640.0;
    const int side = static_cast<int>(std::lround(18 * unit)),
              edge = static_cast<int>(std::lround(8 * unit));
    return {layout_.view.x + layout_.view.width - edge - side, layout_.view.y + edge, side, side};
}

std::vector<star_map::system> starmap_screen::space_systems(const screen_context* ctx,
                                                            const chart_overlay& overlay) const {
    const auto& look = *layout_.map;
    const auto entry = [](int colour) { return static_cast<render::color_index>(colour); };
    const render::color_index text = ctx ? ctx->colors.text : render::color_index{15};
    std::vector<star_map::system> out;
    out.reserve(systems_.size());
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        const auto& s = env_.world.get<star_system_info>(systems_[i]);
        star_map::system shown;
        shown.at = star_map::place_of(s.x, s.y, s.z);
        shown.name = s.name;
        shown.colour = look.dots && look.dots->colour ? entry(*look.dots->colour) : text;
        shown.radius = look.dots ? look.dots->radius : 4 * layout_.view.width / 640.0;
        if (look.names) {
            int colour = i == selected_ ? look.names->chosen_colour : look.names->colour;
            for (const auto& mark : overlay.marks)
                if (mark.system == systems_[i] && mark.name_colour >= 0 &&
                    (i != selected_ || mark.dim))
                    colour = mark.name_colour;
            shown.name_colour = entry(colour);
        }
        out.push_back(shown);
    }
    return out;
}

screen_action starmap_screen::update_space(screen_context& ctx) {
    const auto& in = ctx.input;
    auto& motion = space_->motion;
    if (in.pressed("starmap.leave"))
        return leave_chart();
    // (The setting may have been changed on a page over the map.)
    if (turning_setting_ && turning_setting_() != turns_by_itself_) {
        turns_by_itself_ = !turns_by_itself_;
        motion.set_turning(turns_by_itself_);
    }
    if (in.pressed("starmap.next"))
        step_system(1);
    if (in.pressed("starmap.previous"))
        step_system(-1);
    if (in.pressed("starmap.home_base") && !systems_.empty())
        choose_system(0);
    if (in.pressed("starmap.turning"))
        motion.set_turning(!motion.turning());
    if (in.pressed("starmap.above"))
        motion.go_above();
    // (With Alt held the keys are those of the files and of the emergency spindrive.)
    const bool alt = in.down("chart.alt");
    if (!alt) {
        const auto way = [&](const char* more, const char* less) {
            return static_cast<int>(in.down(more)) - static_cast<int>(in.down(less));
        };
        const int across = way("starmap.turn_right", "starmap.turn_left"),
                  down = way("starmap.tip_down", "starmap.tip_up");
        if (across != 0 || down != 0) {
            if (in.down("starmap.slide"))
                motion.slide(across * layout_.view.width * key_slide,
                             down * layout_.view.width * key_slide);
            else
                motion.push(across * key_turn, down * key_tip);
        }
        if (const int nearer = way("starmap.zoom_in", "starmap.zoom_out"); nearer != 0)
            motion.zoom(std::pow(key_zoom, -nearer));
    }
    if (const int notches =
            in.times_pressed("mouse:wheel_up") - in.times_pressed("mouse:wheel_down");
        notches != 0)
        motion.zoom(std::pow(wheel_zoom, -notches));
    const bool clicked = point_in_space(in);
    const bool emergency = alt && emergency_;
    const bool go = in.pressed("starmap.go") || (emergency && in.pressed("chart.drive")) || clicked;
    if (go && !systems_.empty() && open_)
        if (auto action = drive(emergency)) {
            // (The map is left for a journey: come back to, it turns or not as the setting says.)
            if (action->what != screen_action::kind::none)
                motion.set_turning(turns_by_itself_);
            return std::move(*action);
        }
    motion.tick();
    ++loops_;
    return screen_action::none();
}

// The pointer on the map: moved onto a system it chooses it; the left button held and moved turns
// the map, the right one slides it. A click is a press let go where it was made: on the chosen
// system it goes, on another (a key chose since the pointer came) it chooses, on the sign it stops
// or starts the turning, and anywhere else it does nothing. A system the turning brings under a
// pointer at rest is marked, not chosen.
bool starmap_screen::point_in_space(const input::input_state& in) {
    auto& motion = space_->motion;
    auto& held = space_->held;
    const auto free = layout_.map->pointer.value_or(chart_layout::map_look::free_pointer{});
    // (Where the pointer is as the map opens is not a move.)
    const bool first = !std::exchange(pointer_seen_, true);
    const int dx = first ? 0 : in.pointer_x() - pointer_x_,
              dy = first ? 0 : in.pointer_y() - pointer_y_;
    pointer_x_ = in.pointer_x(), pointer_y_ = in.pointer_y();
    const bool sliding = in.code_down("mouse:right");
    if (sliding && (dx != 0 || dy != 0))
        motion.slide(dx, dy);
    if (sliding)
        motion.wait(); // (the map stands while the button holds it, moved or not)
    const bool dragging = held && held->dragged;
    hover_.reset();
    if (!sliding && !dragging)
        hover_ =
            star_map::under(motion.seen_now(), space_systems(nullptr, {}),
                            pointer_x_ - layout_.view.x, pointer_y_ - layout_.view.y, free.reach);
    const auto sign = turning_sign();
    const bool on_sign = pointer_x_ >= sign.x && pointer_x_ < sign.x + sign.w &&
                         pointer_y_ >= sign.y && pointer_y_ < sign.y + sign.h;
    if (on_sign)
        hover_.reset();
    if (first)
        return false;
    if ((dx != 0 || dy != 0) && hover_ && !held && *hover_ != selected_)
        choose_system(*hover_);
    if (in.code_pressed("mouse:left") && !sliding)
        held = space_state::press{
            pointer_x_, pointer_y_, false, on_sign, hover_ && *hover_ == selected_, hover_};
    else if (held) {
        const int slack = std::max(1, click_slack * layout_.view.width / 640);
        if (!held->dragged &&
            (std::abs(pointer_x_ - held->x) > slack || std::abs(pointer_y_ - held->y) > slack)) {
            held->dragged = true;
            motion.drag(pointer_x_ - held->x, pointer_y_ - held->y);
        } else if (held->dragged && (dx != 0 || dy != 0))
            motion.drag(dx, dy);
    }
    if (!held)
        return false;
    motion.wait(); // (the map stands while it is held)
    if (in.code_down("mouse:left"))
        return false;
    const auto let_go = *held;
    held.reset();
    // (A press given up with the button still down, as when the screen changed, is no click.)
    if (let_go.dragged || !in.code_released("mouse:left"))
        return false;
    if (let_go.on_sign) {
        motion.set_turning(!motion.turning());
        return false;
    }
    if (!let_go.system)
        return false;
    if (*let_go.system != selected_) {
        choose_system(*let_go.system);
        return false;
    }
    return let_go.goes;
}

void starmap_screen::draw_space(screen_context& ctx, const chart_overlay& overlay) {
    auto& r = ctx.renderer;
    const auto& l = layout_;
    const auto entry = [](int colour) { return static_cast<render::color_index>(colour); };
    const auto now = space_->motion.seen_now();
    const double unit = now.in().scale();
    star_map::picture p;
    p.systems = space_systems(&ctx, overlay);
    p.reach = space_->motion.reach();
    p.names = l.map->names.has_value();
    if (p.names)
        p.name_x = l.map->names->offset.x, p.name_y = l.map->names->offset.y;
    if (!systems_.empty()) {
        p.chosen = selected_;
        const auto st = current_state();
        const auto ship = star_map::place_of(st.ship[0], st.ship[1], st.ship[2]);
        std::size_t here = selected_;
        for (std::size_t i = 0; i < systems_.size(); ++i)
            if (systems_[i] == st.here)
                here = i;
        const auto from = p.systems[here].at, to = p.systems[selected_].at;
        const auto apart = [](const star_map::vec3& a, const star_map::vec3& b) {
            return orbit_view::length(a - b) > 1e-9;
        };
        // The way the ship has come, and its course to the chosen system.
        if (apart(from, ship))
            p.links.push_back({from, ship, entry(l.track_colour), unit});
        if (apart(ship, to))
            p.links.push_back({ship, to, entry(l.course_colour), 1.5 * unit});
        const double half = l.box_half;
        const bool adrift = std::ranges::none_of(
            p.systems, [&](const star_map::system& s) { return !apart(s.at, ship); });
        p.boxes.push_back({ship, entry(l.ship_box), half});
        if (adrift && l.adrift_mark)
            p.boxes.push_back({ship, entry(*l.adrift_mark), half, true});
        p.boxes.push_back({from, entry(l.start_box), half});
        p.boxes.push_back({to, entry(l.chosen_box), half});
    }
    star_map::draw(r, ctx.font, now, p);
    // The sign that stops and starts the turning: two bars while it turns, an arrowhead while it
    // stands.
    const auto sign = turning_sign();
    const bool on_it = pointer_seen_ && pointer_x_ >= sign.x && pointer_x_ < sign.x + sign.w &&
                       pointer_y_ >= sign.y && pointer_y_ < sign.y + sign.h;
    const render::color_index colour =
        l.map->names ? entry(on_it ? l.map->names->chosen_colour : l.map->names->colour)
                     : (on_it ? ctx.colors.highlight : ctx.colors.text);
    const double x = sign.x + (sign.w - 1) / 2.0, y = sign.y + (sign.h - 1) / 2.0, h = sign.w * .28;
    const auto line = [&](double x0, double y0, double x1, double y1, double width) {
        r.smooth_line({}, colour, x + x0, y + y0, x + x1, y + y1, width * unit);
    };
    if (space_->motion.turning()) {
        line(-h * .6, -h, -h * .6, h, 2.5);
        line(h * .6, -h, h * .6, h, 2.5);
    } else {
        line(-h * .7, -h, -h * .7, h, 1.5);
        line(-h * .7, -h, h, 0, 1.5);
        line(-h * .7, h, h, 0, 1.5);
    }
}

} // namespace starspeed::games::screens
