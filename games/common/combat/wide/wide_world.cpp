#include "games/common/combat/wide/wide_world.h"

namespace starspeed::games::combat::wide {

// The declarations are in place and the bodies come in the commits that follow; until then every
// function does nothing and answers with the empty value.

wide_world::wide_world(environment env, fight_world numbers)
    : bodies(static_cast<std::size_t>(env.shape.objects)), sight(env.numbers.sight_range),
      env_(env), numbers_(numbers) {}

body& wide_world::beside(int) {
    return beyond_;
}
int wide_world::allocate() {
    return -1;
}
void wide_world::remove(int) {}
bool wide_world::side_alive(int) const {
    return false;
}
void wide_world::explode(int) {}
std::uint16_t wide_world::next_explosion_model(int) {
    return 0;
}
void wide_world::face(int, std::uint16_t, std::uint16_t, std::uint16_t) {}
void wide_world::to_origin(int) {}
wide_aim wide_world::aim_at(int, int) const {
    return {};
}
wide_aim wide_world::aim_from_eye(int, int) const {
    return {};
}
vec wide_world::eye_at(int) const {
    return {};
}
std::array<std::int32_t, 3> wide_world::offset(int, int) const {
    return {};
}
std::array<std::int32_t, 3> wide_world::moved(int) const {
    return {};
}
std::int32_t wide_world::distance(int, int) const {
    return 0;
}
std::int32_t wide_world::closing(int, int) const {
    return 0;
}
world::sighting wide_world::in_sight(int) const {
    return {};
}
int wide_world::next_target(int, const fight_traits&, int) const {
    return -1;
}
bool wide_world::target_held(const fight_traits&, int) const {
    return false;
}
void wide_world::set_turning(int, const turn_asked&) {}
void wide_world::move_all() {}
void wide_world::think_all() {}
void wide_world::step(const frame_input&, const enemy_species*) {}
void wide_world::begin(const fight_setup&, const enemy_species*) {}
std::int32_t wide_world::mass_of(int) const {
    return 1;
}
std::optional<bump_record> wide_world::impact_of(int) const {
    return std::nullopt;
}
void wide_world::fade(int, std::int16_t) {}
void wide_world::approach_step() {}
bool wide_world::weapon_chosen(int) {
    return true;
}
void wide_world::finish(world::message) {}
void wide_world::flee(int, std::int32_t) {}
void wide_world::advance_beat() {}
void wide_world::end_frame() {}
bool wide_world::give_up(int) {
    return false;
}
int wide_world::take_back_unguided(std::array<int, weapon_stats::types>*) {
    return 0;
}
int wide_world::matching_speed(int, int) const {
    return 0;
}
void wide_world::shot_heard(int) {}
void wide_world::come_home(int) {}
int wide_world::launch_missile(int, int) {
    return -1;
}
int wide_world::launch_pod() {
    return -1;
}
int wide_world::launch_probe() {
    return -1;
}
int wide_world::fire_bolt(int, int, int, std::int32_t, std::int32_t) {
    return -1;
}
void wide_world::fire_cannon(int, int, int, bool) {}
void wide_world::fire_blasters(int, int, int) {}
int wide_world::fire_main_gun(int) {
    return -1;
}
void wide_world::shot_step(int) {}
void wide_world::hit_player(std::int32_t, std::int32_t) {}
void wide_world::retarget_nearest(int, std::int32_t) {}
void wide_world::clear_lights() {}
int wide_world::surrender() {
    return -1;
}
void wide_world::begin_demand() {}
void wide_world::tick_demand() {}
std::uint64_t wide_world::hash() const {
    return 0;
}
const shape& wide_world::shape_of_body(int) const {
    static const shape none;
    return none;
}
pose wide_world::pose_of(int) const {
    return {};
}

void spawn_player(wide_world&) {}

} // namespace starspeed::games::combat::wide
