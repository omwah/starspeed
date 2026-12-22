// What the cockpit of a fight in the wide world adds to the shared cockpit (see
// `wide_combat_screen`).
#include "games/common/screens/wide_combat_screen.h"

#include "games/common/combat/fight_pace.h"
#include "games/common/combat/wide/wide_math.h"
#include "games/common/flight/projection.h"
#include "games/common/screens/system_look.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>

namespace starspeed::games::screens {

namespace {
constexpr int ticks_per_frame = combat_ticks_per_frame;
const flight::frame_timing timing = flight::measure_frame(ticks_per_frame);
/// The sound of a thing blown apart, by the number the fight makes it with.
constexpr int explosion_sound = 9;
/// A flag of the screen set for as long as a picture is being drawn, and cleared after it.
struct drawing_flag {
    bool& flag;
    drawing_flag(bool& f, bool on) : flag(f) { flag = flag || on; }
    ~drawing_flag() { flag = false; }
    drawing_flag(const drawing_flag&) = delete;
    drawing_flag& operator=(const drawing_flag&) = delete;
};
} // namespace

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

std::unique_ptr<combat::fight_sim> wide_combat_screen::make_fight(const assets& a, core::rng* rng) {
    if (!a.empty && a.species && !a.species->flies_wide())
        throw std::logic_error("the species has no rules for a wide fight");
    return std::make_unique<combat::wide_fight>(fight_environment(a, rng), a.world_numbers);
}

wide_combat_screen::wide_combat_screen(assets a, core::shared_rng chance)
    : combat_screen(std::move(a), std::move(chance), make_fight),
      wide_view_(*painter_, compositor_) {
    blow_view_.set_effects(assets_.effects);
    blow_view_.set_art(assets_.sprites);
    burst_view_.set_effects(assets_.effects);
    burst_view_.set_art(assets_.sprites);
    start();
}

int wide_combat_screen::speed_percent() const {
    return sim_->wide()->world_ref().numbers().player_speed_percent;
}

bool wide_combat_screen::thrust_fight() const {
    return sim_->wide()->world_ref().numbers().thrust_accel > 0;
}

void wide_combat_screen::turn_percent_set(int percent) {
    sim_->wide()->world_ref().set_player_turn_percent(percent);
}

void wide_combat_screen::drive_percent_set(int percent) {
    sim_->wide()->world_ref().player_drive_percent = percent;
}

bool wide_combat_screen::world_blows_shake() const {
    return assets_.world_numbers.shake_frames > 0;
}

bool wide_combat_screen::has_attitude_hold() const {
    return sim_->wide()->world_ref().numbers().hold_torque > 0;
}

int wide_combat_screen::thruster_use() const {
    return sim_->wide()->world_ref().thruster_use();
}

bool wide_combat_screen::seen_from_free_eye() const {
    return sim_->wide()->eye_is_free(sim_->viewpoint());
}

std::array<std::int32_t, 3>
wide_combat_screen::felt_in_view(const std::array<std::int32_t, 3>& ship_axes) const {
    if (sim_->viewpoint() == 0)
        return sim_->wide()->in_view(ship_axes);
    return ship_axes;
}

bool wide_combat_screen::mark_under_sight() const {
    return assets_.layout.target_mark.shown;
}

void wide_combat_screen::clock_ticks() {
    // (The clock of the views from outside counts the ticks of the fight's clock, not the game's:
    // a tick in which the fight's clock stands (a warning, a meeting, a blow in the drive, a page
    // over the cockpit) moves nothing, and the frames after it come as they would have.)
    ++outside_tick_;
}

void wide_combat_screen::stepped() {
    outside_clock_.step(outside_tick_);
}

std::string wide_combat_screen::docked_line(int body) const {
    // (The body's own words, if it has them, before the pack's.)
    std::string said = assets_.docked;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k)
        if (scenery_index_[k] == body && assets_.scenery_bodies.items[k].dock &&
            !assets_.scenery_bodies.items[k].dock->docked.empty())
            said = assets_.scenery_bodies.items[k].dock->docked;
    return said;
}

void wide_combat_screen::explosion_begins() {
    death_burst_ = burst_view_;
    death_burst_.clear();
    // The loss is shown from outside where the game has a view for it.
    begin_shot({cinematic_event::destroyed, -1});
}

void wide_combat_screen::death_bursts_step() {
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

void wide_combat_screen::draw_death(render::renderer& r, const space3d::view_window& window) const {
    if (dying_ < 0 || !assets_.math)
        return;
    // (The bursts are placed before the eye, whichever way it looks.)
    death_burst_.draw(r, {}, flight::matrix_from_angles(*assets_.math, 0, 0, 0), window,
                      assets_.layout.square_models);
}

void wide_combat_screen::draw_view(screen_context& ctx) {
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
    draw_flown_view(ctx);
}

// The bodies of the system the fight is in, put in the fight's space (the pack's scenery_bodies
// must allow them all; else none is placed and none is seen), and the world and sun of its sky in
// the fight's sky (sky_bodies the same). Not while the spindrive runs.
void wide_combat_screen::place_scenery_bodies() {
    const auto& set = assets_.scenery_bodies;
    const auto& sky = assets_.scenery_sky;
    auto* const fight = sim_->wide();
    // (What is in the space is the pack's to say, not the renderer's: a game that draws no meshes
    // has the same bodies in the same places, and does not show them.)
    if (!fight || (set.items.empty() && sky.items.empty()) || assets_.drive_frames > 0 ||
        assets_.world_numbers.scenery_bodies < static_cast<int>(set.items.size()) ||
        assets_.world_numbers.sky_bodies < static_cast<int>(sky.items.size()))
        return;
    auto placed = place_system(fight->world_ref(), set, sky, timing.rate);
    scenery_index_ = std::move(placed.scenery);
    sky_index_ = std::move(placed.sky);
}

void wide_combat_screen::track_forward_view() {
    // (Drawing only: the frame the forward view came on at is read by the label's fade and by
    // nothing else.)
    if (!sim_->wide())
        return;
    const bool forward =
        view_label_for(assets_.view_words, assets_.layout, sim_->viewpoint(), window_now_).dim;
    if (!forward) {
        fore_since_ = -1;
    } else if (fore_since_ < 0 || window_now_ != fore_window_) {
        // (Each switch to the forward view starts its time anew, a press of the window key from the
        // eye's own view too.)
        fore_since_ = frames_;
        fore_window_ = window_now_;
    }
}

void wide_combat_screen::note_frame_begins() {
    // (Where the bodies stand as the frame begins: the views from outside, and the view flown
    // from in a picture between the ticks, draw them on from there until the next frame, a frame
    // late.)
    if (sim_->wide())
        smoothed_.keep(sim_->wide()->world_ref());
}

void wide_combat_screen::note_frame_ran() {
    // (The frame the world now stands at, on the render clock.)
    if (sim_->wide())
        outside_clock_.frame_ran(smoothed_.frames(), outside_tick_);
}

bool wide_combat_screen::world_on_clock() const {
    return sim_->wide() && dying_ < 0 && !exploding() && !smoothed_.empty() &&
           outside_clock_.ready();
}

std::optional<combat::wide::vec>
wide_combat_screen::drawn_in_picture(int index, const screen_context& ctx) const {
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

std::optional<combat::wide::vec> wide_combat_screen::drawn_at(int index, std::int32_t part) const {
    if (!sim_->wide() || index < 0 || index >= sim_->wide()->world_ref().count)
        return std::nullopt;
    const auto& b = sim_->wide()->world_ref().bodies[static_cast<std::size_t>(index)];
    if (cinematic_now_ >= 0 || (part < render_clock::one && world_on_clock()))
        if (const auto shown =
                smoothed_.blend(static_cast<std::size_t>(index), b, outside_place(part)))
            return shown->at;
    return b.at;
}

std::optional<combat::wide::mat> wide_combat_screen::drawn_attitude(int index,
                                                                    std::int32_t part) const {
    if (!sim_->wide() || index < 0 || index >= sim_->wide()->world_ref().count)
        return std::nullopt;
    const auto& b = sim_->wide()->world_ref().bodies[static_cast<std::size_t>(index)];
    if (cinematic_now_ >= 0 || (part < render_clock::one && world_on_clock()))
        if (const auto shown =
                smoothed_.blend(static_cast<std::size_t>(index), b, outside_place(part)))
            return shown->facing;
    return b.facing;
}

void wide_combat_screen::next_window() {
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

void wide_combat_screen::sync_window() {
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

bool wide_combat_screen::hostile_near() const {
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

void wide_combat_screen::tell_docking(int what, int body) const {
    if (!assets_.on_docking)
        return;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k)
        if (scenery_index_[k] == body) {
            assets_.on_docking(what, assets_.scenery_bodies.items[k].id);
            return;
        }
}

void wide_combat_screen::gunner_frame() {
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

void wide_combat_screen::wingman_frame() {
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

void wide_combat_screen::wingman_tug_frame() {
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

// The ship's whole motion in the slider's units, which are `slider_speed`'s.
std::optional<true_speed_reading> wide_combat_screen::true_speed_now() const {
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

// Where the chosen destination lies from the ship, as the compass reads it: its direction in the
// world, turned into the ship's own axes by the camera the view uses, then the angle round from
// the nose in the ship's level plane and the angle above it. Only the wide world has a camera in
// whole numbers, so only it has a compass; any other fight reads no place.
compass_reading wide_combat_screen::compass_reading_now() const {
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

bool wide_combat_screen::hit_effects_shown() const {
    return sim_->wide() && assets_.world_numbers.hit_effects != 0 && blow_view_.has_effects() &&
           (!assets_.hit_effects_on || *assets_.hit_effects_on);
}

void wide_combat_screen::draw_view_label(render::renderer& r, const content::font& big, int x,
                                         int y) {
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
        // The forward view's word fades out after its seconds in that view: in steps of ever darker
        // entries over the last second, or just gone where the palette has none darker. The frames
        // are the screen's own (15 a second).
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
                    shown = ramp[static_cast<std::size_t>((elapsed - (total - ramp_frames)) *
                                                          steps / ramp_frames)];
            }
        }
    }
    render::text_style st;
    st.fg = static_cast<std::uint8_t>(shown);
    const auto& small = assets_.message_font.glyphs.empty() ? big : assets_.message_font;
    r.draw_text({}, l.view_label.font == 1 ? big : small, st, x, y, label.text);
}

void wide_combat_screen::show_strikes() {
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

void wide_combat_screen::draw_hit_effects(render::renderer& r, int eye,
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

/// The flight path marker's place: the velocity of the ship's centre through the camera of the view
/// that is drawn (a window's, where the view looks out of one). It only reads the fight.
std::optional<flight_path_place> wide_combat_screen::flight_path_now() const {
    const auto& l = assets_.layout;
    const auto* const fight = sim_->wide();
    if (!l.flight_path.shown || !fight)
        return std::nullopt;
    const auto& world = fight->world_ref();
    if (world.motion_by_nose(0).speed <
        combat::at_pace(l.flight_path.least_speed, assets_.world_numbers.pace_percent))
        return std::nullopt;
    const auto v = world.velocity_of(world.bodies[0]);
    const auto going = flight::camera_vector(fight->view_projection(0), v.x, v.y, v.z);
    return place_flight_path(going, l.window.w, l.window.h, view_focal(), l.square_models,
                             l.flight_path.inset);
}

} // namespace starspeed::games::screens
