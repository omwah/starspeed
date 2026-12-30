#include "games/wide/screens/burst_effects.h"

#include "games/common/flight/projection.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/screens/effect_brush.h"

#include <algorithm>
#include <cstddef>

namespace starspeed::games::screens {

namespace {

using effect::brush;
using effect::scatter;

/// Sixty-four ways out from a point, evenly over the sphere, 1024 to the unit (the world's axes).
constexpr std::array<std::array<int, 3>, 64> ways{{
    {180, 0, 1008},    {-228, 209, 976},   {35, -395, 944},    {283, 370, 912},
    {-516, -91, 880},  {484, -308, 848},   {-161, 597, 816},   {-304, -585, 784},
    {653, 238, 752},   {-673, 278, 720},   {321, -687, 688},   {235, 750, 656},
    {-702, -407, 624}, {816, -179, 592},   {-493, 701, 560},   {-113, -870, 528},
    {685, 577, 496},   {-912, 38, 464},    {658, -655, 432},   {-44, 942, 400},
    {-612, -734, 368}, {959, 129, 336},    {-803, 558, 304},   {217, -963, 272},
    {495, 864, 240},   {-955, -305, 208},  {916, -423, 176},   {-391, 935, 144},
    {-344, -958, 112}, {904, 475, 80},     {-989, 261, 48},    {554, -861, 16},
    {173, 1009, -16},  {-809, -626, -48},  {1017, -84, -80},   {-691, 747, -112},
    {5, -1014, -144},  {678, 747, -176},   {-998, -93, -208},  {793, -602, -240},
    {-177, 971, -272}, {-521, -828, -304}, {933, 256, -336},   {-850, 436, -368},
    {328, -884, -400}, {350, 860, -432},   {-825, -391, -464}, {856, -264, -496},
    {-444, 757, -528}, {-180, -838, -560}, {681, 484, -592},   {-806, 100, -624},
    {510, -599, -656}, {28, 758, -688},    {-511, -519, -720}, {694, 35, -752},
    {-508, 420, -784}, {85, -613, -816},   {326, 473, -848},   {-510, -117, -880},
    {405, -230, -912}, {-122, 377, -944},  {-129, -282, -976}, {166, 70, -1008},
}};

/// The sine of an angle of 1024 to the turn, 1024 to the unit (within a five-hundredth: it only
/// places strokes round a ring).
constexpr int sine(int angle) {
    angle &= 1023;
    const int half = angle & 511;
    const int p = half * (512 - half);
    const int s = 4096 * p / (327680 - p);
    return angle < 512 ? s : -s;
}
constexpr int cosine(int angle) {
    return sine(angle + 256);
}

/// The order in which the sixteen pixels of a square of four fill up.
constexpr std::array<int, 16> fill_order{0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

/// A glow of `radius` pixels round (cx, cy): the first colour solid over the middle half, the
/// others in rings round it that thin toward the rim.
void glow(brush& draw, const space3d::view_window& window, int cx, int cy, int radius,
          const std::vector<int>& colours) {
    const int n = static_cast<int>(colours.size());
    if (n == 0)
        return;
    if (radius <= 1) {
        draw.dot(cx, cy, colours[0]);
        if (radius == 1 && n > 1) {
            draw.dot(cx + 1, cy, colours[1]);
            draw.dot(cx - 1, cy, colours[1]);
            draw.dot(cx, cy + 1, colours[1]);
            draw.dot(cx, cy - 1, colours[1]);
        }
        return;
    }
    const std::int64_t r2 = std::int64_t{radius} * radius;
    const int y0 = std::max(window.top, cy - radius), y1 = std::min(window.bottom, cy + radius);
    const int x0 = std::max(window.left, cx - radius), x1 = std::min(window.right, cx + radius);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const std::int64_t d2 =
                std::int64_t{x - cx} * (x - cx) + std::int64_t{y - cy} * (y - cy);
            if (d2 > r2)
                continue;
            // (Sixteen rings of equal area; the middle eight, seven tenths of the way out, are
            // the core.)
            const int ring = static_cast<int>(d2 * 16 / (r2 + 1));
            if (ring < 8) {
                draw.dot(x, y, colours[0]);
                continue;
            }
            const int thick = 15 - (ring - 8) * 13 / 7;
            if (fill_order[static_cast<std::size_t>((x & 3) + 4 * (y & 3))] < thick)
                draw.dot(x, y,
                         colours[static_cast<std::size_t>(
                             n == 1 ? 0 : std::min(n - 1, 1 + (ring - 8) * (n - 1) / 8))]);
        }
}

/// The entry of `colours` for `step` of `steps`, the first at the start.
int colour_at(const std::vector<int>& colours, int step, int steps) {
    const int n = static_cast<int>(colours.size());
    return colours[static_cast<std::size_t>(std::clamp(step * n / std::max(1, steps), 0, n - 1))];
}

} // namespace

void burst_effects::clear() {
    items_.clear();
    known_.clear();
}

void burst_effects::step(const std::vector<blast>& blasts) {
    const bool given = effects_ && effects_->given && !effects_->destroyed.empty();
    for (auto& it : items_) {
        for (std::size_t k = 0; k < 3; ++k)
            it.where[k] += it.velocity[k];
        ++it.age;
    }
    if (given)
        std::erase_if(items_,
                      [&](const item& it) { return it.age >= effects_->destroyed[it.look].life; });
    else
        items_.clear();
    std::vector<std::pair<int, int>> now;
    now.reserve(blasts.size());
    for (const auto& b : blasts) {
        now.emplace_back(b.index, b.timer);
        const auto before = std::find_if(known_.begin(), known_.end(),
                                         [&](const auto& k) { return k.first == b.index; });
        // (A blast counts down: one with more left than the frame before is another in its place.)
        if (before != known_.end() && b.timer <= before->second)
            continue;
        const auto* const look = given ? effects_->burst_for(b.radius) : nullptr;
        if (!look)
            continue;
        item it;
        it.look = static_cast<std::size_t>(look - effects_->destroyed.data());
        for (std::size_t k = 0; k < 3; ++k)
            it.where[k] = b.at[k];
        it.velocity = b.velocity;
        it.radius = b.radius;
        it.seed = scatter(++made_, static_cast<unsigned>(b.index));
        if (items_.size() >= 32)
            items_.erase(items_.begin());
        items_.push_back(it);
    }
    known_ = std::move(now);
}

void burst_effects::draw(render::renderer& r, const std::array<std::int32_t, 3>& eye_at,
                         const flight::matrix& camera, const space3d::view_window& window,
                         bool square_pixels, const std::array<std::int32_t, 9>* body_axes,
                         bool in_particles, hull_cover* hulls) const {
    if (!effects_ || !effects_->given || items_.empty())
        return;
    effect::behind(r, window, hulls, [&](brush& draw) {
        paint(draw, eye_at, camera, window, square_pixels, body_axes, in_particles);
    });
}

void burst_effects::paint(brush& draw, const std::array<std::int32_t, 3>& eye_at,
                          const flight::matrix& camera, const space3d::view_window& window,
                          bool square_pixels, const std::array<std::int32_t, 9>* body_axes,
                          bool in_particles) const {
    const int across = window.right - window.left + 1;
    struct seen {
        int x = 0, y = 0;
        std::int64_t ahead = 1;
        bool ok = false;
        flight::fine_point fine{}; ///< where it is finer than a unit, for a GPU
    };
    // Where a place (fine units from the eye) shows, and how far ahead it is in units.
    const auto see = [&](const std::array<std::int64_t, 3>& from_eye) {
        std::array<std::int32_t, 3> d{};
        for (std::size_t k = 0; k < 3; ++k)
            d[k] = static_cast<std::int32_t>(
                std::clamp<std::int64_t>(from_eye[k] >> 8, -(1 << 30), 1 << 30));
        const auto p = flight::project_point_wide(camera, d[0], d[1], d[2], window.centre_x,
                                                  window.centre_y, window.focal, square_pixels);
        seen s;
        s.x = p.x, s.y = p.y;
        s.ahead =
            std::max<std::int64_t>(1, flight::camera_vector(camera, d[0], d[1], d[2]).ahead >> 16);
        // (Far off the window's side nothing of it is seen.)
        s.ok = p.in_front && s.x > window.left - 2 * across && s.x < window.right + 2 * across &&
               s.y > window.top - 2 * across && s.y < window.bottom + 2 * across;
        if (s.ok)
            s.fine = flight::project_point_fine(camera, from_eye[0], from_eye[1], from_eye[2],
                                                window.focal, square_pixels);
        return s;
    };
    // (What is drawn about a place is drawn by a GPU at its finer place; and it is hidden by what
    // is nearer than the place, or than `before` units before it.)
    const auto about = [&](const seen& s, std::int64_t before = 0) {
        draw.at_depth(s.ahead - before);
        if (s.fine.in_front)
            draw.shift_to(s.fine.x, s.fine.y, s.x, s.y, window.centre_x, window.centre_y);
        else
            draw.shift_x = draw.shift_y = 0;
    };
    const auto pixels = [&](std::int64_t units, std::int64_t ahead) {
        return static_cast<int>(
            std::clamp<std::int64_t>(units * (window.focal / 2) / ahead, 0, 4 * across));
    };
    for (const auto& it : items_) {
        const auto& look = effects_->destroyed[it.look];
        const bool drawn_out = !in_particles || look.particles.empty(); ///< its dots and lines
        std::array<std::int64_t, 3> where = it.where;
        if (body_axes) {
            const auto world = combat::wide::rotate(*body_axes, {where[0], where[1], where[2]});
            where = {world.x, world.y, world.z};
        }
        std::array<std::int64_t, 3> middle{};
        for (std::size_t k = 0; k < 3; ++k)
            middle[k] = where[k] - eye_at[k];
        const auto mid = see(middle);
        if (!mid.ok)
            continue;
        // A length given in thousandths of the body's radius, in units.
        const auto part = [&](int per_mille) { return std::int64_t{it.radius} * per_mille / 1000; };
        // (A burst laid out about a body is of a hull that is still drawn while it breaks up: its
        // flashes are on that hull, not inside it.)
        const std::int64_t before = body_axes ? it.radius : 0;
        // A piece that left the middle along `way` at `speed` (fine units a frame), `frames` on,
        // having begun `out` thousandths of the radius from the middle.
        const auto flown = [&](const std::array<int, 3>& way, std::int64_t speed, int frames,
                               int out) {
            auto at = middle;
            const std::int64_t far = part(out) * 256 + speed * frames;
            for (std::size_t k = 0; k < 3; ++k)
                at[k] += way[k] * far / 1024;
            return at;
        };
        const auto way_of = [&](unsigned salt, int i) {
            return ways[(it.seed * salt + static_cast<unsigned>(i) * 27u) % 64u];
        };
        // (The speed of a piece: the look's, more or less by `spread` thousandths.)
        const auto speed_of = [&](int per_mille, unsigned h, int spread) {
            return part(per_mille) * 256 *
                   (1000 - spread + static_cast<int>(h % static_cast<unsigned>(2 * spread + 1))) /
                   1000;
        };
        const int t = it.age - look.before;
        const int main_life = look.life - look.before;
        // (A flash very near the eye would fill the window: it stays within a third of it.)
        const int most = std::max(2, across / 3);

        if (t < 0) {
            // Before the flash: small flashes where the hull was.
            for (int k = 0; k < look.pops_before; ++k) {
                const int age = it.age - k * look.before / look.pops_before;
                if (age < 0 || age >= 2)
                    continue;
                const auto s = see(flown(way_of(3u, k), 0, 0, 450));
                if (s.ok)
                    about(s, before);
                if (s.ok)
                    glow(draw, window, s.x, s.y,
                         std::max(2 - age, std::min(most, pixels(part(look.pop_size), s.ahead)) *
                                               (2 - age) / 2),
                         look.flash_colours);
            }
            continue;
        }

        // The shell of gas, behind the rest: strokes round a ring, fewer every frame.
        if (drawn_out && t < look.shell_frames && look.shell_dots > 0 &&
            !look.shell_colours.empty()) {
            const int ring = pixels(part(look.shell_start + look.shell_speed * (t + 1)), mid.ahead);
            const int gone = 256 * t / look.shell_frames;
            const int dash = std::clamp(ring / 16, 0, 5);
            about(mid);
            if (ring >= 2 && ring < 3 * across)
                for (int j = 0; j < look.shell_dots; ++j) {
                    const unsigned h = scatter(it.seed ^ 0x51EDu, static_cast<unsigned>(j));
                    if (static_cast<int>((h >> 20) & 255u) < gone)
                        continue;
                    const int angle = static_cast<int>(h & 1023u);
                    // (One in four is gas left behind the shell.)
                    const bool inner = j % 4 == 3;
                    const int reach = ring *
                                      (inner ? 350 + static_cast<int>((h >> 10) & 511u)
                                             : 950 + static_cast<int>((h >> 10) % 100u)) /
                                      1000;
                    const int x = mid.x + cosine(angle) * reach / 1024,
                              y = mid.y + sine(angle) * reach / 1024;
                    const int colour =
                        colour_at(look.shell_colours, t + (inner ? 1 : 0), look.shell_frames);
                    if (inner || dash == 0)
                        draw.dot(x, y, colour);
                    else
                        draw.line(x, y, x - sine(angle) * dash / 1024,
                                  y + cosine(angle) * dash / 1024, colour);
                }
        }

        // The sparks: streaks along their flight, cooling.
        if (drawn_out && !look.spark_colours.empty())
            for (int i = 0; i < look.spark_count; ++i) {
                const unsigned h = scatter(it.seed + 0x9E37u, static_cast<unsigned>(i));
                const int life = std::max(2, look.spark_frames *
                                                 (500 + static_cast<int>((h >> 12) % 501u)) / 1000);
                if (t >= life)
                    continue;
                // (Three parts of one way and one of another: no two bursts throw the same.)
                const auto& a = way_of(5u, i);
                const auto& b = ways[(h >> 22) % 64u];
                const std::array<int, 3> way{(3 * a[0] + b[0]) / 4, (3 * a[1] + b[1]) / 4,
                                             (3 * a[2] + b[2]) / 4};
                const auto speed = speed_of(look.spark_speed, h, 400) / 4;
                const auto head = see(flown(way, speed, 4 * (t + 1), 200));
                const auto tail = see(flown(way, speed, 4 * (t + 1) - 3, 200));
                if (head.ok && tail.ok)
                    about(head);
                if (head.ok && tail.ok)
                    draw.line(tail.x, tail.y, head.x, head.y,
                              colour_at(look.spark_colours, t, life));
            }

        // The pieces of the hull and the glowing ones: each on its own way, turning, as large as
        // it is far.
        const auto piece_at = [&](unsigned salt, int i, int speed_per_mille) {
            const unsigned h = scatter(it.seed + salt, static_cast<unsigned>(i));
            return flown(way_of(salt | 1u, i), speed_of(speed_per_mille, h, 600), t, 300);
        };
        const auto fly = [&](unsigned salt, int count, int speed_per_mille, int size_per_mille,
                             const auto& strip_of, const auto& frame_of, const auto& dot_colour) {
            for (int i = 0; i < count; ++i) {
                const unsigned h = scatter(it.seed + salt, static_cast<unsigned>(i));
                const int ends =
                    std::max(1, main_life * (650 + static_cast<int>((h >> 11) % 351u)) / 1000);
                const int left = ends - t;
                if (left <= 0)
                    continue;
                const auto s = see(piece_at(salt, i, speed_per_mille));
                if (!s.ok)
                    continue;
                about(s);
                const int size = std::min(
                    across / 4, pixels(part(size_per_mille) *
                                           (500 + static_cast<int>((h >> 21) % 1001u)) / 1000,
                                       s.ahead));
                const blow_art::strip* const strip = strip_of(h);
                if (size < 4 || !strip) {
                    // (Too small for its picture: a dot or two, and the last frames one in two.)
                    if (!drawn_out)
                        continue;
                    if (left <= 2 && ((i + t) & 1) != 0)
                        continue;
                    const int colour = dot_colour();
                    draw.dot(s.x, s.y, colour);
                    if (size >= 2)
                        draw.dot(s.x + 1, s.y, colour);
                    if (size >= 3) {
                        draw.dot(s.x, s.y + 1, colour);
                        draw.dot(s.x + 1, s.y + 1, colour);
                    }
                    continue;
                }
                const int frames = static_cast<int>(strip->frames.size());
                const auto& frame = art_->shown(
                    strip->frames[static_cast<std::size_t>(frame_of(h, frames))], draw.r);
                const int w = size, tall = std::max(1, frame.height * w / frame.width);
                const int x = s.x - strip->centre_x * w / frame.width,
                          y = s.y - strip->centre_y * tall / frame.height;
                if (left > 3) {
                    draw.sprite(x, y, w, tall, frame);
                    continue;
                }
                // Going: a share of its pixels (chosen by place) drop out in its last frames.
                content::image going = frame;
                for (int row = 0; row < frame.height; ++row)
                    for (int col = 0; col < frame.width; ++col)
                        if (static_cast<int>(scatter(static_cast<unsigned>(col * 4099 + row), h) &
                                             3u) >= left)
                            blow_art::clear_pixel(going, col, row);
                draw.sprite(x, y, w, tall, going);
            }
        };
        const auto strip_named = [&](const std::string& name) -> const blow_art::strip* {
            if (!art_ || name.empty())
                return nullptr;
            const auto found = art_->strips.find(name);
            return found == art_->strips.end() ? nullptr : &found->second;
        };
        if (!look.pieces.empty())
            fly(
                0x7F4Au, look.piece_count, look.piece_speed, look.piece_size,
                [&](unsigned h) { return strip_named(look.pieces[(h >> 4) % look.pieces.size()]); },
                [&](unsigned h, int frames) {
                    // (Each turns at its own rate, one way or the other.)
                    const int turned = t / (1 + static_cast<int>((h >> 7) % 3u));
                    const int first = static_cast<int>((h >> 9) % static_cast<unsigned>(frames));
                    return ((h >> 16) & 1u) != 0 ? (first + turned) % frames
                                                 : (first + frames - turned % frames) % frames;
                },
                [&] { return look.piece_colour; });
        if (!look.ember_colours.empty())
            fly(
                0x3C19u, look.ember_count, look.ember_speed, look.ember_size,
                [&](unsigned) { return strip_named(look.embers); },
                [&](unsigned, int frames) {
                    return std::min(frames - 1, t * frames / look.ember_frames);
                },
                [&] { return colour_at(look.ember_colours, t, look.ember_frames); });

        // Small flashes at pieces of the hull on their way.
        for (int k = 0; k < std::min(look.pop_count, look.piece_count); ++k) {
            const int age = t - look.flash_frames -
                            static_cast<int>(scatter(it.seed + 0x33u, static_cast<unsigned>(k)) %
                                             static_cast<unsigned>(std::max(1, look.pop_frames)));
            if (age < 0 || age >= 3)
                continue;
            const auto s = see(piece_at(0x7F4Au, k, look.piece_speed));
            if (s.ok)
                about(s, before);
            if (s.ok)
                glow(draw, window, s.x, s.y,
                     std::max(1,
                              std::min(most, pixels(part(look.pop_size), s.ahead)) * (3 - age) / 3),
                     look.flash_colours);
        }

        // The flash over everything: at its largest in its first frame, gone in a few.
        if (t < look.flash_frames && !look.flash_colours.empty()) {
            const int f = look.flash_frames, togo = f - t;
            const int full = std::min(most, pixels(part(look.flash_size), mid.ahead));
            about(mid, before);
            glow(draw, window, mid.x, mid.y,
                 std::max({1, full * togo * togo / (f * f), look.flash_least * togo / f}),
                 look.flash_colours);
        }
    }
}

} // namespace starspeed::games::screens
