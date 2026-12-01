#include "render/indexed_renderer.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace starspeed::render {

namespace {

/// Division rounding toward negative infinity.
constexpr int floor_div(int a, int b) {
    return a / b - ((a % b != 0) && ((a < 0) != (b < 0)));
}

} // namespace

indexed_renderer::indexed_renderer(const core::layout_space& space)
    : width_(space.width), height_(space.height) {
    pages_.push_back(blank());
    // The power-on palette: all black. Games load their own.
}

void indexed_renderer::begin_frame(const core::layout_space& space) {
    if (space.width == width_ && space.height == height_)
        return;
    width_ = space.width;
    height_ = space.height;
    *pages_[0] = std::move(*blank());
}

std::unique_ptr<indexed_renderer::page_data> indexed_renderer::blank() const {
    const auto size = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    return std::make_unique<page_data>(
        page_data{width_, height_, std::vector<std::uint8_t>(size, 0)});
}

view indexed_renderer::sized(view v) const {
    const auto& pg = page(v.page);
    if (v.max_x == view::whole_page)
        v.max_x = pg.width - 1;
    if (v.max_y == view::whole_page)
        v.max_y = pg.height - 1;
    return v;
}

indexed_renderer::page_data& indexed_renderer::page(page_id id) {
    if (id < 0 || static_cast<std::size_t>(id) >= pages_.size() ||
        !pages_[static_cast<std::size_t>(id)]) {
        throw std::out_of_range("render: no such page");
    }
    return *pages_[static_cast<std::size_t>(id)];
}
const indexed_renderer::page_data& indexed_renderer::page(page_id id) const {
    return const_cast<indexed_renderer*>(this)->page(id);
}

std::span<std::uint8_t> indexed_renderer::pixels(page_id id) {
    return page(id).pixels;
}
std::span<const std::uint8_t> indexed_renderer::pixels(page_id id) const {
    return page(id).pixels;
}

page_id indexed_renderer::create_page() {
    for (std::size_t i = 1; i < pages_.size(); ++i) {
        if (!pages_[i]) {
            pages_[i] = blank();
            return static_cast<page_id>(i);
        }
    }
    pages_.push_back(blank());
    return static_cast<page_id>(pages_.size() - 1);
}

void indexed_renderer::destroy_page(page_id id) {
    if (id <= 0)
        return; // the screen cannot be destroyed
    page(id);
    pages_[static_cast<std::size_t>(id)].reset();
}

void indexed_renderer::clear(page_id id, color_index color) {
    auto& p = page(id).pixels;
    std::fill(p.begin(), p.end(), color);
}

void indexed_renderer::copy_page(const page_data& from, page_data& to) {
    const int across = std::min(from.width, to.width), down = std::min(from.height, to.height);
    for (int y = 0; y < down; ++y)
        std::copy_n(from.pixels.begin() + static_cast<std::ptrdiff_t>(y) * from.width, across,
                    to.pixels.begin() + static_cast<std::ptrdiff_t>(y) * to.width);
}

void indexed_renderer::show(page_id id) {
    if (id == 0)
        return;
    copy_page(page(id), page(0));
}

void indexed_renderer::swap_with_screen(page_id id) {
    if (id == 0)
        return;
    auto &screen = page(0), &other = page(id);
    if (screen.width == other.width && screen.height == other.height) {
        std::swap(screen.pixels, other.pixels);
        return;
    }
    const auto was = screen;
    copy_page(other, screen);
    copy_page(was, other);
}

void indexed_renderer::set_palette(int first, std::span<const content::rgb> colors) {
    for (std::size_t i = 0; i < colors.size(); ++i) {
        palette_.colors[(static_cast<std::size_t>(first) + i) & 0xFF] = colors[i];
    }
}

color_index indexed_renderer::get_pixel(page_id id, int x, int y) const {
    const auto& pg = page(id);
    if (x < 0 || x >= pg.width || y < 0 || y >= pg.height)
        return 0;
    return pg.pixels[static_cast<std::size_t>(y * pg.width + x)];
}

void indexed_renderer::apply(std::uint8_t& dst, const pen& p) {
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
}

void indexed_renderer::put(page_data& pg, int x, int y, const pen& p) {
    if (x < 0 || x >= pg.width || y < 0 || y >= pg.height)
        return;
    apply(pg.pixels[static_cast<std::size_t>(y * pg.width + x)], p);
}

void indexed_renderer::plot(const view& v, const pen& p, int x, int y) {
    put(page(v.page), x + v.origin_x, y + v.origin_y, p);
}

void indexed_renderer::line(const view& v, const pen& p, int x0, int y0, int x1, int y1) {
    auto& pg = page(v.page);
    x0 += v.origin_x, x1 += v.origin_x, y0 += v.origin_y, y1 += v.origin_y;
    if (x0 > x1) { // always draw left to right
        std::swap(x0, x1);
        std::swap(y0, y1);
    }
    if (x0 == x1 && y0 == y1)
        return put(pg, x0, y0, p);

    // The driver's line: a Bresenham variant that steps along the major axis
    // with the error starting at -(major length + 1) / 2.
    int dx = x1 - x0;
    int dy = y1 - y0;
    const int ystep = dy < 0 ? -1 : 1;
    if (dy < 0)
        dy = -dy;
    const bool x_major = dx >= dy;
    const int dmaj = x_major ? dx : dy;
    const int dmin = x_major ? dy : dx;
    auto at = [&](int major_pos, int minor_pos) {
        return x_major ? std::pair{x0 + major_pos, y0 + ystep * minor_pos}
                       : std::pair{x0 + minor_pos, y0 + ystep * major_pos};
    };
    if (dmaj != dmin && dmaj != 0 && dmin != 0) {
        int err = -((dmaj + 1) >> 1);
        int minor_pos = 0;
        for (int n = 0; n <= dmaj; ++n) {
            const auto [px, py] = at(n, minor_pos);
            put(pg, px, py, p);
            err += dmin;
            if (err >= 0) {
                err -= dmaj;
                ++minor_pos;
            }
        }
        return;
    }
    // Straight or exactly diagonal: one step per pixel.
    const int count = std::max(dmaj, dmin) + 1;
    for (int n = 0; n < count; ++n) {
        if (dmaj == dmin) {
            put(pg, x0 + n, y0 + ystep * n, p);
        } else {
            const auto [px, py] = at(n, 0);
            put(pg, px, py, p);
        }
    }
}

void indexed_renderer::fill_spans(const view& v, color_index color, int y0, int y1,
                                  std::span<const std::uint16_t> left,
                                  std::span<const std::uint16_t> right) {
    if (y0 < 0 || y0 > y1)
        return;
    auto& pg = page(v.page);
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
        if (y >= pg.height)
            continue;
        for (int x = std::max(l, 0); x <= std::min(r, pg.width - 1); ++x) {
            pg.pixels[static_cast<std::size_t>(y * pg.width + x)] = color;
        }
    }
}

void indexed_renderer::fill_rect(const view& v, const pen& p, const rect& r) {
    auto& pg = page(v.page);
    for (int y = 0; y < r.h; ++y) {
        for (int x = 0; x < r.w; ++x)
            put(pg, v.origin_x + r.x + x, v.origin_y + r.y + y, p);
    }
}

void indexed_renderer::replace_color(const view& v, const rect& r, color_index from,
                                     color_index to) {
    auto& pg = page(v.page);
    for (int y = 0; y < r.h; ++y) {
        for (int x = 0; x < r.w; ++x) {
            const int px = v.origin_x + r.x + x, py = v.origin_y + r.y + y;
            if (px < 0 || px >= pg.width || py < 0 || py >= pg.height)
                continue;
            auto& d = pg.pixels[static_cast<std::size_t>(py * pg.width + px)];
            if (d == from)
                d = to;
        }
    }
}

void indexed_renderer::copy_rect(const view& src, int sx, int sy, int w, int h, const view& dst,
                                 int dx, int dy) {
    const auto& s = page(src.page);
    auto& d = page(dst.page);
    sx += src.origin_x, sy += src.origin_y, dx += dst.origin_x, dy += dst.origin_y;
    const auto inside = [](const page_data& pg, int x, int y) {
        return x >= 0 && x < pg.width && y >= 0 && y < pg.height;
    };
    // Rows go top to bottom. Within a row the original moves whole 16-bit words
    // (reading both bytes before writing both), then a last single byte for an odd
    // width, so a copy that overlaps itself within a page comes out exactly as it did.
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; x += 2) {
            const int n = std::min(2, w - x);
            std::uint8_t value[2] = {0, 0};
            bool readable[2] = {false, false};
            for (int k = 0; k < n; ++k) {
                if ((readable[k] = inside(s, sx + x + k, sy + y))) {
                    value[k] = s.pixels[static_cast<std::size_t>((sy + y) * s.width + sx + x + k)];
                }
            }
            for (int k = 0; k < n; ++k) {
                if (readable[k] && inside(d, dx + x + k, dy + y)) {
                    d.pixels[static_cast<std::size_t>((dy + y) * d.width + dx + x + k)] = value[k];
                }
            }
        }
    }
}

std::optional<rect> indexed_renderer::draw_sprite(const view& given, int x, int y,
                                                  const content::image& sprite) {
    const view v = sized(given);
    if (sprite.width <= 0 || sprite.height <= 0 || sprite.format != content::pixel_format::indexed8)
        return {};
    // Clip against 0..max in window coordinates.
    const int w = sprite.width, h = sprite.height;
    int clip_t = 0, clip_l = 0, clip_b = 0, clip_r = 0;
    if (y < 0) {
        if (-y >= h)
            return {};
        clip_t = -y;
    }
    if (v.max_y < 0 || y > v.max_y)
        return {};
    if (const int over = y + h - 1 - v.max_y; over > 0)
        clip_b = over;
    if (x < 0) {
        if (-x >= w)
            return {};
        clip_l = -x;
    }
    if (v.max_x < 0 || x > v.max_x)
        return {};
    if (const int over = x + w - 1 - v.max_x; over > 0)
        clip_r = over;

    const rect drawn{x + clip_l, y + clip_t, w - clip_l - clip_r, h - clip_t - clip_b};
    auto& pg = page(v.page);
    for (int row = clip_t; row < h - clip_b; ++row) {
        for (int col = clip_l; col < w - clip_r; ++col) {
            const auto c = sprite.pixels[static_cast<std::size_t>(row * w + col)];
            if (c)
                put(pg, v.origin_x + x + col, v.origin_y + y + row, {c, color_op::replace});
        }
    }
    return drawn;
}

std::optional<rect> indexed_renderer::draw_sprite_scaled(const view& given, int x, int y, int w,
                                                         int h, const content::image& sprite) {
    const view v = sized(given);
    const bool flip_x = w < 0, flip_y = h < 0;
    const int dst_w = std::abs(w), dst_h = std::abs(h);
    if (sprite.width <= 0 || sprite.height <= 0 || dst_w == 0 || dst_h == 0)
        return {};
    if (sprite.format != content::pixel_format::indexed8)
        return {};
    const int src_w = sprite.width, src_h = sprite.height;

    int clip_t = 0, clip_l = 0, clip_b = 0, clip_r = 0;
    if (y < 0) {
        if (-y >= dst_h)
            return {};
        clip_t = -y;
    }
    if (v.max_y < 0 || y > v.max_y)
        return {};
    if (const int over = y + dst_h - 1 - v.max_y; over > 0)
        clip_b = over;
    if (x < 0) {
        if (-x >= dst_w)
            return {};
        clip_l = -x;
    }
    if (v.max_x < 0 || x > v.max_x)
        return {};
    if (const int over = x + dst_w - 1 - v.max_x; over > 0)
        clip_r = over;

    const int cols = dst_w - clip_l - clip_r;
    const int rows = dst_h - clip_t - clip_b;
    if (cols <= 0 || rows <= 0)
        return {};

    // Nearest-neighbour stretch by the driver's DDA: the accumulator starts at
    // -((dst + 1) / 2), gains the source size per destination step, and the source
    // advances while it is not negative, subtracting the destination size each time.
    // Flipping runs the destination from the far side, skipping the opposite clip.
    auto source_start = [](int skip, int dst, int src) {
        int acc = -((dst + 1) >> 1);
        int pos = 0;
        for (int i = 0; i < skip; ++i) {
            acc += src;
            while (acc >= 0) {
                ++pos;
                acc -= dst;
            }
        }
        return std::pair{pos, acc};
    };
    auto [src_row, acc_y] = source_start(flip_y ? clip_b : clip_t, dst_h, src_h);
    const auto [src_col0, acc_x0] = source_start(flip_x ? clip_r : clip_l, dst_w, src_w);

    auto& pg = page(v.page);
    const int first_y = flip_y ? y + dst_h - 1 - clip_b : y + clip_t;
    const int first_x = flip_x ? x + dst_w - 1 - clip_r : x + clip_l;
    for (int r = 0; r < rows; ++r) {
        const int py = v.origin_y + first_y + (flip_y ? -r : r);
        if (src_row < src_h) {
            int sc = src_col0, acc = acc_x0;
            for (int c = 0; c < cols; ++c) {
                const int px = v.origin_x + first_x + (flip_x ? -c : c);
                if (sc < src_w) {
                    const auto color =
                        sprite.pixels[static_cast<std::size_t>(src_row * src_w + sc)];
                    if (color)
                        put(pg, px, py, {color, color_op::replace});
                }
                acc += src_w;
                while (acc >= 0) {
                    ++sc;
                    acc -= dst_w;
                }
            }
        }
        acc_y += src_h;
        while (acc_y >= 0) {
            ++src_row;
            acc_y -= dst_h;
        }
    }
    return rect{x + clip_l, y + clip_t, cols, rows};
}

namespace {

/// A font in the original's memory layout: glyph rows stored scanline by scanline,
/// every glyph's row 0 first. The driver reads two bytes per row, so a one-byte-wide
/// glyph can pick up bits from the next glyph; keeping the flat layout reproduces that.
struct flat_font {
    int first = 0, last = 0, rows = 0, stride = 0, shift = 0;
    std::vector<std::uint8_t> data;

    explicit flat_font(const content::font& f, bool descender)
        : first(f.first_char), last(f.first_char + f.glyph_count - 1),
          rows(f.height + (descender ? f.descender : 0)) {
        shift = f.row_bytes - 1;
        stride = f.glyph_count << shift;
        const int all_rows = f.rows();
        data.assign(static_cast<std::size_t>(stride) * static_cast<std::size_t>(all_rows) + 2, 0);
        for (int g = 0; g < f.glyph_count; ++g) {
            for (int r = 0; r < all_rows; ++r) {
                for (int b = 0; b < f.row_bytes; ++b) {
                    data[static_cast<std::size_t>(r * stride + (g << shift) + b)] =
                        f.glyphs[static_cast<std::size_t>(g)]
                                [static_cast<std::size_t>(r * f.row_bytes + b)];
                }
            }
        }
    }
    std::uint8_t at(int index) const {
        return index >= 0 && static_cast<std::size_t>(index) < data.size()
                   ? data[static_cast<std::size_t>(index)]
                   : 0;
    }
    bool has(int c) const { return c >= first && c <= last; }
};

} // namespace

int indexed_renderer::text_width(const content::font& font, std::string_view text) const {
    int w = 0;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (c & 0x80)
            continue; // colour code
        w += font.advance(c);
    }
    return w;
}

int indexed_renderer::draw_text(const view& given, const content::font& font, text_style& style,
                                int x, int y, std::string_view text, unsigned clipping) {
    const view v = sized(given);
    // Mirrors the driver's text routine step by step: setup, optional
    // truncation at the right edge, optional left and vertical clipping,
    // then rendering. The return value is the end x relative to the origin.
    int t_x = x, t_y = y;
    if (text.empty() || font.glyph_count <= 0 || font.glyphs.empty())
        return t_x - v.origin_x;

    const flat_font ff(font, style.descender_rows);
    int rows = ff.rows;
    const int spacing = font.spacing;
    const int fixed = font.fixed_width ? font.fixed_width + spacing : 0;
    std::string str(text);
    int overhang = 0, skip = 0;
    int glyph_base = 0; // offset into the flat data (moves down with vertical clipping)

    auto printable = [&](unsigned char c) { return !(c & 0x80) && ff.has(c); };

    // Truncate at the right edge (fixed-width fonts only).
    if ((clipping & clip_right) && fixed) {
        if (v.max_x < 0 || t_x > v.max_x)
            return t_x - v.origin_x;
        int cx = t_x - 1;
        for (std::size_t i = 0; i < str.size(); ++i) {
            if (!printable(static_cast<unsigned char>(str[i])))
                continue;
            cx += fixed;
            if (cx < v.max_x)
                continue;
            overhang = cx - v.max_x;
            str.resize(i + 1); // the character crossing the edge is still drawn
            break;
        }
    }
    // Skip characters left of the view (fixed-width fonts only).
    std::size_t start = 0;
    if ((clipping & clip_left) && fixed) {
        if (v.max_x < 0)
            return t_x - v.origin_x;
        if (t_x < 0) {
            const int neg = -t_x;
            t_x = 0;
            int count = neg / fixed;
            skip = neg % fixed;
            for (; count > 0; --count) {
                for (;;) {
                    if (start >= str.size())
                        break; // ran out of text (the driver would read on)
                    const auto c = static_cast<unsigned char>(str[start++]);
                    if (!printable(c))
                        continue;
                    if (c == ff.last)
                        return t_x - v.origin_x;
                    break;
                }
            }
        }
    }
    // Clip rows above and below the view.
    if (clipping & clip_vertical) {
        if (v.max_y < 0)
            return t_x - v.origin_x;
        if (t_y < 0) {
            rows += t_y;
            if (rows <= 0)
                return t_x - v.origin_x;
            glyph_base += -t_y * ff.stride;
            t_y = 0;
        }
        if (t_y > v.max_y)
            return t_x - v.origin_x;
        if (const int over = t_y + rows - 1 - v.max_y; over > 0)
            rows -= over;
    }

    t_x += v.origin_x;
    t_y += v.origin_y;
    auto& pg = page(v.page);
    int fg = style.fg;
    const int bg = style.background;
    for (std::size_t i = start; i < str.size(); ++i) {
        const auto c = static_cast<unsigned char>(str[i]);
        const bool last_char = i + 1 >= str.size();
        if (c & 0x80) {
            fg = c & 0x7F;
            continue;
        }
        if (!ff.has(c))
            continue;
        const int idx = c - ff.first;
        // The driver does this arithmetic in bytes and loops with `do { } while (--count)`, so a
        // cell of width 0 runs 256 times: a zero-width glyph still draws its bits, over
        // the cell that follows. The original's output includes that, so it is kept.
        auto byte = [](int v) { return v & 0xFF; };
        int adv = fixed ? fixed : byte(font.widths[static_cast<std::size_t>(idx)] + spacing);
        if (last_char)
            adv = byte(adv - overhang);
        adv = byte(adv - skip);
        int g = (idx << ff.shift) + glyph_base;
        int n = adv;
        if (!style.opaque && !last_char)
            n = byte(adv - spacing);
        const int columns = n ? n : 256;
        const int row_count = byte(rows) ? byte(rows) : 256;
        for (int r = 0; r < row_count; ++r) {
            unsigned bits = static_cast<unsigned>(ff.at(g) << 8 | ff.at(g + 1));
            bits = (bits << skip) & 0xFFFF;
            for (int k = 0; k < columns; ++k) {
                const bool on = bits & 0x8000;
                bits = (bits << 1) & 0xFFFF;
                if (on)
                    put(pg, t_x + k, t_y + r, {static_cast<color_index>(fg), color_op::replace});
                else if (style.opaque)
                    put(pg, t_x + k, t_y + r, {static_cast<color_index>(bg), color_op::replace});
            }
            g += ff.stride;
        }
        skip = 0;
        t_x += adv;
    }
    style.fg = static_cast<color_index>(fg);
    return t_x - v.origin_x;
}

const content::image& indexed_renderer::screen_image() {
    screen_image_.width = page(0).width;
    screen_image_.height = page(0).height;
    screen_image_.format = content::pixel_format::indexed8;
    screen_image_.pixels = page(0).pixels;
    screen_image_.pal = palette_;
    return screen_image_;
}

} // namespace starspeed::render
