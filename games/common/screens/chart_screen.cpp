#include "games/common/screens/chart_screen.h"

#include "core/words.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/ui/ui.h"
#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

namespace {
// The game's loop goes round once for every three ticks of its 60 Hz clock, 3.5 ticks of ours; the
// view of the original games turns this much each time round (the keys and the pointer turn it
// as the layout says).
constexpr int spin = 300;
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
    p.title_words = core::tr("chart_screen.star_chart");
    p.help_words = core::tr("chart_screen.comma_period_choose_s_travel");
    p.chosen_mark = "> ", p.other_mark = "  ";
    // The keys turn the view by 2000 and zoom it by 50; a unit of the pointer's movement turns it
    // by 15, and steps through the bodies past 40.
    l.key_turn = 2000, l.key_zoom = 0x32, l.pointer_turn = 15, l.body_motion = 40;
    l.spin = spin;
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
    given_.take(chart_colours(layout_));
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
    // (A layout may start the eye turned, and at a depth of its own.)
    camera_.yaw = static_cast<std::uint16_t>(layout_.eye.yaw);
    camera_.pitch = static_cast<std::uint16_t>(layout_.eye.pitch);
    if (layout_.eye.zoom)
        camera_.zoom = static_cast<std::int16_t>(*layout_.eye.zoom);
    order_systems();
}

void starmap_screen::set_map(map_assets map) {
    // (Only a layout with a map asks for one, and the picture must be one of palette entries.)
    const bool space = layout_.mode == chart_layout::mode_kind::space;
    if (!layout_.map || !map.picture || (!map.math && !space) ||
        map.picture->format != content::pixel_format::indexed8)
        return;
    map_ = std::move(map);
    map_entries_.reset();
    for (const auto* const picture : {map_->picture.get(), map_->dim_picture.get(),
                                      map_->tide_picture.get(), map_->dial_sheet.get()})
        if (picture)
            map_entries_ |= ui::entries_used(*picture);
    // (The suns of the map in three dimensions are drawn in these.)
    for (const auto& [name, entry] : map_->space.sun_colours)
        map_entries_.set(static_cast<std::uint8_t>(entry));
    for (const auto entry : map_->space.holder_colours)
        map_entries_.set(entry);
    if (space)
        open_space();
}

bool starmap_screen::own_colours(const chart_overlay* overlay) const {
    return given_.any_own() ||
           (overlay && std::ranges::any_of(overlay->marks, [](const chart_mark& mark) {
                return ui::is_own_colour(mark.colour) || ui::is_own_colour(mark.name_colour);
            }));
}

void starmap_screen::place_colours(const screen_context& ctx, std::bitset<256> used,
                                   const std::bitset<256>& left, chart_overlay* overlay) {
    if (!own_colours(overlay))
        return;
    const auto& c = ctx.colors;
    for (const auto entry :
         {c.text, c.dim, c.highlight, c.highlight_text, c.frame, c.background, c.warning})
        used.set(entry);
    auto colours = given_.all();
    if (overlay)
        for (const auto& mark : overlay->marks)
            colours.insert(colours.end(), {mark.colour, mark.name_colour});
    auto& r = ctx.renderer;
    auto& places = places_.in(r.palette(), used, std::move(colours), left);
    given_.put(chart_colours(layout_), places);
    if (overlay)
        for (auto& mark : overlay->marks)
            mark.colour = places.entry(mark.colour),
            mark.name_colour = places.entry(mark.name_colour);
    places.show(r);
}

std::pair<std::bitset<256>, std::bitset<256>>
starmap_screen::cockpit_entries(const content::image& panel_picture) {
    // (The pictures are looked through once: only what the panel has made of them is another with
    // each picture drawn.)
    if (!cockpit_pictures_) {
        cockpit_pictures_ = panel_->entries_drawn();
        for (const auto& picture : assets_->info.pictures)
            *cockpit_pictures_ |= ui::entries_used(picture);
    }
    auto used = *cockpit_pictures_ | ui::entries_used(panel_picture);
    std::bitset<256> left;
    const auto run = [](std::bitset<256>& of, int first) {
        for (int i = std::max(first, 0); i < std::min(first + 32, 256); ++i)
            of.set(static_cast<std::size_t>(i));
    };
    for (const int entry : panel_->written_entries())
        left.set(static_cast<std::uint8_t>(entry));
    // (The star's shades are another system's with every choice.)
    run(left, layout_.below.star_colours);
    const auto planet = [&](const chart_layout::planet_look& look) {
        run(used, look.colours);
        if (look.upper)
            run(used, *look.upper);
    };
    for (const auto& look : layout_.below.planets)
        planet(look);
    planet(layout_.below.other_planet);
    for (const auto system : systems_)
        used.set(
            static_cast<std::uint8_t>(env_.world.get<star_system_info>(system).header_fields[2]));
    return {used, left};
}

void starmap_screen::set_assets(assets a) {
    assets_ = std::move(a);
    cockpit_pictures_.reset();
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

void starmap_screen::choose_system(std::size_t index) {
    for (std::size_t p = 0; p < order_.size(); ++p)
        if (order_[p] == index) {
            choose(p);
            return;
        }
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

std::string starmap_screen::bar_line() const {
    if (!status_.empty())
        return status_;
    if (journey_note_ && !systems_.empty())
        if (auto note = journey_note_(systems_[selected_]); !note.empty())
            return note;
    return roams() ? chosen_line() : name_of_selected();
}

int starmap_screen::cost_of_selected() const {
    return fuel_cost_ && !systems_.empty() ? fuel_cost_(systems_[selected_]) : 0;
}

bool starmap_screen::visited_selected() const {
    return !systems_.empty() &&
           env_.world.get<star_system_info>(systems_[selected_]).trailer[1] != 0;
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
    case 4:
        which = 2;
        break;
    case 0:
        which = 3;
        break;
    case 2:
        which = 4;
        break;
    case 3:
        which = 5;
        break;
    case 1:
        which = 6;
        break;
    default:
        break;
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
    choose((position_ + order_.size() + (direction > 0 ? std::size_t{1} : order_.size() - 1)) %
           order_.size());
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
    camera_.yaw = static_cast<std::uint16_t>(camera_.yaw + layout_.spin);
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
    std::string refused;
    if (auto filed = file_keys_.poll(ctx.input, name(), selected(), &refused))
        return std::move(*filed);
    if (!refused.empty()) {
        // (A save key where the game does not let the chart be saved at says so.)
        status_ = std::move(refused);
        status_ticks_ = message_seconds * 70;
    }
    if (status_ticks_ > 0 && --status_ticks_ == 0)
        status_.clear();
    if (is_space())
        return update_space(ctx);
    const auto& in = ctx.input;
    motion_x_ += in.steer_dx();
    motion_y_ += in.steer_dy();
    if (blink_ > 0)
        --blink_;
    // (A list moved with the menu's keys leaves, chooses and travels by the menu's actions.)
    const bool by_menu = layout_.menu_keys;
    // (A chart that is a plain list, whether the built-in one or a pack's own layout of it, answers
    // the menu's keys too; a pack's own layout keeps the old keys besides.)
    const bool a_list = !assets_ && !map_;
    bool clicked_off_list = false;
    if (by_menu ? in.pressed("ui.back")
                : in.pressed("chart.leave") || (a_list && in.pressed("ui.back"))) {
        if (!informing_)
            return leave_chart();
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
    } else if (a_list) {
        const auto page = plain_rows_for(ctx.line_height).rows;
        const auto last = order_.empty() ? std::size_t{0} : order_.size() - 1;
        // (A click is told by the list as it was last drawn, whatever moves it this tick.)
        const bool pressed = in.code_pressed("mouse:left");
        const auto clicked_line =
            pressed ? plain_line_at(in.pointer_x(), in.pointer_y(), ctx.line_height) : std::nullopt;
        const int press =
            pressed ? plain_bar(ctx.line_height).press(in.pointer_x(), in.pointer_y()) : 0;
        if (in.pressed("ui.down") || (!by_menu && in.pressed("chart.next")))
            step_system(1);
        if (in.pressed("ui.up") ||
            (!by_menu && in.pressed("chart.previous") && !in.code_pressed("mouse:left")))
            step_system(-1);
        // (Left and right turn the pages of a list that is longer than the page.)
        if (in.pressed("ui.right") && !order_.empty())
            choose(std::min(last, position_ + page));
        if (in.pressed("ui.left") && !order_.empty())
            choose(position_ >= page ? position_ - page : 0);
        // The wheel moves the chosen line three at a time; the pointer chooses the line it is
        // over, and a click on a line takes it (a click elsewhere takes nothing).
        constexpr std::size_t wheel_lines = 3;
        const int notches = !by_menu && in.pressed("chart.drive") ? 0 : ui::list_notches(in);
        const auto rolled = static_cast<std::size_t>(std::abs(notches)) * wheel_lines;
        if (notches < 0 && !order_.empty())
            choose(position_ - std::min(position_, rolled));
        if (notches > 0 && !order_.empty())
            choose(std::min(last, position_ + rolled));
        // (A click on the scroll bar's arrows moves it as a notch does, beside its thumb a page.)
        if (!order_.empty()) {
            const auto by = press == 2 || press == -2 ? page : wheel_lines;
            if (press < 0)
                choose(position_ - std::min(position_, by));
            if (press > 0)
                choose(std::min(last, position_ + by));
        }
        const auto under =
            pressed ? clicked_line : plain_line_at(in.pointer_x(), in.pointer_y(), ctx.line_height);
        clicked_off_list = pressed && !under;
        if (under && (pressed || in.pointer_dx() != 0 || in.pointer_dy() != 0))
            choose(*under);
    } else {
        if (in.pressed("chart.next"))
            step_system(1);
        // (The mouse's button is bound to the previous system; on a map whose pointer roams it is a
        // click.)
        if (in.pressed("chart.previous") && !(roams() && in.code_pressed("mouse:left")))
            step_system(-1);
        // (A map whose layout gives the turning keys nothing to turn chooses with them too.)
        if (is_map() && layout_.key_turn == 0) {
            if (in.pressed("chart.right") || in.pressed("chart.down"))
                step_system(1);
            if (in.pressed("chart.left") || in.pressed("chart.up"))
                step_system(-1);
        }
    }
    if (in.pressed("chart.home") && !order_.empty() && !informing_ && !by_menu) {
        for (std::size_t i = 0; i < order_.size(); ++i)
            if (order_[i] == 0)
                choose(i);
    }
    const bool clicked_go = roams() && !informing_ && roam(in);
    const bool go = a_list ? (in.pressed("ui.select") && !clicked_off_list) ||
                                 (!by_menu && in.pressed("chart.drive"))
                           : in.pressed("chart.drive") || clicked_go;
    if (go && !systems_.empty() && open_)
        if (auto action = drive(in.down("chart.alt") && emergency_))
            return std::move(*action);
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
        loop();
    }
    return action;
}

screen_action starmap_screen::leave_chart() {
    if (leave_)
        if (auto next = leave_())
            return screen_action::replace(std::move(next));
    return screen_action::pop();
}

std::optional<screen_action> starmap_screen::drive(bool emergency) {
    const auto& asked = emergency ? emergency_ : travel_;
    if (asked) {
        status_.clear();
        if (auto journey = asked(systems_[selected_], status_))
            return screen_action::push(std::move(journey));
        if (!status_.empty()) {
            status_ticks_ = message_seconds * 70;
            return screen_action::none();
        }
    }
    if (auto next = open_(systems_[selected_]))
        return screen_action::push(std::move(next));
    return std::nullopt;
}

// The roaming pointer: the system nearest it (as the view shows them) within reach is marked, and
// when the pointer moves onto one it is chosen at once. A click on the chosen system asks to go; a
// click on another (the pointer has not moved since a key chose elsewhere) chooses it; a click
// away from every system, or a pointer over none, changes nothing.
bool starmap_screen::roam(const input::input_state& in) {
    const auto& free = *layout_.map->pointer;
    // (Where the pointer rests when the chart opens is recorded, not taken for a move or a click: a
    // pointer left over a system chooses nothing and the click that opened the chart sets nothing
    // out.)
    const bool first = !pointer_seen_;
    const bool moved = !first && (in.pointer_x() != pointer_x_ || in.pointer_y() != pointer_y_);
    pointer_seen_ = true;
    pointer_x_ = in.pointer_x(), pointer_y_ = in.pointer_y();
    hover_.reset();
    long long best = static_cast<long long>(free.reach) * free.reach + 1;
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        const auto at = shown_at(systems_[i]);
        if (!at || !at->visible)
            continue;
        const long long dx = pointer_x_ - (layout_.view.x + at->x),
                        dy = pointer_y_ - (layout_.view.y + at->y);
        if (dx * dx + dy * dy < best)
            best = dx * dx + dy * dy, hover_ = i;
    }
    if (!hover_ || first)
        return false;
    const bool clicked = in.code_pressed("mouse:left");
    if (*hover_ != selected_ && (moved || clicked)) {
        choose_system(*hover_);
        // (A click that only chose a system, after a key chose another, does not go.)
        return clicked && moved;
    }
    return clicked && *hover_ == selected_;
}

std::string starmap_screen::chosen_line() const {
    if (systems_.empty() || !map_)
        return {};
    const auto name = name_of_selected();
    if (name.empty())
        return name;
    const auto& s = env_.world.get<star_system_info>(systems_[selected_]);
    return name + "  " + map_->distance + std::to_string(distance_between(s, current_state().ship));
}

void starmap_screen::draw_pointer(screen_context& ctx) {
    if (pointer_x_ == 0 && pointer_y_ == 0)
        return; // (the pointer has not been seen yet: no cross in the corner)
    auto& r = ctx.renderer;
    const auto free = layout_.map->pointer.value_or(chart_layout::map_look::free_pointer{});
    const render::color_index colour =
        free.colour ? static_cast<render::color_index>(*free.colour) : ctx.colors.highlight;
    if (hover_) {
        // A ring of four corners round the system the pointer is over.
        const auto at = *shown_at(systems_[*hover_]);
        const int x = layout_.view.x + at.x, y = layout_.view.y + at.y;
        int h = layout_.box_half + 8;
        // (On the star map in three dimensions about its dot, however large that is drawn.)
        if (is_space()) {
            const auto shown = space_systems(nullptr, {})[*hover_];
            if (const auto seen = space_->motion.seen_now().at(shown.at))
                h = std::max(h, static_cast<int>(std::lround(shown.radius * seen->size)) + 5);
        }
        for (const auto& [x0, y0, x1, y1] :
             {std::array{x - h, y - h, x + h, y - h}, std::array{x + h, y - h, x + h, y + h},
              std::array{x + h, y + h, x - h, y + h}, std::array{x - h, y + h, x - h, y - h}})
            r.line({}, {colour, render::color_op::replace}, x0, y0, x1, y1);
    }
    const int s = free.size;
    r.line({}, {colour, render::color_op::replace}, pointer_x_ - s, pointer_y_, pointer_x_ + s,
           pointer_y_);
    r.line({}, {colour, render::color_op::replace}, pointer_x_, pointer_y_ - s, pointer_x_,
           pointer_y_ + s);
}

std::string starmap_screen::name_of_selected() const {
    if (systems_.empty())
        return {};
    const auto& s = env_.world.get<star_system_info>(systems_[selected_]);
    // A system is named once it has been visited and probed, and (for a species' own) the species
    // has been met or the system found out.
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

starmap_screen::plain_rows starmap_screen::plain_rows_for(int line_height) {
    const auto& plain = layout_.plain;
    plain_rows out;
    out.step = std::max(1, plain.list_step > 0 ? plain.list_step : line_height);
    out.rows = static_cast<std::size_t>(std::max(1, (plain.list_bottom - plain.list.y) / out.step));
    // (The list scrolls only as far as keeps the chosen system in view, so that a pointer resting
    // on a line is not carried off it by choosing it.)
    if (order_.size() <= out.rows)
        list_first_ = 0;
    else if (position_ < list_first_)
        list_first_ = position_;
    else if (position_ >= list_first_ + out.rows)
        list_first_ = position_ + 1 - out.rows;
    out.first = list_first_;
    return out;
}

ui::scroll_bar starmap_screen::plain_bar(int line_height) {
    const auto& plain = layout_.plain;
    const auto rows = plain_rows_for(line_height);
    // (Left of where the journey is told, if that is beside the list, else at the space's edge.)
    int right = layout_.space.width;
    for (const auto& told : {plain.fuel_required, plain.fuel_onboard, plain.distance})
        if (told && told->x > plain.list.x && told->y < plain.list_bottom)
            right = std::min(right, told->x);
    const int w = ui::scroll_bar_width(rows.step, 0),
              high = static_cast<int>(rows.rows) * rows.step;
    return {{right - w - std::max(2, w), plain.list.y, w, high},
            static_cast<int>(rows.first),
            static_cast<int>(rows.rows),
            static_cast<int>(order_.size())};
}

std::optional<std::size_t> starmap_screen::plain_line_at(int x, int y, int line_height) {
    const auto& plain = layout_.plain;
    if (plain_bar(line_height).on(x, y))
        return std::nullopt;
    if (x < plain.list.x || x >= layout_.space.width || y < plain.list.y || y >= plain.list_bottom)
        return std::nullopt;
    const auto rows = plain_rows_for(line_height);
    const auto at = rows.first + static_cast<std::size_t>((y - plain.list.y) / rows.step);
    if (at >= order_.size())
        return std::nullopt;
    return at;
}

void starmap_screen::draw_plain(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& plain = layout_.plain;
    place_colours(ctx, {}, {}, nullptr);
    r.clear(0, ctx.colors.background);
    render::text_style st;
    st.fg = ctx.colors.highlight;
    r.draw_text({}, ctx.font, st, plain.title.x, plain.title.y, plain.title_words);
    int y = plain.list.y;
    // (The default list, which a game gives no layout for, scrolls to keep the chosen system in
    // view when it is longer than the page, and the heading says where in the list it is; a layout
    // a game gives clips its list at `list_bottom` as it always did.)
    const auto [step, rows, first] = plain_rows_for(ctx.line_height);
    if (layout_.menu_keys && order_.size() > rows) {
        const auto where = std::to_string(position_ + 1) + "/" + std::to_string(order_.size());
        r.draw_text({}, ctx.font, st,
                    plain.title.x + r.text_width(ctx.font, plain.title_words) +
                        2 * r.text_width(ctx.font, " "),
                    plain.title.y, where);
    }
    for (std::size_t p = first; p < order_.size() && y < plain.list_bottom; ++p, y += step) {
        const auto& s = env_.world.get<star_system_info>(systems_[order_[p]]);
        render::text_style line;
        line.fg = p == position_ ? ctx.colors.highlight : ctx.colors.text;
        r.draw_text({}, ctx.font, line, plain.list.x, y,
                    (p == position_ ? plain.chosen_mark : plain.other_mark) + s.name);
    }
    plain_bar(ctx.line_height).draw(r, {ctx.colors.highlight, ctx.colors.dim});
    draw_journey_lines(ctx);
    render::text_style help;
    help.fg = ctx.colors.dim;
    r.draw_text({}, ctx.font, help, plain.help.x, plain.help.y,
                status_.empty() ? plain.help_words : status_);
}

void starmap_screen::draw_journey_lines(screen_context& ctx) {
    const auto& plain = layout_.plain;
    if (systems_.empty() || !(plain.fuel_required || plain.fuel_onboard || plain.distance))
        return;
    // (The chosen system is told afresh each time it is drawn, whatever has moved the choice; at
    // the system itself there is no journey to tell of.)
    const auto st = current_state();
    const auto& there = env_.world.get<star_system_info>(systems_[selected_]);
    if (there.x == st.ship[0] && there.y == st.ship[1] && there.z == st.ship[2])
        return;
    auto& r = ctx.renderer;
    auto tell = [&](const std::optional<chart_layout::point>& at, const std::string& words,
                    int number, render::color_index colour) {
        if (!at)
            return;
        render::text_style style;
        style.fg = colour;
        r.draw_text({}, ctx.font, style, at->x, at->y, words + std::to_string(number));
    };
    // What the journey needs is what the travel asks of the ship (the same sum the chart's map and
    // the drive use); a ship with less is told so in the warning colour.
    const int needed = cost_of_selected(), aboard = st.instruments.fuel;
    const auto warning = plain.warning_colour
                             ? static_cast<render::color_index>(*plain.warning_colour)
                             : ctx.colors.warning;
    if (fuel_cost_)
        tell(plain.fuel_required, journey_words_.fuel_required, needed,
             aboard < needed ? warning : ctx.colors.text);
    tell(plain.fuel_onboard, journey_words_.fuel_onboard, aboard, ctx.colors.text);
    tell(plain.distance, journey_words_.distance, distance_between(there, st.ship),
         ctx.colors.text);
}

chart::point starmap_screen::place_in_view(const flight::flight_math& math, int x, int y,
                                           int z) const {
    const auto matrix = flight::matrix_from_angles(math, camera_.yaw, camera_.pitch, camera_.roll);
    const auto& about = layout_.eye.at;
    return chart::project(matrix, camera_.zoom, x - about[0], y - about[1], z - about[2],
                          layout_.centre.x, layout_.centre.y, layout_.eye.lens);
}

std::optional<chart::point> starmap_screen::shown_at(entt::entity system) const {
    if (is_space()) {
        if (!env_.world.valid(system) || !env_.world.all_of<star_system_info>(system))
            return std::nullopt;
        const auto& s = env_.world.get<star_system_info>(system);
        const auto at = space_->motion.seen_now().at(space_place(s.x, s.y, s.z));
        if (!at)
            return chart::point{};
        return chart::point{static_cast<int>(std::lround(at->x)),
                            static_cast<int>(std::lround(at->y)), true};
    }
    const flight::flight_math* const math = assets_ ? assets_->math.get()
                                            : map_  ? map_->math.get()
                                                    : nullptr;
    if (!math || !env_.world.valid(system) || !env_.world.all_of<star_system_info>(system))
        return std::nullopt;
    const auto& s = env_.world.get<star_system_info>(system);
    return place_in_view(*math, s.x, s.y, s.z);
}

void starmap_screen::draw_view(screen_context& ctx, const flight::flight_math& math, bool points) {
    auto& r = ctx.renderer;
    render::view v;
    const auto& l = layout_;
    v.origin_x = l.view.x, v.origin_y = l.view.y, v.max_x = l.view.width - 1,
    v.max_y = l.view.height - 1;
    auto where = [&](int x, int y, int z) { return place_in_view(math, x, y, z); };
    std::vector<chart::point> shown(systems_.size());
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        const auto& s = env_.world.get<star_system_info>(systems_[i]);
        shown[i] = where(s.x, s.y, s.z);
        // (A point outside the window is not drawn: the original clips the stars to it.)
        if (points && shown[i].x >= 0 && shown[i].x <= v.max_x && shown[i].y >= 0 &&
            shown[i].y <= v.max_y)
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
    if (l.adrift_mark) {
        // A ship between the stars (it is at no system's place) is marked by a cross as well.
        bool at_a_system = false;
        for (const auto system : systems_) {
            const auto& s = env_.world.get<star_system_info>(system);
            at_a_system =
                at_a_system || (s.x == st.ship[0] && s.y == st.ship[1] && s.z == st.ship[2]);
        }
        if (!at_a_system) {
            line(ship.x - 2 * h, ship.y, ship.x + 2 * h, ship.y, *l.adrift_mark);
            line(ship.x, ship.y - 2 * h, ship.x, ship.y + 2 * h, *l.adrift_mark);
        }
    }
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

void starmap_screen::draw_dim(screen_context& ctx, const flight::flight_math& math,
                              const chart_overlay& overlay) {
    const auto& look = layout_.map->dim;
    if (!look || !map_->dim_picture)
        return;
    const auto& l = layout_;
    for (const auto& mark : overlay.marks) {
        if (!mark.dim || !env_.world.valid(mark.system) ||
            !env_.world.all_of<star_system_info>(mark.system))
            continue;
        const auto& s = env_.world.get<star_system_info>(mark.system);
        const auto at = place_in_view(math, s.x, s.y, s.z);
        if (!at.visible)
            continue;
        // (The square about the system's place, kept to the view.)
        const int x0 = std::max(0, at.x - look->reach), y0 = std::max(0, at.y - look->reach);
        render::view square;
        square.origin_x = l.view.x + x0, square.origin_y = l.view.y + y0;
        square.max_x = std::min(l.view.width - 1, at.x + look->reach) - x0;
        square.max_y = std::min(l.view.height - 1, at.y + look->reach) - y0;
        if (square.max_x < 0 || square.max_y < 0)
            continue;
        const int x = l.map->at.x - square.origin_x, y = l.map->at.y - square.origin_y;
        ctx.renderer.draw_sprite(square, x, y, *map_->dim_picture);
        draw_view_over(ctx.renderer, kept_, map_->dim_view.get(),
                       {x, y, map_->picture->width, map_->picture->height}, square);
    }
}

int starmap_screen::tide_height(int percent) const {
    return layout_.map->tide ? layout_.view.height * std::clamp(percent, 0, 100) / 100 : 0;
}

void starmap_screen::draw_tide(screen_context& ctx, int percent) {
    const auto& look = layout_.map->tide;
    const auto& v = layout_.view;
    const int height = tide_height(percent);
    if (height <= 0)
        return;
    auto& r = ctx.renderer;
    render::view band;
    band.origin_x = v.x, band.origin_y = v.y + v.height - height, band.max_x = v.width - 1,
    band.max_y = height - 1;
    if (map_->tide_picture) {
        // (The picture's lower part: its bottom edge stands on the view's.)
        r.draw_sprite(band, 0, height - map_->tide_picture->height, *map_->tide_picture);
        return;
    }
    for (int y = 0; y < height; y += look->spacing)
        r.line(band, {static_cast<render::color_index>(look->colour), render::color_op::replace}, 0,
               y, v.width - 1, y);
}

void starmap_screen::draw_dial(screen_context& ctx, int day) {
    const auto& look = layout_.map->dial;
    if (!look || !map_->dial_sheet || look->frame_w <= 0 || look->columns <= 0)
        return;
    // (The frame is the one a cockpit's gauge shows for the reading: the sheet is laid out as a
    // gauge's, and a view the size of one frame shows only that part of the sheet.)
    const int n = gauge_needle_frame(day, look->full, look->frames);
    render::view frame;
    frame.origin_x = look->at.x, frame.origin_y = look->at.y, frame.max_x = look->frame_w - 1,
    frame.max_y = look->frame_h - 1;
    ctx.renderer.draw_sprite(frame, -(n % look->columns) * look->frame_w,
                             -(n / look->columns) * look->frame_h, *map_->dial_sheet);
}

void starmap_screen::draw_marks(screen_context& ctx, const chart_overlay& overlay) {
    auto& r = ctx.renderer;
    const auto& l = layout_;
    render::view v;
    v.origin_x = l.view.x, v.origin_y = l.view.y, v.max_x = l.view.width - 1,
    v.max_y = l.view.height - 1;
    const int line = ctx.font.units(ctx.font.rows()) + 2;
    for (const auto& mark : overlay.marks) {
        const auto shown = shown_at(mark.system);
        if (!shown || !shown->visible)
            continue;
        const auto& at = *shown;
        const auto colour = static_cast<render::color_index>(mark.colour);
        if (mark.ring > 0) {
            const int h = mark.ring;
            const render::pen pen{colour, render::color_op::replace};
            r.line(v, pen, at.x - h, at.y + h, at.x + h, at.y + h);
            r.line(v, pen, at.x + h, at.y + h, at.x + h, at.y - h);
            r.line(v, pen, at.x + h, at.y - h, at.x - h, at.y - h);
            r.line(v, pen, at.x - h, at.y - h, at.x - h, at.y + h);
        }
        if (!mark.text.empty()) {
            // (Under the name, which stands where the layout's `names` say, or under the place.)
            const chart::point where = l.map->names ? chart::point{at.x + l.map->names->offset.x,
                                                                   at.y + l.map->names->offset.y}
                                                    : chart::point{at.x, at.y};
            render::text_style style;
            style.fg = colour;
            const int w = r.text_width(ctx.font, mark.text);
            r.draw_text({}, ctx.font, style, l.view.x + where.x - w / 2, l.view.y + where.y + line,
                        mark.text);
        }
    }
}

void starmap_screen::draw_map(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& m = *map_;
    const auto& l = layout_;
    const auto& look = *l.map;
    // What the game's rules put over the chart (asked once a frame): the dial, the tide, the marks.
    chart_overlay overlay = overlay_ ? overlay_() : chart_overlay{};
    ui::install_image_palette(r, *m.picture);
    place_colours(ctx, map_entries_, {}, &overlay);
    r.clear(0, static_cast<render::color_index>(l.clear_colour));
    r.draw_sprite({}, look.at.x, look.at.y, *m.picture);
    draw_view_over(r, kept_, m.view.get(),
                   {look.at.x, look.at.y, m.picture->width, m.picture->height});
    draw_dial(ctx, overlay.day);
    auto text = [&](int x, int y, std::string_view s, render::color_index colour) {
        render::text_style style;
        style.fg = colour;
        r.draw_text({}, ctx.font, style, x, y, s);
    };
    auto entry = [](int colour) { return static_cast<render::color_index>(colour); };
    const auto& plain = l.plain;
    if (!plain.title_words.empty())
        text(plain.title.x, plain.title.y, plain.title_words,
             look.title_colour ? entry(*look.title_colour) : ctx.colors.highlight);
    if (!is_space())
        draw_dim(ctx, *m.math, overlay);
    // The tide goes over them, under the marks and the names.
    if (is_space())
        draw_space(ctx, overlay, [&] { draw_tide(ctx, overlay.tide); });
    else
        draw_tide(ctx, overlay.tide);
    // The systems as dots where the layout asks for them, under the marks.
    if (look.dots && !is_space()) {
        render::view v;
        v.origin_x = l.view.x, v.origin_y = l.view.y, v.max_x = l.view.width - 1,
        v.max_y = l.view.height - 1;
        const render::pen pen{look.dots->colour ? entry(*look.dots->colour) : ctx.colors.text,
                              render::color_op::replace};
        const int radius = look.dots->radius;
        for (const auto system : systems_) {
            const auto& s = env_.world.get<star_system_info>(system);
            const auto at = place_in_view(*m.math, s.x, s.y, s.z);
            if (!at.visible)
                continue;
            for (int dy = -radius; dy <= radius; ++dy) {
                const int half = static_cast<int>(std::sqrt(radius * radius - dy * dy) + 0.5);
                r.line(v, pen, at.x - half, at.y + dy, at.x + half, at.y + dy);
            }
        }
    }
    // The marks, and each system's name by its place (the chosen one's in its own colour).
    if (!is_space()) {
        draw_view(ctx, *m.math, false);
        draw_marks(ctx, overlay);
    }
    if (look.names && !is_space())
        for (std::size_t i = 0; i < systems_.size(); ++i) {
            const auto& s = env_.world.get<star_system_info>(systems_[i]);
            const auto at = place_in_view(*m.math, s.x, s.y, s.z);
            if (!at.visible)
                continue;
            const int w = r.text_width(ctx.font, s.name);
            int colour = i == selected_ ? look.names->chosen_colour : look.names->colour;
            for (const auto& mark : overlay.marks)
                if (mark.system == systems_[i] && mark.name_colour >= 0 &&
                    (i != selected_ || mark.dim))
                    colour = mark.name_colour;
            text(l.view.x + at.x + look.names->offset.x - w / 2,
                 l.view.y + at.y + look.names->offset.y, s.name, entry(colour));
        }
    const auto st = current_state();
    text(l.fuel_required.at.x, l.fuel_required.at.y,
         m.fuel_required + std::to_string(cost_of_selected()), entry(l.fuel_required.colour));
    text(l.fuel_onboard.at.x, l.fuel_onboard.at.y,
         m.fuel_onboard + std::to_string(st.instruments.fuel), entry(l.fuel_onboard.colour));
    // The bar: the chosen system's name, or why the ship cannot go there.
    const std::string in_bar = bar_line();
    text(l.bar.x + (l.bar_width - r.text_width(ctx.font, in_bar)) / 2, l.bar.y, in_bar,
         entry(l.bar_colour));
    if (!plain.help_words.empty())
        text(plain.help.x, plain.help.y, plain.help_words,
             look.help_colour ? entry(*look.help_colour) : ctx.colors.dim);
    if (roams())
        draw_pointer(ctx);
}

void starmap_screen::draw(screen_context& ctx) {
    if (!assets_) {
        if (map_)
            draw_map(ctx);
        else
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
    if (st.instruments.model)
        panel_->refresh_lights(*st.instruments.model); // (as the ship is from the first picture on)
    content::image picture;
    picture.width = panel_->space().width, picture.height = panel_->space().height;
    picture.pixels = panel_->compose(st.instruments);
    if (own_colours(nullptr)) {
        const auto [used, left] = cockpit_entries(picture);
        place_colours(ctx, used, left, nullptr);
    }
    r.clear(0, static_cast<render::color_index>(l.clear_colour));
    panel_->show(r, picture, l.cockpit.x, l.cockpit.y);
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
        draw_view(ctx, *a.math, true);
        text(l.fuel_required.at.x, l.fuel_required.at.y,
             a.fuel_required + std::to_string(cost_of_selected()), l.fuel_required.colour);
        text(l.fuel_onboard.at.x, l.fuel_onboard.at.y,
             a.fuel_onboard + std::to_string(st.instruments.fuel), l.fuel_onboard.colour);
    }
    draw_below(ctx);
    centred_in_bar(bar_line(), l.bar_colour);
}

} // namespace starspeed::games::screens
