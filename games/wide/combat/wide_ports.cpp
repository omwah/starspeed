#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

/// Docking ports: where a port's mark is, whether the player's ship has docked there, and the clamp
/// that holds it and lets it go (see `dock_spec`). All in whole numbers.
namespace starspeed::games::combat::wide {

namespace {

using i32 = std::int32_t;
using i64 = std::int64_t;

constexpr int fine_shift = 8;

i32 narrowed(i64 v) {
    return static_cast<i32>(std::clamp<i64>(v, -0x7FFFFFFF, 0x7FFFFFFF));
}

angle angle_of_16(std::int16_t a) {
    return static_cast<angle>(static_cast<std::uint16_t>(a)) << 16;
}

/// The attitude a port asks of the ship: the body's, turned by the mark's own turn.
mat aim_of(const body& ark, const dock_spec& dock) {
    return multiply(ark.facing, from_angles(angle_of_16(dock.turn[0]), angle_of_16(dock.turn[1]),
                                            angle_of_16(dock.turn[2])));
}

mat transposed(const mat& m) {
    return {m[0], m[3], m[6], m[1], m[4], m[7], m[2], m[5], m[8]};
}

/// `a` (read as a signed angle: the short way round) times `left` over `of`.
angle part_of_angle(angle a, int left, int of) {
    const i64 whole = static_cast<i32>(a);
    return static_cast<angle>(static_cast<std::uint32_t>(static_cast<i32>(whole * left / of)));
}

} // namespace

/// Where a body's docking place is in the world (fine units).
vec64 wide_world::dock_mark(const body& ark, const dock_spec& dock) const {
    const vec64 off =
        rotate(ark.facing, {static_cast<i64>(dock.at[0]) * 256, static_cast<i64>(dock.at[1]) * 256,
                            static_cast<i64>(dock.at[2]) * 256});
    return {static_cast<i64>(ark.at.x) + off.x, static_cast<i64>(ark.at.y) + off.y,
            static_cast<i64>(ark.at.z) + off.z};
}

std::optional<wide_world::dock_place> wide_world::dock_place_of(int index, int port) const {
    const auto found = extras_.find(index);
    if (found == extras_.end() || port < 0 ||
        static_cast<std::size_t>(port) >= found->second.ports.size() || index < 0 || index >= count)
        return std::nullopt;
    const auto& ark = bodies[static_cast<std::size_t>(index)];
    const auto& dock = found->second.ports[static_cast<std::size_t>(port)].dock;
    return dock_place{dock_mark(ark, dock), aim_of(ark, dock)};
}

vec wide_world::mark_velocity(int index, int port) const {
    const auto found = extras_.find(index);
    if (found == extras_.end() || port < 0 ||
        static_cast<std::size_t>(port) >= found->second.ports.size() || index < 0 || index >= count)
        return {};
    const auto& ark = bodies[static_cast<std::size_t>(index)];
    if (ark.spin.z == 0)
        return {};
    const auto& dock = found->second.ports[static_cast<std::size_t>(port)].dock;
    body next = ark;
    next.facing = orthonormal(turned(ark.facing, static_cast<angle>(ark.spin.z), 0, 0));
    const vec64 now = dock_mark(ark, dock), then = dock_mark(next, dock);
    return {narrowed(then.x - now.x), narrowed(then.y - now.y), narrowed(then.z - now.z)};
}

bool wide_world::is_docked(int index) const {
    const auto found = extras_.find(index);
    return found != extras_.end() &&
           std::ranges::any_of(found->second.ports, [](const port_state& p) { return p.docked; });
}

bool wide_world::is_docked(int index, int port) const {
    const auto found = extras_.find(index);
    return found != extras_.end() && port >= 0 &&
           static_cast<std::size_t>(port) < found->second.ports.size() &&
           found->second.ports[static_cast<std::size_t>(port)].docked;
}

std::optional<wide_world::port_ref> wide_world::clamped_to() const {
    if (!clamp_)
        return std::nullopt;
    return clamp_->at;
}

void wide_world::drop_clamp() {
    clamp_.reset();
    release_left_ = 0;
    release_velocity_ = {};
    untold_release_.reset();
    hull_contact_left_ = 0;
}

std::int64_t wide_world::closing_on_hull(int s, const vec& point, const vec& normal) const {
    const auto& ark = bodies[static_cast<std::size_t>(s)];
    vec turning{};
    if (ark.spin.z != 0) {
        const vec64 local = unrotate(ark.facing, {static_cast<i64>(point.x) - ark.at.x,
                                                  static_cast<i64>(point.y) - ark.at.y,
                                                  static_cast<i64>(point.z) - ark.at.z});
        const vec64 now = rotate(ark.facing, local);
        const vec64 then =
            rotate(orthonormal(turned(ark.facing, static_cast<angle>(ark.spin.z), 0, 0)), local);
        turning = {narrowed(then.x - now.x), narrowed(then.y - now.y), narrowed(then.z - now.z)};
    }
    const vec v = velocity_of(bodies[0]);
    return -(mul30(static_cast<i64>(v.x) - turning.x, normal.x) +
             mul30(static_cast<i64>(v.y) - turning.y, normal.y) +
             mul30(static_cast<i64>(v.z) - turning.z, normal.z));
}

void wide_world::strike_hull(int s, const overlap& o, std::int64_t closing, std::int32_t percent) {
    auto& ship = bodies[0];
    auto n = contact_numbers_of();
    n.damage_floor_speed = 0; // (the port's bump speed has been met)
    // A head-on ram of a body that does not give: the impulse is (1 + e) times the ship's whole
    // momentum into it, and the damage is what the energy rule makes of that.
    const i64 fast = std::clamp<i64>(closing, 0, i64{1} << 24);
    const i64 impulse = fast * mass_of(0) * (1000 + std::clamp(n.restitution, 0, 1000)) / 1000;
    response r;
    r.closing = static_cast<i32>(fast);
    r.impulse = impulse;
    r.normal_impulse = impulse * std::clamp<i64>(percent, 0, 1000) / 100;
    const int damage = ram_damage_lost(r, n);

    ++bumps;
    const i64 units = fast / std::max(1, to_fine_speed(1));
    const auto strength = static_cast<i32>(std::min<i64>(
        255, units * 255 / std::max<i64>(1, 2 * std::max(1, numbers_.damage_ref_speed))));
    // (Where it struck, in the ship's own axes: the blow comes from where the hull is.)
    const auto local =
        unrotate(ship.facing, {-static_cast<i64>(o.normal.x), -static_cast<i64>(o.normal.y),
                               -static_cast<i64>(o.normal.z)});
    ship.last_bump.strength = strength;
    ship.last_bump.other = s;
    ship.last_bump.scrape = false;
    ship.last_bump.damaging = damage > 0;
    ship.last_bump.normal = o.normal;
    ship.last_bump.frames = 0;
    if (damage > 0) {
        const auto before = events.size();
        cause_ = {true, combat::strike::weapon::ram, s, o.box_b, o.point, {}, true};
        hit_player(damage, local.y >= 0 ? 0 : 0x7FFF); // (the front shields or the rear)
        cause_ = {};
        for (auto k = before; k < events.size(); ++k)
            if (events[k].what == event::kind::player_hit)
                emit(event::kind::rammed);
        if (numbers_.debris_most > 0)
            spray_.push_back({o.point, velocity_of(ship), vec{},
                              1 + (numbers_.debris_most - 1) * strength / 255});
    }
    if (viewpoint != 0)
        return;
    emit(event::kind::bumped);
    const bool heavy = numbers_.heavy_sound >= 0 && impulse > numbers_.heavy_impulse;
    const int sound = heavy ? numbers_.heavy_sound : numbers_.bump_sound;
    if (sound >= 0)
        emit(event::kind::sound, sound);
    // (0x800: a hull's blow, which shakes whatever the speed below which a ram costs nothing.)
    emit(event::kind::impact, strength | (damage > 0 ? 0x200 : 0) | 0x400 | 0x800);
    combat::impact blow;
    blow.object = 0;
    blow.other = s;
    blow.strength = static_cast<int>(units);
    blow.direction = {narrowed(local.x), narrowed(local.y), narrowed(local.z)};
    impacts.push_back(blow);
}

void wide_world::still_ported_ship() {
    auto& ship = bodies[0];
    ship.speed = 0;
    ship.drift = clamp_ ? vec{} : release_velocity_;
    ship.drift_frac = {};
    ship.fall = {};
    burst_ = {};
    spool_level_ = 0;
    for (auto& level : thruster_level_)
        level = 0;
    if (!clamp_)
        return;
    ship.spin = {};
    ship.spin_frac = {};
    ship.want_yaw = ship.want_pitch = 0;
    ship.bank = 0;
}

void wide_world::engage_clamp(int index, int port) {
    const auto& ark = bodies[static_cast<std::size_t>(index)];
    const auto& dock = extras_.at(index).ports[static_cast<std::size_t>(port)].dock;
    auto& ship = bodies[0];
    const vec64 mark = dock_mark(ark, dock);
    clamp_state c;
    c.at = {index, port};
    c.off = unrotate(ark.facing, {ship.at.x - mark.x, ship.at.y - mark.y, ship.at.z - mark.z});
    angle heading = 0, pitch = 0, roll = 0;
    angles_of(multiply(transposed(aim_of(ark, dock)), ship.facing), heading, pitch, roll);
    c.lean = {heading, pitch, roll};
    clamp_ = c;
    release_left_ = 0;
    still_ported_ship();
}

bool wide_world::dock_at(int index, int port) {
    const auto found = extras_.find(index);
    if (count == 0 || found == extras_.end() || index < 0 || index >= count || port < 0 ||
        static_cast<std::size_t>(port) >= found->second.ports.size())
        return false;
    auto& state = found->second.ports[static_cast<std::size_t>(port)];
    if (!state.dock.clamp)
        return false;
    state.docked = state.looked = state.approached = true;
    state.released = state.there_at_start = false;
    state.held = state.dock.hold;
    engage_clamp(index, port);
    // (Settled already: at the mark and its attitude.)
    clamp_->frames = state.dock.settle;
    clamp_->off = {};
    clamp_->lean = {};
    place_held_ship();
    bodies[0].previous = bodies[0].at;
    return true;
}

void wide_world::place_held_ship() {
    const auto& c = *clamp_;
    const auto found = extras_.find(c.at.body);
    if (found == extras_.end()) {
        clamp_.reset();
        return;
    }
    const auto& ark = bodies[static_cast<std::size_t>(c.at.body)];
    const auto& dock = found->second.ports[static_cast<std::size_t>(c.at.port)].dock;
    auto& ship = bodies[0];
    const int of = std::max(1, dock.settle);
    const int left = dock.settle > 0 ? std::max(0, of - c.frames) : 0;
    const vec64 off =
        rotate(ark.facing, {c.off.x * left / of, c.off.y * left / of, c.off.z * left / of});
    const vec64 mark = dock_mark(ark, dock);
    ship.at = {narrowed(mark.x + off.x), narrowed(mark.y + off.y), narrowed(mark.z + off.z)};
    const mat aim = aim_of(ark, dock);
    ship.set_facing(
        left == 0 ? aim
                  : orthonormal(multiply(aim, from_angles(part_of_angle(c.lean[0], left, of),
                                                          part_of_angle(c.lean[1], left, of),
                                                          part_of_angle(c.lean[2], left, of)))));
}

bool wide_world::release_clamp() {
    if (!clamp_)
        return false;
    const auto at = clamp_->at;
    const auto found = extras_.find(at.body);
    if (found == extras_.end()) {
        clamp_.reset();
        return false;
    }
    auto& state = found->second.ports[static_cast<std::size_t>(at.port)];
    const auto& dock = state.dock;
    const auto& ark = bodies[static_cast<std::size_t>(at.body)];
    // (Out of the port: as the data says, else from the body's middle through the mark.)
    const bool given = dock.out[0] != 0 || dock.out[1] != 0 || dock.out[2] != 0;
    const auto& way = given ? dock.out : dock.at;
    vec64 local{way[0], way[1], way[2]};
    if (local.x == 0 && local.y == 0 && local.z == 0)
        local = {0, 0, 1};
    const vec unit = unit30(local);
    const vec64 out = rotate(ark.facing, {unit.x, unit.y, unit.z});
    const i64 speed = to_fine_speed(dock.release_speed);
    const vec mark = mark_velocity(at.body, at.port);
    release_velocity_ = {narrowed(mark.x + mul30(out.x, speed)),
                         narrowed(mark.y + mul30(out.y, speed)),
                         narrowed(mark.z + mul30(out.z, speed))};
    release_left_ = dock.release_frames;
    clamp_.reset();
    state.docked = false;
    state.released = true;
    state.held = 0;
    state.there_at_start = false;
    bodies[0].speed = 0;
    bodies[0].drift = release_velocity_;
    untold_release_ = at;
    return true;
}

wide_world::port_reading wide_world::measure_port(int index, int port,
                                                  const dock_spec& dock) const {
    const auto& ship = bodies[0];
    const auto& ark = bodies[static_cast<std::size_t>(index)];
    const vec64 mark = dock_mark(ark, dock);
    const vec64 to{mark.x - ship.at.x, mark.y - ship.at.y, mark.z - ship.at.z};
    port_reading r;
    r.port = {index, port};
    const vec64 off = unrotate(ship.facing, to);
    r.off = {off.x, off.y, off.z};
    r.distance = length(to);
    // The ship lined up with the mark's orientation (the body's frame turned by the mark's own
    // turn): its nose and its up against the mark's.
    const mat aim = aim_of(ark, dock);
    const auto along = [&](std::size_t column) {
        return mul30(ship.facing[column], aim[column]) +
               mul30(ship.facing[column + 3], aim[column + 3]) +
               mul30(ship.facing[column + 6], aim[column + 6]);
    };
    r.cosine = narrowed(std::min<i64>(along(1), along(2)));
    // The ship's speed with the drift: the nose's and the drift's together. For a clamp it is
    // measured against the mark, which moves as its body turns.
    const i64 along_nose = static_cast<i64>(ship.speed) * to_fine_speed(1);
    const vec moving = dock.clamp ? mark_velocity(index, port) : vec{};
    const vec64 velocity{mul30(along_nose, ship.facing[1]) + ship.drift.x - moving.x,
                         mul30(along_nose, ship.facing[4]) + ship.drift.y - moving.y,
                         mul30(along_nose, ship.facing[7]) + ship.drift.z - moving.z};
    r.speed = length(velocity);
    if (r.distance > 0)
        r.closing = (velocity.x * to.x + velocity.y * to.y + velocity.z * to.z) / r.distance;
    r.in_position = r.distance <= i64{dock.tolerance} << fine_shift;
    r.lined_up = r.cosine >= cos30(static_cast<angle>(dock.lined) << 16);
    r.slow_enough = r.speed <= static_cast<i64>(to_fine_speed(dock.speed));
    return r;
}

std::vector<wide_world::port_ref> wide_world::docking_ports() const {
    std::vector<port_ref> out;
    for (const auto& [index, extra] : extras_)
        for (std::size_t port = 0; port < extra.ports.size(); ++port)
            out.push_back({index, static_cast<int>(port)});
    return out;
}

std::optional<wide_world::port_range> wide_world::port_range_of(int index, int port) const {
    const auto found = extras_.find(index);
    if (count == 0 || found == extras_.end() || index < 0 || index >= count || port < 0 ||
        static_cast<std::size_t>(port) >= found->second.ports.size())
        return std::nullopt;
    const auto& dock = found->second.ports[static_cast<std::size_t>(port)].dock;
    return port_range{measure_port(index, port, dock).distance,
                      i64{dock.guide > 0 ? dock.guide : dock.approach} << fine_shift};
}

std::optional<wide_world::port_reading> wide_world::read_port() const {
    std::optional<port_reading> nearest;
    if (count == 0 || bodies[0].state() == 0 || clamp_)
        return nearest;
    for (const auto& [index, extra] : extras_)
        for (std::size_t port = 0; port < extra.ports.size(); ++port) {
            const auto& state = extra.ports[port];
            const auto& dock = state.dock;
            if (state.docked || state.released || (dock.clamp && ship_is_ported()))
                continue;
            const auto r = measure_port(index, static_cast<int>(port), dock);
            const i64 guide = i64{dock.guide > 0 ? dock.guide : dock.approach} << fine_shift;
            if (r.distance <= guide && (!nearest || r.distance < nearest->distance))
                nearest = r;
        }
    return nearest;
}

/// The player's ship against each docking port: the terms of `dock_spec` met for `hold` frames in
/// a row emit `docked` once; the ship's leaving to twice the tolerance lets it dock again. A port
/// with a clamp takes hold of the ship as it says so.
void wide_world::check_docks() {
    if (untold_release_) {
        events.push_back(
            {event::kind::undocked, untold_release_->body, 0, 0, untold_release_->port});
        untold_release_.reset();
    }
    if (count == 0 || bodies[0].state() == 0)
        return;
    for (auto& [index, extra] : extras_) {
        for (std::size_t port = 0; port < extra.ports.size(); ++port) {
            auto& state = extra.ports[port];
            const auto& dock = state.dock;
            const auto tell = [&](event::kind what, int other) {
                events.push_back({what, index, other, 0, static_cast<int>(port)});
            };
            if (clamp_ && clamp_->at == port_ref{index, static_cast<int>(port)})
                continue; // (held here: it has not left, whatever the settling says)
            const auto now = measure_port(index, static_cast<int>(port), dock);
            const i64 distance = now.distance;
            const i64 tolerance = i64{dock.tolerance} << fine_shift;
            // (What is told of the approach and the leaving changes nothing in the fight.)
            const i64 approach = i64{dock.approach} << fine_shift;
            if (!std::exchange(state.looked, true)) {
                // (Where the ship is as the fight is first stepped is no coming: a cockpit begun,
                // or a saved game loaded, near a dock or at it tells nothing of it until the ship
                // moves.)
                state.approached = distance <= approach;
                state.there_at_start = distance <= 2 * tolerance;
            } else if (distance <= approach && !state.approached) {
                state.approached = true;
                tell(event::kind::dock_approach, 0);
            } else if (distance > 2 * approach) {
                state.approached = false;
            }
            if (distance > 2 * tolerance) {
                if (state.docked)
                    tell(event::kind::undocked, 0);
                state.docked = false;
                state.released = false;
                state.held = 0;
                state.there_at_start = false;
                continue;
            }
            // (A port that has let go, and any clamp while another port has the ship.)
            if (state.released || (dock.clamp && ship_is_ported())) {
                state.held = 0;
                continue;
            }
            const bool met = now.in_position && now.lined_up && now.slow_enough;
            state.held = met ? std::min(state.held + 1, 65535) : 0;
            if (state.held >= dock.hold && !state.docked) {
                state.docked = true;
                tell(event::kind::docked, std::exchange(state.there_at_start, false) ? 1 : 0);
                if (dock.clamp)
                    engage_clamp(index, static_cast<int>(port));
            }
        }
    }
}

} // namespace starspeed::games::combat::wide
