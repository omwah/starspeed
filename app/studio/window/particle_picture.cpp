#include "studio/window/particle_picture.h"

#include "engine/render/particles.h"
#include "games/wide/present/particles.h"
#include "games/wide/room/room_particles.h"

#include <algorithm>
#include <cmath>

namespace starspeed::studio {

namespace {

namespace rooms = games::room;
namespace present = games::present;
using games::supply::particle_effect;

constexpr int ticks_a_second = 70;
constexpr const char* its_name = "shown";
/// About how far the particles go in the show's own units, and the space they do it in.
constexpr double wanted_reach = 3000;
constexpr int middle = 16000;
/// How long nothing leaves between one burst and the next, in ticks.
constexpr double between_bursts = 25;
/// The moments looked at to see how far the particles come.
constexpr int moments = 48;
constexpr std::array<std::uint8_t, 3> ground{0x0b, 0x0d, 0x14};

/// The way the emitter shown faces, across and down: along the picture, and what falls or rises
/// goes the way it does.
std::array<int, 2> way_of(const particle_effect& kind) {
    return kind.fall > 0 ? std::array{0, 1} : kind.in_air() ? std::array{0, -1} : std::array{1, 0};
}

} // namespace

particle_show::particle_show(const particle_effect& kind) {
    particle_effect scaled = kind;
    const double life = std::max(kind.life, 0.05f);
    const double flown =
        kind.drag > 0 ? (1 - std::exp(-static_cast<double>(kind.drag) * life)) / kind.drag : life;
    // (Falling through air, a particle comes to a steady speed.)
    const double fallen = std::abs(static_cast<double>(kind.fall)) *
                          (kind.drag * life > 1e-3 ? (life - flown) / kind.drag : life * life / 2);
    const double reach = kind.speed[1] * flown + fallen + 2 * static_cast<double>(kind.sway) +
                         kind.length + 2 * std::max(kind.size[0], kind.size[1]);
    const auto times = static_cast<float>(wanted_reach / std::max(reach, 1e-3));
    for (float* const one : {&scaled.size[0], &scaled.size[1], &scaled.length, &scaled.speed[0],
                             &scaled.speed[1], &scaled.fall, &scaled.sway})
        *one *= times;
    kinds_.emplace(its_name, scaled);
    lasts_ = life * ticks_a_second;

    // (Some lives long, or as long as three of them take to leave where they are rare. What is
    // shown of a still picture is the moment of these with the most of them.)
    const double span = std::max(
        lasts_ * 4, kind.rate > 0 ? 3 * ticks_a_second / static_cast<double>(kind.rate) : 0);
    seen_ = {0, 0, 0, 0}; // (the place they leave from, which is always seen)
    std::size_t most = 0;
    for (int i = 0; i < moments; ++i) {
        const auto tick = static_cast<std::int64_t>(span * (i + 1) / moments);
        const auto specks = at(tick);
        // (One of a burst is best seen on its way.)
        if (specks.size() > most ||
            (kind.rate <= 0 && specks.size() == most && static_cast<double>(tick) < lasts_ * .45)) {
            most = specks.size();
            still_ = tick;
        }
        for (const auto& one : specks)
            for (const auto& end : {one.head, one.tail}) {
                seen_[0] = std::min(seen_[0], end[0] - one.radius);
                seen_[1] = std::min(seen_[1], end[1] - one.radius);
                seen_[2] = std::max(seen_[2], end[0] + one.radius);
                seen_[3] = std::max(seen_[3], end[1] + one.radius);
            }
    }
}

std::vector<particle_show::speck> particle_show::at(std::int64_t tick) const {
    std::vector<speck> out;
    const auto& kind = kinds_.at(its_name);
    if (kind.rate > 0) {
        rooms::emitter_record from;
        from.id = its_name;
        from.effect = its_name;
        from.x = from.y = middle;
        from.facing = way_of(kind);
        const std::array emitters{from};
        for (const auto& group : rooms::groups_of(emitters, kinds_, {2 * middle, 2 * middle}))
            for (const auto& mark : rooms::marks_of(group, kinds_, tick, ticks_a_second, 1, 1)) {
                speck one;
                for (std::size_t c = 0; c < 2; ++c) {
                    const double off = (c == 0 ? group.reach.x : group.reach.y) - middle;
                    one.head[c] = mark.from[c] + off;
                    one.tail[c] = mark.to[c] + off;
                }
                one.radius = mark.radius;
                one.rgba = mark.rgba;
                out.push_back(one);
            }
    }
    if (kind.burst > 0) {
        // (Again and again, each burst when the last is over; seen from the side.)
        const double again = std::ceil(lasts_ + between_bursts);
        const double now = std::fmod(static_cast<double>(tick), again);
        present::particle_sources sources(kinds_, ticks_a_second);
        sources.burst(its_name, 0, {{0, 0, 0}, {1, 0, 0}, 100}, {0, 0, 0});
        for (const auto& particle : sources.at(now, {0, 0, 0}, 1))
            out.push_back({{particle.at[0], -particle.at[2]},
                           {particle.tail[0], -particle.tail[2]},
                           particle.radius,
                           particle.rgba});
    }
    return out;
}

content::image particle_show::picture(std::int64_t tick, int width, int height) const {
    content::image out{width, height, content::pixel_format::rgba8, {}, {}};
    const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<std::uint8_t> painted(pixels * 4);
    const auto& kind = kinds_.at(its_name);
    // (A small one is still to be seen here, and in a picture that is made smaller yet.)
    const double least = std::max(height / (tick < 0 ? 40.0 : 64.0), .7);
    if (tick < 0)
        tick = still_;
    const double wide = std::max(seen_[2] - seen_[0], 1.0),
                 tall = std::max(seen_[3] - seen_[1], 1.0);
    const double scale = .9 * std::min(width / wide, height / tall);
    const double left = width / 2.0 - (seen_[0] + seen_[2]) / 2 * scale,
                 top = height / 2.0 - (seen_[1] + seen_[3]) / 2 * scale;
    std::vector<render::gpu_particle> marks;
    for (const auto& one : at(tick)) {
        render::gpu_particle mark;
        mark.from = {static_cast<float>(left + one.head[0] * scale),
                     static_cast<float>(top + one.head[1] * scale)};
        mark.to = {static_cast<float>(left + one.tail[0] * scale),
                   static_cast<float>(top + one.tail[1] * scale)};
        mark.radius = static_cast<float>(std::max(one.radius * scale, least));
        mark.rgba = one.rgba;
        using shape = particle_effect::shape;
        mark.shape = kind.form == shape::streak ? render::particle_shape::streak
                     : kind.form == shape::puff ? render::particle_shape::puff
                                                : render::particle_shape::dot;
        marks.push_back(mark);
    }
    render::paint_particles(marks, {0, 0, width, height}, {}, painted.data(), width, height);
    out.pixels.resize(pixels * 4);
    for (std::size_t i = 0; i < pixels; ++i) {
        const int behind = 255 - painted[i * 4 + 3];
        for (std::size_t k = 0; k < 3; ++k)
            out.pixels[i * 4 + k] = static_cast<std::uint8_t>(
                std::min(255, painted[i * 4 + k] + ground[k] * behind / 255));
        out.pixels[i * 4 + 3] = 255;
    }
    return out;
}

} // namespace starspeed::studio
