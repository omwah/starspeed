#pragma once
// A camera that orbits a point, and the picture it draws into, in ordinary decimal numbers: what
// the star map of a pack looks through, and the views of starspeed-studio. The axes are x across to
// the right, y ahead and z up.

#include <cmath>
#include <numbers>
#include <optional>

namespace starspeed::games::orbit_view {

struct vec3 {
    double x = 0, y = 0, z = 0;
    friend vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend vec3 operator-(vec3 a, vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend vec3 operator*(vec3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
};
inline double dot(vec3 a, vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline double length(vec3 a) {
    return std::sqrt(dot(a, a));
}
inline double rad(double degrees) {
    return degrees * std::numbers::pi / 180;
}

/// The way a ship of `heading` and `pitch` degrees points.
inline vec3 nose(double heading, double pitch) {
    return {std::sin(rad(heading)) * std::cos(rad(pitch)),
            std::cos(rad(heading)) * std::cos(rad(pitch)), std::sin(rad(pitch))};
}

/// The 3D view's camera: it looks at `target` from `distance` away, turned `yaw` degrees about the
/// up axis and looking `down` degrees below the level.
struct orbit {
    vec3 target;
    double yaw = 25, down = 32, distance = 20000;

    vec3 forward() const { return nose(yaw, -down); }
    vec3 right() const { return {std::cos(rad(yaw)), -std::sin(rad(yaw)), 0}; }
    vec3 up() const { return nose(yaw, 90 - down); }
    vec3 eye() const { return target - forward() * distance; }
};

/// A camera and the picture it draws into: `width` by `height` points, its pixels `squash` tall
/// (1: square).
struct lens {
    static constexpr double fov = 50; ///< degrees across
    static constexpr double near = 20;

    vec3 eye, right, up, forward;
    double width = 960, height = 540, squash = 1;

    /// Points of the picture that a unit of the world a unit away takes.
    double focal() const { return width / 2 / std::tan(rad(fov) / 2); }
    struct point {
        double x = 0, y = 0, depth = 0;
    };
    /// Where `at` falls in the picture (none: it is behind the camera, or nearer to it than
    /// `nearest`).
    std::optional<point> project(const vec3& at, double nearest = near) const {
        const vec3 d = at - eye;
        const double ahead = dot(d, forward);
        if (ahead < nearest)
            return std::nullopt;
        return point{width / 2 + dot(d, right) * focal() / ahead,
                     height / 2 - dot(d, up) * focal() * squash / ahead, ahead};
    }
    /// The way from the eye through the picture's point (x, y).
    vec3 ray(double x, double y) const {
        return forward + right * ((x - width / 2) / focal()) +
               up * ((height / 2 - y) / (focal() * squash));
    }
    /// Where that way crosses the level plane at height `z` (none: it does not, or only so far
    /// off or so slantwise that the pointer cannot say where).
    std::optional<vec3> on_level(double x, double y, double z) const {
        const vec3 way = ray(x, y);
        if (std::abs(way.z) < .08 * length(way))
            return std::nullopt;
        const double t = (z - eye.z) / way.z;
        if (t <= 0)
            return std::nullopt;
        return eye + way * t;
    }
};

} // namespace starspeed::games::orbit_view
