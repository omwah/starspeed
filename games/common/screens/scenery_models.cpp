#include "games/common/screens/scenery_models.h"

#include "games/common/combat/wide/wide_math.h"
#include "games/common/flight/projection.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace starspeed::games::screens {

namespace {

using vec = std::array<double, 3>;

/// The cross product of two vectors.
vec cross(const vec& a, const vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

double dot(const vec& a, const vec& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/// `v` made of length 1; `fallback` if it has no length worth the name.
vec unit(const vec& v, const vec& fallback) {
    const double length = std::sqrt(dot(v, v));
    if (length < 1e-9)
        return fallback;
    return {v[0] / length, v[1] / length, v[2] / length};
}

/// A level ship's axes when it faces `towards`: right, up and the way back to the ship.
struct ship_axes {
    vec right, up, back;
};

ship_axes level_ship_axes(const std::array<int, 3>& towards) {
    const vec d = unit({double(towards[0]), double(towards[1]), double(towards[2])}, {0, 1, 0});
    ship_axes s;
    s.right = unit(cross(d, {0, 0, 1}), {1, 0, 0});
    s.up = unit(cross(s.right, d), {0, 0, 1});
    s.back = {-d[0], -d[1], -d[2]};
    return s;
}

/// `v` as a Q15 number, held to what 16 bits keep.
std::int16_t q15(double v) {
    return static_cast<std::int16_t>(std::clamp(std::lround(v * 32767.0), -32767L, 32767L));
}

/// A world vector (of length 1) as `camera` sees it: right, up and back, each in 1/1.
vec seen_by(const flight::matrix& camera, const vec& world) {
    constexpr double scale = 16384.0;
    const auto c =
        flight::camera_vector(camera, static_cast<std::int32_t>(std::lround(world[0] * scale)),
                              static_cast<std::int32_t>(std::lround(world[1] * scale)),
                              static_cast<std::int32_t>(std::lround(world[2] * scale)));
    // (The camera's Q15 entries are doubled out: a vector comes out 2^16 times as long, and its
    // depth is the way ahead, the painter's z the way back.)
    const double k = 1.0 / (scale * 65536.0);
    return {static_cast<double>(c.right) * k, static_cast<double>(c.up) * k,
            -static_cast<double>(c.ahead) * k};
}

} // namespace

std::array<double, 3> world_direction(const std::array<int, 3>& towards,
                                      const std::array<int, 3>& seen) {
    const auto s = level_ship_axes(towards);
    vec out{};
    for (std::size_t i = 0; i < 3; ++i)
        out[i] = seen[0] * s.right[i] + seen[1] * s.up[i] + seen[2] * s.back[i];
    return unit(out, s.back);
}

model_axes axes_of_model(const std::array<int, 3>& towards, const std::array<int, 3>& axis) {
    const auto s = level_ship_axes(towards);
    const vec y = world_direction(towards, axis);
    // (+z is the way to the ship made square to the axis; if the axis points at the ship, the
    // ship's up made square to it.)
    vec z = s.back;
    for (std::size_t i = 0; i < 3; ++i)
        z[i] -= dot(s.back, y) * y[i];
    if (dot(z, z) < 1e-9) {
        z = s.up;
        for (std::size_t i = 0; i < 3; ++i)
            z[i] -= dot(s.up, y) * y[i];
    }
    z = unit(z, s.up);
    return {cross(y, z), y, z};
}

model_axes turned_about_y(const model_axes& axes, int sine, int cosine) {
    const double s = sine / 32767.0, c = cosine / 32767.0;
    model_axes out = axes;
    for (std::size_t i = 0; i < 3; ++i) {
        out[0][i] = c * axes[0][i] - s * axes[2][i];
        out[2][i] = c * axes[2][i] + s * axes[0][i];
    }
    return out;
}

space3d::vec3 light_in_camera(const std::array<double, 3>& world, const flight::matrix& camera) {
    const auto v = seen_by(camera, world);
    const auto part = [](double n) {
        return static_cast<std::int16_t>(std::clamp(std::lround(n * 16384.0), -32767L, 32767L));
    };
    return {part(v[0]), part(v[1]), part(v[2])};
}

space3d::mat3 mesh_orientation(const model_axes& axes, const flight::matrix& camera) {
    space3d::mat3 out{};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto seen = seen_by(camera, axes[i]);
        // (A mesh's x and z are turned half a turn into the game's object space, its y stays.)
        const double sign = i == 1 ? 1.0 : -1.0;
        for (std::size_t c = 0; c < 3; ++c)
            out[i][c] = q15(sign * seen[c]);
    }
    return out;
}

namespace {

namespace wide = combat::wide;
using ivec = std::array<std::int64_t, 3>; // (Q30 parts)

wide::vec64 wide_of(const ivec& v) {
    return {v[0], v[1], v[2]};
}

/// `v` made of length 1 (Q30); `fallback` if it has next to no length.
ivec unit_of(const ivec& v, const ivec& fallback) {
    if (wide::length(wide_of(v)) < 2)
        return fallback;
    const auto u = wide::unit30(wide_of(v));
    return {u.x, u.y, u.z};
}

ivec cross_of(const ivec& a, const ivec& b) {
    return {wide::mul30(a[1], b[2]) - wide::mul30(a[2], b[1]),
            wide::mul30(a[2], b[0]) - wide::mul30(a[0], b[2]),
            wide::mul30(a[0], b[1]) - wide::mul30(a[1], b[0])};
}

std::int64_t dot_of(const ivec& a, const ivec& b) {
    return wide::mul30(a[0], b[0]) + wide::mul30(a[1], b[1]) + wide::mul30(a[2], b[2]);
}

/// `v` with the part of it along the unit `along` taken off.
ivec square_to(const ivec& v, const ivec& along) {
    const std::int64_t d = dot_of(v, along);
    return {v[0] - wide::mul30(d, along[0]), v[1] - wide::mul30(d, along[1]),
            v[2] - wide::mul30(d, along[2])};
}

/// `n / d` for a positive `d`, rounded to the nearest, halves away from zero.
std::int64_t divided(std::int64_t n, std::int64_t d) {
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

} // namespace

std::array<std::int32_t, 9> scenery_facing(const std::array<int, 3>& towards,
                                           const std::array<int, 3>& axis, int sine, int cosine) {
    constexpr std::int64_t one = wide::one;
    // The level ship's axes (as `level_ship_axes`): right, up and the way back.
    // (`towards` is whole numbers of any size, so it is made of length 1 as it is: only the zero
    // vector has none.)
    const auto t = wide::unit30({towards[0], towards[1], towards[2]});
    const ivec d = t == wide::vec{} ? ivec{0, one, 0} : ivec{t.x, t.y, t.z};
    const ivec right = unit_of(cross_of(d, {0, 0, one}), {one, 0, 0});
    const ivec up = unit_of(cross_of(right, d), {0, 0, one});
    const ivec back{-d[0], -d[1], -d[2]};
    // The model's +y: the axis as the ship sees it.
    ivec y{};
    for (std::size_t i = 0; i < 3; ++i)
        y[i] = std::int64_t{axis[0]} * right[i] + std::int64_t{axis[1]} * up[i] +
               std::int64_t{axis[2]} * back[i];
    y = unit_of(y, back);
    // +z: the way to the ship made square to the axis (the ship's up if the axis points at it).
    ivec z = square_to(back, y);
    if (wide::length(wide_of(z)) < 33940) // (about the 1e-9 of the squares in the real numbers)
        z = square_to(up, y);
    z = unit_of(z, up);
    const ivec x = cross_of(y, z);
    // Turned about y: what faces the ship goes to the ship's right (sine and cosine in Q15).
    ivec turned_x{}, turned_z{};
    for (std::size_t i = 0; i < 3; ++i) {
        turned_x[i] = divided(std::int64_t{cosine} * x[i] - std::int64_t{sine} * z[i], 32767);
        turned_z[i] = divided(std::int64_t{cosine} * z[i] + std::int64_t{sine} * x[i], 32767);
    }
    const auto q30 = [&](std::int64_t v) {
        return static_cast<std::int32_t>(std::clamp<std::int64_t>(v, -one, one));
    };
    wide::mat m{};
    for (std::size_t i = 0; i < 3; ++i) {
        m[3 * i] = q30(-turned_x[i]);
        m[3 * i + 1] = q30(turned_z[i]);
        m[3 * i + 2] = q30(y[i]);
    }
    return wide::orthonormal(m);
}

std::int64_t scenery_mesh_distance(int radius_units, int radius, int focal) {
    if (radius_units <= 0 || radius < 1 || focal < 1)
        return 0;
    const std::int64_t distance = std::int64_t{focal} * radius_units / radius;
    if (distance < 2 * std::int64_t{radius_units} || distance + radius_units >= 65535)
        return 0;
    return distance;
}

scenery_mesh_choice choose_scenery_meshes(const scenery_mesh_body& world,
                                          const scenery_mesh_body& sun, int focal) {
    const auto stands = [&](const scenery_mesh_body& b) {
        return b.has_mesh && scenery_mesh_distance(b.radius_units, b.radius, focal) > 0;
    };
    scenery_mesh_choice choice;
    choice.world = world.seen && stands(world);
    choice.sun = sun.seen && stands(sun) && (choice.world || !world.seen);
    return choice;
}

} // namespace starspeed::games::screens
