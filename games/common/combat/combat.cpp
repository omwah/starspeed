#include "games/common/combat/combat.h"

#include "games/common/space3d/matrix.h"
#include "games/common/space3d/object_renderer.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w(int v) {
    return static_cast<i16>(v);
}
} // namespace

hit_boxes::hit_boxes(core::byte_view data, std::uint16_t base, std::uint16_t pointers)
    : data_(data.begin(), data.end()), base_(base), pointers_(pointers) {}

hit_boxes::hit_boxes(lists given) : listed_(std::move(given)) {}

std::int16_t hit_boxes::word(std::uint16_t address) const {
    const auto at = static_cast<std::size_t>(static_cast<std::uint16_t>(address - base_));
    if (address < base_ || at + 1 >= data_.size())
        return static_cast<std::int16_t>(-0x8000); // off the end: stop
    return static_cast<std::int16_t>(data_[at] | data_[at + 1] << 8);
}

std::vector<hit_box> hit_boxes::boxes_for(std::uint16_t model, int species) const {
    if (listed_) {
        const auto object = static_cast<std::size_t>(model & 0x7F);
        const unsigned file = static_cast<std::int16_t>(model) >> 8;
        const auto* from = &listed_->player;
        if (file != 0) {
            if (species < 0 || static_cast<std::size_t>(species) >= listed_->species.size())
                return {};
            from = &listed_->species[static_cast<std::size_t>(species)];
        }
        return object < from->size() ? (*from)[object] : std::vector<hit_box>{};
    }
    const unsigned file = static_cast<std::int16_t>(model) >> 8;
    const std::uint16_t table =
        file == 0 ? static_cast<std::uint16_t>(word(pointers_))
                  : static_cast<std::uint16_t>(word(static_cast<std::uint16_t>(pointers_ + 4 + 2 * species)));
    std::uint16_t at =
        static_cast<std::uint16_t>(word(static_cast<std::uint16_t>(table + (model & 0x7F) * 2)));
    std::vector<hit_box> out;
    while (word(at) != -0x8000 && out.size() < 64) {
        hit_box b;
        b.x = word(at), b.y = word(static_cast<std::uint16_t>(at + 2)),
        b.z = word(static_cast<std::uint16_t>(at + 4));
        b.dx = word(static_cast<std::uint16_t>(at + 6)),
        b.dy = word(static_cast<std::uint16_t>(at + 8)),
        b.dz = word(static_cast<std::uint16_t>(at + 10));
        out.push_back(b);
        at = static_cast<std::uint16_t>(at + 12);
    }
    return out;
}

aim aim_at(const object& self, const object& target) {
    aim a;
    a.dx = w(target.x - self.x), a.dy = w(target.y - self.y), a.dz = w(target.z - self.z);
    const auto ground = static_cast<i16>(flight::flight_math::distance(a.dx, a.dy));
    a.yaw_error = w(flight::flight_math::heading_to(a.dx, a.dy) - static_cast<i16>(self.heading));
    a.pitch_error = w(flight::flight_math::heading_to(a.dz, ground) - static_cast<i16>(self.pitch));
    a.gap = w(static_cast<i16>(flight::flight_math::distance(a.dz, ground)) - target.radius -
              self.radius);
    return a;
}

bool in_line_of_fire(const flight::flight_math& math, const object& self, const object& target,
                     std::int16_t range, std::int16_t cone) {
    using M = flight::flight_math;
    const i16 reach = w(range + target.radius + self.radius);
    const i16 dx = w(target.x - self.x);
    if (!(dx < reach))
        return false;
    const i16 dy = w(target.y - self.y);
    if (!(dy < reach))
        return false;
    const i16 dz = w(target.z - self.z);
    if (!(dz < reach))
        return false;
    const i16 across = static_cast<i16>(M::distance(dy, dz));
    const i16 dist = static_cast<i16>(M::distance(dx, across));
    if (!(dist < reach))
        return false;
    // The line of sight as a unit vector, and how far the target lies along it.
    const i16 cos_pitch = math.cos(self.pitch);
    const i16 sx = M::mul(math.sin(self.heading), cos_pitch);
    const i16 sy = M::mul(math.cos(self.heading), cos_pitch);
    const i16 sz = math.sin(self.pitch);
    const std::int32_t along = std::int32_t{M::mul(sx, dx)} + M::mul(sy, dy) + M::mul(sz, dz);
    const std::int32_t far = dist;
    if (!(-along < far))
        return false;
    if (along < far) {
        const auto scaled = static_cast<std::int32_t>(static_cast<std::uint32_t>(along) << 15);
        const auto q = far == 0 ? 0 : scaled / far;
        if (static_cast<i16>(q) <= cone)
            return false;
    }
    return true;
}

void steer(object& o, std::int16_t frame_ticks) {
    if (o.want_pitch == 0 && o.want_yaw == 0)
        return;
    const auto rate = static_cast<i16>(o.turn_rate);
    const i16 yaw = w(flight::flight_math::clamp(o.want_yaw, rate) / frame_ticks);
    const i16 pitch = w(flight::flight_math::clamp(o.want_pitch, rate) / frame_ticks);
    o.want_yaw = w(o.want_yaw - yaw);
    o.want_pitch = w(o.want_pitch - pitch);
    o.heading = static_cast<u16>(o.heading + yaw);
    o.pitch = static_cast<u16>(o.pitch + pitch);
}

namespace {
bool axis_overlap(i16 a_now, i16 a_before, i16 a_radius, i16 b_now, i16 b_before, i16 b_radius) {
    const i16 a_lo = std::min(a_now, a_before), a_hi = std::max(a_now, a_before);
    const i16 b_lo = std::min(b_now, b_before), b_hi = std::max(b_now, b_before);
    return w(b_lo - b_radius) <= w(a_radius + a_hi) && w(a_lo - a_radius) <= w(b_radius + b_hi);
}
} // namespace

bool paths_cross(const object& a, const object& b) {
    return axis_overlap(a.x, a.previous_x, a.radius, b.x, b.previous_x, b.radius) &&
           axis_overlap(a.y, a.previous_y, a.radius, b.y, b.previous_y, b.radius) &&
           axis_overlap(a.z, a.previous_z, a.radius, b.z, b.previous_z, b.radius);
}

bool touches(const flight::flight_math&, const space3d::trig& trig, const object& a,
             const object& b, std::span<const hit_box> boxes, bool later_rounding) {
    // Where `a` is in `b`'s own frame.
    const space3d::vec3 offset_from_b{w(a.x - b.x), w(a.z - b.z), w(b.y - a.y)};
    const auto m = space3d::rotation_zyx(trig, b.heading, static_cast<u16>(0 - b.pitch), b.roll);
    const auto local = later_rounding ? space3d::transform_later(offset_from_b, m) : space3d::transform(offset_from_b, m);
    const i16 va = local[0], vc = local[1], ve = local[2];
    const i16 r = w(a.radius + (a.step >> 1));
    for (const auto& box : boxes) {
        if (w(-box.y - box.dy) <= w(ve + r) && w(ve - r) <= w(-box.y) &&
            w(va - r) <= w(box.dx + box.x) && box.x <= w(va + r) &&
            w(vc - r) <= w(box.dz + box.z) && box.z <= w(vc + r))
            return true;
    }
    return false;
}

offset rotate_offset(const flight::matrix& m, std::int16_t x, std::int16_t y, std::int16_t z) {
    using M = flight::flight_math;
    offset o;
    o.x = w(M::mul(y, m[2]) + M::mul(z, m[1]) + M::mul(x, m[0]));
    o.z = w(M::mul(y, m[5]) + M::mul(z, m[4]) + M::mul(x, m[3]));
    o.y = w(M::mul(y, m[8]) + M::mul(z, m[7]) + M::mul(x, m[6]));
    return o;
}

} // namespace starspeed::games::combat
