#include "games/common/present/original_meshes.h"

#include "render/frame.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstring>
#include <string_view>

namespace starspeed::games::present {

namespace {

using point = std::array<double, 2>;
using camera_point = std::array<double, 3>;

/// The least depth the original draws at: a point nearer is behind the eye.
constexpr double near_depth = 65536.0;

/// The segment `a` to `b` of the camera's space cut where it goes behind the eye; false where
/// none of it is in front.
bool cut_at_near(camera_point& a, camera_point& b) {
    const bool a_behind = a[2] < near_depth, b_behind = b[2] < near_depth;
    if (a_behind && b_behind)
        return false;
    const auto meet = [](const camera_point& in, const camera_point& out) {
        const double t = (near_depth - in[2]) / (out[2] - in[2]);
        return camera_point{in[0] + (out[0] - in[0]) * t, in[1] + (out[1] - in[1]) * t, near_depth};
    };
    if (a_behind)
        a = meet(b, a);
    else if (b_behind)
        b = meet(a, b);
    return true;
}

camera_point camera_of(const std::array<std::int32_t, 3>& v) {
    return {static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2])};
}

/// An offset from the window's centre as the original's division leaves it, without the steps:
/// it divides towards 0, so the pixel next to the centre on its left (or above it) takes a unit
/// more than the others: the whole of -1 to 0 is the centre's.
double towards_zero(double v) {
    return v < 0 ? std::min(v + 1.0, 0.0) : v;
}

/// Where a point in front of the eye lands on the picture: 256 x / z from the window's centre,
/// divided towards 0, without the original's whole numbers. (The original puts it in the pixel
/// whose left edge is the whole part of that: the middle of that pixel is, on average, the place
/// itself.)
point on_picture(const camera_point& c, const space3d::view_window& w) {
    return {w.centre_x + towards_zero(256.0 * c[0] / c[2]),
            w.centre_y + towards_zero(256.0 * c[1] / c[2])};
}

double cross(const point& o, const point& a, const point& b) {
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

/// The convex hull of `points`, in order round it (fewer than three where they are on a line).
std::vector<point> hull_of(std::vector<point> points) {
    std::sort(points.begin(), points.end());
    points.erase(std::unique(points.begin(), points.end(),
                             [](const point& a, const point& b) {
                                 return std::abs(a[0] - b[0]) < 1e-9 &&
                                        std::abs(a[1] - b[1]) < 1e-9;
                             }),
                 points.end());
    if (points.size() < 3)
        return points;
    std::vector<point> h(points.size() * 2);
    std::size_t k = 0;
    for (const auto& p : points) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], p) <= 0)
            --k;
        h[k++] = p;
    }
    for (std::size_t i = points.size() - 1, low = k + 1; i-- > 0;) {
        const auto& p = points[i];
        while (k >= low && cross(h[k - 2], h[k - 1], p) <= 0)
            --k;
        h[k++] = p;
    }
    h.resize(k - 1);
    if (h.size() < 3) {
        // (All on a line: its two ends.)
        return {points.front(), points.back()};
    }
    return h;
}

/// The window's pixels as a rectangle of the picture's units: left, top, right, bottom.
std::array<double, 4> window_box(const space3d::view_window& w) {
    return {static_cast<double>(w.left), static_cast<double>(w.top),
            static_cast<double>(w.right) + 1.0, static_cast<double>(w.bottom) + 1.0};
}

/// A convex polygon cut to `box` (one side after another).
std::vector<point> cut_to_box(std::vector<point> poly, const std::array<double, 4>& box) {
    for (int side = 0; side < 4 && !poly.empty(); ++side) {
        const int axis = side % 2;
        const double edge = box[static_cast<std::size_t>(side)];
        const bool keep_above = side < 2;
        const auto inside = [&](const point& p) {
            return keep_above ? p[static_cast<std::size_t>(axis)] >= edge
                              : p[static_cast<std::size_t>(axis)] <= edge;
        };
        std::vector<point> out;
        for (std::size_t i = 0; i < poly.size(); ++i) {
            const point& a = poly[i];
            const point& b = poly[(i + 1) % poly.size()];
            const bool ia = inside(a), ib = inside(b);
            if (ia)
                out.push_back(a);
            if (ia != ib) {
                const double t =
                    (edge - a[static_cast<std::size_t>(axis)]) /
                    (b[static_cast<std::size_t>(axis)] - a[static_cast<std::size_t>(axis)]);
                out.push_back({a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t});
            }
        }
        poly = std::move(out);
    }
    return poly;
}

/// The segment `a` to `b` cut to `box` (Liang-Barsky); false where none of it is inside.
bool cut_segment(point& a, point& b, const std::array<double, 4>& box) {
    double t0 = 0, t1 = 1;
    const double dx = b[0] - a[0], dy = b[1] - a[1];
    const std::array<double, 4> p{-dx, -dy, dx, dy};
    const std::array<double, 4> q{a[0] - box[0], a[1] - box[1], box[2] - a[0], box[3] - a[1]};
    for (std::size_t i = 0; i < 4; ++i) {
        if (p[i] == 0) {
            if (q[i] < 0)
                return false;
            continue;
        }
        const double t = q[i] / p[i];
        if (p[i] < 0)
            t0 = std::max(t0, t);
        else
            t1 = std::min(t1, t);
        if (t0 > t1)
            return false;
    }
    const point from{a[0] + dx * t0, a[1] + dy * t0}, to{a[0] + dx * t1, a[1] + dy * t1};
    a = from, b = to;
    return true;
}

/// Adds triangles to a mesh for one primitive: each point at its place in the drawing order, in its
/// colour.
class adder {
public:
    adder(traced_mesh& out, std::uint8_t colour)
        : out_(out), order_(static_cast<float>(out.primitives)),
          u_((static_cast<float>(colour) + 0.5f) / 256.0f) {}

    void triangle(const point& a, const point& b, const point& c) {
        const auto base = static_cast<std::uint32_t>(out_.points.size());
        for (const auto* p : {&a, &b, &c})
            out_.points.push_back({static_cast<float>((*p)[0]), static_cast<float>((*p)[1]), order_,
                                   0, 0, 1, u_, 0.5f});
        out_.indices.insert(out_.indices.end(), {base, base + 1, base + 2});
        drew_ = true;
    }
    void fan(const std::vector<point>& poly) {
        for (std::size_t i = 1; i + 1 < poly.size(); ++i)
            triangle(poly[0], poly[i], poly[i + 1]);
    }
    void quad(const point& a, const point& b, const point& c, const point& d) {
        triangle(a, b, c);
        triangle(a, c, d);
    }
    /// A square of one unit with its top-left at `at`.
    void square(const point& at) {
        quad(at, {at[0] + 1, at[1]}, {at[0] + 1, at[1] + 1}, {at[0], at[1] + 1});
    }
    /// A line one unit wide from the middle of `a` to the middle of `b`, half a unit past each.
    void line(point a, point b, const std::array<double, 4>& box) {
        // (Cut to the window, a unit beyond it, so that a far end does not lose the float's
        // precision.)
        const std::array<double, 4> wider{box[0] - 1, box[1] - 1, box[2] + 1, box[3] + 1};
        if (!cut_segment(a, b, wider))
            return;
        const double dx = b[0] - a[0], dy = b[1] - a[1];
        const double length = std::hypot(dx, dy);
        if (length < 1e-9) {
            square({a[0] - 0.5, a[1] - 0.5});
            return;
        }
        const double ux = dx / length * 0.5, uy = dy / length * 0.5;
        const double nx = -uy, ny = ux;
        quad({a[0] - ux + nx, a[1] - uy + ny}, {b[0] + ux + nx, b[1] + uy + ny},
             {b[0] + ux - nx, b[1] + uy - ny}, {a[0] - ux - nx, a[1] - uy - ny});
    }
    /// Takes its place in the drawing order if it drew anything.
    void done() {
        if (drew_)
            ++out_.primitives;
    }

private:
    traced_mesh& out_;
    float order_;
    float u_;
    bool drew_ = false;
};

} // namespace

void add_traced(std::span<const space3d::traced_primitive> traced,
                const space3d::view_window& window, traced_mesh& out) {
    using kind = space3d::traced_primitive::kind;
    const auto box = window_box(window);
    for (const auto& p : traced) {
        adder add(out, p.colour);
        if (p.what == kind::points) {
            for (const auto& at : p.at)
                add.square({static_cast<double>(at[0]), static_cast<double>(at[1])});
        } else if (p.what == kind::lines) {
            for (std::size_t i = 0; i + 1 < p.at.size(); i += 2) {
                auto a = camera_of(p.at[i]), b = camera_of(p.at[i + 1]);
                if (cut_at_near(a, b))
                    add.line(on_picture(a, window), on_picture(b, window), box);
            }
        } else {
            std::vector<point> ends;
            for (std::size_t i = 0; i + 1 < p.at.size(); i += 2) {
                auto a = camera_of(p.at[i]), b = camera_of(p.at[i + 1]);
                if (!cut_at_near(a, b))
                    continue;
                // (The original fills the whole pixels its edges pass through: the polygon is
                // grown by half a unit each way, the hull of each end's pixel.)
                for (const auto& end : {on_picture(a, window), on_picture(b, window)})
                    for (const double dx : {-0.5, 0.5})
                        for (const double dy : {-0.5, 0.5})
                            ends.push_back({end[0] + dx, end[1] + dy});
            }
            const auto hull = hull_of(std::move(ends));
            if (hull.size() >= 3)
                add.fan(cut_to_box(hull, box));
            else if (hull.size() == 2)
                add.line(hull[0], hull[1], box);
            else if (hull.size() == 1)
                add.square({hull[0][0] - 0.5, hull[0][1] - 0.5});
        }
        add.done();
    }
}

content::image index_ramp() {
    content::image ramp;
    ramp.width = 256;
    ramp.height = 1;
    ramp.format = content::pixel_format::rgba8;
    ramp.pixels.resize(256 * 4);
    for (std::size_t i = 0; i < 256; ++i) {
        ramp.pixels[i * 4] = static_cast<std::uint8_t>(i);
        ramp.pixels[i * 4 + 3] = 255;
    }
    return ramp;
}

std::array<float, 16> traced_clip(int units_w, int units_h, int primitives) {
    const float w = static_cast<float>(std::max(1, units_w));
    const float h = static_cast<float>(std::max(1, units_h));
    const float step = 1.0f / static_cast<float>(std::max(0, primitives) + 1);
    std::array<float, 16> m{};
    m[0] = 2.0f / w;
    m[5] = -2.0f / h;
    m[10] = -step;
    m[12] = -1.0f;
    m[13] = 1.0f;
    m[14] = 1.0f - step;
    m[15] = 1.0f;
    return m;
}

struct original_mesh_gpu {
    std::shared_ptr<render::gpu_surface> gpu;
    const render::gpu_surface* ramp_on = nullptr; ///< the device the ramp was sent to
    int ramp = -1;

    original_mesh_gpu() = default;
    original_mesh_gpu(const original_mesh_gpu&) = delete;
    original_mesh_gpu& operator=(const original_mesh_gpu&) = delete;
    ~original_mesh_gpu() {
        if (ramp >= 0 && gpu && gpu.get() == ramp_on && !gpu->lost())
            gpu->release_texture(ramp);
    }

    /// The GPU, where there is one not lost.
    render::gpu_surface* usable() const { return gpu && !gpu->lost() ? gpu.get() : nullptr; }

    /// The index ramp on the GPU (sent once to a device), or -1.
    int ramp_texture() {
        auto* on = usable();
        if (!on)
            return -1;
        if (ramp_on != on) {
            ramp_on = on;
            const auto sent = on->upload_texture(index_ramp());
            ramp = sent ? *sent : -1;
        }
        return ramp;
    }
};

namespace {

/// A mesh on the GPU held while the pass that draws it is: let go of when the pass goes.
struct mesh_lease {
    std::shared_ptr<render::gpu_surface> gpu;
    int mesh = -1;
    mesh_lease(std::shared_ptr<render::gpu_surface> g, int m) : gpu(std::move(g)), mesh(m) {}
    mesh_lease(const mesh_lease&) = delete;
    mesh_lease& operator=(const mesh_lease&) = delete;
    ~mesh_lease() {
        if (gpu && !gpu->lost())
            gpu->release_mesh(mesh);
    }
};

/// The original renderer's own picture of a pass's models, drawn twice: on a picture of zeros
/// and on one of 255s, so that a pixel the same on both was drawn, in that index.
struct drawn_twice {
    int pitch = 0;
    std::vector<std::uint8_t> zeros, full;
};

class original_mesh_painter final : public model_painter {
public:
    original_mesh_painter(const space3d::trig& trig, std::shared_ptr<original_mesh_gpu> gpu)
        : renderer_(trig), gpu_(std::move(gpu)) {}

    void begin(const view3d& view, paint_target target) override {
        renderer_.set_view(view.camera, view.zoom, view.wide_pixels);
        renderer_.set_window(view.window);
        renderer_.set_light(view.light[0], view.light[1], view.light[2]);
        renderer_.set_shading(view.shaded);
        renderer_.set_later_rounding(view.later_rounding);
        if (view.colours)
            renderer_.set_colours(*view.colours);
        target_ = target;
        window_ = view.window;
        layered_ = target.layer && target.pixels && target.pitch > 0 && target.per_unit >= 1 &&
                   target.width > 0 && target.height > 0 && gpu_ && gpu_->usable();
        mesh_ = {};
        drawn_.reset();
        if (layered_) {
            drawn_ = std::make_shared<drawn_twice>();
            drawn_->pitch = target.pitch;
            // (The original's renderer keeps to 200 rows, and counts the pixels in 16 bits.)
            const auto size = std::max<std::size_t>(static_cast<std::size_t>(target.pitch) * 200,
                                                    std::size_t{1} << 16);
            drawn_->zeros.assign(size, 0);
            drawn_->full.assign(size, 255);
        }
    }

    void draw(const draw_object& object) override {
        if (!object.original || !target_.pixels)
            return;
        renderer_.set_lit(object.lit);
        renderer_.set_plain(object.plain);
        const auto x = static_cast<std::int16_t>(object.x), y = static_cast<std::int16_t>(object.y),
                   z = static_cast<std::int16_t>(object.z);
        if (!layered_) {
            renderer_.draw(target_.indexed(), *object.original, x, y, z, object.orientation,
                           object.animation);
            return;
        }
        for (auto* pixels : {drawn_->zeros.data(), drawn_->full.data()})
            renderer_.draw({pixels, drawn_->pitch}, *object.original, x, y, z, object.orientation,
                           object.animation);
        traced_.clear();
        renderer_.trace(*object.original, x, y, z, object.orientation, object.animation, traced_);
        add_traced(traced_, window_, mesh_);
    }

    void end() override {
        if (layered_)
            add_pass();
        target_ = {};
        layered_ = false;
        drawn_.reset();
        mesh_ = {};
    }

private:
    void add_pass() {
        const int k = target_.per_unit;
        const auto w = window_;
        render::mesh_layer::pass p;
        p.scissor = {w.left * k, w.top * k, (w.right - w.left + 1) * k, (w.bottom - w.top + 1) * k};
        p.indices = true;
        std::shared_ptr<mesh_lease> lease;
        if (mesh_.primitives == 0) {
            p.on_gpu = true;
        } else if (const int ramp = gpu_->ramp_texture();
                   ramp >= 0 && mesh_.primitives <= most_traced) {
            auto* gpu = gpu_->usable();
            if (auto sent = gpu->upload_mesh(mesh_.points, mesh_.indices); sent) {
                lease = std::make_shared<mesh_lease>(gpu_->gpu, *sent);
                render::gpu_draw d;
                d.mesh = *sent;
                d.texture = ramp;
                d.clip = traced_clip(target_.width / k, target_.height / k, mesh_.primitives);
                p.draws.push_back(d);
                p.on_gpu = true;
            }
        }
        // (Where the GPU does not draw it: the original's own picture, a block of k x k pixels a
        // pixel; the mesh is held as long as the pass is.)
        p.paint = [drawn = drawn_, w, k, lease](const render::mesh_layer::pass&, std::uint8_t* rgba,
                                                int width, int height, std::vector<float>&) {
            const int rows = std::min(w.bottom, 199);
            const int across = std::min(w.right, drawn->pitch - 1);
            for (int y = std::max(0, w.top); y <= rows; ++y)
                for (int x = std::max(0, w.left); x <= across; ++x) {
                    const auto at =
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(drawn->pitch) +
                        static_cast<std::size_t>(x);
                    if (drawn->zeros[at] != drawn->full[at])
                        continue;
                    for (int dy = 0; dy < k; ++dy) {
                        const int py = y * k + dy;
                        if (py >= height)
                            break;
                        for (int dx = 0; dx < k; ++dx) {
                            const int px = x * k + dx;
                            if (px >= width)
                                break;
                            auto* to = rgba + (static_cast<std::size_t>(py) *
                                                   static_cast<std::size_t>(width) +
                                               static_cast<std::size_t>(px)) *
                                                  4;
                            to[0] = drawn->zeros[at], to[1] = 0, to[2] = 0, to[3] = 255;
                        }
                    }
                }
        };
        target_.layer->add(std::move(p));
    }

    space3d::object_renderer renderer_;
    std::shared_ptr<original_mesh_gpu> gpu_;
    paint_target target_{};
    space3d::view_window window_{};
    bool layered_ = false;
    std::shared_ptr<drawn_twice> drawn_;
    std::vector<space3d::traced_primitive> traced_;
    traced_mesh mesh_;
};

class original_mesh_presentation final : public presentation {
public:
    explicit original_mesh_presentation(int per_unit)
        : per_unit_(std::clamp(per_unit, 1, render::two_plane_renderer::max_pixels_per_unit)),
          gpu_(std::make_shared<original_mesh_gpu>()) {}

    std::unique_ptr<render::renderer> make_renderer() override {
        auto drawn = std::make_unique<render::two_plane_renderer>(*active_ ? per_unit_ : 1);
        drawn->set_soft_text(false);
        // (A pixel a unit until the mode is in use: then as many as it asks for.)
        drawn->set_unit_rule([active = active_, k = per_unit_](const core::layout_space&) {
            return *active ? k : 1;
        });
        return drawn;
    }
    int pixels_per_unit(const core::layout_space&) const override {
        return *active_ ? per_unit_ : 1;
    }
    std::unique_ptr<model_painter> make_painter(const space3d::trig& trig) override {
        return make_original_mesh_painter(trig, gpu_);
    }
    bool draws_meshes() const override { return *active_; }
    bool cockpit_over_meshes() const override { return *active_; }
    void use_gpu(std::shared_ptr<render::gpu_surface> gpu) override { gpu_->gpu = std::move(gpu); }
    void use_original_meshes(bool on) override { *active_ = on; }

private:
    int per_unit_;
    std::shared_ptr<original_mesh_gpu> gpu_;
    std::shared_ptr<bool> active_ = std::make_shared<bool>(true);
};

} // namespace

std::unique_ptr<model_painter> make_original_mesh_painter(const space3d::trig& trig,
                                                          std::shared_ptr<original_mesh_gpu> gpu) {
    return std::make_unique<original_mesh_painter>(trig, std::move(gpu));
}

std::unique_ptr<presentation> make_original_mesh_presentation(int per_unit) {
    return std::make_unique<original_mesh_presentation>(per_unit);
}

original_models_choice original_models_asked(const char* value) {
    original_models_choice out;
    if (!value)
        return out;
    std::string v(value);
    for (auto& c : v)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (v.empty() || v == "0" || v == "false" || v == "no" || v == "off")
        return out;
    if (v == "1" || v == "on" || v == "true" || v == "yes") {
        out.per_unit = 4;
        return out;
    }
    int n = 0;
    const auto [end, error] = std::from_chars(v.data(), v.data() + v.size(), n);
    if (error == std::errc{} && end == v.data() + v.size() && n >= 2 &&
        n <= render::two_plane_renderer::max_pixels_per_unit) {
        out.per_unit = n;
        return out;
    }
    out.warning = "STARSPEED_GPU_MODELS=" + std::string(value) +
                  " is not understood (off, on, or 2 to 16 pixels a unit); the models are drawn as "
                  "the original draws them";
    return out;
}

int original_models_wanted(const original_models_choice& asked, bool executor_asked, bool software,
                           bool pack_game, bool headless, bool recording) {
    if (pack_game || headless || recording || software || !executor_asked)
        return 0;
    return asked.per_unit;
}

} // namespace starspeed::games::present
