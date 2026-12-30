#include "games/common/campaign/ending_canvas.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace starspeed::games::common {

namespace {

/// `over` laid on `under` by `alpha` of 255.
content::rgb mixed(const content::rgb& under, const std::uint8_t* over, int alpha) {
    const auto one = [&](int from, int to) {
        return static_cast<std::uint8_t>((from * (255 - alpha) + to * alpha + 127) / 255);
    };
    return {one(under.r, over[0]), one(under.g, over[1]), one(under.b, over[2])};
}

/// Lays `count` pixels in full colour on others that are wholly there.
void lay_row(std::uint8_t* to, const std::uint8_t* from, int count, int strength) {
    for (; count > 0; --count, to += 4, from += 4) {
        const int alpha = from[3] * strength / 255;
        if (alpha == 255) {
            std::memcpy(to, from, 4); // (its alpha is 255 too)
        } else if (alpha > 0) {
            const auto made = mixed({to[0], to[1], to[2]}, from, alpha);
            to[0] = made.r, to[1] = made.g, to[2] = made.b;
        }
    }
}

} // namespace

void ending_canvas::begin(const core::layout_space& space, const colours& of, bool in_entries,
                          const std::bitset<256>& moving) {
    // (What was found nearest holds as long as the entries looked through keep their colours.)
    bool same = moving == moving_;
    for (std::size_t i = 0; same && i < of.size(); ++i)
        same = moving.test(i) || of[i] == colours_[i];
    if (!same)
        nearest_.clear();
    colours_ = of;
    moving_ = moving;
    picture_.width = space.width, picture_.height = space.height;
    picture_.format = in_entries ? content::pixel_format::indexed8 : content::pixel_format::rgba8;
    const auto units =
        static_cast<std::size_t>(space.width) * static_cast<std::size_t>(space.height);
    if (in_entries) {
        picture_.pixels.assign(units, 0);
        return;
    }
    picture_.pixels.resize(units * 4);
    const std::array<std::uint8_t, 4> ground{of[0].r, of[0].g, of[0].b, 255};
    auto* to = picture_.pixels.data();
    for (std::size_t i = 0; i < units; ++i, to += 4)
        std::memcpy(to, ground.data(), 4);
}

void ending_canvas::dot(int x, int y, std::uint8_t entry) {
    if (x < 0 || y < 0 || x >= picture_.width || y >= picture_.height)
        return;
    const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(picture_.width) +
                    static_cast<std::size_t>(x);
    if (picture_.format == content::pixel_format::indexed8) {
        picture_.pixels[at] = entry;
        return;
    }
    const auto& c = colours_[entry];
    auto* const to = &picture_.pixels[at * 4];
    to[0] = c.r, to[1] = c.g, to[2] = c.b;
}

void ending_canvas::lay(int x, int y, const content::image& picture, int strength) {
    if (!picture.valid())
        return;
    const bool full = picture.format == content::pixel_format::rgba8;
    const bool in_entries = picture_.format == content::pixel_format::indexed8;
    const int left = std::max(0, -x), right = std::min(picture.width, picture_.width - x);
    const int top = std::max(0, -y), bottom = std::min(picture.height, picture_.height - y);
    if (left >= right || top >= bottom)
        return;
    const auto unit = [](int column, int row, int width) {
        return static_cast<std::size_t>(row) * static_cast<std::size_t>(width) +
               static_cast<std::size_t>(column);
    };
    if (full && !in_entries) {
        for (int row = top; row < bottom; ++row)
            lay_row(&picture_.pixels[unit(x + left, y + row, picture_.width) * 4],
                    &picture.pixels[unit(left, row, picture.width) * 4], right - left, strength);
        return;
    }
    for (int row = top; row < bottom; ++row)
        for (int col = left; col < right; ++col) {
            const auto from = unit(col, row, picture.width);
            if (!full) {
                if (const auto entry = picture.pixels[from]; entry != 0)
                    dot(x + col, y + row, entry);
                continue;
            }
            const auto* const c = &picture.pixels[from * 4];
            if (const int alpha = c[3] * strength / 255; alpha > 0) {
                auto& entry = picture_.pixels[unit(x + col, y + row, picture_.width)];
                entry = nearest(mixed(colours_[entry], c, alpha));
            }
        }
}

content::image ending_canvas::part(int x, int y, int width, int height, std::uint8_t alpha) const {
    content::image out;
    out.format = content::pixel_format::rgba8;
    out.width = width, out.height = height;
    out.pixels.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    for (int row = y; row < y + height; ++row) {
        const auto* const from =
            picture_.pixels.data() +
            (static_cast<std::size_t>(row) * static_cast<std::size_t>(picture_.width) +
             static_cast<std::size_t>(x)) *
                4;
        out.pixels.insert(out.pixels.end(), from, from + static_cast<std::ptrdiff_t>(width) * 4);
    }
    for (std::size_t i = 3; i < out.pixels.size(); i += 4)
        out.pixels[i] = alpha;
    return out;
}

std::uint8_t ending_canvas::nearest(const content::rgb& wanted) {
    // (One is kept for each colour of six bits a part, as the palette's own are, so that a large
    // picture that is laid again at every step looks each up once.)
    constexpr std::int16_t unknown = -1;
    if (nearest_.empty())
        nearest_.assign(std::size_t{1} << 18, unknown);
    const int red = wanted.r >> 2, green = wanted.g >> 2, blue = wanted.b >> 2;
    auto& known = nearest_[static_cast<std::size_t>(red << 12 | green << 6 | blue)];
    if (known != unknown)
        return static_cast<std::uint8_t>(known);
    const auto near = content::palette::from_vga6(static_cast<std::uint8_t>(red),
                                                  static_cast<std::uint8_t>(green),
                                                  static_cast<std::uint8_t>(blue));
    known = 0;
    // (Entry 0 is looked at too: the ground is of it, so where it is clear its colour is seen.)
    int least = std::numeric_limits<int>::max();
    for (std::size_t i = 0; i < colours_.size(); ++i) {
        if (moving_.test(i))
            continue;
        const int r = colours_[i].r - near.r, g = colours_[i].g - near.g,
                  b = colours_[i].b - near.b;
        if (const int off = r * r + g * g + b * b; off < least)
            least = off, known = static_cast<std::int16_t>(i);
    }
    return static_cast<std::uint8_t>(known);
}

} // namespace starspeed::games::common
