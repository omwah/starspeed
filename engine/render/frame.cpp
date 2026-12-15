#include "render/frame.h"

#include "core/frame_stages.h"
#include "render/raster.h"

#include <algorithm>
#include <cstring>
#include <utility>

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

void mesh_layer::start(int width, int height) {
    picture_.width = std::max(0, width);
    picture_.height = std::max(0, height);
    picture_.format = content::pixel_format::rgba8;
    picture_.pal.reset();
    picture_.pixels.assign(static_cast<std::size_t>(picture_.width) *
                               static_cast<std::size_t>(picture_.height) * 4,
                           0);
    passes_.clear();
    painted_ = false;
}

const content::image& mesh_layer::picture() {
    if (!picture_.pixels.empty())
        for (const auto& p : passes_)
            if (p.paint) {
                p.paint(p, picture_.pixels.data(), picture_.width, picture_.height, depth_);
                painted_ = true;
            }
    passes_.clear();
    return picture_;
}

bool mesh_layer::all_on_gpu() const {
    return !painted_ && std::ranges::all_of(passes_, [](const pass& p) { return p.on_gpu; });
}

void mesh_layer::paint_into(content::image& out) const {
    out = picture_;
    if (out.pixels.empty())
        return;
    std::vector<float> depth;
    for (const auto& p : passes_)
        if (p.paint)
            p.paint(p, out.pixels.data(), out.width, out.height, depth);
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

void execute_software(const frame& f, content::image& out) {
    if (f.picture) {
        out = *f.picture;
        return;
    }
    std::vector<std::uint8_t> index(f.under.index.begin(), f.under.index.end());
    std::vector<std::uint8_t> marks(f.under.marks.begin(), f.under.marks.end());
    std::vector<std::uint8_t> rgba(f.under.rgba.begin(), f.under.rgba.end());
    if (f.meshes) {
        const auto pixels = static_cast<std::size_t>(std::max(0, f.width)) *
                            static_cast<std::size_t>(std::max(0, f.height));
        if (index.size() < pixels || marks.size() < pixels || rgba.size() < pixels * 4)
            return composite_planes(f.width, f.height, index, marks, rgba, f.palette, out);
        content::image layer;
        f.meshes->paint_into(layer);
        if (layer.valid() && layer.format == content::pixel_format::rgba8)
            for_layer_pixels(
                layer, f.meshes_at, f.width, [&](std::size_t at, int, const std::uint8_t* c) {
                    blend_into(index[at], marks[at], &rgba[at * 4], c, f.meshes_palette);
                });
        merge_over({index.data(), marks.data(), rgba.data(), f.width, f.height}, f);
    }
    composite_planes(f.width, f.height, index, marks, rgba, f.palette, out);
}

void draw_layer_passes(const frame& f) {
    if (!f.meshes)
        return;
    for (const auto& pass : f.meshes->passes())
        if (!pass.on_gpu) {
            core::count_cpu_layer();
            break;
        }
    (void)f.meshes->picture();
}

void renderer::place_layer(const view& v, int x, int y, int w, int h, mesh_layer& layer) {
    draw_sprite_scaled(v, x, y, w, h, layer.picture());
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
