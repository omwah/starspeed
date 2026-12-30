#include "render/frame.h"

#include "core/frame_stages.h"
#include "core/work_pool.h"
#include "render/panes.h"
#include "render/particles.h"
#include "render/raster.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace starspeed::render {

namespace {

/// One channel of `top` laid over `under` with coverage `alpha` (0..255), rounded.
std::uint8_t mix(int top, int under, int alpha) {
    return static_cast<std::uint8_t>((top * alpha + under * (255 - alpha) + 127) / 255);
}

/// The palette as 32-bit pixels (red, green, blue, opaque, in that order in memory), to be looked
/// up a pixel at a time.
std::array<std::uint32_t, 256> palette_pixels(const content::palette& pal) {
    std::array<std::uint32_t, 256> table;
    for (std::size_t c = 0; c < table.size(); ++c) {
        const auto colour = pal.colors[c];
        const std::uint8_t bytes[4] = {colour.r, colour.g, colour.b, 255};
        std::memcpy(&table[c], bytes, sizeof bytes);
    }
    return table;
}

} // namespace

std::array<double, 2> sample_place(int sample, int samples) {
    static constexpr std::array<std::array<int, 2>, 4> four{{{-2, -6}, {6, -2}, {-6, 2}, {2, 6}}};
    static constexpr std::array<std::array<int, 2>, 8> eight{
        {{1, -3}, {-1, 3}, {5, 1}, {-3, -5}, {-5, 5}, {-7, -1}, {3, 7}, {7, -7}}};
    if (samples <= 1 || sample < 0 || sample >= samples)
        return {0.0, 0.0};
    if (samples == 4 || samples == 8) {
        const auto& at = samples == 4 ? four[static_cast<std::size_t>(sample)]
                                      : eight[static_cast<std::size_t>(sample)];
        return {at[0] / 16.0, at[1] / 16.0};
    }
    // (Across in even steps; down by the digits of the sample's number in base two, turned about.)
    double down = 0, part = 0.5;
    for (int n = sample; n > 0; n /= 2, part /= 2)
        down += (n % 2) * part;
    return {(sample + 0.5) / samples - 0.5, down + 0.5 / samples - 0.5};
}

void mesh_layer::start(int width, int height, int samples) {
    picture_.width = std::max(0, width);
    picture_.height = std::max(0, height);
    picture_.format = content::pixel_format::rgba8;
    picture_.pal.reset();
    picture_.pixels.assign(static_cast<std::size_t>(picture_.width) *
                               static_cast<std::size_t>(picture_.height) * 4,
                           0);
    passes_.clear();
    painted_ = false;
    holds_indices_ = false;
    samples_ = std::max(1, samples);
    // (The samples' pictures are large: those a layer of fewer samples does not draw are let go.)
    if (drawn_.size() > static_cast<std::size_t>(samples_ > 1 ? samples_ : 0)) {
        drawn_.resize(static_cast<std::size_t>(samples_ > 1 ? samples_ : 0));
        drawn_.shrink_to_fit();
    }
    whole_ = nullptr;
}

namespace {

/// Draws `p` on `rgba` (`width` x `height`): at once, or for a pass of indices on `scratch`, each
/// pixel it draws then laid on opaque in its index's colour in `pal`.
void paint_pass(const mesh_layer::pass& p, std::uint8_t* rgba, int width, int height,
                std::vector<float>& depth, std::vector<std::uint8_t>& scratch,
                const content::palette& pal) {
    if (!p.indices) {
        p.paint(p, rgba, width, height, depth);
        return;
    }
    const auto bytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    scratch.assign(bytes, 0);
    p.paint(p, scratch.data(), width, height, depth);
    for (std::size_t i = 0; i < bytes; i += 4) {
        if (scratch[i + 3] == 0)
            continue;
        const auto c = pal.colors[scratch[i]];
        rgba[i] = c.r, rgba[i + 1] = c.g, rgba[i + 2] = c.b, rgba[i + 3] = 255;
    }
}

} // namespace

void mesh_layer::paint_particles_of(const pass& p, const std::vector<float>& depth,
                                    particle_picture& particles) const {
    // (A pass that left no depths, one a GPU drew and gave back alone, has its panes and particles
    // left out: nothing would hide them.)
    if ((p.particles.empty() && p.panes.empty()) ||
        (!p.particles_alone && depth.size() < picture_.pixels.size() / 4))
        return;
    const auto box = around(panes_box(p.panes, p.scissor), particles_box(p.particles, p.scissor));
    if (box.w <= 0)
        return;
    if (particles.rgba.size() != picture_.pixels.size())
        particles.rgba.assign(picture_.pixels.size(), 0);
    const auto hidden =
        p.particles_alone ? std::span<const float>() : std::span<const float>(depth);
    paint_panes(p.panes, p.scissor, hidden, particles.rgba.data(), picture_.width, picture_.height);
    paint_particles(p.particles, p.scissor, hidden, particles.rgba.data(), picture_.width,
                    picture_.height);
    particles.box = around(particles.box, box);
}

void mesh_layer::lay_particles_of(particle_picture& particles, std::uint8_t* rgba) const {
    const auto box = std::exchange(particles.box, {});
    if (box.w > 0)
        lay_particles(particles.rgba.data(), rgba, picture_.width, picture_.height, box);
}

void mesh_layer::paint_samples(std::uint8_t* rgba, std::vector<sample_picture>& drawn) const {
    if (whole_ && all_on_gpu() && whole_(*this, rgba))
        return;
    const auto width = static_cast<std::size_t>(picture_.width);
    const auto bytes = width * static_cast<std::size_t>(picture_.height) * 4;
    // (A pass of a GPU's asks its device for its pixels, and so is drawn on this thread.)
    const bool here = std::ranges::any_of(passes_, [](const pass& p) { return p.on_gpu; });
    if (drawn.size() < static_cast<std::size_t>(samples_))
        drawn.resize(static_cast<std::size_t>(samples_));
    const auto one = [&](int s) {
        auto& own = drawn[static_cast<std::size_t>(s)];
        own.rgba.assign(bytes, 0);
        for (const auto& p : passes_)
            if (p.paint && p.in_sample(s)) {
                paint_pass(p, own.rgba.data(), picture_.width, picture_.height, own.depth,
                           own.scratch, palette_);
                if (s == std::max(0, p.sample))
                    paint_particles_of(p, own.depth, own.particles);
            }
    };
    if (here)
        for (int s = 0; s < samples_; ++s)
            one(s);
    else
        core::share_work(samples_, one);
    // The mean, a band of rows at a time, in whole numbers, as average.frag works it out.
    constexpr int band = 32;
    const auto n = static_cast<std::uint32_t>(samples_);
    core::share_work((picture_.height + band - 1) / band, [&](int which) {
        const auto from = static_cast<std::size_t>(which) * band * width * 4;
        const auto to = std::min(bytes, from + band * width * 4);
        for (std::size_t i = from; i < to; i += 4) {
            std::array<std::uint32_t, 3> sum{};
            std::uint32_t drew = 0;
            for (std::uint32_t s = 0; s < n; ++s) {
                const auto* at = drawn[s].rgba.data() + i;
                if (at[3] == 0)
                    continue;
                sum[0] += at[0], sum[1] += at[1], sum[2] += at[2];
                ++drew;
            }
            if (drew == 0)
                continue;
            for (std::size_t ch = 0; ch < 3; ++ch)
                rgba[i + ch] = static_cast<std::uint8_t>((sum[ch] + drew / 2) / drew);
            rgba[i + 3] = static_cast<std::uint8_t>((drew * 255 + n / 2) / n);
        }
    });
    // (Once, over the mean.)
    for (int s = 0; s < samples_; ++s)
        lay_particles_of(drawn[static_cast<std::size_t>(s)].particles, rgba);
}

namespace {

/// Each pixel drawn of a picture of indices put in its colour in `pal`.
void show_indices(std::vector<std::uint8_t>& rgba, const content::palette& pal) {
    for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
        if (rgba[i + 3] == 0)
            continue;
        const auto c = pal.colors[rgba[i]];
        rgba[i] = c.r, rgba[i + 1] = c.g, rgba[i + 2] = c.b;
    }
}

} // namespace

bool mesh_layer::indices_only() const {
    return samples_ <= 1 && (holds_indices_ || (!painted_ && !passes_.empty())) &&
           std::ranges::all_of(passes_, [](const pass& p) { return p.indices; });
}

namespace {

/// Told of a layer about to be drawn with a pass of the processor's.
void note_processor_passes(std::span<const mesh_layer::pass> passes) {
    if (std::ranges::any_of(passes, [](const mesh_layer::pass& p) { return !p.on_gpu; }))
        core::count_cpu_layer();
}

} // namespace

const content::image& mesh_layer::index_picture() {
    note_processor_passes(passes_);
    for (const auto& p : passes_)
        if (p.paint && !picture_.pixels.empty())
            p.paint(p, picture_.pixels.data(), picture_.width, picture_.height, depth_);
    passes_.clear();
    painted_ = holds_indices_ = true;
    return picture_;
}

void mesh_layer::paint_indices_into(content::image& out) const {
    out = picture_;
    std::vector<float> depth;
    for (const auto& p : passes_)
        if (p.paint && !out.pixels.empty())
            p.paint(p, out.pixels.data(), out.width, out.height, depth);
}

const content::image& mesh_layer::picture() {
    note_processor_passes(passes_);
    if (std::exchange(holds_indices_, false))
        show_indices(picture_.pixels, palette_);
    if (samples_ > 1 && !passes_.empty() && !picture_.pixels.empty()) {
        paint_samples(picture_.pixels.data(), drawn_);
        painted_ = true;
        passes_.clear();
        return picture_;
    }
    if (!picture_.pixels.empty() && !passes_.empty() && whole_ && all_on_gpu() &&
        whole_(*this, picture_.pixels.data())) {
        painted_ = true;
        passes_.clear();
        return picture_;
    }
    if (!picture_.pixels.empty()) {
        for (const auto& p : passes_)
            if (p.paint) {
                paint_pass(p, picture_.pixels.data(), picture_.width, picture_.height, depth_,
                           indices_, palette_);
                paint_particles_of(p, depth_, particles_);
                painted_ = true;
            }
        lay_particles_of(particles_, picture_.pixels.data());
    }
    passes_.clear();
    return picture_;
}

void mesh_layer::fill(const std::array<std::uint8_t, 4>& rgba) {
    for (std::size_t i = 0; i + 3 < picture_.pixels.size(); i += 4)
        std::memcpy(&picture_.pixels[i], rgba.data(), 4);
    holds_indices_ = false;
    if (!picture_.pixels.empty())
        painted_ = true;
}

bool mesh_layer::all_on_gpu() const {
    return !painted_ && std::ranges::all_of(passes_, [](const pass& p) { return p.on_gpu; });
}

void mesh_layer::paint_into(content::image& out) const {
    out = picture_;
    if (out.pixels.empty())
        return;
    if (holds_indices_)
        show_indices(out.pixels, palette_);
    if (samples_ > 1) {
        std::vector<sample_picture> drawn;
        if (!passes_.empty())
            paint_samples(out.pixels.data(), drawn);
        return;
    }
    if (!passes_.empty() && whole_ && all_on_gpu() && whole_(*this, out.pixels.data()))
        return;
    std::vector<float> depth;
    std::vector<std::uint8_t> scratch;
    particle_picture particles;
    for (const auto& p : passes_)
        if (p.paint) {
            paint_pass(p, out.pixels.data(), out.width, out.height, depth, scratch, palette_);
            paint_particles_of(p, depth, particles);
        }
    lay_particles_of(particles, out.pixels.data());
}

void blend_into(std::uint8_t& index, std::uint8_t& mark, std::uint8_t* d, const std::uint8_t* c,
                const content::palette& pal) {
    if (c[3] == 255) {
        d[0] = c[0], d[1] = c[1], d[2] = c[2];
    } else {
        std::uint8_t under[3] = {d[0], d[1], d[2]};
        if (mark) {
            const auto shown = pal.colors[index];
            under[0] = shown.r, under[1] = shown.g, under[2] = shown.b;
        }
        for (std::size_t ch = 0; ch < 3; ++ch)
            d[ch] = mix(c[ch], under[ch], c[3]);
    }
    d[3] = 255;
    index = 0;
    mark = 0;
}

std::optional<layer_place> place_of_layer(const view& fine, int x, int y, int layer_w, int layer_h,
                                          int page_w, int page_h) {
    const auto c = raster::clip(fine.max_x, fine.max_y, x, y, layer_w, layer_h);
    if (!c)
        return std::nullopt;
    const int cols = layer_w - c->left - c->right, rows = layer_h - c->top - c->bottom;
    if (cols <= 0 || rows <= 0)
        return std::nullopt;
    // (What lies inside the window, held to the page.)
    const int px = fine.origin_x + x + c->left, py = fine.origin_y + y + c->top;
    const int skip_x = std::max(0, -px), skip_y = std::max(0, -py);
    layer_place at;
    at.x = px + skip_x;
    at.y = py + skip_y;
    at.from_x = c->left + skip_x;
    at.from_y = c->top + skip_y;
    at.w = std::max(0, std::min(cols, page_w - px) - skip_x);
    at.h = std::max(0, std::min(rows, page_h - py) - skip_y);
    return at;
}

void lay_indices(const plane_refs& page, const content::image& layer, const layer_place& place) {
    for_layer_pixels(layer, place, page.width, [&](std::size_t at, int, const std::uint8_t* c) {
        page.index[at] = c[0];
        page.marks[at] = 1;
    });
}

void merge_over(const plane_refs& page, const frame& f) {
    const auto pixels = std::min({static_cast<std::size_t>(std::max(0, page.width)) *
                                      static_cast<std::size_t>(std::max(0, page.height)),
                                  f.covers.size(), f.over.index.size(), f.over.marks.size(),
                                  f.over.rgba.size() / 4});
    // (The colours waiting first, in the order they were laid: a pixel that took an index after
    // them takes it below.)
    for (const auto& b : f.blends) {
        if (b.at >= pixels)
            continue;
        const auto held = f.covers[b.at];
        if (held == cover::blends || held == cover::blends_then_index)
            blend_into(page.index[b.at], page.marks[b.at], page.rgba + b.at * 4, b.rgba.data(),
                       f.palette);
    }
    const auto width = static_cast<std::size_t>(std::max(0, page.width));
    const auto from = std::min(pixels, static_cast<std::size_t>(std::max(0, f.over_top)) * width);
    const auto to = std::min(pixels, static_cast<std::size_t>(std::max(0, f.over_bottom)) * width);
    for (std::size_t i = from; i < to; ++i) {
        switch (f.covers[i]) {
        case cover::none:
        case cover::blends:
            break;
        case cover::index:
        case cover::blends_then_index:
            page.index[i] = f.over.index[i];
            page.marks[i] = f.over.marks[i];
            break;
        case cover::whole:
            page.index[i] = f.over.index[i];
            page.marks[i] = f.over.marks[i];
            std::memcpy(page.rgba + i * 4, f.over.rgba.data() + i * 4, 4);
            break;
        }
    }
}

void composite_planes(int width, int height, std::span<const std::uint8_t> index,
                      std::span<const std::uint8_t> marks, std::span<const std::uint8_t> rgba,
                      const content::palette& pal, content::image& out) {
    out.width = std::max(0, width);
    out.height = std::max(0, height);
    out.format = content::pixel_format::rgba8;
    out.pal.reset();
    const auto total = static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height);
    out.pixels.resize(total * 4);
    const auto count = std::min({total, index.size(), marks.size(), rgba.size() / 4});
    const auto table = palette_pixels(pal);
    auto* dst = out.pixels.data();
    for (std::size_t i = 0; i < count; ++i) {
        if (marks[i]) {
            std::memcpy(dst + i * 4, &table[index[i]], 4);
        } else {
            std::memcpy(dst + i * 4, rgba.data() + i * 4, 4);
            dst[i * 4 + 3] = 255;
        }
    }
    for (std::size_t i = count; i < total; ++i) {
        const std::uint8_t black[4] = {0, 0, 0, 255};
        std::memcpy(dst + i * 4, black, sizeof black);
    }
}

void brush_strokes::add(const rect& clip, const brush_stroke& s) {
    if (batches.empty() || batches.back().clip != clip)
        batches.push_back({clip, static_cast<std::uint32_t>(strokes.size()), 0});
    strokes.push_back(s);
    ++batches.back().count;
}

namespace {

/// The unit of `w.units` pixel (`x`, `y`) is in, row-major, or -1 outside them.
std::ptrdiff_t unit_of(const world_brushes& w, int k, int x, int y) {
    const int ux = x / k - w.units.x, uy = y / k - w.units.y;
    if (ux < 0 || uy < 0 || ux >= w.units.w || uy >= w.units.h)
        return -1;
    const auto u = static_cast<std::size_t>(uy) * static_cast<std::size_t>(w.units.w) +
                   static_cast<std::size_t>(ux);
    return u < w.colours.size() ? static_cast<std::ptrdiff_t>(u) : -1;
}

} // namespace

void resolve_world_pixel(const plane_refs& planes, int pixels_per_unit, const world_brushes& w,
                         std::size_t at) {
    const int k = std::max(1, pixels_per_unit);
    if (planes.width <= 0 ||
        at >= static_cast<std::size_t>(planes.width) * static_cast<std::size_t>(planes.height) ||
        !open_pixel(planes.marks[at], planes.rgba + at * 4))
        return;
    const auto across = static_cast<std::size_t>(planes.width);
    const auto u = unit_of(w, k, static_cast<int>(at % across), static_cast<int>(at / across));
    if (u >= 0 && w.colours[static_cast<std::size_t>(u)] != 0)
        planes.index[at] = w.colours[static_cast<std::size_t>(u)];
    planes.marks[at] = 1;
}

void resolve_world(const plane_refs& planes, int pixels_per_unit, const world_brushes& w) {
    const int k = std::max(1, pixels_per_unit);
    const int x0 = std::max(0, w.units.x * k), y0 = std::max(0, w.units.y * k);
    const int x1 = std::min(planes.width, (w.units.x + w.units.w) * k);
    const int y1 = std::min(planes.height, (w.units.y + w.units.h) * k);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(planes.width) +
                            static_cast<std::size_t>(x);
            if (!open_pixel(planes.marks[at], planes.rgba + at * 4))
                continue;
            const auto u = unit_of(w, k, x, y);
            if (u >= 0 && w.colours[static_cast<std::size_t>(u)] != 0)
                planes.index[at] = w.colours[static_cast<std::size_t>(u)];
            planes.marks[at] = 1;
        }
}

void replay_effects(const plane_refs& planes, int pixels_per_unit, const effect_brushes& e) {
    const int k = std::max(1, pixels_per_unit);
    const int units_w = planes.width / k, units_h = planes.height / k;
    // (As the two-plane renderer's put_unit: the block of the unit, its index by the pen, marked.)
    const auto put_unit = [&](int ux, int uy, const pen& p) {
        if (ux < 0 || ux >= units_w || uy < 0 || uy >= units_h)
            return;
        for (int y = uy * k; y < (uy + 1) * k; ++y)
            for (int x = ux * k; x < (ux + 1) * k; ++x) {
                const auto i =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(planes.width) +
                    static_cast<std::size_t>(x);
                auto& dst = planes.index[i];
                switch (p.op) {
                case color_op::replace:
                    dst = p.color;
                    break;
                case color_op::bit_and:
                    dst &= p.color;
                    break;
                case color_op::bit_or:
                    dst |= p.color;
                    break;
                case color_op::bit_xor:
                    dst ^= p.color;
                    break;
                }
                planes.marks[i] = 1;
            }
    };
    for (const auto& c : e.calls) {
        const auto& v = c.v;
        if (!c.line) {
            if (!v.cuts(c.x0, c.y0))
                put_unit(c.x0 + v.origin_x, c.y0 + v.origin_y, c.p);
            continue;
        }
        raster::line(c.x0 + v.origin_x, c.y0 + v.origin_y, c.x1 + v.origin_x, c.y1 + v.origin_y,
                     [&](int x, int y) {
                         if (!v.cuts(x - v.origin_x, y - v.origin_y))
                             put_unit(x, y, c.p);
                     });
    }
}

void execute_software(const frame& f, content::image& out) {
    if (f.picture) {
        out = *f.picture;
        return;
    }
    std::vector<std::uint8_t> index(f.under.index.begin(), f.under.index.end());
    std::vector<std::uint8_t> marks(f.under.marks.begin(), f.under.marks.end());
    std::vector<std::uint8_t> rgba(f.under.rgba.begin(), f.under.rgba.end());
    const auto pixels = static_cast<std::size_t>(std::max(0, f.width)) *
                        static_cast<std::size_t>(std::max(0, f.height));
    const bool whole =
        index.size() >= pixels && marks.size() >= pixels && rgba.size() >= pixels * 4;
    const plane_refs planes{index.data(), marks.data(), rgba.data(), f.width, f.height};
    if (f.world && whole)
        resolve_world(planes, f.pixels_per_unit, *f.world);
    if (f.meshes) {
        if (!whole)
            return composite_planes(f.width, f.height, index, marks, rgba, f.palette, out);
        content::image layer;
        if (f.meshes->indices_only()) {
            f.meshes->paint_indices_into(layer);
            if (layer.valid())
                lay_indices(planes, layer, f.meshes_at);
            layer = {};
        } else {
            f.meshes->paint_into(layer);
        }
        if (!layer.pixels.empty() && layer.valid() && layer.format == content::pixel_format::rgba8)
            for_layer_pixels(
                layer, f.meshes_at, f.width, [&](std::size_t at, int, const std::uint8_t* c) {
                    blend_into(index[at], marks[at], &rgba[at * 4], c, f.meshes_palette);
                });
        if (f.effects)
            replay_effects(planes, f.pixels_per_unit, *f.effects);
        merge_over(planes, f);
    }
    composite_planes(f.width, f.height, index, marks, rgba, f.palette, out);
}

void draw_layer_passes(const frame& f) {
    if (!f.meshes)
        return;
    if (f.meshes->indices_only())
        (void)f.meshes->index_picture();
    else
        (void)f.meshes->picture();
}

std::optional<rect> renderer::draw_sprite_remapped(const view& v, int x, int y, int w, int h,
                                                   const content::image& sprite,
                                                   std::span<const color_index, 256> remap) {
    if (sprite.format != content::pixel_format::indexed8)
        return draw_sprite_scaled(v, x, y, w, h, sprite);
    auto copy = sprite;
    for (auto& p : copy.pixels)
        if (p != 0)
            p = remap[p];
    return draw_sprite_scaled(v, x, y, w, h, copy);
}

color_index nearest_entry(const content::palette& colours, const content::rgb& wanted) {
    std::size_t best = 1;
    int least = std::numeric_limits<int>::max();
    for (std::size_t i = 1; i < colours.colors.size(); ++i) {
        const auto& c = colours.colors[i];
        const int r = c.r - wanted.r, g = c.g - wanted.g, b = c.b - wanted.b;
        if (const int off = r * r + g * g + b * b; off < least)
            least = off, best = i;
    }
    return static_cast<color_index>(best);
}

content::image in_nearest_entries(const content::image& picture, const content::palette& colours) {
    content::image out;
    if (picture.format != content::pixel_format::rgba8 || !picture.valid())
        return out;
    out.width = picture.width, out.height = picture.height;
    out.pal = colours;
    out.pixels.assign(picture.pixels.size() / 4, 0);
    std::unordered_map<std::uint32_t, color_index> known;
    for (std::size_t i = 0; i < out.pixels.size(); ++i) {
        const auto* const p = &picture.pixels[i * 4];
        if (p[3] < 128)
            continue;
        const auto [at, fresh] = known.try_emplace(
            static_cast<std::uint32_t>(p[0] << 16 | p[1] << 8 | p[2]), color_index{0});
        if (fresh)
            at->second = nearest_entry(colours, {p[0], p[1], p[2]});
        out.pixels[i] = at->second;
    }
    return out;
}

void renderer::smooth_line(const view& v, const ink& colour, double x0, double y0, double x1,
                           double y1, double, double) {
    if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1))
        return;
    // (No line is asked for that reaches far off the screen: `line` walks each of its units.)
    const auto unit = [](double at) {
        return static_cast<int>(std::lround(std::clamp(at, -16384.0, 16384.0)));
    };
    view cut = v;
    cut.clip_lines = true;
    const auto entry = colour.own ? nearest_entry(palette(), *colour.own) : colour.entry;
    line(cut, {entry, color_op::replace}, unit(x0), unit(y0), unit(x1), unit(y1));
}

void renderer::smooth_dot(const view& v, const ink& colour, double x, double y, double radius,
                          double) {
    if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 16384 || std::abs(y) > 16384)
        return;
    const int cx = static_cast<int>(std::lround(x)), cy = static_cast<int>(std::lround(y));
    const int r = static_cast<int>(std::lround(std::clamp(radius, 0.0, 4096.0)));
    view cut = v;
    cut.clip_lines = true;
    const auto entry = colour.own ? nearest_entry(palette(), *colour.own) : colour.entry;
    for (int dy = -r; dy <= r; ++dy) {
        const int half = static_cast<int>(std::sqrt(r * r - dy * dy) + .5);
        line(cut, {entry, color_op::replace}, cx - half, cy + dy, cx + half, cy + dy);
    }
}

void renderer::smooth_picture(const view& v, const content::image& picture, double x, double y,
                              double w, double h, double) {
    if (picture.format != content::pixel_format::rgba8 || !picture.valid() || picture.width <= 0 ||
        picture.height <= 0 || !std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 16384 ||
        std::abs(y) > 16384 || !(w > 0) || !(h > 0) || w > 8192 || h > 8192)
        return;
    view cut = v;
    cut.clip_lines = true;
    const double left = x + .5 - w / 2, top = y + .5 - h / 2;
    if (picture_palette_.colors != palette().colors || picture_entries_.size() > 1u << 17) {
        picture_palette_ = palette();
        picture_entries_.clear();
    }
    // (Only the units inside the view are gone through.)
    const int row_end = static_cast<int>(std::min<double>(std::ceil(top + h) - 1, cut.max_y)),
              col_end = static_cast<int>(std::min<double>(std::ceil(left + w) - 1, cut.max_x));
    for (int row = std::max(0, static_cast<int>(std::floor(top))); row <= row_end; ++row)
        for (int col = std::max(0, static_cast<int>(std::floor(left))); col <= col_end; ++col) {
            const double u = (col + .5 - left) / w, t = (row + .5 - top) / h;
            if (u < 0 || t < 0 || u >= 1 || t >= 1)
                continue;
            const auto* c = &picture.pixels[(static_cast<std::size_t>(t * picture.height) *
                                                 static_cast<std::size_t>(picture.width) +
                                             static_cast<std::size_t>(u * picture.width)) *
                                            4];
            if (c[3] < 128)
                continue;
            const auto [known, fresh] =
                picture_entries_.try_emplace(static_cast<std::uint32_t>(c[0]) << 16 |
                                             static_cast<std::uint32_t>(c[1]) << 8 | c[2]);
            if (fresh)
                known->second = nearest_entry(picture_palette_, {c[0], c[1], c[2]});
            plot(cut, {known->second, color_op::replace}, col, row);
        }
}

void renderer::shift_screen(int width, int height, int dx, int dy) {
    if (dx == 0 && dy == 0)
        return;
    // The part of the screen that stays on it after the move, read from where it was.
    const int from_x = std::max(0, -dx), to_x = std::min(width, width - dx);
    const int from_y = std::max(0, -dy), to_y = std::min(height, height - dy);
    const auto scratch = create_page();
    copy_rect({}, 0, 0, width, height, {scratch}, 0, 0);
    fill_rect({}, {0, color_op::replace}, {0, 0, width, height});
    if (from_x < to_x && from_y < to_y)
        copy_rect({scratch}, from_x, from_y, to_x - from_x, to_y - from_y, {}, from_x + dx,
                  from_y + dy);
    destroy_page(scratch);
}

void renderer::place_layer(const view& v, int x, int y, int w, int h, mesh_layer& layer) {
    layer.set_palette(palette());
    draw_sprite_scaled(v, x, y, w, h, layer.picture());
}

void renderer::keep_world(world_brushes& w) {
    for (int y = 0; y < w.units.h; ++y)
        for (int x = 0; x < w.units.w; ++x) {
            const auto u = static_cast<std::size_t>(y) * static_cast<std::size_t>(w.units.w) +
                           static_cast<std::size_t>(x);
            if (u < w.open.size() && u < w.colours.size() && w.open[u] && w.colours[u] != 0)
                fill_rect({}, {w.colours[u], color_op::replace},
                          {w.units.x + x, w.units.y + y, 1, 1});
        }
}

frame renderer::describe_frame() {
    frame f;
    f.picture = &screen_image();
    f.width = f.picture->width;
    f.height = f.picture->height;
    f.palette = palette();
    return f;
}

} // namespace starspeed::render
