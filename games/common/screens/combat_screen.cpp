#include "core/frame_stages.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/combat/wide/wide_math.h"
#include "games/common/controls/original_flight_controls.h"
#include "games/common/flight/projection.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/bay_doors.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/screens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>

namespace starspeed::games::screens {

namespace {
/// Which sockets of the ship work, bay by bay: what a blow told to the scripts is weighed against.
std::vector<std::vector<bool>> working_sockets(const combat::ship_model& ship) {
    std::vector<std::vector<bool>> out(static_cast<std::size_t>(ship.bay_count()));
    for (int bay = 0; bay < ship.bay_count(); ++bay)
        for (int socket = 0; socket < ship.socket_count(bay); ++socket)
            out[static_cast<std::size_t>(bay)].push_back(ship.is_working(bay, socket));
    return out;
}
/// The names of the bays with a socket that worked `before` and does not now (a bay with no name
/// is told by its number).
std::vector<std::string> broken_bays(const combat::ship_model& ship,
                                     const std::vector<std::vector<bool>>& before,
                                     std::span<const std::string> names) {
    std::vector<std::string> out;
    const auto* const declared = ship.declared();
    for (int bay = 0; bay < ship.bay_count() && bay < static_cast<int>(before.size()); ++bay) {
        const auto& was = before[static_cast<std::size_t>(bay)];
        bool broke = false;
        for (int socket = 0;
             socket < ship.socket_count(bay) && socket < static_cast<int>(was.size()) && !broke;
             ++socket)
            broke = was[static_cast<std::size_t>(socket)] && !ship.is_working(bay, socket);
        if (!broke)
            continue;
        const auto at = static_cast<std::size_t>(bay);
        std::string name;
        if (declared && declared->layout && at < declared->layout->bays.size())
            name = declared->layout->bays[at].name;
        else if (!declared && at < names.size())
            name = names[at];
        out.push_back(name.empty() ? std::to_string(bay) : std::move(name));
    }
    return out;
}

// A ram or a beam on the ship shakes the screen for this many ticks.
constexpr int shake_ticks = 0x1e;
// Running into something shakes it for fewer.
constexpr int bump_ticks = 0x14;
// A craft's blasters: the wait between bursts, the least charge they fire with, what a burst costs
// and the most they hold; and how long the flash over the view lasts when a missile flown hits.
constexpr int flash_ticks = 15;
/// The sound of a thing blown apart, by the number the fight makes it with.
constexpr int explosion_sound = 9;
// The original times each frame against its 60 Hz clock and never lets one be shorter than 4 ticks;
// that is the pace here (a frame is 4 ticks of the game's clock; its clock skips one simulation
// tick in seven, as the original's does on a 70 Hz display).
constexpr int ticks_per_frame = combat_ticks_per_frame;
constexpr int ticks_per_skip = 7;
// (The views from outside count the frames at the clock's average rate: 6 ticks of 7 run it, a
// frame every 4 of them.)
static_assert(render_clock::fight_frames * ticks_per_skip * ticks_per_frame ==
              render_clock::fight_ticks * (ticks_per_skip - 1));
/// How much of the thrusters' dial (thousandths) its needle falls in a frame once the use is less.
constexpr int thrust_needle_fall = 50;
const flight::frame_timing timing = flight::measure_frame(ticks_per_frame);
// (The gun's delay, and the waits for the blasters and for launching a weapon, are counted in ticks
// of the game's own 60 Hz clock, as the original counts them: 13 seconds for the bare gun.)
constexpr int trap_ticks = 0xB4; // how long the screen shakes when a tampered drive goes off
constexpr int banner_seconds = 4; // how long a line of the approach stays up (a stand-in)
constexpr int reminder_seconds = 20; // how often a reminder is said again
std::int16_t w16(int v) {
    return static_cast<std::int16_t>(v);
}
/// A flag of the screen set for as long as a picture is being drawn, and cleared after it.
struct drawing_flag {
    bool& flag;
    drawing_flag(bool& f, bool on) : flag(f) { flag = flag || on; }
    ~drawing_flag() { flag = false; }
    drawing_flag(const drawing_flag&) = delete;
    drawing_flag& operator=(const drawing_flag&) = delete;
};
/// An order of the pilot that flies or fights (what a look-only view does not hear, and a view that
/// came by itself ends at): a shot, a launch, a recall, the match of speeds, the jettison, the next
/// target, the escape pod, the attitude hold and the flight assist.
bool flying_order(const controls::flight_orders& o) {
    return o.fire || o.kamikaze || o.guided_missile || o.fighter || o.jettison || o.next_target ||
           o.match_speed || o.return_chassis || o.escape_pod || o.toggle_hold || o.toggle_assist ||
           o.go_to_origin;
}

void silence_flying(controls::flight_orders& o) {
    o.fire = o.kamikaze = o.guided_missile = o.fighter = false;
    o.jettison = o.next_target = o.match_speed = o.return_chassis = false;
    o.escape_pod = o.toggle_hold = o.toggle_assist = o.go_to_origin = false;
}

void draw_text(screen_context& ctx, int x, int y, std::string_view text,
               render::color_index color) {
    render::text_style st;
    st.fg = color;
    ctx.renderer.draw_text({}, ctx.font, st, x, y, text);
}
} // namespace

void combat_screen::fade_enemy_colours() {
    const auto fade = sim_->status();
    for (int k = 0; k < 2; ++k) {
        const int level = fade.fade_level[static_cast<std::size_t>(k)];
        const int first = 192 + k * fade.fade_stretch;
        if (level < 0 || first + fade.fade_stretch > 256)
            continue;
        for (int i = 0; i < fade.fade_stretch; ++i) {
            // (From the first stretch's own colours, in the display's six bits a channel.)
            const auto& from = assets_.enemy_palette.colors[static_cast<std::size_t>(192 + i)];
            auto scaled = [level](std::uint8_t v) { return static_cast<std::uint8_t>(((v >> 2) * level) >> 8); };
            palette_colours_.colors[static_cast<std::size_t>(first + i)] =
                content::palette::from_vga6(scaled(from.r), scaled(from.g), scaled(from.b));
        }
    }
}

namespace {
/// The fight the assets ask for: in the original games' world, or in the wide one where the game
/// says so (and then the species must fly it).
std::unique_ptr<combat::fight_sim> fight_of(const combat_screen::assets& a, core::rng* rng) {
    const combat::environment env{a.math.get(),
                                  a.player.trig.get(),
                                  a.boxes.get(),
                                  rng,
                                  a.empty ? 0 : a.species->number(),
                                  timing.rate,
                                  timing.ticks,
                                  a.weapons.get(),
                                  a.traits.revised_ai,
                                  a.options,
                                  a.shape,
                                  a.numbers};
    if (a.world_numbers.world == combat::fight_world::kind::wide) {
        if (!a.empty && a.species && !a.species->flies_wide())
            throw std::logic_error("the species has no rules for a wide fight");
        return std::make_unique<combat::wide_fight>(env, a.world_numbers);
    }
    return std::make_unique<combat::dos_fight>(env);
}
} // namespace

combat_screen::combat_screen(assets a, core::shared_rng chance)
    : assets_(std::move(a)), rng_(std::move(chance)), sim_(fight_of(assets_, &rng_)),
      painter_(present::make_painter(assets_.player.presentation, *assets_.player.trig)),
      target_painter_(present::make_painter(assets_.player.presentation, *assets_.player.trig)),
      compositor_(assets_.layout, assets_.cockpit != nullptr), wide_view_(*painter_, compositor_) {
    armed_ = static_cast<bool>(assets_.on_hostilities);
    blow_view_.set_effects(assets_.effects);
    blow_view_.set_art(assets_.sprites);
    burst_view_.set_effects(assets_.effects);
    burst_view_.set_art(assets_.sprites);
    if (assets_.cockpit && (assets_.cockpit->width != assets_.layout.space.width ||
                            assets_.cockpit->height != assets_.layout.space.height ||
                            assets_.cockpit->pixels.size() != compositor_.picture().size())) {
        // (A cockpit picture of another size than its layout's space cannot be drawn: the plain
        // view instead.)
        assets_.cockpit.reset();
        compositor_ = cockpit_compositor(assets_.layout, false);
    }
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
    // (A layout of square pixels that says so is drawn without the original's correction for
    // pixels taller than wide: a ball is round.)
    scene_view_.wide_pixels = target_view_.wide_pixels = assets_.layout.square_models;
    if (assets_.cockpit) {
        // The display looks down on the target from a slant.
        const auto& t = *assets_.player.trig;
        target_view_.camera = space3d::rotation_zyx(t, 0, 0x1000, 0);
        target_view_.window = display_window(assets_.layout);
    }
    scene_view_.window = scene_window();
    attitude_.orientation = flight::identity();
    radar_ = flight::radar(with_layout_ranges(assets_.layout, assets_.radar_tables));
    radar_.set_pace(assets_.world_numbers.pace_percent);
    stars_.set_size(assets_.layout.stars);
    missile_stars_.set_size(assets_.layout.stars);
    setup_sky();
    bind_wide_view();
    radar_.set_field(radar_drawing_w(assets_.layout), radar_drawing_h(assets_.layout));
    if (assets_.cockpit) {
        panel_ = assets_.cockpit->pixels;
        if (assets_.missile_panel && assets_.missile_panel->width == assets_.layout.space.width &&
            assets_.missile_panel->height == assets_.layout.space.height)
            missile_panel_ = assets_.missile_panel->pixels;
        else
            assets_.missile_panel.reset();
        // (A craft's own panel or frame of another size is not used.)
        assets_.craft_art.resize(assets_.layout.crafts.size());
        craft_panels_.assign(assets_.layout.crafts.size(), {});
        for (std::size_t i = 0; i < assets_.craft_art.size(); ++i) {
            auto& art = assets_.craft_art[i];
            const auto fits = [&](const std::shared_ptr<const content::image>& one) {
                return one && one->width == assets_.layout.space.width &&
                       one->height == assets_.layout.space.height;
            };
            if (!fits(art.panel))
                art.panel.reset();
            else
                craft_panels_[i] = art.panel->pixels;
            if (!fits(art.frame))
                art.frame.reset();
        }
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
        blink_.set_entries(assets_.layout.blink);
        // (A layout may name the colours of its lights.)
        if (assets_.layout.lights.colours)
            assets_.light_colours = *assets_.layout.lights.colours;
        // Every light starts as the colour of an empty slot (the cockpit's picture has them so).
        light_now_.assign(assets_.lights.size(), assets_.light_colours[0]);
    }
    if (!assets_.stars)
        stars_.scatter(rng_, assets_.star_tables, assets_.layout.window.w, assets_.layout.window.h);
    {
        // (The pilot's eye, where the layout has it: the view, the sights and the gun go from
        // there.)
        combat::fight_setup setup;
        setup.eye = {static_cast<std::int16_t>(assets_.layout.eye.x),
                     static_cast<std::int16_t>(assets_.layout.eye.y),
                     static_cast<std::int16_t>(assets_.layout.eye.z)};
        setup.damage_unit = static_cast<std::int16_t>(assets_.damage_unit);
        setup.answer = assets_.approach_rules_given;
        setup.system_number = assets_.system_number;
        setup.level = assets_.level;
        setup.treaty = assets_.treaty;
        setup.salvage = assets_.salvage;
        setup.approach = assets_.approach;
        setup.empty =
            assets_.empty; // (an empty cockpit has nothing hostile: the drive works in it)
        sim_->begin(setup, assets_.species.get());
        place_scenery_bodies();
    }
    if (sim_->status().fade_stretch == 64 && assets_.cloak_palette) {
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
        sim_->set_speed(0, 10);
        throttle_.target = 10;
        thrust_throttle_ = 10; // (the engines are running as the drive begins: no start-up note)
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
    sim_->clear_lights(); // (no frame is thought here, so the last one's beams and ray are put out)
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
    // (A ship flown by thrust, or its turret, is heard by its throttle, as its engines' note is.)
    const int speed = thrust_fight() && sim_->viewpoint() < 2 ? throttle_.target
                                                              : sim_->at(sim_->viewpoint()).speed;
    const auto heard = flight::cues_of_view(speed, sim_->viewpoint());
    cues_.push_back(heard.quiet);
    if (!heard.hum.empty())
        cues_.push_back(heard.hum);
}

void combat_screen::engine_sound(int before, int after) {
    if (const auto cue = flight::engine_cue(before, after, sim_->viewpoint()); !cue.empty())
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
    if (sim_->wide())
        return steer_wide();
    const auto now = situation();
    const auto asked = controls_->take_turn(now);
    if (dos_world().held)
        return; // (a beam holds what is flown as it is)
    auto& look = dos_world().viewpoint != 0 ? missile_attitude_ : attitude_;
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
    sim_->to_origin(sim_->viewpoint());
    if (sim_->viewpoint() == 1)
        turret_aim_.reset();
    auto& look = sim_->viewpoint() != 0 ? missile_attitude_ : attitude_;
    look = {};
    look.orientation = flight::matrix_from_angles(*assets_.math, 0, 0, 0);
    view_stale_ = true;
}

bool combat_screen::drive_trap_springs() {
    const auto said = assets_.on_drive_trap ? assets_.on_drive_trap(*ship_) : std::string();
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
    if (assets_.on_hostilities && (sim_->status().phase >= 2 || won_)) {
        hostile_ = true;
        std::exchange(assets_.on_hostilities, {})();
    }
}

void combat_screen::hold_end_told(bool hold) {
    if (assets_.hold_end_told)
        assets_.hold_end_told(hold);
}

bool combat_screen::holds_a_fight() const {
    if (fight_done_)
        return false;
    if (practice_)
        return true;
    // (An attack decided: a warning or a meeting that engages at a frame of its own.)
    if ((warning_ || open_meeting_ || warp_meeting_) && warning_plan_.engage_at >= 0)
        return true;
    // (Phase 1 is the countdown the fleet's warning starts: the attack is decided, and only the
    // ship's stopping calls it off, back to phase 0.)
    return armed_ && (hostile_ || sim_->status().phase >= 1);
}

void combat_screen::end_fight() {
    // (A ship that has broken up is handed back to nobody: nothing of it is kept or saved.)
    if (dying_ >= 0)
        return;
    // A game whose craft are items of the ship (the spares) takes back what is still flying as
    // the cockpit gives way to another screen, so that a craft let go is home in the hold and not
    // lost with the world it flew in. (The original games count their craft in the one store, and
    // leave it as it is.)
    if (std::any_of(assets_.launch_items.begin(), assets_.launch_items.end(),
                    [](int item) { return item >= 0; })) {
        std::array<int, combat::weapon_stats::types> back{};
        sim_->take_back_unguided(&back);
        for (int type = 0; type < combat::weapon_stats::types; ++type)
            take_aboard(type, back[static_cast<std::size_t>(type)]);
    }
    tell_of_hostilities();
    if (assets_.on_outcome && !settled_)
        assets_.on_outcome(ended_as());
    // (The fight is over as its end is told: its handlers may draw again, and what waits may open.)
    fight_done_ = true;
    if (assets_.on_end) {
        assets_.on_end(*ship_, missiles_, won_ && !settled_);
        if (assets_.take_given)
            assets_.take_given(*ship_);
    }
    settled_ = settled_ || won_;
}

bool combat_screen::save_refused() const {
    // (A meeting that is flown is held at peace, whatever phase the fleet's fight is in.)
    return !meeting_ && sim_->status().phase != 0;
}

bool combat_screen::underway() const {
    // (A warning in the drive is not: it may be saved at, as a meeting may.)
    return !drive_hits_.empty() || passing_ != 0 || coming_in_ != 0 ||
           (drive_left_ > 0 && !warning_);
}

/// A craft is flown or a probe is out (the sim's own count, which only some games keep, and the
/// probe this screen has sent and not yet seen arrive): a save then would keep it already spent.
bool combat_screen::craft_out() const {
    return sim_->viewpoint() != 0 || probe_flying_ || sim_->status().probe_out;
}

/// The save key while the ship is in the drive, going into it or coming out of it: no dialog opens,
/// and the refusal line is put up. @return whether it was the save key.
bool combat_screen::refuse_save_underway(screen_context& ctx) {
    if (!assets_.on_file_dialog || !assets_.save_at_rest_only || !underway())
        return false;
    if (!controls_->orders(ctx.input, situation()).save_game)
        return false;
    banner_ = !assets_.not_saved_here.empty() ? assets_.not_saved_here : assets_.no_save_in_battle;
    banner_clock_ = banner_seconds * 15;
    return true;
}

bool combat_screen::can_pause() const {
    return assets_.on_pause && drive_hits_.empty() && passing_ == 0 && coming_in_ == 0 &&
           drive_left_ <= 0 && flash_clock_ == 0 && pod_phase_ < 0 && dying_ < 0 && !over_;
}

const combat::declared_ship* combat_screen::hulled_ship() const {
    const auto* const ship = std::as_const(*ship_).declared();
    return ship && ship->layout && ship->layout->hull ? ship : nullptr;
}

bool combat_screen::hull_gone() const {
    const auto* const ship = hulled_ship();
    return ship && ship->hull <= 0;
}

bool combat_screen::pod_away() const {
    if (pod_phase_ >= 0)
        return true;
    if (pod_ < 0)
        return false;
    const auto pod = sim_->at(pod_);
    return pod.state() != 0 && pod.state() != 0x8000 && pod.category == 4 && pod.owner == 1;
}

void combat_screen::tell_of_the_hull() {
    const auto* const ship = hulled_ship();
    // (The line a fight ends with is not written over.)
    if (!ship || ship->hull <= 0 || ends_with_banner_)
        return;
    if (ship->hull <= ship->layout->hull->low && !hull_low_told_) {
        hull_low_told_ = hull_hit_told_ = true;
        auto words = assets_.hull_low;
        if (const auto at = words.find("%d"); at != std::string::npos)
            words.replace(at, 2, std::to_string(ship->hull));
        if (!words.empty()) {
            banner_ = std::move(words);
            banner_clock_ = 3 * 15;
        }
    } else if (!hull_hit_told_) {
        // (Said once, and not over another line.)
        hull_hit_told_ = true;
        if (!assets_.hull_hit.empty() && banner_clock_ <= 0) {
            banner_ = assets_.hull_hit;
            banner_clock_ = 3 * 15;
        }
    }
}

namespace {
/// The bursts of a ship breaking up, as the eye sees them: from which frame each is, and where its
/// middle is in thousandths of the ship's radius (right, ahead, up).
struct death_place {
    int from, right, ahead, up;
};
constexpr std::array<death_place, 4> death_places{
    {{1, 0, 3200, 0}, {7, -2300, 4200, 500}, {12, 2100, 3600, -400}, {17, 200, 2600, 200}}};
/// The same bursts for a ship seen from outside (a cinematic view): about the wreck itself, in the
/// ship's own axes.
constexpr std::array<death_place, 4> death_places_outside{
    {{1, 0, 0, 0}, {7, -600, 300, 500}, {12, 600, -300, -400}, {17, 100, 600, 200}}};
} // namespace

void combat_screen::begin_explosion() {
    dying_ = 0;
    // (A craft's link dies with the ship: the end is seen from the ship, or from its turret.)
    if (sim_->viewpoint() >= 2)
        leave_missile(false);
    cues_.clear();
    cues_.push_back(cues::stop);
    cues_.push_back(cues::hit);
    cues_.push_back(explosion_sound);
    banner_ = assets_.hull_breached;
    banner_clock_ = death_frames + 1;
    view_clock_ = 0;
    ends_with_banner_ = false;
    flash_clock_ = 0;
    system_name_clock_ = 0;
    // (Nothing is told of the fight any more: the game it belonged to is over.)
    assets_.on_hostilities = {};
    death_burst_ = burst_view_;
    death_burst_.clear();
    impact_shake_.left = impact_shake_.total = death_frames / 2;
    impact_shake_.amplitude = std::max(24, 2 * assets_.world_numbers.shake_most);
    impact_shake_.step = 0;
    impact_shake_.sign_x = impact_shake_.sign_y = 1;
    view_stale_ = true;
    // The loss is shown from outside where the game has a view for it.
    begin_shot({cinematic_event::destroyed, -1});
}

void combat_screen::death_frame() {
    ++dying_;
    ++frames_;
    view_stale_ = true;
    if (assets_.cockpit)
        glow_.step();
    refresh_lights();
    if (impact_shake_.left > 0)
        --impact_shake_.left, ++impact_shake_.step;
    const auto* const wide = sim_->wide();
    const int radius = wide ? std::max<int>(1, wide->world_ref().bodies[0].radius) : 1;
    std::vector<burst_effects::blast> blasts;
    // (Seen from outside the ship the bursts are about the wreck; from the cockpit, before the
    // eye.)
    const auto& places = cinematic_now_ >= 0 ? death_places_outside : death_places;
    for (std::size_t i = 0; i < places.size(); ++i) {
        const auto& p = places[i];
        if (dying_ < p.from)
            continue;
        const auto fine = [radius](int per_mille) {
            return static_cast<std::int32_t>(std::int64_t{radius} * per_mille / 1000 * 256);
        };
        blasts.push_back({static_cast<int>(i),
                          death_frames - dying_,
                          {fine(p.right), fine(p.ahead), fine(p.up)},
                          {},
                          radius});
        if (dying_ == p.from && i > 0)
            cues_.push_back(explosion_sound);
    }
    death_burst_.step(blasts);
}

screen_action combat_screen::death_step(screen_context& ctx) {
    // (No order is taken: the burst is seen out, on the game's clock, and the cockpit is left.)
    if (assets_.cockpit)
        blink_.step();
    // The shot of the loss is seen out: when the breaking up is over (the fight is not run in it,
    // and stays as it is) the cockpit is left when the shot is.
    const auto shot_of_loss = [this] { return cinematic_loss_ && cinematic_now_ >= 0; };
    if (dying_ >= death_frames && shot_of_loss()) {
        // (Nothing moves but the camera.)
    } else if (++clock_skip_ >= ticks_per_skip)
        clock_skip_ = 0;
    else if (++frame_clock_ >= ticks_per_frame) {
        frame_clock_ = 0;
        death_frame();
    }
    play_waiting(ctx);
    if (dying_ < death_frames || shot_of_loss())
        return screen_action::none();
    palette_.restore(ctx.renderer);
    if (!practice_ && assets_.on_destroyed) {
        // (The fight is over as the loss is told, as the pod's end has it.)
        fight_done_ = true;
        if (auto next = assets_.on_destroyed())
            return screen_action::restart(std::move(next));
    }
    return screen_action::pop();
}

void combat_screen::draw_death(render::renderer& r, const space3d::view_window& window) const {
    if (dying_ < 0 || !assets_.math)
        return;
    // (The bursts are placed before the eye, whichever way it looks.)
    death_burst_.draw(r, {}, flight::matrix_from_angles(*assets_.math, 0, 0, 0), window,
                      assets_.layout.square_models);
}

// The probe's time is up: a system in reach opens, one with a species answers unless fighting has begun, and
// otherwise what it found is said.
void combat_screen::probe_arrives() {
    probe_flying_ = false;
    settle_win(); // (a probe that lands as the fight ends finds the world as the win leaves it)
    if (assets_.before_probe_answer)
        assets_.before_probe_answer(*ship_);
    // (The game's own page for the system takes the cockpit's place, while nothing is hostile.)
    if (assets_.probe_page && sim_->status().phase == 0)
        probe_next_ = assets_.probe_page();
    if (!probe_next_ && assets_.probe_chart)
        probe_chart_ = assets_.probe_chart();
    if (!probe_next_ && !probe_chart_ && assets_.probe_system && sim_->status().phase == 0)
        probe_next_ = assets_.probe_system();
    if (!probe_chart_ && !probe_next_ && assets_.probe_reply)
        if (auto line = assets_.probe_reply(); !line.empty()) {
            banner_ = std::move(line);
            banner_clock_ = banner_seconds * 15;
        }
}

int combat_screen::in_power(long long speed, int percent) {
    // (To the nearest: a top speed is the power at the percent cut to a whole number, so the
    // power read back from it by cutting again would fall one short of full at a large percent.)
    return static_cast<int>((speed * 100 + percent / 2) / percent);
}

int combat_screen::speed_percent() const {
    const auto* const wide = sim_->wide();
    return wide ? wide->world_ref().numbers().player_speed_percent : 100;
}

bool combat_screen::thrust_fight() const {
    const auto* const wide = sim_->wide();
    return wide && wide->world_ref().numbers().thrust_accel > 0;
}

void combat_screen::apply_engines() {
    // (The radar's range goes with the fittings too.)
    radar_.set_reach(ship_->radar_reach());
    // (Parts above their count turn a ship of the wide world faster.)
    if (const int turn = ship_->turn_percent(); turn != turn_percent_) {
        turn_percent_ = turn;
        if (auto* const wide = sim_->wide())
            wide->world_ref().set_player_turn_percent(turn);
    }
    const int power = ship_->power_capacity();
    const int drive = ship_->drive_percent();
    if (power == engines_ && drive == drive_percent_)
        return;
    engines_ = power;
    drive_percent_ = drive;
    if (auto* const wide = sim_->wide())
        wide->world_ref().player_drive_percent = drive;
    // (A game can give its ship a top speed above or below what its power is.)
    const int engines_top = static_cast<int>(std::min<long long>(
        static_cast<long long>(power) * speed_percent() * drive / 10000, 32767));
    sim_->set_top_speed(0, engines_top);
    // A ship that flies by thrust keeps the velocity it has (it coasts, and the engines work it
    // toward the new top speed); only the throttle is brought down to what the engines can give.
    if (thrust_fight()) {
        throttle_.target =
            std::min<std::int16_t>(throttle_.target, static_cast<std::int16_t>(engines_top));
        return;
    }
    // A ship going faster than that is slowed at once, and the throttle with it while the ship is flown.
    if (static_cast<std::uint16_t>(sim_->at(0).speed) > static_cast<std::uint16_t>(engines_top)) {
        const auto top = sim_->at(0).top_speed;
        sim_->set_speed(0, top);
        if (sim_->viewpoint() == 0)
            throttle_.target = static_cast<std::int16_t>(top);
    }
}

// The blasters of a craft charge up a little each frame, and each barrel of the turret takes back a shot on
// every eighth beat of the game's clock (the beat of the frame before: the original steps this before the beat
// moves on).
void combat_screen::recharge_weapons(int ticks) {
    blaster_charge_ = std::min(assets_.numbers.blaster_full,
                               blaster_charge_ + ticks * assets_.numbers.blaster_rise);
    if (const auto beat = sim_->status().beat; beat != 0xFFFF && (beat & 7) == 0)
        for (auto& heat : turret_heat_)
            heat = std::min(heat + 1, 3);
}

// The bodies of the system the fight is in, put in the fight's space (the pack's scenery_bodies
// must allow them all; else none is placed and none is seen), and the world and sun of its sky in
// the fight's sky (sky_bodies the same). Not while the spindrive runs.
void combat_screen::place_scenery_bodies() {
    const auto& set = assets_.scenery_bodies;
    const auto& sky = assets_.scenery_sky;
    auto* const fight = sim_->wide();
    // (What is in the space is the pack's to say, not the renderer's: a game that draws no meshes
    // has the same bodies in the same places, and does not show them.)
    if (!fight || (set.items.empty() && sky.items.empty()) || assets_.drive_frames > 0 ||
        assets_.world_numbers.scenery_bodies < static_cast<int>(set.items.size()) ||
        assets_.world_numbers.sky_bodies < static_cast<int>(sky.items.size()))
        return;
    auto& world = fight->world_ref();
    const auto turn_of = [](int seconds) {
        return seconds > 0 ? static_cast<combat::wide::angle>(
                                 (std::int64_t{1} << 32) /
                                 (std::int64_t{seconds} * std::max<int>(1, timing.rate)))
                           : combat::wide::angle{0};
    };
    for (const auto& item : set.items) {
        combat::wide::scenery_spec spec;
        spec.at = {item.at[0], item.at[1], item.at[2]};
        spec.radius = item.radius;
        spec.model = static_cast<std::uint16_t>(item.mesh);
        for (std::size_t i = 0; i < 9; ++i)
            spec.facing[i] = item.facing[i];
        spec.turn = turn_of(item.turn_seconds);
        spec.solid = item.solid;
        spec.mass = item.mass;
        spec.hull = item.hull;
        spec.hull_unit = item.hull_unit;
        if (item.dock) {
            combat::wide::dock_spec dock;
            for (std::size_t k = 0; k < 3; ++k) {
                dock.at[k] = item.dock->at[k];
                dock.turn[k] = static_cast<std::int16_t>(item.dock->turn[k]);
            }
            dock.tolerance = item.dock->tolerance, dock.approach = item.dock->approach;
            dock.speed = item.dock->speed, dock.lined = item.dock->lined;
            dock.hold = item.dock->hold;
            spec.dock = dock;
        }
        scenery_index_.push_back(world.add_scenery(spec));
    }
    for (const auto& item : sky.items) {
        combat::wide::sky_spec spec;
        spec.at = item.at;
        spec.radius = item.radius;
        spec.mass = item.mass;
        spec.mass_shift = item.mass_shift;
        spec.model = static_cast<std::uint16_t>(item.mesh);
        for (std::size_t i = 0; i < 9; ++i)
            spec.facing[i] = item.facing[i];
        spec.turn = turn_of(item.turn_seconds);
        sky_index_.push_back(world.add_sky(spec));
    }
    // (All or none: a system shows its bodies whole or not at all.)
    if (!std::ranges::none_of(scenery_index_, [](int n) { return n < 0; }) ||
        !std::ranges::none_of(sky_index_, [](int n) { return n < 0; })) {
        world.clear_scenery();
        world.clear_sky();
        scenery_index_.clear();
        sky_index_.clear();
    }
}

void combat_screen::come_out_of_drive() {
    coming_in_ = coming_in_frames;
    sim_->set_speed(0, coming_in_speed);
    throttle_.target = 0;
    cues_.push_back(cues::drive_slowing);
    drive_falls_ = true; // (heard if the game has the cue: the first update asks)
}

void combat_screen::hum_the_drive(screen_context& ctx) {
    if (!ctx.has_cue(cues::drive_run))
        return;
    if (drive_voice_ != 0 && ctx.voice_playing(drive_voice_))
        return;
    // At the start of the rush the whole of the spin-up is heard; a hum begun later (a game loaded
    // in the rush, the sound switched on in it, a voice lost) is the steady note.
    // (A warning goes on from a rush that spun the drive up: its note is the steady one.)
    const bool from_start =
        !drive_hum_begun_ && !drive_goes_on_ && drive_left_ == assets_.drive_frames;
    if (!from_start && !ctx.has_cue(cues::drive_loop))
        return;
    drive_voice_ = ctx.start_voice(from_start ? cues::drive_run : cues::drive_loop);
    drive_hum_begun_ = drive_voice_ != 0;
}

bool combat_screen::end_drive_hum(screen_context& ctx) {
    // (A short fade: the hum is stopped at any moment of its cycle.)
    constexpr double fade_seconds = 0.03;
    ctx.stop_voice(drive_voice_, fade_seconds);
    drive_voice_ = 0;
    drive_hum_begun_ = false;
    return !std::exchange(drive_hands_on_, false) && ctx.has_cue(cues::drive_spin_down);
}

void combat_screen::pass_by(std::string line, next_fn on_key, next_fn on_timeout, int frames) {
    passing_ = frames;
    passed_key_ = std::move(on_key);
    passed_by_ = std::move(on_timeout);
    banner_ = std::move(line);
    banner_clock_ = std::max(4 * 15, frames);
    sim_->set_speed(0, passing_speed);
    sim_->set_top_speed(0, passing_top_speed);
    throttle_.target = passing_throttle;
    target_ = sim_->count() > 2 ? 2 : -1;
    cues_.push_back(cues::pass_by);
}

void combat_screen::meet(std::string line, meeting_plan plan) {
    meeting_ = true;
    meeting_plan_ = std::move(plan);
    passing_ = 1;
    banner_ = std::move(line);
    banner_clock_ = 4 * 15;
    // (A ship that has dropped out of the drive is still falling: its speed runs down in the fall,
    // and the meeting is watched from the fall's end.)
    if (coming_in_ <= 0)
        sim_->set_speed(0, 0);
    throttle_.target = 0;
    apply_engines();              // (the throttle goes as far as the engines do)
    meeting_speeds_.assign(1, 0); // (the speed a rise is measured from: standing)
    meeting_frames_ = 0;
    target_ = sim_->count() > 2 ? 2 : -1;
    cues_.push_back(cues::pass_by);
}

std::optional<combat_screen::meeting_state> combat_screen::meeting_now() const {
    if (!meeting_)
        return std::nullopt;
    meeting_state now;
    now.still = meeting_still_;
    now.approach_left = meeting_approach_left_;
    now.stood = meeting_stood_;
    now.speed = std::abs(static_cast<int>(sim_->at(0).speed));
    now.throttle = throttle_.target;
    now.least = meeting_speeds_.empty()
                    ? now.speed
                    : *std::min_element(meeting_speeds_.begin(), meeting_speeds_.end());
    now.engaged = meeting_plan_.engaged;
    return now;
}

// The frames the ship had spent are as they were; the speeds approach is measured from start again
// from the least of them and the speed the ship has.
void combat_screen::restore_meeting(const meeting_state& state) {
    if (!meeting_)
        return;
    meeting_still_ = state.still;
    meeting_approach_left_ = state.approach_left;
    meeting_stood_ = state.stood;
    sim_->set_speed(0, static_cast<std::int16_t>(state.speed));
    throttle_.target = state.throttle;
    meeting_speeds_.assign({state.least, state.speed});
}

// One frame of a meeting that is flown, as to what the ship does: it has approached when its speed
// is more than `meeting_approach_gain` above the least of the last `meeting_approach_frames` frames
// (a turn does not change it), and it has stood still when it has been at or below
// `meeting_still_speed` for `meeting_still_frames` frames.
void combat_screen::watch_meeting(int speed) {
    const auto& n = assets_.numbers;
    if (meeting_approach_left_ >= 0) {
        if (meeting_approach_left_ > 0)
            --meeting_approach_left_;
        return;
    }
    meeting_speeds_.push_back(speed);
    const auto window = static_cast<std::size_t>(n.meeting_approach_frames) + 1;
    if (meeting_speeds_.size() > window)
        meeting_speeds_.erase(meeting_speeds_.begin());
    if (n.meeting_approach_gain > 0) {
        const int least = *std::min_element(meeting_speeds_.begin(), meeting_speeds_.end());
        if (speed - least >= n.meeting_approach_gain) {
            meeting_approach_left_ = meeting_plan_.approach_line.empty() ? 0 : approach_frames;
            if (!meeting_plan_.approach_line.empty()) {
                banner_ = meeting_plan_.approach_line;
                banner_clock_ = 4 * 15;
            }
            return;
        }
    }
    meeting_still_ = speed <= n.meeting_still_speed ? meeting_still_ + 1 : 0;
    if (meeting_still_ >= n.meeting_still_frames)
        meeting_stood_ = true;
    // (A ship that goes on at a speed that is neither still nor an approach cannot hold the
    // fleet for ever: at the pack's limit its attack is rolled as if the ship had stood.)
    ++meeting_frames_;
    if (n.meeting_max_frames > 0 && meeting_frames_ >= n.meeting_max_frames)
        meeting_stood_ = true;
}

// A step of a meeting that is flown: the throttle (and the pause) answer the pilot, the frames run,
// and what the ship did in them leads on: the hail key, an approach, or standing still.
screen_action combat_screen::meeting_step(screen_context& ctx) {
    const auto asked = controls_->orders(ctx.input, situation());
    const auto chosen = std::exchange(chosen_, assets::pause_request::choice::none);
    if (chosen == assets::pause_request::choice::leave) {
        palette_.restore(ctx.renderer);
        return screen_action::pop();
    }
    if (*loaded_) {
        // A game was loaded from the dialog over this cockpit: it takes this one's place.
        palette_.restore(ctx.renderer);
        return screen_action::replace(std::move(*loaded_));
    }
    // (The save and load keys, and the pause menu's: a meeting that is flown is a place to save,
    // with the ship held where it is.)
    const bool saving = asked.save_game || chosen == assets::pause_request::choice::save;
    if (assets_.on_file_dialog &&
        (saving || asked.load_game || chosen == assets::pause_request::choice::load)) {
        if (save_refused()) {
            banner_ = assets_.no_save_in_battle;
            banner_clock_ = banner_seconds * 15;
        } else if (auto dialog = assets_.on_file_dialog(saving, loaded_, *this)) {
            return open_over(std::move(dialog));
        } else if (saving && !assets_.not_saved_here.empty()) {
            banner_ = assets_.not_saved_here;
            banner_clock_ = banner_seconds * 15;
        }
    }
    if (asked.pause && assets_.on_pause) {
        paused_ = std::make_shared<assets::pause_request>();
        if (auto menu = assets_.on_pause(paused_, practice_, save_refused())) {
            palette_.restore(ctx.renderer);
            ctx.play(cues::stop);
            return open_over(std::move(menu));
        }
        paused_.reset();
    }
    {
        const auto moves = controls_->fly(ctx.input, situation());
        flight::space_object engines;
        engines.top_speed = static_cast<std::int16_t>(sim_->at(0).top_speed);
        const int step =
            combat::at_pace(flight::throttle::key_step, assets_.world_numbers.pace_percent);
        if (moves.faster == controls::throttle_move::all_the_way)
            throttle_.full(engines);
        else if (moves.faster == controls::throttle_move::step)
            throttle_.faster(engines, step);
        if (moves.slower == controls::throttle_move::all_the_way)
            throttle_.target = 0;
        else if (moves.slower == controls::throttle_move::step)
            throttle_.slower(step);
    }
    // (A turn asked for is not made in a meeting, and is forgotten.)
    (void)controls_->take_turn(situation());
    run_clock(ctx);
    next_fn* next = nullptr;
    // (A hail that cannot be paid for is not made, and the meeting goes on as if unasked.)
    bool hail = asked.probe;
    if (hail && meeting_plan_.spend_probe && !meeting_plan_.spend_probe()) {
        hail = false;
        if (!meeting_plan_.no_probe_line.empty()) {
            banner_ = meeting_plan_.no_probe_line;
            banner_clock_ = banner_seconds * 15;
        }
    }
    if (hail)
        next = &meeting_plan_.on_hail;
    else if (meeting_approach_left_ == 0)
        next = &meeting_plan_.on_approach;
    else if (meeting_stood_ && meeting_approach_left_ < 0)
        next = &meeting_plan_.on_still;
    if (!next)
        return screen_action::none();
    if (next == &meeting_plan_.on_still)
        ctx.play(cues::passage_gone_by);
    passing_ = 0;
    meeting_ = false;
    palette_.restore(ctx.renderer);
    if (*next)
        if (auto screen = (*next)())
            return screen_action::replace(std::move(screen));
    return screen_action::pop();
}

void combat_screen::warn(std::string line, warning_plan plan) {
    if (drive_left_ <= 0)
        return; // (a warning is given in the drive only)
    warning_ = true;
    warning_plan_ = std::move(plan);
    warning_line_ = std::move(line);
    warning_frames_ = 0;
    drive_goes_on_ = true; // (the rush before spun the drive up: its steady note goes on)
    banner_ = warning_line_;
    banner_clock_ = banner_seconds * 15;
    // (At the drive's full speed from the first frame: the ship is still on its way.)
    sim_->set_speed(0, coming_in_speed);
    throttle_.target = coming_in_speed;
}

void combat_screen::meet_in_warp(std::string line, warning_plan plan) {
    if (drive_left_ <= 0)
        return; // (held in the drive only)
    warn(std::move(line), std::move(plan));
    warp_meeting_ = warning_;
    // (The fleet's ship that the target's display shows, turning, is the one the cockpit chose as its target: none
    // where its table has no fleet.)
    still_target_.reset();
}

void combat_screen::continue_drive() {
    if (drive_left_ <= 0)
        return;
    drive_goes_on_ = true; // (the cockpit before it spun the drive up: its steady note goes on)
    sim_->set_speed(0, coming_in_speed);
    throttle_.target = coming_in_speed;
}

std::optional<combat_screen::warning_state> combat_screen::warning_now() const {
    if (open_meeting_)
        return warning_state{frames_ - open_start_, warning_plan_.engage_at, warning_plan_.species,
                             warning_plan_.level,   open_frames_,           open_hailed_};
    if (!warning_)
        return std::nullopt;
    return warning_state{warning_frames_,        warning_plan_.engage_at, warning_plan_.species,
                         warning_plan_.level,    warp_meeting_ ? assets_.drive_frames : 0,
                         warp_meeting_ && open_hailed_, warp_meeting_};
}

void combat_screen::restore_warning(const warning_state& state) {
    if (open_meeting_) {
        open_start_ = frames_ - std::clamp(state.frames, 0, std::max(0, open_frames_ - 1));
        open_hailed_ = state.hailed;
        return;
    }
    if (!warning_)
        return;
    if (warp_meeting_)
        open_hailed_ = state.hailed;
    warning_frames_ = std::clamp(state.frames, 0, std::max(0, assets_.drive_frames - 1));
    drive_left_ = assets_.drive_frames - warning_frames_;
}

void combat_screen::meet_open(std::string line, warning_plan plan, int frames) {
    open_meeting_ = true;
    warning_plan_ = std::move(plan);
    warning_line_ = std::move(line);
    open_start_ = frames_;
    open_frames_ = std::max(1, frames);
    banner_ = warning_line_;
    banner_clock_ = banner_seconds * 15;
}

// A step of an open meeting, taken with the orders the cockpit has read for the step: the hail key
// (the probe key in the original games, not launched as a probe) is the hail, and the fleet
// engages, or lets the ship go, as the frames run. Nothing else of the cockpit is held: the step
// goes on as any cockpit's.
std::optional<screen_action> combat_screen::open_meeting_step(screen_context& ctx,
                                                              controls::flight_orders& asked) {
    // (The line stays up while the meeting lasts, unless another has been put over it.)
    if (banner_clock_ == 0) {
        banner_ = warning_line_;
        banner_clock_ = banner_seconds * 15;
    }
    // (The klaxon sounds once a second, as it does in a warning.)
    if (const int beat = (frames_ - open_start_) / klaxon_frames;
        beat != open_beat_ && ctx.has_cue(cues::klaxon)) {
        open_beat_ = beat;
        stop_klaxon(ctx);
        klaxon_voice_ = ctx.start_voice(cues::klaxon);
    }
    // (In the flow of a journey the hail has its own key, the probe key being the probe's still; elsewhere the probe
    // key is the hail.)
    bool hail = warning_plan_.hail_key ? std::exchange(asked.hail, false) : std::exchange(asked.probe, false);
    // (A fleet that cannot be hailed, or has ignored a hail, takes no more.)
    if (hail && (!warning_plan_.on_probe || open_hailed_)) {
        hail = false;
        if (!warning_plan_.ignored_line.empty()) {
            banner_ = warning_plan_.ignored_line;
            banner_clock_ = banner_seconds * 15;
        }
    }
    // (A hail that cannot be paid for is not made, and the meeting goes on as if unasked. The
    // price is taken from the hold; this cockpit's own ship has its count of the buoys, which it
    // hands back as it is left, so that follows the hold's.)
    if (hail && warning_plan_.spend_probe) {
        if (!warning_plan_.spend_probe()) {
            hail = false;
            if (!warning_plan_.no_probe_line.empty()) {
                banner_ = warning_plan_.no_probe_line;
                banner_clock_ = banner_seconds * 15;
            }
        } else if (int* const buoys = spares_of(assets_.probe_item); buoys && *buoys > 0) {
            --*buoys;
        }
    }
    // (A fleet that ignores the hail it is paid for has it spent: the meeting goes on to its time.)
    if (hail && warning_plan_.hail_ignored && warning_plan_.hail_ignored()) {
        hail = false;
        open_hailed_ = true;
        if (!warning_plan_.ignored_line.empty()) {
            banner_ = warning_plan_.ignored_line;
            banner_clock_ = banner_seconds * 15;
        }
    }
    const int run = frames_ - open_start_;
    next_fn* next = nullptr;
    if (hail)
        next = &warning_plan_.on_probe;
    else if (warning_plan_.engage_at >= 0 && run >= warning_plan_.engage_at)
        next = &warning_plan_.on_engage;
    else if (run >= open_frames_)
        next = &warning_plan_.on_passed;
    if (!next)
        return std::nullopt;
    open_meeting_ = false;
    stop_klaxon(ctx);
    // (What the ship has done in the meeting is handed back, as it is where the cockpit is left.)
    end_fight();
    palette_.restore(ctx.renderer);
    if (*next)
        if (auto screen = (*next)())
            return screen_action::replace(std::move(screen));
    return screen_action::pop();
}

void combat_screen::stop_klaxon(screen_context& ctx) {
    // (A short fade, as the drive's hum has.)
    constexpr double fade_seconds = 0.03;
    if (klaxon_voice_ != 0)
        ctx.stop_voice(klaxon_voice_, fade_seconds);
    klaxon_voice_ = 0;
}

// A step of a warning in the drive: the save, load and pause keys answer as in a meeting, the
// klaxon sounds on its beat, the stars rush on at the drive's speed, and the hail (the probe key
// in the original games, the hail key in a meeting on a journey), the fleet engaging or the
// warning's end leads on.
screen_action combat_screen::warning_step(screen_context& ctx) {
    const auto asked = controls_->orders(ctx.input, situation());
    const auto chosen = std::exchange(chosen_, assets::pause_request::choice::none);
    if (chosen == assets::pause_request::choice::leave) {
        stop_klaxon(ctx);
        palette_.restore(ctx.renderer);
        return screen_action::pop();
    }
    if (*loaded_) {
        // A game was loaded from the dialog over this cockpit: it takes this one's place.
        stop_klaxon(ctx);
        palette_.restore(ctx.renderer);
        return screen_action::replace(std::move(*loaded_));
    }
    // (A warning is a place to save: the ship is held in the drive where it is.)
    const bool saving = asked.save_game || chosen == assets::pause_request::choice::save;
    if (assets_.on_file_dialog &&
        (saving || asked.load_game || chosen == assets::pause_request::choice::load)) {
        if (auto dialog = assets_.on_file_dialog(saving, loaded_, *this)) {
            stop_klaxon(ctx);
            return open_over(std::move(dialog));
        }
        if (saving && !assets_.not_saved_here.empty()) {
            banner_ = assets_.not_saved_here;
            banner_clock_ = banner_seconds * 15;
        }
    }
    if (asked.pause && assets_.on_pause) {
        paused_ = std::make_shared<assets::pause_request>();
        if (auto menu = assets_.on_pause(paused_, practice_, false)) {
            stop_klaxon(ctx);
            palette_.restore(ctx.renderer);
            ctx.play(cues::stop);
            return open_over(std::move(menu));
        }
        paused_.reset();
    }
    if (warp_meeting_ && asked.navigate && assets_.on_navigate) {
        // (The star chart, over the meeting held in the drive: it tells the fuel and the distances,
        // and refuses every journey while the fleet is near; the only ways out of the meeting are
        // its own. It does not save: a save from the chart would not record the journey or the
        // meeting, and the game would load without them; the pause menu and the file keys of the
        // cockpit save the meeting itself.)
        auto nav = assets_.on_navigate(*ship_, false, true, true);
        departure_ = nav.departure;
        if (nav.chart) {
            stop_klaxon(ctx);
            return open_over(std::move(nav.chart));
        }
    }
    // (A turn or a change of the throttle asked for is not made in the drive, and is forgotten.)
    (void)controls_->fly(ctx.input, situation());
    (void)controls_->take_turn(situation());
    const int before = frames_;
    if (warp_meeting_) {
        // (Once a second, as in an open meeting: the beat is the second the meeting is in.)
        if (const int beat = warning_frames_ / klaxon_frames; beat != open_beat_ && ctx.has_cue(cues::klaxon)) {
            open_beat_ = beat;
            stop_klaxon(ctx);
            klaxon_voice_ = ctx.start_voice(cues::klaxon);
        }
    } else if (warning_frames_ % klaxon_frames == 0 && ctx.has_cue(cues::klaxon)) {
        stop_klaxon(ctx);
        klaxon_voice_ = ctx.start_voice(cues::klaxon);
    }
    throttle_.target = coming_in_speed;
    if (sim_->wide() && sim_->wide()->world_ref().numbers().thrust_accel > 0)
        sim_->set_top_speed(0, std::max<std::int32_t>(sim_->at(0).top_speed, throttle_.target));
    sim_->set_speed(0, throttle_.target);
    run_clock(ctx);
    const int ran = frames_ - before;
    drive_left_ -= ran;
    warning_frames_ += ran;
    // (The line stays up while the warning lasts, unless another has been put over it.)
    if (banner_ == warning_line_ || banner_clock_ == 0) {
        banner_ = warning_line_;
        banner_clock_ = banner_seconds * 15;
    }
    next_fn* next = nullptr;
    bool probe = asked.probe;
    if (warp_meeting_) {
        // (The hail has its own key and is by radio: it costs nothing, and is made once. The probe key does nothing
        // in the drive: a probe is sent from the cockpit.)
        probe = asked.hail;
        // (The hail is by radio: it costs nothing, and is made once. A fleet that answers takes the ship out of the drive
        // to its talk; any other is heard to say nothing, and the meeting goes on in the drive to its end.)
        if (probe && !std::exchange(open_hailed_, true)) {
            const bool ignored = !warning_plan_.on_probe ||
                                 (warning_plan_.hail_ignored && warning_plan_.hail_ignored());
            if (ignored) {
                if (!warning_plan_.ignored_line.empty()) {
                    banner_ = warning_plan_.ignored_line;
                    banner_clock_ = banner_seconds * 15;
                }
            } else {
                next = &warning_plan_.on_probe;
            }
        }
    } else if (probe) {
        // (A probe that cannot be paid for is not fired, and the warning goes on as if unasked.)
        if (warning_plan_.spend_probe && !warning_plan_.spend_probe()) {
            probe = false;
            if (!warning_plan_.no_probe_line.empty()) {
                banner_ = warning_plan_.no_probe_line;
                banner_clock_ = banner_seconds * 15;
            }
        }
        if (probe)
            next = &warning_plan_.on_probe;
    }
    if (!next && warning_plan_.engage_at >= 0 && warning_frames_ >= warning_plan_.engage_at)
        next = &warning_plan_.on_engage;
    else if (!next && drive_left_ <= 0)
        next = &warning_plan_.on_passed;
    if (!next)
        return screen_action::none();
    warning_ = false;
    stop_klaxon(ctx);
    palette_.restore(ctx.renderer);
    if (*next)
        if (auto screen = (*next)()) {
            // (Passed: the journey goes on from the rush, its stars still streaming into what
            // follows, which plays the fall, or into another warning.)
            // (A fleet that engages drops the ship out of it, the stars still streaming as it
            // falls.)
            if (next != &warning_plan_.on_probe)
                if (auto* there = dynamic_cast<combat_screen*>(screen.get());
                    there && (there->coming_in() || there->warning() ||
                              (warp_meeting_ && there->driving()))) {
                    there->stars_ = stars_;
                    drive_hands_on_ = true;
                }
            return screen_action::replace(std::move(screen));
        }
    return screen_action::pop();
}

void combat_screen::passing_frame() {
    ++frames_;
    view_stale_ = true;
    if (assets_.cockpit)
        glow_.step();
    refresh_lights();
    if (target_ >= 0)
        target_spin_ = static_cast<std::uint16_t>(target_spin_ + 0x80 * ticks_per_frame);
    const auto own = sim_->at(0);
    flight::space_object ship;
    ship.speed = static_cast<std::int16_t>(own.speed);
    ship.top_speed = static_cast<std::int16_t>(own.top_speed);
    flight::accelerate(ship, throttle_.target, ticks_per_frame);
    engine_sound(own.speed, ship.speed);
    sim_->set_speed(0, ship.speed);
    move_stars(true);
    if (meeting_)
        watch_meeting(std::abs(static_cast<int>(ship.speed)));
    else
        --passing_;
}

// A frame of a meeting held in the drive: the fight is not run (the fleet is a display and nothing more), the stars
// rush by at the drive's speed and the target's display turns.
void combat_screen::warp_frame() {
    ++frames_;
    view_stale_ = true;
    if (assets_.cockpit)
        glow_.step();
    refresh_lights();
    if (target_ >= 0)
        target_spin_ = static_cast<std::uint16_t>(target_spin_ + 0x80 * ticks_per_frame);
    // (A line put over the fleet's runs its time, and the fleet's comes back.)
    if (banner_clock_ > 0)
        --banner_clock_;
    move_stars(true);
}

void combat_screen::frame() {
    if (warp_meeting_) {
        warp_frame();
        return;
    }
    if (passing_ > 0 && !(meeting_ && coming_in_ > 0)) {
        passing_frame();
        return;
    }
    if (coming_in_ > 0) {
        // Nothing but the view and the stars move. The ship slows as it comes, the stars' rush with it, and
        // the last frame leaves it standing.
        ++frames_;
        view_stale_ = true;
        move_stars(true);
        flight::space_object ship;
        ship.speed = static_cast<std::int16_t>(sim_->at(0).speed);
        ship.top_speed = coming_in_speed;
        flight::accelerate(ship, coming_in_low_speed, ticks_per_frame);
        sim_->set_speed(0, --coming_in_ == 0 ? std::int16_t{0} : ship.speed);
        // (Out of the drive in the system: the ship stands.)
        if (coming_in_ == 0)
            note_cinematic_event(cinematic_event::arrive);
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
    move_flown();

    if (pod_phase_ >= 0) {
        sim_->clear_lights(); // (nothing thinks in the pod's frames)
        pod_frame();
    } else {
        // (the word the original tests is the ship's speed: the enemy warns only a ship that
        // moves. What the enemy notices of the main gun, the fight works out itself.)
        combat::frame_input in;
        in.shield_front = ship_->shield_front();
        in.shield_back = ship_->shield_back();
        in.shield_front_extra = ship_->shield_front_extra();
        in.shield_back_extra = ship_->shield_back_extra();
        in.fifth_group_third = static_cast<std::uint8_t>(ship_->weapon_lock());
        in.power = sim_->at(0).speed != 0;
        if (thrust_fight()) {
            // (The engines are at work, or the ship is moving any way at all: its speed along the
            // nose is only what goes forward.)
            const auto& world = sim_->wide()->world_ref();
            const auto v = world.velocity_of(world.bodies[0]);
            in.power = in.power || throttle_.target > 0 || v.x != 0 || v.y != 0 || v.z != 0;
        }
        if (auto* const wide = sim_->wide())
            wide->world_ref().hold_player = hold_on_;
        gunner_frame();
        wingman_frame();
        wingman_tug_frame();
        sim_->step(in, assets_.species.get());
        // When the target is gone (or its place has gone to something else) the next is chosen.
        if (target_ >= 0) {
            const auto o = sim_->at(target_);
            if (o.state() == 0 || o.owner == 1 || o.category <= 2)
                choose_next_target();
        }

    if (system_name_clock_ > 0)
        --system_name_clock_;
    // What a blow of the wide world gave is on its way out, a frame at a time.
    if (impact_shake_.left > 0)
        --impact_shake_.left, ++impact_shake_.step;
    if (scrape_gap_ > 0)
        --scrape_gap_;
    // The wide world's blows shake the picture on both axes (`take_impact`). A ram's cost is told
    // as a hit on the ship, followed at once by `rammed`: that hit is not shaken for a second time
    // as a hit by a beam is, and a beam's hit in the same frame as a ram shakes by the larger of
    // the two, once.
    const bool blows_shake = sim_->wide() && assets_.world_numbers.shake_frames > 0;
    const bool ram_this_frame =
        blows_shake && sim_->viewpoint() == 0 &&
        std::any_of(sim_->events().begin(), sim_->events().end(),
                    [](const auto& e) { return e.what == combat::event::kind::rammed; });
    // (With `hit_shake` the blows that struck shake the picture by their damage, in
    // `show_strikes`; the hit event then adds no shake of its own.)
    const bool strikes_shake = blows_shake && assets_.world_numbers.hit_shake > 0 &&
                               assets_.world_numbers.hit_effects != 0;
    std::size_t blows_seen = 0;
    // The blow on the ship being dealt, for the scripts that hear of them (none is kept where none
    // does): a blow is its `player_struck` with the `player_hit` that follows it (and a ram's
    // `rammed` after that), a beam's `systems_hit` alone, or a `rammed` alone. It is told as the next event that is
    // no part of it comes, or after the last.
    struct blow_dealt {
        ship_blow told;
        std::vector<std::vector<bool>> working; ///< the ship's sockets before it
        bool reached = false;                   ///< it came to the ship's systems
        bool harmless = false; ///< there they found nothing left to break, and wore no hull
        bool drained = false;  ///< begun at the systems (no blow before it): told by their points
    };
    std::optional<blow_dealt> blow;
    const auto begin_blow = [&](combat::event::blow how, int amount, bool shielded) {
        blow.emplace();
        blow->told.how = how, blow->told.amount = amount;
        blow->told.what = shielded ? ship_blow::result::shield : ship_blow::result::hull;
        blow->working = working_sockets(*ship_);
    };
    const auto tell_blow = [&] {
        if (!blow)
            return;
        auto dealt = std::move(*blow);
        blow.reset();
        dealt.told.broken = broken_bays(*ship_, dealt.working, assets_.system_names);
        if (dealt.reached && dealt.harmless && dealt.told.broken.empty())
            dealt.told.what = ship_blow::result::turned;
        assets_.on_ship_hit(dealt.told);
    };
    const auto events = sim_->events();
    for (std::size_t at = 0; at < events.size() && !(hull_gone() && !pod_away()); ++at) {
        const auto& e = events[at];
        if (blow && !(e.what == combat::event::kind::player_hit && !blow->reached) &&
            !(e.what == combat::event::kind::rammed && blow->reached &&
              blow->told.how == combat::event::blow::ram))
            tell_blow();
        switch (e.what) {
        case combat::event::kind::player_struck:
            if (assets_.on_ship_hit)
                begin_blow(static_cast<combat::event::blow>(e.other & 0xFF), e.value,
                           (e.other & combat::event::shielded) != 0);
            break;
        case combat::event::kind::ship_destroyed:
            // (An enemy's ship or part of one; a craft of the player's or a missile is no enemy.)
            if (assets_.on_enemy_destroyed && e.species > 1)
                assets_.on_enemy_destroyed(e.species, e.other, e.value);
            break;
        case combat::event::kind::impact: {
            const auto blows = sim_->impacts();
            take_impact(e.value, blows_seen < blows.size() ? &blows[blows_seen] : nullptr);
            // (A blow on the body the view is of lights it, seen from outside.)
            if (blows_seen < blows.size())
                flash_cinematic_viewer(blows[blows_seen].object, false);
            ++blows_seen;
            break;
        }
        case combat::event::kind::sound:
            cues_.push_back(e.value);
            break;
        case combat::event::kind::pod_ready:
            // The pod's time is up: a rush with the sounds of the leaving.
            pod_phase_ = 0, pod_frames_ = 0;
            cues_.push_back(cues::pod_rush);
            sim_->set_speed(sim_->viewpoint(), assets_.numbers.pod_rush_speed);
            missile_throttle_.target = static_cast<std::int16_t>(assets_.numbers.pod_rush_speed);
            break;
        case combat::event::kind::probe_ready:
            probe_arrives();
            break;
        case combat::event::kind::view_lost:
            leave_missile();
            break;
        case combat::event::kind::craft_docked:
            // A craft recalled is in its bay: back in the store.
            take_aboard(e.value, 1);
            note_cinematic_event(cinematic_event::recall_home);
            if (assets_.on_craft)
                assets_.on_craft(false, e.value, e.other);
            break;
        case combat::event::kind::dock_approach:
            tell_docking(0, e.value);
            break;
        case combat::event::kind::undocked:
            tell_docking(2, e.value);
            break;
        case combat::event::kind::docked: {
            note_cinematic_event(cinematic_event::docked, e.value);
            if (e.other == 0) // (one the ship began at is no docking of this cockpit's)
                tell_docking(1, e.value);
            // The ship is at a docking place of the system's scenery: said where the pack words it
            // (the body's own words, if it has them, before the pack's).
            std::string said = assets_.docked;
            for (std::size_t k = 0;
                 k < scenery_index_.size() && k < assets_.scenery_bodies.items.size(); ++k)
                if (scenery_index_[k] == e.value && assets_.scenery_bodies.items[k].dock &&
                    !assets_.scenery_bodies.items[k].dock->docked.empty())
                    said = assets_.scenery_bodies.items[k].dock->docked;
            if (!said.empty()) {
                banner_ = said;
                banner_clock_ = 3 * 15;
            }
            break;
        }
        case combat::event::kind::recall_timeout:
            // The recall ran out of time: the craft is the pilot's again, at the speed it has.
            banner_ = !assets_.recall_failed.empty() ? assets_.recall_failed
                                                     : "Recall failed: the craft is yours again.";
            banner_clock_ = 3 * 15;
            if (sim_->viewpoint() == e.value)
                missile_throttle_.target = static_cast<std::int16_t>(sim_->at(e.value).speed);
            break;
        case combat::event::kind::leash:
            // The craft flown has strayed out of range and is being turned back to the ship.
            banner_ = !assets_.leash.empty() ? assets_.leash
                                             : "Craft out of range: recalling to the tug.";
            banner_clock_ = 3 * 15;
            break;
        case combat::event::kind::missile_struck:
            // The missile hit something: a white-out over the view, a shake, and back to the ship.
            flash_object_ = sim_->status().last_struck;
            cues_.push_back(cues::hit);
            leave_missile(false); // (the ship's own sounds come back when the white-out is over)
            flash_clock_ = flash_ticks;
            blink_.shake(flash_ticks);
            break;
        case combat::event::kind::rammed:
            // (A ram with no blow before it, as some fleets' rams are: the panel it breaks is its
            // blow.)
            if (assets_.on_ship_hit && !blow) {
                begin_blow(combat::event::blow::ram, 0, false);
                blow->reached = true;
            }
            ship_->break_panel(rng_);
            // (With the ship flown, the wide world's ram is shaken by its impact; with a craft
            // flown the blow is not felt by the view, so the ram shakes as it always has.)
            if (!blows_shake || sim_->viewpoint() != 0)
                blink_.shake(shake_ticks);
            break;
        case combat::event::kind::systems_hit:
        case combat::event::kind::player_hit:
            // (A beam on the systems is a blow of its own; so is a hit with no blow before it.
            // Either is told by the points of the systems it cost.)
            if (assets_.on_ship_hit && !blow) {
                begin_blow(combat::event::blow::beam, 0, false);
                blow->drained = true;
            }
            // Heard and felt from the ship and its turret.
            if (sim_->viewpoint() < 2) {
                const bool of_ram =
                    at + 1 < events.size() && events[at + 1].what == combat::event::kind::rammed;
                if (!ram_this_frame) {
                    if (!strikes_shake)
                        blink_.shake(shake_ticks);
                } else if (!of_ram && !strikes_shake)
                    start_shake(assets_.world_numbers.shake_least, 1, 1);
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
                const auto* const hulled = hulled_ship();
                const int hull_before = hulled ? hulled->hull : 0;
                const int left = assets_.systems_hit
                                     ? assets_.systems_hit(*ship_, by, effect, amount, rng_)
                                     : ship_->hit(effect, amount, rng_);
                sim_->absorb(amount - left);
                const bool worn = hulled && hulled_ship()->hull < hull_before;
                if (worn)
                    tell_of_the_hull();
                if (blow) {
                    if (blow->drained)
                        blow->told.amount = amount;
                    blow->reached = true;
                    blow->harmless = effect == combat::hit_effect::breaks && amount > 0 &&
                                     left >= amount && !worn;
                }
            }
            system_name_clock_ = 3 * timing.rate;
            break;
        case combat::event::kind::demand:
            banner_ = assets_.messages[5] + std::to_string(e.value) + assets_.messages[6];
            banner_clock_ = banner_seconds * 15;
            break;
        case combat::event::kind::surrendered:
            ship_->jettison(e.value, rng_);
            banner_ = std::to_string(e.value) + assets_.messages[7];
            banner_clock_ = banner_seconds * 15;
            won_ = true;
            paid_ = true;
            ends_with_banner_ = true;
            break;
        case combat::event::kind::loot:
            ship_->add_spare(e.value, 1);
            break;
        case combat::event::kind::cleared:
            won_ = true;
            break;
        case combat::event::kind::halted:
            (sim_->viewpoint() == 0 ? throttle_ : missile_throttle_).target = 0;
            break;
        case combat::event::kind::bumped:
            if (!blows_shake)
                blink_.shake(bump_ticks);
            break;
        case combat::event::kind::message:
            banner_ = assets_.messages[static_cast<std::size_t>(e.value)];
            banner_clock_ = banner_seconds * 15;
            // (The lines of the fight's end, 8 to 10: when they have been up their time it is over.)
            if (e.value >= 8 && e.value <= 10) {
                ends_with_banner_ = true;
                if (sim_->viewpoint() != 0 && pod_phase_ < 0)
                    leave_missile(); // (the view goes back to the ship)
            }
            break;
        default:
            break;
        }
    }
    tell_blow();
    show_strikes();
    sim_->clear_events();
    sim_->clear_impacts();
    sim_->clear_strikes();
    // (The end of the ship comes before the end of the fight: a ship destroyed wins nothing.)
    if (hull_gone() && !pod_away()) {
        begin_explosion();
        return;
    }
    settle_win();
    // When the fight is over the unguided missiles still flying are taken back into the store.
    if (won_ && !missiles_returned_) {
        missiles_returned_ = true;
        std::array<int, combat::weapon_stats::types> back{};
        sim_->take_back_unguided(&back);
        for (int type = 0; type < combat::weapon_stats::types; ++type)
            take_aboard(type, back[static_cast<std::size_t>(type)]);
    }
    if (banner_clock_ > 0 && --banner_clock_ == 0 && ends_with_banner_)
        over_ = true;
    if (view_clock_ > 0)
        --view_clock_;
    // The next of the lines the game has to say once, with the ship at rest and the console quiet.
    if (assets_.next_notice && banner_clock_ <= 0 && !driving() && coming_in_ == 0 &&
        passing_ == 0 && !meeting_ && !warning_ && !open_meeting_ && !over_ && !ends_with_banner_ && dying_ < 0 &&
        sim_->status().phase != 2) {
        if (auto line = assets_.next_notice(); line.empty())
            assets_.next_notice = nullptr;
        else
            say(std::move(line));
    }
    // A line the game wants said again and again while the ship stays: it comes up when the
    // console is quiet and its time has come.
    if (!assets_.reminder.empty() && ++reminder_clock_ >= reminder_seconds * 15 &&
        banner_clock_ == 0) {
        banner_ = assets_.reminder;
        banner_clock_ = banner_seconds * 15;
        reminder_clock_ = 0;
    }
    }
    // The stars move when the view is drawn, which is after everything else of the frame (they
    // draw from the fight's generator, as the original's do).
    move_stars();
}

// The movement of what is being flown, the ship or a missile: speed toward the throttle, heading
// from the turns. (The ship, when not flown, goes on at the speed it has.)
void combat_screen::move_flown() {
    if (sim_->wide())
        return move_flown_wide();
    auto& flown = dos_world().objects[static_cast<std::size_t>(dos_world().viewpoint)];
    const auto& look = dos_world().viewpoint == 0 ? attitude_ : missile_attitude_;
    flight::space_object ship;
    ship.speed = flown.speed;
    ship.top_speed = flown.top_speed;
    // (The turret is part of the ship and goes at the ship's speed whatever the throttle says.)
    if (dos_world().viewpoint != 1)
        flight::accelerate(ship,
                           (dos_world().viewpoint == 0 ? throttle_ : missile_throttle_).target,
                           ticks_per_frame);
    engine_sound(flown.speed, ship.speed);
    flown.speed = ship.speed;
    flown.heading = look.heading, flown.pitch = look.pitch, flown.roll = look.roll;
}

// How much of each star's push is drawn as a line: the layout's share at the ship's own speed, the
// layout's share for light between the systems while the drive spins up and down, in step with its
// speed.
int combat_screen::streak_percent() const {
    const auto& l = assets_.layout;
    if (l.streak_sublight == l.streak_light ||
        (drive_left_ <= 0 && coming_in_ <= 0 && pod_phase_ < 0))
        return l.streak_sublight;
    const int speed = std::clamp(static_cast<int>(sim_->at(0).speed), 0, coming_in_speed);
    return l.streak_sublight + (l.streak_light - l.streak_sublight) * speed / coming_in_speed;
}

void combat_screen::move_stars(bool glide) {
    flight::starfield::motion m;
    m.yaw = static_cast<std::int16_t>(turned_yaw_);
    m.pitch = static_cast<std::int16_t>(turned_pitch_);
    m.roll = static_cast<std::int16_t>(turned_roll_);
    m.speed = sim_->at(sim_->viewpoint()).speed;
    m.frame_ticks = timing.rate;
    const auto& l = assets_.layout;
    m.field_width = l.star_field_w, m.field_height = l.star_field_h;
    if (sim_->viewpoint() == 0)
        stars_.step(*assets_.math, rng_, assets_.star_tables, m, l.window.w - 1, l.window.h - 1);
    else
        missile_stars_.step(*assets_.math, rng_, assets_.star_tables, m, l.space.width - 1,
                            view_height() - 1);
    turned_yaw_ = turned_pitch_ = turned_roll_ = 0;
    move_dust(glide);
}

// The sky and the dust of the layout, if it has them: scattered once from seeds of their own (the
// fight's generator is not used, so that the fights are as they were), with the colours they draw
// in.
void combat_screen::setup_sky() {
    const auto& l = assets_.layout;
    const auto resolve = [&](const layer_colours& own,
                             std::array<std::uint8_t, layer_colours::most>& to, int& count) {
        if (own.count > 0) {
            to = own.entries, count = own.count;
            return;
        }
        count = static_cast<int>(assets_.star_tables.colours.size());
        for (int i = 0; i < count; ++i)
            to[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(
                assets_.star_tables.colours[static_cast<std::size_t>(i)] & 0xFF);
    };
    resolve(l.sky.colours, sky_entries_, sky_entry_count_);
    if (l.dust.colours.count > 0)
        resolve(l.dust.colours, dust_entries_, dust_entry_count_);
    else
        dust_entries_ = sky_entries_, dust_entry_count_ = sky_entry_count_;
    if (l.sky.stars > 0)
        sky_.scatter({l.sky.stars, l.sky.seed, l.sky.bright, l.sky.band, sky_entry_count_});
    if (l.dust.count > 0)
        dust_.scatter({l.dust.count, l.sky.seed + 1, l.dust.box, l.dust.near, l.dust.trail,
                       dust_entry_count_});
}

// The dust goes by as the eye of the view moves: by how far its object has gone since the last
// frame (the spindrive moves it the faster, in step with the streaks). Where the ship goes by
// without its object moving (`glide`: the pass-by and the way in from the drive), the dust goes by
// the distance the speed would have taken it along the heading.
void combat_screen::move_dust(bool glide) {
    if (sim_->wide())
        return move_dust_wide(glide);
    const auto& l = assets_.layout;
    if (l.dust.count <= 0)
        return;
    const auto eye = dos_world().eye_of(dos_world().viewpoint);
    const std::array<int, 3> now{eye.x, eye.y, eye.z};
    if (dust_eye_ == dos_world().viewpoint) {
        int pace = 100;
        if (l.streak_light > l.streak_sublight && l.dust.drive_speed > 100) {
            const int ramp = std::clamp(streak_percent() - l.streak_sublight, 0,
                                        l.streak_light - l.streak_sublight);
            pace += (l.dust.drive_speed - 100) * ramp / (l.streak_light - l.streak_sublight);
        }
        // (The positions are 16 bits and come round: the difference is taken in 16 bits.)
        std::array<int, 3> glided{};
        if (glide && dos_world().viewpoint == 0) {
            using M = flight::flight_math;
            const auto& own = dos_world().objects[0];
            const auto step =
                static_cast<std::int16_t>(static_cast<std::uint16_t>(static_cast<std::int16_t>(
                                              own.speed * ticks_per_frame)) >>
                                          5);
            const auto level = M::mul(step, assets_.math->cos(own.pitch));
            glided = {M::mul(level, assets_.math->sin(own.heading)),
                      M::mul(level, assets_.math->cos(own.heading)),
                      M::mul(step, assets_.math->sin(own.pitch))};
        }
        const auto moved = [&](std::size_t k) {
            return (static_cast<std::int16_t>(now[k] - dust_at_[k]) + glided[k]) * pace / 100;
        };
        auto& dust = dos_world().viewpoint == 0 ? dust_ : missile_dust_;
        dust.advance(moved(0), moved(1), moved(2));
    }
    dust_eye_ = dos_world().viewpoint, dust_at_ = now;
}

// The sky and the dust as seen from `look`, through the camera the ships are drawn through.
void combat_screen::draw_sky(const flight::attitude& look, flight::dust& dust, int left, int top,
                             int w, int h, int focal) {
    // (Where the renderer keeps the world's brushes, the sky and the dust are told as strokes as
    // well: what is drawn before them in the view is under them, what is drawn after over them.)
    if (brushes_kept_)
        compositor_.begin_world(left, top, w, h);
    if (sim_->wide())
        draw_sky_wide(look, dust, left, top, w, h, focal);
    else
        draw_sky_original(look, dust, left, top, w, h, focal);
    compositor_.end_world();
}

void combat_screen::draw_sky_original(const flight::attitude& look, flight::dust& dust, int left,
                                      int top, int w, int h, int focal) {
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    const auto camera =
        flight::matrix_from_angles(*assets_.math, look.heading, neg(look.pitch), neg(look.roll));
    const auto& l = assets_.layout;
    if (sky_on()) {
        sky_marks_.clear();
        sky_.project(camera, focal, sky_marks_, nullptr, l.square_models);
        // (The share of the push that is drawn, of the stretch the layout gives a star.)
        compositor_.sky_stars(sky_marks_, std::span(sky_entries_).first(sky_entry_count_), left,
                              top, w, h, std::max(0, streak_percent()) * l.sky.stretch);
    }
    if (dust.size() > 0) {
        dust_specks_.clear();
        dust.project(camera, focal, dust_specks_, l.square_models);
        compositor_.dust_specks(dust_specks_, std::span(dust_entries_).first(dust_entry_count_),
                                left, top, w, h);
    }
}

// Where the layout gives the sky's and the dust's colours as values, they are put in their entries.
void combat_screen::apply_sky_colours(render::renderer& r) const {
    wide_view_.apply_sky_colours(r);
}

bool combat_screen::is_enemy_ship(const combat::sim_object& o) const {
    // Ships, fighters and carriers of the enemy species (kinds 3 to 6), not the parts riding on them.
    return o.category >= 3 && o.category <= 6 && (o.owner & 0x7F) == assets_.species->number();
}

std::string combat_screen::target_text() const {
    if (target_ < 0)
        return "NOTHING TARGETED";
    // (From the ship's eye: the cue is for the view it is read in.)
    const auto a = sim_->aim_from_eye(0, target_);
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
    const bool held = sim_->target_held(traits, species);
    target_ = sim_->next_target(target_, traits, species);
    if (target_ >= 0 && sim_->at(target_).state() == 0)
        target_ = -1;
    // A new target is first seen from behind; below the most detail, from one side or the other in turn.
    if (!held && target_ >= 0)
        target_spin_ = detail() == 3 ? 0x8000 : static_cast<std::int16_t>(target_spin_) < 1 ? 0x6000 : 0xA000;
}

int* combat_screen::spares_of(int item) {
    auto* const ship = ship_.declared();
    if (!ship || item < 0 || static_cast<std::size_t>(item) >= ship->spares.size())
        return nullptr;
    return &ship->spares[static_cast<std::size_t>(item)];
}

int combat_screen::carried_craft() const {
    // (The items' spares and, for any kind that is served by the one store, that store.)
    const auto* const ship = ship_.declared();
    return combat::craft_aboard(
        ship ? std::span<const int>(ship->spares) : std::span<const int>(), assets_.launch_items,
        assets_.weapons ? assets_.weapons->count : combat::weapon_stats::types, missiles_);
}

void combat_screen::take_aboard(int type, int count) {
    const int item = type >= 0 && type < combat::weapon_stats::types
                         ? assets_.launch_items[static_cast<std::size_t>(type)]
                         : -1;
    if (int* const spares = spares_of(item))
        *spares += count;
    else
        missiles_ += count;
}

void combat_screen::launch(int type) {
    const int item = assets_.launch_items[static_cast<std::size_t>(type)];
    int* const spares = spares_of(item);
    // (A kind that is an item of the ship is limited by what the ship holds of it; the others by
    // the one store.)
    if (spares ? *spares <= 0 : missiles_ <= 0)
        return;
    if (!sim_->weapon_chosen(type))
        return;
    if (type == 1 && target_ < 0)
        return; // a homing missile needs something to follow
    if (const int made = sim_->launch_missile(type, target_); made >= 0) {
        if (spares)
            --*spares;
        else
            --missiles_;
        // A kamikaze or a fighter is flown by the pilot from the moment it leaves.
        if (sim_->at(made).kind == 0)
            fly_missile(made);
        note_cinematic_event(cinematic_event::launch);
        if (assets_.on_craft)
            assets_.on_craft(true, type, made);
    }
}

void combat_screen::track_forward_view() {
    // (Drawing only: the frame the forward view came on at is read by the label's fade and by nothing else.)
    if (!sim_->wide())
        return;
    const bool forward =
        view_label_for(assets_.view_words, assets_.layout, sim_->viewpoint(), window_now_).dim;
    if (!forward) {
        fore_since_ = -1;
    } else if (fore_since_ < 0 || window_now_ != fore_window_) {
        // (Each switch to the forward view starts its time anew, a press of the window key from the eye's own view too.)
        fore_since_ = frames_;
        fore_window_ = window_now_;
    }
}

void combat_screen::count_time_covered(const screen_context& ctx, bool from_pause) {
    const std::uint64_t last = std::exchange(last_tick_, ctx.tick);
    // (Time that went by with something else on top, a page or the pause: the frame that was being
    // shown has gone by, and the views draw the fight as it stands until the next frame begins.)
    if (last != 0 && ctx.tick > last + 1)
        cinematic_covered_ = true; // (the camera takes what the ship does next as new)
    // (The ticks between two updates were run by what was over this cockpit; none were with no count of them.)
    if (last == 0 || from_pause || ctx.tick <= last + 1 || !(warp_meeting_ || open_meeting_))
        return;
    // The frames the clock would have run in those ticks: the clock that `run_clock` keeps, carried on.
    int frames = 0;
    for (std::uint64_t t = last + 1; t < ctx.tick; ++t) {
        if (++clock_skip_ >= ticks_per_skip)
            clock_skip_ = 0;
        else if (++frame_clock_ >= ticks_per_frame) {
            frame_clock_ = 0;
            ++frames;
        }
    }
    if (warp_meeting_) {
        warning_frames_ += frames;
        drive_left_ -= frames;
    } else {
        open_start_ -= frames;
    }
}

screen_action combat_screen::update(screen_context& ctx) {
    cinematic_stepped_ = false;
    count_time_covered(ctx, paused_ != nullptr);
    tell_of_hostilities();
    take_stars();
    sync_window();
    track_forward_view();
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
    if (std::exchange(drive_falls_, false) && ctx.has_cue(cues::drive_spin_down))
        ctx.play(cues::drive_spin_down);
    if (drive_left_ > 0)
        hum_the_drive(ctx);
    const bool humming = drive_hum_begun_;
    auto action = step(ctx);
    outside_clock_.step(outside_tick_); // (after the frame of this tick, if one ran)
    tell_of_hostilities();
    // The rush's end, or its being left, is the hum's end; its fall is heard after what was playing
    // has been stopped. (A page opened over the cockpit leaves the ship in the drive.)
    const bool covering = action.what == screen_action::kind::push;
    const bool left = action.what != screen_action::kind::none && !covering;
    const bool fall = humming && (drive_left_ <= 0 || left) && end_drive_hum(ctx);
    // (The pause stops every sound as it opens: the hum is begun again under it.)
    if (covering && humming && drive_left_ > 0)
        hum_the_drive(ctx);
    // Leaving the cockpit leaves its sounds behind.
    if (action.what != screen_action::kind::none && action.what != screen_action::kind::push)
        ctx.play(cues::stop);
    if (fall)
        ctx.play(cues::drive_spin_down);
    // (A screen that stays on top is drawn next: the original draws each frame as it is run.)
    if (action.what == screen_action::kind::none) {
        // A cinematic view ends where what is flown has changed (a craft launched, lost or
        // recalled) or something has taken the cockpit over, or the player has turned the views off
        // (the Settings over the view); the ship breaking up is watched from where the camera
        // stood.
        if (cinematic_now_ >= 0 && !exploding() &&
            (cinematic_blocked() || sim_->viewpoint() != cinematic_viewer_ ||
             !cinematic_possible()))
            end_cinematic();
        answer_cinematic_events();
        if (!std::exchange(cinematic_fresh_, false))
            step_cinematic();
        if (shot_over())
            end_automatic();
        // (The banner's time is counted in the ticks the cockpit runs: a page over it, or the
        // pause, stops it.)
        view_banner_.step();
        settle_view();
    } else {
        // (An event noted in a tick that opens a page or leaves the cockpit is not shown when the
        // page closes: what is not shown is not kept.)
        cinematic_notes_.clear();
    }
    return action;
}

screen_action combat_screen::step(screen_context& ctx) {
    if (dying_ >= 0)
        return death_step(ctx);
    // (The save key in the drive, going into it or coming out of it takes no dialog: it says why.
    // A key in the passage by a world ends the passage.)
    if (passing_ == 0)
        refuse_save_underway(ctx);
    if (!drive_hits_.empty())
        return drive_hit_step(ctx);
    if (warning_)
        return warning_step(ctx);
    if (meeting_ && coming_in_ > 0) {
        // (The ship is dropping out of the drive into the meeting: it takes no orders until it is
        // out.)
        run_clock(ctx);
        return screen_action::none();
    }
    if (meeting_)
        return meeting_step(ctx);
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
            drive_goes_on_ ? coming_in_speed
                           : std::min(coming_in_speed, 10 + 7 * (assets_.drive_frames - drive_left_)));
        // (The drive is not the engines: in a fight with thrust its top speed goes with it, or the
        // engines would hold the ship to theirs and the stars' streaks would shorten past it.)
        if (sim_->wide() && sim_->wide()->world_ref().numbers().thrust_accel > 0)
            sim_->set_top_speed(0, std::max<std::int32_t>(sim_->at(0).top_speed, throttle_.target));
        sim_->set_speed(0, throttle_.target);
        run_clock(ctx);
        drive_left_ -= frames_ - before;
        if (drive_left_ <= 0) {
            palette_.restore(ctx.renderer);
            if (assets_.after_drive)
                if (auto next = assets_.after_drive()) {
                    // The way in goes on from the rush: the same stars, still streaming. (So
                    // does a warning of a fleet near, given as the ship stays in the drive.)
                    if (auto* there = dynamic_cast<combat_screen*>(next.get());
                        there && (there->coming_in() || there->warning())) {
                        there->stars_ = stars_;
                        drive_hands_on_ = true; // (the way in plays the fall)
                    } else if (there && there->meeting_open()) {
                        there->stars_ = stars_; // (an open meeting has no fall: the ship is at once its own)
                    }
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
                sim_->set_speed(0, 0);
                view_sound(); // (the flight begins)
            }
            if (arrival_updates_ >= open_at && arrival_updates_ < settled_at) {
                const int ticks = static_cast<int>((arrival_updates_ - open_at) * 182065LL / 700000);
                const int speed = ticks < 40 ? 150 : std::max(0, 150 - 10 * (ticks - 39));
                throttle_.target = static_cast<std::int16_t>(speed);
                sim_->set_speed(0, static_cast<std::int16_t>(speed));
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
    // A look-only view does not hear the flying and fighting keys; a shot that came by itself ends
    // at the first of them, which acts.
    if (cinematic_looks_only())
        silence_flying(asked);
    else if (flying_order(asked))
        note_flying();
    using choice = assets::pause_request::choice;
    const auto chosen = std::exchange(chosen_, choice::none);
    asked.save_game = asked.save_game || chosen == choice::save;
    asked.load_game = asked.load_game || chosen == choice::load;
    if (open_meeting_)
        if (auto led_on = open_meeting_step(ctx, asked))
            return std::move(*led_on);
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
        } else if (const int pod = sim_->launch_pod(); pod >= 0) {
            pod_ = pod;
            fly_missile(pod);
        }
    }
    if (assets_.on_file_dialog && (asked.save_game || asked.load_game) && pod_phase_ < 0) {
        if (save_refused()) {
            // (Not while there is a battle: a cockpit near ships that have not turned on the player may.)
            banner_ = assets_.no_save_in_battle;
            banner_clock_ = banner_seconds * 15;
        } else if (asked.save_game && assets_.save_at_rest_only &&
                   (underway() || craft_out() || hull_gone())) {
            // (A game that says where it may be saved does not save in the drive, nor while a craft
            // or a probe it has sent out is out: the save would keep the craft spent.)
            banner_ = !assets_.not_saved_here.empty() ? assets_.not_saved_here
                                                      : assets_.no_save_in_battle;
            banner_clock_ = banner_seconds * 15;
        } else if (auto dialog = assets_.on_file_dialog(asked.save_game, loaded_, *this)) {
            return open_over(std::move(dialog));
        } else if (asked.save_game && !assets_.not_saved_here.empty()) {
            // (A game that does not let the cockpit be saved at says so.)
            banner_ = assets_.not_saved_here;
            banner_clock_ = banner_seconds * 15;
        }
    }
    if (asked.status_page && !practice_ && assets_.on_status && pod_phase_ < 0 &&
        sim_->viewpoint() == 0)
        if (auto page = assets_.on_status())
            return open_over(std::move(page));
    if (asked.engine_room && (!practice_ || assets_.room_in_practice) && assets_.on_engine_room &&
        pod_phase_ < 0 && sim_->viewpoint() < 2 && !hull_gone()) {
        // (A tug with no hull left, behind a pod that has got away, has no room to go to: nothing
        // of it is to be kept.)
        if (auto room = assets_.on_engine_room(*ship_)) {
            palette_.restore(ctx.renderer);
            ctx.play(cues::engine_room);
            back_from_room_ = true;
            return open_over(std::move(room));
        }
    }
    if (asked.probe && !practice_ && pod_phase_ < 0 && sim_->viewpoint() == 0) {
        // (A game that counts its probes launches one only while the ship holds one, and spends
        // it.)
        int* const buoys = spares_of(assets_.probe_item);
        const bool free = assets_.probe_free && assets_.probe_free();
        const bool none = !free && buoys && *buoys <= 0;
        if (none && !assets_.probe_none.empty() && !ends_with_banner_) {
            banner_ = assets_.probe_none;
            banner_clock_ = 3 * 15;
        }
        if (!none && sim_->launch_probe() >= 0) {
            probe_flying_ = true;
            if (buoys && !free)
                --*buoys;
            if (!assets_.probe_launched.empty()) {
                banner_ = assets_.probe_launched;
                banner_clock_ = banner_seconds * 15;
            }
        }
    }
    if (asked.hail && assets_.hail_by_radio && !practice_ && pod_phase_ < 0 && sim_->viewpoint() == 0 &&
        !probe_next_ && !probe_chart_) {
        // (Hailing is by radio and costs nothing: the talk of the system the ship is at, as a probe that finds one
        // would open it, and where no one answers the line says so. A fight that has begun is not talked to.)
        if (assets_.probe_system && sim_->status().phase == 0)
            probe_next_ = assets_.probe_system();
        const auto& reply = assets_.hail_reply ? assets_.hail_reply : assets_.probe_reply;
        if (!probe_next_ && reply)
            if (auto line = reply(); !line.empty()) {
                banner_ = std::move(line);
                banner_clock_ = banner_seconds * 15;
            }
    }
    if ((asked.spindrive && assets_.on_spindrive) || (asked.emergency_spindrive && assets_.on_emergency)) {
        // The plain spindrive and the emergency one (the refusals are the same; the plain one is also refused while
        // the enemy is fighting).
        const bool emergency = asked.emergency_spindrive;
        if (drive_trap_springs())
            return screen_action::none();
        auto refusal =
            assets_.emergency_refusal ? assets_.emergency_refusal(*ship_) : std::string();
        if (refusal.empty() && !emergency && sim_->status().phase == 2)
            refusal = assets_.spindrive_in_fight;
        if (!refusal.empty()) {
            banner_ = refusal;
            banner_clock_ = banner_seconds * 15;
        } else {
            palette_.restore(ctx.renderer);
            hold_end_told(emergency);
            end_fight();
            auto next = emergency ? assets_.on_emergency(sim_->status().phase == 2, *ship_,
                                                         missiles_, rng_, *this)
                                  : assets_.on_spindrive(*ship_, missiles_);
            hold_end_told(false);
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
        hold_end_told(emergency);
        end_fight();
        auto next = emergency ? assets_.on_emergency(sim_->status().phase == 2, *ship_, missiles_,
                                                     rng_, *this)
                              : assets_.on_spindrive(*ship_, missiles_);
        hold_end_told(false);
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
        auto nav = assets_.on_navigate(*ship_, sim_->status().phase == 2, save_refused(), false);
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
            if (assets_.after_end && !practice_)
                if (auto next = assets_.after_end())
                    return screen_action::replace(std::move(next));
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
            // (The fight is over as its end is told, as `end_fight` has it.)
            fight_done_ = true;
            assets_.on_pod();
            if (assets_.after_pod)
                if (auto next = assets_.after_pod())
                    return screen_action::replace(std::move(next));
            return screen_action::pop();
        }
        return screen_action::none();
    }
    const int flown = sim_->viewpoint();
    auto& throttle = flown != 0 ? missile_throttle_ : throttle_;
    {
        auto moves = controls_->fly(ctx.input, situation());
        if (cinematic_looks_only())
            moves = {};
        else if (moves.faster != controls::throttle_move::none ||
                 moves.slower != controls::throttle_move::none)
            note_flying();
        flight::space_object engines;
        engines.top_speed = static_cast<std::int16_t>(sim_->at(flown).top_speed);
        // (A fight with a pace has its speeds that much higher: a step of the throttle too.)
        const int step =
            combat::at_pace(flight::throttle::key_step, assets_.world_numbers.pace_percent);
        if (moves.faster == controls::throttle_move::all_the_way)
            throttle.full(engines);
        else if (moves.faster == controls::throttle_move::step)
            throttle.faster(engines, step);
        if (moves.slower == controls::throttle_move::all_the_way)
            throttle.target = 0;
        else if (moves.slower == controls::throttle_move::step)
            throttle.slower(step);
        if (asked.next_cinematic)
            next_cinematic();
        // (Space and V leave a cinematic view, and then do what they always do.)
        if (asked.next_view) {
            end_cinematic();
            next_view();
        }
        if (asked.next_window) {
            end_cinematic();
            next_window();
        }
        if (flown >= 2 && asked.match_speed) {
            // As fast as what is in the sights, but no faster than the craft can go.
            if (const auto s = sim_->in_sight(flown); s.index != 0)
                missile_throttle_.target =
                    static_cast<std::int16_t>(sim_->matching_speed(flown, s.index));
        }
        // Giving the missile up: it is gone, and goes back in the store.
        if (flown >= 2 && asked.return_chassis) {
            const int type = sim_->at(flown).launch_type;
            if (const int recalled = sim_->recall(flown); recalled != 0) {
                // (A fight with a recall flies the craft into its bay instead, which takes it
                // aboard there; the key again gives it back.)
                const bool on = recalled == 1;
                banner_ = on ? (!assets_.recall_on.empty() ? assets_.recall_on : "Craft recalled")
                          : !assets_.recall_off.empty() ? assets_.recall_off
                                                        : "Recall cancelled";
                banner_clock_ = 3 * 15;
                if (!on)
                    missile_throttle_.target = static_cast<std::int16_t>(sim_->at(flown).speed);
            } else if (sim_->give_up(flown)) {
                take_aboard(type, 1);
            }
        }
        if (asked.go_to_origin)
            go_to_origin();
        if (asked.lower_detail)
            step_detail();
        if (asked.toggle_airplane)
            *assets_.airplane_control = !*assets_.airplane_control;
        // The attitude hold (only a fight in the wide world with a hold in its numbers has one to
        // switch).
        if (asked.toggle_hold)
            if (const auto* const wide = sim_->wide();
                wide && wide->world_ref().numbers().hold_torque > 0) {
                hold_on_ = !hold_on_;
                const auto& words = hold_on_ ? assets_.hold_on : assets_.hold_off;
                banner_ = !words.empty() ? words
                          : hold_on_     ? "Attitude hold on"
                                         : "Attitude hold off";
                banner_clock_ = 3 * 15;
            }
        // The flight assist (a fight in the wide world with thrust in its numbers has it).
        if (asked.toggle_assist)
            if (thrust_fight()) {
                assist_on_ = !assist_on_;
                const auto& words = assist_on_ ? assets_.assist_on : assets_.assist_off;
                banner_ = !words.empty() ? words
                          : assist_on_   ? "Flight assist on"
                                         : "Flight assist off";
                banner_clock_ = 3 * 15;
            }
        if ((asked.lower_detail || asked.toggle_airplane) && assets_.on_toggle)
            assets_.on_toggle();
    }
    // The thrusters' dial: its needle rises with their use at once and eases back after a release.
    {
        const auto* const wide = sim_->wide();
        const int use = wide ? wide->world_ref().thruster_use() : 0;
        thrust_needle_ = std::max(use, thrust_needle_ - thrust_needle_fall);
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
        if (sim_->weapon_chosen(3))
            sim_->fire_main_gun(ship_->main_gun_damage());
        fire_clock_ = fire_delay_ = ship_->main_gun_delay();
    }
    // (Whatever is flown, a shot is a shot at them: a species that will not be fought is asked first.)
    if (firing && flown != 0 && sim_->weapon_chosen(3) && blaster_clock_ == 0) {
        blaster_clock_ = assets_.numbers.blaster_delay;
        if (flown == 1) {
            fire_turret();
        } else {
            // A craft with blasters (a fighter) fires them in bursts the charge allows.
            const auto craft = sim_->at(flown);
            if (craft.weapons != 0 && blaster_charge_ > assets_.numbers.blaster_least) {
                blaster_charge_ -= assets_.numbers.blaster_cost;
                sim_->fire_blasters(
                    flown, craft.weapons,
                    std::min<int>(sim_->in_sight(flown).reach, assets_.numbers.bolt_range));
            }
        }
    }
    {
        if (asked.jettison)
            sim_->surrender();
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
        // how many are in flight. A game's numbers may let the guided missile go from the turret
        // too; it follows its target and the view stays the turret's.)
        if (flown == 0 && asked.kamikaze)
            launch(0);
        if ((flown == 0 || (flown == 1 && assets_.numbers.turret_guided_launch != 0)) &&
            asked.guided_missile)
            launch(1);
        if (flown == 0 && asked.fighter)
            launch(2);
    }
    run_clock(ctx);
    return screen_action::none();
}

void combat_screen::run_clock(screen_context& ctx) {
    // (The clock of the views from outside counts the ticks of the fight's clock, not the game's:
    // a tick in which the fight's clock stands (a warning, a meeting, a blow in the drive, a page
    // over the cockpit) moves nothing, and the frames after it come as they would have.)
    ++outside_tick_;
    // The game's clock misses one simulation tick in seven.
    if (++clock_skip_ >= ticks_per_skip)
        clock_skip_ = 0;
    else if (++frame_clock_ >= ticks_per_frame) {
        frame_clock_ = 0;
        note_frame_begins();
        frame();
        note_frame_ran();
    }
    play_waiting(ctx);
}

void combat_screen::note_frame_begins() {
    // (Where the bodies stand as the frame begins: the views from outside, and the view flown
    // from in a picture between the ticks, draw them on from there until the next frame, a frame
    // late.)
    if (sim_->wide())
        smoothed_.keep(sim_->wide()->world_ref());
}

void combat_screen::note_frame_ran() {
    // (The frame the world now stands at, on the render clock.)
    if (sim_->wide())
        outside_clock_.frame_ran(smoothed_.frames(), outside_tick_);
}

bool combat_screen::world_on_clock() const {
    return sim_->wide() && dying_ < 0 && !exploding() && !smoothed_.empty() &&
           outside_clock_.ready();
}

bool combat_screen::moves_between_ticks() const {
    return cinematic_now_ >= 0 || world_on_clock();
}

std::optional<render_clock::place>
combat_screen::flown_view_place(const screen_context& ctx) const {
    // (Only a live picture between the ticks; one of a screen not updated in the game's last tick,
    // under a page or the first after it, is drawn at the clock's last reading, where the last
    // picture before the page left it and the next after it goes on from: never as the fight
    // stands, which is a frame and a tick ahead of the clock.)
    if (ctx.sub_tick >= render_clock::one || !world_on_clock())
        return std::nullopt;
    return outside_place(picture_part(ctx));
}

std::optional<combat::wide::vec> combat_screen::drawn_in_picture(int index,
                                                                 const screen_context& ctx) const {
    if (!sim_->wide() || index < 0 || index >= sim_->wide()->world_ref().count)
        return std::nullopt;
    const auto& b = sim_->wide()->world_ref().bodies[static_cast<std::size_t>(index)];
    const auto when = cinematic_now_ >= 0 ? std::optional(outside_place(picture_part(ctx)))
                                          : flown_view_place(ctx);
    if (when)
        if (const auto shown = smoothed_.blend(static_cast<std::size_t>(index), b, *when))
            return shown->at;
    return b.at;
}

std::int32_t combat_screen::picture_part(const screen_context& ctx) const {
    return ctx.tick == last_tick_ ? std::clamp<std::int32_t>(ctx.sub_tick, 0, render_clock::one)
                                  : static_cast<std::int32_t>(render_clock::one);
}

render_clock::place combat_screen::outside_place(std::int32_t part) const {
    // (Before the clock has a reading, the world as it stands.)
    if (!outside_clock_.ready())
        return {smoothed_.frames() - 1, smoothed_.frames(), static_cast<std::int32_t>(render_clock::one)};
    return outside_clock_.at(outside_clock_.between(part));
}

std::optional<combat::wide::vec> combat_screen::drawn_at(int index, std::int32_t part) const {
    if (!sim_->wide() || index < 0 || index >= sim_->wide()->world_ref().count)
        return std::nullopt;
    const auto& b = sim_->wide()->world_ref().bodies[static_cast<std::size_t>(index)];
    if (cinematic_now_ >= 0 || (part < render_clock::one && world_on_clock()))
        if (const auto shown =
                smoothed_.blend(static_cast<std::size_t>(index), b, outside_place(part)))
            return shown->at;
    return b.at;
}

std::optional<combat::wide::mat> combat_screen::drawn_attitude(int index, std::int32_t part) const {
    if (!sim_->wide() || index < 0 || index >= sim_->wide()->world_ref().count)
        return std::nullopt;
    const auto& b = sim_->wide()->world_ref().bodies[static_cast<std::size_t>(index)];
    if (cinematic_now_ >= 0 || (part < render_clock::one && world_on_clock()))
        if (const auto shown =
                smoothed_.blend(static_cast<std::size_t>(index), b, outside_place(part)))
            return shown->facing;
    return b.facing;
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
    draw_sight(r, {}, mx, my, sight_shows_box(sim_->in_sight(eye).gap, range, unseen), frames_,
               assets_.layout.sight_colour);
}

void combat_screen::refresh_lights() {
    // Each fitted item has a light on the panels: dark when nothing is fitted there, dim when it is
    // fitted but not working, bright when it works, and another colour once it has been hit. A
    // light is painted by replacing the colour it has now. The ship says which socket each light
    // shows.
    if (panel_.empty())
        return;
    const int driven = ship_->light_count(assets_.lights.size());
    for (int light = 0; light < driven; ++light) {
        const auto shown = ship_->light_at(light);
        const int state = shown.state;
        const std::uint8_t colour = state == 0   ? assets_.light_colours[0]
                                    : state == 1 ? assets_.light_colours[shown.item == 0 ? 1 : 2]
                                                 : assets_.light_colours[3];
        const auto& rect = assets_.lights[static_cast<std::size_t>(light)];
        if (assets_.layout.lights.fill) {
            // (A light whose place is filled is painted whole each time: it has no cells to find.)
            compositor_.fill_light(panel_, rect.x, rect.y, rect.w, rect.h, colour);
            continue;
        }
        auto& now = light_now_[static_cast<std::size_t>(light)];
        if (state == now)
            continue;
        compositor_.paint_light(panel_, rect.x, rect.y, rect.w, rect.h, now, colour);
        now = colour;
    }
}

void combat_screen::draw_target_model() {
    draw_target_model_into(compositor_.picture().data(), compositor_.width());
}

std::optional<shown_target> combat_screen::target_shown() {
    if (target_ < 0)
        return std::nullopt;
    if (still_target_)
        return *still_target_;
    if (sim_->wide())
        return shown_target_wide(false);
    combat::world copy = dos_world(); // (not settled yet: shown without changing the target)
    return show_target(copy, target_, target_spin_);
}

void combat_screen::draw_target_model_into(std::uint8_t* pixels, int stride) {
    const auto now = target_shown();
    if (!now)
        return;
    const shown_target& shown = *now;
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
    present::paint_target target{pixels, stride};
    use_mesh_layer(target, false);
    target_painter_->begin(target_view_, target);
    target_painter_->draw(model);
    target_painter_->end();
}

void combat_screen::draw_target_hull(render::renderer& r) {
    if (target_ < 0)
        return;
    const auto o = sim_->at(target_);
    draw_hull_bar(r, o.hull, o.damage_taken, assets_.layout.hull_bar);
}

void combat_screen::draw_radar(render::renderer& r, int eye, int x0, int y0, bool in_cockpit,
                               int across, int down) {
    // The marks go on the field under the view: a pixel or a line at a time. Where the cockpit's
    // field is larger than the drawing (`radar_field`), a mark is a block of the pixels it covers
    // (the blocks tile the field) and a line runs between the middles of the blocks of its ends.
    class field final : public flight::radar_canvas {
    public:
        field(render::renderer& target, int x0, int y0, int drawn_w, int drawn_h, int w, int h)
            : r_(target), drawn_w_(drawn_w), drawn_h_(drawn_h), w_(w), h_(h) {
            view_.origin_x = x0, view_.origin_y = y0;
            view_.max_x = w - 1, view_.max_y = h - 1;
        }
        void plot(int x, int y, int colour) override {
            const render::pen op{static_cast<render::color_index>(colour),
                                 render::color_op::replace};
            if (!scaled()) {
                r_.plot(view_, op, x, y);
                return;
            }
            const int left = across(x), right = across(x + 1) - 1, top = down(y),
                      bottom = down(y + 1) - 1;
            for (int j = top; j <= std::max(top, bottom); ++j)
                for (int i = left; i <= std::max(left, right); ++i)
                    r_.plot(view_, op, i, j);
        }
        void line(int x0, int y0, int x1, int y1, int colour) override {
            const render::pen op{static_cast<render::color_index>(colour),
                                 render::color_op::replace};
            if (!scaled()) {
                r_.line(view_, op, x0, y0, x1, y1);
                return;
            }
            r_.line(view_, op, middle_across(x0), middle_down(y0), middle_across(x1),
                    middle_down(y1));
        }

    private:
        bool scaled() const { return drawn_w_ != w_ || drawn_h_ != h_; }
        /// The first column and row of the block of the drawing's column or row `n` (which may
        /// lie outside the drawing: it is clipped to the field as it is unscaled).
        int across(int n) const { return floor_div(n * w_, drawn_w_); }
        int down(int n) const { return floor_div(n * h_, drawn_h_); }
        int middle_across(int n) const { return floor_div((2 * n + 1) * w_, 2 * drawn_w_); }
        int middle_down(int n) const { return floor_div((2 * n + 1) * h_, 2 * drawn_h_); }
        static int floor_div(int a, int b) {
            return a / b - ((a % b != 0) && ((a < 0) != (b < 0)));
        }
        render::renderer& r_;
        render::view view_;
        int drawn_w_, drawn_h_, w_, h_;
    } canvas(r, x0, y0, radar_.field_width(), radar_.field_height(),
             in_cockpit ? assets_.layout.radar.w : (across > 0 ? across : radar_.field_width()),
             in_cockpit ? assets_.layout.radar.h : (down > 0 ? down : radar_.field_height()));
    radar_.draw_rings(canvas);
    if (sim_->wide())
        return draw_radar_contacts_wide(canvas, eye);
    const auto me = dos_world().eye_of(eye);
    const auto camera = flight::matrix_from_angles(*dos_world().env().math, me.heading,
                                                   static_cast<std::uint16_t>(0 - me.pitch),
                                                   static_cast<std::uint16_t>(0 - me.roll));
    // (From a missile the ship itself is one of the marks.)
    for (int i = eye == 0 ? 1 : 0; i < dos_world().count; ++i) {
        const auto& o = dos_world().objects[static_cast<std::size_t>(i)];
        if (i == eye || o.state() == 0 || o.category == 7 || o.category == 0x80)
            continue;
        flight::radar::contact c;
        c.dx = w16(o.x - me.x), c.dy = w16(o.y - me.y), c.dz = w16(o.z - me.z);
        c.category = o.category;
        c.chosen = i == target_;
        radar_.draw_contact(canvas, *dos_world().env().math, camera, c);
    }
}

void combat_screen::draw_target_bracket(render::renderer& r, const render::view& window, int cx,
                                        int cy) {
    if (sim_->wide())
        return draw_target_bracket_wide(r, window, cx, cy);
    // A bracket on the chosen target, wherever the view puts it (clipped to the window).
    if (target_ < 0 || !assets_.bracket || !dos_world().env().math)
        return;
    const auto me = dos_world().eye_of(0);
    const auto& t = dos_world().objects[static_cast<std::size_t>(target_)];
    draw_bracket(r, window, *assets_.bracket, *dos_world().env().math, me.heading, me.pitch,
                 me.roll, w16(t.x - me.x), w16(t.y - me.y), w16(t.z - me.z), cx, cy, view_focal(),
                 assets_.layout.square_models);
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
    return assets_.cockpit && assets_.missile_panel && (sim_->viewpoint() != 0 || flash_clock_ > 0);
}

std::optional<combat_screen::scene_eye> combat_screen::eye_now() const {
    // (A cinematic view is of the whole screen, from the camera outside what is flown.)
    if (cinematic_now_ >= 0 && sim_->wide())
        return scene_eye{cinematic_viewer_,
                         cinematic_viewer_ == 0 ? &attitude_ : &missile_attitude_,
                         cinematic_window()};
    if (shows_missile_scene()) {
        // (While the escape pod makes its way home only the stars are in the view.)
        if (pod_phase_ >= 0 || sim_->viewpoint() == 0)
            return std::nullopt;
        const int view_h = view_height(), across = assets_.layout.space.width;
        return scene_eye{sim_->viewpoint(),
                         &missile_attitude_,
                         {0, 0, across - 1, view_h - 1, (across - 1) / 2, (view_h - 1) / 2,
                          focal_across(across)}};
    }
    // (In the meeting on a journey only the stars are in the view, unless the fleet is shown.)
    if (!ships_in_view())
        return std::nullopt;
    const auto window = scene_window();
    return scene_eye{0, &attitude_, {window.left, window.top, window.right, window.bottom}};
}

combat_screen::view_of_frame combat_screen::look_out(combat::world& world, const scene_eye& from, bool rays) {
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    view_of_frame view;
    view.eye = from.eye;
    view.seen =
        look_from(world, from.eye, false,
                  {assets_.species ? assets_.species->number() : -1, assets_.traits.view_tipped});
    const auto camera =
        flight::matrix_from_angles(*assets_.math, from.look->heading, neg(from.look->pitch), neg(from.look->roll));
    // (The last column and row of the view the shapes go over.)
    const int max_x = from.window.right - from.window.left, max_y = from.window.bottom - from.window.top;
    const bool square = assets_.layout.square_models;
    view.beams = beam_shapes(world, camera, from.eye, max_x, max_y, square);
    if (world.ray == combat::world::ray_struck)
        view.glare = true;
    else if (world.ray && rays)
        view.ray = ray_shape(
            world, camera, from.eye, *world.ray, max_x, max_y,
            [this](int n) { return int{rng_.below(static_cast<std::int16_t>(n))}; }, square);
    return view;
}

void combat_screen::settle_view() {
    if (const auto from = eye_now(); from && (view_stale_ || view_.eye != from->eye)) {
        view_ = sim_->wide() ? look_out_wide(*sim_->wide(), *from, true)
                             : look_out(dos_world(), *from, true);
        view_stale_ = false;
        view_from_copy_ = false;
        cinematic_moved_ = false;
    }
    if (shows_missile_scene() || !assets_.cockpit || target_ < 0)
        return;
    // (The fleet's ship that a meeting held in the drive shows turns at every detail: it is the one thing there.)
    if (detail() == 3 || warp_meeting_ || !still_target_) {
        still_target_ = sim_->wide() ? shown_target_wide(true)
                                     : show_target(dos_world(), target_, target_spin_);
        if (detail() < 3 && !warp_meeting_) {
            // (Drawn this once: without the flash of a hit, and its turn goes on by one frame's.)
            still_target_->lit = false;
            target_spin_ = static_cast<std::uint16_t>(target_spin_ + 0x80 * ticks_per_frame);
        }
    }
}

void combat_screen::use_mesh_layer(present::paint_target& target, bool fresh) {
    // A presentation that draws meshes has them drawn on a layer of the picture's pixels, which is
    // put over the cockpit's picture, under the sight and the displays: only what is drawn on the
    // cockpit's own picture has it. The view the pilot flies in starts the layer afresh; the
    // target's display, drawn after it, draws on the same one.
    const auto* const drawing = assets_.player.presentation;
    if (!drawing || !drawing->draws_meshes() || target.pixels != compositor_.picture().data())
        return;
    const int per_unit = std::max(1, drawing->pixels_per_unit(assets_.layout.space));
    const int width = assets_.layout.space.width * per_unit;
    const int height = assets_.layout.space.height * per_unit;
    if (fresh || !mesh_layer_ready_ || mesh_layer_.width() != width ||
        mesh_layer_.height() != height)
        mesh_layer_.start(width, height);
    target.rgba = mesh_layer_.pixels();
    target.width = width;
    target.height = height;
    target.per_unit = per_unit;
    target.layer = &mesh_layer_;
    mesh_layer_ready_ = true;
}

void combat_screen::draw_objects(int eye, const flight::attitude& look, const space3d::view_window& window) {
    draw_objects_into(compositor_.picture().data(), compositor_.width(), eye, look, window);
}

void combat_screen::draw_objects_into(std::uint8_t* pixels, int stride, int eye,
                                      const flight::attitude& look,
                                      const space3d::view_window& window) {
    if (sim_->wide())
        return draw_objects_wide_into(pixels, stride, eye, look, window);
    const auto& t = *assets_.player.trig;
    scene_view_.camera = view_of(t, look);
    const bool plain = detail() < 2;

    // (A screen drawn before its frame has been settled is shown from a copy of the world, without a ray.)
    view_of_frame unsettled;
    const bool settled = !view_stale_ && view_.eye == eye;
    if (!settled) {
        combat::world copy = dos_world();
        unsettled = look_out(copy, {eye, &look, window}, false);
    }
    const view_of_frame& view = settled ? view_ : unsettled;
    // (Coming out of the drive, everything is still that much further along the way in.)
    const int back = held_back();
    present::paint_target target{pixels, stride};
    use_mesh_layer(target, true);
    painter_->begin(scene_view_, target);
    for (auto item : view.seen) {
        item.y = w16(item.y + back);
        const auto& o = dos_world().objects[static_cast<std::size_t>(item.index)];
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
    keep_after_models(target);
    // The beams go over everything in view, and a ray on what is flown over them.
    const int max_x = window.right - window.left, max_y = window.bottom - window.top;
    const auto over = [&](std::uint8_t* on) {
        auto* corner = on + window.top * stride + window.left;
        for (const auto& beam : view.beams)
            fill_shape(corner, stride, max_x, max_y, beam);
        if (view.ray)
            fill_shape(corner, stride, max_x, max_y, *view.ray);
        if (view.glare)
            for (int y = 0; y <= max_y; ++y)
                std::fill_n(corner + y * stride, max_x + 1, assets_.layout.glare_colour);
    };
    over(pixels);
    if (after_models_kept_)
        over(after_models_turned_.data());
}

void combat_screen::keep_after_models(const present::paint_target& target) {
    // (Only on the cockpit's own picture, where the models went on the layer.)
    const auto* const drawing = assets_.player.presentation;
    after_models_kept_ = false;
    if (!drawing || !drawing->cockpit_over_meshes() || !target.layer ||
        target.pixels != compositor_.picture().data())
        return;
    const auto& picture = compositor_.picture();
    under_models_ = picture;
    after_models_turned_.resize(picture.size());
    for (std::size_t i = 0; i < picture.size(); ++i)
        after_models_turned_[i] = static_cast<std::uint8_t>(picture[i] ^ 0xFF);
    after_models_kept_ = true;
}

void combat_screen::split_after_models() {
    if (!after_models_kept_)
        return;
    auto& picture = compositor_.picture();
    after_models_.width = compositor_.width();
    after_models_.height = compositor_.height();
    after_models_.format = content::pixel_format::indexed8;
    after_models_.pixels.assign(picture.size(), 0);
    after_models_drawn_.assign(picture.size(), 0);
    for (std::size_t i = 0; i < picture.size(); ++i) {
        if (picture[i] != after_models_turned_[i])
            continue;
        after_models_drawn_[i] = 1;
        after_models_.pixels[i] = picture[i];
        picture[i] = under_models_[i];
    }
}

void combat_screen::lay_after_models(render::renderer& r) {
    if (!std::exchange(after_models_kept_, false))
        return;
    // Index 0 is clear in a picture drawn: what was drawn in it is laid on in runs of a pen.
    r.draw_sprite({}, 0, 0, after_models_);
    const int w = after_models_.width;
    for (int y = 0; y < after_models_.height; ++y)
        for (int x = 0; x < w;) {
            const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
            if (!after_models_drawn_[at + static_cast<std::size_t>(x)] ||
                after_models_.pixels[at + static_cast<std::size_t>(x)] != 0) {
                ++x;
                continue;
            }
            int end = x;
            while (end < w && after_models_drawn_[at + static_cast<std::size_t>(end)] &&
                   after_models_.pixels[at + static_cast<std::size_t>(end)] == 0)
                ++end;
            r.fill_rect({}, {0, render::color_op::replace}, {x, y, end - x, 1});
            x = end;
        }
}

void combat_screen::fly_missile(int index) {
    // The controls and the view go to the missile, which keeps the heading it was launched with
    // and goes on at its own speed.
    auto m = sim_->at(index);
    leave_turret();
    if (index == 1 && controls_->keeps_aim()) {
        controls_->take_turn(situation()); // (what was asked of the ship stays unmade)
        if (turret_aim_) {
            m.heading = turret_aim_->heading, m.pitch = turret_aim_->pitch, m.roll = turret_aim_->roll;
            sim_->face(index, m.heading, m.pitch, m.roll);
        }
    }
    sim_->set_viewpoint(index);
    system_name_clock_ = 0; // (a change of view takes the name down)
    missile_attitude_.heading = m.heading, missile_attitude_.pitch = m.pitch,
    missile_attitude_.roll = m.roll;
    missile_attitude_.orientation =
        flight::matrix_from_angles(*assets_.math, m.heading, m.pitch, m.roll);
    // (A craft still being pushed out of its bay has no speed yet: its throttle is at its own.)
    missile_throttle_.target = combat::flown_craft_throttle(m);
    fire_ready_ = false; // the fire key has to be let go and pressed again
    missile_stars_.scatter(rng_, assets_.star_tables, assets_.layout.space.width, view_height());
    if (assets_.layout.dust.count > 0) {
        // (The craft has dust of its own, from a seed that is not the fight's generator.)
        const auto& l = assets_.layout;
        missile_dust_.scatter({l.dust.count, l.sky.seed + 101 + dust_launches_++, l.dust.box,
                               l.dust.near, l.dust.trail, dust_entry_count_});
    }
    turned_yaw_ = turned_pitch_ = turned_roll_ = 0;
    view_sound();
}

void combat_screen::leave_missile(bool heard) {
    // Back to the ship, whose throttle is where its speed is.
    leave_turret();
    sim_->set_viewpoint(0);
    system_name_clock_ = 0;
    fire_ready_ = false;
    // (A ship flown by thrust keeps the throttle it had: with the assist off that is the engines'
    // setting, and the ship's speed along its nose is not it. A ship its fighter's mind has had
    // keeps it too: the speed it has is the mind's doing.)
    if (!std::exchange(tug_taken_, false) && (!thrust_fight() || assist_on_))
        throttle_.target = static_cast<std::int16_t>(sim_->at(0).speed);
    thrust_throttle_ = throttle_.target; // (the engines' note picks up from the throttle as it is)
    turned_yaw_ = turned_pitch_ = turned_roll_ = 0;
    if (heard)
        view_sound();
}

void combat_screen::next_window() {
    const int count = assets_.layout.window_count;
    if (!sim_->wide() || count <= 0 || sim_->viewpoint() != 0)
        return;
    window_now_ = (window_now_ + 1) % count;
    sync_window();
    // The view says which window it is at (unless the game has no words for it).
    if (const auto at = static_cast<std::size_t>(window_now_);
        at < assets_.window_views.size() && !assets_.window_views[at].empty()) {
        view_line_ = assets_.window_views[at];
        view_clock_ = view_line_frames;
    }
}

void combat_screen::sync_window() {
    if (!sim_->wide())
        return;
    const auto& l = assets_.layout;
    if (window_now_ < 0 || window_now_ >= l.window_count) {
        sim_->wide()->clear_view_window();
    } else {
        const auto& w = l.windows[static_cast<std::size_t>(window_now_)];
        combat::wide::view_window window;
        window.offset = {w.x, w.y, w.z};
        window.yaw = static_cast<std::uint16_t>(w.yaw);
        window.pitch = static_cast<std::uint16_t>(w.pitch);
        sim_->wide()->set_view_window(window);
    }
    // (The eye has jumped: the dust does not follow the jump, and what was seen is seen anew.)
    if (std::exchange(window_synced_, window_now_) != window_now_) {
        dust_eye_ = -1;
        view_from_copy_ = true;
    }
}

void combat_screen::leave_turret() {
    if (sim_->viewpoint() != 1)
        return;
    turret_aim_ = missile_attitude_;
    if (controls_->keeps_aim())
        controls_->take_turn(situation()); // (what was asked of the turret does not go to the next view)
}

void combat_screen::next_view() {
    // The blaster turret, then the craft in flight in turn, oldest first, then the ship again.
    const auto list = sim_->unguided();
    if (sim_->viewpoint() == 0) {
        fly_missile(1);
        return;
    }
    std::size_t next = 0;
    if (sim_->viewpoint() != 1) {
        const auto at = std::find(list.begin(), list.end(), sim_->viewpoint());
        next = at == list.end() ? list.size() : static_cast<std::size_t>(at - list.begin()) + 1;
    }
    if (next >= list.size())
        leave_missile();
    else
        fly_missile(list[next]);
}

// ---- the cinematic views ------------------------------------------------------------------

bool combat_screen::cinematic_possible() const {
    if (!assets_.cinematic || assets_.cinematic->views.empty() || !sim_->wide() || !assets_.cockpit)
        return false;
    return !assets_.cinematic_chosen ||
           assets_.cinematic_chosen->views != cinematic_choice::way::off;
}

bool combat_screen::cinematic_blocked() const {
    return !ships_in_view() || driving() || coming_in_ > 0 || passing_ > 0 || meeting_ ||
           warning_ || open_meeting_ || pod_phase_ >= 0 || flash_clock_ > 0 || surging_out() ||
           !drive_hits_.empty() ||
           (!assets_.arrival_banner.empty() && arrival_updates_ * 182065LL / 700000 < 111);
}

bool combat_screen::cinematic_fits(const cinematic_view& v) const {
    const int flown = sim_->viewpoint();
    if (flown == 0)
        return v.for_ != cinematic_for::craft;
    return flown >= 2 && v.for_ != cinematic_for::ship;
}

bool combat_screen::cinematic_mode_look(const cinematic_view& v) const {
    switch (v.mode) {
    case cinematic_mode::steer:
        return false;
    case cinematic_mode::look:
        return true;
    case cinematic_mode::player:
        break;
    }
    return !assets_.cinematic_chosen ||
           assets_.cinematic_chosen->views != cinematic_choice::way::steer;
}

std::vector<int> combat_screen::cinematic_cycle() const {
    std::vector<int> out;
    if (!cinematic_possible())
        return out;
    for (std::size_t i = 0; i < assets_.cinematic->views.size(); ++i) {
        const auto& v = assets_.cinematic->views[i];
        if (v.cycle && cinematic_fits(v))
            out.push_back(static_cast<int>(i));
    }
    return out;
}

bool combat_screen::cinematic_looks_only() const {
    if (cinematic_now_ < 0 || cinematic_auto_)
        return false;
    return cinematic_mode_look(assets_.cinematic->views[static_cast<std::size_t>(cinematic_now_)]);
}

bool combat_screen::show_cinematic(int index, bool automatic) {
    return begin_cinematic(index, automatic, false);
}

bool combat_screen::begin_cinematic(int index, bool automatic, bool loss) {
    if (!cinematic_possible() || index < 0 ||
        index >= static_cast<int>(assets_.cinematic->views.size()) || (exploding() && !loss) ||
        cinematic_blocked())
        return false;
    // (The player can turn the shots that come by themselves off.)
    if (automatic && assets_.cinematic_chosen && !assets_.cinematic_chosen->automatic)
        return false;
    const auto& view = assets_.cinematic->views[static_cast<std::size_t>(index)];
    if (!cinematic_fits(view))
        return false;
    if (cinematic_cameras_.size() != assets_.cinematic->views.size())
        cinematic_cameras_.resize(assets_.cinematic->views.size());
    const int rate = assets_.cinematic_chosen
                         ? std::max(1, assets_.cinematic_chosen->ticks_per_second)
                         : cinematic_camera::default_ticks_per_second;
    cinematic_cameras_[static_cast<std::size_t>(index)].reset(view, 0, rate);
    cinematic_now_ = index;
    cinematic_auto_ = automatic;
    cinematic_viewer_ = sim_->viewpoint();
    cinematic_ticks_ = 0;
    // (A shot of an event sets what it is for after this; any other has no time and no event.)
    cinematic_before_ = -1;
    cinematic_timed_ = false;
    cinematic_loss_ = loss;
    cinematic_turned_ = {};
    // (The eye has jumped: the dust does not follow the jump, and what was seen is seen anew, from
    // a look that leaves the fight alone: the fight's frames are counted at the frames.)
    dust_eye_ = -1;
    view_from_copy_ = true;
    step_cinematic();
    cinematic_fresh_ = true; // (the tick that begins it does not step it again)
    show_view_banner(index);
    return true;
}

void combat_screen::show_view_banner(int index) {
    const auto& banner = assets_.cinematic->banner;
    if (!banner.show)
        return;
    const int rate = assets_.cinematic_chosen
                         ? std::max(1, assets_.cinematic_chosen->ticks_per_second)
                         : cinematic_camera::default_ticks_per_second;
    view_banner_.set_duration(banner.seconds * rate);
    view_banner_.show(assets_.cinematic->views[static_cast<std::size_t>(index)].shown_label());
}

void combat_screen::end_cinematic() {
    if (cinematic_now_ < 0)
        return;
    cinematic_now_ = -1;
    cinematic_auto_ = false;
    cinematic_fresh_ = false;
    cinematic_moved_ = false;
    cinematic_before_ = -1;
    cinematic_timed_ = false;
    cinematic_loss_ = false;
    view_banner_.hide();
    if (sim_->wide())
        sim_->wide()->clear_free_eye();
    dust_eye_ = -1;
    view_from_copy_ = true;
}

void combat_screen::note_flying() {
    if (cinematic_now_ >= 0 && cinematic_auto_)
        end_automatic();
}

void combat_screen::note_turned(const flight::asked_turn& asked) {
    if (cinematic_now_ < 0 || !cinematic_auto_)
        return;
    // A hand resting on the mouse, or a stick a hair off its middle, is no steering: what is asked
    // is added up (a turn back and forth cancels) and it is steering when it comes to this much.
    // (A key asks for far more than that in a tick, and a stick has its own dead middle.)
    constexpr int least_turn = 0x180;
    cinematic_turned_[0] += asked.yaw;
    cinematic_turned_[1] += asked.pitch;
    cinematic_turned_[2] += asked.roll;
    for (const int sum : cinematic_turned_)
        if (sum > least_turn || sum < -least_turn) {
            note_flying();
            return;
        }
}

void combat_screen::end_automatic() {
    const int back = cinematic_before_;
    end_cinematic();
    // (The view the pilot had comes back if it can be shown still.)
    if (back >= 0)
        show_cinematic(back);
}

void combat_screen::note_cinematic_event(cinematic_event what, int body) {
    if (assets_.cinematic && !assets_.cinematic->views.empty())
        cinematic_notes_.push_back({what, body});
}

std::optional<cinematic_event> combat_screen::cinematic_shot_event() const {
    if (cinematic_now_ < 0 || !cinematic_auto_ || !cinematic_timed_)
        return std::nullopt;
    return cinematic_event_;
}

bool combat_screen::hostile_near() const {
    const auto* const wide = sim_->wide();
    if (!wide || assets_.empty || !assets_.species)
        return false;
    // (The ships of the enemy species that are not leaving the fight, as the readout counts them,
    // within the longest range of the radar whatever the player has zoomed it to.)
    for (int i = 1; i < sim_->count(); ++i) {
        const auto o = sim_->at(i);
        if (o.state() == 0 || !is_enemy_ship(o) || (o.owner & 0x80))
            continue;
        const auto d = wide->from_eye(0, i);
        flight::radar::contact_wide c;
        c.dx = d[0], c.dy = d[1], c.dz = d[2];
        if (radar_.sees_at_longest(c))
            return true;
    }
    return false;
}

bool combat_screen::begin_shot(const cinematic_note& n) {
    const bool loss = n.what == cinematic_event::destroyed;
    // (Nothing shows a docking's approach yet: the event is read and kept.)
    if (!cinematic_possible() || n.what == cinematic_event::dock_approach)
        return false;
    if (assets_.cinematic_chosen && !assets_.cinematic_chosen->automatic)
        return false;
    // One shot at a time; only the loss of the ship goes over one, and is shown with a hostile near.
    if (cinematic_now_ >= 0 && cinematic_auto_ && !loss)
        return false;
    if (!loss && hostile_near())
        return false;
    const auto& views = assets_.cinematic->views;
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (!cinematic_fits(views[i]))
            continue;
        const auto at = std::find_if(views[i].autos.begin(), views[i].autos.end(),
                                     [&](const auto& t) { return t.on == n.what; });
        if (at == views[i].autos.end())
            continue;
        // (The view the pilot picked is covered by the shot, and comes back after it.)
        const int before = !loss && cinematic_now_ >= 0 && !cinematic_auto_ ? cinematic_now_ : -1;
        if (!begin_cinematic(static_cast<int>(i), true, loss))
            return false;
        cinematic_before_ = before;
        cinematic_timed_ = true;
        cinematic_event_ = n.what;
        cinematic_event_body_ = n.body;
        cinematic_limit_ = at->seconds * (assets_.cinematic_chosen
                                              ? std::max(1, assets_.cinematic_chosen->ticks_per_second)
                                              : cinematic_camera::default_ticks_per_second);
        return true;
    }
    return false;
}

bool combat_screen::shot_over() const {
    if (cinematic_now_ < 0 || !cinematic_auto_ || !cinematic_timed_)
        return false;
    if (cinematic_limit_ > 0)
        return cinematic_ticks_ > cinematic_limit_;
    // (As long as the event lasts: the ship stays docked.)
    if (cinematic_event_ == cinematic_event::docked && sim_->wide())
        return !sim_->wide()->world_ref().is_docked(cinematic_event_body_);
    return true;
}

void combat_screen::answer_cinematic_events() {
    const auto notes = std::exchange(cinematic_notes_, {});
    for (const auto& n : notes)
        if (begin_shot(n))
            break;
}

void combat_screen::next_cinematic() {
    // (A shot by itself is left first: the key goes on from the view the pilot had.)
    if (cinematic_now_ >= 0 && cinematic_auto_)
        end_automatic();
    const auto cycle = cinematic_cycle();
    if (cycle.empty())
        return;
    // From the ordinary view to the first; from a view to the next of the cycle after it; from the
    // last (or from a view that is not in the cycle and has none after it) back to the ordinary
    // view.
    const auto next =
        std::find_if(cycle.begin(), cycle.end(), [&](int i) { return i > cinematic_now_; });
    if (next == cycle.end()) {
        end_cinematic();
        return;
    }
    end_cinematic();
    show_cinematic(*next);
}

std::optional<combat::wide::free_eye> combat_screen::cinematic_eye() const {
    if (cinematic_now_ < 0 || !sim_->wide())
        return std::nullopt;
    return sim_->wide()->free_eye();
}

void combat_screen::step_cinematic() {
    // (The camera stands while the ship breaks up, unless the view is the shot of its loss.)
    if (cinematic_now_ < 0 || !sim_->wide() || (exploding() && !cinematic_loss_))
        return;
    auto& whole_world = sim_->wide()->world_ref();
    // (The bodies are where the views from outside draw them, between the frames: the camera
    // keeps to the ship as it is drawn. Put back as it was at the end of this function.)
    const smoothed_places::scope drawn(whole_world, smoothed_, outside_place());
    const auto& world = whole_world;
    const auto index = static_cast<std::size_t>(cinematic_now_);
    const auto& view = assets_.cinematic->views[index];
    const auto viewer = static_cast<std::size_t>(cinematic_viewer_);
    const auto& me = world.bodies[viewer];

    camera_snapshot now;
    now.tick = cinematic_ticks_++;
    now.viewer = cinematic_viewer_;
    now.at = me.at;
    now.facing = me.facing;
    now.resumed = std::exchange(cinematic_covered_, false);
    if (view.frame == cinematic_frame::ship_and_target && target_ >= 0 && target_ < world.count &&
        target_ != cinematic_viewer_ &&
        world.bodies[static_cast<std::size_t>(target_)].state() != 0)
        now.target = world.bodies[static_cast<std::size_t>(target_)].at;
    // The bodies the camera is kept out of: ships, craft and the solid bodies of the scenery.
    std::vector<camera_hull> hulls;
    if (view.avoid_hulls)
        for (int i = 0; i < world.count; ++i) {
            const auto& b = world.bodies[static_cast<std::size_t>(i)];
            const bool own = i == cinematic_viewer_;
            const bool solid =
                b.category == 3 || b.category == 5 || (b.category == 8 && b.kind == 1);
            if (!own && !solid)
                continue;
            // (A body of scenery is kept out of as the fight keeps ships out of it: its own hull
            // boxes, or the sphere of its radius. Its model's number is no ship's, and the boxes
            // `shape_of_body` gives for it are a ship's list's, or a cube of its radius.)
            const auto* shape = b.category == 8 ? world.scenery_hull(i) : &world.shape_of_body(i);
            hulls.push_back({b.at, b.facing, shape, b.radius, own});
        }
    now.hulls = hulls;
    // The hit shake: the strength of the blow now being shaken out, 0 to 256.
    const auto& shake = impact_shake_;
    if (shake.left > 0 && shake.total > 0 && assets_.world_numbers.shake_most > 0)
        now.blow = std::clamp(256 * shake.amplitude * shake.left /
                                  (shake.total * assets_.world_numbers.shake_most),
                              0, 256);

    auto& camera = cinematic_cameras_[index];
    camera.step(now);
    cinematic_stepped_ = true;
    sim_->wide()->set_free_eye(camera.eye());
    cinematic_moved_ = true;
    // The dust goes by as the camera moves, at every tick of it and not at the frames' (a trail
    // is as long as a frame's move, as the dust of the frames has it: 14 ticks of 3 frames).
    move_dust_wide(false, 14, 3);
}

void combat_screen::flash_cinematic_viewer(int victim, bool shield) {
    if (cinematic_now_ < 0 || !sim_->wide() || victim != cinematic_viewer_)
        return;
    // (As the fight sets the flash of a body that is struck: its hull bright, or its shield as
    // boxes for as many frames.)
    const int frames = std::max(1, ticks_per_frame >> 1);
    sim_->wide()->show_viewer_flash(static_cast<std::int8_t>(shield ? -frames : frames));
}

space3d::view_window combat_screen::cinematic_window() const {
    const auto& l = assets_.layout;
    const int across = l.space.width, down = l.space.height;
    const int fov = assets_.cinematic->views[static_cast<std::size_t>(cinematic_now_)].fov;
    return {
        0, 0, across - 1, down - 1, (across - 1) / 2, (down - 1) / 2, cinematic_focal(fov, across)};
}

void combat_screen::draw_cinematic_scene(screen_context& ctx) {
    // The whole screen is the world seen from the camera, and nothing is over it: no cockpit,
    // sight, radar, mark, label, readout or message. (The turret's view is drawn the same way.)
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    const int across = l.space.width, down = l.space.height;
    const int viewer = cinematic_viewer_;
    // (Every body is drawn where it is between the frames, as the camera was worked out about
    // them, and the camera where it is between its steps, the part of the next tick gone by, a
    // tick late; put back as they were when the picture is made.)
    // (Only a screen that was updated in the game's last tick is drawn between it and the one
    // before: one under a page is drawn as it stands.)
    const std::int32_t part = picture_part(ctx);
    const smoothed_places::scope drawn(sim_->wide()->world_ref(), smoothed_, outside_place(part));
    // (Between the ticks what is seen keeps its parts of a unit, and the dust is seen from where
    // the camera is drawn.)
    const drawing_flag between(drawing_between_, part < render_clock::one);
    struct eye_between {
        combat::wide_fight& fight;
        const cinematic_camera* camera;
        eye_between(combat::wide_fight& f, const cinematic_camera* c, std::int32_t part)
            : fight(f), camera(c) {
            if (camera)
                fight.set_free_eye(camera->eye_between(part));
        }
        ~eye_between() {
            if (camera)
                fight.set_free_eye(camera->eye());
        }
        eye_between(const eye_between&) = delete;
        eye_between& operator=(const eye_between&) = delete;
    };
    const auto index = static_cast<std::size_t>(cinematic_now_);
    // (The camera only where it was stepped in that tick: one that stands, as while the ship
    // breaks up, is drawn where it stands.)
    const bool blends = part < render_clock::one && cinematic_stepped_ &&
                        index < cinematic_cameras_.size() && cinematic_cameras_[index].ready() &&
                        sim_->wide()->free_eye() &&
                        *sim_->wide()->free_eye() == cinematic_cameras_[index].eye();
    const eye_between camera_now(*sim_->wide(), blends ? &cinematic_cameras_[index] : nullptr, part);
    const auto& look = viewer == 0 ? attitude_ : missile_attitude_;
    auto& dust = viewer == 0 ? dust_ : missile_dust_;
    const auto& stars = viewer == 0 ? stars_ : missile_stars_;
    const auto whole = cinematic_window();
    const int focal = whole.focal;
    core::stage_scope world(core::stage::world);
    r.clear(0, 0);
    compositor_.clear();
    if (sky_on())
        draw_sky(look, dust, 0, 0, across, down, focal);
    else {
        compositor_.points(stars, down);
        if (l.dust.count > 0)
            draw_sky(look, dust, 0, 0, across, down, focal);
    }
    const auto cockpit_window = std::exchange(scene_view_.window, whole);
    draw_objects(viewer, look, whole);
    scene_view_.window = cockpit_window;
    compositor_.show(r);
    world.end();
    if (std::exchange(mesh_layer_ready_, false)) {
        const core::stage_scope blending(core::stage::layer_blend);
        r.place_layer({}, 0, 0, across, down, mesh_layer_);
    }
    // What the blows did, over the ships (and over their meshes): bursts and flashes are in the
    // world, where they happened.
    draw_hit_effects(r, viewer, whole);
    if (dying_ >= 0 && assets_.math) {
        // The ship's breaking up, where the ship is (the bursts are laid out about it, in its
        // axes).
        const auto& world = sim_->wide()->world_ref();
        const auto eye = world.view_eye_at(viewer);
        const auto& body = world.bodies[static_cast<std::size_t>(viewer)];
        death_burst_.draw(r, {eye.x - body.at.x, eye.y - body.at.y, eye.z - body.at.z},
                          sim_->wide()->view_projection(viewer), whole,
                          assets_.layout.square_models, &body.facing);
    }
    // The one thing drawn over the picture: the name of the view that has come up.
    draw_view_banner(ctx);
}

int combat_screen::view_height() const {
    // The turret sees over the whole screen; a craft over the top part with its instruments below
    // (a craft that has places of its own, over as many rows as they say).
    if (sim_->viewpoint() == 1)
        return assets_.layout.space.height;
    const int slot = craft_slot();
    return slot >= 0 ? assets_.layout.crafts[static_cast<std::size_t>(slot)].place.view_h
                     : assets_.layout.missile.view_h;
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
            (w.y + w.y + w.h - 1) / 2,
            view_focal()};
}

int combat_screen::view_focal() const {
    const auto& l = assets_.layout;
    const int field = assets_.field_of_view ? *assets_.field_of_view : 0;
    if (!l.field_of_view_setting || field <= 0 || l.window.w <= 0)
        return l.focal;
    // (The window's half-width over the picture plane's distance is the tangent of half the field.)
    constexpr double pi = 3.14159265358979323846;
    const double half = std::clamp(field, 30, 150) * pi / 360.0;
    return std::clamp(static_cast<int>(std::lround(l.window.w / std::tan(half))), 64, 4096);
}

int combat_screen::focal_across(int across) const {
    // (A window as wide as the cockpit's view has the layout's focal length; a wider one has it
    // longer, in proportion, so that it shows the same field of view.)
    const auto& l = assets_.layout;
    if (l.focal == 256 || l.window.w <= 0)
        return l.focal;
    return static_cast<int>(std::lround(static_cast<double>(view_focal()) * across / l.window.w));
}

space3d::view_window combat_screen::display_window(const cockpit_layout& layout) {
    const auto& d = layout.display;
    return {d.x,
            d.y,
            d.x + d.w - 1,
            d.y + d.h - 1,
            d.x + (d.w - 1) / 2,
            d.y + d.h / 2,
            layout.display_focal};
}

screen_action combat_screen::open_page(screen_context& ctx, std::unique_ptr<screen> page) {
    palette_.restore(ctx.renderer);
    ctx.play(cues::stop);
    // A star chart opened over the cockpit (a script asked for it) takes its journeys as the
    // cockpit's own does: the cockpit hands its ship back as the ship sets out.
    if (page && page->name() == "chart" && assets_.adopt_chart && !practice_ && pod_phase_ < 0)
        if (auto departure = assets_.adopt_chart(*page, *ship_, sim_->status().phase == 2,
                                                 save_refused() || warp_meeting_, warp_meeting_))
            departure_ = std::move(departure);
    return open_over(std::move(page));
}

void combat_screen::tell_docking(int what, int body) const {
    if (!assets_.on_docking)
        return;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k)
        if (scenery_index_[k] == body) {
            assets_.on_docking(what, assets_.scenery_bodies.items[k].id);
            return;
        }
}

screen_action combat_screen::open_over(std::unique_ptr<ui::screen> page) {
    // A key still down as the page closes (Enter, which is also fire) must not be a shot.
    fire_ready_ = false;
    covered_ = true;
    return screen_action::push(std::move(page));
}

void combat_screen::fire_turret() {
    // Each is a bolt of the cannon from the turret, meeting the line of fire where the sights see.
    fire_volley(ship_->turret(), gun_, [this](int slot, bool heavy) {
        sim_->fire_cannon(
            1, slot, std::min<int>(sim_->in_sight(1).reach, assets_.numbers.bolt_range), heavy);
    });
}

bool combat_screen::fire_volley(const combat::turret_barrels& turret, int& gun,
                                const std::function<void(int, bool)>& bolt) {
    // The turret's barrels: how many are fitted says how a volley goes (one barrel after another,
    // two at a time, or all four), and a barrel that has run out of shots does not fire. The ship
    // says which of its parts are the barrels.
    const int mode = turret.mode;
    std::array<int, 4> barrel{-1, -1, -1, -1};
    for (int k = 0, n = 0; k < 4; ++k)
        if (turret.barrels[static_cast<std::size_t>(k)].present)
            barrel[static_cast<std::size_t>(n++)] = k;
    bool made = false;
    const auto shoot = [&](int slot) {
        const int k = barrel[static_cast<std::size_t>(slot)];
        if (k < 0 || turret_heat_[static_cast<std::size_t>(k)] <= 0)
            return;
        // A radiator keeps the barrel cool.
        if (!turret.barrels[static_cast<std::size_t>(k)].cooled)
            --turret_heat_[static_cast<std::size_t>(k)];
        // (A barrel of the second grade and up fires a heavier bolt, where the rule is on.)
        bolt(slot, assets_.options.heavy_cannon_from_fitting &&
                       turret.barrels[static_cast<std::size_t>(k)].heavy);
        made = true;
    };
    if (mode == 1) {
        shoot(gun++ & 3);
    } else if (mode == 2) {
        shoot(gun & 2);
        shoot((gun & 2) + 1);
        gun += 2;
    } else if (mode == 3) {
        for (int slot = 0; slot < 4; ++slot)
            shoot(slot);
    }
    return made;
}

void combat_screen::gunner_frame() {
    auto* const wide = sim_->wide();
    if (!wide || assets_.world_numbers.gunner_reach <= 0)
        return;
    auto& world = wide->world_ref();
    if (gunner_clock_ > 0)
        --gunner_clock_;
    const auto turret = ship_->turret();
    const auto status = sim_->status();
    // Only in a fight that has begun, and not while the player has the turret.
    if (!turret.mind || turret.mode == 0 || status.phase != 2 || status.held || over_ || won_ ||
        meeting_ || warning_ || sim_->viewpoint() == 1) {
        world.gunner_rest();
        return;
    }
    const int at = world.gunner_aim(target_);
    if (at < 0 || gunner_clock_ > 0)
        return;
    const int range = std::min<int>(world.distance(0, at), assets_.numbers.bolt_range);
    if (!fire_volley(turret, gunner_gun_,
                     [&](int slot, bool heavy) { world.gunner_fire(slot, range, heavy); }))
        return;
    gunner_clock_ = assets_.world_numbers.gunner_wait_frames;
    // (Said once, when the console has nothing else up.)
    if (!gunner_told_ && banner_clock_ <= 0 && !assets_.gunner.empty()) {
        gunner_told_ = true;
        banner_ = assets_.gunner;
        banner_clock_ = 3 * 15;
    }
}

void combat_screen::wingman_frame() {
    auto* const wide = sim_->wide();
    if (!wide)
        return;
    auto& world = wide->world_ref();
    // (A fighter that is left keeps its place by the ship only while this mind works.)
    world.set_fighter_mind(ship_->flies_craft());
    if (assets_.world_numbers.wingman_range <= 0)
        return;
    if (wingman_clock_ > 0)
        --wingman_clock_;
    const auto status = sim_->status();
    // Only in a fight that has begun.
    if (!ship_->flies_craft() || status.phase != 2 || status.held || over_ || won_ || meeting_ ||
        warning_) {
        world.wingman_rest();
        return;
    }
    const int at = world.wingman_fly(target_);
    if (at < 0 || wingman_clock_ > 0)
        return;
    const int craft = world.wingman_craft();
    const int range = std::min<int>(world.distance(craft, at), assets_.numbers.bolt_range);
    world.fire_blasters(craft, world.bodies[static_cast<std::size_t>(craft)].weapons, range);
    wingman_clock_ = assets_.world_numbers.wingman_wait_frames;
    // (Said once, when the console has nothing else up.)
    if (!wingman_told_ && banner_clock_ <= 0 && !assets_.wingman.empty()) {
        wingman_told_ = true;
        banner_ = assets_.wingman;
        banner_clock_ = 3 * 15;
    }
}

void combat_screen::wingman_tug_frame() {
    auto* const wide = sim_->wide();
    if (!wide || assets_.world_numbers.wingman_tug_look <= 0)
        return;
    auto& world = wide->world_ref();
    if (sim_->viewpoint() == 0)
        tug_taken_ = false;
    const auto status = sim_->status();
    // Only with the part that flies a craft, in a fight that has begun; the world itself says
    // whether what is flown is a fighter and whether the ship can be flown.
    if (!ship_->flies_craft() || status.phase != 2 || status.held || over_ || won_ || meeting_ ||
        warning_ || hull_gone()) {
        world.wingman_leave_tug();
        return;
    }
    if (!world.wingman_hold_tug())
        return;
    tug_taken_ = true;
    // (Said once, when the console has nothing else up.)
    if (!tug_told_ && banner_clock_ <= 0 && !assets_.wingman_tug.empty()) {
        tug_told_ = true;
        banner_ = assets_.wingman_tug;
        banner_clock_ = 3 * 15;
    }
}

int combat_screen::craft_slot() const {
    const int shown = flash_clock_ > 0 ? flash_object_ : sim_->viewpoint();
    if (shown < 2 || assets_.layout.crafts.empty())
        return -1;
    const auto* place = assets_.layout.craft_of(sim_->at(shown).launch_type);
    return place ? static_cast<int>(place - assets_.layout.crafts.data()) : -1;
}

void combat_screen::draw_missile_gauges(const cockpit_layout::missile_place& place, int slot) {
    std::vector<cockpit_compositor::dark_place> dark;
    for (const auto& bar : dark_bars(assets_.gauge_bars, *ship_))
        dark.push_back({bar.x, bar.y, bar.w, bar.h});
    // The three instruments at the right: the missile's hull, speed and range.
    const auto m = sim_->at(flash_clock_ > 0 ? flash_object_ : sim_->viewpoint());
    const int hull = m.hull != 0 ? m.hull : 1;
    const int left = m.hull - (m.damage_taken >> 1);
    cockpit_compositor::craft_readings craft;
    // (A full reading is 32 rows in the original games: a piece of the place's own rises by its
    // `piece_rise`.)
    const int rise = place.piece_rise;
    craft.hull_rise = std::clamp(left * rise / hull, 0, 0x7FFF);
    // (The speed's piece is whole at 200 and a faster craft's rises past it, as in the original
    // games, unless the place says at what speed it is whole: then it stops there.)
    // (Both are speeds of the game's files, so a fight with a pace reads them at it, and at the
    // ships' speed percent, which the craft are made at.)
    const int whole = combat::at_pace(
        combat::at_pace(place.speed_full > 0 ? place.speed_full : 200,
                        assets_.world_numbers.ship_speed_percent),
        assets_.world_numbers.pace_percent);
    craft.speed_rise =
        (place.speed_full > 0 ? std::clamp<int>(m.speed, 0, whole) : m.speed) * rise / whole;
    // The blasters' charge, for a craft that has blasters.
    craft.charge_rise = m.weapons != 0 ? charge_rows(blaster_charge_, rise) : 0;
    // (A craft's own panel is where its pieces are cut from, where it has one.)
    const auto& art = slot >= 0 ? assets_.craft_art[static_cast<std::size_t>(slot)].panel : nullptr;
    compositor_.missile_gauges(art ? *art : *assets_.missile_panel, dark, craft, &place);
}

void combat_screen::draw_missile_scene(screen_context& ctx) {
    // The view from the missile: the whole width and the top rows, the panel's own instruments
    // below, the ship among the things seen.
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    core::stage_scope world(core::stage::world);
    r.clear(0, 0);
    // (The turret's view is the whole screen, with no panel.)
    const bool turret = sim_->viewpoint() == 1;
    const int slot = craft_slot();
    const auto& place = slot >= 0 ? l.crafts[static_cast<std::size_t>(slot)].place : l.missile;
    const int view_h = turret ? l.space.height : place.view_h;
    const int across = l.space.width;
    compositor_.start_missile_panel(
        slot >= 0 && !craft_panels_[static_cast<std::size_t>(slot)].empty()
            ? std::span<const std::uint8_t>(craft_panels_[static_cast<std::size_t>(slot)])
            : std::span<const std::uint8_t>(missile_panel_),
        turret, &place);
    const bool flying = sim_->viewpoint() != 0;
    // (While the escape pod makes its way home only the stars are in its view: no ships, no sight.)
    const bool leaving = pod_phase_ >= 0;
    const bool layers = l.dust.count > 0;
    const int focal = focal_across(across);
    if (leaving) {
        if (sky_on())
            draw_sky(missile_attitude_, missile_dust_, 0, 0, across, view_h, focal);
        else
            compositor_.streaking_stars(missile_stars_, 0, 0, across, view_h, streak_percent());
    } else if (flying) {
        if (sky_on())
            draw_sky(missile_attitude_, missile_dust_, 0, 0, across, view_h, focal);
        else {
            compositor_.points(missile_stars_, view_h);
            if (layers)
                draw_sky(missile_attitude_, missile_dust_, 0, 0, across, view_h, focal);
        }
        const space3d::view_window whole{
            0, 0, across - 1, view_h - 1, (across - 1) / 2, (view_h - 1) / 2, focal_across(across)};
        const auto cockpit_window = std::exchange(scene_view_.window, whole);
        draw_objects(sim_->viewpoint(), missile_attitude_, whole);
        scene_view_.window = cockpit_window;
    }
    if (!turret)
        draw_missile_gauges(place, slot);
    split_after_models();
    compositor_.show(r);
    world.end();
    // The meshes of the view go over the picture, under the sight, as they do in the cockpit: a
    // craft that looks back at its ship sees the ship's own mesh among them.
    if (std::exchange(mesh_layer_ready_, false)) {
        const core::stage_scope blending(core::stage::layer_blend);
        r.place_layer({}, 0, 0, l.space.width, l.space.height, mesh_layer_);
    }
    lay_after_models(r);
    // What the blows did, over the ships (and over their meshes).
    if (flying && !leaving)
        draw_hit_effects(r, sim_->viewpoint(),
                         {0, 0, across - 1, view_h - 1, (across - 1) / 2, (view_h - 1) / 2, focal});
    draw_death(r, {0, 0, across - 1, view_h - 1, (across - 1) / 2, (view_h - 1) / 2, focal});
    // The frame of a craft that has one (a canopy's struts, a shell's plates) is over the view, and
    // so over all that is seen in it.
    if (slot >= 0)
        if (const auto& frame = assets_.craft_art[static_cast<std::size_t>(slot)].frame; frame)
            r.draw_sprite({}, 0, 0, *frame);
    if (!turret && !leaving && place.show_name && system_name_clock_ > 0 &&
        ship_->last_hit() >= 0 && ship_->last_hit() < static_cast<int>(assets_.system_names.size()))
        draw_system_name(r, {},
                         assets_.message_font.glyphs.empty() ? ctx.font : assets_.message_font,
                         assets_.system_names[static_cast<std::size_t>(ship_->last_hit())], place);
    if (flying) {
        // The layout may have the chosen target marked in the turret's view too, under the sight
        // as in the cockpit.
        if (!leaving && turret && sim_->wide() && l.target_mark.shown && l.target_mark.turret) {
            render::view window;
            window.max_x = across - 1, window.max_y = view_h - 1;
            draw_target_mark_wide(
                r, window, 1,
                {0, 0, across - 1, view_h - 1, (across - 1) / 2, (view_h - 1) / 2, focal}, focal);
        }
        if (!leaving) {
            // (The turret and a craft with blasters may each have a distance of their own for the
            // box, where their bolts do not carry as far as `bolt_range`.)
            const int own = turret ? assets_.numbers.turret_sight_range
                            : sim_->at(sim_->viewpoint()).weapons != 0
                                ? assets_.numbers.blaster_sight_range
                                : 0;
            draw_cockpit_sight(r, (across + 1) / 2, (view_h + 1) / 2, sim_->viewpoint(),
                               own > 0 ? own : assets_.numbers.bolt_range);
        }
        // (The original games' bracket is drawn from the ship's own view only.)
        if (place.show_radar)
            draw_radar(r, sim_->viewpoint(), place.radar_x, place.radar_y, false, place.radar_w,
                       place.radar_h);
        // The word that names the view, as far from the corner as the cockpit's is from the window's.
        if (!leaving)
            draw_view_label(r, ctx.font, view_label_x(l) - l.window.x, view_label_y(l) - l.window.y);
        // What the ship says is put up in the turret's view where the layout says so.
        if (turret && !leaving && l.message.in_turret && banner_clock_ > 0 && !banner_.empty()) {
            const auto& font =
                assets_.message_font.glyphs.empty() ? ctx.font : assets_.message_font;
            render::text_style st;
            st.fg = l.message.colour;
            const int width = r.text_width(font, banner_);
            r.draw_text({}, font, st, l.message.turret_x + (l.message.clear.w - width) / 2,
                        l.message.turret_y, banner_);
        }
    } else {
        // The missile has hit: the view is white-out.
        r.fill_rect({}, {l.missile.flash_colour, render::color_op::replace},
                    {0, 0, across, place.view_h});
    }
}

bool combat_screen::surging_out() const {
    return assets_.doors && !assets_.arrival_banner.empty() &&
           arrival_updates_ < (58 + 53) * 700000 / 182065;
}

int combat_screen::slider_speed() const {
    // (While the ship surges out of the bay the original leaves the slider where it was.)
    const bool surging = surging_out();
    // (The slider's column ends at the layout's best speed, where it says one.)
    const int best = assets_.layout.slider.full > 0 ? assets_.layout.slider.full
                                                    : cockpit_compositor::speed_range;
    // (The column's best is in the engines' power: a speed is shown at the share of it that the
    // game's speed percent makes, so the slider reads full at the best engines' top speed.)
    return surging ? 0 : std::clamp<int>(in_power(sim_->at(0).speed, speed_percent()), 0, best);
}

// The ship's whole motion in the slider's units, which are `slider_speed`'s.
std::optional<true_speed_reading> combat_screen::true_speed_now() const {
    if (!assets_.layout.slider.true_speed.shown || !sim_->wide())
        return std::nullopt;
    if (surging_out())
        return true_speed_reading{};
    // (While a meeting is flown or the ship comes out of the drive the world stands: the ship
    // goes by its speed alone, whatever drift its body was left with.)
    if (passing_ > 0 || coming_in_ > 0)
        return true_speed_reading{slider_speed(), slider_speed()};
    const auto motion = sim_->wide()->world_ref().motion_by_nose(0);
    const int percent = speed_percent();
    const auto shown = [percent](int speed) { return std::max(0, in_power(speed, percent)); };
    true_speed_reading out;
    out.ahead = shown(motion.ahead);
    // (The two are rounded apart: the whole is never shown under its part.)
    out.speed = std::max(shown(motion.speed), out.ahead);
    return out;
}

// The throttle's setting in the slider's units, which are `slider_speed`'s. In a meeting that is
// flown the ship goes toward it as a speed, whatever the flight assist is.
std::optional<throttle_reading> combat_screen::throttle_now() const {
    if (!assets_.layout.slider.throttle_tick.shown || sim_->viewpoint() != 0 || surging_out() ||
        driving() || coming_in_ > 0 || (passing_ > 0 && !meeting_))
        return std::nullopt;
    return throttle_reading{std::max(0, in_power(throttle_.target, speed_percent())),
                            thrust_fight() && !assist_on_ && !meeting_};
}

// Where the chosen destination lies from the ship, as the compass reads it: its direction in the
// world, turned into the ship's own axes by the camera the view uses, then the angle round from
// the nose in the ship's level plane and the angle above it. Only the wide world has a camera in
// whole numbers, so only it has a compass; any other fight reads no place.
compass_reading combat_screen::compass_reading_now() const {
    compass_reading out;
    if (!assets_.destination || !sim_->wide())
        return out;
    const auto place = assets_.destination();
    if (!place)
        return out;
    // (Scaled so that the largest part is 30000: only the direction matters.)
    const auto& d = place->direction;
    const std::int64_t most = std::max({std::abs(d[0]), std::abs(d[1]), std::abs(d[2]), 1});
    const auto part = [&](int n) {
        return static_cast<std::int32_t>(std::int64_t{n} * 30000 / most);
    };
    const auto at =
        flight::camera_vector(sim_->wide()->projection(0), part(d[0]), part(d[1]), part(d[2]));
    using combat::wide::atan2_turn;
    const auto turns = [](combat::wide::angle a) {
        return static_cast<int>((static_cast<std::uint64_t>(a) + 0x8000) >> 16);
    };
    out.chosen = true;
    out.name = place->name;
    out.bearing = turns(atan2_turn(at.ahead, at.right)) & 0xFFFF;
    const auto level = static_cast<std::int64_t>(combat::wide::isqrt64(
        static_cast<std::uint64_t>(at.right * at.right + at.ahead * at.ahead)));
    // (From the level plane toward up: a whole turn is 65536, and below the plane is negative.)
    out.elevation = static_cast<std::int16_t>(turns(atan2_turn(level, at.up)));
    // The nose is on it within half a needle frame and half a bead's step each way.
    const int off = out.bearing < 0x8000 ? out.bearing : out.bearing - 0x10000;
    out.in_sight = std::abs(off) <= 512 && std::abs(out.elevation) <= 512;
    return out;
}

instrument_readings combat_screen::instruments() const {
    instrument_readings now;
    now.compass = compass_reading_now();
    now.clock = clock_now();
    now.thrust_use = thrust_needle_;
    now.ship = ship_.systems();
    now.model = &*ship_;
    now.missiles = carried_craft();
    now.speed = slider_speed();
    now.true_speed = true_speed_now();
    now.throttle = throttle_now();
    now.gun_wait = fire_clock_;
    now.gun_delay = fire_delay_;
    return now;
}

cockpit_compositor::panel_readings combat_screen::panel_readings() const {
    cockpit_compositor::panel_readings now;
    now.gun_wait = fire_clock_;
    now.gun_delay = fire_delay_;
    now.missiles = carried_craft();
    now.speed = slider_speed();
    now.true_speed = true_speed_now();
    now.throttle = throttle_now();
    now.fuel = assets_.fuel ? assets_.fuel() : cockpit_compositor::full_tank;
    return now;
}

void combat_screen::draw(screen_context& ctx) {
    take_stars();
    draw_scene(ctx);
    // (A cinematic view is the world only: nothing is shaken over it, and it shakes by itself.)
    if (!assets_.cockpit || cinematic_now_ >= 0)
        return;
    // A blow of the wide world moves the picture on both axes; otherwise it is the original's
    // shake along the rows.
    if (const auto [dx, dy] = impact_shake_offset(); dx != 0 || dy != 0)
        cockpit_compositor::shake2d(ctx.renderer, assets_.layout.space, dx, dy);
    else if (blink_.scroll() != 0)
        shake_screen(ctx.renderer, blink_.scroll());
}

// The pattern of a blow's shake: the picture goes to and fro on each axis, the two with different
// beats so that it does not run along one line. In quarters of the amplitude. It is read by the
// count of frames since the blow; nothing in it is random, and the fight's generator is not used.
constexpr std::array<int, 4> shake_x_pattern{4, -3, -4, 3};
constexpr std::array<int, 6> shake_y_pattern{3, -4, 1, -3, 4, -1};

std::pair<int, int> combat_screen::impact_shake_offset() const {
    const auto& s = impact_shake_;
    if (s.left <= 0 || s.total <= 0)
        return {0, 0};
    // (A jolt of the ship is felt in its cockpit: a view from a free eye outside it does not
    // shake.)
    if (sim_->wide() && sim_->wide()->eye_is_free(sim_->viewpoint()))
        return {0, 0};
    // The amplitude falls in a straight line to nothing over the blow's frames.
    const int size = s.amplitude * s.left / s.total;
    const auto x = shake_x_pattern[static_cast<std::size_t>(s.step) % shake_x_pattern.size()];
    const auto y = shake_y_pattern[static_cast<std::size_t>(s.step) % shake_y_pattern.size()];
    return {s.sign_x * size * x / 4, s.sign_y * size * y / 4};
}

bool combat_screen::hit_effects_shown() const {
    return sim_->wide() && assets_.world_numbers.hit_effects != 0 && blow_view_.has_effects() &&
           (!assets_.hit_effects_on || *assets_.hit_effects_on);
}

namespace {

/// The palette entry nearest to the same colour at 55 per cent, among those darker than `entry`
/// (the glow's and the blinking lights' entries, which change colour, and entry 0 are left out).
int nearest_darker_entry(const content::palette& palette, int entry, int glow_from, int glow_to,
                         const std::array<int, 4>& blink) {
    const auto light = [](const content::rgb& c) { return 299 * c.r + 587 * c.g + 114 * c.b; };
    const auto& base = palette.colors[static_cast<std::size_t>(entry)];
    const int base_light = light(base);
    int best = entry, best_gap = -1;
    for (int i = 1; i < 192; ++i) {
        if (i == entry || (i >= glow_from && i < glow_to) ||
            std::find(blink.begin(), blink.end(), i) != blink.end())
            continue;
        const auto& c = palette.colors[static_cast<std::size_t>(i)];
        if (light(c) >= base_light)
            continue;
        const int dr = c.r - base.r * 55 / 100, dg = c.g - base.g * 55 / 100,
                  db = c.b - base.b * 55 / 100;
        const int gap = dr * dr + dg * dg + db * db;
        if (best_gap < 0 || gap < best_gap)
            best = i, best_gap = gap;
    }
    return best;
}

} // namespace

void combat_screen::draw_view_label(render::renderer& r, const content::font& big, int x, int y) {
    if (!assets_.view_label_on || !*assets_.view_label_on || !sim_->wide())
        return;
    const auto& l = assets_.layout;
    const auto label = view_label_for(assets_.view_words, l, sim_->viewpoint(), window_now_);
    if (label.text.empty())
        return;
    const int colour = l.view_label.colour >= 0 ? l.view_label.colour : l.message.colour;
    int shown = colour;
    const auto darker = [&](int entry) {
        return nearest_darker_entry(palette_colours_, entry, l.glow_first,
                                    l.glow_first + flight::palette_cycle::length, l.blink);
    };
    if (label.dim) {
        shown = l.view_label.dim_colour >= 0 ? l.view_label.dim_colour : darker(colour);
        // The forward view's word fades out after its seconds in that view: in steps of ever darker entries over the
        // last second, or just gone where the palette has none darker. The frames are the screen's own (15 a second).
        if (const int seconds = l.view_label.fore_fade_seconds; seconds > 0 && fore_since_ >= 0) {
            const int total = seconds * timing.rate, ramp_frames = timing.rate;
            const int elapsed = std::max(0, frames_ - fore_since_);
            if (elapsed >= total)
                return;
            if (total > ramp_frames && elapsed >= total - ramp_frames) {
                std::array<int, 3> ramp{};
                int steps = 0;
                for (int from = shown; steps < 3;) {
                    const int next = darker(from);
                    if (next == from)
                        break;
                    ramp[static_cast<std::size_t>(steps++)] = from = next;
                }
                if (steps > 0)
                    shown = ramp[static_cast<std::size_t>((elapsed - (total - ramp_frames)) * steps / ramp_frames)];
            }
        }
    }
    render::text_style st;
    st.fg = static_cast<std::uint8_t>(shown);
    const auto& small = assets_.message_font.glyphs.empty() ? big : assets_.message_font;
    r.draw_text({}, l.view_label.font == 1 ? big : small, st, x, y, label.text);
}

void combat_screen::draw_view_banner(screen_context& ctx) {
    if (!view_banner_.visible() || !assets_.cinematic)
        return;
    const auto& look = assets_.cinematic->banner;
    banner_look drawn;
    const auto entry = [&](int given, int own) { return given >= 0 ? given : own; };
    drawn.colour = entry(look.colour, palette_.text);
    drawn.outline = look.outline;
    drawn.shadow = look.outline >= 0 ? -1
                                      : entry(look.shadow, ship_palette::nearest(palette_colours_,
                                                                                   {0, 0, 0}));
    drawn.margin = look.margin;
    // The last half second: the letters pass through ever darker entries (or, with no darker one
    // in the palette, just go at the end).
    const int rate = assets_.cinematic_chosen ? std::max(1, assets_.cinematic_chosen->ticks_per_second)
                                              : cinematic_camera::default_ticks_per_second;
    int from = drawn.colour;
    for (int steps = 0; steps < 3; ++steps) {
        const int next = nearest_darker_entry(palette_colours_, from, assets_.layout.glow_first,
                                              assets_.layout.glow_first + flight::palette_cycle::length,
                                              assets_.layout.blink);
        if (next == from)
            break;
        drawn.dim[static_cast<std::size_t>(drawn.dims++)] = from = next;
    }
    drawn.fade_ticks = std::min(rate / 2, view_banner_.duration());
    const auto& font = look.font == cinematic_banner_font::small && !assets_.message_font.glyphs.empty()
                           ? assets_.message_font
                           : ctx.font;
    view_banner_.draw(ctx.renderer, font, assets_.layout.space.width, drawn);
}

void combat_screen::show_strikes() {
    const auto* const wide = sim_->wide();
    if (!wide)
        return;
    const auto& n = assets_.world_numbers;
    const auto& world = wide->world_ref();
    // The blasts of the frame, for the bursts the pack's effects show in their place (they are
    // only read: where each is, how it moves and how large its body was).
    if (assets_.effects && assets_.effects->given && !assets_.effects->destroyed.empty()) {
        std::vector<burst_effects::blast> blasts;
        for (int i = 0; i < world.count; ++i) {
            const auto& b = world.bodies[static_cast<std::size_t>(i)];
            if (b.state() != 0x8000)
                continue;
            const auto v = world.velocity_of(b);
            blasts.push_back({i, b.timer, {b.at.x, b.at.y, b.at.z}, {v.x, v.y, v.z}, b.radius});
        }
        burst_view_.step(blasts);
    }
    const bool shows = hit_effects_shown();
    if (!shows)
        blow_view_.clear();
    else {
        blow_view_.step();
        // (What was struck carries its marks along while they last.)
        for (auto& it : blow_view_.items()) {
            const auto& b = world.bodies[static_cast<std::size_t>(it.victim)];
            if (b.state() != 0)
                it.where = {b.at.x + it.offset[0], b.at.y + it.offset[1], b.at.z + it.offset[2]};
        }
    }
    // (The turret is the ship's: blows on the ship are recorded against body 0.)
    const int flown_body = sim_->viewpoint() == 1 ? 0 : sim_->viewpoint();
    for (const auto& blow : sim_->strikes()) {
        if (blow.what != combat::strike::result::turned)
            flash_cinematic_viewer(blow.victim, blow.what == combat::strike::result::shield);
        const auto& victim = world.bodies[static_cast<std::size_t>(blow.victim)];
        // (The glass and the shake are the view's: a blow comes from the side of the view it comes
        // from, which out of another window is not the side of the ship.)
        auto in_view = blow;
        in_view.direction = felt_in_view(blow.direction);
        if (shows) {
            blow_view_.add(blow, {victim.at.x, victim.at.y, victim.at.z});
            if (sim_->viewpoint() == 0)
                blow_view_.mark_window(in_view);
        }
        // A blow that did harm to what is flown shakes the picture by its damage (a ram has its
        // own shake from the bump).
        if (n.hit_shake > 0 && n.hit_effects != 0 && n.shake_frames > 0 &&
            blow.victim == flown_body && blow.what == combat::strike::result::hull &&
            blow.how != combat::strike::weapon::ram && blow.damage > 0)
            start_shake(n.shake_least + (n.shake_most - n.shake_least) *
                                            std::min(blow.damage, n.hit_shake) / n.hit_shake,
                        in_view.direction[0] > 0 ? -1 : 1, in_view.direction[2] > 0 ? 1 : -1);
    }
}

void combat_screen::draw_hit_effects(render::renderer& r, int eye,
                                     const space3d::view_window& window) {
    if (!sim_->wide())
        return;
    const auto& wide = *sim_->wide();
    // (Looking out of a window, the ships are drawn from its place and way, and so is the flash.)
    const auto at = wide.world_ref().view_eye_at(eye);
    // (A destroyed body's burst is how the fight shows its end, not a blow's mark: the player's
    // switch does not take it away.)
    const bool square = assets_.layout.square_models;
    burst_view_.draw(r, {at.x, at.y, at.z}, wide.view_projection(eye), window, square);
    if (!hit_effects_shown())
        return;
    // (In a view from outside the bodies are drawn between the frames, a frame late: a mark follows
    // its victim as it is drawn. The world's bodies are at their drawn places while the picture of
    // the view is made.)
    std::vector<std::array<std::int32_t, 3>> placed;
    const bool follows = cinematic_now_ >= 0 || drawing_on_clock_;
    if (follows) {
        const auto& world = wide.world_ref();
        for (auto& it : blow_view_.items()) {
            placed.push_back(it.where);
            const auto& b = world.bodies[static_cast<std::size_t>(it.victim)];
            if (b.state() != 0)
                it.where = {b.at.x + it.offset[0], b.at.y + it.offset[1], b.at.z + it.offset[2]};
        }
    }
    blow_view_.draw_flash(r, {at.x, at.y, at.z}, wide.view_projection(eye), window, square);
    if (follows) {
        std::size_t k = 0;
        for (auto& it : blow_view_.items())
            it.where = placed[k++];
    }
    // The window's own marks are on the ship's window only, and from a free eye outside the ship
    // there is no glass to carry them.
    if (eye == 0 && !wide.eye_is_free(0))
        blow_view_.draw_window(r, window);
}

void combat_screen::take_impact(int bits, const combat::impact* blow) {
    const auto& n = assets_.world_numbers;
    const int strength = bits & 0xFF;
    const bool scrape = (bits & 0x100) != 0;
    const bool announced = (bits & 0x400) != 0;
    // A scrape sounds at most once in eight frames for as long as it lasts (a sound of -1 is none).
    if (scrape && n.scrape_sound >= 0 && scrape_gap_ == 0) {
        cues_.push_back(n.scrape_sound);
        scrape_gap_ = 8;
    }
    // A scrape along a hull is felt in the sound only; a blow shakes the picture. So is a contact
    // the world did not announce (a hull that is pushed against goes on touching every frame), and
    // a closing slower than the speed below which a ram costs nothing.
    if (n.shake_frames <= 0 || !announced || (scrape && strength == 0))
        return;
    if (blow && blow->strength < n.damage_floor_speed)
        return;
    // The first jolt goes away from the blow: a blow from the right throws the view to the left,
    // one from above throws it down (with no side to it the pattern starts one way).
    // (In the view's own axes: out of the aft window a blow from the ship's right comes from the
    // view's left.)
    const auto from = blow ? felt_in_view(blow->direction) : std::array<std::int32_t, 3>{};
    start_shake(n.shake_least + (n.shake_most - n.shake_least) * strength / 255,
                blow && from[0] > 0 ? -1 : 1, blow && from[2] > 0 ? 1 : -1);
}

// What the cockpit's message line shows: the line that is up, and over it for a moment the name of
// the window the view has gone to, but not over a warning's, nor the line a fight ends with.
std::string combat_screen::message_line() const {
    if (view_clock_ > 0 && !warning_ && !ends_with_banner_)
        return view_line_;
    return banner_clock_ > 0 ? banner_ : std::string();
}

std::array<std::int32_t, 3>
combat_screen::felt_in_view(const std::array<std::int32_t, 3>& ship_axes) const {
    if (sim_->wide() && sim_->viewpoint() == 0)
        return sim_->wide()->in_view(ship_axes);
    return ship_axes;
}

void combat_screen::start_shake(int amplitude, int sign_x, int sign_y) {
    const auto& n = assets_.world_numbers;
    auto& s = impact_shake_;
    // What is left of a shake under way is not cut short by a weaker blow.
    if (s.left > 0 && s.amplitude * s.left / std::max(1, s.total) >= amplitude)
        return;
    s.left = s.total = n.shake_frames;
    s.amplitude = amplitude;
    s.step = 0;
    s.sign_x = sign_x;
    s.sign_y = sign_y;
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
        for (const int entry : blink_.entries()) {
            if (!blink_.has(entry))
                continue;
            const auto c = blink_.at(entry);
            const content::rgb colour = content::palette::from_vga6(c[0], c[1], c[2]);
            r.set_palette(entry, std::span<const content::rgb>(&colour, 1));
        }
        apply_sky_colours(r);
        if (const auto& f = assets_.layout.flight_path; f.shown && f.has_rgb) {
            const content::rgb colour{f.rgb[0], f.rgb[1], f.rgb[2]};
            r.set_palette(f.colour, std::span<const content::rgb>(&colour, 1));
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
    if (!assets_.doors || arrival_updates_ == 0)
        return;
    const int tick = static_cast<int>((arrival_updates_ - 1) * 182065LL / 700000);
    compositor_.doors(*assets_.doors, tick);
    if (after_models_kept_) {
        // (Drawn on the turned-over picture alike, to know which pixels they took.)
        std::swap(compositor_.picture(), after_models_turned_);
        compositor_.doors(*assets_.doors, tick);
        std::swap(compositor_.picture(), after_models_turned_);
    }
}

void combat_screen::draw_scene(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    // A page that was over this cockpit may have left colours of its own (the star chart colours
    // its star in entries the enemy's ships use): the cockpit puts all of its colours back.
    if (std::exchange(covered_, false))
        palette_.restore(r);
    apply_palettes(ctx);
    brushes_kept_ = r.keeps_brushes();
    if (cinematic_now_ >= 0 && sim_->wide()) {
        draw_cinematic_scene(ctx);
        return;
    }
    // In a picture between the ticks (a window that draws on the display's clock) the view flown
    // from is drawn on the render clock, as a view from outside is: every body, the one flown from
    // among them, part of the way between its places at two frames, a frame and a tick late, with
    // what is seen kept to its parts of a unit, so that the eye and what it sees move together and
    // evenly. At a tick it is drawn as the fight stands. (Put back as it was when the picture is
    // made.)
    const auto when = flown_view_place(ctx);
    const bool on_clock = when.has_value();
    std::optional<smoothed_places::scope> on_the_clock;
    if (on_clock) {
        on_the_clock.emplace(sim_->wide()->world_ref(), smoothed_, *when, true);
        // (How far the reading is behind the newest frame, for the dust's glide.)
        dust_behind_ = std::max<std::int64_t>(
            0, (smoothed_.frames() - when->from) * render_clock::one - when->part);
    }
    const drawing_flag clocked(drawing_on_clock_, on_clock);
    const drawing_flag between(drawing_between_, on_clock);
    if (assets_.cockpit && assets_.missile_panel && (sim_->viewpoint() != 0 || flash_clock_ > 0)) {
        draw_missile_scene(ctx);
        return;
    }
    core::stage_scope world(core::stage::world);
    r.clear(0, 0);
    const auto& w = l.window;
    if (assets_.cockpit) {
        const auto readings = panel_readings();
        compositor_.compose_panel(panel_, *assets_.cockpit, readings, assets_.light_colours);
        // The bars of the ship's power, shields, plating and stores, where the layout has them.
        if (assets_.layout.bar_count > 0) {
            bar_readings(assets_.layout, *ship_, readings.fuel, bar_values_, readings.speed,
                         clock_now().day, thrust_needle_);
            bar_overs(assets_.layout, *ship_, bar_overs_);
            compositor_.draw_bars(bar_values_, bar_overs_);
        }
        if (assets_.layout.indicator_count > 0) {
            indicator_values_.assign(static_cast<std::size_t>(assets_.layout.indicator_count), 0);
            for (int i = 0; i < assets_.layout.indicator_count; ++i)
                indicator_values_[static_cast<std::size_t>(i)] =
                    assets_.layout.indicators[static_cast<std::size_t>(i)].index == window_now_;
            compositor_.draw_indicators(indicator_values_);
        }
        if (assets_.layout.dial_count > 0)
            compositor_.draw_dials(assets_.dial_sheets,
                                   dial_states(assets_.layout, &*ship_, readings.fuel,
                                               readings.speed, compass_reading_now(), clock_now(),
                                               thrust_needle_));
        // The stars, before the ships.
        if (sky_on())
            draw_sky(attitude_, dust_, w.x, w.y, w.w, w.h, view_focal());
        else {
            compositor_.streaking_stars(stars_, w.x, w.y, w.w, w.h, streak_percent());
            if (l.dust.count > 0)
                draw_sky(attitude_, dust_, w.x, w.y, w.w, w.h, view_focal());
        }
    } else
        compositor_.clear();
    // (In the meeting on a journey only the stars are in the view: the ships are known by the
    // target's display. A game may have the fleet shown: see `show_the_fleet`.)
    if (ships_in_view()) {
        // (The field of view may have been changed since the window was last set.)
        scene_view_.window = scene_window();
        draw_objects(0, attitude_, scene_window());
    }
    if (assets_.cockpit)
        draw_target_model();
    draw_doors();
    split_after_models();
    compositor_.show(r);
    world.end();
    // The meshes of the view go over the picture, under the sight and the displays.
    if (std::exchange(mesh_layer_ready_, false)) {
        const core::stage_scope blending(core::stage::layer_blend);
        r.place_layer({}, 0, 0, l.space.width, l.space.height, mesh_layer_);
    }
    // (What a presentation of the original games has go over the models: see `keep_after_models`.)
    lay_after_models(r);
    // What the blows did, over the ships, and the marks on the window over that.
    if (passing_ == 0 && !driving())
        draw_hit_effects(r, 0, scene_window());
    draw_death(r, scene_window());
    // The sight.
    // (While the bay's doors open and the refit line is up the sight and the radar are not yet
    // drawn, nor are they while the spindrive runs.)
    const bool leaving_bay =
        !assets_.arrival_banner.empty() && arrival_updates_ * 182065LL / 700000 < 111;
    if (assets_.cockpit && (leaving_bay || driving() || exploding())) {
        // (nothing over the view or in the displays)
    } else if (assets_.cockpit && passing_ > 0) {
        // (No sight; no bracket or radar either, unless the fleet is shown.)
        if (fleet_shown_) {
            render::view window;
            window.origin_x = w.x, window.origin_y = w.y;
            window.max_x = w.w - 1, window.max_y = w.h - 1;
            draw_target_bracket(r, window, w.w / 2, w.h / 2);
            draw_radar(r, 0, l.radar.x, l.radar.y, true);
        }
        draw_target_hull(r);
    } else if (assets_.cockpit) {
        const auto sight = [&] {
            draw_cockpit_sight(r, w.x + (w.w + 1) / 2, w.y + (w.h + 1) / 2, 0,
                               assets_.numbers.hull_sight_range);
        };
        render::view window;
        window.origin_x = w.x, window.origin_y = w.y;
        window.max_x = w.w - 1, window.max_y = w.h - 1;
        // (The flight path marker is first: the target's mark and the sight are over it.)
        if (const auto path = flight_path_now())
            draw_flight_path(r, window, *path, l.flight_path);
        // (A layout's own mark goes under the sight, so that the sight's box is whole where the
        // two cross; the original games' bracket goes over it.)
        const bool under = sim_->wide() && assets_.layout.target_mark.shown;
        if (!under)
            sight();
        draw_target_bracket(r, window, w.w / 2, w.h / 2);
        if (under)
            sight();
        draw_radar(r, 0, l.radar.x, l.radar.y, true);
        draw_target_hull(r);
    } else if (!assets_.cockpit) {
        const int cx = l.plain.view_w / 2, cy = l.plain.view_h / 2;
        r.line({}, {palette_.highlight, render::color_op::replace}, cx - 10, cy, cx - 4, cy);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx + 4, cy, cx + 10, cy);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx, cy - 8, cx, cy - 3);
        r.line({}, {palette_.highlight, render::color_op::replace}, cx, cy + 3, cx, cy + 8);
    }

    if (assets_.cockpit) {
        // A compass's plate: the chosen place's name, or its idle words while the part works (a
        // gauge's: its words for the reading).
        if (assets_.layout.dial_count > 0) {
            const auto compass = compass_reading_now();
            const auto clock = clock_now();
            const auto states =
                dial_states(assets_.layout, &*ship_, 0, 0, compass, clock, thrust_needle_);
            const auto& font =
                assets_.message_font.glyphs.empty() ? ctx.font : assets_.message_font;
            for (int i = 0; i < assets_.layout.dial_count; ++i) {
                const auto& d = assets_.layout.dials[static_cast<std::size_t>(i)];
                const auto& state = states[static_cast<std::size_t>(i)];
                if (!d.plate.has || !state.fitted)
                    continue;
                const bool gauge = d.what != cockpit_dial::kind::compass;
                const std::string words = gauge            ? gauge_plate_words(d, state.reading)
                                          : compass.chosen ? compass.name
                                                           : std::string(d.idle_words());
                if (words.empty())
                    continue;
                render::text_style st;
                st.fg = gauge && d.plate.warn_at >= 0 && state.reading <= d.plate.warn_at
                            ? d.plate.warn_colour
                        : gauge || compass.chosen ? d.plate.colour
                                                  : d.plate.dim_colour;
                // (Centred, the words stand in the middle of the plate's width at every length.)
                const int across = d.plate.centred
                                       ? (d.plate.w - ctx.renderer.text_width(font, words)) / 2
                                       : d.plate.text.x;
                ctx.renderer.draw_text({}, font, st, d.plate.at.x + across,
                                       d.plate.at.y + d.plate.text.y, words);
            }
        }
        // The cockpit shows its state in its instruments; a line goes in the bar under the view.
        const std::string line = message_line();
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
        // The word that names the view, in the window's corner.
        if (!surging_out())
            draw_view_label(ctx.renderer, ctx.font, view_label_x(l), view_label_y(l));
        return;
    }
    const auto me = sim_->at(0);
    const auto status = sim_->status();
    const auto& p = l.plain;
    if (banner_clock_ > 0 && !banner_.empty())
        draw_text(ctx, p.text_x, p.banner_y, banner_, palette_.highlight);
    ui::draw_frame(r, {}, {0, p.view_h, p.view_w, l.space.height - p.view_h}, palette_.frame);
    int enemies = 0;
    for (int i = 2; i < sim_->count(); ++i) {
        const auto o = sim_->at(i);
        if (o.state() != 0 && is_enemy_ship(o) && !(o.owner & 0x80))
            ++enemies;
    }
    draw_text(
        ctx, p.text_x, p.view_h + p.lines[0],
        "SPEED " + std::to_string(me.speed) + "  SHIELD " + std::to_string(status.shield_front) +
            (status.shield_front_extra > 0 ? "+" + std::to_string(status.shield_front_extra) + "%"
                                           : std::string()) +
            "/" + std::to_string(status.shield_back) +
            (status.shield_back_extra > 0 ? "+" + std::to_string(status.shield_back_extra) + "%"
                                          : std::string()) +
            "  SYSTEMS " + std::to_string(ship_->fitted_count()) + "  " + assets_.enemy_name + " " +
            std::to_string(enemies) + "  SCORE " + std::to_string(status.score),
        palette_.highlight);
    draw_text(ctx, p.text_x, p.view_h + p.lines[1],
              "MISSILES " + std::to_string(carried_craft()) + "  " + target_text(), palette_.text);
    if (won_)
        draw_text(ctx, p.text_x, p.view_h + p.lines[2],
                  status.phase == 3   ? "THE ENEMY HAS RETREATED  S SPINDRIVE  N NAVIGATE"
                  : status.phase == 4 ? "THE ALIENS HAVE DEPARTED  S SPINDRIVE  N NAVIGATE"
                                      : "ALL ENEMY SHIPS DESTROYED  S SPINDRIVE  N NAVIGATE",
                  palette_.text);
    else
        draw_text(ctx, p.text_x, p.view_h + p.lines[2],
                  "SPACE GUN  K G D MISSILES  T TARGET  J JETTISON  N NAVIGATE", palette_.dim);
}

} // namespace starspeed::games::screens
