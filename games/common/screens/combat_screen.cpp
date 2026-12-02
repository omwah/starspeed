#include "games/common/screens/bay_doors.h"
#include "games/common/controls/original_flight_controls.h"
#include "games/common/flight/projection.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/screens.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
constexpr int view_w = 320, view_h = 150;
// With the cockpit: the screen is 320 x 200 and the 3D view is a window in it.
constexpr int screen_w = 320, screen_h = 200;
// A ram or a beam on the ship shakes the screen for this many ticks.
constexpr int shake_ticks = 0x1e;
// Running into something shakes it for fewer.
constexpr int bump_ticks = 0x14;
constexpr int window_x = 0x20, window_y = 1, window_w = 256, window_h = 106;
constexpr int radar_x = 0xA1, radar_y = 0x7C; // the radar's field on the cockpit
// What changes when a missile is flown: the view is the whole width and the top 114 rows, the
// radar's field moves to the middle of the panel, and a flash of this colour covers the view for
// this many ticks when the missile hits.
constexpr int blaster_delay = 12, blaster_least = 0x40, blaster_cost = 0x155, blaster_full = 0x800;
constexpr int missile_view_h = 0x72, missile_radar_x = 0x6D, flash_colour = 13, flash_ticks = 15;
// The three instruments at the right of the missile panel (hull, speed and range, each a 16 x 38
// piece of the picture that rises with its value) and the room they move in.
constexpr int missile_gauge_x = 0xFA, missile_gauge_y = 0x8E, missile_gauge_w = 0x2B,
              missile_gauge_h = 0x27, missile_gauge_max_y = 0xB4, missile_gauge_base = 0xB0;
constexpr int missile_piece_w = 0x10, missile_piece_h = 0x26;
// The target display: a 100 x 75 field at (0x3C, 0x7C) with the target turning in it, and a bar
// for its hull along the line above.
constexpr int display_x = 0x3C, display_y = 0x7C, display_w = 100, display_h = 75;
// The gun's charge meter on the right panel: a block of 12 x 21 that is bright when the gun is
// ready and goes dark from the top as it fires and waits.
constexpr int meter_x = 0x12F, meter_y = 0x13, meter_w = 12, meter_h = 0x15;
// The crosses on the right panel: a grid of 20 x 10 that shows the unguided missiles still
// carried, four columns to a missile, the lower row first.
constexpr int crosses_x = 0x127, crosses_y = 0x31, crosses_w = 0x14, crosses_h = 10,
              crosses_end = 0x13B;
// The speed slider (a 10 x 39 sprite sliding down a column) and the fuel gauge (13 x 40, sliding
// down as the tank empties), both cut from the cockpit picture.
constexpr int slider_x = 0x127, slider_top = 0x3D, slider_w = 10, slider_h = 0x27,
              slider_cut_x = 0x23, slider_cut_y = 2, slider_max_y = 99;
constexpr int slider_range = cockpit_panel::speed_range;
constexpr int fuel_x = 0x132, fuel_w = 0xB, fuel_h = 0x28, fuel_cut_x = 0x32, fuel_cut_w = 13,
              fuel_line_x = 0x13E, fuel_line_colour = 0x81, fuel_max_y = 100, full_tank = 500;
constexpr int glow_first = 26; // the palette entries (26..30) of the red glow on the cockpit
constexpr int hull_bar_y = 0x78, hull_bar_clear_from = 0x57, hull_bar_clear_to = 0xE7;
constexpr int message_x = 74, message_y = 109, message_clear_x = 73, message_clear_y = 108,
              message_clear_w = 174,
              message_clear_h = 7; // the bar under the view that lines are put up in
// The original times each frame against its 60 Hz clock and never lets one be shorter than 4 ticks;
// that is the pace here (a frame is 4 ticks of the game's clock; its clock skips one simulation
// tick in seven, as the original's does on a 70 Hz display).
constexpr int ticks_per_frame = 4;
constexpr int ticks_per_skip = 7;
const flight::frame_timing timing = flight::measure_frame(ticks_per_frame);
// (The gun's delay, and the waits for the blasters and for launching a weapon, are counted in ticks
// of the game's own 60 Hz clock, as the original counts them: 13 seconds for the bare gun.)
constexpr int trap_ticks = 0xB4; // how long the screen shakes when a tampered drive goes off
constexpr int banner_seconds = 4; // how long a line of the approach stays up (a stand-in)
std::int16_t w16(int v) {
    return static_cast<std::int16_t>(v);
}
void draw_text(screen_context& ctx, int x, int y, std::string_view text,
               render::color_index color) {
    render::text_style st;
    st.fg = color;
    ctx.renderer.draw_text({}, ctx.font, st, x, y, text);
}
} // namespace

void combat_screen::fade_enemy_colours() {
    for (int k = 0; k < 2; ++k) {
        const int level = world_.fade_level[static_cast<std::size_t>(k)];
        const int first = 192 + k * world_.fade_stretch;
        if (level < 0 || first + world_.fade_stretch > 256)
            continue;
        for (int i = 0; i < world_.fade_stretch; ++i) {
            // (From the first stretch's own colours, in the display's six bits a channel.)
            const auto& from = assets_.enemy_palette.colors[static_cast<std::size_t>(192 + i)];
            auto scaled = [level](std::uint8_t v) { return static_cast<std::uint8_t>(((v >> 2) * level) >> 8); };
            palette_colours_.colors[static_cast<std::size_t>(first + i)] =
                content::palette::from_vga6(scaled(from.r), scaled(from.g), scaled(from.b));
        }
    }
}

combat_screen::combat_screen(assets a, core::shared_rng chance)
    : assets_(std::move(a)), rng_(std::move(chance)),
      world_({assets_.math.get(), assets_.player.trig.get(), assets_.boxes.get(), &rng_,
              assets_.empty ? 0 : assets_.species->number(), timing.rate, timing.ticks,
              assets_.weapons.get(), assets_.traits.revised_ai, assets_.options}),
      painter_(present::make_painter(assets_.player.presentation, *assets_.player.trig)),
      target_painter_(present::make_painter(assets_.player.presentation, *assets_.player.trig)),
      compositor_(assets_.layout, assets_.cockpit != nullptr),
      picture_(static_cast<std::size_t>(screen_w) * (assets_.cockpit ? screen_h : view_h)) {
    world_.damage_unit = static_cast<std::int16_t>(assets_.damage_unit);
    if (assets_.approach_rules_given)
        world_.approach_answer = *assets_.approach_rules_given;
    ship_ = assets_.ship;
    missiles_ = assets_.missiles;
    palette_colours_ = assets_.player.palette;
    for (int i = 192; i < 256; ++i)
        palette_colours_.colors[static_cast<std::size_t>(i)] =
            assets_.enemy_palette.colors[static_cast<std::size_t>(i)];
    if (assets_.cockpit && assets_.cockpit->pal) {
        // The cockpit's colours, the enemy's over the top 64 (as the player's palette has them).
        for (int i = 0; i < 192; ++i)
            palette_colours_.colors[static_cast<std::size_t>(i)] =
                assets_.cockpit->pal->colors[static_cast<std::size_t>(i)];
    }
    for (int i = 0; i < 256; ++i)
        assets_.player.colours[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    scene_view_.colours = target_view_.colours = &assets_.player.colours;
    if (assets_.cockpit) {
        // The display looks down on the target from a slant.
        const auto& t = *assets_.player.trig;
        target_view_.camera = space3d::rotation_zyx(t, 0, 0x1000, 0);
        target_view_.window = display_window(assets_.layout);
    }
    scene_view_.window = scene_window();
    attitude_.orientation = flight::identity();
    radar_ = flight::radar(assets_.radar_tables);
    radar_.set_field(assets_.layout.radar.w, assets_.layout.radar.h);
    if (assets_.cockpit) {
        panel_ = assets_.cockpit->pixels;
        if (assets_.missile_panel && assets_.missile_panel->width == assets_.layout.space.width &&
            assets_.missile_panel->height == assets_.layout.space.height)
            missile_panel_ = assets_.missile_panel->pixels;
        else
            assets_.missile_panel.reset();
        auto at = [&](int entry) {
            const auto& c = palette_colours_.colors[static_cast<std::size_t>(entry)];
            return flight::palette_cycle::colour{c.r, c.g, c.b};
        };
        std::array<flight::palette_cycle::colour, flight::palette_cycle::length> start;
        std::array<flight::palette_cycle::colour, flight::palette_cycle::loop> shades;
        for (int i = 0; i < flight::palette_cycle::length; ++i)
            start[static_cast<std::size_t>(i)] = at(assets_.layout.glow_first + i);
        for (int i = 0; i < flight::palette_cycle::loop; ++i)
            shades[static_cast<std::size_t>(i)] =
                at(assets_.glow_shades[static_cast<std::size_t>(i)] & 0xFF);
        glow_ = flight::palette_cycle(start, shades);
        blink_ = flight::palette_blink(assets_.blink_tables);
        // Every light starts as the colour of an empty slot (the cockpit's picture has them so).
        light_now_.assign(assets_.lights.size(), assets_.light_colours[0]);
    }
    if (!assets_.stars)
        stars_.scatter(rng_, assets_.star_tables, assets_.layout.window.w, assets_.layout.window.h);
    combat::spawn_player(world_);
    world_.system_number = assets_.system_number;
    world_.level = assets_.level;
    world_.approach.treaty = assets_.treaty;
    world_.salvage = assets_.salvage;
    if (assets_.approach || assets_.empty)
        world_.phase = 0; // (an empty cockpit has nothing hostile: the drive works in it)
    if (!assets_.empty)
        assets_.species->spawn_encounter(world_, assets_.level);
    if (world_.fade_stretch == 64 && assets_.cloak_palette) {
        assets_.enemy_palette = *assets_.cloak_palette;
        for (int i = 192; i < 256; ++i)
            palette_colours_.colors[static_cast<std::size_t>(i)] =
                assets_.enemy_palette.colors[static_cast<std::size_t>(i)];
    }
    throttle_.target = 0;
    if (assets_.drive_frames > 0) {
        // The spindrive: the speed goes from 10 up to 190 by about 7 a frame and is held to the end (the way
        // into the system, or whatever else follows, slows the ship from there). The stars stream past as lines.
        drive_left_ = assets_.drive_frames;
        world_.objects[0].speed = 10;
        throttle_.target = 10;
    }
    if (!assets_.airplane_control)
        assets_.airplane_control = std::make_shared<bool>(false);
    controls_ = assets_.make_controls ? assets_.make_controls() : controls::make_original_flight_controls();
    if (assets_.controls_now)
        controls_serial_ = assets_.controls_now().first;
    if (!assets_.detail)
        assets_.detail = std::make_shared<int>(3);
    apply_engines();
    if (!assets_.greeting.empty()) {
        banner_ = assets_.greeting;
        banner_clock_ = banner_seconds * 15;
    }
    // One of the enemy ships is the target to begin with: the first (the largest).
    choose_next_target();
    view_sound();
    if (assets_.doors && !assets_.arrival_banner.empty())
        cues_.push_back(cues::bay_doors);
}

void combat_screen::show_drive_hits(std::vector<drive_hit> hits, std::function<std::unique_ptr<screen>()> after) {
    drive_hits_ = std::move(hits);
    after_hits_ = std::move(after);
    drive_hit_ = 0, drive_hit_left_ = 0;
}

screen_action combat_screen::drive_hit_step(screen_context& ctx) {
    constexpr int shown = 30 * 70 / 60; // (half a second of the original's clock each)
    if (assets_.cockpit)
        blink_.step();
    if (drive_hit_left_ > 0 && --drive_hit_left_ > 0)
        return screen_action::none();
    if (drive_hit_ == drive_hits_.size()) {
        drive_hits_.clear();
        palette_.restore(ctx.renderer);
        if (auto next = after_hits_ ? after_hits_() : nullptr)
            return screen_action::replace(std::move(next));
        return screen_action::pop();
    }
    const auto& hit = drive_hits_[drive_hit_++];
    ship_ = hit.ship;
    refresh_lights();
    world_
        .clear_lights(); // (no frame is thought here, so the last one's beams and ray are put out)
    view_stale_ = true;
    banner_ = hit.line;
    banner_clock_ = banner_seconds * 15;
    blink_.shake(shake_ticks);
    if (hit.broke)
        ctx.play(cues::hit);
    ctx.play(cues::system_damaged);
    drive_hit_left_ = shown;
    return screen_action::none();
}

void combat_screen::say(std::string line) {
    banner_ = std::move(line);
    banner_clock_ = banner_seconds * 15;
}

void combat_screen::view_sound() {
    const auto heard = flight::cues_of_view(
        world_.objects[static_cast<std::size_t>(world_.viewpoint)].speed, world_.viewpoint);
    cues_.push_back(heard.quiet);
    if (!heard.hum.empty())
        cues_.push_back(heard.hum);
}

void combat_screen::engine_sound(int before, int after) {
    if (const auto cue = flight::engine_cue(before, after, world_.viewpoint); !cue.empty())
        cues_.push_back(cue);
}

void combat_screen::play_waiting(screen_context& ctx) {
    for (const auto& wanted : cues_)
        if (const auto* name = std::get_if<cues::name>(&wanted))
            ctx.play(*name);
        else
            ctx.play_number(std::get<int>(wanted));
    cues_.clear();
}

void combat_screen::turn_flown(flight::attitude& look, const flight::turn_rates& rates) {
    if (!rates.yaw && !rates.pitch && !rates.roll)
        return;
    flight::turn(look, *assets_.math, rates);
    turned_yaw_ += static_cast<std::int16_t>(rates.yaw);
    turned_pitch_ += static_cast<std::int16_t>(rates.pitch);
    turned_roll_ += static_cast<std::int16_t>(rates.roll);
}

void combat_screen::steer() {
    const auto now = situation();
    const auto asked = controls_->take_turn(now);
    if (world_.held)
        return; // (a beam holds what is flown as it is)
    auto& look = world_.viewpoint != 0 ? missile_attitude_ : attitude_;
    if (controls_->basis() == controls::turn_basis::whole_frame) {
        constexpr std::uint16_t most_a_frame = 0x2000; // (45 degrees)
        turn_flown(look, flight::frame_turn(asked, most_a_frame));
        return;
    }
    // (A turn is a signed 16-bit number: half a turn a second is as much as it can say.)
    const auto most =
        static_cast<std::uint16_t>(std::clamp(controls_->turn_limit(now.craft_turn, now), 0, 0x7FFF));
    turn_flown(look, flight::limit_turn(asked, most, timing.rate)); // (the limit is by the second: a frame has its share)
}

void combat_screen::step_detail() {
    *assets_.detail = *assets_.detail <= 1 ? 3 : *assets_.detail - 1;
    still_target_.reset();
    banner_ = assets_.detail_text + std::string(detail_name(*assets_.detail));
    banner_clock_ = 3 * 15;
}

void combat_screen::go_to_origin() {
    auto& flown = world_.objects[static_cast<std::size_t>(world_.viewpoint)];
    flown.x = flown.y = flown.z = 0;
    flown.heading = flown.pitch = flown.roll = 0;
    flown.speed = 0;
    if (world_.viewpoint == 1)
        turret_aim_.reset();
    auto& look = world_.viewpoint != 0 ? missile_attitude_ : attitude_;
    look = {};
    look.orientation = flight::matrix_from_angles(*assets_.math, 0, 0, 0);
    view_stale_ = true;
}

bool combat_screen::drive_trap_springs() {
    const auto said = assets_.on_drive_trap ? assets_.on_drive_trap(ship_) : std::string();
    if (said.empty())
        return false;
    banner_ = said;
    banner_clock_ = banner_seconds * 15;
    blink_.shake(trap_ticks);
    return true;
}

void combat_screen::settle_win() {
    // (The original marks the beaten world the moment the fight ends, not when its line goes.)
    if (stays_after_win_ && !practice_ && won_ && !settled_)
        end_fight();
}

void combat_screen::tell_of_hostilities() {
    // (A fight won has had its shooting, whatever the state of the world is by now.)
    if (assets_.on_hostilities && (world_.phase >= 2 || won_))
        std::exchange(assets_.on_hostilities, {})();
}

void combat_screen::end_fight() {
    tell_of_hostilities();
    if (assets_.on_end)
        assets_.on_end(ship_, missiles_, won_ && !settled_);
    settled_ = settled_ || won_;
}

bool combat_screen::save_refused() const { return world_.phase != 0; }

bool combat_screen::can_pause() const {
    return assets_.on_pause && drive_hits_.empty() && passing_ == 0 && coming_in_ == 0 && drive_left_ <= 0 &&
           flash_clock_ == 0 && pod_phase_ < 0 && !over_;
}

// The probe's time is up: a system in reach opens, one with a species answers unless fighting has begun, and
// otherwise what it found is said.
void combat_screen::probe_arrives() {
    settle_win(); // (a probe that lands as the fight ends finds the world as the win leaves it)
    if (assets_.probe_chart)
        probe_chart_ = assets_.probe_chart();
    if (!probe_chart_ && assets_.probe_system && world_.phase == 0)
        probe_next_ = assets_.probe_system();
    if (!probe_chart_ && !probe_next_ && assets_.probe_reply)
        if (auto line = assets_.probe_reply(); !line.empty()) {
            banner_ = std::move(line);
            banner_clock_ = banner_seconds * 15;
        }
}

void combat_screen::apply_engines() {
    const int power = ship_.power_capacity();
    if (power == engines_)
        return;
    engines_ = power;
    auto& own = world_.objects[0];
    own.top_speed = static_cast<std::int16_t>(power);
    // A ship going faster than that is slowed at once, and the throttle with it while the ship is flown.
    if (static_cast<std::uint16_t>(own.speed) > static_cast<std::uint16_t>(power)) {
        own.speed = own.top_speed;
        if (world_.viewpoint == 0)
            throttle_.target = own.top_speed;
    }
}

// The blasters of a craft charge up a little each frame, and each barrel of the turret takes back a shot on
// every eighth beat of the game's clock (the beat of the frame before: the original steps this before the beat
// moves on).
void combat_screen::recharge_weapons(int ticks) {
    blaster_charge_ = std::min(blaster_full, blaster_charge_ + ticks * 5);
    if (world_.beat != 0xFFFF && (world_.beat & 7) == 0)
        for (auto& heat : turret_heat_)
            heat = std::min(heat + 1, 3);
}

void combat_screen::come_out_of_drive() {
    coming_in_ = coming_in_frames;
    world_.objects[0].speed = coming_in_speed;
    throttle_.target = 0;
    cues_.push_back(cues::drive_slowing);
}

void combat_screen::pass_by(std::string line, next_fn on_key, next_fn on_timeout) {
    passing_ = passing_frames;
    passed_key_ = std::move(on_key);
    passed_by_ = std::move(on_timeout);
    banner_ = std::move(line);
    banner_clock_ = 4 * 15;
    auto& own = world_.objects[0];
    own.speed = passing_speed;
    own.top_speed = passing_top_speed;
    throttle_.target = passing_throttle;
    target_ = world_.count > 2 ? 2 : -1;
    cues_.push_back(cues::pass_by);
}

void combat_screen::passing_frame() {
    ++frames_;
    view_stale_ = true;
    if (assets_.cockpit)
        glow_.step();
    refresh_lights();
    if (target_ >= 0)
        target_spin_ = static_cast<std::uint16_t>(target_spin_ + 0x80 * ticks_per_frame);
    auto& own = world_.objects[0];
    flight::space_object ship;
    ship.speed = own.speed;
    ship.top_speed = own.top_speed;
    flight::accelerate(ship, throttle_.target, ticks_per_frame);
    engine_sound(own.speed, ship.speed);
    own.speed = ship.speed;
    move_stars();
    --passing_;
}

void combat_screen::frame() {
    if (passing_ > 0) {
        passing_frame();
        return;
    }
    if (coming_in_ > 0) {
        // Nothing but the view and the stars move. The ship slows as it comes, the stars' rush with it, and
        // the last frame leaves it standing.
        ++frames_;
        view_stale_ = true;
        move_stars();
        flight::space_object ship;
        ship.speed = world_.objects[0].speed;
        ship.top_speed = coming_in_speed;
        flight::accelerate(ship, coming_in_low_speed, ticks_per_frame);
        world_.objects[0].speed = --coming_in_ == 0 ? std::int16_t{0} : ship.speed;
        return;
    }
    apply_engines();
    ++frames_;
    view_stale_ = true;
    recharge_weapons(ticks_per_frame);
    if (assets_.cockpit)
        glow_.step();
    refresh_lights();
    if (target_ >= 0 && detail() == 3)
        target_spin_ = static_cast<std::uint16_t>(target_spin_ + 0x80 * ticks_per_frame);
    steer();
    // The movement of what is being flown, the ship or a missile: speed toward the throttle,
    // heading from the turns. (The ship, when not flown, goes on at the speed it has.)
    {
        auto& flown = world_.objects[static_cast<std::size_t>(world_.viewpoint)];
        const auto& look = world_.viewpoint == 0 ? attitude_ : missile_attitude_;
        flight::space_object ship;
        ship.speed = flown.speed;
        ship.top_speed = flown.top_speed;
        // (The turret is part of the ship and goes at the ship's speed whatever the throttle says.)
        if (world_.viewpoint != 1)
            flight::accelerate(ship, (world_.viewpoint == 0 ? throttle_ : missile_throttle_).target,
                               ticks_per_frame);
        engine_sound(flown.speed, ship.speed);
        flown.speed = ship.speed;
        flown.heading = look.heading, flown.pitch = look.pitch, flown.roll = look.roll;
    }

    if (pod_phase_ >= 0) {
        world_.clear_lights(); // (nothing thinks in the pod's frames)
        pod_frame();
    } else {
    world_.shield_front = ship_.shield_front();
    world_.shield_back = ship_.shield_back();
    world_.fifth_group_third = ship_.fitted_at(4, 2);
    // (the word the original tests is the ship's speed: the enemy warns only a ship that moves.)
    world_.approach.power = world_.objects[0].speed != 0;
    world_.approach_step();
    world_.advance_beat();
    world_.move_all();

    // What the enemy ships notice: the main gun alarms them (the cannon and missiles do not).
    combat::senses senses;
    senses.player_firing = world_.alarm_frames != 0;
    senses.may_dodge = world_.fired_now;
    world_.enemy_ai = [this, senses](combat::world& w, int i) {
        assets_.species->think(w, i, senses);
    };
    world_.think_all();
    world_.end_frame();
    // When the target is gone (or its place has gone to something else) the next is chosen.
    if (target_ >= 0) {
        const auto& o = world_.objects[static_cast<std::size_t>(target_)];
        if (o.state() == 0 || o.owner == 1 || o.category <= 2)
            choose_next_target();
    }

    if (system_name_clock_ > 0)
        --system_name_clock_;
    for (const auto& e : world_.events) {
        switch (e.what) {
        case combat::event::kind::sound:
            cues_.push_back(e.value);
            break;
        case combat::event::kind::pod_ready:
            // The pod's time is up: a rush at speed 170 with the sounds of the leaving.
            pod_phase_ = 0, pod_frames_ = 0;
            cues_.push_back(cues::pod_rush);
            world_.objects[static_cast<std::size_t>(world_.viewpoint)].speed = 0xaa;
            missile_throttle_.target = 0xaa;
            break;
        case combat::event::kind::probe_ready:
            probe_arrives();
            break;
        case combat::event::kind::view_lost:
            leave_missile();
            break;
        case combat::event::kind::missile_struck:
            // The missile hit something: a white-out over the view, a shake, and back to the ship.
            flash_object_ = world_.last_struck;
            cues_.push_back(cues::hit);
            leave_missile(false); // (the ship's own sounds come back when the white-out is over)
            flash_clock_ = flash_ticks;
            blink_.shake(flash_ticks);
            break;
        case combat::event::kind::rammed:
            ship_.break_panel(rng_);
            blink_.shake(shake_ticks);
            break;
        case combat::event::kind::systems_hit:
        case combat::event::kind::player_hit:
            // Heard and felt from the ship and its turret.
            if (world_.viewpoint < 2) {
                blink_.shake(shake_ticks);
                cues_.push_back(cues::hit);
            }
            // The hit breaks things on the ship; what finds nothing left to break does nothing (the
            // original's ship is never lost by damage).
            {
                const int by = assets_.empty ? 0 : assets_.species->number();
                const int amount = assets_.hit_amount ? assets_.hit_amount(by, e.value) : e.value;
                hits_ += amount;
                const auto effect =
                    assets_.empty ? combat::hit_effect::breaks : assets_.traits.hits;
                const int left = assets_.systems_hit
                                     ? assets_.systems_hit(ship_, by, effect, amount, rng_)
                                     : ship_.hit(effect, amount, rng_);
                world_.absorbed += amount - left;
            }
            system_name_clock_ = 3 * timing.rate;
            break;
        case combat::event::kind::demand:
            banner_ = assets_.messages[5] + std::to_string(e.value) + assets_.messages[6];
            banner_clock_ = banner_seconds * 15;
            break;
        case combat::event::kind::surrendered:
            ship_.jettison(e.value, rng_);
            banner_ = std::to_string(e.value) + assets_.messages[7];
            banner_clock_ = banner_seconds * 15;
            won_ = true;
            ends_with_banner_ = true;
            break;
        case combat::event::kind::loot:
            ship_.add_spare(e.value, 1);
            break;
        case combat::event::kind::cleared:
            won_ = true;
            break;
        case combat::event::kind::halted:
            (world_.viewpoint == 0 ? throttle_ : missile_throttle_).target = 0;
            break;
        case combat::event::kind::bumped:
            blink_.shake(bump_ticks);
            break;
        case combat::event::kind::message:
            banner_ = assets_.messages[static_cast<std::size_t>(e.value)];
            banner_clock_ = banner_seconds * 15;
            // (The lines of the fight's end, 8 to 10: when they have been up their time it is over.)
            if (e.value >= 8 && e.value <= 10) {
                ends_with_banner_ = true;
                if (world_.viewpoint != 0 && pod_phase_ < 0)
                    leave_missile(); // (the view goes back to the ship)
            }
            break;
        default:
            break;
        }
    }
    world_.events.clear();
    settle_win();
    // When the fight is over the unguided missiles still flying are taken back into the store.
    if (won_ && !missiles_returned_) {
        missiles_returned_ = true;
        missiles_ += world_.take_back_unguided();
    }
    if (banner_clock_ > 0 && --banner_clock_ == 0 && ends_with_banner_)
        over_ = true;
    }
    // The stars move when the view is drawn, which is after everything else of the frame (they
    // draw from the fight's generator, as the original's do).
    move_stars();
}

void combat_screen::move_stars() {
    flight::starfield::motion m;
    m.yaw = static_cast<std::int16_t>(turned_yaw_);
    m.pitch = static_cast<std::int16_t>(turned_pitch_);
    m.roll = static_cast<std::int16_t>(turned_roll_);
    m.speed = world_.objects[static_cast<std::size_t>(world_.viewpoint)].speed;
    m.frame_ticks = timing.rate;
    const auto& l = assets_.layout;
    m.field_width = l.star_field_w, m.field_height = l.star_field_h;
    if (world_.viewpoint == 0)
        stars_.step(*assets_.math, rng_, assets_.star_tables, m, l.window.w - 1, l.window.h - 1);
    else
        missile_stars_.step(*assets_.math, rng_, assets_.star_tables, m, l.space.width - 1,
                            view_height() - 1);
    turned_yaw_ = turned_pitch_ = turned_roll_ = 0;
}

bool combat_screen::is_enemy_ship(const combat::object& o) const {
    // Ships, fighters and carriers of the enemy species (kinds 3 to 6), not the parts riding on them.
    return o.category >= 3 && o.category <= 6 && (o.owner & 0x7F) == assets_.species->number();
}

std::string combat_screen::target_text() const {
    if (target_ < 0)
        return "NOTHING TARGETED";
    const auto& me = world_.objects[0];
    const auto& t = world_.objects[static_cast<std::size_t>(target_)];
    const auto a = combat::aim_at(me, t);
    // Which way to turn to face it (turning right is a positive yaw), and how far away it is.
    const int yaw = static_cast<std::int16_t>(a.yaw_error),
              pitch = static_cast<std::int16_t>(a.pitch_error);
    std::string cue;
    if (std::abs(yaw) < 0x0600 && std::abs(pitch) < 0x0600)
        cue = "AHEAD";
    else
        cue = std::string(std::abs(yaw) < 0x0600 ? ""
                          : yaw > 0              ? "RIGHT "
                                                 : "LEFT ") +
              (std::abs(pitch) < 0x0600 ? ""
               : pitch > 0              ? "UP"
                                        : "DOWN");
    return "TARGET RANGE " + std::to_string(a.gap) + " " + cue;
}

void combat_screen::choose_next_target() {
    still_target_.reset();
    const int species = assets_.species ? assets_.species->number() : 0;
    const auto traits = assets_.empty ? combat::fight_traits{} : assets_.traits; // (no enemy: none)
    const bool held = combat::target_held(world_.objects, traits, species);
    target_ = combat::next_target(world_.objects, world_.count, target_, traits, species);
    if (target_ >= 0 && world_.objects[static_cast<std::size_t>(target_)].state() == 0)
        target_ = -1;
    // A new target is first seen from behind; below the most detail, from one side or the other in turn.
    if (!held && target_ >= 0)
        target_spin_ = detail() == 3 ? 0x8000 : static_cast<std::int16_t>(target_spin_) < 1 ? 0x6000 : 0xA000;
}

void combat_screen::launch(int type) {
    if (missiles_ <= 0)
        return;
    if (!world_.weapon_chosen(type))
        return;
    if (type == 1 && target_ < 0)
        return; // a homing missile needs something to follow
    if (const int made = world_.launch_missile(type, target_); made >= 0) {
        --missiles_;
        // A kamikaze or a fighter is flown by the pilot from the moment it leaves.
        if (world_.objects[static_cast<std::size_t>(made)].kind == 0)
            fly_missile(made);
    }
}

screen_action combat_screen::update(screen_context& ctx) {
    tell_of_hostilities();
    take_stars();
    if (back_from_room_) {
        back_from_room_ = false;
        // The view is set up afresh, with stars of its own.
        stars_.scatter(rng_, assets_.star_tables, assets_.layout.window.w, assets_.layout.window.h);
        ctx.play(cues::stop);
        view_sound();
    }
    if (paused_) {
        // Back from the pause: the view's sounds again, and what was chosen there.
        chosen_ = paused_->what;
        paused_.reset();
        ctx.play(cues::stop);
        view_sound();
        still_target_.reset();
        if (assets_.controls_now)
            if (const auto [serial, make] = assets_.controls_now(); serial != controls_serial_) {
                controls_serial_ = serial;
                controls_ = make ? make() : controls::make_original_flight_controls();
            }
    }
    auto action = step(ctx);
    tell_of_hostilities();
    // Leaving the cockpit leaves its sounds behind.
    if (action.what != screen_action::kind::none && action.what != screen_action::kind::push)
        ctx.play(cues::stop);
    // (A screen that stays on top is drawn next: the original draws each frame as it is run.)
    if (action.what == screen_action::kind::none)
        settle_view();
    return action;
}

screen_action combat_screen::step(screen_context& ctx) {
    if (!drive_hits_.empty())
        return drive_hit_step(ctx);
    if (passing_ > 0) {
        const bool key = ctx.input.any_pressed();
        if (!key)
            run_clock(ctx);
        if (key || passing_ == 0) {
            auto& next = key ? passed_key_ : passed_by_;
            if (!key)
                ctx.play(cues::passage_gone_by);
            passing_ = 0;
            palette_.restore(ctx.renderer);
            if (next)
                if (auto screen = next())
                    return screen_action::replace(std::move(screen));
            return screen_action::pop();
        }
        return screen_action::none();
    }
    if (coming_in_ > 0) {
        run_clock(ctx);
        return screen_action::none();
    }
    if (drive_left_ > 0) {
        // The spindrive takes no orders: the stars rush by, and then on to where it leads.
        const int before = frames_;
        throttle_.target = static_cast<std::int16_t>(
            std::min(coming_in_speed, 10 + 7 * (assets_.drive_frames - drive_left_)));
        world_.objects[0].speed = throttle_.target;
        run_clock(ctx);
        drive_left_ -= frames_ - before;
        if (drive_left_ <= 0) {
            palette_.restore(ctx.renderer);
            if (assets_.after_drive)
                if (auto next = assets_.after_drive()) {
                    // The way in goes on from the rush: the same stars, still streaming.
                    if (auto* there = dynamic_cast<combat_screen*>(next.get()); there && there->coming_in())
                        there->stars_ = stars_;
                    return screen_action::replace(std::move(next));
                }
            return screen_action::pop();
        }
        return screen_action::none();
    }
    if (!assets_.arrival_banner.empty()) {
        // The line stays up for 111 ticks of the PC's clock (the doors begin to move at once).
        ++arrival_updates_;
        // Once the doors are open (58 ticks of the original's clock after the cockpit appears) the
        // ship is at speed 150 for 40 ticks, then slows by ten a tick to a stop: the stars rush and
        // settle (read off the original's own speed word).
        if (assets_.doors) {
            const int open_at = 58 * 700000 / 182065;
            const int settled_at = open_at + 53 * 700000 / 182065;
            if (arrival_updates_ == open_at)
                cues_.push_back(cues::bay_doors_open), cues_.push_back(cues::launch);
            if (arrival_updates_ == settled_at) {
                throttle_.target = 0; // (the surge is over: the ship stands)
                world_.objects[0].speed = 0;
                view_sound(); // (the flight begins)
            }
            if (arrival_updates_ >= open_at && arrival_updates_ < settled_at) {
                const int ticks = static_cast<int>((arrival_updates_ - open_at) * 182065LL / 700000);
                const int speed = ticks < 40 ? 150 : std::max(0, 150 - 10 * (ticks - 39));
                throttle_.target = static_cast<std::int16_t>(speed);
                world_.objects[0].speed = static_cast<std::int16_t>(speed);
            }
        }
        if (arrival_updates_ * 182065LL / 700000 < 111) {
            banner_ = assets_.arrival_banner;
            banner_clock_ = 2;
        } else if (banner_ == assets_.arrival_banner) {
            banner_clock_ = 0;
        }
    }
    if (assets_.cockpit)
        blink_.step();
    auto asked = controls_->orders(ctx.input, situation());
    using choice = assets::pause_request::choice;
    const auto chosen = std::exchange(chosen_, choice::none);
    asked.save_game = asked.save_game || chosen == choice::save;
    asked.load_game = asked.load_game || chosen == choice::load;
    // (The original's pod key leaves a practice fight: here it pauses, and the pause offers to leave.)
    if (chosen == choice::leave || (practice_ && asked.leave_practice && !assets_.on_pause)) {
        palette_.restore(ctx.renderer);
        return screen_action::pop();
    }
    if ((asked.pause || (practice_ && asked.leave_practice)) && can_pause()) {
        paused_ = std::make_shared<assets::pause_request>();
        if (auto menu = assets_.on_pause(paused_, practice_, save_refused())) {
            palette_.restore(ctx.renderer);
            ctx.play(cues::stop);
            return open_over(std::move(menu));
        }
        paused_.reset();
    }
    if (asked.escape_pod && assets_.on_pod && pod_phase_ < 0) {
        // The pod needs a home base to go to; it leaves the ship and is flown for a moment.
        const auto refusal = assets_.pod_refusal ? assets_.pod_refusal() : std::string();
        if (!refusal.empty()) {
            banner_ = refusal;
            banner_clock_ = banner_seconds * 15;
        } else if (const int pod = world_.launch_pod(); pod >= 0) {
            fly_missile(pod);
        }
    }
    if (assets_.on_file_dialog && (asked.save_game || asked.load_game) && pod_phase_ < 0) {
        if (save_refused()) {
            // (Not while there is a battle: a cockpit near ships that have not turned on the player may.)
            banner_ = assets_.no_save_in_battle;
            banner_clock_ = banner_seconds * 15;
        } else if (auto dialog = assets_.on_file_dialog(asked.save_game, loaded_)) {
            return open_over(std::move(dialog));
        }
    }
    if (asked.status_page && !practice_ && assets_.on_status && pod_phase_ < 0 && world_.viewpoint == 0)
        if (auto page = assets_.on_status())
            return open_over(std::move(page));
    if (asked.engine_room && !practice_ && assets_.on_engine_room && pod_phase_ < 0 &&
        world_.viewpoint < 2) {
        if (auto room = assets_.on_engine_room(ship_)) {
            palette_.restore(ctx.renderer);
            ctx.play(cues::engine_room);
            back_from_room_ = true;
            return open_over(std::move(room));
        }
    }
    if (asked.probe && !practice_ && pod_phase_ < 0 && world_.viewpoint == 0 &&
        world_.launch_probe() >= 0 && !assets_.probe_launched.empty()) {
        banner_ = assets_.probe_launched;
        banner_clock_ = banner_seconds * 15;
    }
    if ((asked.spindrive && assets_.on_spindrive) || (asked.emergency_spindrive && assets_.on_emergency)) {
        // The plain spindrive and the emergency one (the refusals are the same; the plain one is also refused while
        // the enemy is fighting).
        const bool emergency = asked.emergency_spindrive;
        if (drive_trap_springs())
            return screen_action::none();
        auto refusal = assets_.emergency_refusal ? assets_.emergency_refusal(ship_) : std::string();
        if (refusal.empty() && !emergency && world_.phase == 2)
            refusal = assets_.spindrive_in_fight;
        if (!refusal.empty()) {
            banner_ = refusal;
            banner_clock_ = banner_seconds * 15;
        } else {
            palette_.restore(ctx.renderer);
            end_fight();
            auto next = emergency ? assets_.on_emergency(world_.phase == 2, ship_, missiles_, rng_, *this)
                                  : assets_.on_spindrive(ship_, missiles_);
            if (next)
                return screen_action::replace(std::move(next));
            if (!drive_hits_.empty())
                return screen_action::none();
            return screen_action::pop();
        }
    }
    // The star chart (Navigate) is over the fight; a destination chosen there and the spindrive
    // asked for ends it.
    if (departure_ && *departure_ != 0) {
        const bool emergency = *departure_ == 2;
        departure_.reset();
        if (drive_trap_springs())
            return screen_action::none();
        palette_.restore(ctx.renderer);
        end_fight();
        auto next = emergency ? assets_.on_emergency(world_.phase == 2, ship_, missiles_, rng_, *this)
                              : assets_.on_spindrive(ship_, missiles_);
        if (next)
            return screen_action::replace(std::move(next));
        if (!drive_hits_.empty())
            return screen_action::none();
        return screen_action::pop();
    }
    if (*loaded_) {
        // A game was loaded from the dialog over this cockpit: it takes this one's place.
        palette_.restore(ctx.renderer);
        return screen_action::replace(std::move(*loaded_));
    }
    if (probe_chart_)
        return open_over(std::move(probe_chart_));
    if (probe_next_) {
        palette_.restore(ctx.renderer);
        end_fight();
        return screen_action::replace(std::move(probe_next_));
    }
    if (asked.navigate && !practice_ && assets_.on_navigate && pod_phase_ < 0) {
        auto nav = assets_.on_navigate(ship_, world_.phase == 2);
        departure_ = nav.departure;
        if (nav.chart)
            return open_over(std::move(nav.chart));
    }
    if (over_) {
        if (stays_after_win_ && !practice_) {
            end_fight();
            over_ = ends_with_banner_ = false; // (the line goes, and the cockpit is simply quiet)
        } else {
            palette_.restore(ctx.renderer);
            end_fight();
            return screen_action::pop();
        }
    }
    if (flash_clock_ > 0) {
        if (--flash_clock_ == 0) { // the white-out: nothing moves
            view_sound();
            play_waiting(ctx);
        }
        return screen_action::none();
    }
    if (pod_phase_ >= 0) {
        // The pod's end takes no orders.
        run_clock(ctx);
        if (pod_done_) {
            palette_.restore(ctx.renderer);
            assets_.on_pod();
            if (assets_.after_pod)
                if (auto next = assets_.after_pod())
                    return screen_action::replace(std::move(next));
            return screen_action::pop();
        }
        return screen_action::none();
    }
    const int flown = world_.viewpoint;
    auto& throttle = flown != 0 ? missile_throttle_ : throttle_;
    {
        const auto moves = controls_->fly(ctx.input, situation());
        flight::space_object engines;
        engines.top_speed = world_.objects[static_cast<std::size_t>(flown)].top_speed;
        if (moves.faster == controls::throttle_move::all_the_way)
            throttle.full(engines);
        else if (moves.faster == controls::throttle_move::step)
            throttle.faster(engines);
        if (moves.slower == controls::throttle_move::all_the_way)
            throttle.target = 0;
        else if (moves.slower == controls::throttle_move::step)
            throttle.slower();
        if (asked.next_view)
            next_view();
        if (flown >= 2 && asked.match_speed) {
            // As fast as what is in the sights, but no faster than the craft can go.
            if (const auto s = world_.in_sight(flown); s.index != 0)
                missile_throttle_.target = static_cast<std::int16_t>(world_.matching_speed(flown, s.index));
        }
        // Giving the missile up: it is gone, and goes back in the store.
        if (flown >= 2 && asked.return_chassis && world_.give_up(flown))
            ++missiles_;
        if (asked.go_to_origin)
            go_to_origin();
        if (asked.lower_detail)
            step_detail();
        if (asked.toggle_airplane)
            *assets_.airplane_control = !*assets_.airplane_control;
        if ((asked.lower_detail || asked.toggle_airplane) && assets_.on_toggle)
            assets_.on_toggle();
    }
    // The main gun fires while the key is held; the cannon (a heavier gun that cannot hurt big
    // ships) fires one barrel after another.
    // (The game's clock misses one simulation tick in seven: the waits count the ticks it makes.)
    if (clock_skip_ + 1 < ticks_per_skip) {
        if (fire_clock_ > 0 && --fire_clock_ == 0 && flown == 0)
            cues_.push_back(cues::gun_ready); // (the main gun is ready again)
        if (blaster_clock_ > 0)
            --blaster_clock_;
    }
    // The fire key has to have been let go since the view changed; the turret's barrels start from
    // the first again each time it is.
    if (!asked.fire) {
        fire_ready_ = true;
        gun_ = 0;
    }
    const bool firing = asked.fire && fire_ready_;
    if (firing && flown == 0 && fire_clock_ == 0) {
        if (world_.weapon_chosen(3))
            world_.fire_main_gun(ship_.main_gun_damage());
        fire_clock_ = ship_.main_gun_delay();
    }
    // (Whatever is flown, a shot is a shot at them: a species that will not be fought is asked first.)
    if (firing && flown != 0 && world_.weapon_chosen(3) && blaster_clock_ == 0) {
        blaster_clock_ = blaster_delay;
        if (flown == 1) {
            fire_turret();
        } else {
            // A craft with blasters (a fighter) fires them in bursts the charge allows.
            const auto& craft = world_.objects[static_cast<std::size_t>(flown)];
            if (craft.weapons != 0 && blaster_charge_ > blaster_least) {
                blaster_charge_ -= blaster_cost;
                world_.fire_blasters(flown, craft.weapons,
                                     std::min<int>(world_.in_sight(flown).reach, 800));
            }
        }
    }
    {
        if (asked.jettison)
            world_.surrender();
        if (asked.next_target)
            choose_next_target();
        if (asked.radar_out)
            radar_.zoom_out();
        if (asked.radar_in)
            radar_.zoom_in();
        if (asked.show_frame_rate && flown == 0) {
            banner_ = assets_.frame_rate_text + std::to_string(600 / ticks_per_frame);
            banner_clock_ = 3 * 15;
        }
        // (The weapons are only launched from the ship, one for each press of the key: the original
        // takes its keys from the keyboard's buffer and has no wait of its own, only the cap on
        // how many are in flight.)
        if (flown == 0 && asked.kamikaze)
            launch(0);
        if (flown == 0 && asked.guided_missile)
            launch(1);
        if (flown == 0 && asked.fighter)
            launch(2);
    }
    run_clock(ctx);
    return screen_action::none();
}

void combat_screen::run_clock(screen_context& ctx) {
    // The game's clock misses one simulation tick in seven.
    if (++clock_skip_ >= ticks_per_skip)
        clock_skip_ = 0;
    else if (++frame_clock_ >= ticks_per_frame) {
        frame_clock_ = 0;
        frame();
    }
    play_waiting(ctx);
}

void combat_screen::pod_frame() {
    // Three stretches of frames, each with its sound; the last slows the pod. The world stands
    // still (only the stars and the pod's speed go on).
    constexpr int lengths[3] = {3, 7, 3};
    if (++pod_frames_ < lengths[pod_phase_] * timing.rate) // (the stretches are 3, 7 and 3 seconds)
        return;
    pod_frames_ = 0;
    if (++pod_phase_ == 3) {
        pod_done_ = true;
        pod_phase_ = 2;
        return;
    }
    cues_.push_back(pod_phase_ == 1 ? cues::passage_gone_by : cues::drive_slowing);
    if (pod_phase_ == 2)
        missile_throttle_.target = 10;
}

void combat_screen::draw_cockpit_sight(render::renderer& r, int mx, int my, int eye, int range) {
    const bool unseen = !assets_.empty && assets_.traits.fought_unseen;
    draw_sight(r, {}, mx, my, sight_shows_box(world_.in_sight(eye).gap, range, unseen), frames_,
               assets_.layout.sight_colour);
}

void combat_screen::refresh_lights() {
    // Each fitted item has a light on the panels: dark when nothing is fitted there, dim when it is
    // fitted but not working, bright when it works, and another colour once it has been hit. A
    // light is painted by replacing the colour it has now.
    if (panel_.empty() || assets_.lights.size() != 55)
        return;
    struct group {
        int count;
        std::uint16_t fitted, stamp, working;
    };
    // In the order of the table: (the fitted flag, the hit mark, what the item works as).
    static constexpr group groups[5] = {{13, 106, 132, 119},
                                        {13, 66, 92, 79},
                                        {10, 0, 20, 10},
                                        {7, 146, 160, 153},
                                        {12, 30, 54, 42}};
    std::size_t light = 0;
    for (const auto& g : groups) {
        for (int i = 0; i < g.count; ++i, ++light) {
            const auto at = [&](std::uint16_t base) {
                return ship_.at(static_cast<std::uint16_t>(base + i));
            };
            const int state = (at(g.fitted) != 0) + static_cast<std::int8_t>(at(g.stamp)) * 2;
            const int item = static_cast<std::int8_t>(at(g.working));
            const std::uint8_t colour = state == 0   ? assets_.light_colours[0]
                                        : state == 1 ? assets_.light_colours[item == 0 ? 1 : 2]
                                                     : assets_.light_colours[3];
            auto& now = light_now_[light];
            if (state == now)
                continue;
            const auto& rect = assets_.lights[light];
            compositor_.paint_light(panel_, rect.x, rect.y, rect.w, rect.h, now, colour);
            now = colour;
        }
    }
}

void combat_screen::draw_target_model() {
    draw_target_model_into(compositor_.picture().data(), compositor_.width());
}

void combat_screen::draw_target_model_into(std::uint8_t* pixels, int stride) {
    if (target_ < 0)
        return;
    shown_target shown;
    if (still_target_)
        shown = *still_target_;
    else {
        combat::world copy = world_; // (not settled yet: shown without changing the target)
        shown = show_target(copy, target_, target_spin_);
    }
    const formats::model_catalog& catalog =
        (shown.model >> 8) == 1 ? *assets_.enemy : *assets_.player.models;
    const std::size_t object = shown.model & 0x7F;
    if (object >= catalog.objects.size() || catalog.objects[object].detail.empty())
        return;
    const auto orientation =
        space3d::object_orientation(*assets_.player.trig, shown.heading, 0, 0);
    auto model = present::object_of(catalog, object);
    model.y = shown.y, model.z = shown.z;
    model.orientation = orientation;
    model.animation = shown.animation;
    model.lit = shown.lit;
    model.plain = detail() < 2;
    target_painter_->begin(target_view_, {pixels, stride});
    target_painter_->draw(model);
    target_painter_->end();
}

void combat_screen::draw_target_hull(render::renderer& r) {
    if (target_ < 0)
        return;
    const auto& o = world_.objects[static_cast<std::size_t>(target_)];
    draw_hull_bar(r, o.hull, o.damage_taken, assets_.layout.hull_bar);
}

void combat_screen::draw_radar(render::renderer& r, int eye, int x0, int y0) {
    // The marks go on the field under the view: a pixel or a line at a time.
    class field final : public flight::radar_canvas {
    public:
        field(render::renderer& target, int x0, int y0, int w, int h) : r_(target) {
            view_.origin_x = x0, view_.origin_y = y0;
            view_.max_x = w - 1, view_.max_y = h - 1;
        }
        void plot(int x, int y, int colour) override {
            r_.plot(view_, {static_cast<render::color_index>(colour), render::color_op::replace}, x,
                    y);
        }
        void line(int x0, int y0, int x1, int y1, int colour) override {
            r_.line(view_, {static_cast<render::color_index>(colour), render::color_op::replace},
                    x0, y0, x1, y1);
        }

    private:
        render::renderer& r_;
        render::view view_;
    } canvas(r, x0, y0, radar_.field_width(), radar_.field_height());
    radar_.draw_rings(canvas);
    const auto& me = world_.objects[static_cast<std::size_t>(eye)];
    const auto camera = flight::matrix_from_angles(*world_.env().math, me.heading,
                                                   static_cast<std::uint16_t>(0 - me.pitch),
                                                   static_cast<std::uint16_t>(0 - me.roll));
    // (From a missile the ship itself is one of the marks.)
    for (int i = eye == 0 ? 1 : 0; i < world_.count; ++i) {
        const auto& o = world_.objects[static_cast<std::size_t>(i)];
        if (i == eye || o.state() == 0 || o.category == 7 || o.category == 0x80)
            continue;
        flight::radar::contact c;
        c.dx = w16(o.x - me.x), c.dy = w16(o.y - me.y), c.dz = w16(o.z - me.z);
        c.category = o.category;
        c.chosen = i == target_;
        radar_.draw_contact(canvas, *world_.env().math, camera, c);
    }
}

void combat_screen::draw_target_bracket(render::renderer& r, const render::view& window, int cx,
                                        int cy) {
    // A bracket on the chosen target, wherever the view puts it (clipped to the window).
    if (target_ < 0 || !assets_.bracket || !world_.env().math)
        return;
    const auto& me = world_.objects[0];
    const auto& t = world_.objects[static_cast<std::size_t>(target_)];
    draw_bracket(r, window, *assets_.bracket, *world_.env().math, me.heading, me.pitch, me.roll, w16(t.x - me.x),
                 w16(t.y - me.y), w16(t.z - me.z), cx, cy);
}

space3d::mat3 combat_screen::view_of(const space3d::trig& t, const flight::attitude& look) {
    std::uint16_t heading = look.heading, pitch = look.pitch, roll = look.roll;
    // A craft that has pitched over backwards is looked out of the right way up: turned about, and rolled
    // the other way round. (The same direction, in the numbers the original draws with.)
    if (const int tilt = static_cast<std::int16_t>(pitch); tilt > 0x4000 || tilt < -0x4000) {
        heading = static_cast<std::uint16_t>(heading + 0x8000);
        pitch = static_cast<std::uint16_t>(0x8000 - pitch);
        roll = static_cast<std::uint16_t>(0x8000 - roll);
    }
    return space3d::rotation_zyx(t, heading, static_cast<std::uint16_t>(0 - pitch), roll);
}

bool combat_screen::shows_missile_scene() const {
    return assets_.cockpit && assets_.missile_panel && (world_.viewpoint != 0 || flash_clock_ > 0);
}

std::optional<combat_screen::scene_eye> combat_screen::eye_now() const {
    if (shows_missile_scene()) {
        // (While the escape pod makes its way home only the stars are in the view.)
        if (pod_phase_ >= 0 || world_.viewpoint == 0)
            return std::nullopt;
        const int view_h = view_height(), across = assets_.layout.space.width;
        return scene_eye{world_.viewpoint,
                         &missile_attitude_,
                         {0, 0, across - 1, view_h - 1, (across - 1) / 2, (view_h - 1) / 2}};
    }
    // (In the meeting on a journey only the stars are in the view.)
    if (passing_ != 0)
        return std::nullopt;
    const auto window = scene_window();
    return scene_eye{0, &attitude_, {window.left, window.top, window.right, window.bottom}};
}

combat_screen::view_of_frame combat_screen::look_out(combat::world& world, const scene_eye& from, bool rays) {
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    view_of_frame view;
    view.eye = from.eye;
    view.seen = look_from(world, from.eye);
    const auto camera =
        flight::matrix_from_angles(*assets_.math, from.look->heading, neg(from.look->pitch), neg(from.look->roll));
    // (The last column and row of the view the shapes go over.)
    const int max_x = from.window.right - from.window.left, max_y = from.window.bottom - from.window.top;
    view.beams = beam_shapes(world, camera, from.eye, max_x, max_y);
    if (world.ray == combat::world::ray_struck)
        view.glare = true;
    else if (world.ray && rays)
        view.ray = ray_shape(world, camera, from.eye, *world.ray, max_x, max_y,
                             [this](int n) { return int{rng_.below(static_cast<std::int16_t>(n))}; });
    return view;
}

void combat_screen::settle_view() {
    if (const auto from = eye_now(); from && (view_stale_ || view_.eye != from->eye)) {
        view_ = look_out(world_, *from, true);
        view_stale_ = false;
    }
    if (shows_missile_scene() || !assets_.cockpit || target_ < 0)
        return;
    if (detail() == 3 || !still_target_) {
        still_target_ = show_target(world_, target_, target_spin_);
        if (detail() < 3) {
            // (Drawn this once: without the flash of a hit, and its turn goes on by one frame's.)
            still_target_->lit = false;
            target_spin_ = static_cast<std::uint16_t>(target_spin_ + 0x80 * ticks_per_frame);
        }
    }
}

void combat_screen::draw_objects(int eye, const flight::attitude& look, const space3d::view_window& window) {
    draw_objects_into(compositor_.picture().data(), compositor_.width(), eye, look, window);
}

void combat_screen::draw_objects_into(std::uint8_t* pixels, int stride, int eye,
                                      const flight::attitude& look,
                                      const space3d::view_window& window) {
    const auto& t = *assets_.player.trig;
    scene_view_.camera = view_of(t, look);
    const bool plain = detail() < 2;

    // (A screen drawn before its frame has been settled is shown from a copy of the world, without a ray.)
    view_of_frame unsettled;
    const bool settled = !view_stale_ && view_.eye == eye;
    if (!settled) {
        combat::world copy = world_;
        unsettled = look_out(copy, {eye, &look, window}, false);
    }
    const view_of_frame& view = settled ? view_ : unsettled;
    // (Coming out of the drive, everything is still that much further along the way in.)
    const int back = coming_in_ > 0 ? coming_in_distance(coming_in_) : 0;
    painter_->begin(scene_view_, {pixels, stride});
    for (auto item : view.seen) {
        item.y = w16(item.y + back);
        const auto& o = world_.objects[static_cast<std::size_t>(item.index)];
        if (item.how == seen_object::as::explosion)
            shrink_explosion(item);
        const auto orientation =
            space3d::object_orientation(t, item.heading, item.pitch, item.roll);
        if (item.how == seen_object::as::shield) {
            if (!assets_.shield_box || !assets_.boxes)
                continue;
            for (const auto& box : assets_.boxes->boxes_for(
                     o.model, assets_.species ? assets_.species->number() : 0)) {
                const auto shape = box_shape(assets_.shield_box->objects[0], box);
                auto model = present::object_of(*assets_.shield_box, 0);
                model.original = &shape;
                model.x = item.x, model.y = item.z, model.z = w16(-item.y);
                model.orientation = orientation;
                model.lit = item.lit, model.plain = plain;
                painter_->draw(model);
            }
            continue;
        }
        const formats::model_catalog& catalog =
            (item.model >> 8) == 1 ? *assets_.enemy : *assets_.player.models;
        const std::size_t object = item.model & 0x7F;
        if (object >= catalog.objects.size() || catalog.objects[object].detail.empty())
            continue;
        std::array<std::int16_t, 32> animation{};
        if (item.parts_shown)
            for (int bit = 0; bit < 8; ++bit)
                animation[static_cast<std::size_t>(1 + bit)] = (item.light >> bit) & 1;
        auto model = present::object_of(catalog, object);
        model.x = item.x, model.y = item.z, model.z = w16(-item.y);
        model.orientation = orientation;
        model.animation = animation;
        model.lit = item.lit, model.plain = plain;
        painter_->draw(model);
    }
    painter_->end();
    // The beams go over everything in view, and a ray on what is flown over them.
    auto* corner = pixels + window.top * stride + window.left;
    const int max_x = window.right - window.left, max_y = window.bottom - window.top;
    for (const auto& beam : view.beams)
        fill_shape(corner, stride, max_x, max_y, beam);
    if (view.ray)
        fill_shape(corner, stride, max_x, max_y, *view.ray);
    if (view.glare)
        for (int y = 0; y <= max_y; ++y)
            std::fill_n(corner + y * stride, max_x + 1, assets_.layout.glare_colour);
}

void combat_screen::fly_missile(int index) {
    // The controls and the view go to the missile, which keeps the heading it was launched with
    // and goes on at its own speed.
    auto& m = world_.objects[static_cast<std::size_t>(index)];
    leave_turret();
    if (index == 1 && controls_->keeps_aim()) {
        controls_->take_turn(situation()); // (what was asked of the ship stays unmade)
        if (turret_aim_)
            m.heading = turret_aim_->heading, m.pitch = turret_aim_->pitch, m.roll = turret_aim_->roll;
    }
    world_.viewpoint = index;
    world_.bounce.frames = 0;
    system_name_clock_ = 0; // (a change of view takes the name down)
    missile_attitude_.heading = m.heading, missile_attitude_.pitch = m.pitch,
    missile_attitude_.roll = m.roll;
    missile_attitude_.orientation =
        flight::matrix_from_angles(*assets_.math, m.heading, m.pitch, m.roll);
    missile_throttle_.target = m.speed;
    fire_ready_ = false; // the fire key has to be let go and pressed again
    missile_stars_.scatter(rng_, assets_.star_tables, assets_.layout.space.width, view_height());
    turned_yaw_ = turned_pitch_ = turned_roll_ = 0;
    view_sound();
}

void combat_screen::leave_missile(bool heard) {
    // Back to the ship, whose throttle is where its speed is.
    leave_turret();
    world_.viewpoint = 0;
    world_.bounce.frames = 0;
    system_name_clock_ = 0;
    fire_ready_ = false;
    throttle_.target = world_.objects[0].speed;
    turned_yaw_ = turned_pitch_ = turned_roll_ = 0;
    if (heard)
        view_sound();
}

void combat_screen::leave_turret() {
    if (world_.viewpoint != 1)
        return;
    turret_aim_ = missile_attitude_;
    if (controls_->keeps_aim())
        controls_->take_turn(situation()); // (what was asked of the turret does not go to the next view)
}

void combat_screen::next_view() {
    // The blaster turret, then the craft in flight in turn, oldest first, then the ship again.
    const auto& list = world_.unguided;
    if (world_.viewpoint == 0) {
        fly_missile(1);
        return;
    }
    std::size_t next = 0;
    if (world_.viewpoint != 1) {
        const auto at = std::find(list.begin(), list.end(), world_.viewpoint);
        next = at == list.end() ? list.size() : static_cast<std::size_t>(at - list.begin()) + 1;
    }
    if (next >= list.size())
        leave_missile();
    else
        fly_missile(list[next]);
}

int combat_screen::view_height() const {
    // The turret sees over the whole screen; a craft over the top part with its instruments below.
    return world_.viewpoint == 1 ? assets_.layout.space.height : assets_.layout.missile.view_h;
}

space3d::view_window combat_screen::scene_window() const {
    const auto& l = assets_.layout;
    if (!assets_.cockpit)
        return {
            0, 0, l.plain.view_w - 1, l.plain.view_h - 1, l.plain.view_w / 2, l.plain.view_h / 2};
    const auto& w = l.window;
    return {w.x,
            w.y,
            w.x + w.w - 1,
            w.y + w.h - 1,
            (w.x + w.x + w.w - 1) / 2,
            (w.y + w.y + w.h - 1) / 2};
}

space3d::view_window combat_screen::display_window(const cockpit_layout& layout) {
    const auto& d = layout.display;
    return {d.x, d.y, d.x + d.w - 1, d.y + d.h - 1, d.x + (d.w - 1) / 2, d.y + d.h / 2};
}

screen_action combat_screen::open_page(screen_context& ctx, std::unique_ptr<screen> page) {
    palette_.restore(ctx.renderer);
    ctx.play(cues::stop);
    return open_over(std::move(page));
}

screen_action combat_screen::open_over(std::unique_ptr<ui::screen> page) {
    // A key still down as the page closes (Enter, which is also fire) must not be a shot.
    fire_ready_ = false;
    covered_ = true;
    return screen_action::push(std::move(page));
}

void combat_screen::fire_turret() {
    // The turret's barrels: how many are fitted says how a volley goes (one barrel after another,
    // two at a time, or all four), and a barrel that has run out of shots does not fire. Each is
    // a bolt of the cannon from the turret, meeting the line of fire where the sights see.
    const int mode = ship_.at(0x4E);
    std::array<int, 4> barrel{-1, -1, -1, -1};
    for (int k = 0, n = 0; k < 4; ++k)
        if (ship_.at(static_cast<std::uint16_t>(79 + k)) != 0)
            barrel[static_cast<std::size_t>(n++)] = k;
    const auto shoot = [&](int slot) {
        const int k = barrel[static_cast<std::size_t>(slot)];
        if (k < 0 || turret_heat_[static_cast<std::size_t>(k)] <= 0)
            return;
        // A radiator keeps the barrel cool.
        if (ship_.at(static_cast<std::uint16_t>(74 + k)) == 0)
            --turret_heat_[static_cast<std::size_t>(k)];
        // (A barrel of the second grade and up fires a heavier bolt, where the rule is on.)
        const bool heavy = assets_.options.heavy_cannon_from_fitting && ship_.at(static_cast<std::uint16_t>(66 + k)) >= 2;
        world_.fire_cannon(1, slot, std::min<int>(world_.in_sight(1).reach, 800), heavy);
    };
    if (mode == 1) {
        shoot(gun_++ & 3);
    } else if (mode == 2) {
        shoot(gun_ & 2);
        shoot((gun_ & 2) + 1);
        gun_ += 2;
    } else if (mode == 3) {
        for (int slot = 0; slot < 4; ++slot)
            shoot(slot);
    }
}

void combat_screen::draw_missile_gauges() {
    std::vector<cockpit_compositor::dark_place> dark;
    for (const auto& bar : dark_bars(assets_.gauge_bars, ship_))
        dark.push_back({bar.x, bar.y, bar.w, bar.h});
    // The three instruments at the right: the missile's hull, speed and range.
    const auto& m =
        world_
            .objects[static_cast<std::size_t>(flash_clock_ > 0 ? flash_object_ : world_.viewpoint)];
    const int hull = m.hull != 0 ? m.hull : 1;
    const int left = m.hull - (m.damage_taken >> 1);
    cockpit_compositor::craft_readings craft;
    craft.hull_rise = std::clamp(left * 32 / hull, 0, 0x7FFF);
    craft.speed_rise = m.speed * 32 / 200;
    // The blasters' charge, for a craft that has blasters.
    craft.charge_rise = m.weapons != 0 ? blaster_charge_ >> 6 : 0;
    compositor_.missile_gauges(*assets_.missile_panel, dark, craft);
}

void combat_screen::draw_missile_scene(screen_context& ctx) {
    // The view from the missile: the whole width and the top rows, the panel's own instruments
    // below, the ship among the things seen.
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    r.clear(0, 0);
    // (The turret's view is the whole screen, with no panel.)
    const bool turret = world_.viewpoint == 1;
    const int view_h = turret ? l.space.height : l.missile.view_h;
    const int across = l.space.width;
    compositor_.start_missile_panel(missile_panel_, turret);
    const bool flying = world_.viewpoint != 0;
    // (While the escape pod makes its way home only the stars are in its view: no ships, no sight.)
    const bool leaving = pod_phase_ >= 0;
    if (leaving) {
        compositor_.streaking_stars(missile_stars_, 0, 0, across, view_h);
    } else if (flying) {
        compositor_.points(missile_stars_, view_h);
        const space3d::view_window whole{
            0, 0, across - 1, view_h - 1, (across - 1) / 2, (view_h - 1) / 2};
        const auto cockpit_window = std::exchange(scene_view_.window, whole);
        draw_objects(world_.viewpoint, missile_attitude_, whole);
        scene_view_.window = cockpit_window;
    }
    if (!turret)
        draw_missile_gauges();
    compositor_.show(r);
    if (!turret && !leaving && system_name_clock_ > 0 && ship_.last_hit >= 0 &&
        ship_.last_hit < static_cast<int>(assets_.system_names.size()))
        draw_system_name(r, {},
                         assets_.message_font.glyphs.empty() ? ctx.font : assets_.message_font,
                         assets_.system_names[static_cast<std::size_t>(ship_.last_hit)], l.missile);
    if (flying) {
        if (!leaving)
            draw_cockpit_sight(r, (across + 1) / 2, (view_h + 1) / 2, world_.viewpoint, 800);
        // (The target's brackets are drawn from the ship's own view only.)
        draw_radar(r, world_.viewpoint, l.missile.radar_x, l.missile.radar_y);
    } else {
        // The missile has hit: the view is white-out.
        r.fill_rect({}, {l.missile.flash_colour, render::color_op::replace},
                    {0, 0, across, l.missile.view_h});
    }
}

int combat_screen::slider_speed() const {
    // (While the ship surges out of the bay the original leaves the slider where it was.)
    const bool surging = assets_.doors && !assets_.arrival_banner.empty() &&
                         arrival_updates_ < (58 + 53) * 700000 / 182065;
    return surging ? 0 : std::clamp<int>(world_.objects[0].speed, 0, slider_range);
}

instrument_readings combat_screen::instruments() const {
    instrument_readings now;
    now.ship = &ship_;
    now.missiles = missiles_;
    now.speed = slider_speed();
    now.gun_wait = fire_clock_;
    return now;
}

cockpit_compositor::panel_readings combat_screen::panel_readings() const {
    cockpit_compositor::panel_readings now;
    now.gun_wait = fire_clock_;
    now.missiles = missiles_;
    now.speed = slider_speed();
    now.fuel = assets_.fuel ? assets_.fuel() : cockpit_compositor::full_tank;
    return now;
}

void combat_screen::draw(screen_context& ctx) {
    take_stars();
    draw_scene(ctx);
    if (assets_.cockpit && blink_.scroll() != 0)
        shake_screen(ctx.renderer, blink_.scroll());
}

void combat_screen::shake_screen(render::renderer& r, int pixels) {
    // The whole screen is read from a few pixels further on, as a run of memory: the end of a row
    // is the start of the next, and the last row runs out into black.
    cockpit_compositor::shake(r, assets_.layout.space, pixels);
}

void combat_screen::apply_palettes(screen_context& ctx) {
    auto& r = ctx.renderer;
    fade_enemy_colours();
    palette_.apply(r, palette_colours_, ctx.colors);
    // The bay's doors bring their own colours with them until the refit line is down.
    if (assets_.doors && assets_.doors->pal) {
        if (arrival_updates_ * 182065LL / 700000 < 111)
            r.set_palette(0, assets_.doors->pal->colors);
        else if (!doors_colours_gone_) {
            doors_colours_gone_ = true;
            r.set_palette(0, std::span<const content::rgb>(palette_colours_.colors.data(), 256));
        }
    }
    if (assets_.cockpit) {
        std::array<content::rgb, flight::palette_cycle::length> glow;
        for (std::size_t i = 0; i < glow.size(); ++i)
            glow[i] = {glow_.entries()[i][0], glow_.entries()[i][1], glow_.entries()[i][2]};
        r.set_palette(assets_.layout.glow_first, glow);
        for (const int entry :
             {flight::palette_blink::flash_entry, flight::palette_blink::pulse_entry,
              flight::palette_blink::amber_entry, flight::palette_blink::blue_entry}) {
            if (!blink_.has(entry))
                continue;
            const auto c = blink_.at(entry);
            const content::rgb colour = content::palette::from_vga6(c[0], c[1], c[2]);
            r.set_palette(entry, std::span<const content::rgb>(&colour, 1));
        }
    }
}

// The doors of the bay, closed over the view as the cockpit appears.
void combat_screen::take_stars() {
    if (!assets_.stars)
        return;
    stars_ = *assets_.stars;
    assets_.stars.reset();
}

void combat_screen::draw_doors() {
    if (assets_.doors && arrival_updates_ != 0)
        compositor_.doors(*assets_.doors,
                          static_cast<int>((arrival_updates_ - 1) * 182065LL / 700000));
}

void combat_screen::draw_scene(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    // A page that was over this cockpit may have left colours of its own (the star chart colours
    // its star in entries the enemy's ships use): the cockpit puts all of its colours back.
    if (std::exchange(covered_, false))
        palette_.restore(r);
    apply_palettes(ctx);
    if (assets_.cockpit && assets_.missile_panel && (world_.viewpoint != 0 || flash_clock_ > 0)) {
        draw_missile_scene(ctx);
        return;
    }
    r.clear(0, 0);
    const auto& w = l.window;
    if (assets_.cockpit) {
        compositor_.compose_panel(panel_, *assets_.cockpit, panel_readings(),
                                  assets_.light_colours);
        // The stars, before the ships.
        compositor_.streaking_stars(stars_, w.x, w.y, w.w, w.h);
    } else
        compositor_.clear();
    // (In the meeting on a journey only the stars are in the view: the ships are known by the
    // target's display.)
    if (passing_ == 0)
        draw_objects(0, attitude_, scene_window());
    if (assets_.cockpit)
        draw_target_model();
    draw_doors();
    compositor_.show(r);
    // The sight.
    // (While the bay's doors open and the refit line is up the sight and the radar are not yet
    // drawn, nor are they while the spindrive runs.)
    const bool leaving_bay =
        !assets_.arrival_banner.empty() && arrival_updates_ * 182065LL / 700000 < 111;
    if (assets_.cockpit && (leaving_bay || driving())) {
        // (nothing over the view or in the displays)
    } else if (assets_.cockpit && passing_ > 0) {
        draw_target_hull(r); // (no sight, bracket or radar)
    } else if (assets_.cockpit) {
        draw_cockpit_sight(r, w.x + (w.w + 1) / 2, w.y + (w.h + 1) / 2, 0, 0x960);
        render::view window;
        window.origin_x = w.x, window.origin_y = w.y;
        window.max_x = w.w - 1, window.max_y = w.h - 1;
        draw_target_bracket(r, window, w.w / 2, w.h / 2);
        draw_radar(r, 0, l.radar.x, l.radar.y);
        draw_target_hull(r);
    } else if (!assets_.cockpit) {
        const int cx = l.plain.view_w / 2, cy = l.plain.view_h / 2;
        r.line({}, {palette_.highlight, render::color_op::replace}, cx - 10, cy, cx - 4, cy);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx + 4, cy, cx + 10, cy);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx, cy - 8, cx, cy - 3);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx, cy + 3, cx, cy + 8);
    }

    if (assets_.cockpit) {
        // The cockpit shows its state in its instruments; a line goes in the bar under the view.
        std::string line = banner_clock_ > 0 ? banner_ : std::string();
        if (!line.empty()) {
            // (Set in the small font, centred in the bar's width, as the original puts it up.)
            const auto& font =
                assets_.message_font.glyphs.empty() ? ctx.font : assets_.message_font;
            render::text_style st;
            st.fg = l.message.colour;
            const int width = ctx.renderer.text_width(font, line);
            ctx.renderer.draw_text({}, font, st, l.message.text_x + (l.message.clear.w - width) / 2,
                                   l.message.text_y, line);
        }
        return;
    }
    const auto& me = world_.objects[0];
    const auto& p = l.plain;
    if (banner_clock_ > 0 && !banner_.empty())
        draw_text(ctx, p.text_x, p.banner_y, banner_, palette_.highlight);
    ui::draw_frame(r, {}, {0, p.view_h, p.view_w, l.space.height - p.view_h}, palette_.frame);
    int enemies = 0;
    for (int i = 2; i < world_.count; ++i) {
        const auto& o = world_.objects[static_cast<std::size_t>(i)];
        if (o.state() != 0 && is_enemy_ship(o) && !(o.owner & 0x80))
            ++enemies;
    }
    draw_text(ctx, p.text_x, p.view_h + p.lines[0],
              "SPEED " + std::to_string(me.speed) + "  SHIELD " +
                  std::to_string(world_.shield_front) + "/" + std::to_string(world_.shield_back) +
                  "  SYSTEMS " + std::to_string(ship_.fitted_count()) + "  " + assets_.enemy_name +
                  " " + std::to_string(enemies) + "  SCORE " + std::to_string(world_.score),
              palette_.highlight);
    draw_text(ctx, p.text_x, p.view_h + p.lines[1],
              "MISSILES " + std::to_string(missiles_) + "  " + target_text(), palette_.text);
    if (won_)
        draw_text(ctx, p.text_x, p.view_h + p.lines[2],
                  world_.phase == 3   ? "THE ENEMY HAS RETREATED  S SPINDRIVE  N NAVIGATE"
                  : world_.phase == 4 ? "THE ALIENS HAVE DEPARTED  S SPINDRIVE  N NAVIGATE"
                                      : "ALL ENEMY SHIPS DESTROYED  S SPINDRIVE  N NAVIGATE",
                  palette_.text);
    else
        draw_text(ctx, p.text_x, p.view_h + p.lines[2],
                  "SPACE GUN  K G D MISSILES  T TARGET  J JETTISON  N NAVIGATE", palette_.dim);
}

// ---- Temporary: the drawing as it was, to compare the new with frame by frame. ----

void combat_screen::old_draw_missile_gauges() {
    const auto& pic = *assets_.missile_panel;
    // A piece of the picture put into `picture_` at (x, y), colour 0 clear, nothing below `max_y`.
    auto put = [&](int cut_x, int cut_y, int w, int h, int x, int y, int max_y) {
        for (int j = 0; j < h; ++j) {
            if (y + j < 0 || y + j > max_y)
                continue;
            for (int i = 0; i < w; ++i) {
                const auto c = pic.pixels[static_cast<std::size_t>(cut_y + j) *
                                              static_cast<std::size_t>(pic.width) +
                                          static_cast<std::size_t>(cut_x + i)];
                if (c != 0)
                    picture_[static_cast<std::size_t>(y + j) * screen_w +
                             static_cast<std::size_t>(x + i)] = c;
            }
        }
    };
    auto fill = [&](int x, int y, int w, int h, std::uint8_t colour) {
        for (int j = 0; j < h; ++j)
            std::fill_n(picture_.begin() + (y + j) * screen_w + x, w, colour);
    };
    auto replace = [&](int x, int y, int w, int h, std::uint8_t from, std::uint8_t to) {
        for (int j = 0; j < h && y + j < screen_h; ++j)
            for (int i = 0; i < w; ++i) {
                auto& pixel = picture_[static_cast<std::size_t>(y + j) * screen_w +
                                       static_cast<std::size_t>(x + i)];
                if (pixel == from)
                    pixel = to;
            }
    };
    for (const auto& bar : dark_bars(assets_.gauge_bars, ship_)) {
        replace(bar.x, bar.y, bar.w, bar.h, 10, 0x0C);
        replace(bar.x, bar.y, bar.w, bar.h, 0x49, 0x1A);
    }
    // The three instruments at the right: the missile's hull, speed and range.
    const auto& m = world_.objects[static_cast<std::size_t>(
        flash_clock_ > 0 ? flash_object_ : world_.viewpoint)];
    fill(missile_gauge_x, missile_gauge_y, missile_gauge_w, missile_gauge_h, 0);
    fill(0x125, missile_gauge_y, 3, missile_gauge_h, 8);
    const int hull = m.hull != 0 ? m.hull : 1;
    const int left = m.hull - (m.damage_taken >> 1);
    const int hull_rise = std::clamp(left * 32 / hull, 0, 0x7FFF);
    put(0x96, 0xA1, missile_piece_w, missile_piece_h, 0x118, missile_gauge_base - hull_rise,
        missile_gauge_max_y);
    const int speed_rise = m.speed * 32 / 200;
    put(0x85, 0xA1, missile_piece_w, missile_piece_h, 0x109, missile_gauge_base - speed_rise,
        missile_gauge_max_y);
    // The blasters' charge, for a craft that has blasters.
    const int charge_rise = m.weapons != 0 ? blaster_charge_ >> 6 : 0;
    put(0x74, 0xA1, missile_piece_w, missile_piece_h, missile_gauge_x,
        missile_gauge_base - charge_rise, missile_gauge_max_y);
}

void combat_screen::old_draw_missile_scene(screen_context& ctx) {
    // The view from the missile: the whole width and the top rows, the panel's own instruments
    // below, the ship among the things seen.
    auto& r = ctx.renderer;
    r.clear(0, 0);
    // (The turret's view is the whole screen, with no panel.)
    const bool turret = world_.viewpoint == 1;
    const int view_h = turret ? screen_h : missile_view_h;
    if (turret)
        std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
    else
        std::copy(missile_panel_.begin(), missile_panel_.end(), picture_.begin());
    for (int y = 0; y < view_h; ++y)
        std::fill_n(picture_.begin() + y * screen_w, screen_w, std::uint8_t{0});
    // The radar's field is clear for the marks.
    for (int y = radar_y; y < radar_y + flight::radar::height; ++y)
        std::fill_n(picture_.begin() + y * screen_w + missile_radar_x, flight::radar::width,
                    std::uint8_t{0});
    const bool flying = world_.viewpoint != 0;
    // (While the escape pod makes its way home only the stars are in its view: no ships, no sight.)
    const bool leaving = pod_phase_ >= 0;
    if (leaving) {
        old_draw_streaking_stars(missile_stars_, 0, 0, screen_w, view_h);
    } else if (flying) {
        for (int i = 0; i < flight::starfield::count; ++i) {
            const auto s = missile_stars_.at(i);
            const int x = (screen_w - 1) / 2 + s.x, y = (view_h - 1) / 2 + s.y;
            if (x >= 0 && x < screen_w && y >= 0 && y < view_h)
                picture_[static_cast<std::size_t>(y) * screen_w + static_cast<std::size_t>(x)] =
                    static_cast<std::uint8_t>(s.colour);
        }
        const space3d::view_window whole{0, 0, screen_w - 1, view_h - 1, (screen_w - 1) / 2, (view_h - 1) / 2};
        const auto cockpit_window = std::exchange(scene_view_.window, whole);
        draw_objects_into(picture_.data(), screen_w, world_.viewpoint, missile_attitude_, whole);
        scene_view_.window = cockpit_window;
    }
    if (!turret)
        old_draw_missile_gauges();
    content::image shot;
    shot.width = screen_w;
    shot.height = screen_h;
    shot.pixels = picture_;
    r.draw_sprite({}, 0, 0, shot);
    if (!turret && !leaving && system_name_clock_ > 0 && ship_.last_hit >= 0 &&
        ship_.last_hit < static_cast<int>(assets_.system_names.size()))
        draw_system_name(r, {}, assets_.message_font.glyphs.empty() ? ctx.font : assets_.message_font,
                         assets_.system_names[static_cast<std::size_t>(ship_.last_hit)]);
    if (flying) {
        if (!leaving)
            draw_cockpit_sight(r, (screen_w + 1) / 2, (view_h + 1) / 2, world_.viewpoint, 800);
        // (The target's brackets are drawn from the ship's own view only.)
        draw_radar(r, world_.viewpoint, missile_radar_x, radar_y);
    } else {
        // The missile has hit: the view is white-out.
        r.fill_rect({}, {flash_colour, render::color_op::replace}, {0, 0, screen_w, missile_view_h});
    }
}

void combat_screen::old_draw_ship_gauges() {
    const auto& cockpit = *assets_.cockpit;
    // A piece of the cockpit picture put into `picture_` at (x, y), colour 0 clear, nothing below
    // `max_y`.
    auto put = [&](int cut_x, int cut_y, int w, int h, int x, int y, int max_y) {
        for (int j = 0; j < h; ++j) {
            if (y + j < 0 || y + j > max_y)
                continue;
            for (int i = 0; i < w; ++i) {
                const auto c = cockpit.pixels[static_cast<std::size_t>(cut_y + j) *
                                                  static_cast<std::size_t>(cockpit.width) +
                                              static_cast<std::size_t>(cut_x + i)];
                if (c != 0)
                    picture_[static_cast<std::size_t>(y + j) * screen_w +
                             static_cast<std::size_t>(x + i)] = c;
            }
        }
    };
    auto clear = [&](int x, int y, int w, int h) {
        for (int j = 0; j < h; ++j)
            std::fill_n(picture_.begin() + (y + j) * screen_w + x, w, std::uint8_t{0});
    };
    // The speed: the slider is at the bottom when stopped and at the top at the best engines' speed, where it
    // stays for anything faster (the rush in from the spindrive).
    const int down = (slider_range - slider_speed()) * 0x25 / slider_range;
    clear(slider_x, slider_top, slider_w, slider_h);
    put(slider_cut_x, slider_cut_y, slider_w, slider_h, slider_x, down + slider_top, slider_max_y);
    // The fuel: the gauge sinks as the tank empties; a line runs down the side of it.
    const int fuel = std::clamp(assets_.fuel ? assets_.fuel() : full_tank, 0, full_tank);
    clear(fuel_x, slider_top, fuel_w, fuel_h);
    for (int y = slider_top; y <= fuel_max_y; ++y)
        picture_[static_cast<std::size_t>(y) * screen_w + fuel_line_x] = fuel_line_colour;
    put(fuel_cut_x, slider_cut_y, fuel_cut_w, fuel_h, fuel_x,
        (full_tank - fuel) * 0x26 / full_tank + slider_top, fuel_max_y);
}

void combat_screen::old_shake_screen(render::renderer& r, int pixels) {
    // The whole screen is read from a few pixels further on, as a run of memory: the end of a row
    // is the start of the next, and the last row runs out into black.
    const auto scratch = r.create_page();
    r.copy_rect({}, 0, 0, screen_w, screen_h, {scratch}, 0, 0);
    r.fill_rect({}, {0, render::color_op::replace}, {screen_w - pixels, screen_h - 1, pixels, 1});
    for (int y = 0; y < screen_h; ++y) {
        r.copy_rect({scratch}, pixels, y, screen_w - pixels, 1, {}, 0, y);
        if (y + 1 < screen_h)
            r.copy_rect({scratch}, 0, y + 1, pixels, 1, {}, screen_w - pixels, y);
    }
    r.destroy_page(scratch);
}

void combat_screen::old_draw_doors() {
    if (assets_.doors && arrival_updates_ != 0)
        draw_bay_doors(picture_, *assets_.doors, static_cast<int>((arrival_updates_ - 1) * 182065LL / 700000));
}

void combat_screen::old_draw_streaking_stars(const flight::starfield& stars, int left, int top,
                                             int width, int height) {
    // (The middle of the view is one column and row short of the window's.)
    const int mx = (width - 1) / 2, my = (height - 1) / 2;
    const auto put = [&](int x, int y, int colour) {
        if (x >= 0 && x < width && y >= 0 && y < height)
            picture_[static_cast<std::size_t>(top + y) * screen_w + static_cast<std::size_t>(left + x)] =
                static_cast<std::uint8_t>(colour);
    };
    for (int i = 0; i < flight::starfield::count; ++i) {
        const auto s = stars.at(i);
        const auto l = stars.streak_of(i);
        if (l.x0 == l.x1 && l.y0 == l.y1) {
            put(mx + s.x, my + s.y, s.colour);
            continue;
        }
        // A star pushed out leaves a line (from where the push began to where it ended).
        int x0 = mx + l.x0, y0 = my + l.y0;
        const int x1 = mx + l.x1, y1 = my + l.y1;
        const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (int guard = 0; guard < 400; ++guard) {
            put(x0, y0, s.colour);
            if (x0 == x1 && y0 == y1)
                break;
            const int e2 = 2 * err;
            if (e2 >= dy) err += dy, x0 += sx;
            if (e2 <= dx) err += dx, y0 += sy;
        }
    }
}

void combat_screen::old_draw_scene(screen_context& ctx) {
    auto& r = ctx.renderer;
    // A page that was over this cockpit may have left colours of its own (the star chart colours its star in
    // entries the enemy's ships use): the cockpit puts all of its colours back.
    if (std::exchange(covered_, false))
        palette_.restore(r);
    apply_palettes(ctx);
    if (assets_.cockpit && assets_.missile_panel && (world_.viewpoint != 0 || flash_clock_ > 0)) {
        old_draw_missile_scene(ctx);
        return;
    }
    r.clear(0, 0);
    if (assets_.cockpit) {
        std::copy(panel_.begin(), panel_.end(), picture_.begin());
        // The picture has the gauge parts in the place of the view: the view is cleared.
        for (int y = window_y; y < window_y + window_h; ++y)
            std::fill_n(picture_.begin() + y * screen_w + window_x, window_w, std::uint8_t{0});
        // The gun's meter: the block goes bright, then dark from the top by what is still to wait.
        {
            const int waiting = fire_clock_;
            const int dark = std::min((waiting + 0x1F) >> 5, meter_h);
            for (int y = 0; y < meter_h; ++y)
                for (int x = 0; x < meter_w; ++x) {
                    auto& pixel = picture_[static_cast<std::size_t>(meter_y + y) * screen_w +
                                           static_cast<std::size_t>(meter_x + x)];
                    if (pixel == assets_.light_colours[0])
                        pixel = assets_.light_colours[2];
                    if (y < dark && pixel == assets_.light_colours[2])
                        pixel = assets_.light_colours[0];
                }
        }
        // The crosses: all dark, then lit by the missiles left in the store.
        {
            auto swap_colour = [&](int x, int y, int w, int h, std::uint8_t from, std::uint8_t to) {
                for (int j = 0; j < h; ++j)
                    for (int i = 0; i < w; ++i) {
                        auto& pixel = picture_[static_cast<std::size_t>(y + j) * screen_w +
                                               static_cast<std::size_t>(x + i)];
                        if (pixel == from)
                            pixel = to;
                    }
            };
            const auto lit = assets_.light_colours[2], dark = assets_.light_colours[0];
            swap_colour(crosses_x, crosses_y, crosses_w, crosses_h, lit, dark);
            int carried = missiles_;
            if (carried > 0) {
                int width = carried * 4;
                if (carried > 5) {
                    width -= crosses_w;
                    swap_colour(crosses_end - width, crosses_y, width, 4, dark, lit);
                    width = crosses_w;
                }
                swap_colour(crosses_end - width, crosses_y + 6, width, 4, dark, lit);
            }
        }
        old_draw_ship_gauges();
        // And the line the target's hull bar goes on.
        std::fill_n(picture_.begin() + hull_bar_y * screen_w + hull_bar_clear_from,
                    hull_bar_clear_to - hull_bar_clear_from + 1, std::uint8_t{0});
        // So is the message bar under it.
        for (int y = message_clear_y; y < message_clear_y + message_clear_h; ++y)
            std::fill_n(picture_.begin() + y * screen_w + message_clear_x, message_clear_w,
                        std::uint8_t{0});
    } else
        std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
    if (assets_.cockpit) {
        // The stars, before the ships.
        old_draw_streaking_stars(stars_, window_x, window_y, window_w, window_h);
    }
    // (In the meeting on a journey only the stars are in the view: the ships are known by the target's display.)
    if (passing_ == 0)
        draw_objects_into(picture_.data(), screen_w, 0, attitude_,
                          assets_.cockpit
                              ? space3d::view_window{window_x, window_y, window_x + window_w - 1,
                                                     window_y + window_h - 1}
                              : space3d::view_window{0, 0, view_w - 1, view_h - 1});
    if (assets_.cockpit)
        draw_target_model_into(picture_.data(), screen_w);
    old_draw_doors();
    content::image shot;
    shot.width = screen_w;
    shot.height = assets_.cockpit ? screen_h : view_h;
    shot.pixels = picture_;
    r.draw_sprite({}, 0, 0, shot);
    // The sight.
    // (While the bay's doors open and the refit line is up the sight and the radar are not yet drawn,
    // nor are they while the spindrive runs.)
    const bool leaving_bay = !assets_.arrival_banner.empty() && arrival_updates_ * 182065LL / 700000 < 111;
    if (assets_.cockpit && (leaving_bay || driving())) {
        // (nothing over the view or in the displays)
    } else if (assets_.cockpit && passing_ > 0) {
        draw_target_hull(r); // (no sight, bracket or radar)
    } else if (assets_.cockpit) {
        draw_cockpit_sight(r, window_x + (window_w + 1) / 2, window_y + (window_h + 1) / 2, 0, 0x960);
        render::view window;
        window.origin_x = window_x, window.origin_y = window_y;
        window.max_x = window_w - 1, window.max_y = window_h - 1;
        draw_target_bracket(r, window, window_w / 2, window_h / 2);
        draw_radar(r, 0, radar_x, radar_y);
        draw_target_hull(r);
    } else if (!assets_.cockpit) {
        const int cx = view_w / 2, cy = view_h / 2;
        r.line({}, {palette_.highlight, render::color_op::replace}, cx - 10, cy, cx - 4, cy);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx + 4, cy, cx + 10, cy);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx, cy - 8, cx, cy - 3);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx, cy + 3, cx, cy + 8);
    }

    if (assets_.cockpit) {
        // The cockpit shows its state in its instruments (not drawn yet); a line goes in the bar
        // under the view.
        std::string line = banner_clock_ > 0 ? banner_ : std::string();
        if (!line.empty()) {
            // (Set in the small font, centred in the bar's width, as the original puts it up.)
            const auto& font = assets_.message_font.glyphs.empty() ? ctx.font : assets_.message_font;
            render::text_style st;
            st.fg = 2; // (the cockpit's green, as the original's frames have it)
            const int width = ctx.renderer.text_width(font, line);
            ctx.renderer.draw_text({}, font, st, message_x + (message_clear_w - width) / 2, message_y,
                                   line);
        }
        return;
    }
    const auto& me = world_.objects[0];
    if (banner_clock_ > 0 && !banner_.empty())
        draw_text(ctx, 8, 4, banner_, palette_.highlight);
    ui::draw_frame(r, {}, {0, view_h, 320, 50}, palette_.frame);
    int enemies = 0;
    for (int i = 2; i < world_.count; ++i) {
        const auto& o = world_.objects[static_cast<std::size_t>(i)];
        if (o.state() != 0 && is_enemy_ship(o) && !(o.owner & 0x80))
            ++enemies;
    }
    draw_text(ctx, 8, view_h + 6,
              "SPEED " + std::to_string(me.speed) + "  SHIELD " +
                  std::to_string(world_.shield_front) + "/" + std::to_string(world_.shield_back) +
                  "  SYSTEMS " + std::to_string(ship_.fitted_count()) + "  " + assets_.enemy_name +
                  " " + std::to_string(enemies) + "  SCORE " + std::to_string(world_.score),
              palette_.highlight);
    draw_text(ctx, 8, view_h + 18,
              "MISSILES " + std::to_string(missiles_) + "  " + target_text(),
              palette_.text);
    if (won_)
        draw_text(ctx, 8, view_h + 30,
                  world_.phase == 3   ? "THE ENEMY HAS RETREATED  S SPINDRIVE  N NAVIGATE"
                  : world_.phase == 4 ? "THE ALIENS HAVE DEPARTED  S SPINDRIVE  N NAVIGATE"
                                      : "ALL ENEMY SHIPS DESTROYED  S SPINDRIVE  N NAVIGATE",
                  palette_.text);
    else
        draw_text(ctx, 8, view_h + 30, "SPACE GUN  K G D MISSILES  T TARGET  J JETTISON  N NAVIGATE",
                  palette_.dim);
}

void combat_screen::compare_draw_both(screen_context& old_ctx, screen_context& new_ctx) {
    const bool covered = covered_, doors_gone = doors_colours_gone_;
    const auto palette = palette_;
    take_stars();
    old_draw_scene(old_ctx);
    if (assets_.cockpit && blink_.scroll() != 0)
        old_shake_screen(old_ctx.renderer, blink_.scroll());
    covered_ = covered, doors_colours_gone_ = doors_gone;
    palette_ = palette;
    draw(new_ctx);
}

combat_screen::compare_state combat_screen::compare_now() const {
    compare_state now;
    now.cockpit = assets_.cockpit != nullptr;
    now.missile_scene = shows_missile_scene();
    now.turret = world_.viewpoint == 1;
    now.flash = flash_clock_ > 0;
    now.pod = pod_phase_ >= 0;
    now.passing = passing_ > 0;
    now.driving = driving();
    now.coming_in = coming_in_ > 0;
    now.doors = assets_.doors && arrival_updates_ != 0;
    now.leaving_bay = !assets_.arrival_banner.empty() && arrival_updates_ * 182065LL / 700000 < 111;
    now.shake = assets_.cockpit && blink_.scroll() != 0;
    now.banner = banner_clock_ > 0 && !banner_.empty();
    now.target = target_ >= 0;
    now.detail_low = detail() < 3;
    now.many_missiles = missiles_ > 5;
    now.no_missiles = missiles_ <= 0;
    now.gun_waits = fire_clock_ > 0;
    now.system_name = system_name_clock_ > 0;
    now.glare = view_.glare;
    now.ray = view_.ray.has_value();
    now.beams = !view_.beams.empty();
    return now;
}

} // namespace starspeed::games::screens
