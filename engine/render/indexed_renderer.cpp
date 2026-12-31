#include "render/indexed_renderer.h"

#include "core/frame_stages.h"
#include "render/raster.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace starspeed::render {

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

void indexed_renderer::clear(page_id id, const ink& color) {
    auto& p = page(id).pixels;
    std::fill(p.begin(), p.end(), entry_for(palette_, color));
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

std::bitset<256> indexed_renderer::entries_shown() const {
    std::array<bool, 256> shown{};
    for (const auto pixel : page(0).pixels)
        shown[pixel] = true;
    std::bitset<256> out;
    for (std::size_t i = 0; i < shown.size(); ++i)
        out.set(i, shown[i]);
    return out;
}

color_index indexed_renderer::get_pixel(page_id id, int x, int y) const {
    const auto& pg = page(id);
    if (x < 0 || x >= pg.width || y < 0 || y >= pg.height)
        return 0;
    return pg.pixels[static_cast<std::size_t>(y * pg.width + x)];
}

void indexed_renderer::apply(std::uint8_t& dst, const pen& p) {
    const auto entry = p.color.entry();
    switch (p.op) {
    case color_op::replace:
        dst = entry;
        break;
    case color_op::bit_and:
        dst &= entry;
        break;
    case color_op::bit_or:
        dst |= entry;
        break;
    case color_op::bit_xor:
        dst ^= entry;
        break;
    }
}

pen indexed_renderer::in_entries(const pen& p) const {
    // (A colour of its own is looked for once a call, not once a pixel.)
    return p.color.is_own() ? pen{entry_for(palette_, p.color), color_op::replace} : p;
}

void indexed_renderer::put(page_data& pg, int x, int y, const pen& p) {
    if (x < 0 || x >= pg.width || y < 0 || y >= pg.height)
        return;
    apply(pg.pixels[static_cast<std::size_t>(y * pg.width + x)], p);
}

void indexed_renderer::plot(const view& v, const pen& given, int x, int y) {
    const pen p = in_entries(given);
    auto& pg = page(v.page);
    if (!v.cuts(x, y))
        put(pg, x + v.origin_x, y + v.origin_y, p);
}

void indexed_renderer::line(const view& v, const pen& given, int x0, int y0, int x1, int y1) {
    const pen p = in_entries(given);
    auto& pg = page(v.page);
    raster::line(x0 + v.origin_x, y0 + v.origin_y, x1 + v.origin_x, y1 + v.origin_y,
                 [&](int x, int y) {
                     if (!v.cuts(x - v.origin_x, y - v.origin_y))
                         put(pg, x, y, p);
                 });
}

void indexed_renderer::fill_spans(const view& v, const ink& given, int y0, int y1,
                                  std::span<const std::uint16_t> left,
                                  std::span<const std::uint16_t> right) {
    if (y0 < 0 || y0 > y1)
        return;
    const auto color = entry_for(palette_, given);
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

void indexed_renderer::fill_rect(const view& v, const pen& given, const rect& r) {
    const pen p = in_entries(given);
    auto& pg = page(v.page);
    // The rectangle is clipped to the page first, so a huge one costs no more than the page.
    const long long left = std::max<long long>(0, v.origin_x + static_cast<long long>(r.x));
    const long long top = std::max<long long>(0, v.origin_y + static_cast<long long>(r.y));
    const long long right =
        std::min<long long>(pg.width, v.origin_x + static_cast<long long>(r.x) + r.w);
    const long long bottom =
        std::min<long long>(pg.height, v.origin_y + static_cast<long long>(r.y) + r.h);
    for (long long y = top; y < bottom; ++y)
        for (long long x = left; x < right; ++x)
            put(pg, static_cast<int>(x), static_cast<int>(y), p);
}

void indexed_renderer::replace_color(const view& v, const rect& r, const ink& was,
                                     const ink& wanted) {
    const auto from = entry_for(palette_, was), to = entry_for(palette_, wanted);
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
    if (sprite.format != content::pixel_format::indexed8)
        return {};
    auto& pg = page(v.page);
    return raster::sprite(v, x, y, sprite.width, sprite.height, [&](int col, int row) {
        const auto c = sprite.pixels[static_cast<std::size_t>(row * sprite.width + col)];
        if (c)
            put(pg, v.origin_x + x + col, v.origin_y + y + row, {c, color_op::replace});
    });
}

std::optional<rect> indexed_renderer::draw_sprite_scaled(const view& given, int x, int y, int w,
                                                         int h, const content::image& sprite) {
    const view v = sized(given);
    if (sprite.width <= 0 || sprite.height <= 0 || w == 0 || h == 0)
        return {};
    if (sprite.format != content::pixel_format::indexed8)
        return {};
    auto& pg = page(v.page);
    return raster::scaled(
        v, x, y, w, h, sprite.width, sprite.height, [&](int px, int py, int col, int row) {
            const auto color = sprite.pixels[static_cast<std::size_t>(row * sprite.width + col)];
            if (color)
                put(pg, px, py, {color, color_op::replace});
        });
}

int indexed_renderer::text_width(const content::font& font, std::string_view text) const {
    return raster::text_width(font, text);
}

int indexed_renderer::draw_text(const view& given, const content::font& font, text_style& wanted,
                                int x, int y, std::string_view text, unsigned clipping) {
    const view v = sized(given);
    if (wanted.fg.is_own() || wanted.background.is_own()) {
        // (The style keeps the colours asked for, but for a colour code in the text.)
        auto style = wanted;
        style.fg = entry_for(palette_, wanted.fg);
        style.background = entry_for(palette_, wanted.background);
        const auto before = style.fg;
        const int end = draw_text(given, font, style, x, y, text, clipping);
        if (style.fg != before)
            wanted.fg = style.fg;
        return end;
    }
    auto& style = wanted;
    auto& pg = page(v.page);
    if (font.needs_fine_text())
        return raster::fine_text(
            v, font, style, x, y, text, clipping, 1, pg.width, pg.height,
            [&](int px, int py, const ink& c) { put(pg, px, py, {c, color_op::replace}); });
    return raster::text(v, font, style, x, y, text, clipping, [&](int px, int py, const ink& c) {
        put(pg, px, py, {c, color_op::replace});
    });
}

const content::image& indexed_renderer::screen_image() {
    const core::stage_scope timed(core::stage::composite);
    screen_image_.width = page(0).width;
    screen_image_.height = page(0).height;
    screen_image_.format = content::pixel_format::indexed8;
    screen_image_.pixels = page(0).pixels;
    screen_image_.pal = palette_;
    return screen_image_;
}

} // namespace starspeed::render
