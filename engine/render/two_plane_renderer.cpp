#include "render/two_plane_renderer.h"

#include "core/frame_stages.h"
#include "render/raster.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace starspeed::render {

namespace {

/// The offset of pixel (x, y) on a picture `width` pixels across.
std::size_t at(int x, int y, int width) {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
           static_cast<std::size_t>(x);
}

/// One channel of `top` laid over `under` with coverage `alpha` (0..255), rounded.
std::uint8_t mix(int top, int under, int alpha) {
    return static_cast<std::uint8_t>((top * alpha + under * (255 - alpha) + 127) / 255);
}

} // namespace

std::size_t frame_planes::pixel_count() const {
    const auto size = static_cast<std::size_t>(std::max(0, width)) *
                      static_cast<std::size_t>(std::max(0, height));
    return std::min({size, index.size(), indexed.size(), rgba.size() / 4});
}

namespace {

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

/// The planes of a `width` x `height` frame composited into `out`, kept in place (resized, not
/// made again): each pixel in its palette colour or its own, opaque; black where the planes hold
/// no pixel (they may be shorter than the frame).
void composite_planes(int width, int height, std::span<const std::uint8_t> index,
                      std::span<const std::uint8_t> indexed, std::span<const std::uint8_t> rgba,
                      const content::palette& pal, content::image& out) {
    out.width = std::max(0, width);
    out.height = std::max(0, height);
    out.format = content::pixel_format::rgba8;
    out.pal.reset();
    const auto total = static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height);
    out.pixels.resize(total * 4);
    const auto count = std::min({total, index.size(), indexed.size(), rgba.size() / 4});
    const auto table = palette_pixels(pal);
    auto* dst = out.pixels.data();
    for (std::size_t i = 0; i < count; ++i) {
        if (indexed[i]) {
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

} // namespace

void frame_planes::composite_into(content::image& out) const {
    composite_planes(width, height, index, indexed, rgba, pal, out);
}

content::image frame_planes::composite() const {
    content::image out;
    composite_into(out);
    return out;
}

two_plane_renderer::two_plane_renderer(int pixels_per_unit, const core::layout_space& space)
    : k_(std::clamp(pixels_per_unit, 1, max_pixels_per_unit)), width_(0), height_(0) {
    take_size(space);
    pages_.push_back(blank());
}

void two_plane_renderer::take_size(const core::layout_space& space) {
    const int w = std::max(0, space.width), h = std::max(0, space.height);
    const auto bytes = static_cast<unsigned long long>(w) * static_cast<unsigned long long>(k_) *
                       static_cast<unsigned long long>(h) * static_cast<unsigned long long>(k_) * 6;
    if (bytes > max_page_bytes)
        throw std::length_error("render: a page of that size and pixels to a unit is too large");
    width_ = w;
    height_ = h;
}

void two_plane_renderer::begin_frame(const core::layout_space& space) {
    const int wanted = rule_ ? std::clamp(rule_(space), 1, max_pixels_per_unit) : k_;
    if (wanted == k_ && std::max(0, space.width) == width_ && std::max(0, space.height) == height_)
        return;
    const int before = k_;
    k_ = wanted;
    try {
        take_size(space);
    } catch (...) {
        k_ = before;
        throw;
    }
    if (wanted == before) {
        *pages_[0] = std::move(*blank());
        return;
    }
    // (Pages made at another number of pixels to a unit cannot be kept.)
    for (auto& pg : pages_)
        if (pg)
            *pg = std::move(*blank());
}

std::unique_ptr<two_plane_renderer::page_data> two_plane_renderer::blank() const {
    auto pg = std::make_unique<page_data>();
    pg->units_w = width_;
    pg->units_h = height_;
    pg->width = width_ * k_;
    pg->height = height_ * k_;
    const auto size = static_cast<std::size_t>(pg->width) * static_cast<std::size_t>(pg->height);
    pg->index.assign(size, 0);
    pg->indexed.assign(size, 1);
    pg->rgba.assign(size * 4, 0);
    return pg;
}

two_plane_renderer::page_data& two_plane_renderer::page(page_id id) {
    if (id < 0 || static_cast<std::size_t>(id) >= pages_.size() ||
        !pages_[static_cast<std::size_t>(id)])
        throw std::out_of_range("render: no such page");
    return *pages_[static_cast<std::size_t>(id)];
}

const two_plane_renderer::page_data& two_plane_renderer::page(page_id id) const {
    return const_cast<two_plane_renderer*>(this)->page(id);
}

view two_plane_renderer::sized(view v) const {
    const auto& pg = page(v.page);
    if (v.max_x == view::whole_page)
        v.max_x = pg.units_w - 1;
    if (v.max_y == view::whole_page)
        v.max_y = pg.units_h - 1;
    return v;
}

view two_plane_renderer::fine(const view& units) const {
    view v = units;
    v.origin_x = units.origin_x * k_;
    v.origin_y = units.origin_y * k_;
    v.max_x = (units.max_x + 1) * k_ - 1;
    v.max_y = (units.max_y + 1) * k_ - 1;
    return v;
}

page_id two_plane_renderer::create_page() {
    for (std::size_t i = 1; i < pages_.size(); ++i) {
        if (!pages_[i]) {
            pages_[i] = blank();
            return static_cast<page_id>(i);
        }
    }
    pages_.push_back(blank());
    return static_cast<page_id>(pages_.size() - 1);
}

void two_plane_renderer::destroy_page(page_id id) {
    if (id <= 0)
        return; // the screen cannot be destroyed
    page(id);
    pages_[static_cast<std::size_t>(id)].reset();
}

void two_plane_renderer::clear(page_id id, color_index color) {
    auto& pg = page(id);
    std::fill(pg.index.begin(), pg.index.end(), color);
    std::fill(pg.indexed.begin(), pg.indexed.end(), std::uint8_t{1});
    std::fill(pg.rgba.begin(), pg.rgba.end(), std::uint8_t{0});
}

void two_plane_renderer::copy_page(const page_data& from, page_data& to) {
    const int across = std::min(from.width, to.width), down = std::min(from.height, to.height);
    for (int y = 0; y < down; ++y) {
        const auto s = static_cast<std::ptrdiff_t>(at(0, y, from.width));
        const auto d = static_cast<std::ptrdiff_t>(at(0, y, to.width));
        std::copy_n(from.index.begin() + s, across, to.index.begin() + d);
        std::copy_n(from.indexed.begin() + s, across, to.indexed.begin() + d);
        std::copy_n(from.rgba.begin() + s * 4, across * 4, to.rgba.begin() + d * 4);
    }
}

void two_plane_renderer::show(page_id id) {
    if (id == 0)
        return;
    copy_page(page(id), page(0));
}

void two_plane_renderer::swap_with_screen(page_id id) {
    if (id == 0)
        return;
    auto &screen = page(0), &other = page(id);
    if (screen.width == other.width && screen.height == other.height) {
        std::swap(screen.index, other.index);
        std::swap(screen.indexed, other.indexed);
        std::swap(screen.rgba, other.rgba);
        return;
    }
    const auto was = screen;
    copy_page(other, screen);
    copy_page(was, other);
}

void two_plane_renderer::set_palette(int first, std::span<const content::rgb> colors) {
    for (std::size_t i = 0; i < colors.size(); ++i)
        palette_.colors[(static_cast<std::size_t>(first) + i) & 0xFF] = colors[i];
}

color_index two_plane_renderer::get_pixel(page_id id, int x, int y) const {
    const auto& pg = page(id);
    if (x < 0 || x >= pg.units_w || y < 0 || y >= pg.units_h)
        return 0;
    return pg.index[at(x * k_, y * k_, pg.width)];
}

void two_plane_renderer::put_pixel(page_data& pg, int x, int y, const pen& p) {
    if (x < 0 || x >= pg.width || y < 0 || y >= pg.height)
        return;
    const auto i = at(x, y, pg.width);
    auto& dst = pg.index[i];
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
    pg.indexed[i] = 1;
}

void two_plane_renderer::put_unit(page_data& pg, int ux, int uy, const pen& p) {
    if (ux < 0 || ux >= pg.units_w || uy < 0 || uy >= pg.units_h)
        return;
    for (int y = uy * k_; y < (uy + 1) * k_; ++y)
        for (int x = ux * k_; x < (ux + 1) * k_; ++x)
            put_pixel(pg, x, y, p);
}

void two_plane_renderer::blend_pixel(page_data& pg, int x, int y, const std::uint8_t* c) {
    if (x < 0 || x >= pg.width || y < 0 || y >= pg.height || c[3] == 0)
        return;
    const auto i = at(x, y, pg.width);
    auto* d = &pg.rgba[i * 4];
    if (c[3] == 255) {
        d[0] = c[0], d[1] = c[1], d[2] = c[2];
    } else {
        std::uint8_t under[3] = {d[0], d[1], d[2]};
        if (pg.indexed[i]) {
            const auto shown = palette_.colors[pg.index[i]];
            under[0] = shown.r, under[1] = shown.g, under[2] = shown.b;
        }
        for (std::size_t ch = 0; ch < 3; ++ch)
            d[ch] = mix(c[ch], under[ch], c[3]);
    }
    d[3] = 255;
    pg.index[i] = 0;
    pg.indexed[i] = 0;
}

void two_plane_renderer::plot(const view& v, const pen& p, int x, int y) {
    auto& pg = page(v.page);
    if (!v.cuts(x, y))
        put_unit(pg, x + v.origin_x, y + v.origin_y, p);
}

void two_plane_renderer::line(const view& v, const pen& p, int x0, int y0, int x1, int y1) {
    auto& pg = page(v.page);
    raster::line(x0 + v.origin_x, y0 + v.origin_y, x1 + v.origin_x, y1 + v.origin_y,
                 [&](int x, int y) {
                     if (!v.cuts(x - v.origin_x, y - v.origin_y))
                         put_unit(pg, x, y, p);
                 });
}

void two_plane_renderer::fill_spans(const view& v, color_index color, int y0, int y1,
                                    std::span<const std::uint16_t> left,
                                    std::span<const std::uint16_t> right) {
    if (y0 < 0 || y0 > y1)
        return;
    auto& pg = page(v.page);
    const pen p{color, color_op::replace};
    for (int y = y0; y <= y1; ++y) {
        if (static_cast<std::size_t>(y) >= left.size() ||
            static_cast<std::size_t>(y) >= right.size())
            break;
        const int l = left[static_cast<std::size_t>(y)];
        const int r = right[static_cast<std::size_t>(y)];
        if (r < l)
            continue;
        if (r == l && (l == 0 || l == v.skip_x))
            continue;
        if (y >= pg.units_h)
            continue;
        for (int x = std::max(l, 0); x <= std::min(r, pg.units_w - 1); ++x)
            put_unit(pg, x, y, p);
    }
}

void two_plane_renderer::fill_rect(const view& v, const pen& p, const rect& r) {
    auto& pg = page(v.page);
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x)
            put_unit(pg, v.origin_x + r.x + x, v.origin_y + r.y + y, p);
}

void two_plane_renderer::replace_color(const view& v, const rect& r, color_index from,
                                       color_index to) {
    auto& pg = page(v.page);
    for (int uy = 0; uy < r.h; ++uy) {
        for (int ux = 0; ux < r.w; ++ux) {
            const int px = v.origin_x + r.x + ux, py = v.origin_y + r.y + uy;
            if (px < 0 || px >= pg.units_w || py < 0 || py >= pg.units_h)
                continue;
            for (int y = py * k_; y < (py + 1) * k_; ++y)
                for (int x = px * k_; x < (px + 1) * k_; ++x) {
                    const auto i = at(x, y, pg.width);
                    if (pg.indexed[i] && pg.index[i] == from)
                        pg.index[i] = to;
                }
        }
    }
}

void two_plane_renderer::copy_rect(const view& src, int sx, int sy, int w, int h, const view& dst,
                                   int dx, int dy) {
    const auto& s = page(src.page);
    auto& d = page(dst.page);
    sx += src.origin_x, sy += src.origin_y, dx += dst.origin_x, dy += dst.origin_y;
    const auto inside = [](const page_data& pg, int x, int y) {
        return x >= 0 && x < pg.units_w && y >= 0 && y < pg.units_h;
    };
    // As the indexed renderer: rows top to bottom, and within a row two units read before both
    // are written, so a copy that overlaps itself comes out the same. A unit is its block of
    // pixels, in both planes and their marks.
    const auto block = static_cast<std::size_t>(k_) * static_cast<std::size_t>(k_);
    std::vector<std::uint8_t> index(2 * block), marks(2 * block), rgba(2 * block * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; x += 2) {
            const int n = std::min(2, w - x);
            bool readable[2] = {false, false};
            for (int u = 0; u < n; ++u) {
                if (!(readable[u] = inside(s, sx + x + u, sy + y)))
                    continue;
                std::size_t b = static_cast<std::size_t>(u) * block;
                for (int py = 0; py < k_; ++py)
                    for (int px = 0; px < k_; ++px, ++b) {
                        const auto i = at((sx + x + u) * k_ + px, (sy + y) * k_ + py, s.width);
                        index[b] = s.index[i];
                        marks[b] = s.indexed[i];
                        std::copy_n(&s.rgba[i * 4], 4, &rgba[b * 4]);
                    }
            }
            for (int u = 0; u < n; ++u) {
                if (!readable[u] || !inside(d, dx + x + u, dy + y))
                    continue;
                std::size_t b = static_cast<std::size_t>(u) * block;
                for (int py = 0; py < k_; ++py)
                    for (int px = 0; px < k_; ++px, ++b) {
                        const auto i = at((dx + x + u) * k_ + px, (dy + y) * k_ + py, d.width);
                        d.index[i] = index[b];
                        d.indexed[i] = marks[b];
                        std::copy_n(&rgba[b * 4], 4, &d.rgba[i * 4]);
                    }
            }
        }
    }
}

std::optional<rect> two_plane_renderer::draw_sprite(const view& given, int x, int y,
                                                    const content::image& sprite) {
    const view v = sized(given);
    auto& pg = page(v.page);
    if (sprite.format == content::pixel_format::indexed8) {
        // (Clipped once, then the page's rows in order, each unit's colour written `k_` times along
        // each of its `k_` rows. A page pixel is written by one picture pixel alone, so the order
        // makes no difference to what is written.)
        if (sprite.width <= 0 || sprite.height <= 0)
            return std::nullopt;
        const auto c = raster::clip(v.max_x, v.max_y, x, y, sprite.width, sprite.height);
        if (!c)
            return std::nullopt;
        const int w = sprite.width, h = sprite.height;
        for (int row = c->top; row < h - c->bottom; ++row) {
            const int uy = v.origin_y + y + row;
            if (uy < 0 || uy >= pg.units_h)
                continue;
            const std::uint8_t* src = &sprite.pixels[at(0, row, w)];
            for (int j = 0; j < k_; ++j) {
                const auto line = at(0, uy * k_ + j, pg.width);
                std::uint8_t* index = pg.index.data() + line;
                std::uint8_t* mark = pg.indexed.data() + line;
                for (int col = c->left; col < w - c->right; ++col) {
                    const int ux = v.origin_x + x + col;
                    const std::uint8_t colour = src[col];
                    if (!colour || ux < 0 || ux >= pg.units_w)
                        continue;
                    for (int n = 0; n < k_; ++n) {
                        index[ux * k_ + n] = colour;
                        mark[ux * k_ + n] = 1;
                    }
                }
            }
        }
        return rect{x + c->left, y + c->top, w - c->left - c->right, h - c->top - c->bottom};
    }
    if (!sprite.valid())
        return {};
    return raster::sprite(v, x, y, sprite.width, sprite.height, [&](int col, int row) {
        const auto* c = &sprite.pixels[at(col, row, sprite.width) * 4];
        const int ux = v.origin_x + x + col, uy = v.origin_y + y + row;
        if (ux < 0 || ux >= pg.units_w || uy < 0 || uy >= pg.units_h)
            return;
        for (int py = uy * k_; py < (uy + 1) * k_; ++py)
            for (int px = ux * k_; px < (ux + 1) * k_; ++px)
                blend_pixel(pg, px, py, c);
    });
}

std::optional<rect> two_plane_renderer::draw_sprite_scaled(const view& given, int x, int y, int w,
                                                           int h, const content::image& sprite) {
    const view v = sized(given);
    if (sprite.width <= 0 || sprite.height <= 0 || w == 0 || h == 0)
        return {};
    const bool rgba = sprite.format == content::pixel_format::rgba8;
    if (rgba && !sprite.valid())
        return {};
    auto& pg = page(v.page);
    if (rgba && w * k_ == sprite.width && h * k_ == sprite.height) {
        // A picture of the page's own pixels (a mesh painter's layer): the stretch steps one to
        // one, so the part inside the view is walked by rows, and a pixel with no coverage is
        // passed over before anything is called.
        const view f = fine(v);
        const auto c = raster::clip(f.max_x, f.max_y, x * k_, y * k_, sprite.width, sprite.height);
        if (!c)
            return {};
        const int cols = sprite.width - c->left - c->right,
                  rows = sprite.height - c->top - c->bottom;
        if (cols <= 0 || rows <= 0)
            return {};
        for (int r = 0; r < rows; ++r) {
            const int sy = c->top + r, py = f.origin_y + y * k_ + sy;
            if (py < 0 || py >= pg.height)
                continue;
            const int x0 = f.origin_x + x * k_ + c->left;
            const std::uint8_t* src = &sprite.pixels[at(c->left, sy, sprite.width) * 4];
            for (int n = 0; n < cols; ++n, src += 4) {
                const int px = x0 + n;
                if (src[3] == 0 || px < 0 || px >= pg.width)
                    continue;
                blend_pixel(pg, px, py, src);
            }
        }
        return raster::scaled_area(v, x, y, w, h);
    }
    // (Sampled at the picture's pixels; the part drawn is told in units.)
    raster::scaled(fine(v), x * k_, y * k_, w * k_, h * k_, sprite.width, sprite.height,
                   [&](int px, int py, int col, int row) {
                       const auto i = at(col, row, sprite.width);
                       if (rgba) {
                           blend_pixel(pg, px, py, &sprite.pixels[i * 4]);
                       } else if (const auto c = sprite.pixels[i]) {
                           put_pixel(pg, px, py, {c, color_op::replace});
                       }
                   });
    return raster::scaled_area(v, x, y, w, h);
}

int two_plane_renderer::draw_text(const view& given, const content::font& coarse,
                                  text_style& style, int x, int y, std::string_view text,
                                  unsigned clipping) {
    // (A font that has a finer finish of itself for this many pixels to a unit is drawn in it:
    // the same measures, so the same places, but each of its pixels is one of the picture's.)
    const content::font& font = coarse.fine && coarse.fine->detail == k_ ? *coarse.fine : coarse;
    const view v = sized(given);
    auto& pg = page(v.page);
    if (font.needs_fine_text())
        return raster::fine_text(
            v, font, style, x, y, text, clipping, k_, pg.units_w, pg.units_h,
            [&](int px, int py, color_index c) { put_pixel(pg, px, py, {c, color_op::replace}); },
            [&](int px, int py, color_index c, int cover) {
                // (laid over what is shown there, as a partly clear picture is)
                const auto shade = palette_.colors[c];
                const auto alpha =
                    static_cast<std::uint8_t>((cover * 255 + content::font::full_coverage / 2) /
                                              content::font::full_coverage);
                const std::uint8_t rgba[4] = {shade.r, shade.g, shade.b, alpha};
                blend_pixel(pg, px, py, rgba);
            },
            soft_text_);
    return raster::text(v, font, style, x, y, text, clipping, [&](int ux, int uy, color_index c) {
        put_unit(pg, ux, uy, {c, color_op::replace});
    });
}

int two_plane_renderer::text_width(const content::font& font, std::string_view text) const {
    return raster::text_width(font, text);
}

frame_planes two_plane_renderer::planes(page_id id) const {
    const auto& pg = page(id);
    return {pg.width, pg.height, pg.index, pg.indexed, pg.rgba, palette_};
}

void two_plane_renderer::restore(const frame_planes& planes, page_id id) {
    page_data from;
    from.width = planes.width;
    from.height = planes.height;
    from.index = planes.index;
    from.indexed = planes.indexed;
    from.rgba = planes.rgba;
    const auto size = static_cast<std::size_t>(std::max(0, planes.width)) *
                      static_cast<std::size_t>(std::max(0, planes.height));
    if (from.index.size() != size || from.indexed.size() != size || from.rgba.size() != size * 4)
        return;
    copy_page(from, page(id));
}

std::span<const std::uint8_t> two_plane_renderer::indices(page_id id) const {
    return page(id).index;
}
std::span<const std::uint8_t> two_plane_renderer::marks(page_id id) const {
    return page(id).indexed;
}
std::span<const std::uint8_t> two_plane_renderer::colours(page_id id) const {
    return page(id).rgba;
}

const content::image& two_plane_renderer::screen_image() {
    const core::stage_scope timed(core::stage::composite);
    // (Composited from the page where it is, into the picture kept from the last frame.)
    const auto& pg = page(0);
    composite_planes(pg.width, pg.height, pg.index, pg.indexed, pg.rgba, palette_, screen_image_);
    return screen_image_;
}

content::image two_plane_renderer::snapshot() {
    const auto& pg = page(0);
    content::image out;
    out.width = pg.units_w;
    out.height = pg.units_h;
    bool all_indexed = true;
    for (int y = 0; y < pg.units_h && all_indexed; ++y)
        for (int x = 0; x < pg.units_w; ++x)
            if (!pg.indexed[at(x * k_, y * k_, pg.width)]) {
                all_indexed = false;
                break;
            }
    const auto units = static_cast<std::size_t>(pg.units_w) * static_cast<std::size_t>(pg.units_h);
    if (all_indexed) {
        out.format = content::pixel_format::indexed8;
        out.pixels.resize(units);
        for (int y = 0; y < pg.units_h; ++y)
            for (int x = 0; x < pg.units_w; ++x)
                out.pixels[at(x, y, pg.units_w)] = pg.index[at(x * k_, y * k_, pg.width)];
        out.pal = palette_;
        return out;
    }
    out.format = content::pixel_format::rgba8;
    out.pixels.resize(units * 4);
    for (int y = 0; y < pg.units_h; ++y)
        for (int x = 0; x < pg.units_w; ++x) {
            const auto i = at(x * k_, y * k_, pg.width);
            auto* d = &out.pixels[at(x, y, pg.units_w) * 4];
            if (pg.indexed[i]) {
                const auto c = palette_.colors[pg.index[i]];
                d[0] = c.r, d[1] = c.g, d[2] = c.b;
            } else {
                std::copy_n(&pg.rgba[i * 4], 3, d);
            }
            d[3] = 255;
        }
    return out;
}

} // namespace starspeed::render
