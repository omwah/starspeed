#include "games/common/screens/fight_view.h"

#include "games/common/flight/flight_math.h"
#include "games/common/flight/projection.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
std::int16_t w16(int v) { return static_cast<std::int16_t>(v); }
using i16 = std::int16_t;

/// Where a thing at `at` (raised by `up`) shows to the one looking from `me`.
std::array<i16, 2> shows_at(const flight::matrix& camera, const combat::object& me,
                            const combat::object& at, int up, int max_x, int max_y,
                            bool square_pixels) {
    const auto p = flight::project_point(camera, w16(at.x - me.x), w16(at.y - me.y),
                                         w16(w16(at.z - me.z) + up), max_x >> 1, max_y >> 1, 256,
                                         square_pixels);
    return {p.x, p.y};
}

/// The leftmost and rightmost columns filled on each row of the window.
struct spans {
    int max_x, max_y;
    std::vector<std::uint16_t> left, right;
    int first = -1, last = 0;
    spans(int mx, int my)
        : max_x(mx), max_y(my), left(static_cast<std::size_t>(std::max(my, 0) + 1), 0xFFFF),
          right(static_cast<std::size_t>(std::max(my, 0) + 1), 0) {}
    void rows(int lo, int hi) {
        if (first < 0 || lo < first)
            first = lo;
        last = std::max(last, hi);
    }
    void widen(int row, int x) {
        auto& l = left[static_cast<std::size_t>(row)];
        auto& r = right[static_cast<std::size_t>(row)];
        l = static_cast<std::uint16_t>(std::min<int>(l, x));
        r = static_cast<std::uint16_t>(std::max<int>(r, x));
    }
    /// An edge lying within the window.
    void edge(int x0, int y0, int x1, int y1) {
        if (x1 < x0)
            std::swap(x0, x1), std::swap(y0, y1);
        const int dx = x1 - x0;
        int dy = y1 - y0, step = 1;
        rows(std::min(y0, y1), std::max(y0, y1));
        if (dy < 0)
            dy = -dy, step = -1;
        int x = x0, y = y0;
        if (dy < dx) {
            int error = -((dx + 1) >> 1);
            auto at_left = [&] {
                auto& l = left[static_cast<std::size_t>(y)];
                l = static_cast<std::uint16_t>(std::min<int>(l, x));
            };
            auto at_right = [&] {
                auto& r = right[static_cast<std::size_t>(y)];
                r = static_cast<std::uint16_t>(std::max<int>(r, x));
            };
            at_left();
            for (int n = dx; n > 0; --n) {
                error += dy;
                if (error >= 0) {
                    at_right();
                    ++x;
                    error -= dx;
                    y += step;
                    at_left();
                } else {
                    ++x;
                }
            }
            at_right();
        } else {
            int error = -((dy + 1) >> 1);
            for (int n = dy;; --n) {
                widen(y, x);
                if (n <= 0)
                    break;
                y += step;
                error += dx;
                if (error >= 0)
                    error -= dy, ++x;
            }
        }
    }
    /// The part of an edge beyond a side of the window: a run down that side.
    void side(int x, int ya, int yb) {
        if (x != 0 && x != max_x)
            return;
        const int lo = std::max(std::min(ya, yb), 0), hi = std::min(std::max(ya, yb), max_y);
        if (hi < lo)
            return;
        rows(lo, hi);
        for (int row = lo; row <= hi; ++row)
            (x == 0 ? left : right)[static_cast<std::size_t>(row)] = static_cast<std::uint16_t>(x);
    }
    void side_of(int x, int ya, int yb) {
        if (x < 0)
            side(0, ya, yb);
        else if (x > max_x)
            side(max_x, ya, yb);
    }
    int outside(int x, int y) const {
        return (x < 0 ? 8 : 0) | (x > max_x ? 1 : 0) | (y < 0 ? 4 : 0) | (y > max_y ? 2 : 0);
    }
    /// n * m / d, rounded as the original rounds where an edge crosses a side.
    static i16 scaled(i16 n, i16 m, i16 d, i16 half) {
        const std::int32_t p = std::int32_t{n} * m;
        const bool negative = p < 0;
        i16 q = 0, r = 0;
        const std::int64_t whole = d ? std::int64_t{p} / d : 0;
        if (d == 0 || whole > 0x7FFF || whole < -0x8000) {
            q = ((static_cast<std::uint32_t>(p) >> 16 ^ static_cast<std::uint16_t>(d)) & 0x8000) ? i16{-0x7F00} : i16{0x7F00};
        } else {
            q = static_cast<i16>(whole);
            r = w16(static_cast<int>(p - whole * d));
        }
        if (negative != (d < 0))
            r = w16(-r), q = w16(q - 1);
        const i16 t = w16(r - half);
        if ((t < 0) == negative)
            q = w16(q + 1);
        return q;
    }
    /// An edge from anywhere to anywhere.
    void clipped(i16 x0, i16 y0, i16 x1, i16 y1) {
        int near = outside(x0, y0), far = outside(x1, y1);
        if (far == 0) {
            if (near == 0)
                return edge(x0, y0, x1, y1);
            std::swap(x0, x1), std::swap(y0, y1), std::swap(near, far);
        }
        const i16 base_y = y0;
        i16 from_x = x0, from_y = y0;
        if (near & far) {
            if (!((near & far) & 6))
                side_of(x0, y0, y1);
            return;
        }
        // The edge's slopes (halved together when either does not fit a word).
        std::int32_t wide_x = std::int32_t{x1} - x0, wide_y = std::int32_t{y1} - y0;
        if (wide_x < -0x8000 || wide_x > 0x7FFF || wide_y < -0x8000 || wide_y > 0x7FFF)
            wide_x >>= 1, wide_y >>= 1;
        const i16 dx = w16(wide_x), dy = w16(wide_y);
        const i16 half_x = w16(dx >> 1), half_y = w16(dy >> 1);
        i16 corner_x = x0, corner_y = base_y;
        for (;;) {
            i16 x = 0, y = 0;
            bool by_row = true;
            if (far & 9) {
                x = x1 < 0 ? i16{0} : w16(max_x);
                y = w16(scaled(w16(x - corner_x), dy, dx, half_x) + corner_y);
                by_row = y < 0 || y > max_y;
                if (by_row)
                    y = y < 0 ? i16{0} : (y1 > max_y ? w16(max_y) : i16{0});
            } else {
                y = y1 > max_y ? w16(max_y) : i16{0};
            }
            if (by_row) {
                x = w16(scaled(w16(y - corner_y), dx, dy, half_y) + corner_x);
                if (x < 0 || x > max_x)
                    return side_of(x, corner_y, y1);
            }
            side(x, y, y1);
            if (near == 0)
                return edge(from_x, from_y, x, y);
            from_x = x, from_y = y;
            std::swap(corner_x, x1), std::swap(corner_y, y1);
            far = near;
            near = 0;
        }
    }
};
} // namespace

std::vector<seen_object> look_from(combat::world& world, int eye, bool lit, tipped_ships tipped) {
    const combat::object me = world.eye_of(eye);
    struct placed {
        int index;
        std::int16_t distance;
    };
    std::vector<placed> order;
    // (From the ship and from its turret, which is inside it, neither is drawn.)
    for (int i = eye < 2 ? 2 : 0; i < world.count; ++i) {
        const auto& o = world.objects[static_cast<std::size_t>(i)];
        if (i == eye || o.state() == 0 || (o.model & 0x80))
            continue;
        using M = flight::flight_math;
        const auto across = static_cast<std::int16_t>(M::distance(w16(o.y - me.y), w16(o.z - me.z)));
        const auto distance = static_cast<std::int16_t>(M::distance(w16(o.x - me.x), across));
        // Before the first that is nearer; behind those as far.
        const auto at = std::find_if(order.begin(), order.end(),
                                     [distance](const placed& p) { return distance > p.distance; });
        order.insert(at, {i, distance});
    }
    std::vector<seen_object> seen;
    seen.reserve(order.size());
    for (const auto& p : order) {
        auto& o = world.objects[static_cast<std::size_t>(p.index)];
        seen_object s;
        s.index = p.index;
        s.x = w16(o.x - me.x), s.y = w16(o.y - me.y), s.z = w16(o.z - me.z);
        s.heading = static_cast<std::uint16_t>(0 - o.heading), s.pitch = o.pitch, s.roll = o.roll;
        if (o.state() == 0x8000) {
            s.how = seen_object::as::explosion;
            s.model = world.next_explosion_model(p.index);
            s.radius = o.radius;
        } else {
            s.model = o.model;
            s.light = o.light;
            s.parts_shown = o.category > 2;
            const auto flash = static_cast<std::int8_t>(o.flash);
            if (flash < 0) {
                ++o.flash;
                lit = false;
                s.how = seen_object::as::shield;
            } else {
                lit = flash != 0;
                if (flash > 0)
                    --o.flash;
                if (o.owner == tipped.owner) // (some species' ships ride nose down)
                    s.pitch = static_cast<std::uint16_t>(s.pitch + tipped.pitch);
            }
        }
        s.lit = lit;
        seen.push_back(s);
    }
    return seen;
}

void shrink_explosion(seen_object& item) {
    const int radius = std::max<int>(item.radius, 0x40);
    item.x = w16(item.x * 0x40 / radius);
    item.y = w16(item.y * 0x40 / radius);
    item.z = w16(item.z * 0x40 / radius);
}

formats::model_object box_shape(const formats::model_object& box, const combat::hit_box& at) {
    formats::model_object shaped = box;
    // (The box's own axes are the world's: across, up and back.)
    const auto x0 = at.x, x1 = w16(at.x + at.dx);
    const auto y0 = at.z, y1 = w16(at.z + at.dz);
    const auto z0 = w16(-at.y), z1 = w16(z0 - at.dy);
    const std::int16_t corners[8][3] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1},
                                        {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}};
    for (auto& detail : shaped.detail)
        for (std::size_t i = 0; i < 8 && i < detail.body.vertices.size(); ++i) {
            auto& v = detail.body.vertices[i];
            v.x = corners[i][0], v.y = corners[i][1], v.z = corners[i][2];
        }
    return shaped;
}

std::vector<beam_shape> beam_shapes(const combat::world& world, const flight::matrix& camera,
                                    int eye, int max_x, int max_y, bool square_pixels) {
    const auto me = world.eye_of(eye);
    std::vector<beam_shape> out;
    for (const auto& [from, to] : world.beams) {
        beam_shape s;
        s.colour = 0x0D;
        s.at[0] = shows_at(camera, me, world.objects[static_cast<std::size_t>(from)], 0, max_x,
                           max_y, square_pixels);
        if (to == world.viewpoint) {
            // On what is flown: it spreads to the foot of the view.
            const i16 middle = w16(max_x >> 1);
            s.at[1] = {w16(middle - 10), w16(max_y)};
            s.at[2] = {w16(middle + 10), w16(max_y)};
        } else {
            const auto& target = world.objects[static_cast<std::size_t>(to)];
            s.at[1] = shows_at(camera, me, target, 0, max_x, max_y, square_pixels);
            s.at[2] = shows_at(camera, me, target, 0x28, max_x, max_y, square_pixels);
        }
        out.push_back(s);
    }
    return out;
}

beam_shape ray_shape(const combat::world& world, const flight::matrix& camera, int eye, int from,
                     int max_x, int max_y, const std::function<int(int)>& chance,
                     bool square_pixels) {
    beam_shape s;
    s.colour = 0x10;
    s.at[0] = shows_at(camera, world.eye_of(eye), world.objects[static_cast<std::size_t>(from)], 0,
                       max_x, max_y, square_pixels);
    const int edge = chance(4);
    if (edge == 1 || edge == 3) {
        const i16 y = edge == 1 ? w16(max_y) : i16{0};
        const i16 x = w16(chance(max_x));
        s.at[1] = {x, y};
        s.at[2] = {w16(x + 6), y};
    } else {
        const i16 x = edge == 0 ? w16(max_x) : i16{0};
        const i16 y = w16(chance(max_y));
        s.at[1] = {x, y};
        s.at[2] = {x, w16(y + 6)};
    }
    return s;
}

void fill_shape(std::uint8_t* origin, int stride, int max_x, int max_y, const beam_shape& shape) {
    spans s(max_x, max_y);
    for (std::size_t i = 0; i < 3; ++i) {
        const auto &a = shape.at[i], &b = shape.at[(i + 1) % 3];
        s.clipped(a[0], a[1], b[0], b[1]);
    }
    if (s.first < 0)
        return;
    for (int y = s.first; y <= s.last; ++y) {
        const int l = s.left[static_cast<std::size_t>(y)], r = s.right[static_cast<std::size_t>(y)];
        // (A single dot on the first column is left out.)
        if (r < l || (r == l && l == 0))
            continue;
        std::fill(origin + y * stride + l, origin + y * stride + r + 1, shape.colour);
    }
}

shown_target show_target(combat::world& world, int target, std::uint16_t spin) {
    auto& o = world.objects[static_cast<std::size_t>(target)];
    if (o.state() == 0x8000) {
        o.cooldown = std::min<std::int16_t>(o.cooldown, 6);
        o.model = static_cast<std::uint16_t>(o.cooldown + 6);
    }
    shown_target shown;
    shown.model = o.model;
    // (A carrier, which keeps its side to the eye.)
    shown.heading = o.category == 6 ? 0x8000 : spin;
    const auto& math = *world.env().math;
    const auto reach = w16(o.radius << 2);
    shown.y = w16(-flight::flight_math::mul(reach, math.sin(0x1000)));
    shown.z = w16(-flight::flight_math::mul(reach, math.cos(0x1000)));
    shown.lit = o.flash != 0;
    if (o.category > 2)
        for (int bit = 0; bit < 8; ++bit)
            shown.animation[static_cast<std::size_t>(1 + bit)] = (o.light >> bit) & 1;
    return shown;
}

} // namespace starspeed::games::screens
