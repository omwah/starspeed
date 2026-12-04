#include "games/common/flight/sky.h"

#include "core/rng.h"
#include "games/common/flight/projection.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <vector>

namespace starspeed::games::flight {

namespace {

/// A chance in [0, 1) from the generator.
double chance(core::rng& rng) {
    return static_cast<double>(rng.next15()) / 32768.0;
}

std::int16_t scaled(double v) {
    return static_cast<std::int16_t>(std::lround(v * sky::magnitude));
}

/// How far in front of `camera` the point (x, y, z) of the game's axes (z up) is, along the
/// camera's line of sight (the depth the projection divides by, in the units of the point).
std::int64_t depth_of(const matrix& camera, int x, int y, int z) {
    // (The projection takes the point as (x, z, y); the depth is its third column.)
    const std::int64_t sum =
        std::int64_t{x} * camera[2] + std::int64_t{z} * camera[5] + std::int64_t{y} * camera[8];
    return sum >> 15;
}

/// A star's brightness: most are dim and a few bright, each level about half as many as the one
/// below it, the brightest of all the plus's.
std::uint8_t level_of(core::rng& rng, int levels, int bright, bool& plus) {
    const double u = chance(rng) * 100.0;
    plus = u < bright;
    if (plus || levels <= 1)
        return static_cast<std::uint8_t>(std::max(0, levels - 1));
    // The levels below the top share the rest, each half the last (8 : 4 : 2 : 1 for five).
    const int below = levels - 1;
    const double rest = (u - bright) / (100.0 - bright);
    double edge = 0, weight = static_cast<double>(1 << (below - 1)), total = 0;
    for (int i = 0; i < below; ++i)
        total += static_cast<double>(1 << i);
    for (int level = 0; level < below; ++level) {
        edge += weight / total;
        if (rest < edge)
            return static_cast<std::uint8_t>(level);
        weight /= 2;
    }
    return static_cast<std::uint8_t>(below - 1);
}

} // namespace

void sky::scatter(const options& o) {
    stars_.clear();
    if (o.stars <= 0)
        return;
    core::msc_lcg rng(static_cast<std::uint32_t>(o.seed) * 2654435761u + 12345u);
    // (Warm the generator: the first outputs of a small seed are alike.)
    for (int i = 0; i < 8; ++i)
        rng.next15();
    const int levels = std::max(1, o.levels);
    const int on_band = o.stars * std::clamp(o.band, 0, 100) / 100;
    const int lattice = o.stars;
    constexpr double pi = std::numbers::pi, golden = pi * (3.0 - 2.2360679774997896);
    stars_.reserve(static_cast<std::size_t>(o.stars));
    // An even lattice over the sphere (a spiral of equal bands of height), each star moved by up
    // to a third of the gap between neighbours, so that no part of the sky is left bare and none
    // looks like a grid.
    const double gap = lattice > 0 ? std::sqrt(4.0 * pi / lattice) : 0.0;
    for (int i = 0; i < lattice; ++i) {
        const double up = (chance(rng) - 0.5) * 0.7, around = (chance(rng) - 0.5) * 0.7;
        const double z = std::clamp(1.0 - 2.0 * (i + 0.5 + up) / lattice, -1.0, 1.0);
        const double ring = std::sqrt(std::max(0.0, 1.0 - z * z));
        const double phi = i * golden + around * gap / std::max(0.25, ring);
        star s;
        s.x = scaled(ring * std::cos(phi)), s.y = scaled(ring * std::sin(phi)), s.z = scaled(z);
        s.level = level_of(rng, levels, o.bright, s.plus);
        stars_.push_back(s);
    }
    // The band: a great circle tilted across the sky, the stars lying within 15 degrees of it,
    // more of them near its middle.
    double nx = 0.35, ny = -0.25, nz = 0.9;
    const double n = std::sqrt(nx * nx + ny * ny + nz * nz);
    nx /= n, ny /= n, nz /= n;
    // Two axes across the circle's plane.
    double ex = -ny, ey = nx, ez = 0.0;
    const double en = std::sqrt(ex * ex + ey * ey);
    ex /= en, ey /= en;
    const double fx = ny * ez - nz * ey, fy = nz * ex - nx * ez, fz = nx * ey - ny * ex;
    for (int i = 0; i < on_band; ++i) {
        const double phi = chance(rng) * 2.0 * pi;
        const double rise = (chance(rng) + chance(rng) - 1.0) * (15.0 * pi / 180.0);
        const double c = std::cos(phi) * std::cos(rise), s2 = std::sin(phi) * std::cos(rise),
                     u = std::sin(rise);
        star s;
        s.x = scaled(c * ex + s2 * fx + u * nx);
        s.y = scaled(c * ey + s2 * fy + u * ny);
        s.z = scaled(c * ez + s2 * fz + u * nz);
        s.level = level_of(rng, levels, o.bright, s.plus);
        stars_.push_back(s);
    }
}

void sky::project(const matrix& camera, int focal, std::vector<mark>& out) const {
    // A star more than about 69 degrees off the line of sight is outside any picture this wide
    // (the picture plane shows 90 degrees across); it is left out before the divide.
    const std::int64_t least = std::int64_t{magnitude} * 36 / 100;
    for (const auto& s : stars_) {
        if (depth_of(camera, s.x, s.y, s.z) < least)
            continue;
        const auto p = project_point(camera, s.x, s.y, s.z, 0, 0, focal);
        if (!p.in_front)
            continue;
        out.push_back({p.x, p.y, s.level, s.plus});
    }
}

void dust::scatter(const options& o) {
    options_ = o;
    specks_.clear();
    move_[0] = move_[1] = move_[2] = 0;
    if (o.count <= 0)
        return;
    core::msc_lcg rng(static_cast<std::uint32_t>(o.seed) * 2246822519u + 777u);
    for (int i = 0; i < 8; ++i)
        rng.next15();
    const auto side = static_cast<std::int16_t>(std::clamp(2 * o.box, 2, 8192));
    specks_.reserve(static_cast<std::size_t>(o.count));
    const auto place = [&] {
        return static_cast<std::int16_t>(static_cast<int>(rng.below(side)) - o.box);
    };
    for (int i = 0; i < o.count; ++i) {
        point p;
        p.x = place(), p.y = place(), p.z = place();
        specks_.push_back(p);
    }
}

void dust::advance(int dx, int dy, int dz) {
    move_[0] = dx, move_[1] = dy, move_[2] = dz;
    const int box = options_.box, mask = 2 * box - 1;
    const auto wrap = [&](int v, bool& moved) {
        const int w = ((v + box) & mask) - box;
        moved = moved || w != v;
        return static_cast<std::int16_t>(w);
    };
    for (auto& p : specks_) {
        bool wrapped = false;
        p.x = wrap(p.x - dx, wrapped);
        p.y = wrap(p.y - dy, wrapped);
        p.z = wrap(p.z - dz, wrapped);
        p.wrapped = wrapped;
    }
}

void dust::project(const matrix& camera, int focal, std::vector<speck>& out) const {
    const int levels = std::max(1, options_.levels);
    const int near_squared = options_.near * options_.near;
    // A speck in front, within about 63 degrees of the line of sight (so that its picture
    // is a number that fits): depth over distance at least about 0.45.
    const auto ahead = [&](int x, int y, int z) {
        const auto depth = depth_of(camera, x, y, z);
        const std::int64_t r2 = std::int64_t{x} * x + std::int64_t{y} * y + std::int64_t{z} * z;
        return depth > 0 && depth * depth * 5 > r2;
    };
    for (const auto& p : specks_) {
        const std::int64_t r2 =
            std::int64_t{p.x} * p.x + std::int64_t{p.y} * p.y + std::int64_t{p.z} * p.z;
        if (r2 < near_squared || !ahead(p.x, p.y, p.z))
            continue;
        const auto here = project_point(camera, p.x, p.y, p.z, 0, 0, focal);
        if (!here.in_front)
            continue;
        speck s;
        s.x = s.tx = here.x, s.y = s.ty = here.y;
        const double distance = std::sqrt(static_cast<double>(r2));
        s.level = levels - 1 -
                  std::min(levels - 1, static_cast<int>(distance * levels / (1.5 * options_.box)));
        // The trail: where the speck was before the eye's last move, seen from where the eye is
        // now (so that turning does not smear it).
        if (options_.trail > 0 && !p.wrapped) {
            const int bx = p.x + move_[0], by = p.y + move_[1], bz = p.z + move_[2];
            if (ahead(bx, by, bz)) {
                const auto was = project_point(camera, static_cast<std::int16_t>(bx),
                                               static_cast<std::int16_t>(by),
                                               static_cast<std::int16_t>(bz), 0, 0, focal);
                if (was.in_front) {
                    int ox = (was.x - here.x) * options_.trail / 100,
                        oy = (was.y - here.y) * options_.trail / 100;
                    const int longest = std::max(std::abs(ox), std::abs(oy));
                    if (longest > longest_trail)
                        ox = ox * longest_trail / longest, oy = oy * longest_trail / longest;
                    s.tx = s.x + ox, s.ty = s.y + oy;
                }
            }
        }
        out.push_back(s);
    }
}

} // namespace starspeed::games::flight
