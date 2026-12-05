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

std::array<std::int32_t, 9> body_facing(const model_axes& axes) {
    const auto q30 = [](double v) {
        return static_cast<std::int32_t>(std::lround(std::clamp(v, -1.0, 1.0) * 1073741824.0));
    };
    combat::wide::mat m{};
    for (std::size_t i = 0; i < 3; ++i) {
        m[3 * i] = q30(-axes[0][i]);
        m[3 * i + 1] = q30(axes[2][i]);
        m[3 * i + 2] = q30(axes[1][i]);
    }
    return combat::wide::orthonormal(m);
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
