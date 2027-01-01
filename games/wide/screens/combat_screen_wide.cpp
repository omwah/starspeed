// How a fight flown in the wide world is flown and seen: the wide screen's answers to the hooks of
// the shared cockpit that the original games' screen answers from their world (see
// `docs/contributing/wide_presentation.md`). The turret is flown the way the original's is: the
// screen turns its own attitude and gives it to the turret's body, which no steering reaches.
#include "games/common/combat/fight_pace.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/motion.h"
#include "games/common/flight/projection.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/wide/screens/dust_between.h"
#include "games/wide/screens/real_turns.h"
#include "games/wide/screens/scenery_models.h"
#include "games/wide/screens/wide_combat_screen.h"
#include "games/wide/screens/wide_marks.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <utility>

namespace starspeed::games::screens {

namespace {
constexpr int ticks_per_frame = combat_ticks_per_frame;
const flight::frame_timing timing = flight::measure_frame(ticks_per_frame);

/// The farthest the eye may be past the place the dust was last moved about (256ths of a unit) for
/// the specks to be drawn finer by it: farther (a jump of the eye), they are drawn where they are.
constexpr std::int64_t most_dust_beyond = 32 * 256;

/// The parts of a unit past a seen body's whole units, in the painter's axes (across, ahead and
/// down: x, z and -y of the world's).
std::array<float, 3> parts_of(const seen_wide& item) {
    return {static_cast<float>(item.part[0]) / 256.0f, static_cast<float>(item.part[2]) / 256.0f,
            -static_cast<float>(item.part[1]) / 256.0f};
}

/// The ships the view tips: the species met and those fighting beside it.
tipped_ships tipped_of(const combat_screen::assets& a) {
    tipped_ships tipped{a.species ? a.species->number() : -1, a.traits.view_tipped};
    for (std::size_t i = 0; i < a.allies.size() && i < tipped.more.size(); ++i)
        tipped.more[i] = {a.allies[i].species, a.allies[i].traits.view_tipped};
    return tipped;
}
} // namespace

/// The painter draws the fight with the player's ships (models whose high byte is 0) and the met
/// species' fleet (1), the struck shields as the species' boxes, and the system's bodies where
/// they were placed.
void wide_combat_screen::bind_view() {
    wide_view_assets view;
    view.catalogs = {assets_.player.models.get(), assets_.enemy.get()};
    for (const auto& one : assets_.allies) {
        view.catalogs.push_back(one.models.get());
        view.box_allies.push_back(one.species);
    }
    view.shield_box = assets_.shield_box.get();
    view.boxes = assets_.boxes.get();
    view.box_species = assets_.species ? assets_.species->number() : 0;
    view.layout = &assets_.layout;
    view.presentation = assets_.player.presentation;
    view.scenery_bodies = &assets_.scenery_bodies;
    view.scenery_sky = &assets_.scenery_sky;
    view.scenery_index = &scenery_index_;
    view.sky_index = &sky_index_;
    view.bursts = &burst_view_;
    view_lights_.set_source(lights_source());
    if (assets_.lighting)
        view.sunlit = [this](const seen_wide& item) {
            return view_lights_.reaching(*sim_->wide(), item);
        };
    if (assets_.model_moves)
        view.pose = view.scenery_pose = [this](const seen_wide& item) {
            return pose_of_body(item.index, particles_at_);
        };
    wide_view_.set_assets(std::move(view));
    particles_.set_lighting(assets_.lighting);
}

flight_lights::source wide_combat_screen::lights_source() const {
    flight_lights::source from{assets_.lighting,
                               assets_.lighting_chosen,
                               assets_.player.presentation,
                               {assets_.player.models.get(), assets_.enemy.get()},
                               assets_.model_names,
                               {}};
    for (const auto& one : assets_.allies)
        from.catalogs.push_back(one.models.get());
    if (assets_.model_moves)
        from.carried = [this](int body) { return parts_of_body(body, particles_at_); };
    return from;
}

/// What the controls need to know of what is flown, from the wide world's body.
controls::flight_situation wide_combat_screen::situation() const {
    const auto& world = sim_->wide()->world_ref();
    const auto flown = static_cast<std::size_t>(world.viewpoint);
    // (The last: the mouse steers finely here, in a pack game's fight; see `fine_mouse`.)
    return {world.viewpoint,
            assets_.airplane_control && *assets_.airplane_control,
            world.bodies[flown].turn_rate,
            world.held,
            flown == 0 ? turn_percent_ : 100,
            true,
            pointer_free()};
}

/// The turn this frame asks for, made as the original's is (a share of a second's turn, or the
/// frame's own) and given to the wide world; the stars follow what was turned. The turret is
/// turned on the screen's own attitude and shown to its body in `move_flown`.
void wide_combat_screen::steer() {
    const auto now = situation();
    const auto asked = controls_->take_turn(now);
    // (A look-only cinematic view does not hear the steering: what was asked is let go.)
    if (cinematic_looks_only())
        return;
    note_turned(asked);
    if (sim_->status().held)
        return; // (a beam holds what is flown as it is)
    flight::turn_rates rates;
    if (controls_->basis() == controls::turn_basis::whole_frame) {
        constexpr std::uint16_t most_a_frame = 0x2000; // (45 degrees)
        rates = flight::frame_turn(asked, most_a_frame);
    } else {
        const auto most = static_cast<std::uint16_t>(
            std::clamp(controls_->turn_limit(now.craft_turn, now), 0, 0x7FFF));
        rates = flight::limit_turn(asked, most, timing.rate);
    }
    if (sim_->viewpoint() == 1)
        turn_flown(missile_attitude_, rates);
    else {
        sim_->wide()->steer_flown(rates);
        turned_yaw_ += static_cast<std::int16_t>(rates.yaw);
        turned_pitch_ += static_cast<std::int16_t>(rates.pitch);
        turned_roll_ += static_cast<std::int16_t>(rates.roll);
    }
}

/// The speed of what is flown goes toward the throttle; the world turns and moves it. The turret
/// has no motion of its own: it takes the heading the screen turned. A ship in a fight whose
/// numbers give it thrust is not set a speed: the throttle goes to the world, whose engines push
/// the ship's velocity (the ship is not worked while a craft is flown, and coasts).
void wide_combat_screen::move_flown() {
    const int viewpoint = sim_->viewpoint();
    auto& world = sim_->wide()->world_ref();
    if (world.numbers().thrust_accel > 0) {
        world.assist_player = assist_on_;
        world.player_throttle = viewpoint == 0 ? throttle_.target : -1;
        // (The maneuvering thrusters: the keys held since the last frame go to the tug, or, while
        // a craft is flown, to the craft, whose own numbers say whether it has them.)
        auto thrusters = controls_->take_thrusters();
        if (cinematic_looks_only())
            thrusters = {};
        else if (thrusters.sway != 0 || thrusters.heave != 0 || thrusters.roll != 0 ||
                 thrusters.surge != 0)
            note_flying();
        const decltype(world.player_thrusters) held{thrusters.sway, thrusters.heave, thrusters.roll,
                                                    thrusters.surge};
        world.player_thrusters = viewpoint == 0 ? held : decltype(world.player_thrusters){};
        world.craft_thrusters = viewpoint >= 2 ? held : decltype(world.craft_thrusters){};
        if (viewpoint == 0) {
            // (The engines' note follows the throttle: the speed along the nose is not theirs.)
            engine_sound(thrust_throttle_, throttle_.target);
            thrust_throttle_ = throttle_.target;
            return;
        }
    }
    // (A craft pushed out of its bay has its drive off until the push is done, and one that is
    // flying itself home is not given a speed.)
    if (viewpoint >= 2 && (world.bodies[static_cast<std::size_t>(viewpoint)].eject > 0 ||
                           world.bodies[static_cast<std::size_t>(viewpoint)].recall != 0))
        return;
    const auto flown = sim_->at(viewpoint);
    flight::space_object ship;
    ship.speed = static_cast<std::int16_t>(flown.speed);
    ship.top_speed = static_cast<std::int16_t>(flown.top_speed);
    // (The turret is part of the ship and goes at the ship's speed whatever the throttle says.)
    if (viewpoint != 1)
        flight::accelerate(ship, (viewpoint == 0 ? throttle_ : missile_throttle_).target,
                           ticks_per_frame);
    engine_sound(flown.speed, ship.speed);
    sim_->set_speed(viewpoint, ship.speed);
    if (viewpoint == 1)
        sim_->face(1, missile_attitude_.heading, missile_attitude_.pitch, missile_attitude_.roll);
}

/// The dust goes by as the eye of the view has moved, in whole units exactly (nothing wraps), and
/// by what the speed would have carried it where the ship goes by without its body moving.
void wide_combat_screen::move_dust_wide(bool glide, int trail_of, int trail_per) {
    const auto& l = assets_.layout;
    if (l.dust.count <= 0)
        return;
    const int viewpoint = sim_->viewpoint();
    const auto at = sim_->wide()->world_ref().view_eye_at(viewpoint);
    const std::array<int, 3> now{at.x >> 8, at.y >> 8, at.z >> 8};
    dust_glided_ = {}, dust_pace_ = 100;
    if (dust_eye_ == viewpoint) {
        int pace = 100;
        if (l.streak_light > l.streak_sublight && l.dust.drive_speed > 100) {
            const int ramp = std::clamp(streak_percent() - l.streak_sublight, 0,
                                        l.streak_light - l.streak_sublight);
            pace += (l.dust.drive_speed - 100) * ramp / (l.streak_light - l.streak_sublight);
        }
        std::array<int, 3> glided{};
        if (glide && viewpoint == 0) {
            using M = flight::flight_math;
            const auto own = sim_->at(0);
            const auto step =
                static_cast<std::int16_t>(static_cast<std::uint16_t>(static_cast<std::int16_t>(
                                              own.speed * ticks_per_frame)) >>
                                          5);
            const auto level = M::mul(step, assets_.math->cos(own.pitch));
            glided = {int{M::mul(level, assets_.math->sin(own.heading))},
                      int{M::mul(level, assets_.math->cos(own.heading))},
                      int{M::mul(step, assets_.math->sin(own.pitch))}};
        }
        const auto moved = [&](std::size_t k) {
            return (now[k] - dust_at_[k] + glided[k]) * pace / 100;
        };
        auto& dust = viewpoint == 0 ? dust_ : missile_dust_;
        dust.advance(moved(0), moved(1), moved(2), trail_of, trail_per);
        // (Kept for the pictures between the ticks, which see the dust moved back by the same
        // rule.)
        dust_glided_ = glided, dust_pace_ = pace;
    }
    dust_eye_ = viewpoint, dust_at_ = now;
}

void wide_combat_screen::move_dust(bool glide) {
    move_dust_wide(glide, 1, 1);
}

/// The sky and the dust as seen through the camera of the body that looks (the ship, or the craft
/// flown where `look` is the craft's).
void wide_combat_screen::draw_sky_of_world(const flight::attitude& look, flight::dust& dust,
                                           int left, int top, int w, int h, int focal) {
    const int eye = &look == &missile_attitude_ ? sim_->viewpoint() : 0;
    wide_sky_layers layers;
    layers.sky = &sky_;
    layers.dust = &dust;
    layers.sky_colours = std::span(sky_entries_).first(sky_entry_count_);
    layers.dust_colours = std::span(dust_entries_).first(dust_entry_count_);
    layers.streak_percent = streak_percent();
    if (dust.size() > 0 && dust_eye_ == eye) {
        // (The specks are moved by the eye's whole units, and by the glide and the drive's pace
        // (`move_dust_wide`). Between the ticks the eye may be drawn where the dust was not last
        // moved to: the specks are seen moved back by what the same rule moves them for the way
        // from the eye as drawn to where they were moved for (`shift`, whole units; see
        // `dust_between.h`), and left where they are; the finer offset (`beyond`) is then only the
        // eye's fraction of a unit. At a tick there is no shift, and the eye is past the place the
        // specks were last moved about by its fraction of a unit or by what it has gone since: they
        // are drawn that much the other way. Each speck is placed to the nearest unit of its finer
        // place, on every path (the GPU's strokes are at the finer place itself). Pure functions of
        // the world's place of the eye: nothing reads them back.)
        const auto at = sim_->wide()->world_ref().view_eye_at(eye);
        const std::array<std::int64_t, 3> now{at.x, at.y, at.z};
        if (drawing_between_)
            layers.dust_shift = dust_shift_between(dust_at_, {at.x >> 8, at.y >> 8, at.z >> 8},
                                                   dust_glided_, dust_behind_, dust_pace_);
        for (std::size_t k = 0; k < 3; ++k) {
            const std::int64_t d = drawing_between_ ? now[k] - (now[k] >> 8) * 256
                                                    : now[k] - std::int64_t{dust_at_[k]} * 256;
            layers.dust_beyond[k] =
                std::abs(d) <= most_dust_beyond ? static_cast<std::int32_t>(d) : 0;
        }
    }
    wide_view_.draw_sky(*sim_->wide(), eye, layers, left, top, w, h, focal);
}

/// What the view of `eye` holds in this frame of a wide fight (as `look_out` does for the
/// original's): the things in view, the beams and a ray, seen through the body's own camera.
wide_combat_screen::view_of_frame wide_combat_screen::look_out_wide(combat::wide_fight& fight,
                                                                    const scene_eye& from,
                                                                    bool rays, bool advance) {
    // (A picture drawn between the ticks keeps the parts of a unit of every place: the look taken
    // at a frame has whole units, as every picture at a tick has.)
    const std::function<int(int)> chance = [this](int n) {
        return int{rng_.below(static_cast<std::int16_t>(n))};
    };
    auto seen = wide_view_.look(fight, from.eye, from.window,
                                tipped_of(assets_), advance,
                                drawing_between_, rays ? &chance : nullptr);
    view_of_frame view;
    view.eye = from.eye;
    view.wide_seen = std::move(seen.seen);
    view.beams = std::move(seen.beams);
    view.glare = seen.glare;
    view.ray = std::move(seen.ray);
    return view;
}

void wide_combat_screen::take_frame_view(const scene_eye& from) {
    view_ = look_out_wide(*sim_->wide(), from, true);
    view_from_copy_ = false;
    cinematic_moved_ = false;
}

/// What was lit, which picture each blast showed and which ships were shown as their shields in the
/// frame's own look stay so in the ticks until the next frame (as the cockpit's view, taken once a
/// frame, shows them): a hit lights a ship for the frames it is counted down in, not for the one
/// tick it is counted in. The way each body is turned is not kept: it is the one `now` was looked
/// at with, the body's attitude where it is drawn (on the render clock, with its place and the
/// camera), not the frame's, which is the world's at the newest frame and changes only when a frame
/// runs (with the frame's, a turning body was drawn turned up to two frames ahead of its own place,
/// in steps 15 times a second).
void wide_combat_screen::keep_frames_lights(view_of_frame& now) const {
    const auto& world = sim_->wide()->world_ref();
    const tipped_ships tipped = tipped_of(assets_);
    std::vector<const seen_wide*> was;
    for (const auto& item : view_.wide_seen) {
        if (item.sky || item.scenery)
            continue;
        const auto at = static_cast<std::size_t>(item.index);
        if (at >= was.size())
            was.resize(at + 1, nullptr);
        was[at] = &item;
    }
    for (auto& item : now.wide_seen) {
        const auto at = static_cast<std::size_t>(item.index);
        if (item.sky || item.scenery || at >= was.size() || !was[at])
            continue;
        const bool blast = item.how == seen_object::as::explosion;
        if (blast != (was[at]->how == seen_object::as::explosion))
            continue;
        if (!blast && was[at]->model != item.model)
            continue; // (another body in that place now)
        item.lit = was[at]->lit;
        if (blast) {
            item.model = was[at]->model;
        } else {
            // (Struck shields stay as the boxes for the frames they are counted down in. Where the
            // look now shows the body otherwise than the frame did, it is turned for what is kept:
            // a shield by the body's own facing, a ship by the tipped one; both as it is drawn.)
            if (item.how != was[at]->how) {
                item.how = was[at]->how;
                const auto& b = world.bodies[at];
                turn_seen(item,
                          item.how == seen_object::as::shield ? b.facing : drawn_facing(b, tipped));
            }
        }
    }
}

/// The things of a wide fight drawn from `eye` into `pixels`: the models in their places from the
/// camera of the body, the shields as their boxes, then the beams, the ray and the glare.
void wide_combat_screen::draw_objects_into(std::uint8_t* pixels, int stride, int eye,
                                           const flight::attitude& look,
                                           const space3d::view_window& window) {
    scene_view_.camera = sim_->wide()->view_camera(eye);
    scene_view_.real_camera = real_view_camera(*sim_->wide(), eye);
    const bool plain = detail() < 2;

    // (A screen drawn before its frame has been settled is shown from the fight as it stands,
    // looked at without counting anything down, and without a ray.)
    view_of_frame unsettled;
    // (A cinematic view's camera moves every tick, the fight's frames come less often: between
    // them the objects are taken again, from where the camera is now, and where the bodies are
    // drawn between the frames (`smoothed_places`: the frame's own look has them where the frame
    // left them). So are they after a view has begun or ended, or the window has changed, between
    // two frames: the fight is looked at as a frame looks at it only when a frame runs.)
    // (So is the view flown from while it is drawn on the render clock, between the ticks.)
    const bool outside = cinematic_moved_ || outside_now() || drawing_on_clock_ || film_;
    const bool settled = !view_stale_ && !view_from_copy_ && view_.eye == eye && !outside;
    if (!settled) {
        unsettled = look_out_wide(*sim_->wide(), {eye, &look, window}, false, false);
        if ((outside || view_from_copy_) && view_.eye == eye)
            keep_frames_lights(unsettled);
        // (The ray was drawn once, in the frame's own view: it is kept in the ticks between.)
        // (Not when the view was begun between frames: that ray was shaped for the cockpit's window.)
        if (outside && !view_from_copy_ && view_.eye == eye)
            unsettled.ray = view_.ray;
    }
    const view_of_frame& view = settled ? view_ : unsettled;
    // (Coming out of the drive, everything is still that much further along the way in.)
    const int back = held_back();
    present::paint_target target{pixels, stride};
    use_mesh_layer(target, true);
    // (Lit where the meshes are drawn on a layer: with a sun, lamps and shadows by a graphics card,
    // and with the lamps' beads alone by the processor.)
    wide_view_painter::body_drawn beads;
    if (target.layer && view_lights_.light(scene_view_, *sim_->wide(), bodies_placed(),
                                           view.wide_seen, {eye, back, blows_seen()}))
        beads = [this](const seen_wide& item, const present::draw_object& drawn,
                       present::model_painter& painter) {
            view_lights_.draw_beads(item, drawn, painter);
        };
    scene_view_.particles.clear();
    in_particles_ = target.layer && particles_on() && back == 0;
    if (in_particles_) {
        scene_view_.particles = particles_seen(eye);
        scene_view_.most_particles = most_particles(view_lights_.level());
    }
    scene_view_.keep_depths = target.layer &&
                              view_lights_.level() != settings::lights_choice::off &&
                              !(burst_view_.items().empty() && blow_view_.items().empty() &&
                                death_burst_.items().empty());
    wide_view_.draw_objects(
        *sim_->wide(), eye, scene_view_, target,
        {view.wide_seen, view.beams, view.ray ? &*view.ray : nullptr, view.glare}, window, back,
        plain, beads ? &beads : nullptr);
    hulls_.take(painter_->take_depths());
}

/// The marks of the radar for a wide fight seen from `eye` (see `wide_view_painter::radar_marks`).
std::vector<flight::radar::contact_wide> wide_combat_screen::radar_marks(int eye) const {
    return wide_view_.radar_marks(*sim_->wide(), eye, target_, radar_);
}

void wide_combat_screen::draw_radar_contacts(flight::radar_canvas& canvas, int eye) {
    const auto camera = sim_->wide()->projection(eye);
    auto marks = radar_marks(eye);
    // (A box of its own colour is drawn last, so that no other mark is over it.)
    std::stable_partition(marks.begin(), marks.end(),
                          [](const auto& c) { return c.box_colour < 0; });
    for (const auto& c : marks)
        radar_.draw_contact_wide(canvas, *assets_.math, camera, c);
}

/// Where the view has the chosen target, from the eye along the world's axes: as its model is
/// drawn, which coming out of the drive is further along the way in.
std::array<std::int32_t, 3> wide_combat_screen::target_from_view_wide(int eye) const {
    auto d = sim_->wide()->view_from_eye(eye, target_);
    if (eye == 0)
        d[1] += held_back();
    return d;
}

/// What the chosen target's mesh covers of the view, from the view's top left corner: placed as
/// `draw_objects_into` places it, from the world as it is (the shield's boxes in its place for
/// a moment do not move the answer). None for one that has no mesh or is a blast.
std::optional<present::seen_extent>
wide_combat_screen::target_extent_wide(int eye, const space3d::view_window& scene) const {
    const auto& fight = *sim_->wide();
    const auto& body = fight.world_ref().bodies[static_cast<std::size_t>(target_)];
    if (body.state() == 0x8000)
        return std::nullopt;
    const auto* const catalog = model_file(body.model);
    const std::size_t object = body.model & 0x7F;
    if (!catalog || object >= catalog->objects.size() || catalog->objects[object].detail.empty())
        return std::nullopt;
    auto model = present::object_of(*catalog, object);
    const auto d = target_from_view_wide(eye);
    model.x = d[0], model.y = d[2], model.z = -d[1];
    // (Between the ticks the mesh is drawn with the parts of a unit of its place: so is its box.)
    if (drawing_between_) {
        seen_wide parted;
        parted.part = sim_->wide()->view_from_eye_part(eye, target_);
        model.part = parts_of(parted);
    }
    const auto facing =
        drawn_facing(body, tipped_of(assets_));
    model.orientation = combat::orientation_of(facing);
    model.real_orientation = real_orientation_of(facing);
    auto view = scene_view_;
    view.camera = sim_->wide()->view_camera(eye);
    view.real_camera = real_view_camera(*sim_->wide(), eye);
    view.window = scene;
    auto extent = painter_->extent_of(view, model);
    if (extent)
        extent->x -= view.window.left, extent->y -= view.window.top;
    return extent;
}

void wide_combat_screen::draw_target_mark_wide(render::renderer& r, const render::view& window,
                                               int eye, const space3d::view_window& scene,
                                               int focal) {
    if (target_ < 0 || !assets_.math)
        return;
    const auto& mark = assets_.layout.target_mark;
    const auto d = target_from_view_wide(eye);
    const auto projection = sim_->wide()->view_projection(eye);
    auto seen = flight::camera_vector(projection, d[0], d[1], d[2]);
    if (drawing_between_) {
        // (Between the ticks, with the parts of a unit of its place, as its mesh is drawn: the
        // camera's sums are linear, so those of the parts, in 256ths, are added a 256th each.)
        const auto part = sim_->wide()->view_from_eye_part(eye, target_);
        const auto more = flight::camera_vector(projection, part[0], part[1], part[2]);
        seen.right += more.right / 256, seen.up += more.up / 256, seen.ahead += more.ahead / 256;
    }
    draw_target_mark(r, window,
                     place_target_mark(seen, sim_->at(target_).radius,
                                       target_extent_wide(eye, scene), window.max_x + 1,
                                       window.max_y + 1, focal, assets_.layout.square_models, mark),
                     mark.colour, mark.arrow);
}

/// The target display's model turns by the heading, in real numbers.
void wide_combat_screen::turn_target_model(present::draw_object& model,
                                           std::uint16_t heading) const {
    model.real_orientation = real_object_orientation(heading, 0, 0);
    target_pose_ =
        target_ >= 0 && !still_target_ ? pose_of_body(target_, particles_at_) : std::nullopt;
    if (target_pose_)
        model.pose = &*target_pose_;
}

/// The bracket on the chosen target of a wide fight, wherever the view puts it.
void wide_combat_screen::draw_target_bracket(render::renderer& r, const render::view& window,
                                             int cx, int cy) {
    if (target_ < 0 || !assets_.math)
        return;
    const auto& fight = *sim_->wide();
    // The layout's own mark, where it has one: at any range, from the view that is drawn, with an
    // arrow toward a target out of it.
    if (assets_.layout.target_mark.shown) {
        draw_target_mark_wide(r, window, 0, scene_window(), view_focal());
        return;
    }
    if (!assets_.bracket)
        return;
    // (Out of a window, or a free eye, the bracket is where the target is in that view, and none
    // for a target behind it.)
    if (fight.view_is_moved(0)) {
        const auto d = fight.view_from_eye(0, target_);
        draw_bracket_wide(r, window, *assets_.bracket, fight.view_projection(0), d[0], d[1], d[2],
                          cx, cy, view_focal(), assets_.layout.square_models);
        return;
    }
    const auto me = fight.look(0);
    const auto d = fight.from_eye(0, target_);
    draw_bracket_wide(r, window, *assets_.bracket, *assets_.math, me.heading, me.pitch, me.roll,
                      d[0], d[1], d[2], cx, cy, view_focal(), assets_.layout.square_models);
}

/// The chosen target as the display shows it, from the wide fight itself or (not settled yet) from
/// a copy that changes nothing.
shown_target wide_combat_screen::target_now(bool settled) {
    if (settled)
        return show_target_wide(*sim_->wide(), target_, target_spin_);
    const auto copy = sim_->clone();
    return show_target_wide(*copy->wide(), target_, target_spin_);
}

void wide_combat_screen::draw_turret_mark(render::renderer& r, const render::view& window,
                                          const space3d::view_window& scene, int focal) {
    draw_target_mark_wide(r, window, 1, scene, focal);
}

} // namespace starspeed::games::screens
