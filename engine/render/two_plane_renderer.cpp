#include "render/two_plane_renderer.h"

#include "core/frame_stages.h"
#include "core/words.h"
#include "render/raster.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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

/// Writes `count` pixels from `to` in `colour`, opaque.
void fill_colour(std::uint8_t* to, std::size_t count, const content::rgb& colour) {
    const std::uint8_t c[4] = {colour.r, colour.g, colour.b, 255};
    for (std::size_t i = 0; i < count; ++i)
        std::memcpy(to + i * 4, c, sizeof c);
}

/// Moves strokes and the windows they are cut to by (`dx`, `dy`) units.
void shift_strokes(brush_strokes& strokes, int dx, int dy) {
    for (auto& s : strokes.strokes) {
        s.x0 += static_cast<float>(dx), s.x1 += static_cast<float>(dx);
        s.y0 += static_cast<float>(dy), s.y1 += static_cast<float>(dy);
    }
    for (auto& batch : strokes.batches)
        batch.clip.x += dx, batch.clip.y += dy;
}

} // namespace

std::size_t frame_planes::pixel_count() const {
    const auto size = static_cast<std::size_t>(std::max(0, width)) *
                      static_cast<std::size_t>(std::max(0, height));
    return std::min({size, index.size(), indexed.size(), rgba.size() / 4});
}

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
        throw std::length_error(core::tr("two_plane_renderer.render_page_size_pixels_unit"));
    width_ = w;
    height_ = h;
}

void two_plane_renderer::begin_frame(const core::layout_space& space) {
    const int wanted = rule_ ? std::clamp(rule_(space), 1, max_pixels_per_unit) : k_;
    if (wanted == k_ && std::max(0, space.width) == width_ && std::max(0, space.height) == height_)
        return;
    discard();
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

void two_plane_renderer::clear(page_id id, const ink& color) {
    // (All of the screen is written: what was kept under it is of no more use.)
    if (holding(id))
        discard();
    auto& pg = page(id);
    std::fill(pg.index.begin(), pg.index.end(), color.entry());
    std::fill(pg.indexed.begin(), pg.indexed.end(),
              static_cast<std::uint8_t>(color.is_own() ? 0 : 1));
    if (color.is_own())
        fill_colour(pg.rgba.data(), pg.index.size(), color.own());
    else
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
    settle();
    copy_page(page(id), page(0));
}

void two_plane_renderer::swap_with_screen(page_id id) {
    if (id == 0)
        return;
    settle();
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
    // (A colour waiting to be blended with what is under it is blended in the palette it was laid
    // in. Of a frame already told, that palette is kept for them and the frame left as it is: the
    // next picture most often clears it, and making it whole would draw its meshes once more and
    // read them back.)
    if (blends_.size() > held_) {
        if (told_ && held_ == 0) {
            held_ = blends_.size();
            held_palette_ = palette_;
        } else {
            settle();
        }
    }
    for (std::size_t i = 0; i < colors.size(); ++i)
        palette_.colors[(static_cast<std::size_t>(first) + i) & 0xFF] = colors[i];
}

void two_plane_renderer::set_free_entry(int entry, const content::rgb& colour) {
    // (No pixel a waiting colour is laid on shows the entry: it blends to the same in either.)
    palette_.colors[static_cast<std::size_t>(entry) & 0xFF] = colour;
}

std::bitset<256> two_plane_renderer::entries_shown() const {
    // (A kept layer of indices says which only once it is drawn.)
    if (kept_ && layer_.indices_only())
        const_cast<two_plane_renderer*>(this)->settle();
    std::array<bool, 256> shown{};
    // Of the pixels that show their index, those of a stretch like the eight before it are passed
    // over, as most of a picture is.
    const auto look = [&shown](const page_data& pg) {
        constexpr std::size_t run = 8;
        const auto* const index = pg.index.data();
        const auto* const marks = pg.indexed.data();
        const std::size_t count = std::min(pg.index.size(), pg.indexed.size());
        std::uint64_t index_was = 0, marks_was = 0;
        std::size_t i = 0;
        for (; i + run <= count; i += run) {
            std::uint64_t index_now = 0, marks_now = 0;
            std::memcpy(&index_now, index + i, run);
            std::memcpy(&marks_now, marks + i, run);
            if (marks_now == 0 || (index_now == index_was && marks_now == marks_was))
                continue;
            index_was = index_now, marks_was = marks_now;
            for (std::size_t k = i; k < i + run; ++k)
                if (marks[k])
                    shown[index[k]] = true;
        }
        for (; i < count; ++i)
            if (marks[i])
                shown[index[i]] = true;
    };
    look(kept_ ? *under_ : page(0));
    if (kept_) {
        // (What the over planes hold where nothing was drawn is a frame's before.)
        const auto& over = page(0);
        const auto row = static_cast<std::size_t>(over.width);
        for (auto i = static_cast<std::size_t>(over.cover_top) * row;
             i < static_cast<std::size_t>(over.cover_bottom) * row; ++i)
            if (over.covers[i] != cover::none && over.covers[i] != cover::blends && over.indexed[i])
                shown[over.index[i]] = true;
        for (const auto& call : effects_.calls)
            if (!call.p.color.is_own())
                shown[call.p.color.entry()] = true;
    }
    if (world_) {
        // (An open pixel shows the brush's colour there, or its own index.)
        const auto& pg = kept_ ? *under_ : page(0);
        for (const auto& stroke : world_brushes_.strokes.strokes)
            if (const ink colour = static_cast<int>(stroke.colour); !colour.is_own())
                shown[colour.entry()] = true;
        for (const auto colour : world_brushes_.colours)
            shown[colour] = true;
        for (std::size_t i = 0; i < pg.index.size(); ++i)
            if (open_pixel(pg.indexed[i], &pg.rgba[i * 4]))
                shown[pg.index[i]] = true;
    }
    std::bitset<256> out;
    for (std::size_t i = 0; i < shown.size(); ++i)
        out.set(i, shown[i]);
    return out;
}

color_index two_plane_renderer::get_pixel(page_id id, int x, int y) const {
    if (holding(id))
        const_cast<two_plane_renderer*>(this)->settle();
    const auto& pg = page(id);
    if (x < 0 || x >= pg.units_w || y < 0 || y >= pg.units_h)
        return 0;
    return pg.index[at(x * k_, y * k_, pg.width)];
}

void two_plane_renderer::put_pixel(page_data& pg, int x, int y, const pen& p) {
    if (x < 0 || x >= pg.width || y < 0 || y >= pg.height)
        return;
    const auto i = at(x, y, pg.width);
    pen_into(pg.index[i], pg.indexed[i], &pg.rgba[i * 4], p);
    if (pg.covers.empty())
        return;
    // (An entry leaves the colour the pixel holds for what is under it to be blended with; a
    // colour of its own is all the pixel holds.)
    if (p.color.is_own())
        took_whole(pg, i, y);
    else
        took_index(pg, i, y);
}

void two_plane_renderer::note_row(page_data& pg, int y) {
    if (pg.cover_top >= pg.cover_bottom) {
        pg.cover_top = y;
        pg.cover_bottom = y + 1;
    } else if (y < pg.cover_top) {
        pg.cover_top = y;
    } else if (y >= pg.cover_bottom) {
        pg.cover_bottom = y + 1;
    }
}

void two_plane_renderer::took_index(page_data& pg, std::size_t i, int y) {
    auto& held = pg.covers[i];
    if (held == cover::none)
        held = cover::index;
    else if (held == cover::blends)
        held = cover::blends_then_index;
    note_row(pg, y);
}

void two_plane_renderer::took_whole(page_data& pg, std::size_t i, int y) {
    pg.covers[i] = cover::whole;
    note_row(pg, y);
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
    blend_at(pg, at(x, y, pg.width), y, c);
}

void two_plane_renderer::blend_at(page_data& pg, std::size_t i, int y, const std::uint8_t* c) {
    // (A pixel left open for the world's brushes is painted first: the colour is laid on what
    // they show there.)
    if (world_ && !kept_ && &pg == pages_[0].get())
        resolve_world_pixel(refs(pg), k_, world_brushes_, i);
    if (!pg.covers.empty()) {
        // (Over a kept layer: a colour partly clear over a pixel that holds nothing of its own
        // waits for what is under it.)
        auto& held = pg.covers[i];
        if (c[3] != 255 && (held == cover::none || held == cover::blends)) {
            blends_.push_back({i, {c[0], c[1], c[2], c[3]}});
            held = cover::blends;
            note_row(pg, y);
            return;
        }
        took_whole(pg, i, y);
    }
    blend_into(pg.index[i], pg.indexed[i], &pg.rgba[i * 4], c, palette_);
}

void two_plane_renderer::plot(const view& v, const pen& p, int x, int y) {
    // (A pen that is not `replace` reads what is under it.)
    if (p.op != color_op::replace && holding(v.page))
        settle();
    auto& pg = page(v.page);
    if (!v.cuts(x, y))
        put_unit(pg, x + v.origin_x, y + v.origin_y, p);
}

void two_plane_renderer::line(const view& v, const pen& p, int x0, int y0, int x1, int y1) {
    if (p.op != color_op::replace && holding(v.page))
        settle();
    auto& pg = page(v.page);
    raster::line(x0 + v.origin_x, y0 + v.origin_y, x1 + v.origin_x, y1 + v.origin_y,
                 [&](int x, int y) {
                     if (!v.cuts(x - v.origin_x, y - v.origin_y))
                         put_unit(pg, x, y, p);
                 });
}

void two_plane_renderer::cover_pixel(page_data& pg, int x, int y, const ink& colour, double cover) {
    const int alpha = static_cast<int>(std::lround(std::clamp(cover, 0.0, 1.0) * 255));
    if (alpha <= 0)
        return;
    if (alpha >= 255 && !colour.is_own()) {
        put_pixel(pg, x, y, {colour, color_op::replace});
        return;
    }
    const auto shade = colour.seen_in(palette_);
    const std::uint8_t rgba[4] = {shade.r, shade.g, shade.b, static_cast<std::uint8_t>(alpha)};
    blend_pixel(pg, x, y, rgba);
}

void two_plane_renderer::smooth_line(const view& given, const ink& colour, double x0, double y0,
                                     double x1, double y1, double width, double strength) {
    if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1))
        return;
    const view v = fine(sized(given));
    auto& pg = page(given.page);
    // (Told in pixels, a whole number being the middle of one.)
    const auto pixel = [this](double unit, int origin) { return (unit + .5) * k_ - .5 + origin; };
    const double ax = pixel(x0, v.origin_x), ay = pixel(y0, v.origin_y);
    const double dx = pixel(x1, v.origin_x) - ax, dy = pixel(y1, v.origin_y) - ay;
    const double along = dx * dx + dy * dy, long_ = std::sqrt(along);
    // A pixel is covered as far as it lies within the half width, over the one pixel of the edge.
    const double half = std::max(width * k_, 1.0) / 2, reach = half + .5;
    const int left = std::max(0, v.origin_x), top = std::max(0, v.origin_y);
    const int right = std::min(pg.width - 1, v.origin_x + v.max_x),
              bottom = std::min(pg.height - 1, v.origin_y + v.max_y);
    const double low_y = std::max<double>(top, std::ceil(std::min(ay, ay + dy) - reach)),
                 high_y = std::min<double>(bottom, std::floor(std::max(ay, ay + dy) + reach));
    for (double row = low_y; row <= high_y; ++row) {
        double from = std::min(ax, ax + dx) - reach, to = std::max(ax, ax + dx) + reach;
        if (std::abs(dy) > 1e-9) {
            // (The part of the row within reach of the line, were it endless.)
            const double middle = ax + (row - ay) * dx / dy, spread = reach * long_ / std::abs(dy);
            from = std::max(from, middle - spread), to = std::min(to, middle + spread);
        }
        from = std::max<double>(left, std::ceil(from)),
        to = std::min<double>(right, std::floor(to));
        for (double col = from; col <= to; ++col) {
            const double px = col - ax, py = row - ay;
            const double t = along > 0 ? std::clamp((px * dx + py * dy) / along, 0.0, 1.0) : 0.0;
            const double off_x = px - t * dx, off_y = py - t * dy;
            const double off = std::sqrt(off_x * off_x + off_y * off_y);
            if (off < reach)
                cover_pixel(pg, static_cast<int>(col), static_cast<int>(row), colour,
                            std::min(1.0, reach - off) * strength);
        }
    }
}

void two_plane_renderer::smooth_dot(const view& v, const ink& colour, double x, double y,
                                    double radius, double strength) {
    // (A line of no length with round ends.)
    smooth_line(v, colour, x, y, x, y, radius * 2, strength);
}

void two_plane_renderer::smooth_picture(const view& given, const content::image& picture, double x,
                                        double y, double w, double h, double strength) {
    if (picture.format != content::pixel_format::rgba8 || !picture.valid() || picture.width <= 0 ||
        picture.height <= 0 || !std::isfinite(x) || !std::isfinite(y) || !(w > 0) || !(h > 0))
        return;
    const view v = fine(sized(given));
    auto& pg = page(given.page);
    // (Where the picture's corner falls, in pixels, a whole number being the edge of one.)
    const double wide = w * k_, high = h * k_;
    const double left = (x + .5) * k_ + v.origin_x - wide / 2,
                 top = (y + .5) * k_ + v.origin_y - high / 2;
    const auto from = [](double low, int edge) {
        return static_cast<int>(std::max<double>(std::max(0, edge), std::floor(low)));
    };
    const auto to = [](double high_edge, int size, int origin, int most) {
        return static_cast<int>(std::min<double>(std::min(size - 1, origin + most), high_edge));
    };
    const int x0 = from(left, v.origin_x), y0 = from(top, v.origin_y),
              x1 = to(std::ceil(left + wide), pg.width, v.origin_x, v.max_x),
              y1 = to(std::ceil(top + high), pg.height, v.origin_y, v.max_y);
    // Several places in each pixel are looked up, as many as the picture is drawn smaller by: a
    // place outside the picture is clear, so its edges are smooth too.
    const double across = picture.width / wide, down = picture.height / high;
    const int looks = std::clamp(static_cast<int>(std::ceil(std::max(across, down))), 2, 4);
    const auto texel = [&](int px, int py) -> const std::uint8_t* {
        return &picture.pixels[at(std::clamp(px, 0, picture.width - 1),
                                  std::clamp(py, 0, picture.height - 1), picture.width) *
                               4];
    };
    for (int row = y0; row <= y1; ++row)
        for (int col = x0; col <= x1; ++col) {
            double sum[4] = {}; // (each colour by how much of it covers)
            for (int j = 0; j < looks; ++j)
                for (int i = 0; i < looks; ++i) {
                    const double u = (col + (i + .5) / looks - left) * across,
                                 t = (row + (j + .5) / looks - top) * down;
                    if (u < 0 || t < 0 || u >= picture.width || t >= picture.height)
                        continue;
                    if (looks > 2) { // (so many places need no smoothing of their own)
                        const auto* c = texel(static_cast<int>(u), static_cast<int>(t));
                        for (int k = 0; k < 3; ++k)
                            sum[k] += static_cast<double>(c[3]) * c[k];
                        sum[3] += c[3];
                        continue;
                    }
                    // (Between the middles of the four texels about the place.)
                    const double fu = std::floor(u - .5), ft = std::floor(t - .5);
                    const double pu = u - .5 - fu, pt = t - .5 - ft;
                    const int iu = static_cast<int>(fu), it = static_cast<int>(ft);
                    for (int n = 0; n < 4; ++n) {
                        const auto* c = texel(iu + (n & 1), it + (n >> 1));
                        const double part =
                            ((n & 1) != 0 ? pu : 1 - pu) * ((n >> 1) != 0 ? pt : 1 - pt) * c[3];
                        for (int k = 0; k < 3; ++k)
                            sum[k] += part * c[k];
                        sum[3] += part;
                    }
                }
            const double cover = sum[3] / (255.0 * looks * looks) * std::clamp(strength, 0.0, 1.0);
            if (sum[3] <= 0)
                continue;
            const auto part = [&](int k) {
                return static_cast<std::uint8_t>(
                    std::lround(std::clamp(sum[k] / sum[3], 0.0, 255.0)));
            };
            cover_pixel(pg, col, row, content::rgb{part(0), part(1), part(2)}, cover);
        }
}

void two_plane_renderer::fill_spans(const view& v, const ink& color, int y0, int y1,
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
    if (p.op != color_op::replace && holding(v.page))
        settle();
    auto& pg = page(v.page);
    if (p.op == color_op::replace && pg.covers.empty()) {
        // (With nothing under the page to keep a note of, the rows are written whole.)
        const int left = std::clamp(v.origin_x + r.x, 0, pg.units_w) * k_;
        const int right = std::clamp(v.origin_x + r.x + std::max(0, r.w), 0, pg.units_w) * k_;
        const int top = std::clamp(v.origin_y + r.y, 0, pg.units_h) * k_;
        const int bottom = std::clamp(v.origin_y + r.y + std::max(0, r.h), 0, pg.units_h) * k_;
        for (int y = top; y < bottom && left < right; ++y) {
            const auto from = at(left, y, pg.width);
            const auto row = static_cast<std::ptrdiff_t>(from);
            std::fill_n(pg.index.begin() + row, right - left, p.color.entry());
            std::fill_n(pg.indexed.begin() + row, right - left,
                        static_cast<std::uint8_t>(p.color.is_own() ? 0 : 1));
            if (p.color.is_own())
                fill_colour(&pg.rgba[from * 4], static_cast<std::size_t>(right - left),
                            p.color.own());
        }
        return;
    }
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x)
            put_unit(pg, v.origin_x + r.x + x, v.origin_y + r.y + y, p);
}

void two_plane_renderer::replace_color(const view& v, const rect& r, const ink& from,
                                       const ink& to) {
    // Whether a pixel is drawn in `from`.
    const auto shows = [&from](const page_data& pg, std::size_t i) {
        if (!from.is_own())
            return pg.indexed[i] && pg.index[i] == from.entry();
        const auto c = from.own();
        const auto* const has = &pg.rgba[i * 4];
        return !pg.indexed[i] && has[0] == c.r && has[1] == c.g && has[2] == c.b && has[3] == 255;
    };
    // Calls `each(i)` for each pixel of the rectangle on the page, until it says to stop.
    const auto pixels = [&](const page_data& pg, auto&& each) {
        for (int uy = 0; uy < r.h; ++uy) {
            for (int ux = 0; ux < r.w; ++ux) {
                const int px = v.origin_x + r.x + ux, py = v.origin_y + r.y + uy;
                if (px < 0 || px >= pg.units_w || py < 0 || py >= pg.units_h)
                    continue;
                for (int y = py * k_; y < (py + 1) * k_; ++y)
                    for (int x = px * k_; x < (px + 1) * k_; ++x)
                        if (!each(at(x, y, pg.width)))
                            return;
            }
        }
    };
    // (What the world's brushes and the effects kept show is known once they are painted.)
    // (And what a layer of indices shows once it is laid on: it may show the colour too.)
    if (v.page == 0 && (world_ || !effects_.empty() || (kept_ && layer_.indices_only())))
        settle();
    if (keeping(v.page)) {
        // (A pixel of the over planes that holds nothing of its own changes only where what is
        // under it shows the colour and no mesh covers it: the frame is made whole first then.)
        const auto& over = page(0);
        bool under = false;
        pixels(over, [&](std::size_t i) {
            under = over.covers[i] == cover::none && shows(*under_, i);
            return !under;
        });
        if (under)
            settle();
    }
    auto& pg = page(v.page);
    const bool over = keeping(v.page);
    pixels(pg, [&](std::size_t i) {
        // (A pixel that holds only colours laid over it shows its colour.)
        if (over && (pg.covers[i] == cover::none || pg.covers[i] == cover::blends))
            return true;
        if (shows(pg, i)) {
            pen_into(pg.index[i], pg.indexed[i], &pg.rgba[i * 4], {to});
            // (In a colour of its own, or in an entry in place of one, the pixel holds all it is.)
            if (over && (from.is_own() || to.is_own()))
                pg.covers[i] = cover::whole;
        }
        return true;
    });
}

void two_plane_renderer::copy_rect(const view& src, int sx, int sy, int w, int h, const view& dst,
                                   int dx, int dy) {
    if (holding(src.page))
        settle();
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
                        if (!d.covers.empty())
                            took_whole(d, i, (dy + y) * k_ + py);
                    }
            }
        }
    }
}

namespace {

/// Moves the pixels of a plane `width` x `height`, `channels` values each, by (`dx`, `dy`) pixels
/// (both smaller than the plane); what comes in at an edge is `fill`, or without one is left as
/// it was.
template <class T>
void shift_plane(std::vector<T>& plane, int width, int height, int channels, int dx, int dy,
                 std::optional<T> fill) {
    const auto row = static_cast<std::size_t>(width) * static_cast<std::size_t>(channels);
    const auto kept =
        static_cast<std::size_t>(width - std::abs(dx)) * static_cast<std::size_t>(channels);
    const auto gap = static_cast<std::size_t>(std::abs(dx)) * static_cast<std::size_t>(channels);
    for (int n = 0; n < height; ++n) {
        // (Rows from the side the picture moves to, so that each is read before it is written.)
        const int y = dy > 0 ? height - 1 - n : n;
        T* to = plane.data() + static_cast<std::size_t>(y) * row;
        const int from_y = y - dy;
        if (from_y < 0 || from_y >= height) {
            if (fill)
                std::fill_n(to, row, *fill);
            continue;
        }
        const T* from = plane.data() + static_cast<std::size_t>(from_y) * row;
        if (dx >= 0) {
            std::memmove(to + gap, from, kept * sizeof(T));
            if (fill)
                std::fill_n(to, gap, *fill);
        } else {
            std::memmove(to, from + gap, kept * sizeof(T));
            if (fill)
                std::fill_n(to + kept, gap, *fill);
        }
    }
}

} // namespace

void two_plane_renderer::shift_screen(int width, int height, int dx, int dy) {
    if (dx == 0 && dy == 0)
        return;
    // (Only the whole screen is moved in place; any other part of it goes the long way.)
    if (width != width_ || height != height_) {
        renderer::shift_screen(width, height, dx, dy);
        return;
    }
    if (std::abs(dx) >= width || std::abs(dy) >= height) {
        clear(0, 0);
        return;
    }
    const int px = dx * k_, py = dy * k_;
    // (Colours waiting in an earlier palette are blended first: they are told apart by their
    // number alone. So is a layer that the move would take off the picture.)
    if (held_ > 0 || (kept_ && (std::max(0, layer_at_.x + px) >=
                                    std::min(page(0).width, layer_at_.x + px + layer_at_.w) ||
                                std::max(0, layer_at_.y + py) >=
                                    std::min(page(0).height, layer_at_.y + py + layer_at_.h))))
        settle();
    const auto move = [px, py](page_data& pg) {
        shift_plane<std::uint8_t>(pg.index, pg.width, pg.height, 1, px, py, 0);
        shift_plane<std::uint8_t>(pg.indexed, pg.width, pg.height, 1, px, py, 1);
        // (A pixel that shows its index leaves its colour unread.)
        shift_plane<std::uint8_t>(pg.rgba, pg.width, pg.height, 4, px, py, std::nullopt);
    };
    auto& screen = page(0);
    if (world_) {
        // (The pixels left open move with their planes, and the brushes with them.)
        auto& w = world_brushes_;
        w.units.x += dx;
        w.units.y += dy;
        shift_strokes(w.strokes, dx, dy);
    }
    move(screen);
    if (!kept_)
        return;
    move(*under_);
    // What comes in at the edges is over the layer and the effects, which may reach there: colour 0
    // of its own.
    shift_plane<cover>(screen.covers, screen.width, screen.height, 1, px, py, cover::whole);
    screen.cover_top = 0;
    screen.cover_bottom = screen.height;

    const int left = std::max(0, layer_at_.x + px), top = std::max(0, layer_at_.y + py);
    const int right = std::min(screen.width, layer_at_.x + px + layer_at_.w);
    const int bottom = std::min(screen.height, layer_at_.y + py + layer_at_.h);
    layer_at_ = {left,
                 top,
                 layer_at_.from_x + left - (layer_at_.x + px),
                 layer_at_.from_y + top - (layer_at_.y + py),
                 right - left,
                 bottom - top};

    std::erase_if(blends_, [&](pending_blend& b) {
        const int x = static_cast<int>(b.at % static_cast<std::size_t>(screen.width)) + px;
        const int y = static_cast<int>(b.at / static_cast<std::size_t>(screen.width)) + py;
        if (x < 0 || x >= screen.width || y < 0 || y >= screen.height)
            return true;
        b.at = at(x, y, screen.width);
        return false;
    });

    for (auto& call : effects_.calls) {
        // (A view of the whole page is sized before its origin moves.)
        call.v = sized(call.v);
        call.v.origin_x += dx;
        call.v.origin_y += dy;
    }
    shift_strokes(effects_.strokes, dx, dy);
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
        const bool covering = !pg.covers.empty();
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
                        if (covering)
                            took_index(pg, line + static_cast<std::size_t>(ux * k_ + n),
                                       uy * k_ + j);
                    }
                }
            }
        }
        return rect{x + c->left, y + c->top, w - c->left - c->right, h - c->top - c->bottom};
    }
    if (!sprite.valid() || sprite.width <= 0 || sprite.height <= 0)
        return std::nullopt;
    // (The same way: a backdrop in full colour is as large as the screen, and drawn every frame.)
    const auto c = raster::clip(v.max_x, v.max_y, x, y, sprite.width, sprite.height);
    if (!c)
        return std::nullopt;
    const int w = sprite.width, h = sprite.height;
    const int first = std::max(c->left, -(v.origin_x + x)),
              last = std::min(w - c->right, pg.units_w - (v.origin_x + x));
    const bool covering = !pg.covers.empty();
    for (int row = c->top; row < h - c->bottom; ++row) {
        const int uy = v.origin_y + y + row;
        if (uy < 0 || uy >= pg.units_h)
            continue;
        for (int py = uy * k_; py < (uy + 1) * k_; ++py) {
            const auto line = at(0, py, pg.width);
            for (int col = first; col < last; ++col) {
                const std::uint8_t* const s = &sprite.pixels[at(col, row, w) * 4];
                if (s[3] == 0)
                    continue;
                auto i = line + static_cast<std::size_t>((v.origin_x + x + col) * k_);
                for (int n = 0; n < k_; ++n, ++i) {
                    if (s[3] != 255) {
                        blend_at(pg, i, py, s);
                        continue;
                    }
                    // (An opaque colour is all the pixel holds, whatever it held.)
                    std::memcpy(&pg.rgba[i * 4], s, 4);
                    pg.index[i] = 0;
                    pg.indexed[i] = 0;
                    if (covering)
                        took_whole(pg, i, py);
                }
            }
        }
    }
    return rect{x + c->left, y + c->top, w - c->left - c->right, h - c->top - c->bottom};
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
        const auto place = place_of_layer(fine(v), x * k_, y * k_, sprite.width, sprite.height,
                                          pg.width, pg.height);
        if (!place)
            return {};
        if (pg.covers.empty() && !(world_ && !kept_ && &pg == pages_[0].get()))
            // (Nothing is kept under the page: the colours are laid straight down.)
            for_layer_pixels(
                sprite, *place, pg.width, [&](std::size_t i, int, const std::uint8_t* c) {
                    blend_into(pg.index[i], pg.indexed[i], &pg.rgba[i * 4], c, palette_);
                });
        else
            for_layer_pixels(
                sprite, *place, pg.width,
                [&](std::size_t i, int py, const std::uint8_t* c) { blend_at(pg, i, py, c); });
        return raster::scaled_area(v, x, y, w, h);
    }
    // (Sampled at the picture's pixels; the part drawn is told in units.)
    stretch(pg, fine(v), x * k_, y * k_, w * k_, h * k_, sprite);
    return raster::scaled_area(v, x, y, w, h);
}

void two_plane_renderer::draw_sprite_behind(const view& given, int x, int y, int w, int h,
                                            const content::image& sprite, const hidden_by& by) {
    if (!by.depths || by.per_unit != k_ || !sprite.valid()) {
        draw_sprite_scaled(given, x, y, w, h, sprite);
        return;
    }
    if (sprite.width > 0 && sprite.height > 0 && w != 0 && h != 0)
        stretch(page(given.page), fine(sized(given)), x * k_, y * k_, w * k_, h * k_, sprite, &by);
}

void two_plane_renderer::plot_behind(const view& v, const pen& p, int x, int y,
                                     const hidden_by& by) {
    if (!by.depths || by.per_unit != k_) {
        plot(v, p, x, y);
        return;
    }
    if (p.op != color_op::replace && holding(v.page))
        settle();
    auto& pg = page(v.page);
    if (v.cuts(x, y))
        return;
    const int ux = x + v.origin_x, uy = y + v.origin_y;
    for (int py = uy * k_; py < (uy + 1) * k_; ++py)
        for (int px = ux * k_; px < (ux + 1) * k_; ++px)
            if (!by.hides(px, py))
                put_pixel(pg, px, py, p);
}

void two_plane_renderer::stretch(page_data& pg, const view& v, int x, int y, int w, int h,
                                 const content::image& sprite, const hidden_by* by) {
    const int dst_w = std::abs(w), dst_h = std::abs(h);
    const auto c = raster::clip(v.max_x, v.max_y, x, y, dst_w, dst_h);
    if (!c)
        return;
    // Which columns and rows of the picture each of the page's shows, worked out once.
    const auto across = raster::stretched_axis(x, dst_w, sprite.width, c->left, c->right, w < 0,
                                               v.origin_x, pg.width);
    const auto down = raster::stretched_axis(y, dst_h, sprite.height, c->top, c->bottom, h < 0,
                                             v.origin_y, pg.height);
    const auto cols = across.source.size();
    if (cols == 0)
        return;
    const bool covering = !pg.covers.empty();
    const bool rgba = sprite.format == content::pixel_format::rgba8;
    for (std::size_t r = 0; r < down.source.size(); ++r) {
        const int py = down.first + static_cast<int>(r);
        const auto line = at(across.first, py, pg.width);
        const auto from = at(0, down.source[r], sprite.width);
        std::uint8_t* index = pg.index.data() + line;
        std::uint8_t* mark = pg.indexed.data() + line;
        if (!rgba) {
            const std::uint8_t* src = sprite.pixels.data() + from;
            for (std::size_t n = 0; n < cols; ++n)
                if (const auto colour = src[across.source[n]];
                    colour && !(by && by->hides(across.first + static_cast<int>(n), py))) {
                    index[n] = colour;
                    mark[n] = 1;
                    if (covering)
                        took_index(pg, line + n, py);
                }
            continue;
        }
        const std::uint8_t* src = sprite.pixels.data() + from * 4;
        std::uint8_t* to = pg.rgba.data() + line * 4;
        for (std::size_t n = 0; n < cols; ++n) {
            const std::uint8_t* s = src + static_cast<std::size_t>(across.source[n]) * 4;
            if (by && by->hides(across.first + static_cast<int>(n), py))
                continue;
            if (s[3] == 255) {
                // (An opaque colour is all the pixel holds, whatever it held.)
                std::memcpy(to + n * 4, s, 4);
                index[n] = 0;
                mark[n] = 0;
                if (covering)
                    took_whole(pg, line + n, py);
            } else if (s[3] != 0) {
                blend_at(pg, line + n, py, s);
            }
        }
    }
}

int two_plane_renderer::draw_text(const view& given, const content::font& coarse, text_style& style,
                                  int x, int y, std::string_view text, unsigned clipping) {
    // (A font that has a finer finish of itself for this many pixels to a unit is drawn in it:
    // the same measures, so the same places, but each of its pixels is one of the picture's.)
    const content::font& font = coarse.fine && coarse.fine->detail == k_ ? *coarse.fine : coarse;
    const view v = sized(given);
    auto& pg = page(v.page);
    if (font.needs_fine_text())
        return raster::fine_text(
            v, font, style, x, y, text, clipping, k_, pg.units_w, pg.units_h,
            [&](int px, int py, const ink& c) { put_pixel(pg, px, py, {c, color_op::replace}); },
            [&](int px, int py, const ink& c, int cover) {
                // (laid over what is shown there, as a partly clear picture is)
                const auto shade = c.seen_in(palette_);
                const auto alpha =
                    static_cast<std::uint8_t>((cover * 255 + content::font::full_coverage / 2) /
                                              content::font::full_coverage);
                const std::uint8_t rgba[4] = {shade.r, shade.g, shade.b, alpha};
                blend_pixel(pg, px, py, rgba);
            },
            soft_text_);
    return raster::text(v, font, style, x, y, text, clipping, [&](int ux, int uy, const ink& c) {
        put_unit(pg, ux, uy, {c, color_op::replace});
    });
}

int two_plane_renderer::text_width(const content::font& font, std::string_view text) const {
    return raster::text_width(font, text);
}

frame_planes two_plane_renderer::planes(page_id id) const {
    if (holding(id))
        const_cast<two_plane_renderer*>(this)->settle();
    const auto& pg = page(id);
    return {pg.width, pg.height, pg.index, pg.indexed, pg.rgba, palette_};
}

void two_plane_renderer::restore(const frame_planes& planes, page_id id) {
    if (holding(id))
        settle();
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
    if (holding(id))
        const_cast<two_plane_renderer*>(this)->settle();
    return page(id).index;
}
std::span<const std::uint8_t> two_plane_renderer::marks(page_id id) const {
    if (holding(id))
        const_cast<two_plane_renderer*>(this)->settle();
    return page(id).indexed;
}
std::span<const std::uint8_t> two_plane_renderer::colours(page_id id) const {
    if (holding(id))
        const_cast<two_plane_renderer*>(this)->settle();
    return page(id).rgba;
}

void two_plane_renderer::set_layers_kept(bool kept) {
    if (!kept)
        settle();
    keep_layers_ = kept;
}

void two_plane_renderer::place_layer(const view& given, int x, int y, int w, int h,
                                     mesh_layer& layer) {
    // (One layer a frame is kept: one put in after it makes the frame whole first.)
    settle_layer();
    layer.set_palette(palette_);
    const bool of_page_pixels = layer.width() > 0 && layer.height() > 0 &&
                                w * k_ == layer.width() && h * k_ == layer.height();
    if (of_page_pixels && layer.indices_only() && (!keep_layers_ || given.page != 0)) {
        // (Drawn at once, as indices.)
        auto& pg = page(given.page);
        const auto place = place_of_layer(fine(sized(given)), x * k_, y * k_, layer.width(),
                                          layer.height(), pg.width, pg.height);
        const auto& meshes = layer.index_picture();
        if (place && meshes.valid())
            lay_indices(refs(pg), meshes, *place);
        return;
    }
    if (!keep_layers_ || given.page != 0 || !of_page_pixels) {
        draw_sprite_scaled(given, x, y, w, h, layer.picture());
        return;
    }
    auto& screen = page(0);
    const auto place = place_of_layer(fine(sized(given)), x * k_, y * k_, layer.width(),
                                      layer.height(), screen.width, screen.height);
    if (!place || place->w <= 0 || place->h <= 0) {
        // (None of it lands on the page: drawn at once, it would draw nothing.)
        (void)layer.picture();
        return;
    }
    // The screen's planes become the under planes, and the over planes (those of the frame before,
    // their notes cleared) the screen.
    auto over = std::move(spare_);
    const auto pixels =
        static_cast<std::size_t>(screen.width) * static_cast<std::size_t>(screen.height);
    if (!over || over->width != screen.width || over->height != screen.height) {
        over = std::make_unique<page_data>();
        over->width = screen.width;
        over->height = screen.height;
        over->index.assign(pixels, 0);
        over->indexed.assign(pixels, 0);
        over->rgba.assign(pixels * 4, 0);
        over->covers.assign(pixels, cover::none);
    } else if (over->cover_top < over->cover_bottom) {
        const auto row = static_cast<std::size_t>(over->width);
        std::fill(over->covers.begin() +
                      static_cast<std::ptrdiff_t>(static_cast<std::size_t>(over->cover_top) * row),
                  over->covers.begin() + static_cast<std::ptrdiff_t>(
                                             static_cast<std::size_t>(over->cover_bottom) * row),
                  cover::none);
    }
    over->units_w = screen.units_w;
    over->units_h = screen.units_h;
    over->cover_top = over->cover_bottom = 0;
    under_ = std::move(pages_[0]);
    pages_[0] = std::move(over);
    std::swap(layer_, layer);
    layer_at_ = *place;
    layer_palette_ = palette_;
    kept_ = true;
    told_ = false;
    held_ = 0;
}

frame two_plane_renderer::describe_frame() {
    // (An executor blends all the colours waiting in one palette.)
    if (held_ > 0)
        settle();
    told_ = true;
    return told();
}

frame two_plane_renderer::told() {
    frame f;
    const auto& screen = page(0);
    f.width = screen.width;
    f.height = screen.height;
    f.palette = palette_;
    f.pixels_per_unit = k_;
    f.world = world_ ? &world_brushes_ : nullptr;
    if (!kept_) {
        f.under = {screen.index, screen.indexed, screen.rgba};
        return f;
    }
    f.under = {under_->index, under_->indexed, under_->rgba};
    f.meshes = &layer_;
    f.meshes_at = layer_at_;
    f.meshes_palette = layer_palette_;
    f.over = {screen.index, screen.indexed, screen.rgba};
    f.covers = screen.covers;
    f.blends = blends_;
    f.over_top = screen.cover_top;
    f.over_bottom = screen.cover_bottom;
    f.effects = effects_.empty() ? nullptr : &effects_;
    return f;
}

void two_plane_renderer::resolve_world_now() {
    if (!world_)
        return;
    world_ = false;
    auto& pg = kept_ ? *under_ : page(0);
    resolve_world(refs(pg), k_, world_brushes_);
    world_brushes_.clear();
}

void two_plane_renderer::settle() {
    if (!kept_) {
        resolve_world_now();
        return;
    }
    settle_layer();
}

void two_plane_renderer::settle_layer() {
    if (!kept_)
        return;
    resolve_world_now();
    auto described = told();
    auto& under = *under_;
    {
        const core::stage_scope laying(core::stage::layer_blend);
        // (A layer of indices alone is laid on as indices: they follow the palette from here on, as
        // what is drawn by index does.)
        const bool indices = layer_.indices_only();
        const auto& meshes = indices ? layer_.index_picture() : layer_.picture();
        if (indices && meshes.valid())
            lay_indices(refs(under), meshes, layer_at_);
        else if (meshes.valid() && meshes.format == content::pixel_format::rgba8)
            for_layer_pixels(meshes, layer_at_, under.width,
                             [&](std::size_t i, int, const std::uint8_t* c) {
                                 blend_into(under.index[i], under.indexed[i], &under.rgba[i * 4], c,
                                            layer_palette_);
                             });
    }
    if (!effects_.empty())
        replay_effects(refs(under), k_, effects_);
    if (held_ > 0) {
        // (The colours laid before the palette changed, in the palette they were laid in.)
        frame before = described;
        before.blends = described.blends.first(held_);
        before.palette = held_palette_;
        before.over_top = before.over_bottom = 0;
        merge_over(refs(under), before);
        described.blends = described.blends.subspan(held_);
    }
    merge_over(refs(under), described);
    kept_ = false;
    std::swap(pages_[0], under_);
    spare_ = std::move(under_);
    blends_.clear();
    held_ = 0;
    effects_.clear();
}

void two_plane_renderer::discard() {
    world_ = false;
    world_brushes_.clear();
    effects_.clear();
    if (!kept_)
        return;
    kept_ = false;
    std::swap(pages_[0], under_);
    spare_ = std::move(under_);
    blends_.clear();
    held_ = 0;
    layer_.start(0, 0);
}

void two_plane_renderer::set_brushes_kept(bool kept) {
    if (!kept)
        settle();
    keep_brushes_ = kept;
}

void two_plane_renderer::keep_world(world_brushes& w) {
    // (One world a frame, put in before the layer: one put in after it is drawn at once.)
    if (!keeps_brushes() || kept_) {
        renderer::keep_world(w);
        return;
    }
    resolve_world_now();
    auto& pg = page(0);
    bool any = false;
    for (int y = 0; y < w.units.h; ++y)
        for (int x = 0; x < w.units.w; ++x) {
            const auto u = static_cast<std::size_t>(y) * static_cast<std::size_t>(w.units.w) +
                           static_cast<std::size_t>(x);
            if (u >= w.open.size() || u >= w.colours.size() || !w.open[u])
                continue;
            const int ux = w.units.x + x, uy = w.units.y + y;
            if (ux < 0 || ux >= pg.units_w || uy < 0 || uy >= pg.units_h)
                continue;
            // (A pixel is left open only where it shows its index and its colour is clear, as a
            // clear screen leaves it: painted, it is then as it was but for its index.)
            bool clear = true;
            for (int py = uy * k_; py < (uy + 1) * k_ && clear; ++py)
                for (int px = ux * k_; px < (ux + 1) * k_; ++px) {
                    const auto i = at(px, py, pg.width);
                    const auto* c = &pg.rgba[i * 4];
                    if (!pg.indexed[i] || c[0] != 0 || c[1] != 0 || c[2] != 0 || c[3] != 0) {
                        clear = false;
                        break;
                    }
                }
            if (!clear) {
                if (w.colours[u] != 0)
                    put_unit(pg, ux, uy, {w.colours[u], color_op::replace});
                continue;
            }
            for (int py = uy * k_; py < (uy + 1) * k_; ++py)
                std::fill_n(pg.indexed.begin() +
                                static_cast<std::ptrdiff_t>(at(ux * k_, py, pg.width)),
                            k_, std::uint8_t{0});
            any = true;
        }
    if (!any)
        return;
    std::swap(world_brushes_, w);
    world_ = true;
}

bool two_plane_renderer::keep_effect(const view& v, const pen& p, int x0, int y0, int x1, int y1,
                                     bool line, int shift_x, int shift_y) {
    if (!keeps_brushes() || !kept_ || v.page != 0 || p.op != color_op::replace)
        return false;
    // (Only while nothing but effects is over the layer: what is kept lies under all drawn after.)
    const auto& over = page(0);
    if (over.cover_top < over.cover_bottom || !blends_.empty())
        return false;
    // (A dot just right of the last dot or row of dots of its colour, in its view and at its
    // shift, lengthens it into a row: as many units, one stroke.)
    if (!line && !effects_.calls.empty() && !effects_.strokes.empty()) {
        auto& last = effects_.calls.back();
        auto& drawn = effects_.strokes.strokes.back();
        const auto& u = last.v;
        const bool same_view = u.page == v.page && u.origin_x == v.origin_x &&
                               u.origin_y == v.origin_y && u.max_x == v.max_x &&
                               u.max_y == v.max_y && u.skip_x == v.skip_x &&
                               u.clip_lines == v.clip_lines;
        const float sx =
            static_cast<float>(x0 + v.origin_x) + 0.5f + static_cast<float>(shift_x) / 256.0f;
        const float sy =
            static_cast<float>(y0 + v.origin_y) + 0.5f + static_cast<float>(shift_y) / 256.0f;
        if (same_view && last.p.color == p.color && last.p.op == p.op && last.y0 == y0 &&
            last.y1 == y0 && last.x1 + 1 == x0 && last.x0 <= last.x1 && drawn.y0 == sy &&
            drawn.y1 == sy && drawn.x1 + 1.0f == sx) {
            last.line = true;
            last.x1 = x0;
            drawn.x1 = sx;
            return true;
        }
    }
    effects_.calls.push_back({v, p, x0, y0, x1, y1, line});
    const view s = sized(v);
    const rect clip{s.origin_x, s.origin_y, s.max_x + 1, s.max_y + 1};
    const float dx = static_cast<float>(shift_x) / 256.0f;
    const float dy = static_cast<float>(shift_y) / 256.0f;
    const auto place = [](int n, int origin, float d) {
        return static_cast<float>(n + origin) + 0.5f + d;
    };
    const int ex = line ? x1 : x0, ey = line ? y1 : y0;
    effects_.strokes.add(clip, {place(x0, v.origin_x, dx), place(y0, v.origin_y, dy),
                                place(ex, v.origin_x, dx), place(ey, v.origin_y, dy),
                                static_cast<std::uint32_t>(p.color.number())});
    return true;
}

const content::image& two_plane_renderer::screen_image() {
    const core::stage_scope timed(core::stage::composite);
    settle();
    // (Composited from the page where it is, into the picture kept from the last frame.)
    const auto& pg = page(0);
    composite_planes(pg.width, pg.height, pg.index, pg.indexed, pg.rgba, palette_, screen_image_);
    return screen_image_;
}

content::image two_plane_renderer::snapshot() {
    settle();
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
