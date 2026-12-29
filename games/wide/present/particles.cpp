#include "games/wide/present/particles.h"

#include "games/wide/present/mesh_painter.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <numbers>
#include <utility>

namespace starspeed::games::present {

namespace {

using vec = particle_sources::vec;
using supply::particle_effect;

/// The most times as many particles as an effect gives that are ever drawn.
constexpr double most_density = 4;
/// The bursts kept at once: past it the oldest go.
constexpr std::size_t most_bursts = 64;
/// The runs kept of one emitter (from each place it began anew): past it the oldest goes.
constexpr int most_runs = 3;
/// How far (units a tick) from where it was last told of an emitter begins anew as one that has
/// always run there.
constexpr double far_away = 256;
/// The share of the particles kept, where some are left out, over which the last ones fade.
constexpr double fading_share = 0.2;
/// Fewer ticks a second than this are the frames of a fight, not the ticks of a scene.
constexpr int slow_ticks = 30;

std::uint32_t mixed(std::uint32_t h) {
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    return h ^ (h >> 16);
}

/// What each scattered number of a particle is for.
enum use : std::uint32_t { rank, moment_of, turn, lean, fast, large, gust, side, height };

vec scaled(const vec& v, double by) {
    return {v[0] * by, v[1] * by, v[2] * by};
}

vec sum(const vec& a, const vec& b) {
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}

vec cross(const vec& a, const vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

vec unit(const vec& v) {
    const double length = std::hypot(v[0], v[1], v[2]);
    return length > 0 ? scaled(v, 1 / length) : vec{0, 0, 0};
}

} // namespace

std::uint32_t scatter_number(std::string_view name) {
    std::uint32_t h = 2166136261u;
    for (const char c : name)
        h = (h ^ static_cast<std::uint8_t>(c)) * 16777619u;
    return mixed(h);
}

double scattered(std::uint32_t number, std::int64_t k, std::uint32_t use) {
    const auto h = mixed(number + 0x9E3779B9u * use) ^
                   mixed(static_cast<std::uint32_t>(static_cast<std::uint64_t>(k)) + 0x632BE5ABu);
    return mixed(h) / 4294967296.0;
}

namespace {

/// Where on its nozzle the particle `k` leaves, as parts of the way from the middle to the edge
/// (-1 to 1): as many on each part of the nozzle.
std::array<double, 2> place_on_nozzle(std::uint32_t number, std::int64_t k, bool square) {
    const double a = scattered(number, k, side), b = scattered(number, k, height);
    if (square)
        return {2 * a - 1, 2 * b - 1};
    const double out = std::sqrt(a), about = 2 * std::numbers::pi * b;
    return {out * std::cos(about), out * std::sin(about)};
}

} // namespace

std::array<std::array<double, 3>, 2> nozzle_edges(const supply::model_emitter& e) {
    if (e.nozzle[0] <= 0)
        return {};
    // (Level on the model; where it faces straight up or down, from the model's left to right.)
    const auto facing = unit({e.facing[0], e.facing[1], e.facing[2]});
    auto across = unit(cross(facing, {0, 0, 1}));
    if (across == vec{})
        across = {1, 0, 0};
    return {scaled(across, e.nozzle[0]), scaled(cross(across, facing), e.nozzle[1])};
}

double strength_at(const particle_effect& e, double through) {
    const double in = e.fade[0] / 100.0, out = e.fade[1] / 100.0;
    double shown = 1;
    if (in > 0)
        shown = std::clamp(through / in, 0.0, 1.0);
    if (out > 0)
        shown = std::min(shown, std::clamp((1 - through) / out, 0.0, 1.0));
    return shown;
}

std::array<std::uint8_t, 4> colour_at(const particle_effect& e, double through) {
    const auto& c = e.colours[std::min(
        e.colours.size() - 1,
        static_cast<std::size_t>(through * static_cast<double>(e.colours.size())))];
    return {c[0], c[1], c[2],
            static_cast<std::uint8_t>(255 * strength_at(e, through) * e.strength / 100 + 0.5)};
}

namespace {

/// A particle as it left: from where, with what velocity of its emitter's, and which way.
struct birth {
    std::uint32_t number = 0;
    std::int64_t k = 0;
    vec from{}, going{}, facing{};
    double age = 0;  ///< seconds
    double rank = 0; ///< 0 to 1
    bool steady = true;
};

view_particle flown(const particle_effect& e, const birth& b, const vec& eye) {
    // The way it left: up to `spread` from the emitter's, as many in each part of that cap.
    const auto ahead = unit(b.facing);
    const auto across = unit(cross(ahead, std::abs(ahead[2]) < 0.9 ? vec{0, 0, 1} : vec{1, 0, 0}));
    const auto up = cross(across, ahead);
    const double most = 1 - std::cos(e.spread * std::numbers::pi / 180);
    const double cosine = 1 - most * scattered(b.number, b.k, lean);
    const double sine = std::sqrt(std::max(0.0, 1 - cosine * cosine));
    const double about = 2 * std::numbers::pi * scattered(b.number, b.k, turn);
    const auto way = sum(scaled(ahead, cosine), sum(scaled(across, sine * std::cos(about)),
                                                    scaled(up, sine * std::sin(about))));
    const double speed = e.speed[0] + (e.speed[1] - e.speed[0]) * scattered(b.number, b.k, fast);
    const auto at = sum(b.from, scaled(sum(b.going, scaled(way, speed)), b.age));
    // (A streak's tail lies where it came from, and never behind where it left.)
    const auto tail = sum(at, scaled(way, -std::min<double>(e.length, speed * b.age)));
    // From the eye, in the painters' axes: the world's z up is their y, and its y their -z.
    const auto seen = [&eye](const vec& v) {
        return vec{v[0] - eye[0], v[2] - eye[2], -(v[1] - eye[1])};
    };
    const double through = std::clamp(b.age / e.life, 0.0, 1.0);
    view_particle out;
    out.at = seen(at);
    out.tail = e.form == particle_effect::shape::streak ? seen(tail) : out.at;
    out.radius = static_cast<float>((e.size[0] + (e.size[1] - e.size[0]) * through) *
                                    (0.75 + 0.5 * scattered(b.number, b.k, large)));
    out.shape = e.form == particle_effect::shape::streak ? render::particle_shape::streak
                : e.form == particle_effect::shape::puff ? render::particle_shape::puff
                                                         : render::particle_shape::dot;
    out.rgba = colour_at(e, through);
    out.steady = b.steady;
    out.rank = static_cast<float>(b.rank);
    return out;
}

} // namespace

void particle_sources::note(std::string_view name, const std::string& effect, std::int64_t tick,
                            const moment& now, bool jumped, int body) {
    const auto kind = effects_->find(effect);
    if (kind == effects_->end() || kind->second.rate <= 0 || kind->second.colours.empty())
        return;
    const auto number = scatter_number(name);
    // (Its runs, the oldest first: the last is the one that goes on.)
    const auto its_own = [&](const track& t) {
        return t.number == number && t.effect == &kind->second;
    };
    const auto last = std::find_if(tracks_.rbegin(), tracks_.rend(), its_own);
    const bool begun = last != tracks_.rend();
    const std::int64_t gone = begun ? std::max<std::int64_t>(1, tick - last->last()) : 0;
    const vec was = begun ? last->moments.back().at : vec{};
    const bool close_by =
        begun && std::hypot(now.at[0] - was[0], now.at[1] - was[1], now.at[2] - was[2]) <=
                     far_away * static_cast<double>(gone);
    // (The next tick, or after a while hidden, in which it went on and gave nothing off.)
    if (!jumped && begun && last->last() < tick &&
        (gone == 1 || (close_by && static_cast<double>(gone) <
                                   static_cast<double>(kind->second.life) * ticks_))) {
        for (std::int64_t k = 1; k < gone; ++k) {
            const double part = static_cast<double>(k) / static_cast<double>(gone);
            auto between = now;
            between.at = sum(scaled(was, 1 - part), scaled(now.at, part)), between.level = 0;
            last->moments.push_back(between);
        }
        last->moments.push_back(now);
        last->strongest = std::max(last->strongest, now.level);
        return;
    }
    auto since = std::numeric_limits<std::int64_t>::min();
    if (close_by)
        since = last->moments.size() < 2 ? last->since : last->last();
    begin_track(number, kind->second, tick, now, since, body);
}

void particle_sources::begin(std::string_view name, const std::string& effect, std::int64_t tick,
                             const moment& now, int body) {
    const auto kind = effects_->find(effect);
    if (kind == effects_->end() || kind->second.rate <= 0 || kind->second.colours.empty())
        return;
    begin_track(scatter_number(name), kind->second, tick, now, tick, body);
}

void particle_sources::begin_track(std::uint32_t number, const particle_effect& effect,
                                   std::int64_t tick, const moment& now, std::int64_t since,
                                   int body) {
    const auto its_own = [&](const track& t) { return t.number == number && t.effect == &effect; };
    if (const auto last = std::find_if(tracks_.rbegin(), tracks_.rend(), its_own);
        last != tracks_.rend()) {
        // (One told of at one tick alone gave nothing off: how it went is not known.)
        if (last->moments.size() < 2)
            tracks_.erase(std::next(last).base());
        else if (std::ranges::count_if(tracks_, its_own) >= most_runs)
            tracks_.erase(std::ranges::find_if(tracks_, its_own));
    }
    tracks_.push_back({number, &effect, tick, since, now.level, body, {now}});
}

void particle_sources::burst(const std::string& effect, std::int64_t tick, const moment& from,
                             const vec& going) {
    const auto kind = effects_->find(effect);
    if (kind == effects_->end() || kind->second.burst <= 0 || kind->second.colours.empty())
        return;
    if (bursts_.size() >= most_bursts)
        bursts_.erase(bursts_.begin());
    bursts_.push_back({mixed(++bursts_made_), &kind->second, tick, from, going});
}

void particle_sources::forget_before(std::int64_t tick) {
    const auto lasts = [this](const particle_effect& e) {
        return static_cast<std::int64_t>(std::ceil(static_cast<double>(e.life) * ticks_)) + 2;
    };
    std::erase_if(tracks_, [&](const track& t) { return t.last() < tick - lasts(*t.effect); });
    // (Shortened only by moments older than any particle, and than those its velocity is read from:
    // so what is drawn does not depend on when this was called.)
    for (auto& t : tracks_)
        while (t.moments.size() > 8 && t.first < tick - lasts(*t.effect) - 8) {
            t.moments.pop_front();
            ++t.first;
        }
    std::erase_if(bursts_,
                  [&](const burst_let_off& b) { return b.tick < tick - lasts(*b.effect); });
}

void particle_sources::steady_at(const track& t, double now, const vec& eye, double density,
                                 std::vector<view_particle>& out) const {
    const auto& e = *t.effect;
    // Particles might leave every `apart` ticks, `most_density` times as many as the effect gives:
    // each does where its own scattered number is under the share asked for at the moment it left.
    const double apart = ticks_ / (static_cast<double>(e.rate) * most_density);
    const double lasts = static_cast<double>(e.life) * ticks_;
    const auto count = static_cast<std::int64_t>(t.moments.size());
    const auto going_at = [&](std::int64_t i) {
        // (Over a few ticks: a place in whole parts of a unit goes unevenly from one to the next.
        // Where the ticks are few a second, one will do, and a turn is followed.)
        const auto from = std::max<std::int64_t>(0, i - (ticks_ < slow_ticks ? 1 : 4));
        const auto to = std::max<std::int64_t>(i, std::min<std::int64_t>(1, count - 1));
        if (to == from)
            return vec{};
        const auto &a = t.moments[static_cast<std::size_t>(from)].at,
                   &b = t.moments[static_cast<std::size_t>(to)].at;
        return scaled(vec{b[0] - a[0], b[1] - a[1], b[2] - a[2]},
                      static_cast<double>(ticks_) / static_cast<double>(to - from));
    };
    const auto first = static_cast<std::int64_t>(std::floor((now - lasts) / apart)) - 1;
    const auto last = static_cast<std::int64_t>(std::floor(now / apart));
    for (auto k = first; k <= last; ++k) {
        const double left = (static_cast<double>(k) + scattered(t.number, k, moment_of)) * apart;
        if (left > now || now - left >= lasts)
            continue;
        // (Told first, being quickly told: few of them are drawn.)
        const double own = scattered(t.number, k, rank);
        if (own >= std::min(density, most_density) * t.strongest / 100 / most_density ||
            left < static_cast<double>(t.since))
            continue;
        if (e.gusts > 0 &&
            scattered(t.number, static_cast<std::int64_t>(std::floor(left * e.gusts / ticks_)),
                      gust) >= 1.0 / 3)
            continue;
        const double since = left - static_cast<double>(t.first);
        // (It had ended, or has not been told of yet; or how it went before it began is not known,
        // which its second moment tells.)
        if (since > static_cast<double>(count - 1) || (since < 0 && count < 2))
            continue;
        const auto i = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor(since)));
        const auto& a = t.moments[static_cast<std::size_t>(i)];
        const auto& b = t.moments[static_cast<std::size_t>(std::min(i + 1, count - 1))];
        // (Before the first moment: as it was then, going as it did from there.)
        const double part = since < 0 ? 0 : since - static_cast<double>(i);
        const double level =
            std::lerp(static_cast<double>(a.level), static_cast<double>(b.level), part);
        const double share = std::min(density, most_density) * level / 100 / most_density;
        if (own >= share)
            continue;
        birth p;
        p.number = t.number;
        p.k = k;
        p.going = going_at(i);
        p.from = since < 0 ? sum(a.at, scaled(p.going, since / ticks_))
                           : sum(scaled(a.at, 1 - part), scaled(b.at, part));
        p.facing = sum(scaled(a.facing, 1 - part), scaled(b.facing, part));
        // (From a place of its own on the nozzle.)
        if (a.across != vec{} || a.up != vec{}) {
            const auto [right, over] = place_on_nozzle(t.number, k, a.square);
            const auto edge = [&](const vec& from, const vec& to, double by) {
                return scaled(sum(scaled(from, 1 - part), scaled(to, part)), by);
            };
            p.from = sum(p.from, sum(edge(a.across, b.across, right), edge(a.up, b.up, over)));
        }
        p.age = (now - left) / ticks_;
        p.rank = own / share;
        out.push_back(flown(e, p, eye));
    }
}

std::vector<view_particle> particle_sources::at(double now, const vec& eye, double density,
                                                int most, int without) const {
    std::vector<view_particle> out;
    if (density <= 0 || most <= 0)
        return out;
    // How many there may be, if each gives all it can: past `most` each gives fewer, the bursts
    // up to three quarters of them.
    density = std::min(density, most_density);
    double steady = 0, in_bursts = 0;
    const auto left_out = [without](const track& t) { return without >= 0 && t.body == without; };
    for (const auto& t : tracks_) {
        if (left_out(t))
            continue;
        const double lasts = static_cast<double>(t.effect->life) * ticks_;
        const double over = std::min(now, static_cast<double>(t.last())) -
                            std::max(now - lasts, static_cast<double>(t.since));
        if (over > 0)
            steady += t.effect->rate * density * t.strongest / 100 * over / ticks_;
    }
    for (const auto& b : bursts_)
        if (now - static_cast<double>(b.tick) < static_cast<double>(b.effect->life) * ticks_ + 2)
            in_bursts += b.effect->burst * density * b.from.level / 100;
    const double of_bursts = std::min(in_bursts, std::max(0.75 * most, most - steady));
    const double burst_density = in_bursts > 0 ? density * of_bursts / in_bursts : 0;
    if (steady > most - of_bursts)
        density *= (most - of_bursts) / steady;
    for (const auto& t : tracks_)
        if (!left_out(t))
            steady_at(t, now, eye, density, out);
    const double leaving = ticks_ < slow_ticks ? 0.5 : 2;
    for (const auto& b : bursts_) {
        const auto& e = *b.effect;
        const double share = burst_density * static_cast<double>(b.from.level) / 100 / most_density;
        const auto count = static_cast<std::int64_t>(e.burst * most_density);
        for (std::int64_t k = 0; k < count; ++k) {
            const double own = scattered(b.number, k, rank);
            // (They leave over two ticks, or half a frame, so that they do not fly as one shell.)
            const double left =
                static_cast<double>(b.tick) + leaving * scattered(b.number, k, moment_of);
            birth p{b.number,
                    k,
                    b.from.at,
                    b.going,
                    b.from.facing,
                    (now - left) / ticks_,
                    share > 0 ? own / share : 1,
                    false};
            if (own < share && p.age >= 0 && p.age < e.life)
                out.push_back(flown(e, p, eye));
        }
    }
    return out;
}

std::vector<render::gpu_particle> particle_marks(const view3d& view, const paint_target& target,
                                                 int most) {
    std::vector<render::gpu_particle> out;
    if (view.particles.empty() || most <= 0 || target.width <= 0 || target.height <= 0)
        return out;
    draw_object whole;
    whole.real_orientation = space3d::real_mat3{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    const auto place = place_mesh(view, whole, target.width, target.height, target.per_unit);
    // (Its depth kept is the nearest over its own: see `mesh_placement::clip`.)
    const double nearest = place.clip[14];
    const double across = std::hypot(place.axes[0][0], place.axes[1][0], place.axes[2][0]) *
                          place.focal * place.per_unit;
    // One larger than this has begun to fade, being right at the eye; at twice it, it is gone.
    const double large = std::max(4.0, target.height / 14.0);
    const auto on_picture = [&place, nearest](const std::array<double, 3>& at) {
        const auto camera = place.camera_of(
            {static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2])});
        return camera[2] < nearest ? std::optional<std::array<double, 3>>()
                                   : place.on_picture(camera);
    };
    struct candidate {
        render::gpu_particle mark;
        bool steady;
        float rank;
    };
    std::vector<candidate> seen;
    seen.reserve(view.particles.size());
    for (const auto& p : view.particles) {
        const auto head = on_picture(p.at);
        const auto tail = p.tail == p.at ? head : on_picture(p.tail);
        if (!head || !tail)
            continue;
        double radius = p.radius * across / (*head)[2];
        double strength = std::clamp(2 - radius / large, 0.0, 1.0);
        if (radius < 0.5)
            strength *= radius / 0.5, radius = 0.5;
        const double shown = p.rgba[3] * strength;
        const double left = std::min((*head)[0], (*tail)[0]) - radius,
                     right = std::max((*head)[0], (*tail)[0]) + radius,
                     top = std::min((*head)[1], (*tail)[1]) - radius,
                     bottom = std::max((*head)[1], (*tail)[1]) + radius;
        // (One whose tail is right at the eye would lie over the whole picture.)
        if (shown < 1 || right < 0 || bottom < 0 || left > target.width || top > target.height ||
            right - left > target.width || bottom - top > target.height)
            continue;
        candidate c{{}, p.steady, p.rank};
        c.mark.from = {static_cast<float>((*head)[0]), static_cast<float>((*head)[1])};
        c.mark.to = {static_cast<float>((*tail)[0]), static_cast<float>((*tail)[1])};
        c.mark.radius = static_cast<float>(radius);
        c.mark.depth = static_cast<float>(nearest / (*head)[2]);
        c.mark.rgba = p.rgba;
        c.mark.rgba[3] = static_cast<std::uint8_t>(shown);
        c.mark.shape = p.shape;
        seen.push_back(c);
    }
    // Those that go first stand last.
    std::ranges::stable_sort(seen, [](const candidate& a, const candidate& b) {
        return a.steady != b.steady ? b.steady : a.rank < b.rank;
    });
    const double room = 0.75 * target.width * target.height * std::min(1.0, most / 1000.0);
    double covered = 0;
    std::size_t kept = 0;
    for (; kept < seen.size() && kept < static_cast<std::size_t>(most); ++kept) {
        const auto& m = seen[kept].mark;
        covered +=
            (2 * m.radius + std::hypot(m.to[0] - m.from[0], m.to[1] - m.from[1])) * 2 * m.radius;
        if (covered > room)
            break;
    }
    if (kept < seen.size()) {
        seen.resize(kept);
        const auto fading = static_cast<double>(kept) * fading_share;
        for (std::size_t i = 0; i < kept; ++i) {
            auto& a = seen[i].mark.rgba[3];
            a = static_cast<std::uint8_t>(
                a * std::min(1.0, (static_cast<double>(kept - i)) / std::max(1.0, fading)));
        }
    }
    std::ranges::stable_sort(seen, std::less<>{}, [](const candidate& c) { return c.mark.depth; });
    out.reserve(seen.size());
    for (const auto& c : seen)
        out.push_back(c.mark);
    return out;
}

} // namespace starspeed::games::present
