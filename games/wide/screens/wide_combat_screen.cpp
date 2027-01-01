// What the cockpit of a fight in the wide world adds to the shared cockpit (see
// `wide_combat_screen`).
#include "games/wide/screens/wide_combat_screen.h"

#include "core/frame_stages.h"
#include "core/words.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/flight/projection.h"
#include "games/wide/combat/wide_alliance.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/screens/free_input.h"
#include "games/wide/screens/photo.h"
#include "games/wide/screens/port_readout.h"
#include "games/wide/screens/real_turns.h"
#include "games/wide/screens/system_look.h"
#include "games/wide/screens/wide_marks.h"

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
// (The views from outside count the frames at the clock's average rate: 6 ticks of 7 run it, a
// frame every 4 of them.)
static_assert(render_clock::fight_frames * combat_screen::clock_skip_ticks * ticks_per_frame ==
              render_clock::fight_ticks * (combat_screen::clock_skip_ticks - 1));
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
    // (The target display looks down from the same slant as the base gives it, unrounded.)
    if (assets_.cockpit)
        target_view_.real_camera = real_rotation_zyx(0, 0x1000, 0);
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

void wide_combat_screen::toggle_hold() {
    if (has_attitude_hold()) {
        hold_on_ = !hold_on_;
        const auto& words = hold_on_ ? assets_.hold_on : assets_.hold_off;
        banner_ = !words.empty() ? words
                  : hold_on_     ? core::tr("wide_combat_screen.attitude_hold_on")
                                 : core::tr("wide_combat_screen.attitude_hold_off");
        banner_clock_ = 3 * 15;
    }
}

void wide_combat_screen::toggle_assist() {
    if (thrust_fight()) {
        assist_on_ = !assist_on_;
        const auto& words = assist_on_ ? assets_.assist_on : assets_.assist_off;
        banner_ = !words.empty() ? words
                  : assist_on_   ? core::tr("wide_combat_screen.flight_assist_on")
                                 : core::tr("wide_combat_screen.flight_assist_off");
        banner_clock_ = 3 * 15;
    }
}

void wide_combat_screen::ease_thrust_needle() {
    // (Thousandths of the dial its needle falls in a frame once the use is less: it rises with the
    // use at once and eases back after a release.)
    constexpr int thrust_needle_fall = 50;
    thrust_needle_ = std::max(thruster_use(), thrust_needle_ - thrust_needle_fall);
}

void wide_combat_screen::shake_ages() {
    if (impact_shake_.left > 0)
        --impact_shake_.left, ++impact_shake_.step;
}

void wide_combat_screen::scrape_ages() {
    if (scrape_gap_ > 0)
        --scrape_gap_;
}

void wide_combat_screen::explosion_shake() {
    impact_shake_.left = impact_shake_.total = death_frames / 2;
    impact_shake_.amplitude = std::max(24, 2 * assets_.world_numbers.shake_most);
    impact_shake_.step = 0;
    impact_shake_.sign_x = impact_shake_.sign_y = 1;
}

std::pair<int, int> wide_combat_screen::impact_shake_offset() const {
    const auto& s = impact_shake_;
    if (s.left <= 0 || s.total <= 0)
        return {0, 0};
    // (A jolt of the ship is felt in its cockpit: a view from a free eye outside it does not
    // shake.)
    if (seen_from_free_eye())
        return {0, 0};
    // The amplitude falls in a straight line to nothing over the blow's frames.
    // (The pattern is `cockpit_compositor::shake_offset`'s: nothing in it is random, and the
    // fight's generator is not used.)
    const int size = s.amplitude * s.left / s.total;
    return cockpit_compositor::shake_offset(s.step, size, s.sign_x, s.sign_y);
}

void wide_combat_screen::take_impact(int bits, const combat::impact* blow) {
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
    // (A station's hull hurts from its own, lower speed, and marks its blow so.)
    if (blow && blow->strength < n.damage_floor_speed && (bits & 0x800) == 0)
        return;
    // The first jolt goes away from the blow: a blow from the right throws the view to the left,
    // one from above throws it down (with no side to it the pattern starts one way).
    // (In the view's own axes: out of the aft window a blow from the ship's right comes from the
    // view's left.)
    const auto from = blow ? felt_in_view(blow->direction) : std::array<std::int32_t, 3>{};
    start_shake(n.shake_least + (n.shake_most - n.shake_least) * strength / 255,
                blow && from[0] > 0 ? -1 : 1, blow && from[2] > 0 ? 1 : -1);
}

void wide_combat_screen::start_shake(int amplitude, int sign_x, int sign_y) {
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

std::string wide_combat_screen::docked_line(int body, int port) const {
    // (The port's own words, if it has them, before the pack's.)
    std::string said = assets_.docked;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k) {
        const auto& ports = assets_.scenery_bodies.items[k].ports;
        if (scenery_index_[k] == body && port >= 0 &&
            static_cast<std::size_t>(port) < ports.size() &&
            !ports[static_cast<std::size_t>(port)].docked.empty())
            said = ports[static_cast<std::size_t>(port)].docked;
    }
    return said;
}

std::optional<long long> wide_combat_screen::distance_to_port(std::string_view port) const {
    const auto* const wide = sim_->wide();
    if (!wide)
        return std::nullopt;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k) {
        const auto& ports = assets_.scenery_bodies.items[k].ports;
        for (std::size_t p = 0; p < ports.size(); ++p)
            if (ports[p].id == port)
                if (const auto range =
                        wide->world_ref().port_range_of(scenery_index_[k], static_cast<int>(p)))
                    return range->distance / 256; // (fine units)
    }
    return std::nullopt;
}

std::optional<wide_combat_screen::assets::held_port> wide_combat_screen::held_now() const {
    const auto* const wide = sim_->wide();
    const auto at = wide ? wide->world_ref().clamped_to() : std::nullopt;
    if (!at)
        return std::nullopt;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k) {
        const auto& item = assets_.scenery_bodies.items[k];
        if (scenery_index_[k] == at->body && static_cast<std::size_t>(at->port) < item.ports.size())
            return assets::held_port{item.id, item.ports[static_cast<std::size_t>(at->port)].id};
    }
    return std::nullopt;
}

bool wide_combat_screen::release_port() {
    auto* const wide = sim_->wide();
    return wide && wide->world_ref().release_clamp();
}

std::optional<std::pair<std::string, std::string>> wide_combat_screen::boarding_room() const {
    const auto held = held_now();
    if (!held)
        return std::nullopt;
    for (const auto& item : assets_.scenery_bodies.items)
        for (const auto& port : item.ports)
            if (item.id == held->body && port.id == held->port && !port.board_room.empty())
                return std::pair{port.board_room, port.board_entry};
    return std::nullopt;
}

bool wide_combat_screen::dock_now(const assets::held_port& port) {
    come_out_at_once();
    assets_.start_held = port;
    hold_as_before();
    const auto held = held_now();
    if (!held || held->body != port.body || held->port != port.port)
        return false;
    throttle_.target = 0;
    thrust_throttle_ = 0;
    return true;
}

void wide_combat_screen::hold_as_before() {
    if (!assets_.start_held)
        return;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k) {
        const auto& item = assets_.scenery_bodies.items[k];
        for (std::size_t port = 0; item.id == assets_.start_held->body && port < item.ports.size();
             ++port)
            if (item.ports[port].id == assets_.start_held->port &&
                sim_->wide()->world_ref().dock_at(scenery_index_[k], static_cast<int>(port)))
                began_held_ = {scenery_index_[k], static_cast<int>(port)};
    }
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
    const auto& places = outside_now() ? death_places_outside : death_places;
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
    if (!particles_on())
        return;
    // (Laid out about the wreck, or before the eye, whose picture the bursts are drawn in.)
    const auto& world = wide->world_ref();
    const bool outside = outside_now();
    const auto from = outside ? world.bodies[0].at : world.view_eye_at(0);
    const auto facing = outside ? world.bodies[0].facing : world.view_facing(0);
    for (const auto& it : death_burst_.items()) {
        if (it.age != 0)
            continue;
        const auto way = combat::wide::rotate(facing, {it.where[0], it.where[1], it.where[2]});
        particles_.blast(assets_.effects->destroyed[it.look],
                         {from.x + way.x, from.y + way.y, from.z + way.z}, {}, particle_frame());
    }
}

void wide_combat_screen::draw_death(render::renderer& r, const space3d::view_window& window) const {
    // (The last of the picture that ships hide.)
    auto hulls = std::exchange(hulls_, {});
    if (dying_ < 0 || !assets_.math)
        return;
    // (The bursts are placed before the eye, whichever way it looks.)
    death_burst_.draw(r, {}, flight::matrix_from_angles(*assets_.math, 0, 0, 0), window,
                      assets_.layout.square_models, nullptr, in_particles_, &hulls);
}

bool wide_combat_screen::film_possible() const {
    return sim_->wide() && assets_.cockpit && !cinematic_blocked() && !photo_ && !call_full();
}

void wide_combat_screen::film_step(free_camera& camera, const free_camera_input& in) {
    auto& world = sim_->wide()->world_ref();
    const smoothed_places::scope drawn(world, smoothed_, outside_place());
    const int viewer = film_viewer();
    camera.step(in, anchor_of(viewer), world_hulls(world, viewer), camera_ticks_per_second());
}

void wide_combat_screen::draw(screen_context& ctx) {
    // (Seen from a film's camera: the world alone, as in a cinematic view.)
    if (filmed()) {
        take_stars();
        draw_scene(ctx);
        return;
    }
    combat_screen::draw(ctx);
    // (In a cinematic view the readout is drawn with the view.)
    if (assets_.cockpit && !outside_now() && assets_.layout.dock_readout && sim_->viewpoint() == 0)
        draw_port_readout(ctx, *assets_.layout.dock_readout);
}

void wide_combat_screen::draw_port_readout(screen_context& ctx,
                                           const port_readout_place& place) const {
    const auto* const wide = sim_->wide();
    if (!wide || dying_ >= 0)
        return;
    const auto reading = wide->world_ref().read_port();
    if (!reading)
        return;
    screens::draw_port_readout(
        ctx.renderer, assets_.message_font.glyphs.empty() ? ctx.font : assets_.message_font, place,
        assets_.port_words, *reading, timing.rate);
}

void wide_combat_screen::draw_view(screen_context& ctx) {
    if (outside_now() || filmed()) {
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
    particles_at_ = on_clock ? static_cast<double>(when->from) + when->part / 65536.0
                             : static_cast<double>(particle_frame());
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
    hold_as_before();
}

std::optional<content::image> wide_combat_screen::outside_picture(std::string_view on,
                                                                  const outside_look& place) {
    int host = on == "ship" ? 0 : -1;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k)
        if (assets_.scenery_bodies.items[k].id == on)
            host = scenery_index_[k];
    auto* const fight = sim_->wide();
    if (host < 0 || !fight)
        return std::nullopt;
    particles_at_ = static_cast<double>(particle_frame()); // (as things stand)
    outside_assets with;
    with.view = wide_view_.assets();
    with.lights = lights_source();
    with.presentation = assets_.player.presentation;
    with.trig = assets_.player.trig.get();
    with.colours = palette_colours_;
    with.tipped = {assets_.species ? assets_.species->number() : -1, assets_.traits.view_tipped};
    for (std::size_t i = 0; i < assets_.allies.size() && i < with.tipped.more.size(); ++i)
        with.tipped.more[i] = {assets_.allies[i].species, assets_.allies[i].traits.view_tipped};
    return outside_view(*fight, with, {.body = host}, place);
}

std::optional<wide_combat_screen::approach_view> wide_combat_screen::approach_view_now() const {
    if (!cinematic_possible() || sim_->viewpoint() != 0 || hostile_near())
        return std::nullopt;
    const auto reading = sim_->wide()->world_ref().read_port();
    if (!reading)
        return std::nullopt;
    const auto& views = assets_.cinematic->views;
    // (The port's own `camera`, else the first view that names the approach.)
    std::string camera;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k) {
        const auto& ports = assets_.scenery_bodies.items[k].ports;
        if (scenery_index_[k] == reading->port.body &&
            static_cast<std::size_t>(reading->port.port) < ports.size())
            camera = ports[static_cast<std::size_t>(reading->port.port)].camera;
    }
    for (std::size_t i = 0; !camera.empty() && i < views.size(); ++i)
        if (views[i].id == camera && cinematic_fits(views[i]))
            return approach_view{static_cast<int>(i), reading->port};
    for (std::size_t i = 0; i < views.size(); ++i)
        if (cinematic_fits(views[i]) && std::ranges::any_of(views[i].autos, [](const auto& t) {
                return t.on == cinematic_event::dock_approach;
            }))
            return approach_view{static_cast<int>(i), reading->port};
    return std::nullopt;
}

bool wide_combat_screen::approach_over() const {
    if (!approach_)
        return false;
    const auto& world = sim_->wide()->world_ref();
    const auto range = world.port_range_of(approach_->body, approach_->port);
    // (A quarter beyond the guide: a ship that hovers at the edge keeps its view.)
    return !range || range->distance > range->guide + range->guide / 4 ||
           world.is_docked(approach_->body, approach_->port) || hostile_near();
}

std::optional<combat::wide::vec> wide_combat_screen::docking_mark() const {
    const auto* const wide = sim_->wide();
    if (!wide)
        return std::nullopt;
    const auto& world = wide->world_ref();
    auto at = world.clamped_to();
    if (!at)
        if (const auto reading = world.read_port())
            at = reading->port;
    for (const auto& port : world.docking_ports())
        if (!at && world.is_docked(port.body, port.port))
            at = port;
    const auto place = at ? world.dock_place_of(at->body, at->port) : std::nullopt;
    if (!place)
        return std::nullopt;
    return combat::wide::vec{static_cast<std::int32_t>(place->at.x),
                             static_cast<std::int32_t>(place->at.y),
                             static_cast<std::int32_t>(place->at.z)};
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
    // (Coming out of the drive, the last frame of it leaves the ship standing in the system.)
    if (std::exchange(was_coming_in_, coming_in()) && !was_coming_in_)
        moves_.tell(0, supply::flight_cue::arrive);
    move_models();
    note_particles();
}

std::int64_t wide_combat_screen::particle_frame() const {
    return smoothed_.frames() + std::max(0, dying_) + photo_frames_;
}

bool wide_combat_screen::particles_on() const {
    const auto* const drawing = assets_.player.presentation;
    return particles_.has_kinds() && assets_.lighting->particles > 0 && sim_->wide() && drawing &&
           drawing->draws_meshes() && view_lights_.level() != settings::lights_choice::off;
}

void wide_combat_screen::note_particles() {
    if (!particles_on()) {
        // (Switched on again, a steady emitter begins as if it had been running.)
        particles_.clear();
        return;
    }
    flight_particles::parts_of parts;
    if (assets_.model_moves)
        parts = [this](int body) {
            return parts_of_body(body, static_cast<double>(particle_frame()));
        };
    particles_.note(
        sim_->wide()->world_ref(), particle_frame(), ship_damage(),
        [this](std::uint16_t model) { return view_lights_.emitters_of(model); }, parts);
}

int wide_combat_screen::ship_damage() const {
    const auto* const ship = std::as_const(*ship_).declared();
    return ship && ship->layout && ship->layout->hull
               ? std::clamp(combat::ship_shape::full_hull - ship->hull, 0, 100)
               : 0;
}

// ---- the movements of the models ----------------------------------------------------------------

std::optional<std::pair<std::string, std::string>>
wide_combat_screen::model_of_body(int body) const {
    if (!assets_.model_names)
        return std::nullopt;
    const auto named =
        [this](const std::string& set,
               std::size_t mesh) -> std::optional<std::pair<std::string, std::string>> {
        auto names = assets_.model_names(set);
        if (mesh >= names.size())
            return std::nullopt;
        return std::pair{set, std::move(names[mesh])};
    };
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k)
        if (scenery_index_[k] == body)
            return named(assets_.scenery_bodies.set,
                         static_cast<std::size_t>(assets_.scenery_bodies.items[k].mesh));
    const auto& b = sim_->wide()->world_ref().bodies[static_cast<std::size_t>(body)];
    const auto* const set =
        b.category == 8 || (b.model & 0x80) ? nullptr : wide_view_.assets().catalog_of(b.model);
    return set ? named(set->name, b.model & 0x7F) : std::nullopt;
}

flight_moves::moves wide_combat_screen::moves_of_body(int body) {
    const auto& b = sim_->wide()->world_ref().bodies[static_cast<std::size_t>(body)];
    // (The model of a ship is known by its number, and of a body of the scenery by its place.)
    const auto [at, added] = model_moves_.try_emplace(b.category == 8 ? -1 - body : b.model);
    if (added)
        if (const auto model = model_of_body(body))
            at->second = assets_.model_moves(model->first, model->second, true);
    return at->second;
}

void wide_combat_screen::move_models() {
    if (!assets_.model_moves || !sim_->wide())
        return;
    const auto& world = sim_->wide()->world_ref();
    const auto come = moves_.step({world, particle_frame(), ship_damage(), holds_a_fight()},
                                  [this](int body) { return moves_of_body(body); });
    // (A moment photo mode steps on to has not come yet: nothing hears of it.)
    if (photo_held_)
        return;
    for (const auto& one : come) {
        // (Heard is what the pilot flies, and the port that holds the ship.)
        if (!one.mark.sound.empty() &&
            (one.body == 0 || one.body == sim_->viewpoint() || world.is_docked(one.body)))
            cues_.emplace_back(one.mark.sound);
        if (!assets_.on_mark)
            continue;
        std::string id = one.body == 0 ? "ship" : "";
        for (std::size_t k = 0;
             k < scenery_index_.size() && k < assets_.scenery_bodies.items.size(); ++k)
            if (scenery_index_[k] == one.body)
                id = assets_.scenery_bodies.items[k].id;
        assets_.on_mark(one.body, id, one.clip, one.id, one.mark.name);
    }
}

std::optional<present::model_pose> wide_combat_screen::pose_of_body(int body, double frames) const {
    const auto& world = sim_->wide()->world_ref();
    if (moves_.empty() || body < 0 || body >= world.count)
        return std::nullopt;
    return moves_.pose(body, world.bodies[static_cast<std::size_t>(body)], frames);
}

std::unique_ptr<present::carried_parts> wide_combat_screen::parts_of_body(int body,
                                                                          double frames) const {
    const auto pose = pose_of_body(body, frames);
    if (!pose)
        return nullptr;
    const auto own =
        moves_.of_body(body, sim_->wide()->world_ref().bodies[static_cast<std::size_t>(body)]);
    if (!own || !own->motion)
        return nullptr;
    auto parts = std::make_unique<present::carried_parts>(*own->motion,
                                                          static_cast<float>(own->scale), *pose);
    parts->keep(own);
    return parts;
}

model_answer wide_combat_screen::order_model(const model_order& order) {
    const auto* const wide = sim_->wide();
    if (!assets_.model_moves || !wide)
        return combat_screen::order_model(order);
    const auto& world = wide->world_ref();
    int body = -1;
    if (const auto* const id = std::get_if<std::string>(&order.body)) {
        if (*id == "ship")
            body = 0;
        for (std::size_t k = 0;
             k < scenery_index_.size() && k < assets_.scenery_bodies.items.size(); ++k)
            if (assets_.scenery_bodies.items[k].id == *id)
                body = scenery_index_[k];
    } else {
        body = std::get<int>(order.body);
    }
    const auto model =
        body >= 0 && body < world.count && world.bodies[static_cast<std::size_t>(body)].state() != 0
            ? model_of_body(body)
            : std::nullopt;
    if (!model)
        return {model_answer::result::not_now,
                core::tr("flight_moves.no_such_body",
                         {std::holds_alternative<int>(order.body)
                              ? std::to_string(std::get<int>(order.body))
                              : "\"" + std::get<std::string>(order.body) + "\""})};
    const auto& b = world.bodies[static_cast<std::size_t>(body)];
    auto own = moves_.of_body(body, b);
    if (!own)
        own = assets_.model_moves(model->first, model->second, false);
    return moves_.take(order, world, body, own, "'" + model->first + ":" + model->second + "'");
}

std::vector<burst_effects::blast> wide_combat_screen::blasts_now() const {
    const auto& world = sim_->wide()->world_ref();
    std::vector<burst_effects::blast> blasts;
    for (int i = 0; i < world.count; ++i) {
        const auto& b = world.bodies[static_cast<std::size_t>(i)];
        if (b.state() != 0x8000)
            continue;
        const auto v = world.velocity_of(b);
        blasts.push_back({i, b.timer, {b.at.x, b.at.y, b.at.z}, {v.x, v.y, v.z}, b.radius});
    }
    return blasts;
}

void wide_combat_screen::bursts_of_blasts(const burst_effects& shown) {
    if (particles_on() && assets_.effects)
        particles_.blasts(*assets_.effects, shown, particle_frame());
}

void wide_combat_screen::burst_of_blow(const combat::strike& blow) {
    if (!particles_on())
        return;
    const auto& look =
        assets_.effects->look(static_cast<int>(blow.how), static_cast<int>(blow.what), blow.ours);
    if (look.particles.empty())
        return;
    const auto& world = sim_->wide()->world_ref();
    const auto model = world.bodies[static_cast<std::size_t>(blow.victim)].model;
    std::optional<combat::hit_box> box;
    if (assets_.boxes && blow.box >= 0) {
        const auto boxes =
            assets_.boxes->boxes_for(model, wide_view_.assets().box_species_of(model));
        if (static_cast<std::size_t>(blow.box) < boxes.size())
            box = boxes[static_cast<std::size_t>(blow.box)];
    }
    particles_.blow(look.particles, blow, world, box, particle_frame());
}

std::vector<present::view_particle> wide_combat_screen::particles_seen(int eye) const {
    // (Coming out of the drive everything is drawn farther on than it is.)
    if (!particles_on() || held_back() != 0)
        return {};
    const auto& wide = *sim_->wide();
    const auto level = view_lights_.level();
    return particles_.at(particles_at_, wide.world_ref().view_eye_at(eye),
                         particle_density(*assets_.lighting, level), 2 * most_particles(level),
                         wide.eye_is_free(eye) ? -1
                         : eye < 2             ? 0
                                               : eye);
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
    const auto when = cinematic_now_ >= 0 || free_on_
                          ? std::optional(outside_place(picture_part(ctx)))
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
    if (cinematic_now_ >= 0 || free_on_ || (part < render_clock::one && world_on_clock()))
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
    if (cinematic_now_ >= 0 || free_on_ || (part < render_clock::one && world_on_clock()))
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

bool wide_combat_screen::looks_ahead() const {
    const auto& l = assets_.layout;
    if (window_now_ < 0 || window_now_ >= l.window_count)
        return true;
    const auto& w = l.windows[static_cast<std::size_t>(window_now_)];
    return w.yaw == 0 && w.pitch == 0;
}

void wide_combat_screen::look_ahead() {
    if (looks_ahead())
        return;
    window_now_ = -1;
    sync_window();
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

void wide_combat_screen::tell_docking(int what, int body, int port) const {
    if (!assets_.on_docking)
        return;
    for (std::size_t k = 0; k < scenery_index_.size() && k < assets_.scenery_bodies.items.size();
         ++k)
        if (scenery_index_[k] == body) {
            const auto& item = assets_.scenery_bodies.items[k];
            const auto at = static_cast<std::size_t>(port);
            assets_.on_docking(what, item.id,
                               at < item.ports.size() ? item.ports[at].id : std::string());
            return;
        }
}

void wide_combat_screen::before_step(combat::frame_input& in) {
    auto& world = sim_->wide()->world_ref();
    if (thrust_fight()) {
        // (The engines are at work, or the ship is moving any way at all: its speed along the
        // nose is only what goes forward.)
        const auto v = world.velocity_of(world.bodies[0]);
        in.power = in.power || throttle_.target > 0 || v.x != 0 || v.y != 0 || v.z != 0;
    }
    world.hold_player = hold_on_;
    // (The minds in this order, before the step: the turret's, the fighter's, the fighter's hold of
    // the ship.)
    gunner_frame();
    wingman_frame();
    wingman_tug_frame();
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
    st.fg = render::ink(shown);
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
        burst_view_.step(blasts_now());
        bursts_of_blasts(burst_view_);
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
            burst_of_blow(blow);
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

std::vector<std::pair<std::array<std::int32_t, 3>, int>> wide_combat_screen::blows_seen() const {
    std::vector<std::pair<std::array<std::int32_t, 3>, int>> out;
    // (Not in a moment photo mode has stepped on from: its flashes are not drawn there.)
    if (!hit_effects_shown() || photo_held_)
        return out;
    const auto& world = sim_->wide()->world_ref();
    for (const auto& it : blow_view_.items()) {
        const auto& b = world.bodies[static_cast<std::size_t>(it.victim)];
        const bool carried = blows_follow() && b.state() != 0;
        out.emplace_back(carried ? std::array<std::int32_t, 3>{b.at.x + it.offset[0],
                                                               b.at.y + it.offset[1],
                                                               b.at.z + it.offset[2]}
                                 : it.where,
                         it.age);
    }
    return out;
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
    burst_view_.draw(r, {at.x, at.y, at.z}, wide.view_projection(eye), window, square, nullptr,
                     in_particles_, &hulls_);
    if (!hit_effects_shown())
        return;
    // (In a view from outside the bodies are drawn between the frames, a frame late: a mark follows
    // its victim as it is drawn. The world's bodies are at their drawn places while the picture of
    // the view is made.)
    std::vector<std::array<std::int32_t, 3>> placed;
    const bool follows = blows_follow();
    if (follows) {
        const auto& world = wide.world_ref();
        for (auto& it : blow_view_.items()) {
            placed.push_back(it.where);
            const auto& b = world.bodies[static_cast<std::size_t>(it.victim)];
            if (b.state() != 0)
                it.where = {b.at.x + it.offset[0], b.at.y + it.offset[1], b.at.z + it.offset[2]};
        }
    }
    blow_view_.draw_flash(r, {at.x, at.y, at.z}, wide.view_projection(eye), window, square,
                          in_particles_, &hulls_);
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

// ---- the views from outside --------------------------------------------------------------------

std::optional<combat_screen::scene_eye> wide_combat_screen::outside_eye() const {
    // (A cinematic view is of the whole screen, from the camera outside what is flown.)
    if (!outside_now())
        return std::nullopt;
    const int viewer = outside_viewer();
    return scene_eye{viewer, viewer == 0 ? &attitude_ : &missile_attitude_, cinematic_window()};
}

int wide_combat_screen::outside_viewer() const {
    if (film_)
        return film_viewer();
    return cinematic_now_ >= 0 ? cinematic_viewer_ : sim_->viewpoint() == 1 ? 0 : sim_->viewpoint();
}

void wide_combat_screen::time_was_covered() {
    cinematic_covered_ = true; // (the camera takes what the ship does next as new)
}

void wide_combat_screen::update_begins() {
    cinematic_stepped_ = false;
}

void wide_combat_screen::step_outside_views() {
    // A cinematic view ends where what is flown has changed (a craft launched, lost or recalled) or
    // something has taken the cockpit over, or the player has turned the views off (the Settings
    // over the view); the ship breaking up is watched from where the camera stood.
    if (cinematic_now_ >= 0 && !exploding() &&
        (cinematic_blocked() || sim_->viewpoint() != cinematic_viewer_ || !cinematic_possible()))
        end_cinematic();
    // (The free camera ends as a view does, and as what is flown changes.)
    if (free_on_ && !exploding() &&
        (cinematic_blocked() || sim_->viewpoint() != cinematic_viewer_ || !free_possible()))
        end_free();
    answer_cinematic_events();
    // (The pilot needs the cockpit; the docking's own shot has taken over before this.)
    if (approach_over())
        end_cinematic();
    if (!std::exchange(cinematic_fresh_, false)) {
        step_cinematic();
        step_free();
    }
    if (shot_over())
        end_automatic();
    // (The banner's time is counted in the ticks the cockpit runs: a page over it, or the pause,
    // stops it.)
    view_banner_.step();
}

void wide_combat_screen::left_or_covered() {
    // (An event noted in a tick that opens a page or leaves the cockpit is not shown when the page
    // closes: what is not shown is not kept.)
    cinematic_notes_.clear();
}

bool wide_combat_screen::loss_shot_shown() const {
    return cinematic_loss_ && cinematic_now_ >= 0;
}

bool wide_combat_screen::moves_between_ticks() const {
    if (call_full() || photo_)
        return false; // (the talk has the screen; photo mode's moment stands)
    return cinematic_now_ >= 0 || free_on_ || world_on_clock();
}

std::optional<render_clock::place>
wide_combat_screen::flown_view_place(const screen_context& ctx) const {
    // (Only a live picture between the ticks; one of a screen not updated in the game's last tick,
    // under a page or the first after it, is drawn at the clock's last reading, where the last
    // picture before the page left it and the next after it goes on from: never as the fight
    // stands, which is a frame and a tick ahead of the clock.)
    if (ctx.sub_tick >= render_clock::one || !world_on_clock())
        return std::nullopt;
    return outside_place(picture_part(ctx));
}

std::int32_t wide_combat_screen::picture_part(const screen_context& ctx) const {
    return ctx.tick == last_tick_ ? std::clamp<std::int32_t>(ctx.sub_tick, 0, render_clock::one)
                                  : static_cast<std::int32_t>(render_clock::one);
}

render_clock::place wide_combat_screen::outside_place(std::int32_t part) const {
    // (Before the clock has a reading, the world as it stands.)
    if (!outside_clock_.ready())
        return {smoothed_.frames() - 1, smoothed_.frames(),
                static_cast<std::int32_t>(render_clock::one)};
    return outside_clock_.at(outside_clock_.between(part));
}

bool wide_combat_screen::cinematic_possible() const {
    if (!assets_.cinematic || assets_.cinematic->views.empty() || !sim_->wide() || !assets_.cockpit)
        return false;
    return !assets_.cinematic_chosen ||
           assets_.cinematic_chosen->views != cinematic_choice::way::off;
}

bool wide_combat_screen::cinematic_blocked() const {
    return !ships_in_view() || driving() || coming_in_ > 0 || passing_ > 0 || meeting_ ||
           warning_ || open_meeting_ || pod_phase_ >= 0 || flash_clock_ > 0 || surging_out() ||
           !drive_hits_.empty() ||
           (!assets_.arrival_banner.empty() && arrival_updates_ * 182065LL / 700000 < 111);
}

bool wide_combat_screen::cinematic_fits(const cinematic_view& v) const {
    const int flown = sim_->viewpoint();
    if (flown == 0)
        return v.for_ != cinematic_for::craft;
    return flown >= 2 && v.for_ != cinematic_for::ship;
}

bool wide_combat_screen::cinematic_mode_look(const cinematic_view& v) const {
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

std::vector<int> wide_combat_screen::cinematic_cycle() const {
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

bool wide_combat_screen::cinematic_looks_only() const {
    if (free_on_)
        return true;
    // (An approach is flown, whatever its view's mode.)
    if (cinematic_now_ < 0 || cinematic_auto_ || approach_)
        return false;
    return cinematic_mode_look(assets_.cinematic->views[static_cast<std::size_t>(cinematic_now_)]);
}

bool wide_combat_screen::show_cinematic(int index, bool automatic) {
    return begin_cinematic(index, automatic, false);
}

bool wide_combat_screen::begin_cinematic(int index, bool automatic, bool loss) {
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
    approach_.reset();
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

void wide_combat_screen::show_view_banner(int index) {
    show_banner(assets_.cinematic->views[static_cast<std::size_t>(index)].shown_label());
}

void wide_combat_screen::show_banner(std::string_view label) {
    const auto& banner = assets_.cinematic->banner;
    show_name(view_banner_, banner, assets_.cinematic_chosen.get(), label);
}

int wide_combat_screen::camera_ticks_per_second() const {
    return assets_.cinematic_chosen ? std::max(1, assets_.cinematic_chosen->ticks_per_second)
                                    : cinematic_camera::default_ticks_per_second;
}

// ---- the free camera and photo mode
// --------------------------------------------------------------

bool wide_combat_screen::free_possible() const {
    return free_camera_offered(assets_.cinematic.get(), assets_.cinematic_chosen.get()) &&
           assets_.cockpit && sim_->wide();
}

combat::wide::vec wide_combat_screen::anchor_of(int viewer) const {
    return sim_->wide()->world_ref().bodies[static_cast<std::size_t>(viewer)].at;
}

void wide_combat_screen::start_free(free_camera& camera) {
    const int viewer = outside_viewer();
    const auto& world = sim_->wide()->world_ref();
    const auto& me = world.bodies[static_cast<std::size_t>(viewer)];
    if (free_on_) {
        camera.set(free_.now());
    } else if (const auto eye = sim_->wide()->free_eye(); cinematic_now_ >= 0 && eye) {
        camera.start(*eye, me.at,
                     assets_.cinematic->views[static_cast<std::size_t>(cinematic_now_)].fov);
    } else {
        camera.start_beside(me.facing, me.radius);
    }
    // (Out of any hull the start may be in.)
    camera.step({}, me.at, world_hulls(world, viewer), camera_ticks_per_second());
}

void wide_combat_screen::begin_free() {
    const int viewer = sim_->viewpoint();
    start_free(free_);
    end_cinematic();
    free_on_ = true;
    cinematic_viewer_ = viewer;
    free_in_ = {};
    sim_->wide()->set_free_eye(free_.eye(anchor_of(viewer), viewer));
    dust_eye_ = -1;
    view_from_copy_ = true;
    show_banner(core::tr(free_camera_name));
}

void wide_combat_screen::end_free() {
    if (!free_on_)
        return;
    free_on_ = false;
    cinematic_moved_ = false;
    view_banner_.hide();
    if (sim_->wide())
        sim_->wide()->clear_free_eye();
    dust_eye_ = -1;
    view_from_copy_ = true;
}

void wide_combat_screen::take_view_input(const input::input_state& in) {
    free_in_ = {};
    if (!free_on_ || !assets_.cinematic_chosen)
        return;
    const auto& chosen = *assets_.cinematic_chosen;
    free_in_ = read_free_camera(in, free_.fov(), camera_ticks_per_second(), chosen.mouse_speed,
                                chosen.airplane);
}

void wide_combat_screen::step_free() {
    // (The camera watches the ship break up from where the player has it.)
    if (!free_on_ || !sim_->wide())
        return;
    auto& world = sim_->wide()->world_ref();
    const smoothed_places::scope drawn(world, smoothed_, outside_place());
    const int viewer = cinematic_viewer_;
    const auto anchor = anchor_of(viewer);
    free_.step(free_in_, anchor, world_hulls(world, viewer), camera_ticks_per_second());
    sim_->wide()->set_free_eye(free_.eye(anchor, viewer));
    cinematic_moved_ = true;
    // The dust goes by as the camera moves (as with a cinematic view's).
    move_dust_wide(false, 14, 3);
}

bool wide_combat_screen::photo_possible() const {
    return free_possible() && !cinematic_blocked() && !exploding() && sim_->viewpoint() != 1;
}

void wide_combat_screen::enter_photo() {
    start_free(photo_camera_);
    photo_eye_before_ = sim_->wide()->free_eye();
    const int viewer = outside_viewer();
    photo_ = true;
    sim_->wide()->set_free_eye(photo_camera_.eye(anchor_of(viewer), viewer));
    view_from_copy_ = true;
    show_banner(core::tr(photo_mode_name));
}

void wide_combat_screen::leave_photo() {
    // (The moment as it was paused: the copy that was run on is thrown away.)
    if (photo_held_)
        sim_ = std::move(photo_held_);
    if (photo_particles_held_)
        particles_ = std::move(*photo_particles_held_);
    if (photo_moves_held_)
        moves_ = std::move(*photo_moves_held_);
    photo_moves_held_.reset();
    photo_particles_held_.reset();
    photo_frames_ = 0;
    photo_ = false;
    view_banner_.hide();
    if (photo_eye_before_)
        sim_->wide()->set_free_eye(*photo_eye_before_);
    else
        sim_->wide()->clear_free_eye();
    photo_eye_before_.reset();
    dust_eye_ = -1;
    view_from_copy_ = true;
}

// A frame of the fight's world alone, run on a copy of the fight with numbers of its own: no
// orders, no minds, and nothing of what it brings about reaches the ship or the campaign.
void wide_combat_screen::step_photo_time() {
    if (!photo_held_) {
        photo_chance_ = core::shared_rng(rng_.state());
        photo_held_ = std::move(sim_);
        sim_ = photo_held_->clone();
        sim_->wide()->world_ref().env().rng = &photo_chance_;
        photo_particles_held_ = particles_;
        photo_moves_held_ = moves_;
        photo_bursts_ = burst_view_;
    }
    combat::frame_input in;
    in.shield_front = ship_->shield_front();
    in.shield_back = ship_->shield_back();
    in.shield_front_extra = ship_->shield_front_extra();
    in.shield_back_extra = ship_->shield_back_extra();
    in.fifth_group_third = static_cast<std::uint8_t>(ship_->weapon_lock());
    in.power = sim_->at(0).speed != 0;
    // (The copy's ships do not think: a species' own thinking may be a script's, whose memory and
    // random numbers are the real fight's, and the copy must leave no mark on them. So the ships
    // coast on as they were going, and what is in flight flies on.)
    sim_->clear_strikes();
    sim_->step(in, nullptr);
    view_from_copy_ = true;
    // (The particles fly on with it, and a blow or a blast in it lets off its own.)
    ++photo_frames_;
    if (assets_.effects && assets_.effects->given && !assets_.effects->destroyed.empty()) {
        photo_bursts_.step(blasts_now());
        bursts_of_blasts(photo_bursts_);
    }
    if (hit_effects_shown())
        for (const auto& blow : sim_->strikes())
            burst_of_blow(blow);
    move_models();
    note_particles();
}

std::optional<ui::screen_action> wide_combat_screen::hold_for_photo(screen_context& ctx) {
    if (!photo_) {
        // (Where photo mode cannot be entered after all, as when the free camera has been
        // turned off from the pause's Settings, the pause ends as it always does.)
        if (!paused_ || paused_->what != assets::pause_request::choice::photo || !photo_possible())
            return std::nullopt;
        paused_.reset();
        last_tick_ = ctx.tick;
        enter_photo();
        return ui::screen_action::none();
    }
    // (The game's ticks go by under photo mode as under the pause: none of them is the fight's.)
    last_tick_ = ctx.tick;
    const auto& in = ctx.input;
    if (in.pressed("camera.leave") || in.pressed("flight.cinematic_next") || !photo_possible()) {
        leave_photo();
        if (auto menu = open_pause(ctx))
            return std::move(*menu);
        return ui::screen_action::none();
    }
    view_banner_.step();
    const bool stepping = in.pressed("camera.step");
    photo_step_held_ = in.down("camera.step") ? photo_step_held_ + 1 : 0;
    if (stepping ||
        (photo_step_held_ > photo_step_wait && photo_step_held_ % photo_step_every == 0))
        step_photo_time();
    auto& world = sim_->wide()->world_ref();
    const int viewer = outside_viewer();
    const auto anchor = anchor_of(viewer);
    const double speed = assets_.cinematic_chosen ? assets_.cinematic_chosen->mouse_speed : 1.0;
    photo_camera_.step(
        read_free_camera(in, photo_camera_.fov(), camera_ticks_per_second(), speed,
                         assets_.cinematic_chosen && assets_.cinematic_chosen->airplane),
        anchor, world_hulls(world, viewer), camera_ticks_per_second());
    sim_->wide()->set_free_eye(photo_camera_.eye(anchor, viewer));
    if (in.pressed("camera.save"))
        save_photo(ctx);
    return ui::screen_action::none();
}

content::image wide_combat_screen::photo_picture(screen_context& ctx, int per_unit) {
    picture_per_unit_ = per_unit;
    auto picture = picture_at(ctx, assets_.layout.space, per_unit,
                              [this](screen_context& to_file) { draw(to_file); });
    picture_per_unit_ = 0;
    mesh_layer_ready_ = false;
    return picture;
}

void wide_combat_screen::save_photo(screen_context& ctx) {
    if (!assets_.cinematic_chosen)
        return;
    const int screen = assets_.player.presentation
                           ? assets_.player.presentation->pixels_per_unit(assets_.layout.space)
                           : 1;
    keep_photo(*assets_.cinematic_chosen,
               photo_picture(ctx, save_pixels_per_unit(screen, assets_.layout.space)), view_banner_,
               assets_.cinematic->banner);
}

void wide_combat_screen::end_cinematic() {
    end_free();
    if (cinematic_now_ < 0)
        return;
    cinematic_now_ = -1;
    approach_.reset();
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

void wide_combat_screen::note_flying() {
    if (cinematic_now_ >= 0 && cinematic_auto_)
        end_automatic();
}

void wide_combat_screen::note_turned(const flight::asked_turn& asked) {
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

void wide_combat_screen::end_automatic() {
    // (The shot of a docking has no console: where the port holds the ship, the line that says how
    // to undock is said again as the console comes back, unless another line is up.)
    if (cinematic_timed_ && cinematic_event_ == cinematic_event::docked && held_now() &&
        !held_line_.empty() && (banner_clock_ == 0 || banner_ == held_line_)) {
        banner_ = held_line_;
        banner_clock_ = 3 * 15;
    }
    const int back = cinematic_before_;
    end_cinematic();
    // (The view the pilot had comes back if it can be shown still.)
    if (back >= 0)
        show_cinematic(back);
}

void wide_combat_screen::note_cinematic_event(cinematic_event what, int body) {
    if (what == cinematic_event::recall_home)
        moves_.tell(0, supply::flight_cue::recalled);
    if (assets_.cinematic && !assets_.cinematic->views.empty())
        cinematic_notes_.push_back({what, body});
}

std::optional<cinematic_event> wide_combat_screen::cinematic_shot_event() const {
    if (cinematic_now_ < 0 || !cinematic_auto_ || !cinematic_timed_)
        return std::nullopt;
    return cinematic_event_;
}

/// How long the shot of a docking lasts where the port holds the ship and the view asks for as long
/// as the docking does.
constexpr int held_shot_seconds = 4;

bool wide_combat_screen::begin_shot(const cinematic_note& n) {
    const bool loss = n.what == cinematic_event::destroyed;
    // (An approach is shown only when the pilot picks it.)
    if (!cinematic_possible() || free_on_ || n.what == cinematic_event::dock_approach)
        return false;
    if (assets_.cinematic_chosen && !assets_.cinematic_chosen->automatic)
        return false;
    // One shot at a time; only the loss of the ship goes over one, and is shown with a hostile
    // near. Nothing but the docking and the loss goes over an approach the pilot flies.
    if (cinematic_now_ >= 0 && cinematic_auto_ && !loss)
        return false;
    if (approach_ && !loss && n.what != cinematic_event::docked)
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
        const int index = static_cast<int>(i);
        // (The view the pilot picked is covered by the shot, and comes back after it; an
        // approach is done with, so the docking's shot gives the cockpit back.)
        const int before =
            !loss && !approach_ && cinematic_now_ >= 0 && !cinematic_auto_ ? cinematic_now_ : -1;
        // (A view that showed the approach and shows the docking goes on as it stands: its
        // camera does not jump and its name is not flashed again.)
        const bool goes_on = approach_ && index == cinematic_now_ && !loss;
        if (goes_on) {
            approach_.reset();
            cinematic_auto_ = true;
        } else if (!begin_cinematic(index, true, loss)) {
            return false;
        }
        cinematic_before_ = before;
        cinematic_timed_ = true;
        cinematic_event_ = n.what;
        cinematic_event_body_ = n.body;
        // (A port that holds the ship would hold the shot of its docking for good: it is timed.)
        const int seconds = at->seconds == 0 && n.what == cinematic_event::docked && held_now()
                                ? held_shot_seconds
                                : at->seconds;
        const int rate = assets_.cinematic_chosen
                             ? std::max(1, assets_.cinematic_chosen->ticks_per_second)
                             : cinematic_camera::default_ticks_per_second;
        cinematic_limit_ = seconds > 0 ? (goes_on ? cinematic_ticks_ : 0) + seconds * rate : 0;
        return true;
    }
    return false;
}

bool wide_combat_screen::shot_over() const {
    if (cinematic_now_ < 0 || !cinematic_auto_ || !cinematic_timed_)
        return false;
    if (cinematic_limit_ > 0)
        return cinematic_ticks_ > cinematic_limit_;
    // (As long as the event lasts: the ship stays docked.)
    if (cinematic_event_ == cinematic_event::docked && sim_->wide())
        return !sim_->wide()->world_ref().is_docked(cinematic_event_body_);
    return true;
}

void wide_combat_screen::answer_cinematic_events() {
    const auto notes = std::exchange(cinematic_notes_, {});
    for (const auto& n : notes)
        if (begin_shot(n))
            break;
}

void wide_combat_screen::next_cinematic() {
    // (A shot by itself is left first: the key goes on from the view the pilot had.)
    if (cinematic_now_ >= 0 && cinematic_auto_)
        end_automatic();
    // (The free camera is the last stop: the key leaves it for the cockpit.)
    if (free_on_) {
        end_free();
        return;
    }
    const auto near = approach_view_now();
    // From the cockpit near a port: first its approach.
    if (cinematic_now_ < 0 && near) {
        if (show_cinematic(near->index))
            approach_ = near->port;
        return;
    }
    const auto cycle = cinematic_cycle();
    // From the ordinary view to the first; from a view to the next of the cycle after it; from the
    // last (or from a view that is not in the cycle and has none after it) back to the ordinary
    // view. An approach goes on to the first view of the cycle that is not its own.
    const int shown = cinematic_now_;
    const bool from_approach = approach_.has_value();
    const auto next = std::find_if(cycle.begin(), cycle.end(),
                                   [&](int i) { return from_approach ? i != shown : i > shown; });
    if (next != cycle.end()) {
        end_cinematic();
        show_cinematic(*next);
    } else if (free_possible() && !exploding() && !cinematic_blocked() && sim_->viewpoint() != 1) {
        // (From where the last view stands, so that the picture does not jump.)
        begin_free();
    } else {
        end_cinematic();
    }
}

std::optional<combat::wide::free_eye> wide_combat_screen::cinematic_eye() const {
    if (cinematic_now_ < 0 || !sim_->wide())
        return std::nullopt;
    return sim_->wide()->free_eye();
}

void wide_combat_screen::step_cinematic() {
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
    // (What the tug is docking with is framed before its target.)
    if (view.frame == cinematic_frame::ship_and_target && cinematic_viewer_ == 0)
        now.target = docking_mark();
    if (view.frame == cinematic_frame::ship_and_target && !now.target && target_ >= 0 &&
        target_ < world.count && target_ != cinematic_viewer_ &&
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

void wide_combat_screen::flash_cinematic_viewer(int victim, bool shield) {
    if (!(cinematic_now_ >= 0 || free_on_) || !sim_->wide() || victim != cinematic_viewer_)
        return;
    // (As the fight sets the flash of a body that is struck: its hull bright, or its shield as
    // boxes for as many frames.)
    const int frames = std::max(1, ticks_per_frame >> 1);
    sim_->wide()->show_viewer_flash(static_cast<std::int8_t>(shield ? -frames : frames));
}

space3d::view_window wide_combat_screen::cinematic_window() const {
    const auto& l = assets_.layout;
    const int across = l.space.width, down = l.space.height;
    const int fov = film_    ? film_->now.fov
                    : photo_ ? photo_camera_.fov()
                    : free_on_
                        ? free_.fov()
                        : assets_.cinematic->views[static_cast<std::size_t>(cinematic_now_)].fov;
    return {
        0, 0, across - 1, down - 1, (across - 1) / 2, (down - 1) / 2, cinematic_focal(fov, across)};
}

void wide_combat_screen::draw_cinematic_scene(screen_context& ctx) {
    // The whole screen is the world seen from the camera, and nothing is over it: no cockpit,
    // sight, radar, mark, label, readout or message. (The turret's view is drawn the same way.)
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    const int across = l.space.width, down = l.space.height;
    const int viewer = outside_viewer();
    // (Every body is drawn where it is between the frames, as the camera was worked out about
    // them, and the camera where it is between its steps, the part of the next tick gone by, a
    // tick late; put back as they were when the picture is made.)
    // (Only a screen that was updated in the game's last tick is drawn between it and the one
    // before: one under a page is drawn as it stands.)
    const std::int32_t part = photo_ ? std::int32_t{render_clock::one} : picture_part(ctx);
    // (Photo mode's moment stands: the bodies are drawn where they are.)
    std::optional<smoothed_places::scope> drawn;
    const auto when = outside_place(part);
    if (!photo_)
        drawn.emplace(sim_->wide()->world_ref(), smoothed_, when);
    particles_at_ = photo_ || dying_ >= 0 ? static_cast<double>(particle_frame())
                                          : static_cast<double>(when.from) + when.part / 65536.0;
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
    const auto index = static_cast<std::size_t>(std::max(cinematic_now_, 0));
    // (The free camera goes with the ship as it is drawn.)
    const auto before = sim_->wide()->free_eye();
    if (film_) {
        // (A film's camera, the part of the next tick gone by; its place is from the ship as
        // drawn.)
        free_camera seen;
        seen.set(camera_between(film_->before, film_->now, part));
        sim_->wide()->set_free_eye(seen.eye(anchor_of(viewer), viewer));
    } else if (free_on_ && !photo_) {
        sim_->wide()->set_free_eye(free_.eye(anchor_of(viewer), viewer));
    }
    // (The camera only where it was stepped in that tick: one that stands, as while the ship
    // breaks up, is drawn where it stands.)
    const bool blends = !film_ && !photo_ && cinematic_now_ >= 0 && part < render_clock::one &&
                        cinematic_stepped_ && index < cinematic_cameras_.size() &&
                        cinematic_cameras_[index].ready() && sim_->wide()->free_eye() &&
                        *sim_->wide()->free_eye() == cinematic_cameras_[index].eye();
    const eye_between camera_now(*sim_->wide(), blends ? &cinematic_cameras_[index] : nullptr,
                                 part);
    const auto& look = viewer == 0 ? attitude_ : missile_attitude_;
    auto& dust = viewer == 0 ? dust_ : missile_dust_;
    const auto& stars = viewer == 0 ? stars_ : missile_stars_;
    const auto whole = cinematic_window();
    const int focal = whole.focal;
    core::stage_scope world(core::stage::world);
    r.clear(0, 0);
    compositor_.clear();
    // (Photo mode shows no dust: it is the trail of a motion that has stopped. Nor does a film's
    // camera, which the dust has not followed.)
    flight::dust none;
    const bool still = photo_ || film_;
    if (sky_on())
        draw_sky(look, still ? none : dust, 0, 0, across, down, focal);
    else {
        compositor_.points(stars, down);
        if (l.dust.count > 0 && !still)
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
    // (The blows' flashes and sparks are of the moment paused at: not of one stepped on from it.)
    if (!photo_held_)
        draw_hit_effects(r, viewer, whole);
    if (dying_ >= 0 && assets_.math) {
        // The ship's breaking up, where the ship is (the bursts are laid out about it, in its
        // axes).
        const auto& world = sim_->wide()->world_ref();
        const auto eye = world.view_eye_at(viewer);
        const auto& body = world.bodies[static_cast<std::size_t>(viewer)];
        death_burst_.draw(r, {eye.x - body.at.x, eye.y - body.at.y, eye.z - body.at.z},
                          sim_->wide()->view_projection(viewer), whole,
                          assets_.layout.square_models, &body.facing, in_particles_, &hulls_);
    }
    hulls_.clear();
    // What is drawn over the picture: the docking readout where the ship nears a port, and the
    // name of the view that has come up.
    if (viewer == 0 && cinematic_now_ >= 0 && !photo_ && !film_)
        if (const auto& place = assets_.cinematic->port_readout ? assets_.cinematic->port_readout
                                                                : assets_.layout.dock_readout)
            draw_port_readout(ctx, *place);
    // (The camera as it was; the name is no part of a picture that is saved.)
    if (film_) {
        if (before)
            sim_->wide()->set_free_eye(*before);
        else
            sim_->wide()->clear_free_eye();
    } else if (free_on_ && !photo_ && before) {
        sim_->wide()->set_free_eye(*before);
    }
    if (picture_per_unit_ == 0 && !film_)
        draw_view_banner(ctx);
}

void wide_combat_screen::draw_view_banner(screen_context& ctx) {
    if (!view_banner_.visible() || !assets_.cinematic)
        return;
    const auto& look = assets_.cinematic->banner;
    banner_look drawn;
    const auto entry = [&](int given, int own) { return given >= 0 ? given : own; };
    drawn.colour = entry(look.colour, palette_.text.number());
    drawn.outline = look.outline;
    drawn.shadow = look.outline >= 0
                       ? -1
                       : entry(look.shadow, ship_palette::nearest(palette_colours_, {0, 0, 0}));
    drawn.margin = look.margin;
    // The last half second: the letters pass through ever darker entries (or, with no darker one
    // in the palette, just go at the end).
    const int rate = assets_.cinematic_chosen
                         ? std::max(1, assets_.cinematic_chosen->ticks_per_second)
                         : cinematic_camera::default_ticks_per_second;
    int from = drawn.colour;
    for (int steps = 0; steps < 3; ++steps) {
        const int next = nearest_darker_entry(
            palette_colours_, from, assets_.layout.glow_first,
            assets_.layout.glow_first + flight::palette_cycle::length, assets_.layout.blink);
        if (next == from)
            break;
        drawn.dim[static_cast<std::size_t>(drawn.dims++)] = from = next;
    }
    drawn.fade_ticks = std::min(rate / 2, view_banner_.duration());
    const auto& font =
        look.font == cinematic_banner_font::small && !assets_.message_font.glyphs.empty()
            ? assets_.message_font
            : ctx.font;
    view_banner_.draw(ctx.renderer, font, assets_.layout.space.width, drawn);
}

namespace {
class wide_cockpits final : public cockpit_maker {
public:
    bool flies(combat::fight_world::kind world) const override {
        return world == combat::fight_world::kind::wide;
    }
    std::unique_ptr<combat_screen> make(combat_screen::assets a,
                                        core::shared_rng chance) const override {
        if (a.world_numbers.world != combat::fight_world::kind::wide)
            throw std::logic_error("the game flies no fight of the original games' world");
        return std::make_unique<wide_combat_screen>(std::move(a), std::move(chance));
    }
    std::shared_ptr<const combat::enemy_species>
    place_ships(std::vector<combat::placed_species> species, std::size_t speaks) const override {
        return combat::make_alliance(std::move(species), speaks);
    }
};
} // namespace

std::unique_ptr<cockpit_maker> make_wide_cockpit_maker() {
    return std::make_unique<wide_cockpits>();
}

} // namespace starspeed::games::screens
