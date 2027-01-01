// What a 3D scene is at each tick (see the header).
#include "games/wide/scene3d/scene3d_director.h"

#include "core/words.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/scene3d/scene3d_camera.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::scene3d {

int fade::amount(std::int64_t now) const {
    const std::int64_t share = share_of_time(begun, ticks, now);
    const auto part = static_cast<int>(share * 256 / whole_share);
    return out ? part : 256 - part;
}

namespace {

director_setup with_stream(director_setup setup, core::rng* stream) {
    setup.env.rng = stream;
    return setup;
}

} // namespace

director::director(director_setup setup)
    : setup_(with_stream(std::move(setup), &world_rng_)),
      world_(setup_.env, setup_.ticks_per_second, setup_.scenery_bodies, setup_.sky_bodies),
      boxes_(setup_.boxes), rng_(static_cast<std::uint32_t>(setup_.seed)), log_(setup_.log) {
    // (Until the scene shows a camera: from the world's middle, looking ahead.)
    eye_.viewer = 0;
    world_.set_hulls(setup_.hulls);
}

core::result<void> director::take_set(const set_record& set) {
    stars_ = set.stars;
    dust_ = set.dust;
    paths_ = set.paths;
    // (The set's boxes over the pack's, each font they name one the game has.)
    for (const auto& [name, box] : set.boxes.boxes)
        if (const auto problem = font_problem(box); !problem.empty())
            return core::fail(core::errc::not_found,
                              core::tr("scene3d_director.boxes", {name, problem}));
    boxes_ = ui::lay_over(std::move(boxes_), set.boxes);
    if (set.system)
        if (auto placed = set_system(*set.system); !placed)
            return core::fail(placed.error().code,
                              core::tr("scene3d_director.system", {placed.error().message}));
    for (const auto& b : set.bodies) {
        auto made = world_.add(b, setup_.models, tick_);
        if (!made)
            return core::fail(core::errc::invalid,
                              core::tr("scene3d_director.body", {b.id, made.error().message}));
        if (!b.animate.clip.empty())
            if (const auto played = animate(*made, b.animate); !played)
                return core::fail(core::errc::invalid, core::tr("scene3d_director.body",
                                                                {b.id, played.error().message}));
        if (!b.expression.empty())
            if (const auto shown = express(*made, b.expression); !shown)
                return core::fail(core::errc::invalid,
                                  core::tr("scene3d_director.body", {b.id, shown.error().message}));
        // (A place found from another body, or from the star system's, as it is now.)
        if (b.place) {
            const auto found = where(*b.place);
            if (!found)
                return core::fail(core::errc::invalid, core::tr("scene3d_director.body_2",
                                                                {b.id, found.error().message}));
            if (*found) {
                std::optional<std::array<angle, 3>> turn = (*found)->turn;
                if (!turn && b.turn != std::array<int, 3>{})
                    turn = std::array<angle, 3>{angle_of_degrees(b.turn[0]),
                                                angle_of_degrees(b.turn[1]),
                                                angle_of_degrees(b.turn[2])};
                world_.place(*made, (*found)->at, turn, tick_);
            }
        }
    }
    // (What is held, when all that may hold it are there.)
    for (const auto& b : set.bodies)
        if (b.held)
            if (const auto held = hold(world_.slot_of(b.id), *b.held); !held)
                return core::fail(core::errc::invalid,
                                  core::tr("scene3d_director.body", {b.id, held.error().message}));
    for (const auto& c : set.cameras)
        if (auto made = add_camera(c); !made)
            return std::unexpected(made.error());
    for (const auto& c : set.cockpits)
        if (auto made = add_cockpit(c); !made)
            return std::unexpected(made.error());
    return {};
}

core::result<void> director::set_system(const system_record& system) {
    if (system_)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.scene_set_star_system_already"));
    if (!setup_.system)
        return core::fail(core::errc::not_found,
                          core::tr("scene3d_director.game_shows_no_star_systems"));
    auto look = setup_.system(system);
    if (!look)
        return std::unexpected(look.error());
    const auto hidden = [&system](const std::string& id) {
        return std::ranges::find(system.hide, id) != system.hide.end();
    };
    std::erase_if(look->bodies.items, [&](const auto& item) { return hidden(item.id); });
    std::erase_if(look->sky.items, [&](const auto& item) { return hidden(item.id); });
    if (system.frozen) {
        for (auto& item : look->bodies.items)
            item.turn_seconds = 0;
        for (auto& item : look->sky.items)
            item.turn_seconds = 0;
    }
    look_ = std::make_shared<const screens::system_look>(std::move(*look));
    system_ = system;
    if (!world_.place_system(*look_, tick_)) {
        const auto scenery = look_->bodies.items.size(), sky = look_->sky.items.size();
        if (scenery > static_cast<std::size_t>(std::max(0, setup_.scenery_bodies)) ||
            sky > static_cast<std::size_t>(std::max(0, setup_.sky_bodies)))
            unplaced_ = core::tr("scene3d_director.star_system_has_bodies_scenery",
                                 {std::to_string(scenery), std::to_string(sky),
                                  std::to_string(setup_.scenery_bodies),
                                  std::to_string(setup_.sky_bodies)});
        else
            unplaced_ = core::tr("scene3d_director.body_star_system_could_not");
        note(unplaced_);
        if (setup_.warn)
            setup_.warn(unplaced_);
    }
    return {};
}

std::string director::body_problem(std::string_view id) const {
    if (world_.slot_of(id) >= 0)
        return {};
    if (!system_body_name(id))
        return core::tr("scene3d_director.no_body_scene", {std::string(id)});
    if (!system_)
        return core::tr("scene3d_director.star_systems_body_scene_no", {std::string(id)});
    if (!unplaced_.empty())
        return core::tr("scene3d_director.not_scene", {std::string(id), unplaced_});
    if (world_.sky_of(id) >= 0)
        return core::tr("scene3d_director.body_star_systems_sky_too", {std::string(id)});
    return core::tr("scene3d_director.star_system_has_no_body", {std::string(id)});
}

core::result<std::optional<spot>> director::where(const place_ref& place) const {
    spot out;
    const auto missing = [&](const std::string& why) -> core::result<std::optional<spot>> {
        if (place.optional)
            return std::optional<spot>{};
        return core::fail(core::errc::not_found, why);
    };
    switch (place.what) {
    case place_ref::kind::point:
        out.at = fine_place(place.at);
        return out;
    case place_ref::kind::arrival:
        if (!system_)
            return core::fail(core::errc::invalid,
                              core::tr("scene3d_director.sys_arrival_star_systems_place"));
        return out;
    case place_ref::kind::of: {
        const int slot = world_.slot_of(place.body);
        if (slot < 0)
            return missing(body_problem(place.body));
        out.at = in_axes_of(world_.at(slot), world_.facing(slot), fine_place(place.at));
        return out;
    }
    case place_ref::kind::dock: {
        const int slot = world_.slot_of(place.body);
        if (slot < 0)
            return missing(body_problem(place.body));
        const auto dock = world_.dock_of(slot);
        if (!dock)
            return missing(core::tr("scene3d_director.has_no_docking_place", {place.body}));
        out.at = in_axes_of(dock->at, dock->facing, fine_place(place.at));
        if (place.turn) {
            std::array<angle, 3> turn{};
            combat::wide::angles_of(dock->facing, turn[0], turn[1], turn[2]);
            out.turn = turn;
        }
        return out;
    }
    case place_ref::kind::toward: {
        vec64 to;
        if (const int slot = world_.slot_of(place.body); slot >= 0) {
            to = world_.at(slot);
        } else if (const int sky = world_.sky_of(place.body); sky >= 0) {
            // (A body of the sky is up to 2^40 units off: in fine units it is within 2^48.)
            const auto at = world_.sky_at(sky);
            to = {at[0] * 256, at[1] * 256, at[2] * 256};
        } else {
            return missing(body_problem(place.body));
        }
        if (to == vec64{})
            return core::fail(
                core::errc::invalid,
                core::tr("scene3d_director.origin_there_no_way_toward", {place.body}));
        const auto way = combat::wide::unit30(to);
        const std::int64_t far = place.distance * 256;
        out.at = {combat::wide::mul30(way.x, far), combat::wide::mul30(way.y, far),
                  combat::wide::mul30(way.z, far)};
        return out;
    }
    }
    return out;
}

void director::set_sky(std::optional<bool> stars, std::optional<bool> dust) {
    if (stars)
        stars_ = *stars;
    if (dust)
        dust_ = *dust;
}

int director::camera_of(std::string_view id) const {
    for (std::size_t i = 0; i < cameras_.size(); ++i)
        if (cameras_[i].id == id)
            return static_cast<int>(i);
    return -1;
}

core::result<int> director::add_camera(camera_record camera) {
    if (camera_of(camera.id) >= 0)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.there_camera_already", {camera.id}));
    if (cameras_.size() >= ceilings::cameras)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.scene_has_cameras_already_technical",
                                   {std::to_string(ceilings::cameras)}));
    if (!camera.cinematic.empty()) {
        const auto* view = setup_.cinematic ? setup_.cinematic(camera.cinematic) : nullptr;
        if (!view)
            return core::fail(core::errc::not_found,
                              core::tr("scene3d_director.camera_cinematic_names_which_no",
                                       {camera.id, camera.cinematic}));
        camera.view = *view;
        camera.view.id = camera.id;
    }
    if (const auto problem = camera_problem(camera); !problem.empty())
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.camera", {camera.id, problem}));
    // (A star system's body it names must be in the scene, unless the camera is optional.)
    bool absent = false;
    for (const auto& [key, id] : {std::pair{"of", &camera.of}, std::pair{"target", &camera.target},
                                  std::pair{"look", &camera.look}})
        if (system_body_name(*id))
            if (const auto problem = body_problem(*id); !problem.empty()) {
                if (!camera.optional)
                    return core::fail(core::errc::not_found, core::tr("scene3d_director.camera_2",
                                                                      {camera.id, key, problem}));
                absent = true;
            }
    cameras_.push_back(std::move(camera));
    absent_.push_back(absent);
    return static_cast<int>(cameras_.size()) - 1;
}

bool director::camera_absent(int number) const {
    return number >= 0 && static_cast<std::size_t>(number) < absent_.size() &&
           absent_[static_cast<std::size_t>(number)];
}

const camera_record* director::camera(int number) const {
    return number >= 0 && static_cast<std::size_t>(number) < cameras_.size()
               ? &cameras_[static_cast<std::size_t>(number)]
               : nullptr;
}

int director::cockpit_of(std::string_view id) const {
    for (std::size_t i = 0; i < cockpits_.size(); ++i)
        if (cockpits_[i].record.id == id)
            return static_cast<int>(i);
    return -1;
}

core::result<int> director::add_cockpit(cockpit_record cockpit) {
    const std::string named = core::tr("scene3d_director.cockpit", {cockpit.id});
    if (cockpit_of(cockpit.id) >= 0)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.there_cockpit_already", {cockpit.id}));
    if (cockpits_.size() >= ceilings::cockpits)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.scene_has_cockpits_already_technical",
                                   {std::to_string(ceilings::cockpits)}));
    if (world_.slot_of(cockpit.of) < 0)
        return core::fail(
            core::errc::invalid,
            core::tr("scene3d_director.names_which_no_body_scene", {named, cockpit.of}));
    cockpit_entry e;
    if (setup_.look_of_cockpit) {
        auto look = setup_.look_of_cockpit(cockpit);
        if (!look)
            return core::fail(look.error().code, named + look.error().message);
        e.look = std::move(*look);
    } else if (cockpit.layout != cockpit_record::layout_kind::none) {
        return core::fail(core::errc::not_found,
                          core::tr("scene3d_director.game_shows_no_cockpit_layouts", {named}));
    }
    e.record = std::move(cockpit);
    cockpits_.push_back(std::move(e));
    return static_cast<int>(cockpits_.size()) - 1;
}

const cockpit_record* director::cockpit(int number) const {
    return number >= 0 && static_cast<std::size_t>(number) < cockpits_.size()
               ? &cockpits_[static_cast<std::size_t>(number)].record
               : nullptr;
}

void director::view_cockpit(int number, std::optional<cockpit_record::hud_kind> hud) {
    if (!cockpit(number))
        return;
    cockpit_viewing_ = number;
    hud_ = hud;
    blend_.ticks = 0;
}

cockpit_record::hud_kind director::shown_hud() const {
    const auto* shown = cockpit(cockpit_viewing_);
    if (!shown)
        return cockpit_record::hud_kind::none;
    return hud_ ? *hud_ : shown->shown_hud();
}

void director::set_readings(int number, cockpit_readings readings) {
    if (cockpit(number))
        cockpits_[static_cast<std::size_t>(number)].readings = std::move(readings);
}

const cockpit_readings* director::readings(int number) const {
    return cockpit(number) ? &cockpits_[static_cast<std::size_t>(number)].readings : nullptr;
}

void director::settle_cockpit() {
    const auto& e = cockpits_[static_cast<std::size_t>(cockpit_viewing_)];
    auto& fight = world_.fight();
    fight.clear_free_eye();
    const int slot = world_.slot_of(e.record.of);
    cockpit_body_ = slot;
    fov_ = e.record.fov > 0 ? e.record.fov : 60;
    if (slot < 0) {
        // (Its body has been taken out: the world's middle, looking ahead.)
        fight.clear_view_window();
        eye_ = {};
        return;
    }
    // The eye: the window's, or the body's own (the layout's for the player's ship, which gives
    // none), turned with the body.
    combat::wide::view_window window;
    if (e.look.window) {
        window = *e.look.window;
    } else if (const auto own = world_.eye(slot)) {
        window.offset = *own;
    } else if (slot == 0) {
        window.offset = e.look.eye;
    }
    window.viewer = slot;
    fight.set_view_window(window);
    const auto& w = fight.world_ref();
    eye_.viewer = slot;
    eye_.at = w.view_eye_at(slot);
    eye_.facing = w.view_facing(slot);
}

void director::view(int number, std::int64_t blend, ease how) {
    // (A camera of a body the star system has not is not cut to.)
    if (camera_absent(number))
        return;
    // (From a cockpit, a blend is a cut: the camera shown last is not where the picture is.)
    if (std::exchange(cockpit_viewing_, -1) >= 0)
        shown_ = -1;
    const bool from_camera = blend > 0 && camera_.ready() && camera(shown_) != nullptr;
    if (from_camera && blend_.ticks > 0) {
        // (Begun during another blend: from the eye shown now, standing still.)
        blend_.from = -1;
        blend_.still = eye_;
        blend_.still_fov = fov_;
    } else if (from_camera) {
        blend_.from = shown_;
        blend_.camera = camera_;
    }
    blend_.ticks = from_camera ? blend : 0;
    blend_.begun = tick_;
    blend_.how = how;
    viewing_ = number;
    cut_ = true;
}

void director::shake(int amount, std::int64_t ticks) {
    shake_.amount = std::clamp(amount, 0, 256);
    shake_.begun = tick_;
    shake_.ticks = std::max<std::int64_t>(1, ticks);
}

int director::blow(std::int64_t at) const {
    const std::int64_t left = shake_.begun + shake_.ticks - at;
    if (shake_.amount <= 0 || at < shake_.begun || left <= 0)
        return 0;
    return static_cast<int>(shake_.amount * left / shake_.ticks);
}

int director::shake_frames(std::int64_t at) const {
    return static_cast<int>(std::clamp<std::int64_t>((at - shake_.begun) / 4, 0, 1 << 30));
}

// ---- the drive ----------------------------------------------------------------------------------

void director::drive(int level, std::int64_t ticks, ease how) {
    drive_.from = drive_level(tick_);
    drive_.to = std::clamp(level, 0, 100);
    drive_.begun = tick_;
    drive_.ticks = std::max<std::int64_t>(0, ticks);
    drive_.how = how;
}

int director::drive_level(std::int64_t at) const {
    // (A share of the way that never goes back, times a whole difference, divided toward nothing:
    // never back either, and exact at both ends.)
    const std::int64_t share = eased(drive_.how, share_of_time(drive_.begun, drive_.ticks, at));
    return static_cast<int>(drive_.from +
                            std::int64_t{drive_.to - drive_.from} * share / whole_share);
}

void director::drive_along(int slot) {
    along_ = world_.id_of(slot).empty() ? -1 : slot;
    along_serial_ = along_ >= 0 ? world_.serial(along_) : 0;
}

int director::drive_along() const {
    return along_ >= 0 && world_.serial(along_) == along_serial_ ? along_ : -1;
}

// ---- effects ------------------------------------------------------------------------------------

core::result<int> director::blast(const blast_order& order) {
    const int body = order.body;
    const auto& numbers = setup_.env.numbers;
    std::int32_t radius = order.radius ? *order.radius : world_.radius(body);
    radius = std::max(1, radius);
    // (Drawn as a burst where the pack's effects have one for its radius, else as the models of
    // a fight's blast: the first of the explosion's seven of the game's own ships.)
    const auto* effects = setup_.effects.get();
    const bool burst = effects && effects->given && effects->burst_for(radius) != nullptr;
    std::uint16_t set_place = 0;
    if (const auto found =
            setup_.models ? setup_.models("ships", "6")
                          : core::result<found_model>(core::fail(
                                core::errc::not_found, core::tr("scene3d_director.no_models")));
        found)
        set_place = static_cast<std::uint16_t>(found->model >> 8);
    else if (!burst)
        return core::fail(
            core::errc::not_found,
            core::tr("scene3d_director.game_has_neither_models_blast", {std::to_string(radius)}));
    vec64 at = order.at, per_tick;
    if (body >= 0) {
        at = world_.at(body);
        if (order.keep_velocity) {
            // (It goes on as the body went in its last tick: where the body would be now, and on.)
            per_tick = world_.went(body);
            at = {at.x + per_tick.x, at.y + per_tick.y, at.z + per_tick.z};
        }
    }
    // (Turned as a fight turns a blast, from the scene's own numbers.)
    const auto heading = static_cast<angle>(rng_.next15() << 1) << 16;
    const auto pitch = static_cast<angle>(rng_.next15() << 1) << 16;
    auto made = world_.add_blast(at, radius, per_tick, {heading, pitch, 0}, set_place,
                                 numbers.explosion_life, tick_);
    if (!made)
        return made;
    if (body >= 0) {
        const auto id = world_.id_of(body);
        if (world_.of_system(body))
            world_.show(body, false);
        else
            world_.remove(body);
        glows_.erase(body);
        note("blast " + id + (burst ? " (a burst)" : ""));
    } else {
        note(std::string("blast at ") + std::to_string(at.x >> 8) + " " +
             std::to_string(at.y >> 8) + " " + std::to_string(at.z >> 8) +
             (burst ? " (a burst)" : ""));
    }
    effect_sound(order.sound ? *order.sound : setup_.blast_cue, "blast");
    return made;
}

void director::hit(const hit_order& order) {
    const int body = order.body;
    if (body < 0 || world_.id_of(body).empty())
        return;
    effect_sound(order.sound, "hit");
    // (A hidden body shows nothing of a blow.)
    if (!world_.shown(body)) {
        note(std::string("hit ") + world_.id_of(body) + ": not shown (the body is hidden)");
        return;
    }
    if (blows_.size() >= ceilings::blows) {
        note(std::string("hit ") + world_.id_of(body) + ": not shown (a technical ceiling)");
        return;
    }
    const auto& facing = world_.facing(body);
    const vec64 middle = world_.at(body);
    const std::int64_t radius = std::max<std::int64_t>(1, world_.radius(body)) * 256;
    // Where it struck, in the body's own axes: as given, or on its sphere toward where it came
    // from, or its middle.
    vec64 own;
    if (order.offset) {
        own = *order.offset;
    } else if (order.from) {
        const auto toward = combat::wide::unrotate(
            facing, {order.from->x - middle.x, order.from->y - middle.y, order.from->z - middle.z});
        const auto square = [](std::int64_t v) {
            const auto a = static_cast<std::uint64_t>(v < 0 ? -v : v) >> 8;
            return a * a;
        };
        const auto length = static_cast<std::int64_t>(
            combat::wide::isqrt64(square(toward.x) + square(toward.y) + square(toward.z)));
        if (length > 0) {
            const auto onto = [&](std::int64_t v) { return v * radius / (length * 256); };
            own = {onto(toward.x), onto(toward.y), onto(toward.z)};
        }
    }
    const auto in_world = combat::wide::rotate(facing, own);
    const auto narrow = [](std::int64_t v) {
        return static_cast<std::int32_t>(std::clamp<std::int64_t>(v, INT32_MIN, INT32_MAX));
    };
    blow_shown shown;
    auto& s = shown.strike;
    s.how = order.how;
    s.what = order.what;
    s.victim = body;
    s.damage = order.damage.value_or(0);
    s.offset = {narrow(in_world.x), narrow(in_world.y), narrow(in_world.z)};
    s.direction = {narrow(own.x), narrow(own.y), narrow(own.z)};
    s.ours = (world_.fight().world_ref().bodies[static_cast<std::size_t>(body)].owner) == 1;
    shown.damage = order.damage;
    blows_.push_back(shown);
    // The body lit as a fight's blow lights it: a frame's worth of ticks for each tick of a
    // frame on the hull, half as long on the shield, not at all where it was turned aside.
    const int frame = std::max(1, setup_.env.frame_ticks);
    const std::int64_t lit = order.flash                                  ? *order.flash
                             : order.what == combat::strike::result::hull ? std::int64_t{frame} * 4
                             : order.what == combat::strike::result::shield
                                 ? std::int64_t{frame / 2} * 4
                                 : 0;
    if (lit > 0)
        flash(body, lit, order.what == combat::strike::result::shield);
    note("hit " + world_.id_of(body));
}

bool director::loops(std::string_view cue) const {
    return !cue.empty() && setup_.cue_loops && setup_.cue_loops(cue);
}

void director::effect_sound(const std::string& cue, const char* what) {
    if (cue.empty())
        return;
    // (A sound that plays until it is stopped has no handle here to stop it by: not played.)
    if (loops(cue)) {
        note(std::string(what) + ": its sound \"" + cue +
             "\" plays until it is stopped, and is not played");
        return;
    }
    (void)start_sound(cue);
}

void director::flash(int slot, std::int64_t ticks, bool shield) {
    // (A shield is shown as the body's boxes: a body with none, and one of the star system's,
    // is lit instead.)
    if (shield && (world_.of_system(slot) || world_.boxes(slot).empty()))
        shield = false;
    world_.flash(slot, tick_ + std::max<std::int64_t>(0, ticks), shield, tick_);
}

core::result<void> director::beam(int from, int to, std::int64_t ticks) {
    std::erase_if(beams_, [this](const beam_up& b) { return b.until <= tick_; });
    if (beams_.size() >= ceilings::beams)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.scene_shows_beams_already_technical",
                                   {std::to_string(ceilings::beams)}));
    beams_.push_back(
        {from, to, world_.id_of(from), world_.id_of(to), tick_ + std::max<std::int64_t>(1, ticks)});
    note(std::string("beam ") + world_.id_of(from) + " to " + world_.id_of(to));
    return {};
}

core::result<std::int64_t> director::shoot(shot_order order) {
    const vec64 start = order.from >= 0 ? world_.at(order.from) : order.start;
    const vec64 to = order.target >= 0 ? world_.at(order.target) : order.to;
    // The ticks its way takes at its speed: the whole units of the distance, rounded up.
    const auto whole = [](std::int64_t a, std::int64_t b) {
        const auto d = static_cast<std::uint64_t>(a > b ? a - b : b - a) >> 8;
        return d * d;
    };
    const auto distance = static_cast<std::int64_t>(
        combat::wide::isqrt64(whole(start.x, to.x) + whole(start.y, to.y) + whole(start.z, to.z)));
    const std::int64_t speed = std::max<std::int64_t>(1, order.speed);
    const std::int64_t rate = world_.ticks_per_second();
    const std::int64_t ticks =
        std::clamp<std::int64_t>((distance * rate + speed - 1) / speed, 1, ceilings::ticks);
    auto made = world_.add_shot(order.model, order.ours, start, tick_);
    if (!made)
        return std::unexpected(made.error());
    if (const auto way = facing_toward(start, to))
        world_.place(*made, start, std::array<angle, 3>{(*way)[0], (*way)[1], 0}, tick_);
    shot_flying shot;
    shot.slot = *made;
    shot.start = start;
    shot.to = to;
    shot.target_id = order.target >= 0 ? world_.id_of(order.target) : std::string();
    shot.begun = tick_;
    shot.ticks = ticks;
    shot.order = std::move(order);
    shots_.push_back(std::move(shot));
    note(std::string("shoot in ") + std::to_string(ticks) + " ticks");
    return ticks;
}

void director::fly_shots() {
    // (Those that come to their end are done after all have moved, in the order fired.)
    std::vector<shot_flying> ended;
    for (auto& shot : shots_) {
        const int target = shot.target_id.empty() ? -1 : world_.slot_of(shot.target_id);
        if (target >= 0)
            shot.to = world_.at(target);
        const std::int64_t share = share_of_time(shot.begun, shot.ticks, tick_);
        const vec64 at = along({shot.start, shot.to}, false, share);
        std::optional<std::array<angle, 3>> turn;
        if (const auto way = facing_toward(at, shot.to))
            turn = std::array<angle, 3>{(*way)[0], (*way)[1], 0};
        world_.place(shot.slot, at, turn, tick_);
        if (tick_ >= shot.begun + shot.ticks)
            ended.push_back(shot);
    }
    std::erase_if(shots_, [this](const shot_flying& s) { return tick_ >= s.begun + s.ticks; });
    for (auto& shot : ended) {
        world_.remove(shot.slot);
        const int target = shot.target_id.empty() ? -1 : world_.slot_of(shot.target_id);
        switch (shot.order.end) {
        case shot_order::then::none:
            break;
        case shot_order::then::hit:
            if (target >= 0) {
                auto order = shot.order.hit;
                order.body = target;
                if (!order.offset && !order.from)
                    order.from = shot.start;
                hit(order);
            }
            break;
        case shot_order::then::blast: {
            auto order = shot.order.blast;
            order.body = target;
            order.at = shot.to;
            // (At a place with no radius given: as large as the shot.)
            if (target < 0 && !order.radius)
                order.radius = shot.order.model.radius;
            if (const auto made = blast(order); !made)
                note(std::string("the shot's blast: ") + made.error().message);
            break;
        }
        }
    }
}

void director::glow(int slot, int level) {
    if (world_.id_of(slot).empty())
        return;
    if (level <= 0)
        glows_.erase(slot);
    else
        glows_[slot] = {world_.id_of(slot), std::min(level, 100)};
}

int director::glow_of(int slot) const {
    const auto at = glows_.find(slot);
    return at != glows_.end() && at->second.first == world_.id_of(slot) ? at->second.second : 0;
}

const std::vector<supply::model_light>* director::lamps_of(int slot) const {
    if (setup_.looks.empty() || world_.id_of(slot).empty())
        return nullptr;
    return supply::look_of(setup_.looks, world_.model_of(slot));
}

const std::vector<supply::model_light>* director::system_lamps_of(int slot) const {
    if (setup_.looks.empty() || !system_ || !system_->lamps || !look_)
        return nullptr;
    for (const auto& item : look_->bodies.items)
        if (!item.model.empty() && world_.slot_of(item.id) == slot)
            return supply::look_of(setup_.looks, look_->bodies.set + ":" + item.model);
    return nullptr;
}

void director::light(int slot, const std::string& id, int level) {
    if (!world_.id_of(slot).empty())
        lamp_levels_[{slot, id}] = {world_.id_of(slot), std::clamp(level, 0, 100)};
}

int director::light_of(int slot, const std::string& id) const {
    const auto at = lamp_levels_.find({slot, id});
    return at != lamp_levels_.end() && at->second.first == world_.id_of(slot) ? at->second.second
                                                                              : 100;
}

core::result<std::shared_ptr<const supply::model_moves>> director::moves_of(int slot) const {
    const auto& model = world_.model_of(slot);
    const auto colon = model.find(':');
    if (!setup_.moves || colon == std::string::npos)
        return std::make_shared<const supply::model_moves>();
    return setup_.moves(std::string_view(model).substr(0, colon),
                        std::string_view(model).substr(colon + 1));
}

std::string not_of_model(const supply::model_moves& moves, const std::string& model,
                         const std::string& name, supply::moved_kind kind) {
    using supply::moved_kind;
    if (!moves.fault.empty())
        return core::tr("scene3d_director.model_cannot_move", {model, moves.fault});
    std::vector<std::string> has;
    const char *no_such = nullptr, *none_at_all = nullptr;
    switch (kind) {
    case moved_kind::clip:
        for (const auto& one : moves.clips)
            has.push_back(one.name);
        no_such = "scene3d_director.model_has_no_clip";
        none_at_all = "scene3d_director.model_has_no_clips";
        break;
    case moved_kind::part:
        has = moves.parts;
        no_such = "scene3d_director.model_has_no_part";
        none_at_all = "scene3d_director.model_has_no_parts";
        break;
    case moved_kind::shape:
        has = moves.shapes;
        no_such = "scene3d_director.model_has_no_shape";
        none_at_all = "scene3d_director.model_has_no_shapes";
        break;
    case moved_kind::expression:
        has = moves.expression_names();
        no_such = "scene3d_director.model_has_no_expression";
        none_at_all = "scene3d_director.model_has_no_expressions";
        break;
    }
    if (has.empty())
        return core::tr(none_at_all, {model, name});
    // (Where a file of shared clips was refused, the clip may be one of its.)
    std::string left_out;
    if (kind == moved_kind::clip)
        for (const auto& why : moves.left_out)
            left_out += " " + why;
    std::string known;
    for (const auto& one : has)
        known += (known.empty() ? "'" : ", '") + one + "'";
    return core::tr(no_such, {model, name, known}) +
           (left_out.empty() ? std::string() : "." + left_out);
}

core::result<void> director::animate(int slot, const clip_order& order) {
    clip_track t;
    t.begun = tick_;
    t.blend = order.blend;
    if (!order.clip.empty()) {
        const auto moves = moves_of(slot);
        if (!moves)
            return std::unexpected(moves.error());
        const auto* const clip = (*moves)->clip_of(order.clip);
        if (!clip)
            return core::fail(
                core::errc::not_found,
                not_of_model(**moves, world_.model_of(slot), order.clip, supply::moved_kind::clip));
        t.clip = order.clip;
        t.loop = order.loop, t.speed = order.speed;
        if (!clip->marks.empty())
            t.marks = {*moves, &clip->marks};
        t.length = clip->microseconds;
        t.from = order.start       ? std::min(*order.start * 1000000 / world_.ticks_per_second(),
                                              clip->microseconds)
                 : order.speed < 0 ? clip->microseconds
                                   : 0;
    }
    world_.animate(slot, std::move(t));
    return {};
}

core::result<void> director::hold(int slot, const hold_order& order) {
    const int by = world_.slot_of(order.by);
    if (by < 0 || by == slot)
        return core::fail(core::errc::not_found,
                          core::tr("scene3d_director.held_by_no_body", {order.by}));
    if (auto known = has_part(by, order.part); !known)
        return known;
    world_.follow(slot, by, {order.offset[0], order.offset[1], order.offset[2]}, tick_, order.part,
                  {angle_of_degrees(order.turn[0]), angle_of_degrees(order.turn[1]),
                   angle_of_degrees(order.turn[2])});
    return {};
}

core::result<void> director::has_part(int slot, const std::string& part) const {
    const auto moves = moves_of(slot);
    if (!moves)
        return std::unexpected(moves.error());
    if ((*moves)->has_part(part))
        return {};
    return core::fail(core::errc::not_found,
                      not_of_model(**moves, world_.model_of(slot), part, supply::moved_kind::part));
}

core::result<void> director::express(int slot, const std::string& expression, int level,
                                     std::int64_t ticks, ease how) {
    supply::face_expression look;
    if (!expression.empty()) {
        const auto moves = moves_of(slot);
        if (!moves)
            return std::unexpected(moves.error());
        auto found = (*moves)->expression(expression);
        if (!found)
            return core::fail(core::errc::not_found,
                              not_of_model(**moves, world_.model_of(slot), expression,
                                           supply::moved_kind::expression));
        look = std::move(*found);
    }
    world_.express(slot, look, level, ticks, how, tick_);
    return {};
}

core::result<void> director::shape(int slot, const std::string& shape, int level,
                                   std::int64_t ticks, ease how) {
    const auto moves = moves_of(slot);
    if (!moves)
        return std::unexpected(moves.error());
    if (!(*moves)->has_shape(shape))
        return core::fail(core::errc::not_found, not_of_model(**moves, world_.model_of(slot), shape,
                                                              supply::moved_kind::shape));
    world_.set_shape(slot, shape, level, ticks, how, tick_);
    return {};
}

const std::vector<supply::model_emitter>* director::emitters_of(int slot) const {
    if (setup_.emitters.empty() || world_.id_of(slot).empty())
        return nullptr;
    return supply::look_of(setup_.emitters, world_.model_of(slot));
}

void director::emit(int slot, const std::string& id, int level) {
    if (!world_.id_of(slot).empty())
        emitter_levels_[{slot, id}] = {world_.id_of(slot), std::clamp(level, 0, 100)};
}

int director::emitting(int slot, const supply::model_emitter& emitter) const {
    const auto at = emitter_levels_.find({slot, emitter.id});
    const int level = at != emitter_levels_.end() && at->second.first == world_.id_of(slot)
                          ? at->second.second
                      : emitter.from_damage ? 0
                                            : 100;
    return emitter.drive ? level * glow_of(slot) / 100 : level;
}

void director::burst(particle_burst order) {
    std::erase_if(bursts_, [this](const particle_burst& b) { return b.tick < tick_; });
    // (More at one tick than are ever drawn: the rest are let go.)
    if (bursts_.size() >= 64)
        return;
    order.tick = tick_;
    order.at = held_place(order.at);
    order.offset = held_place(order.offset);
    order.serial = order.body >= 0 ? world_.serial(order.body) : 0;
    bursts_.push_back(std::move(order));
}

template <typename F> void director::take_away(F&& gone) {
    std::erase_if(sayings_, [&](const saying& s) {
        if (!gone(s))
            return false;
        world_.hush(s.body, s.serial, tick_);
        return true;
    });
}

void director::drop_expired() {
    std::erase_if(overlays_, [this](const overlay& o) { return o.until >= 0 && o.until <= tick_; });
    take_away([this](const saying& s) { return s.until >= 0 && s.until <= tick_; });
}

core::result<int> director::add_overlay(overlay o) {
    drop_expired();
    if (overlays_.size() >= ceilings::overlays)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.scene_has_captions_pictures_rectangles",
                                   {std::to_string(ceilings::overlays)}));
    o.id = ++overlays_made_;
    overlays_.push_back(std::move(o));
    return overlays_.back().id;
}

void director::clear(int id) {
    if (id == 0)
        overlays_.clear();
    else
        std::erase_if(overlays_, [id](const overlay& o) { return o.id == id; });
}

std::vector<const overlay*> director::overlays(std::int64_t at) const {
    std::vector<const overlay*> out;
    for (const auto& o : overlays_)
        if (o.until < 0 || at < o.until)
            out.push_back(&o);
    std::ranges::stable_sort(out, {}, [](const overlay* o) { return o->layer; });
    return out;
}

void director::set_fade(fade f) {
    f.begun = tick_;
    fade_ = f;
}

core::result<int> director::start_sound(std::string cue, std::int64_t fade_in_ticks) {
    // (Only a sound that plays until it is stopped stays: one that ends by itself, and a name with
    // no sound, are not counted. Told from the game's data, not from what is heard.)
    const bool loops = !cue.empty() && setup_.cue_loops && setup_.cue_loops(cue);
    if (loops && playing_.size() >= ceilings::sounds)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_director.scene_has_sounds_loop_playing",
                                   {std::to_string(ceilings::sounds)}));
    const int handle = ++sounds_made_;
    if (loops)
        playing_.push_back(handle);
    if (!cue.empty())
        sound_orders_.push_back({sound_order::kind::start, handle, std::move(cue), fade_in_ticks});
    return handle;
}

void director::stop_sound(int handle, std::int64_t fade_ticks) {
    if (handle <= 0 || handle > sounds_made_)
        return;
    // (A sound that loops leaves the count; the screen stops whatever of it still sounds, and a
    // stop of one that has ended, or was stopped, does nothing.)
    if (const auto at = std::ranges::find(playing_, handle); at != playing_.end())
        playing_.erase(at);
    sound_orders_.push_back({sound_order::kind::stop, handle, {}, fade_ticks});
}

void director::music(std::string cue, std::int64_t fade_ticks) {
    sound_orders_.push_back({sound_order::kind::music, 0, std::move(cue), fade_ticks});
}

std::vector<sound_order> director::take_sounds() {
    return std::exchange(sound_orders_, {});
}

std::string director::font_problem(const ui::box_record& box) const {
    if (box.font.empty() || (setup_.has_font && setup_.has_font(box.font)))
        return {};
    return core::tr("scene3d_director.game_has_no_font_fonts", {box.font});
}

void director::say(saying words) {
    take_away([&](const saying& s) { return s.box == words.box; });
    words.serial = ++sayings_made_;
    words.begun = tick_;
    if (const auto moves = words.body >= 0 ? moves_of(words.body) : nullptr;
        moves && *moves && (*moves)->mouth.any()) {
        animation::spoken_line line;
        line.sounds = std::make_shared<const std::vector<animation::mouth_sound>>(
            animation::sounds_of(words.text));
        line.begun = tick_;
        if (words.letters_per_second > 0)
            line.a_second = words.letters_per_second;
        line.ticks_per_second = world_.ticks_per_second();
        world_.speak(words.body, {std::move(line), (*moves)->mouth, words.serial});
    }
    sayings_.push_back(std::move(words));
}

std::optional<std::int64_t> director::letters_shown(const saying& words, std::int64_t at) const {
    if (words.letters_per_second <= 0 || words.whole)
        return std::nullopt;
    const auto come = animation::letters_come(at - words.begun, words.letters_per_second,
                                              world_.ticks_per_second());
    return come < animation::letters_in(words.text) ? std::optional(come) : std::nullopt;
}

void director::unsay(std::string_view box) {
    take_away([&](const saying& s) { return s.box == box; });
}

std::vector<const saying*> director::sayings(std::int64_t at) const {
    std::vector<const saying*> out;
    for (const auto& s : sayings_)
        if (s.until < 0 || at < s.until)
            out.push_back(&s);
    return out;
}

void director::put_choice(choice_up choice, std::optional<saying> question) {
    choice.begun = tick_;
    choice.question = 0;
    choice.serial = ++choices_made_;
    if (choice.name.empty())
        choice.name = std::to_string(choice.serial);
    if (question) {
        say(std::move(*question));
        choice.question = sayings_.back().serial;
    }
    choice_ = std::move(choice);
    wait_ = {wait::kind::choice, 0, -1};
    resumed_ = {};
}

void director::answer(int number) {
    if (!choice_)
        return;
    // (Its question goes with it, unless other words have been said in its place.)
    take_away(
        [&](const saying& s) { return choice_->question != 0 && s.serial == choice_->question; });
    answers_.push_back({choice_->name, number});
    note("answered " + choice_->name + ": " + std::to_string(number));
    choice_.reset();
    wait_ = {};
    resumed_ = {resumed_with::kind::number, number};
}

void director::wait_key(std::int64_t until, std::string box) {
    wait_ = {wait::kind::key, until, -1};
    key_box_ = std::move(box);
    resumed_ = {};
}

void director::press_key() {
    if (wait_.what != wait::kind::key)
        return;
    bool typing = false;
    for (auto& words : sayings_)
        if (letters_shown(words, tick_)) {
            words.whole = typing = true;
            world_.hush(words.body, words.serial, tick_);
        }
    if (typing) {
        note("all the words");
        return;
    }
    if (!key_box_.empty())
        unsay(std::exchange(key_box_, {}));
    note("key");
    wait_ = {};
    resumed_ = {resumed_with::kind::flag, 1};
}

void director::time_out() {
    if (wait_.what == wait::kind::key && wait_.until >= 0 && tick_ >= wait_.until) {
        if (!key_box_.empty())
            unsay(std::exchange(key_box_, {}));
        note("no key");
        wait_ = {};
        resumed_ = {resumed_with::kind::flag, 0};
    } else if (wait_.what == wait::kind::choice && choice_ && choice_->timeout > 0 &&
               tick_ >= choice_->begun + choice_->timeout) {
        answer(choice_->fallback);
    }
}

resumed_with director::take_resumed() {
    time_out();
    if (wait_.what == wait::kind::mark) {
        const auto* const mark = awaited_mark();
        return {resumed_with::kind::text, 0, mark ? mark->mark : std::string()};
    }
    return std::exchange(resumed_, {});
}

void director::wait_ticks(std::int64_t ticks) {
    wait_ = {wait::kind::ticks, tick_ + std::max<std::int64_t>(1, ticks), -1};
}

void director::wait_body(int slot) {
    wait_ = {wait::kind::body, 0, slot};
}

void director::wait_clip(int slot) {
    wait_ = {wait::kind::clip, 0, slot};
}

void director::wait_mark(int slot, std::string mark) {
    wait_ = {wait::kind::mark, 0, slot, std::move(mark)};
}

const mark_reached* director::awaited_mark() const {
    for (const auto& one : reached_)
        if (one.slot == wait_.body && (wait_.part.empty() || wait_.part == one.mark))
            return &one;
    return nullptr;
}

void director::reach_marks() {
    reached_.clear();
    for (int slot = 0; slot < world_.slots(); ++slot)
        for (const auto* const mark : world_.reach_marks(slot, tick_)) {
            const auto& clip = world_.clip_of(slot).clip;
            note("mark " + world_.id_of(slot) + " " + clip + " " + mark->name);
            if (world_.shown(slot))
                effect_sound(mark->sound, "mark");
            reached_.push_back({slot, world_.id_of(slot), clip, mark->name});
        }
}

void director::wait_part(int slot, std::string part) {
    wait_ = {wait::kind::part, 0, slot, std::move(part)};
}

bool director::due() const {
    switch (wait_.what) {
    case wait::kind::none:
        return true;
    case wait::kind::ticks:
        return tick_ >= wait_.until;
    case wait::kind::body:
        return world_.still(wait_.body, tick_);
    case wait::kind::clip:
        return world_.clip_done(wait_.body, tick_);
    case wait::kind::part:
        return world_.part_done(wait_.body, wait_.part, tick_);
    case wait::kind::mark:
        return awaited_mark() || world_.clip_done(wait_.body, tick_);
    case wait::kind::key:
        return wait_.until >= 0 && tick_ >= wait_.until;
    case wait::kind::choice:
        return choice_ && choice_->timeout > 0 && tick_ >= choice_->begun + choice_->timeout;
    }
    return true;
}

int director::random(int below) {
    return rng_.below(static_cast<std::int16_t>(std::clamp(below, 1, 32767)));
}

void director::settle() {
    world_.step(tick_);
    fly_shots();
    // The beams up at this tick, between bodies still there.
    std::erase_if(beams_, [this](const beam_up& b) { return b.until <= tick_; });
    auto& beams = world_.fight().world_ref().beams;
    beams.clear();
    for (const auto& b : beams_)
        if (world_.id_of(b.from) == b.from_id && world_.id_of(b.to) == b.to_id &&
            world_.shown(b.from) && world_.shown(b.to))
            beams.emplace_back(b.from, b.to);
    drop_expired();
    come_ = -1;
    if (cockpit_viewing_ >= 0) {
        settle_cockpit();
        return;
    }
    cockpit_body_ = -1;
    world_.fight().clear_view_window();
    // (The scene's first camera that is there, until one is cut to.)
    if (viewing_ < 0)
        for (std::size_t i = 0; i < cameras_.size(); ++i)
            if (!camera_absent(static_cast<int>(i))) {
                view(static_cast<int>(i));
                break;
            }
    const auto* shown = camera(viewing_);
    if (!shown) {
        eye_ = {};
        fov_ = 60;
        shown_ = -1;
        blend_.ticks = 0;
        return;
    }
    const int rate = world_.ticks_per_second();
    const int blow_now = blow(tick_);
    const bool cut = cut_;
    if (cut_) {
        camera_.reset(shown->view, static_cast<int>(tick_), rate);
        cut_ = false;
    }
    camera_.step(camera_snapshot_of(*shown, world_, tick_, blow_now, hulls_));
    shown_ = viewing_;
    eye_ = camera_.eye();
    eye_.viewer = 0;
    fov_ = shown->view.fov;
    if (blend_.ticks <= 0) {
        if (cut)
            come_ = viewing_;
        return;
    }
    if (tick_ >= blend_.begun + blend_.ticks) {
        blend_.ticks = 0;
        come_ = viewing_;
        return;
    }
    // Between the two: the camera blended from goes on moving as it did (where it is still one of
    // the scene's), or the eye a blend was begun from stands.
    combat::wide::free_eye from = blend_.still;
    int from_fov = blend_.still_fov;
    if (const auto* before = camera(blend_.from)) {
        blend_.camera.step(camera_snapshot_of(*before, world_, tick_, blow_now, hulls_));
        from = blend_.camera.eye();
        from_fov = before->view.fov;
    }
    from.viewer = 0;
    const std::int64_t share = eased(blend_.how, share_of_time(blend_.begun, blend_.ticks, tick_));
    eye_ = blended_eye(from, eye_, share);
    fov_ = static_cast<int>(from_fov + (fov_ - from_fov) * share / whole_share);
}

std::string director::hull_holding_eye() const {
    if (cockpit_viewing_ >= 0)
        return {};
    std::vector<screens::camera_hull> hulls;
    std::vector<int> slots;
    for (int i = 0; i < world_.slots(); ++i) {
        if (!world_.solid(i) || !world_.shown(i))
            continue;
        const auto at = world_.at(i);
        hulls.push_back({{static_cast<std::int32_t>(at.x), static_cast<std::int32_t>(at.y),
                          static_cast<std::int32_t>(at.z)},
                         world_.facing(i),
                         world_.hull(i),
                         world_.radius(i),
                         false});
        slots.push_back(i);
    }
    const int in = screens::hull_holding(eye_.at, hulls);
    return in < 0 ? std::string() : world_.id_of(slots[static_cast<std::size_t>(in)]);
}

void director::note(std::string line) {
    if (log_)
        log_lines_.push_back("tick " + std::to_string(tick_) + ": " + std::move(line));
}

} // namespace starspeed::games::scene3d
