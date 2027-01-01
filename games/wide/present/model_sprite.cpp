#include "games/wide/present/model_sprite.h"

#include "core/words.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/supply/sprite_ase.h"
#include "render/surface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <set>
#include <string>
#include <utility>

namespace starspeed::games::present {

namespace {

namespace limits = animation::sprite_limits;
using vec = std::array<double, 3>;

constexpr double ticks_a_second = 70;
/// Each pixel is looked at in so many places across and down.
constexpr int looks = 4;

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// A number as a person writes it.
std::string written(double v) {
    std::string out = std::to_string(v);
    out.erase(out.find_last_not_of('0') + 1);
    if (out.ends_with('.'))
        out.pop_back();
    return out;
}

/// Whether `name` may be a tag's or an event's.
bool plain_name(const std::string& name) {
    return !name.empty() && name.size() <= static_cast<std::size_t>(limits::name) &&
           name.front() != '.' && std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '.' || c == '-' || c == '_';
           });
}

/// The viewer's place: a point of the model (`mesh_model`'s axes: right, up, and its front along
/// -z) goes to the picture's right, down and towards the viewer, in pixels from the origin.
struct viewer {
    double scale = 1, turn_sin = 0, turn_cos = 1, down_sin = 0, down_cos = 1;
    vec middle{}; ///< the point of the model that is the origin

    viewer(double turn, double down, double pixels, const vec& origin)
        : scale(pixels), middle(origin) {
        // (Quarter turns are exact.)
        const auto of = [](double degrees) {
            const double quarters = degrees / 90;
            if (quarters == std::floor(quarters)) {
                constexpr std::array<double, 4> sines{0, 1, 0, -1};
                const auto q = static_cast<int>(std::fmod(std::fmod(quarters, 4) + 4, 4));
                return std::pair{sines[static_cast<std::size_t>(q)],
                                 sines[static_cast<std::size_t>((q + 1) % 4)]};
            }
            const double radians = degrees * std::numbers::pi / 180;
            return std::pair{std::sin(radians), std::cos(radians)};
        };
        std::tie(turn_sin, turn_cos) = of(turn);
        std::tie(down_sin, down_cos) = of(down);
    }

    /// A way of the model turned as it stands on the ground: right, up, and to the viewer's side.
    vec on_ground(double x, double y, double z) const {
        const double left = -x, front = -z;
        return {left * turn_cos + front * turn_sin, y, front * turn_cos - left * turn_sin};
    }
    vec place(const render::gpu_vertex& p) const {
        const auto g =
            on_ground(static_cast<double>(p.x) - middle[0], static_cast<double>(p.y) - middle[1],
                      static_cast<double>(p.z) - middle[2]);
        return {g[0] * scale, (g[2] * down_sin - g[1] * down_cos) * scale,
                (g[1] * down_sin + g[2] * down_cos) * scale};
    }
};

/// A picture of the model and the smaller ones made of it, each half as large as the one before.
class picture_levels {
public:
    explicit picture_levels(const content::image& full) { levels_.push_back(full); }

    /// Its colour and alpha (0 to 1) at (`u`, `v`), repeated past its edges, where a look covers
    /// 2^`level` of its pixels.
    std::array<float, 4> at(double u, double v, double level) {
        const auto& from = of(level);
        const auto wrapped = [](double place, int size) {
            const double part = std::isfinite(place) ? place - std::floor(place) : 0;
            return part * size - 0.5;
        };
        const double x = wrapped(u, from.width), y = wrapped(v, from.height);
        const double x0 = std::floor(x), y0 = std::floor(y);
        const auto fx = static_cast<float>(x - x0), fy = static_cast<float>(y - y0);
        const auto pixel = [&](double px, double py) {
            const int ix = (static_cast<int>(px) + from.width) % from.width;
            const int iy = (static_cast<int>(py) + from.height) % from.height;
            return &from.pixels[(static_cast<std::size_t>(iy) *
                                     static_cast<std::size_t>(from.width) +
                                 static_cast<std::size_t>(ix)) *
                                4];
        };
        const auto *const a = pixel(x0, y0), *const b = pixel(x0 + 1, y0),
                          *const c = pixel(x0, y0 + 1), *const d = pixel(x0 + 1, y0 + 1);
        std::array<float, 4> out{};
        for (std::size_t ch = 0; ch < 4; ++ch) {
            const float top = static_cast<float>(a[ch]) * (1 - fx) + static_cast<float>(b[ch]) * fx;
            const float low = static_cast<float>(c[ch]) * (1 - fx) + static_cast<float>(d[ch]) * fx;
            out[ch] = (top * (1 - fy) + low * fy) / 255.0f;
        }
        return out;
    }

private:
    const content::image& of(double level) {
        const auto wanted =
            static_cast<std::size_t>(level > 0 ? std::min(std::floor(level + 0.5), 31.0) : 0);
        while (levels_.size() <= wanted && (levels_.back().width > 1 || levels_.back().height > 1))
            levels_.push_back(half(levels_.back()));
        return levels_[std::min(wanted, levels_.size() - 1)];
    }
    static content::image half(const content::image& from) {
        content::image out;
        out.format = content::pixel_format::rgba8;
        out.width = std::max(1, from.width / 2), out.height = std::max(1, from.height / 2);
        out.pixels.resize(static_cast<std::size_t>(out.width) *
                          static_cast<std::size_t>(out.height) * 4);
        for (int y = 0; y < out.height; ++y)
            for (int x = 0; x < out.width; ++x)
                for (int ch = 0; ch < 4; ++ch) {
                    int sum = 2;
                    for (int k = 0; k < 4; ++k) {
                        const int fx = std::min(2 * x + (k & 1), from.width - 1);
                        const int fy = std::min(2 * y + (k >> 1), from.height - 1);
                        sum += from.pixels[(static_cast<std::size_t>(fy) *
                                                static_cast<std::size_t>(from.width) +
                                            static_cast<std::size_t>(fx)) *
                                               4 +
                                           static_cast<std::size_t>(ch)];
                    }
                    out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) +
                                static_cast<std::size_t>(x)) *
                                   4 +
                               static_cast<std::size_t>(ch)] = static_cast<std::uint8_t>(sum / 4);
                }
        return out;
    }
    std::vector<content::image> levels_;
};

/// Draws models on a picture of `width` by `height` pixels, whose top left corner is (`left`,
/// `top`) from the origin.
class drawing {
public:
    drawing(int width, int height, int left, int top, const sprite_light& light)
        : width_(width), height_(height), left_(left), top_(top), strength_(light.strength / 100),
          everywhere_(light.everywhere / 100) {
        const double round = light.round * std::numbers::pi / 180,
                     up = light.up * std::numbers::pi / 180;
        to_light_ = {std::sin(round) * std::cos(up), std::sin(up), std::cos(round) * std::cos(up)};
    }

    content::image draw(const mesh_model& model, std::vector<picture_levels>& pictures,
                        const viewer& from) {
        const auto pixels = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
        sums_.assign(pixels * 4, 0);
        // (Where each corner goes, and how far it is turned to the light, is worked out once.)
        std::vector<std::vector<corner>> corners;
        for (const auto& part : model.parts) {
            auto& of = corners.emplace_back();
            of.reserve(part.points.size());
            for (const auto& p : part.points) {
                auto n = from.on_ground(static_cast<double>(p.nx), static_cast<double>(p.ny),
                                        static_cast<double>(p.nz));
                const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                const double towards =
                    length > 0 && std::isfinite(length)
                        ? (n[0] * to_light_[0] + n[1] * to_light_[1] + n[2] * to_light_[2]) / length
                        : 0;
                of.push_back(
                    {from.place(p), static_cast<double>(p.u), static_cast<double>(p.v), towards});
            }
        }
        for (int look = 0; look < looks * looks; ++look) {
            depth_.assign(pixels, -std::numeric_limits<double>::infinity());
            seen_.assign(pixels * 4, 0);
            const double dx = (look % looks + 0.5) / looks, dy = (look / looks + 0.5) / looks;
            for (std::size_t n = 0; n < model.parts.size(); ++n)
                part(model.parts[n], corners[n], pictures, dx, dy);
            for (std::size_t i = 0; i < sums_.size(); ++i)
                sums_[i] = static_cast<std::uint16_t>(sums_[i] + seen_[i]);
        }
        content::image out;
        out.format = content::pixel_format::rgba8;
        out.width = width_, out.height = height_;
        out.pixels.assign(pixels * 4, 0);
        for (std::size_t i = 0; i < pixels; ++i) {
            const int there = sums_[i * 4 + 3];
            if (there == 0)
                continue;
            for (std::size_t ch = 0; ch < 3; ++ch)
                out.pixels[i * 4 + ch] =
                    static_cast<std::uint8_t>((sums_[i * 4 + ch] + there / 2) / there);
            constexpr int all = looks * looks;
            out.pixels[i * 4 + 3] = static_cast<std::uint8_t>((there * 255 + all / 2) / all);
        }
        return out;
    }

private:
    struct corner {
        vec at{};
        double u = 0, v = 0, towards = 0;
    };

    void part(const mesh_model::part& of, const std::vector<corner>& corners,
              std::vector<picture_levels>& pictures, double dx, double dy) {
        auto* const picture =
            of.texture >= 0 && static_cast<std::size_t>(of.texture) < pictures.size()
                ? &pictures[static_cast<std::size_t>(of.texture)]
                : nullptr;
        for (std::size_t t = 0; t + 2 < of.indices.size(); t += 3) {
            if (std::max({of.indices[t], of.indices[t + 1], of.indices[t + 2]}) >= corners.size())
                continue;
            triangle(of, corners[of.indices[t]], corners[of.indices[t + 1]],
                     corners[of.indices[t + 2]], picture, dx, dy);
        }
    }

    void triangle(const mesh_model::part& of, const corner& a, const corner& b, const corner& c,
                  picture_levels* picture, double dx, double dy) {
        const double area =
            (b.at[0] - a.at[0]) * (c.at[1] - a.at[1]) - (b.at[1] - a.at[1]) * (c.at[0] - a.at[0]);
        if (area == 0 || !std::isfinite(area))
            return;
        // (Pixel x is looked at `dx` from its left edge.)
        const double off_x = left_ + dx, off_y = top_ + dy;
        const auto first = [](double v) { return std::max(0, static_cast<int>(std::ceil(v))); };
        const auto last = [](double v, int size) {
            return std::min(size - 1, static_cast<int>(std::floor(v)));
        };
        const int x0 = first(std::min({a.at[0], b.at[0], c.at[0]}) - off_x),
                  x1 = last(std::max({a.at[0], b.at[0], c.at[0]}) - off_x, width_),
                  y0 = first(std::min({a.at[1], b.at[1], c.at[1]}) - off_y),
                  y1 = last(std::max({a.at[1], b.at[1], c.at[1]}) - off_y, height_);
        // (How many of its picture's pixels lie under one look: the pictures of a model are often
        // far larger than the sprite.)
        double spread = 0;
        if (picture)
            spread = std::abs((b.u - a.u) * (c.v - a.v) - (b.v - a.v) * (c.u - a.u)) /
                     std::abs(area) / (looks * looks);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const double px = x + off_x, py = y + off_y;
                const double to_b =
                    ((px - a.at[0]) * (c.at[1] - a.at[1]) - (py - a.at[1]) * (c.at[0] - a.at[0])) /
                    area;
                const double to_c =
                    ((b.at[0] - a.at[0]) * (py - a.at[1]) - (b.at[1] - a.at[1]) * (px - a.at[0])) /
                    area;
                if (!(to_b >= 0 && to_c >= 0 && to_b + to_c <= 1))
                    continue;
                const auto mix = [&](double of_a, double of_b, double of_c) {
                    return of_a + (of_b - of_a) * to_b + (of_c - of_a) * to_c;
                };
                const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                               static_cast<std::size_t>(x);
                const double depth = mix(a.at[2], b.at[2], c.at[2]);
                if (!(depth > depth_[i]))
                    continue;
                std::array<float, 4> painted{1, 1, 1, 1};
                if (picture)
                    painted = picture->at(mix(a.u, b.u, c.u), mix(a.v, b.v, c.v), spread);
                if (of.cutoff > 0 && painted[3] * of.colour[3] < of.cutoff)
                    continue;
                depth_[i] = depth;
                const double towards = mix(a.towards, b.towards, c.towards);
                auto* const to = &seen_[i * 4];
                to[3] = 1;
                if (of.stepped(true)) {
                    const auto colour = render::face_colour(of, true, towards);
                    std::ranges::copy(colour, to);
                    continue;
                }
                const auto shade = static_cast<float>(
                    of.lamp ? 1.0
                            : std::min(1.0, everywhere_ + strength_ * std::max(0.0, towards)));
                for (std::size_t ch = 0; ch < 3; ++ch)
                    to[ch] = static_cast<std::uint8_t>(std::lround(
                        std::clamp(painted[ch] * of.colour[ch] * shade, 0.0f, 1.0f) * 255.0f));
            }
    }

    int width_, height_, left_, top_;
    double strength_, everywhere_;
    vec to_light_{};
    std::vector<double> depth_;
    std::vector<std::uint8_t> seen_;
    std::vector<std::uint16_t> sums_;
};

/// One clip as it is drawn: the moment of each frame and its ticks.
struct drawn_clip {
    const sprite_clip* asked = nullptr;
    std::string tag;
    std::vector<double> at;
    std::vector<int> ticks;
    std::vector<std::pair<int, std::string>> events; ///< by frame of the clip
};

core::result<void> in_range(double value, double least, double most, const char* what,
                            const char* example) {
    if (value >= least && value <= most)
        return {};
    return refuse(core::tr("model_sprite.out_of_range", {core::tr(what), written(least),
                                                         written(most), written(value), example}));
}

/// The names of the model's clips, as they are listed to a person.
std::string names_of(const formats::gltf_model& model) {
    std::string out;
    if (model.motion)
        for (const auto& clip : model.motion->clips)
            out += (out.empty() ? "" : ", ") + clip.name;
    return out;
}

core::result<void> judge(const model_sprite_order& o, const formats::gltf_model& model) {
    for (const auto& ok :
         {in_range(o.down, -90, 90, "model_sprite.down", "30"),
          in_range(o.frames_a_second, 0.1, ticks_a_second, "model_sprite.rate", "12"),
          o.scale ? in_range(*o.scale, 1e-6, 1e6, "model_sprite.scale", "40")
                  : in_range(o.height, 1, limits::side, "model_sprite.height", "96"),
          in_range(o.light.round, -360, 360, "model_sprite.light_round", "-45"),
          in_range(o.light.up, -90, 90, "model_sprite.light_up", "35"),
          in_range(o.light.strength, 0, 1000, "model_sprite.light_strength", "65"),
          in_range(o.light.everywhere, 0, 100, "model_sprite.light_everywhere", "35")})
        if (!ok)
            return ok;
    for (const auto& way : o.ways)
        if (auto ok = in_range(way.turn, -360, 360, "model_sprite.turn", "90"); !ok)
            return ok;
    if (o.clips.empty()) {
        const auto names = names_of(model);
        return refuse(names.empty() ? core::tr("model_sprite.no_clip_to_choose")
                                    : core::tr("model_sprite.no_clip_chosen", {names}));
    }
    if (o.ways.empty())
        return refuse(core::tr("model_sprite.no_way_chosen"));
    return {};
}

core::result<drawn_clip> timed(const sprite_clip& asked, const formats::gltf_model& model,
                               double rate) {
    drawn_clip out;
    out.asked = &asked;
    out.tag = asked.tag.empty() ? asked.clip : asked.tag;
    if (!plain_name(out.tag))
        return refuse(core::tr("model_sprite.tag_not_plain", {out.tag}));
    if (asked.clip.empty()) {
        out.at = {0};
        out.ticks = {static_cast<int>(ticks_a_second)};
        return out;
    }
    if (!model.motion || model.motion->clips.empty())
        return refuse(
            model.motion_fault.empty()
                ? core::tr("model_sprite.model_has_no_clips", {asked.clip})
                : core::tr("model_sprite.clips_cannot_be_read", {asked.clip, model.motion_fault}));
    const auto* const clip = model.motion->clip(asked.clip);
    if (!clip)
        return refuse(core::tr("model_sprite.model_has_no_clip", {asked.clip, names_of(model)}));
    const double seconds = std::max(0.0, clip->seconds);
    const double steps = std::max(1.0, std::floor(seconds * rate + 0.5));
    if (!(steps < limits::frames))
        return refuse(
            core::tr("model_sprite.clip_too_long", {asked.clip, written(seconds), written(rate),
                                                    std::to_string(limits::frames)}));
    // (One that is played once shows its last moment too, as long as any other.)
    const int count = static_cast<int>(steps) + (asked.once && seconds > 0 ? 1 : 0);
    long long given = 0;
    for (int k = 0; k < count; ++k) {
        out.at.push_back(std::min(seconds, seconds * k / steps));
        const auto end = static_cast<long long>(std::floor(
            seconds > 0 ? seconds * (k + 1) / steps * ticks_a_second + 0.5 : ticks_a_second));
        out.ticks.push_back(static_cast<int>(std::max(1LL, end - given)));
        given += out.ticks.back();
    }
    for (const auto& moment : asked.moments) {
        if (!(moment.seconds >= 0 && moment.seconds <= seconds))
            return refuse(
                core::tr("model_sprite.moment_outside_clip",
                         {moment.name, written(moment.seconds), asked.clip, written(seconds)}));
        if (!plain_name(moment.name))
            return refuse(core::tr("model_sprite.moment_not_plain", {moment.name}));
        // (The end of a clip that goes round is its start.)
        int frame = 0;
        if (asked.once || moment.seconds < seconds)
            while (frame + 1 < count && out.at[static_cast<std::size_t>(frame + 1)] <=
                                            moment.seconds + 1e-9 * std::max(1.0, seconds))
                ++frame;
        for (const auto& [taken, name] : out.events)
            if (taken == frame)
                return refuse(core::tr("model_sprite.moments_on_one_frame",
                                       {name, moment.name, asked.clip, written(rate)}));
        out.events.emplace_back(frame, moment.name);
    }
    std::ranges::sort(out.events);
    return out;
}

/// What is drawn of `model` at a moment of a clip (the model itself where nothing of it moves).
const mesh_model& posed(const mesh_model& model, const sprite_clip& clip, double seconds,
                        posed_mesh& into) {
    model_pose pose;
    pose.clip = clip.clip;
    pose.seconds = seconds;
    if (clip.clip.empty() || !model.rig || !pose_mesh(model, model.rig->motion.get(), pose, into))
        return model;
    return into.model;
}

} // namespace

std::optional<double> turn_of_way(std::string_view way) {
    constexpr std::array<std::string_view, 8> ways{"s", "se", "e", "ne", "n", "nw", "w", "sw"};
    const auto at = std::ranges::find(ways, way);
    if (at == ways.end())
        return std::nullopt;
    return 45.0 * static_cast<double>(at - ways.begin());
}

core::result<model_sprite> sprite_of_model(const formats::gltf_model& model,
                                           const model_sprite_order& order) {
    if (auto ok = judge(order, model); !ok)
        return std::unexpected(ok.error());
    std::vector<drawn_clip> clips;
    std::set<std::string> tags;
    std::size_t count = 0;
    for (const auto& asked : order.clips) {
        auto clip = timed(asked, model, order.frames_a_second);
        if (!clip)
            return std::unexpected(clip.error());
        for (const auto& way : order.ways) {
            const auto tag = way.name.empty() ? clip->tag : clip->tag + "_" + way.name;
            if (!plain_name(tag))
                return refuse(core::tr("model_sprite.tag_not_plain", {tag}));
            if (!tags.insert(tag).second)
                return refuse(core::tr("model_sprite.two_of_one_tag", {tag}));
        }
        count += clip->at.size() * order.ways.size();
        clips.push_back(std::move(*clip));
    }
    if (count > static_cast<std::size_t>(limits::frames))
        return refuse(core::tr("model_sprite.too_many_frames",
                               {std::to_string(count), std::to_string(limits::frames)}));
    if (tags.size() > static_cast<std::size_t>(limits::tags))
        return refuse(core::tr("model_sprite.too_many_tags",
                               {std::to_string(tags.size()), std::to_string(limits::tags)}));

    model_sprite out;
    const auto mesh = make_mesh_model(model, 1.0f, &out.says);
    if (!mesh.box)
        return refuse(core::tr("model_sprite.nothing_to_draw"));
    const auto& lo = mesh.box->lo;
    const auto& hi = mesh.box->hi;
    const auto half = [&](std::size_t k) {
        return (static_cast<double>(lo[k]) + static_cast<double>(hi[k])) / 2;
    };
    const double tall = static_cast<double>(hi[1]) - static_cast<double>(lo[1]);
    if (!order.scale && !(tall > 0 && order.height / tall <= 1e12))
        return refuse(core::tr("model_sprite.model_is_flat"));
    const double scale = order.scale ? *order.scale : order.height / tall;
    const vec origin =
        order.origin_at_feet ? vec{half(0), static_cast<double>(lo[1]), half(2)} : vec{0, 0, 0};

    // How much room its frames need, all of them, from every side.
    vec least{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), 0},
        most{-least[0], -least[1], 0};
    posed_mesh pose;
    std::vector<viewer> viewers;
    for (const auto& way : order.ways)
        viewers.emplace_back(way.turn, order.down, scale, origin);
    for (const auto& clip : clips)
        for (const double at : clip.at) {
            const auto& stands = posed(mesh, *clip.asked, at, pose);
            for (const auto& from : viewers)
                for (const auto& part : stands.parts)
                    for (const auto index : part.indices) {
                        if (index >= part.points.size())
                            continue;
                        const auto p = from.place(part.points[index]);
                        for (std::size_t k = 0; k < 2; ++k) {
                            least[k] = std::min(least[k], p[k]);
                            most[k] = std::max(most[k], p[k]);
                        }
                    }
        }
    const double left = std::floor(least[0]), top = std::floor(least[1]);
    const double wide = std::max(1.0, std::ceil(most[0]) - left),
                 high = std::max(1.0, std::ceil(most[1]) - top);
    if (!(wide <= limits::side && high <= limits::side))
        return refuse(core::tr("model_sprite.frame_too_large",
                               {written(wide), written(high), std::to_string(limits::side)}));
    if (!(std::abs(left) <= limits::place && std::abs(top) <= limits::place))
        return refuse(core::tr("model_sprite.far_from_origin"));
    const int width = static_cast<int>(wide), height = static_cast<int>(high);
    const auto grid = supply::grid_of(static_cast<int>(count), width, height);
    if (!grid || static_cast<long long>(count) * width * height > limits::pixels)
        return refuse(core::tr("model_sprite.sheet_too_large",
                               {std::to_string(count), std::to_string(width),
                                std::to_string(height), std::to_string(limits::side)}));

    std::vector<picture_levels> pictures;
    for (const auto& picture : mesh.textures)
        pictures.emplace_back(picture);
    drawing on(width, height, static_cast<int>(left), static_cast<int>(top), order.light);
    auto& sheet = out.sheet;
    for (const auto& clip : clips)
        for (std::size_t w = 0; w < order.ways.size(); ++w) {
            const auto& way = order.ways[w];
            animation::sprite_tag tag;
            tag.name = way.name.empty() ? clip.tag : clip.tag + "_" + way.name;
            tag.from = static_cast<int>(sheet.frames.size());
            tag.repeat = clip.asked->once ? 1 : 0;
            for (const auto& [frame, name] : clip.events)
                tag.events.push_back({tag.from + frame, name});
            for (std::size_t k = 0; k < clip.at.size(); ++k) {
                const auto drawn =
                    on.draw(posed(mesh, *clip.asked, clip.at[k], pose), pictures, viewers[w]);
                animation::sprite_frame f;
                f.w = width, f.h = height; // (the frame alone is the sheet it is taken from)
                animation::take_full_colour(f, drawn, nullptr);
                const int n = static_cast<int>(sheet.frames.size());
                f.x = n % grid->columns * width, f.y = n / grid->columns * height;
                f.origin_x = -static_cast<int>(left), f.origin_y = -static_cast<int>(top);
                f.ticks = clip.ticks[k];
                sheet.frames.push_back(std::move(f));
            }
            tag.to = static_cast<int>(sheet.frames.size()) - 1;
            sheet.tags.push_back(std::move(tag));
        }
    // (Over its middle, as tall as it stands: where the words of a figure in a room go.)
    render::gpu_vertex over;
    over.x = static_cast<float>(origin[0]), over.y = hi[1], over.z = static_cast<float>(origin[2]);
    const auto head = viewers.front().place(over);
    const auto within = [](double v) {
        return static_cast<int>(
            std::clamp(std::floor(v), -double{limits::place}, double{limits::place}));
    };
    sheet.points.push_back({"head",
                            {{0, static_cast<int>(sheet.frames.size()) - 1, within(head[0] - left),
                              within(head[1] - top)}}});
    std::ranges::sort(sheet.tags, {}, &animation::sprite_tag::name);
    return out;
}

} // namespace starspeed::games::present
