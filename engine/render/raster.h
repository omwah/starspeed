#pragma once
/// The drawing steps the renderers share: which pixels a line, a sprite, a stretched sprite and a
/// line of text cover, told to a callback that writes them. The indexed renderer writes a byte
/// for each; the two-plane renderer writes a block of its finer picture.

#include "content/content.h"
#include "render/renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::render::raster {

/// The pixels of the line from (x0, y0) to (x1, y1), each told to `put(x, y)`. It is the driver's
/// line: a Bresenham variant that steps along the major axis with the error starting at
/// -(major length + 1) / 2, always drawn left to right.
template <class Put> void line(int x0, int y0, int x1, int y1, Put&& put) {
    if (x0 > x1) {
        std::swap(x0, x1);
        std::swap(y0, y1);
    }
    if (x0 == x1 && y0 == y1)
        return put(x0, y0);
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
            put(px, py);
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
            put(x0 + n, y0 + ystep * n);
        } else {
            const auto [px, py] = at(n, 0);
            put(px, py);
        }
    }
}

/// What of a `w` x `h` picture at (x, y) lies inside a view of extents `max_x`, `max_y`: the
/// columns and rows cut from each side.
struct clipped {
    int left = 0, top = 0, right = 0, bottom = 0;
};

/// The cut of a `w` x `h` picture at (x, y) (window-relative) against 0..max_x, 0..max_y, or
/// nothing when none of it is inside.
inline std::optional<clipped> clip(int max_x, int max_y, int x, int y, int w, int h) {
    clipped c;
    if (y < 0) {
        if (-y >= h)
            return std::nullopt;
        c.top = -y;
    }
    if (max_y < 0 || y > max_y)
        return std::nullopt;
    if (const int over = y + h - 1 - max_y; over > 0)
        c.bottom = over;
    if (x < 0) {
        if (-x >= w)
            return std::nullopt;
        c.left = -x;
    }
    if (max_x < 0 || x > max_x)
        return std::nullopt;
    if (const int over = x + w - 1 - max_x; over > 0)
        c.right = over;
    return c;
}

/// A sprite's pixels that are inside the view, each told to `put(column, row)` (of the sprite),
/// row by row. The view's extents must be sized. Returns the part drawn, window-relative.
template <class Put>
std::optional<rect> sprite(const view& v, int x, int y, int w, int h, Put&& put) {
    if (w <= 0 || h <= 0)
        return std::nullopt;
    const auto c = clip(v.max_x, v.max_y, x, y, w, h);
    if (!c)
        return std::nullopt;
    for (int row = c->top; row < h - c->bottom; ++row)
        for (int col = c->left; col < w - c->right; ++col)
            put(col, row);
    return rect{x + c->left, y + c->top, w - c->left - c->right, h - c->top - c->bottom};
}

/// What a sprite stretched to |w| x |h| (a negative size flips it) at (x, y) covers of the view:
/// the part drawn (window-relative), or nothing.
inline std::optional<rect> scaled_area(const view& v, int x, int y, int w, int h) {
    const int dst_w = std::abs(w), dst_h = std::abs(h);
    if (dst_w == 0 || dst_h == 0)
        return std::nullopt;
    const auto c = clip(v.max_x, v.max_y, x, y, dst_w, dst_h);
    if (!c)
        return std::nullopt;
    const int cols = dst_w - c->left - c->right;
    const int rows = dst_h - c->top - c->bottom;
    if (cols <= 0 || rows <= 0)
        return std::nullopt;
    return rect{x + c->left, y + c->top, cols, rows};
}

/// The driver's DDA along one axis of a stretched picture: `src` source pixels over `dst`
/// destination ones, begun `skip` destination pixels in. The accumulator starts at
/// -((dst + 1) / 2), gains the source size per destination step, and the source advances while it
/// is not negative, subtracting the destination size each time.
struct stretch_step {
    int dst, src;
    int pos = 0, acc;
    stretch_step(int dst_size, int src_size, int skip)
        : dst(dst_size), src(src_size), acc(-((dst_size + 1) >> 1)) {
        for (int i = 0; i < skip; ++i)
            next();
    }
    void next() {
        acc += src;
        while (acc >= 0) {
            ++pos;
            acc -= dst;
        }
    }
};

/// The part of one axis of a stretched picture that lands on a page: destination pixels `first`
/// to `first + source.size() - 1`, each with the source pixel it shows.
struct stretch_axis {
    int first = 0;
    std::vector<int> source;
};

/// One axis of `scaled`, worked out once: `dst` pixels showing `src`, `near` and `far` of them cut
/// off at the low and high end of the view, the low end at the view's pixel `at` (before the cut),
/// flipped or not; `origin` puts the view on the page, `page` pixels long.
inline stretch_axis stretched_axis(int at, int dst, int src, int near, int far, bool flip,
                                   int origin, int page) {
    stretch_axis out;
    const int count = dst - near - far;
    stretch_step step(dst, src, flip ? far : near);
    // (The destination runs up from `low`, or down from `high` where flipped.)
    const int low = origin + at + near, high = origin + at + dst - 1 - far;
    out.source.reserve(static_cast<std::size_t>(std::max(0, std::min(count, page))));
    int begin = 0, end = 0;
    for (int n = 0; n < count; ++n, step.next()) {
        const int to = flip ? high - n : low + n;
        if (to < 0 || to >= page || step.pos >= src)
            continue;
        if (out.source.empty())
            begin = to;
        end = to;
        out.source.push_back(step.pos);
    }
    if (flip)
        std::reverse(out.source.begin(), out.source.end());
    out.first = std::min(begin, end);
    return out;
}

/// A `src_w` x `src_h` picture stretched to |w| x |h| at (x, y), nearest-neighbour: each pixel of
/// the view it covers is told to `put(page_x, page_y, column, row)`, with the picture's column and
/// row there, by `stretch_step`. Flipping runs the destination from the far side,
/// skipping the opposite clip. Returns the part drawn, window-relative.
template <class Put>
std::optional<rect> scaled(const view& v, int x, int y, int w, int h, int src_w, int src_h,
                           Put&& put) {
    const bool flip_x = w < 0, flip_y = h < 0;
    const int dst_w = std::abs(w), dst_h = std::abs(h);
    if (src_w <= 0 || src_h <= 0 || dst_w == 0 || dst_h == 0)
        return std::nullopt;
    const auto c = clip(v.max_x, v.max_y, x, y, dst_w, dst_h);
    if (!c)
        return std::nullopt;
    const int cols = dst_w - c->left - c->right;
    const int rows = dst_h - c->top - c->bottom;
    if (cols <= 0 || rows <= 0)
        return std::nullopt;
    stretch_step down(dst_h, src_h, flip_y ? c->bottom : c->top);
    const stretch_step across(dst_w, src_w, flip_x ? c->right : c->left);
    const int first_y = flip_y ? y + dst_h - 1 - c->bottom : y + c->top;
    const int first_x = flip_x ? x + dst_w - 1 - c->right : x + c->left;
    for (int r = 0; r < rows; ++r) {
        const int py = v.origin_y + first_y + (flip_y ? -r : r);
        if (down.pos < src_h) {
            stretch_step s = across;
            for (int col = 0; col < cols; ++col) {
                const int px = v.origin_x + first_x + (flip_x ? -col : col);
                if (s.pos < src_w)
                    put(px, py, s.pos, down.pos);
                s.next();
            }
        }
        down.next();
    }
    return rect{x + c->left, y + c->top, cols, rows};
}

namespace detail {

/// A font in the original's memory layout: glyph rows stored scanline by scanline, every glyph's
/// row 0 first. The driver reads two bytes per row, so a one-byte-wide glyph can pick up bits
/// from the next glyph; keeping the flat layout reproduces that.
struct flat_font {
    int first = 0, last = 0, rows = 0, stride = 0, shift = 0;
    std::vector<std::uint8_t> data;

    /// The layout of `f`, with its descender rows if `descender`.
    flat_font(const content::font& f, bool descender)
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
    /// The byte at `index`, or 0 beyond the data.
    std::uint8_t at(int index) const {
        return index >= 0 && static_cast<std::size_t>(index) < data.size()
                   ? data[static_cast<std::size_t>(index)]
                   : 0;
    }
    /// Whether the font has a glyph for `c`.
    bool has(int c) const { return c >= first && c <= last; }
};

} // namespace detail

/// Width `text` would occupy in `font`'s own pixels (colour codes take no space).
inline int glyph_pixels(const content::font& font, std::string_view text) {
    int w = 0;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (c & 0x80)
            continue; // colour code
        w += font.advance(c);
    }
    return w;
}

/// Units that `pixels` of a font of `detail` pixels to a unit take up: all of the last unit
/// touched counts.
inline int units_of(int pixels, int detail) {
    return detail <= 1 ? pixels : (pixels + detail - 1) / detail;
}

/// Width in units `text` would occupy in `font` (colour codes take no space).
inline int text_width(const content::font& font, std::string_view text) {
    return units_of(glyph_pixels(font, text), font.detail);
}

/// A line of text in a font finer than a unit (`font.detail` above 1), drawn on a picture of
/// `per_unit` pixels to a unit: a pixel of the font covers `per_unit / detail` of the picture's
/// each way (several, one, or none of a font finer than the picture). Each pixel is told to
/// `put(page_x, page_y, colour)` in the picture's pixels, cut to the view when `clipping` asks
/// for any edge, else to the page (`page_w` by `page_h` units). The view's extents must be sized
/// (in units). Colour codes and an opaque background work as for the original's fonts. Returns
/// the end x relative to the origin, in units: the start and every unit the text reached.
///
/// A soft font (`font.soft()`) drawn with `soft` true has its edges blended: a pixel wholly ink is
/// told to `put`, a pixel partly ink to `shade(page_x, page_y, colour, coverage)` (coverage 1 to
/// `font.full_coverage - 1`) after the opaque background, if any, has been put there. Otherwise
/// the font's bits are drawn.
template <class Put, class Shade>
int fine_text(const view& v, const content::font& font, text_style& style, int x, int y,
              std::string_view text, unsigned clipping, int per_unit, int page_w, int page_h,
              Put&& put, Shade&& shade, bool soft) {
    const int detail = std::max(1, font.detail), k = std::max(1, per_unit);
    if (text.empty() || font.glyph_count <= 0 || font.glyphs.empty())
        return x;
    // The edges, in the picture's pixels, past which nothing is drawn.
    int left = 0, top = 0, right = page_w * k, bottom = page_h * k;
    if (clipping != clip_none) {
        left = std::max(left, v.origin_x * k);
        top = std::max(top, v.origin_y * k);
        right = std::min(right, (v.origin_x + v.max_x + 1) * k);
        bottom = std::min(bottom, (v.origin_y + v.max_y + 1) * k);
    }
    const int x0 = (v.origin_x + x) * k, y0 = (v.origin_y + y) * k;
    // The picture's pixels font pixel `n` covers, from `at`: [first, end).
    const auto span = [&](int at, int n) {
        return std::pair{at + n * k / detail, at + (n + 1) * k / detail};
    };
    const bool blend = soft && font.soft();
    const auto fill = [&](int gx, int gy, color_index colour, int shade_of) {
        const auto [fx0, fx1] = span(x0, gx);
        const auto [fy0, fy1] = span(y0, gy);
        for (int fy = std::max(fy0, top); fy < std::min(fy1, bottom); ++fy)
            for (int fx = std::max(fx0, left); fx < std::min(fx1, right); ++fx)
                if (shade_of > 0 && shade_of < content::font::full_coverage)
                    shade(fx, fy, colour, shade_of);
                else
                    put(fx, fy, colour);
    };
    const int rows = font.height + (style.descender_rows ? font.descender : 0);
    int pen_x = 0;
    int fg = style.fg;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (c & 0x80) {
            fg = c & 0x7F;
            continue;
        }
        if (!font.has(c))
            continue;
        const auto idx = static_cast<std::size_t>(c - font.first_char);
        const int width = font.fixed_width ? font.fixed_width : static_cast<int>(font.widths[idx]);
        const int advance = width + font.spacing;
        const auto& glyph = font.glyphs[idx];
        for (int r = 0; r < rows; ++r) {
            for (int col = 0; col < advance; ++col) {
                bool on = false;
                int shade_of = 0; // of a soft font: how much of the pixel is ink
                if (col < width && col < font.row_bytes * 8) {
                    const auto at = static_cast<std::size_t>(r * font.row_bytes + col / 8);
                    on = at < glyph.size() && (glyph[at] & (0x80 >> (col % 8)));
                    if (blend) {
                        const auto cover = static_cast<std::size_t>(r * font.coverage_stride + col);
                        const auto& shades = font.coverage[idx];
                        shade_of = cover < shades.size() ? shades[cover] : 0;
                        on = shade_of == content::font::full_coverage;
                    }
                }
                if (on) {
                    fill(pen_x + col, r, static_cast<color_index>(fg), 0);
                } else {
                    if (style.opaque)
                        fill(pen_x + col, r, style.background, 0);
                    if (shade_of > 0)
                        fill(pen_x + col, r, static_cast<color_index>(fg), shade_of);
                }
            }
        }
        pen_x += advance;
    }
    style.fg = static_cast<color_index>(fg);
    return x + units_of(pen_x, detail);
}

/// `fine_text` that draws a font's bits (as for a font that is not soft).
template <class Put>
int fine_text(const view& v, const content::font& font, text_style& style, int x, int y,
              std::string_view text, unsigned clipping, int per_unit, int page_w, int page_h,
              Put&& put) {
    return fine_text(
        v, font, style, x, y, text, clipping, per_unit, page_w, page_h, static_cast<Put&&>(put),
        [](int, int, color_index, int) {}, false);
}

/// A line of text as the original's driver draws it, each pixel told to `put(page_x, page_y,
/// colour)`. The view's extents must be sized. Returns the end x relative to the origin, and
/// updates the style's colour from the text's colour codes.
template <class Put>
int text(const view& v, const content::font& font, text_style& style, int x, int y,
         std::string_view text, unsigned clipping, Put&& put) {
    // Mirrors the driver's text routine step by step: setup, optional truncation at the right
    // edge, optional left and vertical clipping, then rendering.
    int t_x = x, t_y = y;
    if (text.empty() || font.glyph_count <= 0 || font.glyphs.empty())
        return t_x - v.origin_x;

    const detail::flat_font ff(font, style.descender_rows);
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
        auto byte = [](int value) { return value & 0xFF; };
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
                    put(t_x + k, t_y + r, static_cast<color_index>(fg));
                else if (style.opaque)
                    put(t_x + k, t_y + r, static_cast<color_index>(bg));
            }
            g += ff.stride;
        }
        skip = 0;
        t_x += adv;
    }
    style.fg = static_cast<color_index>(fg);
    return t_x - v.origin_x;
}

} // namespace starspeed::render::raster
