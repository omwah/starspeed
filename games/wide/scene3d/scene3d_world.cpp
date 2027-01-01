// The world of a 3D scene (see the header): bodies put by hand, moved by their motions, never
// stepped as a fight.
#include "games/wide/scene3d/scene3d_world.h"

#include "core/words.h"
#include "games/wide/screens/system_look.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace starspeed::games::scene3d {

namespace {

/// A fight's category of each kind of body.
std::uint8_t category_of(body_kind kind) {
    switch (kind) {
    case body_kind::ship:
        return 5;
    case body_kind::craft:
        return 3;
    case body_kind::missile:
        return 2;
    case body_kind::shot:
        return 1;
    }
    return 5;
}

/// The farthest a body goes each way (fine units): the world's range, a technical ceiling.
constexpr std::int64_t edge = ceilings::place * 256;

std::int32_t held(std::int64_t v) {
    return static_cast<std::int32_t>(std::clamp(v, -edge, edge));
}

const std::string no_id;

} // namespace

vec64 held_place(const vec64& v) {
    return {std::clamp(v.x, -edge, edge), std::clamp(v.y, -edge, edge),
            std::clamp(v.z, -edge, edge)};
}

vec64 fine_place(const std::array<std::int64_t, 3>& whole) {
    return {whole[0] * 256, whole[1] * 256, whole[2] * 256};
}

world::world(combat::environment env, int ticks_per_second, int scenery_bodies, int sky_bodies)
    : rate_(std::max(1, ticks_per_second)) {
    // (Its table is the technical ceiling's, the slots 0 and 1 a fight keeps, room for the blasts
    // and the shots, and for the bodies of a star system's scenery, which the ceiling does not
    // count.)
    const int room =
        ceilings::bodies + 2 + ceilings::blasts + ceilings::shots + std::max(0, scenery_bodies);
    env.shape.objects = room;
    combat::fight_world numbers;
    numbers.scenery_bodies = std::max(0, scenery_bodies);
    numbers.sky_bodies = std::max(0, sky_bodies);
    fight_.of = std::make_unique<combat::wide_fight>(env, numbers);
    slots_.resize(static_cast<std::size_t>(room));
}

world::entry* world::at_slot(int slot) {
    if (slot < 0 || static_cast<std::size_t>(slot) >= slots_.size() ||
        !slots_[static_cast<std::size_t>(slot)])
        return nullptr;
    return &*slots_[static_cast<std::size_t>(slot)];
}

const world::entry* world::at_slot(int slot) const {
    return const_cast<world*>(this)->at_slot(slot);
}

const std::string& world::model_of(int slot) const {
    static const std::string none;
    const auto* const e = at_slot(slot);
    return e ? e->model : none;
}

core::result<int> world::add(const body_record& b, const model_finder& find, std::int64_t now) {
    if (ids_.contains(b.id))
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_world.there_body_already", {b.id}));
    const auto model =
        find ? find(b.set, b.entry)
             : core::result<found_model>(
                   core::fail(core::errc::not_found, core::tr("scene3d_world.game_has_no_models")));
    if (!model)
        return std::unexpected(model.error());
    const bool player_ship = b.owner == "player" && b.kind == body_kind::ship;
    int slot = -1;
    if (own_ >= ceilings::bodies)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_world.scene_has_bodies_own_already",
                                   {std::to_string(ceilings::bodies)}));
    slot = player_ship && !slots_[0] ? 0 : free_slot();
    if (slot < 0)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_world.scene_has_bodies_already_technical",
                                   {std::to_string(ceilings::bodies)}));
    entry e;
    e.id = b.id;
    e.model = b.set + ":" + b.entry;
    e.kind = b.kind;
    const std::int32_t radius = static_cast<std::int32_t>(b.radius ? *b.radius : model->radius);
    if (hulls_)
        if (auto boxes = hulls_(b, *model); !boxes.empty()) {
            e.hull = std::make_shared<const combat::wide::shape>(
                combat::wide::shape_of(boxes, std::max(radius, 1)));
            e.boxes = std::move(boxes);
        }
    e.state = static_cast<std::uint16_t>(category_of(b.kind) | (b.owner == "player" ? 1 : 2) << 8);
    e.shown = b.shown;
    if (b.eye)
        e.eye = std::array<std::int32_t, 3>{static_cast<std::int32_t>((*b.eye)[0]),
                                            static_cast<std::int32_t>((*b.eye)[1]),
                                            static_cast<std::int32_t>((*b.eye)[2])};
    e.at = e.before = fine_place(b.at);
    e.angles = {angle_of_degrees(b.turn[0]), angle_of_degrees(b.turn[1]),
                angle_of_degrees(b.turn[2])};
    e.serial = ++serials_;
    slots_[static_cast<std::size_t>(slot)] = std::move(e);
    ids_.emplace(b.id, slot);
    ++own_;
    auto& w = fight_->world_ref();
    auto& body = w.bodies[static_cast<std::size_t>(slot)];
    body = combat::wide::body{};
    body.model = model->model;
    body.radius = radius;
    body.light = static_cast<std::uint8_t>(b.lights);
    body.hull = 100;
    w.count = std::max(w.count, slot + 1);
    put(slot);
    (void)now;
    return slot;
}

bool world::solid(int slot) const {
    const auto* e = at_slot(slot);
    return e && !e->blast &&
           (e->system ? e->solid : e->kind == body_kind::ship || e->kind == body_kind::craft);
}

const combat::wide::shape* world::hull(int slot) const {
    const auto* e = at_slot(slot);
    return e ? e->hull.get() : nullptr;
}

std::int32_t world::radius(int slot) const {
    return at_slot(slot) ? fight_->world_ref().bodies[static_cast<std::size_t>(slot)].radius : 0;
}

int world::slot_of(std::string_view id) const {
    const auto at = ids_.find(id);
    return at == ids_.end() ? -1 : at->second;
}

std::optional<std::array<std::int32_t, 3>> world::eye(int slot) const {
    const auto* e = at_slot(slot);
    return e ? e->eye : std::nullopt;
}

const std::string& world::id_of(int slot) const {
    const auto* e = at_slot(slot);
    return e ? e->id : no_id;
}

void world::show(int slot, bool shown) {
    if (auto* e = at_slot(slot)) {
        e->shown = shown;
        put(slot);
        if (e->system)
            count_shown();
    }
}

bool world::shown(int slot) const {
    const auto* e = at_slot(slot);
    return e && e->shown;
}

void world::remove(int slot) {
    auto* e = at_slot(slot);
    if (!e || e->system)
        return;
    if (e->blast)
        --blasts_;
    else if (e->shot)
        --shots_;
    else {
        ids_.erase(e->id);
        --own_;
    }
    slots_[static_cast<std::size_t>(slot)].reset();
    auto& w = fight_->world_ref();
    w.bodies[static_cast<std::size_t>(slot)] = combat::wide::body{};
    // (A body that followed it stays where it is.)
    for (auto& other : slots_)
        if (other && other->place.what == place_track::kind::follow && other->place.leader == slot)
            other->place = {};
    for (auto& other : slots_)
        if (other && other->turn.what == turn_track::kind::face && other->turn.target == slot)
            other->turn.target = -1;
    while (w.count > 0 && !slots_[static_cast<std::size_t>(w.count - 1)])
        --w.count;
}

vec64 world::at(int slot) const {
    const auto* e = at_slot(slot);
    return e ? e->at : vec64{};
}

const mat& world::facing(int slot) const {
    static const mat none = combat::wide::identity();
    return at_slot(slot) ? fight_->world_ref().bodies[static_cast<std::size_t>(slot)].facing : none;
}

std::array<angle, 3> world::angles_now(int slot) const {
    const auto* e = at_slot(slot);
    return e ? e->angles : std::array<angle, 3>{};
}

void world::put(int slot) {
    auto* e = at_slot(slot);
    if (!e)
        return;
    auto& body = fight_->world_ref().bodies[static_cast<std::size_t>(slot)];
    // (A body of the star system stays where its system put it, and turns as the world turns it,
    // hidden or not, so that it is where a flight has it as it is shown again: it is hidden from
    // the painter, which is not given it, and from the cameras, which ask `shown`.)
    if (e->system) {
        body.set_state(e->state);
        return;
    }
    body.set_state(e->shown ? e->state : 0);
    body.at = {held(e->at.x), held(e->at.y), held(e->at.z)};
    body.previous = body.at;
    body.set_angles(e->angles[0], e->angles[1], e->angles[2]);
}

void world::place(int slot, const vec64& to, const std::optional<std::array<angle, 3>>& turn,
                  std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e || e->system)
        return;
    e->place = {};
    e->at = e->before = held_place(to);
    if (turn) {
        e->turn = {};
        e->angles = *turn;
    }
    (void)now;
    put(slot);
}

void world::move(int slot, std::vector<vec64> points, bool smooth, std::int64_t ticks, ease how,
                 bool nose, std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e || e->system)
        return;
    place_track t;
    t.what = place_track::kind::path;
    points.insert(points.begin(), e->at);
    t.points = std::move(points);
    t.smooth = smooth;
    t.ticks = ticks;
    t.how = how;
    t.nose = nose;
    t.begun = now;
    e->place = std::move(t);
}

void world::curve(int slot, const vec64& to, const std::optional<vec64>& leaving,
                  const vec64& arriving, std::int64_t ticks, bool nose, std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e || e->system)
        return;
    place_track t;
    t.what = place_track::kind::curve;
    t.from = e->at;
    t.points = {held_place(to)};
    // Where the body is was found at the tick last stepped to, which is the one before `now` for
    // a script's call: the curve begins then, and still ends `ticks` after `now`, so that a body
    // that is moving does not stand still for a tick at the join.
    t.begun = std::min(stepped_, now);
    t.leaving = leaving ? *leaving : going(slot, t.begun);
    t.arriving = arriving;
    t.ticks = std::max<std::int64_t>(ticks, 1) + (now - t.begun);
    t.nose = nose;
    e->place = std::move(t);
}

vec64 world::going(int slot, std::int64_t now) const {
    const auto* e = at_slot(slot);
    if (!e)
        return {};
    if (e->place.what == place_track::kind::curve)
        return curve_going(e->place, now, rate_);
    if (e->place.what == place_track::kind::velocity)
        return e->place.per_second;
    const vec64 step = went(slot);
    return {step.x * rate_, step.y * rate_, step.z * rate_};
}

void world::velocity(int slot, const vec64& per_second, std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e || e->system)
        return;
    place_track t;
    t.what = place_track::kind::velocity;
    t.from = e->at;
    t.per_second = per_second;
    t.begun = now;
    e->place = std::move(t);
}

void world::follow(int slot, int leader, const vec64& offset, std::int64_t now, std::string part,
                   const std::array<angle, 3>& held) {
    auto* e = at_slot(slot);
    if (!e || e->system || leader == slot)
        return;
    place_track t;
    t.what = place_track::kind::follow;
    t.leader = leader;
    t.offset = offset;
    t.part = std::move(part);
    t.held = held;
    t.begun = now;
    e->place = std::move(t);
    e->jumped = true;
}

const place_track* world::following(int slot) const {
    const auto* const e = at_slot(slot);
    return e && e->place.what == place_track::kind::follow ? &e->place : nullptr;
}

bool world::turning(int slot) const {
    const auto* const e = at_slot(slot);
    return e && e->turn.what != turn_track::kind::none;
}

bool world::any_held() const {
    return std::ranges::any_of(slots_, [](const std::optional<entry>& e) {
        return e && e->place.what == place_track::kind::follow && !e->place.part.empty();
    });
}

void world::turn(int slot, const std::array<angle, 3>& to, std::int64_t ticks, ease how,
                 std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e || e->system)
        return;
    turn_track t;
    t.what = turn_track::kind::turn;
    t.from = e->angles;
    t.to = to;
    t.ticks = ticks;
    t.how = how;
    t.begun = now;
    e->turn = t;
}

void world::spin(int slot, const std::array<std::int64_t, 3>& degrees_a_second, std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e || e->system)
        return;
    turn_track t;
    t.what = turn_track::kind::spin;
    t.from = e->angles;
    t.per_second = degrees_a_second;
    t.begun = now;
    e->turn = t;
}

void world::face(int slot, int target, const vec64& toward, std::int64_t ticks, std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e || e->system)
        return;
    turn_track t;
    t.what = turn_track::kind::face;
    t.from = e->angles;
    t.target = target;
    t.toward = toward;
    t.ticks = ticks;
    t.begun = now;
    e->turn = t;
}

bool world::still(int slot, std::int64_t now) const {
    const auto* e = at_slot(slot);
    return !e || e->system || (e->place.done(now) && e->turn.done(now));
}

void world::animate(int slot, clip_track clip) {
    auto* const e = at_slot(slot);
    if (!e)
        return;
    if (clip.blend > 0)
        e->fading.push_back(std::move(e->clip));
    else
        e->fading.clear();
    e->clip = std::move(clip);
}

const std::vector<clip_track>& world::fading(int slot) const {
    static const std::vector<clip_track> none;
    const auto* const e = at_slot(slot);
    return e ? e->fading : none;
}

std::vector<const supply::clip_mark*> world::reach_marks(int slot, std::int64_t now) {
    auto* const e = at_slot(slot);
    if (!e || !e->clip.marks || now <= e->clip.begun || now <= e->clip.marked)
        return {};
    return marks_reached(e->clip, std::exchange(e->clip.marked, now), now, rate_);
}

part_track* world::part_at(int slot, const std::string& part, std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e)
        return nullptr;
    for (auto& t : e->parts)
        if (t.part == part)
            return &t;
    part_track made;
    made.part = part;
    made.begun = made.turn.begun = now;
    return &e->parts.emplace_back(std::move(made));
}

void world::turn_part(int slot, const std::string& part, const std::array<angle, 3>& to,
                      std::int64_t ticks, ease how, std::int64_t now) {
    auto* const t = part_at(slot, part, now);
    if (!t)
        return;
    t->turn.from = turned_by(t->turn, now, rate_);
    t->turn.what = turn_track::kind::turn;
    t->turn.to = to;
    t->turn.begun = now, t->turn.ticks = ticks;
    t->turn.how = how;
}

void world::spin_part(int slot, const std::string& part,
                      const std::array<std::int64_t, 3>& degrees_a_second, std::int64_t now) {
    auto* const t = part_at(slot, part, now);
    if (!t)
        return;
    t->turn.from = turned_by(t->turn, now, rate_);
    t->turn.what = turn_track::kind::spin;
    t->turn.per_second = degrees_a_second;
    t->turn.begun = now;
}

void world::slide_part(int slot, const std::string& part, const vec64& to, std::int64_t ticks,
                       ease how, std::int64_t now) {
    auto* const t = part_at(slot, part, now);
    if (!t)
        return;
    t->from = slid_by(*t, now);
    t->to = to;
    t->begun = now, t->ticks = ticks;
    t->how = how;
}

void world::set_shape(int slot, const std::string& shape, int level, std::int64_t ticks, ease how,
                      std::int64_t now) {
    auto* const e = at_slot(slot);
    if (!e)
        return;
    auto at = std::ranges::find(e->shapes, shape, &shape_track::shape);
    if (at == e->shapes.end())
        at = e->shapes.insert(at, {shape, 0, 0, now, 0, how});
    *at = {shape, shaped_by(*at, now), std::int64_t{256} * level, now, ticks, how};
}

void world::express(int slot, const supply::face_expression& look, int level, std::int64_t ticks,
                    ease how, std::int64_t now) {
    const auto* const e = at_slot(slot);
    if (!e)
        return;
    std::vector<std::string> gone;
    for (const auto& t : e->shapes)
        if (!std::ranges::contains(look.shapes, t.shape, &std::pair<std::string, int>::first))
            gone.push_back(t.shape);
    for (const auto& shape : gone)
        set_shape(slot, shape, 0, ticks, how, now);
    for (const auto& [shape, whole] : look.shapes)
        set_shape(slot, shape, static_cast<int>(std::int64_t{whole} * level / 100), ticks, how,
                  now);
}

const std::vector<shape_track>& world::shapes_of(int slot) const {
    static const std::vector<shape_track> none;
    const auto* const e = at_slot(slot);
    return e ? e->shapes : none;
}

void world::speak(int slot, speech line) {
    if (auto* const e = at_slot(slot))
        e->says = std::move(line);
}

void world::hush(int slot, int saying, std::int64_t now) {
    auto* const e = at_slot(slot);
    if (e && e->says && e->says->saying == saying && e->says->line.ended < 0)
        e->says->line.ended = now;
}

const world::speech* world::speech_of(int slot) const {
    const auto* const e = at_slot(slot);
    return e && e->says ? &*e->says : nullptr;
}

const clip_track& world::clip_of(int slot) const {
    static const clip_track none;
    const auto* const e = at_slot(slot);
    return e ? e->clip : none;
}

const std::vector<part_track>& world::parts_of(int slot) const {
    static const std::vector<part_track> none;
    const auto* const e = at_slot(slot);
    return e ? e->parts : none;
}

bool world::clip_done(int slot, std::int64_t now) const {
    return clip_of(slot).done(now, rate_);
}

bool world::part_done(int slot, std::string_view part, std::int64_t now) const {
    for (const auto& t : parts_of(slot))
        if (t.part == part)
            return t.done(now);
    return true;
}

void world::place_follower(int slot, std::int64_t now, int depth) {
    auto* e = at_slot(slot);
    if (!e || e->place.what != place_track::kind::follow)
        return;
    const int leader = e->place.leader;
    // (A leader that follows another is placed first; a ring of followers keeps the places of
    // the tick before where it closes.)
    if (depth < 64)
        place_follower(leader, now, depth + 1);
    const auto* l = at_slot(leader);
    if (!l)
        return;
    const auto& leader_facing = fight_->world_ref().bodies[static_cast<std::size_t>(leader)].facing;
    e->at = e->place.part.empty() ? held_place(in_axes_of(l->at, leader_facing, e->place.offset))
                                  : l->at;
    if (e->turn.what == turn_track::kind::none) {
        e->angles = l->angles;
        // (A body of the star system has no angles of its own: its attitude's, as it turns.)
        if (l->system)
            combat::wide::angles_of(leader_facing, e->angles[0], e->angles[1], e->angles[2]);
    }
    put(slot);
}

int world::free_slot() const {
    for (std::size_t i = 2; i < slots_.size(); ++i)
        if (!slots_[i])
            return static_cast<int>(i);
    return -1;
}

core::result<int> world::add_blast(const vec64& at, std::int32_t radius, const vec64& per_tick,
                                   const std::array<angle, 3>& turn, std::uint16_t set_place,
                                   int life, std::int64_t now) {
    if (blasts_ >= ceilings::blasts)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_world.scene_shows_blasts_already_technical",
                                   {std::to_string(ceilings::blasts)}));
    const int slot = free_slot();
    if (slot < 0)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_world.scenes_world_full_technical_ceiling"));
    entry e;
    e.blast = true;
    e.made = now;
    e.life = std::max(1, life);
    e.state = 0x8000;
    e.at = e.before = held_place(at);
    e.angles = turn;
    // (It goes on as a velocity from where it began: exact at every tick.)
    if (per_tick != vec64{}) {
        e.place.what = place_track::kind::velocity;
        e.place.from = e.at;
        e.place.per_second = {per_tick.x * rate_, per_tick.y * rate_, per_tick.z * rate_};
        e.place.begun = now;
    }
    e.serial = ++serials_;
    slots_[static_cast<std::size_t>(slot)] = std::move(e);
    ++blasts_;
    auto& w = fight_->world_ref();
    auto& body = w.bodies[static_cast<std::size_t>(slot)];
    body = combat::wide::body{};
    body.model = static_cast<std::uint16_t>(set_place << 8 | 6);
    body.radius = radius;
    body.timer = e.life;
    w.count = std::max(w.count, slot + 1);
    put(slot);
    return slot;
}

core::result<int> world::add_shot(const found_model& model, bool ours, const vec64& at,
                                  std::int64_t now) {
    if (shots_ >= ceilings::shots)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_world.scene_has_shots_flight_already",
                                   {std::to_string(ceilings::shots)}));
    const int slot = free_slot();
    if (slot < 0)
        return core::fail(core::errc::invalid,
                          core::tr("scene3d_world.scenes_world_full_technical_ceiling"));
    entry e;
    e.shot = true;
    e.kind = body_kind::shot;
    e.made = now;
    e.state = static_cast<std::uint16_t>(category_of(body_kind::shot) | (ours ? 1 : 2) << 8);
    e.at = e.before = held_place(at);
    e.serial = ++serials_;
    slots_[static_cast<std::size_t>(slot)] = std::move(e);
    ++shots_;
    auto& w = fight_->world_ref();
    auto& body = w.bodies[static_cast<std::size_t>(slot)];
    body = combat::wide::body{};
    body.model = model.model;
    body.radius = model.radius;
    body.hull = 100;
    w.count = std::max(w.count, slot + 1);
    put(slot);
    return slot;
}

bool world::shot(int slot) const {
    const auto* e = at_slot(slot);
    return e && e->shot;
}

bool world::blast(int slot) const {
    const auto* e = at_slot(slot);
    return e && e->blast;
}

void world::set_lights(int slot, int bits) {
    if (at_slot(slot))
        fight_->world_ref().bodies[static_cast<std::size_t>(slot)].light =
            static_cast<std::uint8_t>(bits & 0xFF);
}

void world::flash(int slot, std::int64_t until, bool shield, std::int64_t now) {
    auto* e = at_slot(slot);
    if (!e || e->blast)
        return;
    e->lit_until = until;
    e->shield = shield;
    e->lit_now = now < until;
    fight_->world_ref().bodies[static_cast<std::size_t>(slot)].flash =
        static_cast<std::uint8_t>(!e->lit_now ? 0
                                  : shield    ? 0xFF
                                              : 1);
}

bool world::lit(int slot) const {
    const auto* e = at_slot(slot);
    return e && e->lit_now;
}

const std::vector<combat::hit_box>& world::boxes(int slot) const {
    static const std::vector<combat::hit_box> none;
    const auto* e = at_slot(slot);
    return e ? e->boxes : none;
}

std::uint64_t world::serial(int slot) const {
    const auto* e = at_slot(slot);
    return e ? e->serial : 0;
}

vec64 world::went(int slot) const {
    const auto* e = at_slot(slot);
    if (!e)
        return {};
    return {e->at.x - e->before.x, e->at.y - e->before.y, e->at.z - e->before.z};
}

void world::step(std::int64_t now) {
    // The star system's bodies that turn, a turn for each tick gone (none before the first).
    if (system_)
        for (; turned_to_ < now; ++turned_to_)
            fight_->world_ref().turn_scenery();
    stepped_ = now;
    auto& bodies = fight_->world_ref().bodies;
    for (std::size_t i = 0; i < slots_.size(); ++i) {
        auto& slot = slots_[i];
        if (!slot)
            continue;
        auto& e = *slot;
        e.before = e.at;
        // A blast goes on to its next frame each four ticks (as a fight's frames go: one at
        // each tick the four divide), and goes at the end of its life.
        if (e.blast) {
            const auto frames = static_cast<int>(
                std::clamp<std::int64_t>(now / 4 - e.made / 4, 0, std::int64_t{1} << 30));
            if (frames >= e.life) {
                remove(static_cast<int>(i));
                continue;
            }
            auto& body = bodies[i];
            body.cooldown = frames;
            body.timer = e.life - frames;
        }
        // What is lit up, and how.
        const bool lit = now < e.lit_until;
        e.lit_now = lit;
        if (!e.blast)
            bodies[i].flash = static_cast<std::uint8_t>(!lit ? 0 : e.shield ? 0xFF : 1);
    }
    // The places that are no one's to follow, and the noses of the paths.
    for (std::size_t i = 0; i < slots_.size(); ++i) {
        auto& slot = slots_[i];
        if (!slot)
            continue;
        auto& e = *slot;
        const auto& t = e.place;
        if (t.what == place_track::kind::path) {
            const std::int64_t share = eased(t.how, share_of_time(t.begun, t.ticks, now));
            e.at = held_place(along(t.points, t.smooth, share));
            if (t.nose && now < t.begun + t.ticks) {
                const std::int64_t next = eased(t.how, share_of_time(t.begun, t.ticks, now + 1));
                if (const auto way = facing_toward(e.at, along(t.points, t.smooth, next)))
                    e.angles = {(*way)[0], (*way)[1], 0};
            }
        } else if (t.what == place_track::kind::curve) {
            e.at = held_place(curve_at(t, now, rate_));
            // (The nose along the way it goes; where it comes to rest, as it last was.)
            if (t.nose)
                if (const auto way = facing_toward({}, curve_going(t, now, rate_)))
                    e.angles = {(*way)[0], (*way)[1], 0};
        } else if (t.what == place_track::kind::velocity) {
            const std::int64_t gone = std::max<std::int64_t>(0, now - t.begun);
            // (Each axis from where it began, by the ticks gone: no sum of steps to wander.)
            const auto went = [&](std::int64_t from, std::int64_t speed) {
                return std::clamp(from + speed * gone / rate_, -edge, edge);
            };
            e.at = {went(t.from.x, t.per_second.x), went(t.from.y, t.per_second.y),
                    went(t.from.z, t.per_second.z)};
        }
        put(static_cast<int>(i));
        // (What a clip came from is let go of when it has come. Not at its very tick: a video's
        // picture may yet be made of the moments before it.)
        if (!e.fading.empty()) {
            if (e.clip.come(now - 1))
                e.fading.clear();
            else
                while (e.fading.size() > 1 && e.fading[1].come(now - 1))
                    e.fading.erase(e.fading.begin());
        }
    }
    // The turns.
    for (std::size_t i = 0; i < slots_.size(); ++i) {
        auto& slot = slots_[i];
        if (!slot)
            continue;
        auto& e = *slot;
        const auto& t = e.turn;
        if (t.what == turn_track::kind::turn) {
            const std::int64_t share = eased(t.how, share_of_time(t.begun, t.ticks, now));
            for (std::size_t k = 0; k < 3; ++k)
                e.angles[k] = angle_between(t.from[k], t.to[k], share);
        } else if (t.what == turn_track::kind::spin) {
            e.angles = spun(t, now, rate_);
        } else if (t.what == turn_track::kind::face) {
            const auto* target = at_slot(t.target);
            const vec64 to = target ? target->at : t.toward;
            if (const auto way = facing_toward(e.at, to)) {
                const std::int64_t share = share_of_time(t.begun, t.ticks, now);
                e.angles = {angle_between(t.from[0], (*way)[0], share),
                            angle_between(t.from[1], (*way)[1], share),
                            angle_between(t.from[2], 0, share)};
            }
        } else {
            continue;
        }
        put(static_cast<int>(i));
    }
    // The followers, each after its leader; one that has just begun to follow was put there.
    for (std::size_t i = 0; i < slots_.size(); ++i) {
        place_follower(static_cast<int>(i), now, 0);
        if (auto& slot = slots_[i]; slot && std::exchange(slot->jumped, false))
            slot->before = slot->at;
    }
}

bool world::place_system(const screens::system_look& look, std::int64_t now) {
    if (system_)
        return false;
    auto& w = fight_->world_ref();
    // (The fight's table hands out the places of the bodies of scenery itself: the two a fight
    // keeps, and those of the scene's bodies, hidden ones too, are held for the while.)
    std::vector<std::size_t> held_slots;
    for (std::size_t i = 0; i < slots_.size(); ++i)
        if ((i < 2 || slots_[i]) && w.bodies[i].state() == 0) {
            w.bodies[i].set_state(0x7F);
            held_slots.push_back(i);
        }
    auto placed = screens::place_system(w, look.bodies, look.sky, rate_);
    for (const auto i : held_slots)
        w.bodies[i].set_state(0);
    const bool whole = !(placed.scenery.empty() && placed.sky.empty()) ||
                       (look.bodies.items.empty() && look.sky.items.empty());
    if (!whole)
        return false;
    system_ = true;
    turned_to_ = now;
    for (std::size_t k = 0; k < placed.scenery.size() && k < look.bodies.items.size(); ++k) {
        const int index = placed.scenery[k];
        const auto& item = look.bodies.items[k];
        const auto& body = w.bodies[static_cast<std::size_t>(index)];
        entry e;
        e.id = item.id;
        e.system = true;
        e.serial = ++serials_;
        e.solid = item.solid;
        e.state = body.state();
        e.at = {body.at.x, body.at.y, body.at.z};
        if (const auto* shape = w.scenery_hull(index))
            e.hull = std::make_shared<const combat::wide::shape>(*shape);
        slots_[static_cast<std::size_t>(index)] = std::move(e);
        if (!item.id.empty())
            ids_.emplace(item.id, index);
    }
    for (std::size_t k = 0; k < placed.sky.size() && k < look.sky.items.size(); ++k)
        if (!look.sky.items[k].id.empty())
            sky_ids_.emplace(look.sky.items[k].id, placed.sky[k]);
    scenery_index_ = std::move(placed.scenery);
    sky_index_ = std::move(placed.sky);
    count_shown();
    return true;
}

bool world::of_system(int slot) const {
    const auto* e = at_slot(slot);
    return e && e->system;
}

int world::sky_of(std::string_view id) const {
    const auto at = sky_ids_.find(id);
    return at == sky_ids_.end() ? -1 : at->second;
}

std::array<std::int64_t, 3> world::sky_at(int index) const {
    const auto& w = fight_->world_ref();
    if (index < 0 || index >= w.sky_count())
        return {};
    return w.sky_body(index).at;
}

std::optional<combat::wide::wide_world::dock_place> world::dock_of(int slot) const {
    if (!of_system(slot))
        return std::nullopt;
    return fight_->world_ref().dock_place_of(slot);
}

void world::count_shown() {
    shown_index_ = scenery_index_;
    for (auto& index : shown_index_)
        if (index >= 0 && !shown(index))
            index = -1;
}

} // namespace starspeed::games::scene3d
