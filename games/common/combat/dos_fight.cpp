#include "games/common/combat/dos_fight.h"

#include "games/common/combat/fight_hash.h"
#include "games/common/combat/world.h"

#include <cstddef>
#include <memory>

namespace starspeed::games::combat {

namespace {
/// The object at `index`, which the caller keeps inside the table.
const object& object_at(const world& w, int index) {
    return w.objects.at(static_cast<std::size_t>(index));
}
object& object_at(world& w, int index) {
    return w.objects.at(static_cast<std::size_t>(index));
}
} // namespace

/// A copy of the whole world (its hooks capture no pointer into this fight).
std::unique_ptr<fight_sim> dos_fight::clone() const {
    return std::make_unique<dos_fight>(*this);
}

/// What the combat screen's constructor does to the world: the eye, the damage unit, the answer to
/// an approach, the player's two objects, the setup's fields, the phase and the species' ships.
void dos_fight::begin(const fight_setup& setup, const enemy_species* species) {
    w_.eye_offset = setup.eye;
    w_.damage_unit = setup.damage_unit;
    if (setup.answer)
        w_.approach_answer = *setup.answer;
    spawn_player(w_);
    w_.system_number = setup.system_number;
    w_.level = setup.level;
    w_.approach.treaty = setup.treaty;
    w_.salvage = setup.salvage;
    if (setup.approach || setup.empty)
        w_.phase = 0; // (an empty cockpit has nothing hostile)
    const dos_species* rules = species ? species->dos() : nullptr;
    if (!setup.empty && rules)
        rules->spawn_encounter(w_, setup.level);
}

/// A copy of the fields the screen reads.
sim_object dos_fight::at(int index) const {
    const auto& o = object_at(w_, index);
    sim_object s;
    s.model = o.model;
    s.category = o.category, s.owner = o.owner, s.kind = o.kind;
    s.flash = o.flash, s.light = o.light, s.weapons = o.weapons;
    s.launch_type = o.launch_type;
    s.speed = o.speed, s.top_speed = o.top_speed, s.hull = o.hull;
    s.damage_taken = o.damage_taken, s.radius = o.radius;
    s.x = o.x, s.y = o.y, s.z = o.z;
    s.previous_x = o.previous_x, s.previous_y = o.previous_y, s.previous_z = o.previous_z;
    s.step = o.step;
    s.target = o.target;
    s.heading = o.heading, s.pitch = o.pitch, s.roll = o.roll;
    return s;
}

/// `aim_at` of the two objects, widened.
sim_aim dos_fight::aim(int from, int to) const {
    const auto a = aim_at(object_at(w_, from), object_at(w_, to));
    return {a.dx, a.dy, a.dz, a.yaw_error, a.pitch_error, a.gap};
}

/// `aim_at` from the eye of `from` to the other object, widened.
sim_aim dos_fight::aim_from_eye(int from, int to) const {
    const auto a = aim_at(w_.eye_of(from), object_at(w_, to));
    return {a.dx, a.dy, a.dz, a.yaw_error, a.pitch_error, a.gap};
}

/// The target key's choice among the table's objects.
int dos_fight::next_target(int current, const fight_traits& traits, int species) const {
    return combat::next_target(w_.objects, w_.count, current, traits, species);
}

/// Whether the choice of target stays as it is.
bool dos_fight::target_held(const fight_traits& traits, int species) const {
    return combat::target_held(w_.objects, traits, species);
}

/// The world's fields as the screen reads them.
fight_status dos_fight::status() const {
    fight_status s;
    s.phase = w_.phase, s.level = w_.level, s.score = w_.score, s.absorbed = w_.absorbed;
    s.last_struck = w_.last_struck, s.system_number = w_.system_number;
    s.shield_front = w_.shield_front, s.shield_back = w_.shield_back;
    s.alarm_frames = w_.alarm_frames, s.fade_stretch = w_.fade_stretch;
    s.fade_level = w_.fade_level;
    s.beat = w_.beat;
    s.held = w_.held, s.over = w_.over, s.fired_now = w_.fired_now, s.probe_out = w_.probe_out;
    return s;
}

/// The view goes to `index` and any throw back stops.
void dos_fight::set_viewpoint(int index) {
    w_.viewpoint = index;
    w_.bounce.frames = 0;
}

/// Sets the speed word (cut to 16 bits, as the original's).
void dos_fight::set_speed(int index, int speed) {
    object_at(w_, index).speed = static_cast<std::int16_t>(speed);
}

/// Sets the top speed word (cut to 16 bits).
void dos_fight::set_top_speed(int index, int top) {
    object_at(w_, index).top_speed = static_cast<std::int16_t>(top);
}

/// Sets the three angles.
void dos_fight::face(int index, std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) {
    auto& o = object_at(w_, index);
    o.heading = heading, o.pitch = pitch, o.roll = roll;
}

/// Place 0, angles 0, speed 0.
void dos_fight::to_origin(int index) {
    auto& o = object_at(w_, index);
    o.x = o.y = o.z = 0;
    o.heading = o.pitch = o.roll = 0;
    o.speed = 0;
}

/// One frame as the combat screen runs it: the ship's fields come in, the approach, the beat, every
/// object moves, every ship thinks, the frame ends.
void dos_fight::step(const frame_input& in, const enemy_species* species) {
    w_.shield_front = in.shield_front;
    w_.shield_back = in.shield_back;
    w_.fifth_group_third = in.fifth_group_third;
    w_.approach.power = in.power;
    w_.approach_step();
    w_.advance_beat();
    w_.move_all();
    // (What the enemy notices: the main gun alarms it; the shot of this frame may make it swerve.
    // Both only change in the gun's firing and at the frame's end, so they are read here.)
    senses noticed;
    noticed.player_firing = w_.alarm_frames != 0;
    noticed.may_dodge = w_.fired_now;
    const dos_species* rules = species ? species->dos() : nullptr;
    w_.enemy_ai = [rules, noticed](world& w, int i) {
        if (rules)
            rules->think(w, i, noticed);
    };
    w_.think_all();
    w_.end_frame();
}

/// `hash_of` the world.
std::uint64_t dos_fight::hash() const {
    return hash_of(w_);
}

} // namespace starspeed::games::combat
