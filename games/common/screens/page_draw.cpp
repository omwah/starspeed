#include "games/common/screens/page_draw.h"

#include "games/common/art/builtin_art.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

content::image in_full_colour(const content::image& picture, bool clear_first) {
    if (picture.format == content::pixel_format::rgba8)
        return picture;
    content::image out;
    out.format = content::pixel_format::rgba8;
    out.width = picture.width, out.height = picture.height;
    out.pixels.reserve(picture.pixels.size() * 4);
    for (const auto i : picture.pixels) {
        const auto c = picture.pal ? picture.pal->colors[i] : content::rgb{i, i, i};
        out.pixels.insert(
            out.pixels.end(),
            {c.r, c.g, c.b, static_cast<std::uint8_t>(clear_first && i == 0 ? 0 : 255)});
    }
    return out;
}

namespace {

/// The entries a picture in full colour may take on a display of 256 colours: neither 0, which is
/// clear, nor those from 192, which the ships of a fight bring their own colours for.
constexpr std::size_t first_ship_entry = 192;

} // namespace

content::image entries_nearest(const content::image& picture, const content::palette& colours,
                               const std::bitset<256>& changing) {
    const auto allowed = [&](std::size_t entry) {
        return entry < first_ship_entry && !changing.test(entry);
    };
    std::size_t first = 1;
    while (first + 1 < first_ship_entry && !allowed(first))
        ++first;
    // (An entry that may not be taken is given the colour of one that may, and is then that one.)
    auto from = colours;
    for (std::size_t i = 1; i < from.colors.size(); ++i)
        if (!allowed(i))
            from.colors[i] = colours.colors[first];
    auto out = render::in_nearest_entries(picture, from);
    for (auto& entry : out.pixels)
        if (entry != 0 && !allowed(entry))
            entry = static_cast<std::uint8_t>(first);
    out.pal = colours;
    return out;
}

std::shared_ptr<const content::image>
palette_companion(const content::image& full, const core::layout_space& space,
                  const content::palette& colours, const std::bitset<256>& changing, bool unseen) {
    auto out = std::make_shared<content::image>();
    if (unseen || !full.valid() || full.format != content::pixel_format::rgba8) {
        out->width = std::max(space.width, 0), out->height = std::max(space.height, 0);
        out->pixels.assign(static_cast<std::size_t>(out->width) *
                               static_cast<std::size_t>(out->height),
                           std::uint8_t{0});
        out->pal = colours;
        return out;
    }
    const auto fitted = full.width == space.width && full.height == space.height
                            ? std::optional<content::image>()
                            : scaled_picture(full, {0, 0, full.width, full.height}, space.width,
                                             space.height, picture_look::fit::stretch);
    *out = entries_nearest(fitted ? *fitted : full, colours, changing);
    return out;
}

laid_picture lay_picture(std::shared_ptr<const content::image> picture,
                         const core::layout_space& space, const content::palette& colours,
                         bool unseen, const std::bitset<256>& changing) {
    if (!picture || picture->format != content::pixel_format::rgba8)
        return {std::move(picture), nullptr};
    auto entries = palette_companion(*picture, space, colours, changing, unseen);
    return {std::move(entries), std::move(picture)};
}

namespace {

/// What the pixels of one axis of a scaled picture are made of.
struct axis_part {
    int first = 0;
    std::vector<float> weights; ///< (empty: outside the picture)
};

/// `size` pixels, of which those from `start` for `length` show `count` pixels of a picture from
/// `from`, each mixed from the nearest of them.
std::vector<axis_part> axis_of(int size, double start, double length, int from, int count) {
    std::vector<axis_part> out(static_cast<std::size_t>(std::max(0, size)));
    const double step = count / std::max(length, 1e-6), reach = std::max(1.0, step);
    for (int i = 0; i < size; ++i) {
        const double at = (i + .5 - start) * step;
        if (at < 0 || at >= count)
            continue;
        auto& part = out[static_cast<std::size_t>(i)];
        const int low = std::max(0, static_cast<int>(std::floor(at - .5 - reach)) + 1);
        const int high = std::min(count - 1, static_cast<int>(std::ceil(at - .5 + reach)) - 1);
        double total = 0;
        for (int k = low; k <= high; ++k) {
            const double w = std::max(0.0, 1 - std::abs(k + .5 - at) / reach);
            part.weights.push_back(static_cast<float>(w));
            total += w;
        }
        if (total <= 0) {
            part.first = from + std::clamp(static_cast<int>(at), 0, count - 1);
            part.weights.assign(1, 1.f);
            continue;
        }
        part.first = from + low;
        for (auto& w : part.weights)
            w = static_cast<float>(w / total);
    }
    return out;
}

/// An RGBA picture in the entries of a palette: what is more than half clear is entry 0.
content::image in_entries_of(const content::image& picture, const content::palette& colours) {
    content::image out;
    out.width = picture.width, out.height = picture.height;
    out.pixels.reserve(picture.pixels.size() / 4);
    std::unordered_map<std::uint32_t, std::uint8_t> known;
    for (std::size_t i = 0; i + 3 < picture.pixels.size(); i += 4) {
        const auto* c = &picture.pixels[i];
        if (c[3] < 128) {
            out.pixels.push_back(0);
            continue;
        }
        const auto [at, fresh] = known.try_emplace(static_cast<std::uint32_t>(c[0]) << 16 |
                                                   static_cast<std::uint32_t>(c[1]) << 8 | c[2]);
        if (fresh) {
            // (Any but entry 0, which is clear.)
            int best = 1;
            long least = 1L << 30;
            for (int k = 1; k < 256; ++k) {
                const auto& e = colours.colors[static_cast<std::size_t>(k)];
                const long dr = e.r - c[0], dg = e.g - c[1], db = e.b - c[2];
                if (const long far = 3 * dr * dr + 6 * dg * dg + db * db; far < least)
                    best = k, least = far;
            }
            at->second = static_cast<std::uint8_t>(best);
        }
        out.pixels.push_back(at->second);
    }
    return out;
}

content::rgb mixed(const content::rgb& a, const content::rgb& b, int percent) {
    const auto part = [percent](int from, int to) {
        return static_cast<std::uint8_t>(from + (to - from) * percent / 100);
    };
    return {part(a.r, b.r), part(a.g, b.g), part(a.b, b.b)};
}

} // namespace

content::image scaled_picture(const content::image& picture, const render::rect& part, int w, int h,
                              picture_look::fit how, int tall) {
    content::image out;
    out.format = content::pixel_format::rgba8;
    out.width = std::max(0, w), out.height = std::max(0, h);
    out.pixels.assign(static_cast<std::size_t>(out.width) * out.height * 4, 0);
    if (w <= 0 || h <= 0 || part.w <= 0 || part.h <= 0)
        return out;
    double wide = w, high = h;
    if (how != picture_look::fit::stretch) {
        const double own_h = part.h * 100.0 / tall;
        const double a = static_cast<double>(w) / part.w, b = h / own_h;
        const double scale = how == picture_look::fit::inside ? std::min(a, b) : std::max(a, b);
        wide = part.w * scale, high = own_h * scale;
    }
    const auto across = axis_of(w, (w - wide) / 2, wide, part.x, part.w);
    const auto down = axis_of(h, (h - high) / 2, high, part.y, part.h);
    // (The rows first, each only once, with the colours by how much of them covers.)
    std::vector<float> rows(static_cast<std::size_t>(w) * part.h * 4, 0.f);
    for (int y = 0; y < part.h; ++y)
        for (int x = 0; x < w; ++x) {
            const auto& from = across[static_cast<std::size_t>(x)];
            float sum[4] = {};
            for (std::size_t k = 0; k < from.weights.size(); ++k) {
                const auto* c = &picture.pixels[(static_cast<std::size_t>(part.y + y) *
                                                     static_cast<std::size_t>(picture.width) +
                                                 static_cast<std::size_t>(from.first) + k) *
                                                4];
                const float cover = from.weights[k] * static_cast<float>(c[3]);
                for (int n = 0; n < 3; ++n)
                    sum[n] += cover * static_cast<float>(c[n]);
                sum[3] += cover;
            }
            std::copy_n(sum, 4, &rows[(static_cast<std::size_t>(y) * w + x) * 4]);
        }
    for (int y = 0; y < h; ++y) {
        const auto& from = down[static_cast<std::size_t>(y)];
        for (int x = 0; x < w; ++x) {
            float sum[4] = {};
            for (std::size_t k = 0; k < from.weights.size(); ++k) {
                const auto* c = &rows[((static_cast<std::size_t>(from.first - part.y) + k) *
                                           static_cast<std::size_t>(w) +
                                       static_cast<std::size_t>(x)) *
                                      4];
                for (int n = 0; n < 4; ++n)
                    sum[n] += from.weights[k] * c[n];
            }
            if (sum[3] < .5f)
                continue;
            auto* to = &out.pixels[(static_cast<std::size_t>(y) * w + x) * 4];
            for (int n = 0; n < 3; ++n)
                to[n] =
                    static_cast<std::uint8_t>(std::clamp(std::lround(sum[n] / sum[3]), 0L, 255L));
            to[3] = static_cast<std::uint8_t>(std::clamp(std::lround(sum[3]), 0L, 255L));
        }
    }
    return out;
}

kept_pictures::one& kept_pictures::at(const key& k, const std::function<content::image()>& make) {
    const auto found = made_.find(k);
    if (found != made_.end())
        return found->second;
    // (A page has a few dozen; a window sized again and again starts over.)
    if (made_.size() >= 256)
        made_.clear();
    return made_.emplace(k, one{make(), std::nullopt, {}}).first->second;
}

void kept_pictures::keep_only(std::span<const content::image* const> pictures) {
    std::erase_if(made_, [&](const auto& made) {
        return std::ranges::none_of(pictures, [&](const content::image* picture) {
            return picture->pixels.data() == std::get<0>(made.first);
        });
    });
}

void kept_pictures::put(render::renderer& r, one& picture, const render::rect& area,
                        const render::view& v) {
    if (r.draws_full_colour()) {
        r.draw_sprite_scaled(v, area.x, area.y, area.w, area.h, picture.full);
        return;
    }
    if (!picture.entries || picture.of.colors != r.palette().colors) {
        picture.of = r.palette();
        picture.entries = in_entries_of(picture.full, picture.of);
    }
    r.draw_sprite_scaled(v, area.x, area.y, area.w, area.h, *picture.entries);
}

void kept_pictures::draw(render::renderer& r, const content::image& picture,
                         const render::rect& area, const picture_look& look,
                         const render::view& v) {
    if (area.w <= 0 || area.h <= 0 || !picture.valid() || picture.width <= 0 || picture.height <= 0)
        return;
    const int per_unit = std::max(1, r.pixels_per_unit());
    const auto part = look.part.value_or(render::rect{0, 0, picture.width, picture.height});
    const auto tint = look.tint ? 1u << 24 | static_cast<std::uint32_t>(look.tint->r) << 16 |
                                      static_cast<std::uint32_t>(look.tint->g) << 8 | look.tint->b
                                : 0u;
    const int tall = look.tall;
    const key k{picture.pixels.data(),
                area.w,
                area.h,
                per_unit,
                tint,
                static_cast<std::uint32_t>(part.x) << 16 | static_cast<std::uint32_t>(part.y),
                static_cast<std::uint32_t>(part.w) << 16 | static_cast<std::uint32_t>(part.h),
                (look.strength * 1000 + tall) * 16 + static_cast<int>(look.how) +
                    (look.mirrored ? 4 : 0) + (look.clear_first ? 8 : 0)};
    auto& made = at(k, [&] {
        const content::image* from = &picture;
        content::image full;
        if (picture.format != content::pixel_format::rgba8)
            full = in_full_colour(picture, look.clear_first), from = &full;
        auto out =
            scaled_picture(*from, part, area.w * per_unit, area.h * per_unit, look.how, tall);
        if (look.mirrored)
            for (int y = 0; y < out.height; ++y)
                for (int x = 0; x < out.width / 2; ++x)
                    std::swap_ranges(out.pixels.begin() + (std::ptrdiff_t{y} * out.width + x) * 4,
                                     out.pixels.begin() +
                                         (std::ptrdiff_t{y} * out.width + x + 1) * 4,
                                     out.pixels.begin() +
                                         (std::ptrdiff_t{y} * out.width + out.width - 1 - x) * 4);
        for (std::size_t i = 0; i < out.pixels.size(); i += 4) {
            if (look.tint)
                out.pixels[i] = look.tint->r, out.pixels[i + 1] = look.tint->g,
                out.pixels[i + 2] = look.tint->b;
            out.pixels[i + 3] = static_cast<std::uint8_t>(out.pixels[i + 3] *
                                                          std::clamp(look.strength, 0, 100) / 100);
        }
        return out;
    });
    put(r, made, area, v);
}

void draw_view_over(render::renderer& r, kept_pictures& kept, const content::image* view,
                    const render::rect& area, const render::view& v) {
    if (view && view->format == content::pixel_format::rgba8 && r.draws_full_colour())
        kept.draw(r, *view, area, {.how = picture_look::fit::stretch}, v);
}

void kept_pictures::draw_sky(render::renderer& r, const content::image* planet,
                             const render::rect& area, unsigned seed, const content::rgb& ground,
                             const content::rgb& star, const content::rgb& dim, int tall) {
    if (area.w <= 0 || area.h <= 0)
        return;
    const int per_unit = std::max(1, r.pixels_per_unit());
    const key k{planet ? static_cast<const void*>(planet->pixels.data()) : this,
                area.w,
                area.h,
                per_unit,
                2u << 24 | seed % 0xFFFFu,
                0,
                0,
                tall};
    auto& made = at(k, [&] {
        const int w = area.w * per_unit, h = area.h * per_unit;
        content::image out;
        out.format = content::pixel_format::rgba8;
        out.width = w, out.height = h;
        out.pixels.resize(static_cast<std::size_t>(w) * h * 4);
        for (std::size_t i = 0; i < out.pixels.size(); i += 4)
            out.pixels[i] = ground.r, out.pixels[i + 1] = ground.g, out.pixels[i + 2] = ground.b,
            out.pixels[i + 3] = 255;
        const auto lay = [&](int x, int y, const content::rgb& c, int percent) {
            if (x < 0 || y < 0 || x >= w || y >= h)
                return;
            auto* to = &out.pixels[(static_cast<std::size_t>(y) * w + x) * 4];
            const auto now = mixed({to[0], to[1], to[2]}, c, percent);
            to[0] = now.r, to[1] = now.g, to[2] = now.b;
        };
        unsigned state = 913u + 71u * seed;
        const auto next = [&state](int below) {
            state = state * 1103515245u + 12345u;
            return static_cast<int>((state >> 16) % static_cast<unsigned>(std::max(1, below)));
        };
        const int stars = area.w * area.h / 900;
        for (int i = 0; i < stars; ++i) {
            const int x = next(w), y = next(h), size = i % 13 == 0 ? per_unit : (per_unit + 1) / 2;
            for (int dy = 0; dy < size; ++dy)
                for (int dx = 0; dx < size; ++dx)
                    lay(x + dx, y + dy, i % 5 ? dim : star, i % 3 ? 60 : 100);
        }
        if (planet && planet->format == content::pixel_format::rgba8) {
            const int size = std::min(w, h * tall / 100) * 84 / 100, high = size * 100 / tall;
            const auto body = scaled_picture(*planet, {0, 0, planet->width, planet->height}, size,
                                             high, picture_look::fit::stretch);
            const int left = (w - size) / 2, top = (h - high) / 2;
            for (int y = 0; y < high; ++y)
                for (int x = 0; x < size; ++x)
                    if (const auto* c = &body.pixels[(static_cast<std::size_t>(y) * size + x) * 4];
                        c[3] > 0)
                        lay(left + x, top + y, {c[0], c[1], c[2]}, c[3] * 100 / 255);
        }
        return out;
    });
    put(r, made, area);
}

// ------------------------------------------------------------------------------- words and shapes

int page_pen::entry(std::string_view name) const {
    const auto at = theme.find(name);
    return at == theme.end() ? -1 : at->second;
}

content::rgb page_pen::colour(std::string_view name) const {
    return r.palette().colors[static_cast<std::size_t>(std::clamp(entry(name), 0, 255))];
}

void page_pen::fill(const render::rect& a, std::string_view name) const {
    if (const int c = entry(name); c >= 0 && a.w > 0 && a.h > 0)
        r.fill_rect({}, {static_cast<render::color_index>(c), render::color_op::replace}, a);
}

void page_pen::frame(const render::rect& a, std::string_view name) const {
    if (const int c = entry(name); c >= 0)
        ui::draw_frame(r, {}, a, static_cast<render::color_index>(c));
}

std::string cut_words(const render::renderer& r, const content::font& font, std::string words,
                      int room) {
    if (r.text_width(font, words) <= room)
        return words;
    // (A letter of several bytes goes whole.)
    const auto drop = [&words] {
        while (words.size() > 1 && (static_cast<unsigned char>(words.back()) & 0xC0) == 0x80)
            words.pop_back();
        words.pop_back();
    };
    while (!words.empty() && r.text_width(font, words + "...") > room)
        drop();
    while (!words.empty() && words.back() == ' ')
        words.pop_back();
    return words + "...";
}

std::vector<std::string> wrap_to(const render::renderer& r, const content::font& font,
                                 const std::string& words, int room, std::size_t most) {
    auto lines = ui::wrap_text(r, font, words, room);
    if (lines.size() <= most)
        return lines;
    std::string rest;
    for (std::size_t i = most - 1; i < lines.size(); ++i)
        rest += (rest.empty() ? "" : " ") + lines[i];
    lines.resize(most);
    lines.back() = cut_words(r, font, rest, room);
    return lines;
}

void page_pen::text(int x, int y, std::string_view words, int colour, int room) const {
    if (colour < 0)
        return;
    render::text_style style;
    style.fg = static_cast<render::color_index>(colour);
    if (room > 0 && width(words) > room)
        r.draw_text({}, font, style, x, y, cut_words(r, font, std::string(words), room));
    else
        r.draw_text({}, font, style, x, y, words);
}

void page_pen::centre(int x, int w, int y, std::string_view words, int colour) const {
    const auto cut = cut_words(r, font, std::string(words), w);
    text(x + (w - width(cut)) / 2, y, cut, colour);
}

void page_pen::arrow(int x, int y, int size, bool rightward, int colour) const {
    if (colour < 0)
        return;
    for (int i = 0; i < size; ++i) {
        const int half = rightward ? size - 1 - i : i;
        r.fill_rect({}, {static_cast<render::color_index>(colour), render::color_op::replace},
                    {x + i, y - half, 1, 2 * half + 1});
    }
}

void draw_page_frame(render::renderer& r, kept_pictures& kept, const render::rect& a,
                     const content::rgb& colour, int corner) {
    const auto* picture = art::builtin_picture("marks/frame");
    if (!picture || a.w < 2 * corner || a.h < 2 * corner)
        return;
    const int third = picture->width / 3, far = picture->width - third;
    const int from[3] = {0, third, far}, size[3] = {third, far - third, third};
    const int xs[4] = {0, corner, a.w - corner, a.w}, ys[4] = {0, corner, a.h - corner, a.h};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) {
            if (i == 1 && j == 1)
                continue;
            picture_look look;
            look.how = picture_look::fit::stretch;
            look.tint = colour;
            look.part = render::rect{from[i], from[j], size[i], size[j]};
            kept.draw(r, *picture, {a.x + xs[i], a.y + ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j]},
                      look);
        }
}

void draw_title_marks(render::renderer& r, kept_pictures& kept, int middle, int y, int wide,
                      int high, int room, const content::rgb& colour) {
    const auto* picture = art::builtin_picture("marks/divider");
    if (!picture)
        return;
    const int length = high * 7, gap = high / 2;
    if (wide / 2 + gap + length > room / 2)
        return;
    picture_look look;
    look.tint = colour;
    kept.draw(r, *picture, {middle - wide / 2 - gap - length, y, length, high}, look);
    look.mirrored = true;
    kept.draw(r, *picture, {middle + wide / 2 + gap, y, length, high}, look);
}

ui::control_theme install_page_palette(render::renderer& r, const ui::page_scheme& scheme) {
    constexpr int own_first = 181, scheme_first = 200;
    if (!r.draws_full_colour()) {
        std::vector<content::rgb> spread;
        for (int red = 0; red < 6; ++red)
            for (int green = 0; green < 6; ++green)
                for (int blue = 0; blue < 5; ++blue)
                    spread.push_back({static_cast<std::uint8_t>(red * 51),
                                      static_cast<std::uint8_t>(green * 51),
                                      static_cast<std::uint8_t>(blue * 255 / 4)});
        r.set_palette(1, spread);
    }
    std::vector<content::rgb> own;
    for (const auto& [name, colour] : scheme.own)
        if (colour && own.size() < static_cast<std::size_t>(scheme_first - own_first))
            own.push_back(*colour);
    if (!own.empty())
        r.set_palette(own_first, own);
    const auto* colours = scheme.colours ? &*scheme.colours : ui::colours_of_scheme(scheme.name);
    std::vector<content::rgb> named;
    if (colours)
        for (const auto& part : ui::scheme_colour_names)
            named.push_back((*colours).*part.colour);
    else
        named.assign(std::size(ui::scheme_colour_names), content::rgb{});
    r.set_palette(scheme_first, named);
    r.set_palette(ui::first_default_entry, ui::default_scheme_colours());
    ui::install_ui_palette(r);
    auto theme = ui::theme_in(scheme, r.palette());
    const auto at = theme.find("background");
    const auto ground = r.palette().colors[static_cast<std::size_t>(
        std::clamp(at == theme.end() ? 0 : at->second, 0, 255))];
    const content::rgb wood[] = {mixed(ground, {120, 74, 34}, 22)};
    r.set_palette(table_ground_entry, wood);
    return theme;
}

} // namespace starspeed::games::screens
