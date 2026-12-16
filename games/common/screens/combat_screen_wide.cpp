// The twins of what the combat screen reads from the original games' world, for a fight flown in
// the wide one. Each is reached by one line at the top of the function it stands for (see
// `docs/contributing/wide_presentation.md`). The turret is flown the way the original's is: the
// screen turns its own attitude and gives it to the turret's body, which no steering reaches.
#include "games/common/combat/fight_pace.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/motion.h"
#include "games/common/flight/projection.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/dust_between.h"
#include "games/common/screens/scenery_models.h"
#include "games/common/screens/screens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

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

/// The number of the species met (-1 where there is none), as the view tips ships by.
int species_number_of(const combat_screen::assets& a) {
    return a.species ? a.species->number() : -1;
}
} // namespace

/// What the controls need to know of what is flown, from the wide world's body.
controls::flight_situation combat_screen::situation_wide() const {
    const auto& world = sim_->wide()->world_ref();
    const auto flown = static_cast<std::size_t>(world.viewpoint);
    // (The last: the mouse steers finely here, in a pack game's fight; see `fine_mouse`.)
    return {world.viewpoint,
            assets_.airplane_control && *assets_.airplane_control,
            world.bodies[flown].turn_rate,
            world.held,
            flown == 0 ? turn_percent_ : 100,
            true};
}

/// The turn this frame asks for, made as the original's is (a share of a second's turn, or the
/// frame's own) and given to the wide world; the stars follow what was turned. The turret is
/// turned on the screen's own attitude and shown to its body in `move_flown_wide`.
void combat_screen::steer_wide() {
    const auto now = situation_wide();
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
void combat_screen::move_flown_wide() {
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
void combat_screen::move_dust_wide(bool glide, int trail_of, int trail_per) {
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

/// The sky and the dust as seen through the camera of the body that looks (the ship, or the craft
/// flown where `look` is the craft's).
void combat_screen::draw_sky_wide(const flight::attitude& look, flight::dust& dust, int left,
                                  int top, int w, int h, int focal) {
    const int eye = &look == &missile_attitude_ ? sim_->viewpoint() : 0;
    const auto camera = sim_->wide()->view_projection(eye);
    const auto& l = assets_.layout;
    if (sky_on()) {
        sky_marks_.clear();
        // (Out of a window the lines are drawn from the way the ship goes as that window sees
        // it: a window that looks astern has the stars stream toward its middle. So does a free
        // eye, outside the body it is the view of. Without either the lines run from the point
        // below, as they always did.)
        std::optional<flight::sky::streak> going;
        if (sim_->wide()->view_is_moved(eye)) {
            const auto& world = sim_->wide()->world_ref();
            const auto& body = world.bodies[static_cast<std::size_t>(eye)];
            auto way = l.sky.streak_from_motion
                           ? world.velocity_of(body)
                           : combat::wide::vec{body.facing[1], body.facing[4], body.facing[7]};
            going = flight::sky::streak{way.x, way.y, way.z,
                                        std::max(0, streak_percent()) * l.sky.stretch};
        }
        // (Placed to the nearest unit of their finer places, so that as the view turns they move a
        // unit at a time with the meshes, on every path: see `flight::sky::project`.)
        sky_.project(camera, focal, sky_marks_, going ? &*going : nullptr, l.square_models, true);
        // (The streaks run away from the point the body really goes toward, whatever pushes it: its
        // nose, its drift, gravity and recoil. Still, or going backward, it is the middle.)
        int from_x = 0, from_y = 0;
        if (l.sky.streak_from_motion) {
            const auto& world = sim_->wide()->world_ref();
            const auto v = world.velocity_of(world.bodies[static_cast<std::size_t>(eye)]);
            const auto far = [](std::int32_t n) {
                return static_cast<std::int32_t>(
                    std::clamp<std::int64_t>(n * 256ll, -1 << 30, 1 << 30));
            };
            const auto heads = flight::project_point_wide(camera, far(v.x), far(v.y), far(v.z), 0,
                                                          0, focal, l.square_models);
            if (heads.in_front)
                from_x = std::clamp<int>(heads.x, -w, w), from_y = std::clamp<int>(heads.y, -h, h);
        }
        compositor_.sky_stars(sky_marks_, std::span(sky_entries_).first(sky_entry_count_), left,
                              top, w, h, std::max(0, streak_percent()) * l.sky.stretch, from_x,
                              from_y);
    }
    if (dust.size() > 0) {
        dust_specks_.clear();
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
        std::array<int, 3> shift{};
        std::array<std::int32_t, 3> beyond{};
        if (dust_eye_ == eye) {
            const auto at = sim_->wide()->world_ref().view_eye_at(eye);
            const std::array<std::int64_t, 3> now{at.x, at.y, at.z};
            if (drawing_between_)
                shift = dust_shift_between(dust_at_, {at.x >> 8, at.y >> 8, at.z >> 8},
                                           dust_glided_, dust_behind_, dust_pace_);
            for (std::size_t k = 0; k < 3; ++k) {
                const std::int64_t d = drawing_between_ ? now[k] - (now[k] >> 8) * 256
                                                        : now[k] - std::int64_t{dust_at_[k]} * 256;
                beyond[k] = std::abs(d) <= most_dust_beyond ? static_cast<std::int32_t>(d) : 0;
            }
        }
        dust.project(camera, focal, dust_specks_, l.square_models, beyond, shift, true);
        compositor_.dust_specks(dust_specks_, std::span(dust_entries_).first(dust_entry_count_),
                                left, top, w, h);
    }
}

/// What the view of `eye` holds in this frame of a wide fight (as `look_out` does for the
/// original's): the things in view, the beams and a ray, seen through the body's own camera.
combat_screen::view_of_frame combat_screen::look_out_wide(combat::wide_fight& fight,
                                                          const scene_eye& from, bool rays,
                                                          bool advance) {
    view_of_frame view;
    view.eye = from.eye;
    // (A picture drawn between the ticks keeps the parts of a unit of every place: the look taken
    // at a frame has whole units, as every picture at a tick has.)
    view.wide_seen = look_from_wide(fight, from.eye, false,
                                    {species_number_of(assets_), assets_.traits.view_tipped},
                                    advance, drawing_between_);
    const auto camera = fight.view_projection(from.eye);
    const int max_x = from.window.right - from.window.left,
              max_y = from.window.bottom - from.window.top;
    const bool square = assets_.layout.square_models;
    view.beams = beams_wide(fight, camera, from.eye, max_x, max_y, square);
    if (fight.ray_struck())
        // (The glare fills the view, as a ray on the glass: from outside the body struck there is
        // no glass, and the view shows what it shows of a blow.)
        view.glare = !fight.eye_is_free(from.eye);
    else if (const auto ray = fight.ray(); ray && rays)
        view.ray = ray_shape_wide(
            fight, camera, from.eye, *ray, max_x, max_y,
            [this](int n) { return int{rng_.below(static_cast<std::int16_t>(n))}; }, square);
    return view;
}

/// What was lit, which picture each blast showed and which ships were shown as their shields in the
/// frame's own look stay so in the ticks until the next frame (as the cockpit's view, taken once a
/// frame, shows them): a hit lights a ship for the frames it is counted down in, not for the one
/// tick it is counted in. The way each body is turned is not kept: it is the one `now` was looked
/// at with, the body's attitude where it is drawn (on the render clock, with its place and the
/// camera), not the frame's, which is the world's at the newest frame and changes only when a frame
/// runs (with the frame's, a turning body was drawn turned up to two frames ahead of its own place,
/// in steps 15 times a second).
void combat_screen::keep_frames_lights(view_of_frame& now) const {
    const auto& world = sim_->wide()->world_ref();
    const tipped_ships tipped{species_number_of(assets_), assets_.traits.view_tipped};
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
                item.orientation = combat::orientation_of(
                    item.how == seen_object::as::shield ? b.facing : drawn_facing(b, tipped));
            }
        }
    }
}

/// The things of a wide fight drawn from `eye` into `pixels`: the models in their places from the
/// camera of the body, the shields as their boxes, then the beams, the ray and the glare.
void combat_screen::draw_objects_wide_into(std::uint8_t* pixels, int stride, int eye,
                                           const flight::attitude& look,
                                           const space3d::view_window& window) {
    scene_view_.camera = sim_->wide()->view_camera(eye);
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
    const bool outside = cinematic_moved_ || cinematic_now_ >= 0 || drawing_on_clock_;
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
    drawn_things_.assign(view.wide_seen.begin(), view.wide_seen.end());
    // (Coming out of the drive, everything is still that much further along the way in.)
    const int back = held_back();
    present::paint_target target{pixels, stride};
    use_mesh_layer(target, true);
    painter_->begin(scene_view_, target);
    const auto camera = sim_->wide()->view_projection(eye);
    for (auto item : view.wide_seen) {
        if (item.sky) {
            draw_sky_body(item, camera);
            continue;
        }
        if (item.scenery) {
            draw_scenery_body(item, camera);
            continue;
        }
        item.y += back;
        if (item.how == seen_object::as::explosion) {
            // (A body whose end the pack's effects show as a burst has no models of a blast.)
            if (burst_view_.covers(item.radius))
                continue;
            shrink_explosion_wide(item);
        }
        if (item.how == seen_object::as::shield) {
            if (!assets_.shield_box || !assets_.boxes)
                continue;
            for (const auto& box : assets_.boxes->boxes_for(
                     sim_->at(item.index).model, assets_.species ? assets_.species->number() : 0)) {
                const auto shape = box_shape(assets_.shield_box->objects[0], box);
                auto model = present::object_of(*assets_.shield_box, 0);
                model.original = &shape;
                model.x = item.x, model.y = item.z, model.z = -item.y;
                model.part = parts_of(item);
                model.orientation = item.orientation;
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
        model.x = item.x, model.y = item.z, model.z = -item.y;
        model.part = parts_of(item);
        model.orientation = item.orientation;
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

/// A body of scenery as a mesh in the ships' own pass, so that a ship in front of it is in front
/// and a ship behind it is hidden. Its mesh has a radius of `list_radius` units and is drawn as
/// large as the body's radius; a body too far for the painter's depths (the far clip is 65,538
/// units) is drawn as the same picture nearer and smaller (its place and size both scaled by what
/// brings it within 60,000), which no ship can tell from where it is. It is lit from the way its
/// pack gives (fixed in the world, so that it keeps its day side as the ship flies round it), or
/// from the ship.
void combat_screen::draw_scenery_body(const seen_wide& item, const flight::matrix& camera) {
    const auto& set = assets_.scenery_bodies;
    // (A presentation that draws no meshes does not show the bodies.)
    if (const auto* const drawing = assets_.player.presentation;
        !drawing || !drawing->draws_meshes())
        return;
    std::size_t at = 0;
    while (at < scenery_index_.size() && scenery_index_[at] != item.index)
        ++at;
    if (at >= set.items.size() || at >= scenery_index_.size())
        return;
    const auto& body = set.items[at];
    const present::model_ref mesh{set.set, body.mesh};
    if (!painter_->has_model(mesh))
        return;
    constexpr double reach = 60000.0;
    const double away =
        std::sqrt(double(item.x) * item.x + double(item.y) * item.y + double(item.z) * item.z);
    const double k = std::min(1.0, reach / std::max(1.0, away + item.radius));
    present::draw_object o;
    o.model = mesh;
    if (item.part[0] != 0 || item.part[1] != 0 || item.part[2] != 0) {
        // (Drawn between the ticks: the place with its parts of a unit, scaled as a whole.)
        const std::array<double, 3> at{(item.x + item.part[0] / 256.0) * k,
                                       (item.z + item.part[2] / 256.0) * k,
                                       -(item.y + item.part[1] / 256.0) * k};
        std::array<std::int32_t, 3> whole{};
        for (std::size_t c = 0; c < 3; ++c) {
            whole[c] = static_cast<std::int32_t>(std::floor(at[c]));
            o.part[c] = static_cast<float>(at[c] - whole[c]);
        }
        o.x = whole[0], o.y = whole[1], o.z = whole[2];
    } else {
        o.x = static_cast<std::int32_t>(std::lround(item.x * k));
        o.y = static_cast<std::int32_t>(std::lround(item.z * k));
        o.z = -static_cast<std::int32_t>(std::lround(item.y * k));
    }
    o.orientation = item.orientation;
    o.size = static_cast<float>(item.radius * k / std::max(1, body.list_radius));
    o.light = body.eye_lit ? space3d::vec3{0, 0, 16384} : light_in_camera(body.light, camera);
    painter_->draw(o);
}

/// A body of the sky as a mesh behind everything: where and as large as the view gives it (the
/// same angle as the true body has from the eye, nearer and smaller), lit as the scenery's are.
void combat_screen::draw_sky_body(const seen_wide& item, const flight::matrix& camera) {
    const auto& set = assets_.scenery_bodies;
    const auto& sky = assets_.scenery_sky;
    if (const auto* const drawing = assets_.player.presentation;
        !drawing || !drawing->draws_meshes())
        return;
    if (item.index < 0 || static_cast<std::size_t>(item.index) >= sky.items.size())
        return;
    const auto& body = sky.items[static_cast<std::size_t>(item.index)];
    const present::model_ref mesh{set.set, body.mesh};
    if (!painter_->has_model(mesh))
        return;
    present::draw_object o;
    o.model = mesh;
    o.x = item.x;
    o.y = item.z;
    o.z = -item.y;
    o.orientation = item.orientation;
    o.size = static_cast<float>(item.radius) / static_cast<float>(std::max(1, body.list_radius));
    o.light = body.eye_lit ? space3d::vec3{0, 0, 16384} : light_in_camera(body.light, camera);
    painter_->draw(o);
}

/// The marks of the radar for a wide fight: every body but the viewer's own, the ship among them
/// from a craft, at its exact offset from the eye (one beyond the radar's range is not drawn).
/// Where the radar marks bodies, the system's own are marked too: a body of the scenery (a second
/// body like a ship's blip, a world or a sun as a dot) and each of the sky, a dot at the rim of the
/// field in its direction when it is beyond the range, in its own colour.
std::vector<flight::radar::contact_wide> combat_screen::radar_marks(int eye) const {
    std::vector<flight::radar::contact_wide> marks;
    const auto& fight = *sim_->wide();
    for (int i = eye == 0 ? 1 : 0; i < sim_->count(); ++i) {
        const auto o = sim_->at(i);
        if (i == eye || o.state() == 0 || o.category == 7 || o.category == 8 || o.category == 0x80)
            continue;
        const auto d = fight.from_eye(eye, i);
        flight::radar::contact_wide c;
        c.dx = d[0], c.dy = d[1], c.dz = d[2];
        c.category = o.category;
        c.chosen = i == target_;
        // (With the target mark the target's box is in its colour, and a target past the radar's
        // range is kept at the rim.)
        if (c.chosen && assets_.layout.target_mark.shown) {
            c.box_colour = assets_.layout.target_mark.colour;
            c.clamp = true;
        }
        marks.push_back(c);
    }
    if (!radar_.marks_bodies())
        return marks;
    const auto& set = assets_.scenery_bodies;
    for (std::size_t k = 0; k < scenery_index_.size() && k < set.items.size(); ++k) {
        const auto& item = set.items[k];
        if (item.radar == 0 || scenery_index_[k] < 0)
            continue;
        const auto d = fight.from_eye(eye, scenery_index_[k]);
        flight::radar::contact_wide c;
        c.dx = d[0], c.dy = d[1], c.dz = d[2];
        c.colour = item.radar_colour;
        // (A second body, in range, is the blip of a ship; out of it, a dot at the rim as the
        // others.)
        if (item.radar == 2 && radar_.sees(c))
            c.category = 5;
        else
            c.dot = true, c.clamp = true;
        marks.push_back(c);
    }
    const auto& sky = assets_.scenery_sky;
    for (std::size_t k = 0; k < sky_index_.size() && k < sky.items.size(); ++k) {
        if (sky_index_[k] < 0 || !sky.items[k].radar)
            continue;
        const auto sight = fight.world_ref().sky_from_eye(eye, sky_index_[k]);
        flight::radar::contact_wide c;
        c.dx = sight.offset.x >> 8, c.dy = sight.offset.y >> 8, c.dz = sight.offset.z >> 8;
        c.colour = sky.items[k].radar_colour;
        c.dot = true, c.clamp = true;
        marks.push_back(c);
    }
    return marks;
}

void combat_screen::draw_radar_contacts_wide(flight::radar_canvas& canvas, int eye) {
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
std::array<std::int32_t, 3> combat_screen::target_from_view_wide(int eye) const {
    auto d = sim_->wide()->view_from_eye(eye, target_);
    if (eye == 0)
        d[1] += held_back();
    return d;
}

/// What the chosen target's mesh covers of the view, from the view's top left corner: placed as
/// `draw_objects_wide_into` places it, from the world as it is (the shield's boxes in its place for
/// a moment do not move the answer). None for one that has no mesh or is a blast.
std::optional<present::seen_extent>
combat_screen::target_extent_wide(int eye, const space3d::view_window& scene) const {
    const auto& fight = *sim_->wide();
    const auto& body = fight.world_ref().bodies[static_cast<std::size_t>(target_)];
    if (body.state() == 0x8000)
        return std::nullopt;
    const auto& catalog = (body.model >> 8) == 1 ? assets_.enemy : assets_.player.models;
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
    model.orientation = combat::orientation_of(
        drawn_facing(body, {species_number_of(assets_), assets_.traits.view_tipped}));
    auto view = scene_view_;
    view.camera = sim_->wide()->view_camera(eye);
    view.window = scene;
    auto extent = painter_->extent_of(view, model);
    if (extent)
        extent->x -= view.window.left, extent->y -= view.window.top;
    return extent;
}

void combat_screen::draw_target_mark_wide(render::renderer& r, const render::view& window, int eye,
                                          const space3d::view_window& scene, int focal) {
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

/// The flight path marker's place: the velocity of the ship's centre through the camera of the view
/// that is drawn (a window's, where the view looks out of one). It only reads the fight.
std::optional<flight_path_place> combat_screen::flight_path_now() const {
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

/// The bracket on the chosen target of a wide fight, wherever the view puts it.
void combat_screen::draw_target_bracket_wide(render::renderer& r, const render::view& window,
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
shown_target combat_screen::shown_target_wide(bool settled) {
    if (settled)
        return show_target_wide(*sim_->wide(), target_, target_spin_);
    const auto copy = sim_->clone();
    return show_target_wide(*copy->wide(), target_, target_spin_);
}

} // namespace starspeed::games::screens
