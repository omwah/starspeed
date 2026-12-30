#include "games/common/campaign/ending_canvas.h"

#include <algorithm>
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

} // namespace

void ending_canvas::begin(const core::layout_space& space, const colours& of, bool in_entries,
                          const std::bitset<256>& moving) {
    // (What was found nearest holds as long as the entries looked through keep their colours.)
    bool same = moving == moving_;
    for (std::size_t i = 0; same && i < of.size(); ++i)
        same = moving.test(i) || of[i] == colours_[i];
    if (!same || nearest_.size() > 1u << 17)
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
    for (std::size_t i = 0; i < units; ++i)
        std::ranges::copy(ground, &picture_.pixels[i * 4]);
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
    for (int row = top; row < bottom; ++row)
        for (int col = left; col < right; ++col) {
            const auto from =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(picture.width) +
                static_cast<std::size_t>(col);
            if (!full) {
                if (const auto entry = picture.pixels[from]; entry != 0)
                    dot(x + col, y + row, entry);
                continue;
            }
            const auto* const c = &picture.pixels[from * 4];
            const int alpha = c[3] * strength / 255;
            if (alpha <= 0)
                continue;
            const auto at =
                static_cast<std::size_t>(y + row) * static_cast<std::size_t>(picture_.width) +
                static_cast<std::size_t>(x + col);
            if (in_entries) {
                auto& entry = picture_.pixels[at];
                entry = nearest(mixed(colours_[entry], c, alpha));
                continue;
            }
            auto* const to = &picture_.pixels[at * 4];
            const auto made = mixed({to[0], to[1], to[2]}, c, alpha);
            to[0] = made.r, to[1] = made.g, to[2] = made.b;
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
    const auto [known, fresh] =
        nearest_.try_emplace(static_cast<std::uint32_t>(wanted.r << 16 | wanted.g << 8 | wanted.b));
    if (!fresh)
        return known->second;
    // (Entry 0 is looked at too: the ground is of it, so where it is clear its colour is seen.)
    int least = std::numeric_limits<int>::max();
    for (std::size_t i = 0; i < colours_.size(); ++i) {
        if (moving_.test(i))
            continue;
        const int r = colours_[i].r - wanted.r, g = colours_[i].g - wanted.g,
                  b = colours_[i].b - wanted.b;
        if (const int off = r * r + g * g + b * b; off < least)
            least = off, known->second = static_cast<std::uint8_t>(i);
    }
    return known->second;
}

} // namespace starspeed::games::common
