#include "games/common/screens/chart_screen.h"

#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <cmath>

namespace starspeed::games::screens {

namespace {
// The view the stars are drawn in: a window in the cockpit, 256 x 106, its middle one column and
// row short of the half.
constexpr int view_x = cockpit_panel::window_x, view_y = cockpit_panel::window_y, view_w = 256, view_h = 106;
constexpr int centre_x = 127, centre_y = 52;
// The piece of the cockpit the system's star and planets are drawn in.
constexpr int below_x = 0x25, below_y = 0x7B, below_w = 0xF6, below_h = 0x4D;
// The game's loop goes round once for every three ticks of its 60 Hz clock, 3.5 ticks of ours; the
// view turns this much each time round, and the keys turn it by 2000 and zoom it by 50.
constexpr int spin = 300, key_turn = 2000, key_zoom = 0x32, mouse_turn = 15;
constexpr int wait_ticks = 70; // the pause that says the data is being gathered
constexpr int message_seconds = 4;

std::int32_t distance_between(const star_system_info& s, const std::array<std::int16_t, 3>& from) {
    const std::int64_t dx = s.x - from[0], dy = s.y - from[1], dz = s.z - from[2];
    return static_cast<std::int32_t>(std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz)));
}

// The original games' chart: in the cockpit's window, a picture of 320 x 200.
chart_layout make_original_layout() {
    chart_layout l;
    l.cockpit = {0, 0};
    // The view the stars are drawn in: a window in the cockpit, 256 x 106, its middle one column
    // and row short of the half.
    l.view = {cockpit_panel::window_x, cockpit_panel::window_y, 256, 106};
    l.centre = {127, 52};
    l.bar = {cockpit_panel::message_x, cockpit_panel::message_y};
    l.bar_width = cockpit_panel::message_w;
    l.bar_colour = 2;
    l.fuel_required = {{0x26, 0x62}, 7};
    l.fuel_onboard = {{0xDB, 0x62}, 7};
    l.clear_colour = 0;
    l.course_colour = 0x90, l.track_colour = 7;
    l.ship_box = 2, l.start_box = 7, l.chosen_box = 4;
    l.box_half = 2;
    // The piece of the cockpit the system's star and planets are drawn in.
    auto& b = l.below;
    b.at = {0x25, 0x7B, 0xF6, 0x4D};
    b.middle = 0x7A, b.row_y = 0x21;
    b.span = 10, b.span_step = 8, b.star_gap = 10, b.planet_step = 0x11, b.planet_offset = 0x15;
    b.star_radius = 10, b.star_colours = 0xE0;
    b.light = chart::sphere_light;
    b.planets = {
        {0xA0, 8, std::nullopt}, {0xC0, 7, std::nullopt}, {0x50, 7, 0x80}, {0x60, 8, std::nullopt}};
    b.other_planet = {0x20, 8, std::nullopt};
    using c = std::array<std::uint8_t, 3>;
    l.stars = {
        {c{0x44, 0x00, 0x44}, c{0xfc, 0xfc, 0xfc}, std::nullopt},
        {c{0x00, 0x00, 0x50}, c{0xff, 0xff, 0xff}, std::nullopt},
        {c{0x20, 0x20, 0x20}, c{0xff, 0xff, 0xff}, c{0x90, 0x90, 0x90}},
        {c{0x00, 0x48, 0x00}, c{0xfa, 0xff, 0xff}, std::nullopt},
        {c{0x50, 0x00, 0x00}, c{0xfc, 0xfc, 0x50}, c{0xd0, 0xa0, 0x38}},
        {c{0x50, 0x1f, 0x00}, c{0xfc, 0xfc, 0xfc}, c{0xa8, 0x70, 0x38}},
        {c{0x40, 0x00, 0x00}, c{0xfc, 0xfc, 0xfc}, c{0xa0, 0x54, 0x54}},
    };
    auto& i = l.information;
    i.clear_colour = 8, i.colour = 0x9C, i.shadow_colour = 0x82;
    i.shadow = {1, 1};
    i.picture = {159 - 30, 100 / 2 - 20};
    i.star_kind = {{0x78, 0x32}, {200, 0x32}};
    i.base = {0x78, 0x3C};
    i.planet_kind = {{100, 0x1E}, {0xB4, 0x1E}};
    i.temperature = {{100, 0x28}, {0xB4, 0x28}};
    i.atmosphere = {{100, 0x32}, {0xB4, 0x32}};
    i.deposit = {{100, 0x41}, {0xB4, 0x41}};
    auto& p = l.plain;
    p.title = {8, 6}, p.list = {8, 20}, p.help = {8, 188};
    p.list_bottom = 180, p.list_step = 0;
    p.title_words = "STAR CHART";
    p.help_words = "COMMA PERIOD CHOOSE   S TRAVEL   ESC BACK";
    p.chosen_mark = "> ", p.other_mark = "  ";
    // The keys turn the view by 2000 and zoom it by 50; a unit of the pointer's movement turns it
    // by 15, and steps through the bodies past 40.
    l.key_turn = 2000, l.key_zoom = 0x32, l.pointer_turn = 15, l.body_motion = 40;
    return l;
}
} // namespace

const chart_layout& original_chart_layout() {
    static const chart_layout original = make_original_layout();
    return original;
}

starmap_screen::starmap_screen(environment env, std::vector<entt::entity> systems, open_system open,
                               chart_layout layout)
    : env_(env), layout_(std::move(layout)), systems_(std::move(systems)), open_(std::move(open)) {
    // Start on the player's current system if there is one.
    for (auto p : env_.world.view<player_tag, location>()) {
        const auto here = env_.world.get<location>(p).system;
        for (std::size_t i = 0; i < systems_.size(); ++i) {
            if (systems_[i] == here)
                selected_ = i;
        }
    }
    // The eye is pulled back by twice the farthest coordinate of any system, and a little more.
    int farthest = 0;
    for (const auto e : systems_) {
        const auto& s = env_.world.get<star_system_info>(e);
        for (const int c : {s.x, s.y, s.z})
            farthest = std::max(farthest, std::abs(c));
    }
    camera_.zoom = static_cast<std::int16_t>(-2 * farthest - 0x32);
    order_systems();
}

void starmap_screen::set_assets(assets a) {
    assets_ = std::move(a);
    colours_ = assets_->palette;
    panel_ = std::make_unique<cockpit_panel>(assets_->cockpit, colours_);
    wait_ = wait_ticks;
}

starmap_screen::state starmap_screen::current_state() const {
    if (state_)
        return state_();
    state s;
    if (!systems_.empty()) {
        const auto& here = env_.world.get<star_system_info>(systems_[selected_]);
        s.ship = {here.x, here.y, here.z};
    }
    for (auto p : env_.world.view<player_tag, location>()) {
        const auto at = env_.world.get<location>(p).system;
        if (at != entt::null && env_.world.all_of<star_system_info>(at)) {
            const auto& at_info = env_.world.get<star_system_info>(at);
            s.ship = {at_info.x, at_info.y, at_info.z};
            s.here = at;
        }
    }
    return s;
}

void starmap_screen::order_systems() {
    // The systems nearest the ship first: each is put in before the first one at least as far.
    const auto from = current_state().ship;
    order_.clear();
    std::vector<std::int32_t> far;
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        const auto d = distance_between(env_.world.get<star_system_info>(systems_[i]), from);
        std::size_t at = 0;
        while (at < order_.size() && d > far[at])
            ++at;
        order_.insert(order_.begin() + static_cast<std::ptrdiff_t>(at), i);
        far.insert(far.begin() + static_cast<std::ptrdiff_t>(at), d);
    }
    position_ = 0;
    while (position_ < order_.size() && order_[position_] != selected_)
        ++position_;
    if (position_ >= order_.size())
        position_ = 0;
}

void starmap_screen::show_information(entt::entity system) {
    if (select(system) && assets_) {
        informing_ = true;
        body_ = 0;
        blink_ = 0;
    }
}

bool starmap_screen::select(entt::entity system) {
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        if (systems_[i] == system) {
            selected_ = i;
            for (std::size_t p = 0; p < order_.size(); ++p)
                if (order_[p] == i)
                    position_ = p;
            return true;
        }
    }
    return false;
}

void starmap_screen::choose(std::size_t position) {
    if (order_.empty())
        return;
    position_ = position;
    selected_ = order_[position_];
    if (remember_)
        remember_(systems_[selected_]);
    status_.clear();
    body_ = 0;
}

int starmap_screen::cost_of_selected() const {
    return fuel_cost_ && !systems_.empty() ? fuel_cost_(systems_[selected_]) : 0;
}

bool starmap_screen::visited_selected() const {
    return !systems_.empty() && env_.world.get<star_system_info>(systems_[selected_]).trailer[1] != 0;
}

int starmap_screen::body_after(std::span<const std::uint8_t> row, int body, int direction) {
    auto present = [&](int planet) { return row[static_cast<std::size_t>(21 + planet)] != 0xFF; };
    if (direction < 0) {
        if (body == 1)
            return 0;
        // (Below the first planet the byte before the planets is read as one: the original's way.)
        for (int p = body - 1; p >= 0; --p)
            if (present(p))
                return p;
    } else {
        for (int p = body + 1; p <= 10; ++p)
            if (present(p))
                return p;
    }
    return body;
}

std::pair<int, bool> starmap_screen::deposit_words(int deposit) {
    // What lies there: radioactives, water, organics, metals or a place to live.
    int which = 7;
    switch (deposit & 0xF) {
    case 4: which = 2; break;
    case 0: which = 3; break;
    case 2: which = 4; break;
    case 3: which = 5; break;
    case 1: which = 6; break;
    default: break;
    }
    // (The original reads the byte as signed.)
    return {which, static_cast<std::int8_t>(deposit) > 0xF};
}

void starmap_screen::move_body(int direction) {
    if (systems_.empty() || !env_.world.all_of<system_state>(systems_[selected_]))
        return;
    body_ = body_after(env_.world.get<system_state>(systems_[selected_]).bytes, body_, direction);
    blink_ = 0;
    flash_ = false;
}

void starmap_screen::step_system(int direction) {
    if (order_.empty())
        return;
    choose((position_ + order_.size() + (direction > 0 ? std::size_t{1} : order_.size() - 1)) % order_.size());
}

void starmap_screen::turn_view(int dx, int dy) {
    camera_.yaw = static_cast<std::uint16_t>(camera_.yaw + dx * layout_.pointer_turn);
    camera_.pitch = static_cast<std::uint16_t>(camera_.pitch + dy * layout_.pointer_turn);
}

void starmap_screen::loop() {
    if (informing_) {
        // The chosen body blinks: now and then, for one time round, it is not there.
        flash_ = blink_ == 0 && !flash_;
        if (flash_)
            blink_ = 12; // (the original counts 10 ticks of its 60 Hz clock; ours is 70 Hz)
        ++loops_;
        if (panel_)
            panel_->frame();
        // A movement of the pointer steps to the body before or after.
        if (const int step = body_step_for_motion(motion_x_); step != 0)
            move_body(step);
        motion_x_ = motion_y_ = 0;
        wants_ = {};
        return;
    }
    // One key a time round the loop, as the original reads them.
    if (wants_.left)
        camera_.yaw = static_cast<std::uint16_t>(camera_.yaw - layout_.key_turn);
    else if (wants_.right)
        camera_.yaw = static_cast<std::uint16_t>(camera_.yaw + layout_.key_turn);
    else if (wants_.up)
        camera_.pitch = static_cast<std::uint16_t>(camera_.pitch - layout_.key_turn);
    else if (wants_.down)
        camera_.pitch = static_cast<std::uint16_t>(camera_.pitch + layout_.key_turn);
    else if (wants_.zoom_in)
        camera_.zoom = static_cast<std::int16_t>(camera_.zoom + layout_.key_zoom);
    else if (wants_.zoom_out)
        camera_.zoom = static_cast<std::int16_t>(camera_.zoom - layout_.key_zoom);
    wants_ = {};
    camera_.yaw = static_cast<std::uint16_t>(camera_.yaw + spin);
    turn_view(motion_x_, motion_y_); // (the pointer turns the view too)
    motion_x_ = motion_y_ = 0;
    ++loops_;
    if (panel_)
        panel_->frame();
}

screen_action starmap_screen::update(screen_context& ctx) {
    if (close_when_ && close_when_())
        return screen_action::pop();
    if (panel_)
        panel_->tick();
    if (status_ticks_ > 0 && --status_ticks_ == 0)
        status_.clear();
    const auto& in = ctx.input;
    motion_x_ += in.steer_dx();
    motion_y_ += in.steer_dy();
    if (blink_ > 0)
        --blink_;
    if (in.pressed("chart.leave")) {
        if (!informing_)
            return screen_action::pop();
        informing_ = false;
        body_ = 0;
        flash_ = false;
    }
    if (in.pressed("chart.info") && !informing_ && assets_ && visited_selected()) {
        informing_ = true;
        body_ = 0;
        blink_ = 0;
    }
    if (in.pressed("chart.mine") && informing_ && mine_ && !systems_.empty()) {
        status_ = mine_(systems_[selected_], body_);
        if (status_.empty())
            ctx.play(cues::mine); // (the deposit is taken)
        status_ticks_ = message_seconds * 70;
    }
    if (informing_) {
        if (in.pressed("chart.next") || in.pressed("chart.right"))
            move_body(1);
        if (in.pressed("chart.previous") || in.pressed("chart.left"))
            move_body(-1);
    } else {
        if (in.pressed("chart.next"))
            step_system(1);
        if (in.pressed("chart.previous"))
            step_system(-1);
    }
    if (in.pressed("chart.home") && !order_.empty() && !informing_) {
        for (std::size_t i = 0; i < order_.size(); ++i)
            if (order_[i] == 0)
                choose(i);
    }
    if (in.pressed("chart.drive") && !systems_.empty() && open_) {
        const auto& asked = in.down("chart.alt") && emergency_ ? emergency_ : travel_;
        if (asked) {
            status_.clear();
            if (auto journey = asked(systems_[selected_], status_)) {
                return screen_action::push(std::move(journey));
            }
            if (!status_.empty()) {
                status_ticks_ = message_seconds * 70;
                return screen_action::none();
            }
        }
        if (auto next = open_(systems_[selected_]))
            return screen_action::push(std::move(next));
    }
    // The turning keys are asked for each time round the loop (and one tapped between two is kept).
    if (!informing_) {
        wants_.left |= in.down("chart.left");
        wants_.right |= in.down("chart.right");
        wants_.up |= in.down("chart.up");
        wants_.down |= in.down("chart.down");
        wants_.zoom_in |= in.down("chart.zoom_in");
        wants_.zoom_out |= in.down("chart.zoom_out");
    }
    if (wait_ > 0) {
        --wait_;
        return screen_action::none();
    }
    clock_ += 2;
    screen_action action;
    while (clock_ >= 7) {
        clock_ -= 7;
        if (old_)
            old_loop();
        else
            loop();
    }
    return action;
}

std::string starmap_screen::name_of_selected() const {
    if (systems_.empty())
        return {};
    const auto& s = env_.world.get<star_system_info>(systems_[selected_]);
    // A system is named once it has been visited and probed, and (for a species' own) the species has
    // been met or the system found out.
    const bool visited = s.trailer[1] != 0, found = s.trailer[2] != 0;
    bool met = false;
    if (state_ && is_alien(s.species)) {
        const auto st = state_();
        met = st.species_met && st.species_met(s.species);
    }
    const bool unknown =
        !is_alien(s.species) ? (!visited || !found) : (!visited || (!met && !found));
    return unknown && assets_ ? assets_->unknown_system : s.name;
}

void starmap_screen::draw_plain(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& plain = layout_.plain;
    r.clear(0, ctx.colors.background);
    render::text_style st;
    st.fg = ctx.colors.highlight;
    r.draw_text({}, ctx.font, st, plain.title.x, plain.title.y, plain.title_words);
    const int step = plain.list_step > 0 ? plain.list_step : ctx.line_height;
    int y = plain.list.y;
    for (std::size_t p = 0; p < order_.size() && y < plain.list_bottom; ++p, y += step) {
        const auto& s = env_.world.get<star_system_info>(systems_[order_[p]]);
        render::text_style line;
        line.fg = p == position_ ? ctx.colors.highlight : ctx.colors.text;
        r.draw_text({}, ctx.font, line, plain.list.x, y,
                    (p == position_ ? plain.chosen_mark : plain.other_mark) + s.name);
    }
    render::text_style help;
    help.fg = ctx.colors.dim;
    r.draw_text({}, ctx.font, help, plain.help.x, plain.help.y,
                status_.empty() ? plain.help_words : status_);
}

void starmap_screen::draw_view(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& a = *assets_;
    render::view v;
    const auto& l = layout_;
    v.origin_x = l.view.x, v.origin_y = l.view.y, v.max_x = l.view.width - 1,
    v.max_y = l.view.height - 1;
    const auto matrix =
        flight::matrix_from_angles(*a.math, camera_.yaw, camera_.pitch, camera_.roll);
    auto where = [&](int x, int y, int z) {
        return chart::project(matrix, camera_.zoom, x, y, z, l.centre.x, l.centre.y);
    };
    std::vector<chart::point> shown(systems_.size());
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        const auto& s = env_.world.get<star_system_info>(systems_[i]);
        shown[i] = where(s.x, s.y, s.z);
        // (A point outside the window is not drawn: the original clips the stars to it.)
        if (shown[i].x >= 0 && shown[i].x <= v.max_x && shown[i].y >= 0 && shown[i].y <= v.max_y)
            r.plot(v, {s.header_fields[2], render::color_op::replace}, shown[i].x, shown[i].y);
    }
    if (systems_.empty())
        return;
    const auto st = current_state();
    const auto ship = where(st.ship[0], st.ship[1], st.ship[2]);
    std::size_t here = selected_;
    for (std::size_t i = 0; i < systems_.size(); ++i)
        if (systems_[i] == st.here)
            here = i;
    const auto& at = shown[here];
    const auto& chosen = shown[selected_];
    auto line = [&](int x0, int y0, int x1, int y1, int colour) {
        r.line(v, {static_cast<render::color_index>(colour), render::color_op::replace}, x0, y0, x1,
               y1);
    };
    const int h = l.box_half;
    auto box = [&](const chart::point& p, int colour) {
        line(p.x - h, p.y + h, p.x + h, p.y + h, colour);
        line(p.x + h, p.y + h, p.x + h, p.y - h, colour);
        line(p.x + h, p.y - h, p.x - h, p.y - h, colour);
        line(p.x - h, p.y - h, p.x - h, p.y + h, colour);
    };
    if (here != selected_ || at.x != ship.x || at.y != ship.y) {
        // The line to the chosen system from the ship, and the way it has come.
        line(ship.x, ship.y, chosen.x, chosen.y, l.course_colour);
        line(at.x, at.y, ship.x, ship.y, l.track_colour);
    }
    box(ship, l.ship_box);
    box(at, l.start_box);
    box(chosen, l.chosen_box);
}

void starmap_screen::draw_below(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& a = *assets_;
    const auto& b = layout_.below;
    if (systems_.empty())
        return;
    const auto entity = systems_[selected_];
    render::view v;
    v.origin_x = b.at.x, v.origin_y = b.at.y, v.max_x = b.at.width - 1, v.max_y = b.at.height - 1;
    // The star, and the planets in a row after it: the row is centred on the middle of the piece.
    const std::array<std::uint8_t, 36>* rows = nullptr;
    if (env_.world.all_of<system_state>(entity))
        rows = &env_.world.get<system_state>(entity).bytes;
    int last = 0;
    if (rows)
        for (int i = 0; i < 10; ++i)
            if ((*rows)[static_cast<std::size_t>(22 + i)] != 0xFF)
                last = i;
    const int span = last * b.span_step + b.span;
    const auto light = static_cast<std::uint16_t>(b.light);
    if (!(flash_ && informing_ && body_ == 0))
        chart::draw_sphere(r, v, b.middle - span - b.star_gap, b.row_y, b.star_radius, *a.math,
                           light, b.star_colours);
    if (!rows)
        return;
    for (int i = 0; i < 10; ++i) {
        if ((*rows)[static_cast<std::size_t>(22 + i)] == 0xFF)
            continue;
        if (flash_ && informing_ && body_ == i + 1)
            continue;
        const auto temperature = static_cast<std::size_t>((*rows)[static_cast<std::size_t>(i)]);
        const auto& look = temperature < b.planets.size() ? b.planets[temperature] : b.other_planet;
        chart::draw_sphere(r, v, b.middle - span + i * b.planet_step + b.planet_offset, b.row_y,
                           look.radius, *a.math, light, look.colours, nullptr, look.upper);
    }
}

void starmap_screen::draw_information(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& info = assets_->info;
    const auto& font = assets_->font;
    const auto& page = layout_.information;
    const auto& view = layout_.view;
    r.fill_rect({},
                {static_cast<render::color_index>(page.clear_colour), render::color_op::replace},
                {view.x, view.y, view.width, view.height});
    auto say = [&](chart_layout::point at, const std::string& words) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(page.shadow_colour);
        r.draw_text({}, font, style, at.x + page.shadow.x, at.y + page.shadow.y, words);
        style.fg = static_cast<render::color_index>(page.colour);
        r.draw_text({}, font, style, at.x, at.y, words);
    };
    auto word = [&](std::size_t i) -> const std::string& {
        static const std::string none;
        return i < info.words.size() ? info.words[i] : none;
    };
    auto name = [&](int i) -> const std::string& {
        static const std::string none;
        return i >= 0 && static_cast<std::size_t>(i) < info.names.size()
                   ? info.names[static_cast<std::size_t>(i)]
                   : none;
    };
    auto picture = [&](int which) {
        if (which >= 0 && static_cast<std::size_t>(which) < info.pictures.size())
            r.draw_sprite({}, page.picture.x, page.picture.y,
                          info.pictures[static_cast<std::size_t>(which)]);
    };
    const auto entity = systems_[selected_];
    const auto& s = env_.world.get<star_system_info>(entity);
    const std::array<std::uint8_t, 36>* row = nullptr;
    if (env_.world.all_of<system_state>(entity))
        row = &env_.world.get<system_state>(entity).bytes;
    if (body_ == 0 || !row) {
        picture(2);
        say(page.star_kind.label, word(9));
        say(page.star_kind.value, s.species == player_species ? s.name : name(s.trailer[0]));
        const bool no_base =
            (s.trailer[5] == 0xFF || s.trailer[1] == 0) && (!row || (*row)[34] == 0xFF);
        say(page.base, word(no_base ? 11 : 10));
        return;
    }
    const auto p = static_cast<std::size_t>(body_ - 1);
    if ((*row)[22 + p] == 0xFF)
        return;
    const int temperature = (*row)[p];
    const int pic = temperature >= 0 && temperature <= 3 ? temperature : 4;
    picture(static_cast<std::size_t>(pic) < info.planet_picture.size()
                ? info.planet_picture[static_cast<std::size_t>(pic)]
                : -1);
    say(page.planet_kind.label, word(12));
    say(page.planet_kind.value, name(15 + (*row)[22 + p]));
    say(page.temperature.label, word(13));
    say(page.temperature.value, temperature == 0xFF ? word(14) : name(7 + temperature));
    say(page.atmosphere.label, word(15));
    say(page.atmosphere.value, (*row)[11 + p] == 0xFF ? word(16) : name(11 + (*row)[11 + p]));
    say(page.deposit.label, word(0));
    std::string found = word(1);
    if (s.trailer[2] != 0 && env_.world.all_of<system_deposits>(entity)) {
        const int deposit = deposit_of(env_.world.get<system_deposits>(entity).slots, body_);
        const auto [which, mined] = deposit_words(deposit);
        found = word(static_cast<std::size_t>(which));
        if (mined)
            found += word(8);
    }
    say(page.deposit.value, found);
}

void starmap_screen::draw(screen_context& ctx) {
    if (old_) {
        old_draw(ctx);
        return;
    }
    if (!assets_) {
        draw_plain(ctx);
        return;
    }
    auto& r = ctx.renderer;
    const auto& a = *assets_;
    const auto st = current_state();
    const auto& l = layout_;
    r.set_palette(0, colours_.colors);
    if (!systems_.empty()) {
        std::array<content::rgb, 32> star;
        const auto kind = env_.world.get<star_system_info>(systems_[selected_]).trailer[0];
        if (!l.stars.empty()) {
            const auto shades = chart::star_colours(l.stars[kind < l.stars.size() ? kind : 0]);
            for (std::size_t i = 0; i < star.size(); ++i)
                star[i] = content::palette::from_vga6(shades[i][0], shades[i][1], shades[i][2]);
            r.set_palette(l.below.star_colours, star);
        }
    }
    panel_->apply_colours(r);
    if (st.instruments.ship)
        panel_->refresh_lights(*st.instruments.ship); // (as the ship is from the first picture on)
    r.clear(0, static_cast<render::color_index>(l.clear_colour));
    content::image picture;
    picture.width = cockpit_panel::width, picture.height = cockpit_panel::height;
    picture.pixels = panel_->compose(st.instruments);
    r.draw_sprite({}, l.cockpit.x, l.cockpit.y, picture);
    auto text = [&](int x, int y, const std::string& s, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text({}, a.font, style, x, y, s);
    };
    auto centred_in_bar = [&](const std::string& s, int colour) {
        const int w = r.text_width(a.font, s);
        text(l.bar.x + (l.bar_width - w) / 2, l.bar.y, s, colour);
    };
    if (wait_ > 0) {
        centred_in_bar(a.gathering, l.bar_colour);
        return;
    }
    if (informing_) {
        draw_information(ctx);
    } else {
        draw_view(ctx);
        text(l.fuel_required.at.x, l.fuel_required.at.y,
             a.fuel_required + std::to_string(cost_of_selected()), l.fuel_required.colour);
        text(l.fuel_onboard.at.x, l.fuel_onboard.at.y,
             a.fuel_onboard + std::to_string(st.instruments.fuel), l.fuel_onboard.colour);
    }
    draw_below(ctx);
    centred_in_bar(status_.empty() ? name_of_selected() : status_, l.bar_colour);
}

// ---- The code from before the layout record (temporary).

void starmap_screen::old_loop() {
    if (informing_) {
        // The chosen body blinks: now and then, for one time round, it is not there.
        flash_ = blink_ == 0 && !flash_;
        if (flash_)
            blink_ = 12; // (the original counts 10 ticks of its 60 Hz clock; ours is 70 Hz)
        ++loops_;
        if (panel_)
            panel_->frame();
        // A movement of the pointer steps to the body before or after.
        if (const int step = (motion_x_ < -40 ? -1 : motion_x_ > 40 ? 1 : 0); step != 0)
            move_body(step);
        motion_x_ = motion_y_ = 0;
        wants_ = {};
        return;
    }
    // One key a time round the loop, as the original reads them.
    if (wants_.left)
        camera_.yaw = static_cast<std::uint16_t>(camera_.yaw - key_turn);
    else if (wants_.right)
        camera_.yaw = static_cast<std::uint16_t>(camera_.yaw + key_turn);
    else if (wants_.up)
        camera_.pitch = static_cast<std::uint16_t>(camera_.pitch - key_turn);
    else if (wants_.down)
        camera_.pitch = static_cast<std::uint16_t>(camera_.pitch + key_turn);
    else if (wants_.zoom_in)
        camera_.zoom = static_cast<std::int16_t>(camera_.zoom + key_zoom);
    else if (wants_.zoom_out)
        camera_.zoom = static_cast<std::int16_t>(camera_.zoom - key_zoom);
    wants_ = {};
    camera_.yaw = static_cast<std::uint16_t>(camera_.yaw + spin);
    camera_.yaw = static_cast<std::uint16_t>(camera_.yaw + motion_x_ * mouse_turn);
    camera_.pitch = static_cast<std::uint16_t>(
        camera_.pitch + motion_y_ * mouse_turn); // (the pointer turns the view too)
    motion_x_ = motion_y_ = 0;
    ++loops_;
    if (panel_)
        panel_->frame();
}

void starmap_screen::old_draw_plain(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    render::text_style st;
    st.fg = ctx.colors.highlight;
    r.draw_text({}, ctx.font, st, 8, 6, "STAR CHART");
    int y = 20;
    for (std::size_t p = 0; p < order_.size() && y < 180; ++p, y += ctx.line_height) {
        const auto& s = env_.world.get<star_system_info>(systems_[order_[p]]);
        render::text_style line;
        line.fg = p == position_ ? ctx.colors.highlight : ctx.colors.text;
        r.draw_text({}, ctx.font, line, 8, y, (p == position_ ? "> " : "  ") + s.name);
    }
    render::text_style help;
    help.fg = ctx.colors.dim;
    r.draw_text({}, ctx.font, help, 8, 188, status_.empty() ? "COMMA PERIOD CHOOSE   S TRAVEL   ESC BACK" : status_);
}

void starmap_screen::old_draw_view(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& a = *assets_;
    render::view v;
    v.origin_x = view_x, v.origin_y = view_y, v.max_x = view_w - 1, v.max_y = view_h - 1;
    const auto matrix = flight::matrix_from_angles(*a.math, camera_.yaw, camera_.pitch, camera_.roll);
    auto where = [&](int x, int y, int z) {
        return chart::project(matrix, camera_.zoom, x, y, z, centre_x, centre_y);
    };
    std::vector<chart::point> shown(systems_.size());
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        const auto& s = env_.world.get<star_system_info>(systems_[i]);
        shown[i] = where(s.x, s.y, s.z);
        // (A point outside the window is not drawn: the original clips the stars to it.)
        if (shown[i].x >= 0 && shown[i].x <= v.max_x && shown[i].y >= 0 && shown[i].y <= v.max_y)
            r.plot(v, {s.header_fields[2], render::color_op::replace}, shown[i].x, shown[i].y);
    }
    if (systems_.empty())
        return;
    const auto st = current_state();
    const auto ship = where(st.ship[0], st.ship[1], st.ship[2]);
    std::size_t here = selected_;
    for (std::size_t i = 0; i < systems_.size(); ++i)
        if (systems_[i] == st.here)
            here = i;
    const auto& at = shown[here];
    const auto& chosen = shown[selected_];
    auto line = [&](int x0, int y0, int x1, int y1, int colour) {
        r.line(v, {static_cast<render::color_index>(colour), render::color_op::replace}, x0, y0, x1, y1);
    };
    auto box = [&](const chart::point& p, int colour) {
        line(p.x - 2, p.y + 2, p.x + 2, p.y + 2, colour);
        line(p.x + 2, p.y + 2, p.x + 2, p.y - 2, colour);
        line(p.x + 2, p.y - 2, p.x - 2, p.y - 2, colour);
        line(p.x - 2, p.y - 2, p.x - 2, p.y + 2, colour);
    };
    if (here != selected_ || at.x != ship.x || at.y != ship.y) {
        // The line to the chosen system from the ship, and the way it has come.
        line(ship.x, ship.y, chosen.x, chosen.y, 0x90);
        line(at.x, at.y, ship.x, ship.y, 7);
    }
    box(ship, 2);
    box(at, 7);
    box(chosen, 4);
}

void starmap_screen::old_draw_below(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& a = *assets_;
    if (systems_.empty())
        return;
    const auto entity = systems_[selected_];
    const auto& s = env_.world.get<star_system_info>(entity);
    render::view v;
    v.origin_x = below_x, v.origin_y = below_y, v.max_x = below_w - 1, v.max_y = below_h - 1;
    // The star, and the planets in a row after it: the row is centred on the middle of the piece.
    const std::array<std::uint8_t, 36>* rows = nullptr;
    if (env_.world.all_of<system_state>(entity))
        rows = &env_.world.get<system_state>(entity).bytes;
    int last = 0;
    if (rows)
        for (int i = 0; i < 10; ++i)
            if ((*rows)[static_cast<std::size_t>(22 + i)] != 0xFF)
                last = i;
    const int span = last * 8 + 10;
    if (!(flash_ && informing_ && body_ == 0))
        chart::old_draw_sphere(r, v, 0x7A - span - 10, 0x21, 10, *a.math, chart::sphere_light,
                               0xE0);
    if (!rows)
        return;
    for (int i = 0; i < 10; ++i) {
        if ((*rows)[static_cast<std::size_t>(22 + i)] == 0xFF)
            continue;
        if (flash_ && informing_ && body_ == i + 1)
            continue;
        int base = 0x20, radius = 8;
        switch ((*rows)[static_cast<std::size_t>(i)]) {
        case 0: base = 0xA0, radius = 8; break;
        case 1: base = 0xC0, radius = 7; break;
        case 2: base = 0x50, radius = 7; break;
        case 3: base = 0x60, radius = 8; break;
        default: break;
        }
        chart::old_draw_sphere(r, v, 0x7A - span + i * 0x11 + 0x15, 0x21, radius, *a.math,
                               chart::sphere_light, base);
    }
    (void)s;
}

void starmap_screen::old_draw_information(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& info = assets_->info;
    const auto& font = assets_->font;
    r.fill_rect({}, {8, render::color_op::replace}, {view_x, view_y, view_w, view_h});
    auto say = [&](int x, int y, const std::string& words) {
        render::text_style style;
        style.fg = 0x82;
        r.draw_text({}, font, style, x + 1, y + 1, words);
        style.fg = 0x9C;
        r.draw_text({}, font, style, x, y, words);
    };
    auto word = [&](std::size_t i) -> const std::string& {
        static const std::string none;
        return i < info.words.size() ? info.words[i] : none;
    };
    auto name = [&](int i) -> const std::string& {
        static const std::string none;
        return i >= 0 && static_cast<std::size_t>(i) < info.names.size() ? info.names[static_cast<std::size_t>(i)] : none;
    };
    auto picture = [&](int which) {
        if (which >= 0 && static_cast<std::size_t>(which) < info.pictures.size())
            r.draw_sprite({}, 159 - 30, 100 / 2 - 20, info.pictures[static_cast<std::size_t>(which)]);
    };
    const auto entity = systems_[selected_];
    const auto& s = env_.world.get<star_system_info>(entity);
    const std::array<std::uint8_t, 36>* row = nullptr;
    if (env_.world.all_of<system_state>(entity))
        row = &env_.world.get<system_state>(entity).bytes;
    if (body_ == 0 || !row) {
        picture(2);
        say(0x78, 0x32, word(9));
        say(200, 0x32, s.species == player_species ? s.name : name(s.trailer[0]));
        const bool no_base = (s.trailer[5] == 0xFF || s.trailer[1] == 0) && (!row || (*row)[34] == 0xFF);
        say(0x78, 0x3C, word(no_base ? 11 : 10));
        return;
    }
    const auto p = static_cast<std::size_t>(body_ - 1);
    if ((*row)[22 + p] == 0xFF)
        return;
    const int temperature = (*row)[p];
    const int pic = temperature >= 0 && temperature <= 3 ? temperature : 4;
    picture(static_cast<std::size_t>(pic) < info.planet_picture.size() ? info.planet_picture[static_cast<std::size_t>(pic)] : -1);
    say(100, 0x1E, word(12));
    say(0xB4, 0x1E, name(15 + (*row)[22 + p]));
    say(100, 0x28, word(13));
    say(0xB4, 0x28, temperature == 0xFF ? word(14) : name(7 + temperature));
    say(100, 0x32, word(15));
    say(0xB4, 0x32, (*row)[11 + p] == 0xFF ? word(16) : name(11 + (*row)[11 + p]));
    say(100, 0x41, word(0));
    std::string found = word(1);
    if (s.trailer[2] != 0 && env_.world.all_of<system_deposits>(entity)) {
        const int deposit = deposit_of(env_.world.get<system_deposits>(entity).slots, body_);
        const auto [which, mined] = deposit_words(deposit);
        found = word(static_cast<std::size_t>(which));
        if (mined)
            found += word(8);
    }
    say(0xB4, 0x41, found);
}

void starmap_screen::old_draw(screen_context& ctx) {
    if (!assets_) {
        old_draw_plain(ctx);
        return;
    }
    auto& r = ctx.renderer;
    const auto& a = *assets_;
    const auto st = current_state();
    r.set_palette(0, colours_.colors);
    if (!systems_.empty()) {
        std::array<content::rgb, 32> star;
        const auto kind = env_.world.get<star_system_info>(systems_[selected_]).trailer[0];
        const auto shades = chart::old_star_colours(kind);
        for (std::size_t i = 0; i < star.size(); ++i)
            star[i] = content::palette::from_vga6(shades[i][0], shades[i][1], shades[i][2]);
        r.set_palette(0xE0, star);
    }
    panel_->apply_colours(r);
    if (st.instruments.ship)
        panel_->refresh_lights(*st.instruments.ship); // (as the ship is from the first picture on)
    r.clear(0, 0);
    content::image picture;
    picture.width = cockpit_panel::width, picture.height = cockpit_panel::height;
    picture.pixels = panel_->compose(st.instruments);
    r.draw_sprite({}, 0, 0, picture);
    auto text = [&](int x, int y, const std::string& s, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text({}, a.font, style, x, y, s);
    };
    auto centred_in_bar = [&](const std::string& s, int colour) {
        const int w = r.text_width(a.font, s);
        text(cockpit_panel::message_x + (cockpit_panel::message_w - w) / 2, cockpit_panel::message_y, s, colour);
    };
    if (wait_ > 0) {
        centred_in_bar(a.gathering, 2);
        return;
    }
    if (informing_) {
        old_draw_information(ctx);
    } else {
        old_draw_view(ctx);
        text(0x26, 0x62, a.fuel_required + std::to_string(cost_of_selected()), 7);
        text(0xDB, 0x62, a.fuel_onboard + std::to_string(st.instruments.fuel), 7);
    }
    old_draw_below(ctx);
    centred_in_bar(status_.empty() ? name_of_selected() : status_, 2);
}

} // namespace starspeed::games::screens
