#include "games/common/screens/star_map_dots.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace starspeed::games::screens::star_map {

namespace {

constexpr int dot_side = 96, most_side = 192;

struct shade {
    double r = 0, g = 0, b = 0, cover = 0; ///< each 0 to 1
};

/// A picture of `width` by `height` whose places, each -1 to 1 from the middle, have what `at`
/// says, looked up in 16 places of each pixel.
template <typename Function> content::image drawn(int width, int height, const Function& at) {
    constexpr int looks = 4;
    content::image out;
    out.width = width, out.height = height, out.format = content::pixel_format::rgba8;
    out.pixels.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            shade sum;
            for (int j = 0; j < looks; ++j)
                for (int i = 0; i < looks; ++i) {
                    const shade one = at((x + (i + .5) / looks) * 2 / width - 1,
                                         (y + (j + .5) / looks) * 2 / height - 1);
                    sum.r += one.r * one.cover, sum.g += one.g * one.cover;
                    sum.b += one.b * one.cover, sum.cover += one.cover;
                }
            const auto byte = [](double part) {
                return static_cast<std::uint8_t>(std::lround(std::clamp(part, 0.0, 1.0) * 255));
            };
            const double by = sum.cover > 0 ? 1 / sum.cover : 0;
            for (const double part :
                 {sum.r * by, sum.g * by, sum.b * by, sum.cover / (looks * looks)})
                out.pixels.push_back(byte(part));
        }
    return out;
}

shade of(const content::rgb& c, double cover = 1) {
    return {c.r / 255.0, c.g / 255.0, c.b / 255.0, cover};
}

/// A ball lit from above on the left, as a small sun: its colour deepens towards the far edge and
/// is nearly white where the light falls.
shade ball_at(const content::rgb& colour, double x, double y) {
    const double off = x * x + y * y;
    if (off > 1)
        return {};
    const double z = std::sqrt(1 - off);
    const double lit = std::max(0.0, x * -.42 + y * -.5 + z * .757);
    const double deep = .34 + .76 * lit, shine = .6 * std::pow(lit, 14);
    auto made = of(colour);
    for (double* part : {&made.r, &made.g, &made.b})
        *part = std::min(1.0, *part * deep) * (1 - shine) + shine;
    return made;
}

} // namespace

content::rgb colour_picked_for(std::string_view key) {
    static constexpr std::array<content::rgb, 10> list{{{255, 206, 120},
                                                        {150, 196, 255},
                                                        {255, 150, 96},
                                                        {170, 226, 160},
                                                        {226, 170, 240},
                                                        {240, 236, 214},
                                                        {120, 220, 214},
                                                        {244, 128, 128},
                                                        {200, 210, 110},
                                                        {176, 170, 244}}};
    std::uint32_t sum = 2166136261u; // (FNV-1a)
    for (const char c : key)
        sum = (sum ^ static_cast<std::uint8_t>(c)) * 16777619u;
    return list[(sum ^ (sum >> 16)) % list.size()];
}

std::map<std::string, int, std::less<>> sun_colours_of(const supply::cockpit_content& cockpit) {
    std::map<std::string, int, std::less<>> out;
    for (const auto& [name, place] : cockpit.scenery.models.places)
        if (place.sun_radar_colour >= 0)
            out[name] = place.sun_radar_colour;
    for (const auto& [name, place] : cockpit.scenery.sky.places)
        if (place.has_sun && place.sun.radar_colour >= 0)
            out[name] = place.sun.radar_colour;
    return out;
}

automatic_colour automatic_colour_of(std::string_view key, std::size_t holder, bool holder_first,
                                     const std::map<std::string, int, std::less<>>& suns,
                                     const std::vector<std::uint8_t>& holders,
                                     const content::palette& colours) {
    using source = automatic_colour::source;
    std::optional<automatic_colour> of_sun, of_holder;
    if (const auto entry = suns.find(key); entry != suns.end())
        of_sun = {colours.colors[static_cast<std::size_t>(entry->second & 0xFF)], source::sun};
    if (holder != 0) {
        const int entry = holder < holders.size() ? holders[holder] : 0;
        of_holder = {entry != 0 ? colours.colors[static_cast<std::size_t>(entry)]
                                : colour_picked_for("species " + std::to_string(holder)),
                     source::holder};
    }
    const auto& first = holder_first ? of_holder : of_sun;
    const auto& second = holder_first ? of_sun : of_holder;
    return first ? *first : second ? *second : automatic_colour{colour_picked_for(key)};
}

content::rgb dimmed(const content::rgb& colour) {
    const double grey = .3 * colour.r + .59 * colour.g + .11 * colour.b;
    const auto part = [&](std::uint8_t c) {
        return static_cast<std::uint8_t>(std::lround((.4 * c + .6 * grey) * .38));
    };
    return {part(colour.r), part(colour.g), part(colour.b)};
}

content::image dimmed(content::image picture) {
    if (picture.format == content::pixel_format::rgba8)
        for (std::size_t i = 0; i + 3 < picture.pixels.size(); i += 4) {
            const auto c = dimmed(
                content::rgb{picture.pixels[i], picture.pixels[i + 1], picture.pixels[i + 2]});
            picture.pixels[i] = c.r, picture.pixels[i + 1] = c.g, picture.pixels[i + 2] = c.b;
        }
    return picture;
}

content::image dot_picture(supply::star_map_look::shape form, const content::rgb& colour) {
    using shape = supply::star_map_look::shape;
    return drawn(dot_side, dot_side, [&](double x, double y) -> shade {
        const double off = std::hypot(x, y);
        switch (form) {
        case shape::ball:
            return ball_at(colour, x, y);
        case shape::ring:
            return of(colour, off <= 1 && off >= .66 ? 1 : 0);
        case shape::square:
            return of(colour, std::max(std::abs(x), std::abs(y)) <= .86 ? 1 : 0);
        case shape::star:
            return of(colour, std::sqrt(std::abs(x)) + std::sqrt(std::abs(y)) <= 1 || off < .3);
        case shape::dot:
        case shape::picture:
            break;
        }
        return of(colour, off <= 1 ? 1 : 0);
    });
}

content::image framed_picture(const content::image& picture, const content::palette& colours,
                              bool round, const std::optional<content::rgb>& edge) {
    if (!picture.valid() || picture.width <= 0 || picture.height <= 0)
        return {};
    const bool rgba = picture.format == content::pixel_format::rgba8;
    const auto& pal = picture.pal ? *picture.pal : colours;
    const auto texel = [&](int x, int y) -> shade {
        const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
                       static_cast<std::size_t>(x);
        if (!rgba)
            return of(pal.colors[picture.pixels[i]], picture.pixels[i] != 0 ? 1 : 0);
        const auto* c = &picture.pixels[i * 4];
        return of({c[0], c[1], c[2]}, c[3] / 255.0);
    };
    // The part of the picture shown (a circle takes the square about its middle), made smaller
    // where it is larger than need be: each pixel then has the mean of those it stands for.
    const int across = round ? std::min(picture.width, picture.height) : picture.width,
              down = round ? across : picture.height;
    const int x0 = (picture.width - across) / 2, y0 = (picture.height - down) / 2;
    const int by = std::max(1, (std::max(across, down) + most_side - 1) / most_side);
    const int w = std::max(1, across / by), h = std::max(1, down / by);
    std::vector<shade> small;
    small.reserve(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            shade sum;
            int count = 0;
            for (int j = y * by; j < std::min((y + 1) * by, down); ++j)
                for (int i = x * by; i < std::min((x + 1) * by, across); ++i, ++count) {
                    const auto one = texel(x0 + i, y0 + j);
                    sum.r += one.r * one.cover, sum.g += one.g * one.cover;
                    sum.b += one.b * one.cover, sum.cover += one.cover;
                }
            if (sum.cover > 0)
                sum.r /= sum.cover, sum.g /= sum.cover, sum.b /= sum.cover;
            sum.cover /= std::max(1, count);
            small.push_back(sum);
        }
    // (A small picture is made larger here, so that its circle and its edge are smooth.)
    const int up = std::max(1, dot_side / std::max(w, h));
    const double ratio = static_cast<double>(w) / h;
    constexpr double edge_wide = .13;
    return drawn(w * up, h * up, [&](double x, double y) -> shade {
        const double off = std::hypot(x, y);
        if (round && off > 1)
            return {};
        const double in_x = (1 - std::abs(x)) * std::max(1.0, ratio),
                     in_y = (1 - std::abs(y)) * std::max(1.0, 1 / ratio);
        if (edge && (round ? 1 - off : std::min(in_x, in_y)) < edge_wide)
            return of(*edge);
        const int px = std::clamp(static_cast<int>((x + 1) / 2 * w), 0, w - 1),
                  py = std::clamp(static_cast<int>((y + 1) / 2 * h), 0, h - 1);
        return small[static_cast<std::size_t>(py) * static_cast<std::size_t>(w) +
                     static_cast<std::size_t>(px)];
    });
}

const std::shared_ptr<const content::image>& dot_store::dot::dim() {
    if (!dim_)
        dim_ = std::make_shared<const content::image>(dimmed(*shown_));
    return dim_;
}

std::shared_ptr<dot_store::dot> dot_store::of(const recipe& wanted, const content::palette& colours,
                                              const picture_source& picture_of) {
    if (colours_.colors != colours.colors)
        made_.clear(), colours_ = colours;
    if (const auto known = std::ranges::find(made_, wanted, &decltype(made_)::value_type::first);
        known != made_.end())
        return known->second;
    content::image shown;
    if (wanted.form != supply::star_map_look::shape::picture)
        shown = dot_picture(wanted.form, wanted.colour);
    else if (const auto picture = picture_of ? picture_of(wanted.picture) : nullptr)
        shown = framed_picture(*picture, colours, wanted.round, wanted.edge);
    auto dot = shown.pixels.empty() ? nullptr : std::make_shared<dot_store::dot>(std::move(shown));
    made_.emplace_back(wanted, dot);
    return dot;
}

} // namespace starspeed::games::screens::star_map
