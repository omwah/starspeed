#pragma once
// The sums of the encounter's layout views: a flat map seen from any angle, and the camera that
// orbits in the 3D view (which the game's star map looks through too:
// `games/common/space3d/orbit_camera.h`). The world's axes are the game's: x across to the right, y
// ahead, z up.

#include "games/common/space3d/orbit_camera.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>

namespace starspeed::studio::layout {

using games::orbit_view::dot;
using games::orbit_view::length;
using games::orbit_view::lens;
using games::orbit_view::nose;
using games::orbit_view::orbit;
using games::orbit_view::rad;
using games::orbit_view::vec3;

/// A flat map's plane: `turn` degrees about the up axis, then tipped `tilt` degrees from looking
/// straight down (0) to looking level (90).
struct plane {
    double turn = 0, tilt = 0;
    vec3 right() const { return {std::cos(rad(turn)), -std::sin(rad(turn)), 0}; }
    vec3 up() const {
        return {std::sin(rad(turn)) * std::cos(rad(tilt)),
                std::cos(rad(turn)) * std::cos(rad(tilt)), std::sin(rad(tilt))};
    }
};

/// `v` turned `degrees` about `axis`, a unit long (anticlockwise as seen from the axis's end).
inline vec3 turned_about(const vec3& v, const vec3& axis, double degrees) {
    const double c = std::cos(rad(degrees)), s = std::sin(rad(degrees));
    const vec3 across{axis.y * v.z - axis.z * v.y, axis.z * v.x - axis.x * v.z,
                      axis.x * v.y - axis.y * v.x};
    return v * c + across * s + axis * (dot(axis, v) * (1 - c));
}

/// The three ways of a ship of `heading` and `pitch` degrees: to its right, ahead and up.
struct ship_axes {
    vec3 right, ahead, up;
    ship_axes(double heading, double pitch)
        : right{std::cos(rad(heading)), -std::sin(rad(heading)), 0}, ahead(nose(heading, pitch)),
          up(nose(heading, pitch + 90)) {}
    vec3 out(const vec3& own) const { return right * own.x + ahead * own.y + up * own.z; }
    vec3 in(const vec3& way) const { return {dot(way, right), dot(way, ahead), dot(way, up)}; }
};

/// The plane that faces the way `forward`, a unit long, as something that looks that way has it:
/// its right and up are the look's own.
inline plane facing(const vec3& forward) {
    const double tilt = 90 + std::asin(std::clamp(forward.z, -1.0, 1.0)) * 180 / std::numbers::pi;
    return {std::atan2(forward.x, forward.y) * 180 / std::numbers::pi, tilt};
}

/// What a picture is seen from and through: the eye, the way it looks, and the part of the picture,
/// `width` by `height`, that shows the world (a cockpit's window is a part of it).
struct sight {
    vec3 eye, right{1, 0, 0}, up{0, 0, 1}, forward{0, 1, 0};
    double width = 960, height = 540, squash = 1;
    double focal = 1000;       ///< points that a unit of the world a unit away takes
    double cx = 480, cy = 270; ///< where the way it looks meets the picture
    double left = 0, top = 0, wide = 960, high = 540; ///< the part that shows the world

    /// Where `at` falls in the picture (none: it is not in front of the eye).
    std::optional<lens::point> project(const vec3& at) const {
        const vec3 d = at - eye;
        const double ahead = dot(d, forward);
        if (ahead < lens::near)
            return std::nullopt;
        return lens::point{cx + dot(d, right) * focal / ahead,
                           cy - dot(d, up) * focal * squash / ahead, ahead};
    }
    /// The ways to the corners of the part that shows the world, clockwise from the top left.
    std::array<vec3, 4> corners() const {
        const auto way = [&](double x, double y) {
            return forward + right * ((x - cx) / focal) + up * ((cy - y) / (focal * squash));
        };
        return {way(left, top), way(left + wide, top), way(left + wide, top + high),
                way(left, top + high)};
    }
    /// Turns it to look `way` (a unit long), level from side to side.
    void look(const vec3& way) {
        forward = way;
        const double flat = std::hypot(way.x, way.y);
        if (flat < 1e-6)
            return;
        right = {way.y / flat, -way.x / flat, 0};
        up = {-way.z * way.x / flat, -way.z * way.y / flat, flat};
    }
};

/// How a ball of `radius` at a place is seen: all in the picture's units.
struct seen {
    bool in = false;     ///< some of it is in the part of the picture that shows the world
    bool behind = false; ///< it is not in front of the eye
    double x = 0, y = 0, radius = 0; ///< in the picture (where it is not behind)
    double distance = 0;             ///< from the eye, in units of the world
    double round = 0, above = 0;     ///< degrees to the right of the way it looks, and above it
};
inline seen see(const sight& from, const vec3& at, double radius) {
    seen out;
    const vec3 d = at - from.eye;
    const double r = dot(d, from.right), u = dot(d, from.up), f = dot(d, from.forward);
    out.distance = length(d);
    out.round = std::atan2(r, f) * 180 / std::numbers::pi;
    out.above = std::atan2(u, std::hypot(r, f)) * 180 / std::numbers::pi;
    const auto p = from.project(at);
    out.behind = !p;
    if (!p)
        return out;
    out.x = p->x, out.y = p->y;
    out.radius = radius * from.focal / p->depth;
    const double dx = out.x - std::clamp(out.x, from.left, from.left + from.wide),
                 dy = out.y - std::clamp(out.y, from.top, from.top + from.high);
    out.in = std::hypot(dx, dy) <= out.radius;
    return out;
}

inline constexpr plane from_above{0, 0}, from_side{-90, 90}, from_front{180, 90};

} // namespace starspeed::studio::layout
