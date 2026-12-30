#include "games/common/screens/sprite_colour.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace starspeed::games::screens {

namespace {

using colour = std::array<float, 3>;

colour of(const content::rgb& c) {
    return {static_cast<float>(c.r), static_cast<float>(c.g), static_cast<float>(c.b)};
}

colour between(const colour& a, const colour& b, float t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

float apart(const colour& a, const colour& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z;
}

/// A cloth that is dyed: its own colours, from its darkest, and those they become.
struct cloth {
    int first = 0;
    std::vector<colour> from, to;
};

/// The cloths of `dye` whose colours change, by entry (none: the entry keeps its colour).
struct cloths {
    std::vector<cloth> all;
    std::array<int, 256> by_entry{};
};

cloths cloths_of(const sprite_dye& dye, const content::palette& colours) {
    cloths out;
    out.by_entry.fill(-1);
    const auto add = [&](int first, int count) {
        first = std::max(first, 1), count = std::min(count, 256 - first);
        const auto entry = [&](int i) { return static_cast<std::size_t>(first + i); };
        bool changes = false;
        for (int i = 0; i < count; ++i)
            changes = changes || dye.table[entry(i)] != entry(i);
        if (!changes)
            return;
        cloth made;
        made.first = first;
        std::vector<colour> to;
        for (int i = 0; i < count; ++i) {
            made.from.push_back(of(colours.colors[entry(i)]));
            to.push_back(of(colours.colors[dye.table[entry(i)]]));
            out.by_entry[entry(i)] = static_cast<int>(out.all.size());
        }
        // (Each step with half of those beside it: two ramps taken by turns come out as their
        // mixture, and a ramp of its own is all but itself.)
        for (int i = 0; i < count; ++i) {
            const auto& before =
                to[static_cast<std::size_t>(i > 0 ? i - 1 : std::min(1, count - 1))];
            const auto& after =
                to[static_cast<std::size_t>(i + 1 < count ? i + 1 : std::max(0, count - 2))];
            made.to.push_back(
                between(to[static_cast<std::size_t>(i)], between(before, after, 0.5f), 0.5f));
        }
        out.all.push_back(std::move(made));
    };
    for (const auto& [first, count] : dye.runs)
        add(first, count);
    // (An entry changed outside every run is a cloth of its one colour.)
    for (int e = 1; e < 256; ++e)
        if (out.by_entry[static_cast<std::size_t>(e)] < 0)
            add(e, 1);
    return out;
}

/// `own` of the cloth, near one of its steps from `low` to `high`, in the colours it becomes.
colour dyed_in(const cloth& c, int low, int high, const colour& own) {
    const int last = static_cast<int>(c.from.size()) - 1;
    float best = -1;
    colour from = c.from[static_cast<std::size_t>(high)], to = c.to[static_cast<std::size_t>(high)];
    for (int k = std::max(0, low - 1); k <= high && k < last; ++k) {
        const auto& a = c.from[static_cast<std::size_t>(k)];
        const auto& b = c.from[static_cast<std::size_t>(k) + 1];
        const float length = apart(a, b);
        float along = 0;
        for (std::size_t i = 0; i < 3; ++i)
            along += (own[i] - a[i]) * (b[i] - a[i]);
        const float t = length > 0 ? std::clamp(along / length, 0.0f, 1.0f) : 0.0f;
        const auto on = between(a, b, t);
        const float off = apart(own, on);
        if (best < 0 || off < best) {
            best = off, from = on;
            to = between(c.to[static_cast<std::size_t>(k)], c.to[static_cast<std::size_t>(k) + 1],
                         t);
        }
    }
    return {to[0] + own[0] - from[0], to[1] + own[1] - from[1], to[2] + own[2] - from[2]};
}

void put(std::uint8_t* p, const colour& made) {
    for (std::size_t k = 0; k < 3; ++k)
        p[k] = static_cast<std::uint8_t>(std::clamp(made[k], 0.0f, 255.0f) + 0.5f);
}

/// Dyes `out` by a mask in plain colours.
void dye_cloths(content::image& out, const content::image& mask,
                const std::vector<dyed_cloth>& given, const content::palette& colours) {
    std::vector<cloth> all;
    for (const auto& one : given) {
        cloth made;
        // (One that keeps its colours has none to become.)
        if (one.from.size() == one.to.size() && one.from != one.to)
            for (std::size_t i = 0; i < one.from.size(); ++i)
                made.from.push_back(of(one.from[i])), made.to.push_back(of(one.to[i]));
        all.push_back(std::move(made));
    }
    for (std::size_t i = 0; i * 4 < out.pixels.size(); ++i) {
        auto* const p = &out.pixels[i * 4];
        const int which = p[3] == 0 ? -1 : cloth_at(mask, i, given, colours);
        if (which < 0)
            continue;
        const auto& c = all[static_cast<std::size_t>(which)];
        if (!c.from.empty())
            put(p, dyed_in(c, 0, static_cast<int>(c.from.size()) - 1, of({p[0], p[1], p[2]})));
    }
}

/// Of each pixel drawn along one way, the picture's pixels it covers and how much of it each is, in
/// parts of 4096 (what lies past the picture's ends is clear, so the parts may come to less).
struct axis {
    static constexpr int whole = 4096;
    struct share {
        int from = 0;
        std::vector<int> parts;
    };
    int first = 0;
    std::vector<share> shares;
};

long long floor_of(long long a, long long b) {
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

/// `length` pixels from `start`, `num` drawn for every `den`; from one whole unit of `per_unit`
/// pixels to another.
axis axis_of(int start, int length, int num, int den, int per_unit) {
    // (In units of 1/num of a pixel of the picture a drawn pixel is `den` long, and one of the
    // picture's `num`.)
    const long long low = static_cast<long long>(start) * num,
                    high = static_cast<long long>(start + length) * num;
    axis out;
    const long long unit = static_cast<long long>(den) * per_unit;
    out.first = static_cast<int>(floor_of(low, unit)) * per_unit;
    const int past = static_cast<int>(-floor_of(-high, unit)) * per_unit;
    for (int d = out.first; d < past; ++d) {
        const long long a = std::max(low, static_cast<long long>(d) * den),
                        b = std::min(high, static_cast<long long>(d + 1) * den);
        axis::share s;
        if (a >= b) { // (over, to fill the unit)
            out.shares.push_back(std::move(s));
            continue;
        }
        s.from = static_cast<int>(floor_of(a, num)) - start;
        for (long long at = floor_of(a, num); at * num < b; ++at) {
            const long long covered = std::min(b, (at + 1) * num) - std::max(a, at * num);
            s.parts.push_back(static_cast<int>((covered * axis::whole + den / 2) / den));
        }
        out.shares.push_back(std::move(s));
    }
    return out;
}

} // namespace

sprite_dye sprite_dye::none() {
    sprite_dye out;
    for (std::size_t i = 0; i < out.table.size(); ++i)
        out.table[i] = static_cast<render::color_index>(i);
    return out;
}

const content::palette& mask_colours(const animation::sprite_sheet& sheet) {
    static const auto greys = [] {
        content::palette out;
        for (std::size_t i = 0; i < 256; ++i) {
            const auto grey = static_cast<std::uint8_t>(i);
            out.colors[i] = {grey, grey, grey};
        }
        return out;
    }();
    return sheet.palette ? *sheet.palette : greys;
}

int cloth_at(const content::image& mask, std::size_t i, const std::vector<dyed_cloth>& cloths,
             const content::palette& colours) {
    content::rgb here;
    if (mask.format == content::pixel_format::rgba8) {
        const auto* const p = &mask.pixels[i * 4];
        if (p[3] < 128)
            return -1;
        here = {p[0], p[1], p[2]};
    } else {
        // (The entry 0 is clear, whatever colour the palette has there.)
        if (mask.pixels[i] == 0)
            return -1;
        here = colours.colors[mask.pixels[i]];
    }
    int which = -1;
    float nearest = apart(of(here), {});
    for (std::size_t n = 0; n < cloths.size() && nearest > 0; ++n)
        if (const float off = apart(of(here), of(cloths[n].mask)); off < nearest)
            nearest = off, which = static_cast<int>(n);
    return which;
}

content::image dyed(const animation::sprite_frame& frame, const sprite_dye& dye,
                    const content::palette& colours) {
    content::image out = frame.picture;
    const auto& mask = frame.dye_mask;
    if (out.format != content::pixel_format::rgba8 || mask.width != out.width ||
        mask.height != out.height || !mask.valid() || !out.valid())
        return out;
    if (!dye.cloths.empty()) {
        dye_cloths(out, mask, dye.cloths, colours);
        return out;
    }
    if (mask.format != content::pixel_format::indexed8)
        return out; // (its colours are no entries)
    const auto changed = cloths_of(dye, colours);
    if (changed.all.empty())
        return out;
    for (std::size_t i = 0; i < mask.pixels.size(); ++i) {
        const int entry = mask.pixels[i];
        const int which = changed.by_entry[static_cast<std::size_t>(entry)];
        auto* const p = &out.pixels[i * 4];
        if (entry == 0 || which < 0 || p[3] == 0)
            continue;
        const auto& c = changed.all[static_cast<std::size_t>(which)];
        const int step = entry - c.first;
        put(p, dyed_in(c, step, step, of({p[0], p[1], p[2]})));
    }
    return out;
}

sized_picture resized(const content::image& picture, int left, int top, int num, int den,
                      bool flipped, int per_unit) {
    sized_picture out;
    out.picture.format = content::pixel_format::rgba8;
    if (picture.format != content::pixel_format::rgba8 || !picture.valid() || picture.width <= 0 ||
        picture.height <= 0 || num <= 0 || den <= 0 || per_unit <= 0)
        return out;
    const auto across = axis_of(left, picture.width, num * per_unit, den, per_unit);
    const auto down = axis_of(top, picture.height, num * per_unit, den, per_unit);
    out.x = across.first / per_unit, out.y = down.first / per_unit;
    out.picture.width = static_cast<int>(across.shares.size());
    out.picture.height = static_cast<int>(down.shares.size());
    const auto wide = across.shares.size();
    out.picture.pixels.assign(wide * down.shares.size() * 4, 0);
    // (Rows are drawn from the picture's rows, each brought to the width drawn once: colours are
    // mixed by how much of them covers, as a clear pixel has none.)
    std::vector<std::uint64_t> sum(wide * 4);
    std::vector<std::uint32_t> kept(wide * 4 * 2);
    std::array<int, 2> row_of{-1, -1};
    const auto row = [&](int y) -> const std::uint32_t* {
        for (std::size_t k = 0; k < 2; ++k)
            if (row_of[k] == y)
                return &kept[k * wide * 4];
        const auto slot = static_cast<std::size_t>(y & 1);
        row_of[slot] = y;
        auto* const to = &kept[slot * wide * 4];
        const auto* const from =
            &picture
                 .pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) * 4];
        for (std::size_t n = 0; n < wide; ++n) {
            const auto& s = across.shares[n];
            std::array<std::uint32_t, 4> total{};
            for (std::size_t j = 0; j < s.parts.size(); ++j) {
                int x = s.from + static_cast<int>(j);
                if (flipped)
                    x = picture.width - 1 - x;
                const auto* const p = &from[static_cast<std::size_t>(x) * 4];
                const std::uint32_t cover =
                    static_cast<std::uint32_t>(s.parts[j]) * p[3]; // (at most 4096 * 255)
                for (std::size_t c = 0; c < 3; ++c)
                    total[c] += cover * p[c] / 256;
                total[3] += cover;
            }
            std::copy(total.begin(), total.end(), to + n * 4);
        }
        return to;
    };
    for (std::size_t m = 0; m < down.shares.size(); ++m) {
        std::fill(sum.begin(), sum.end(), 0);
        const auto& s = down.shares[m];
        for (std::size_t j = 0; j < s.parts.size(); ++j) {
            const auto* const from = row(s.from + static_cast<int>(j));
            const auto part = static_cast<std::uint64_t>(s.parts[j]);
            for (std::size_t n = 0; n < sum.size(); ++n)
                sum[n] += part * from[n];
        }
        auto* const to = &out.picture.pixels[m * wide * 4];
        for (std::size_t n = 0; n < wide; ++n) {
            const std::uint64_t cover = sum[n * 4 + 3];
            if (cover == 0)
                continue;
            for (std::size_t c = 0; c < 3; ++c)
                to[n * 4 + c] = static_cast<std::uint8_t>(
                    std::min<std::uint64_t>(255, (sum[n * 4 + c] * 256 + cover / 2) / cover));
            constexpr std::uint64_t full = std::uint64_t{axis::whole} * axis::whole;
            to[n * 4 + 3] =
                static_cast<std::uint8_t>(std::min<std::uint64_t>(255, (cover + full / 2) / full));
        }
    }
    return out;
}

content::image lit(const content::image& picture, const sprite_light& light,
                   const content::palette& colours, const sprite_dye* dye) {
    content::image out;
    if (!picture.valid())
        return out;
    out.format = content::pixel_format::rgba8;
    out.width = picture.width, out.height = picture.height;
    const auto in_light = [&light](std::uint8_t* p) {
        // (How light it is, in 256ths, from a quarter: what is black is lifted a little.)
        const int bright = 64 + (p[0] * 77 + p[1] * 150 + p[2] * 29) * 3 / 1024;
        for (std::size_t c = 0; c < 3; ++c) {
            const int kept = p[c] * light.keep[c] / 256;
            p[c] = static_cast<std::uint8_t>(
                std::clamp(kept + (255 - kept) * light.lift[c] / 256 * bright / 256, 0, 255));
        }
    };
    if (picture.format == content::pixel_format::rgba8) {
        out.pixels = picture.pixels;
        for (std::size_t i = 0; i < out.pixels.size(); i += 4)
            if (out.pixels[i + 3] != 0)
                in_light(&out.pixels[i]);
        return out;
    }
    // (Of a palette picture, each entry once.)
    std::array<std::array<std::uint8_t, 4>, 256> entries{};
    for (std::size_t e = 1; e < 256; ++e) {
        const std::size_t shown = dye ? dye->table[e] : e;
        if (shown == 0)
            continue;
        const auto& c = colours.colors[shown];
        entries[e] = {c.r, c.g, c.b, 255};
        in_light(entries[e].data());
    }
    out.pixels.resize(picture.pixels.size() * 4);
    for (std::size_t i = 0; i < picture.pixels.size(); ++i)
        std::ranges::copy(entries[picture.pixels[i]], &out.pixels[i * 4]);
    return out;
}

void sprite_pictures::forget(const content::image* gone) {
    std::erase_if(sized_, [&](const sized_one& s) {
        if (s.of != gone)
            return false;
        forget(&s.made.picture);
        return true;
    });
    std::erase_if(lit_, [&](const lit_one& l) {
        if (l.of != gone)
            return false;
        std::erase_if(entries_, [&](const entries_one& e) { return e.of == &l.picture; });
        return true;
    });
    std::erase_if(entries_, [&](const entries_one& e) { return e.of == gone; });
}

const content::image& sprite_pictures::lit_of(const content::image& picture,
                                              const sprite_light& light,
                                              const content::palette& colours,
                                              const sprite_dye* dye) {
    const bool indexed = picture.format != content::pixel_format::rgba8;
    const auto found = std::ranges::find_if(lit_, [&](const lit_one& l) {
        return l.of == &picture && l.light == light &&
               (!indexed || (l.colours && l.colours->colors == colours.colors &&
                             l.dye.has_value() == (dye != nullptr) && (!dye || *l.dye == *dye)));
    });
    if (found != lit_.end()) {
        lit_.splice(lit_.begin(), lit_, found);
        return lit_.front().picture;
    }
    if (lit_.size() >= most_) {
        const auto* const gone = &lit_.back().picture;
        std::erase_if(entries_, [&](const entries_one& e) { return e.of == gone; });
        lit_.pop_back();
    }
    lit_.push_front({&picture, light, indexed ? std::optional(colours) : std::nullopt,
                     indexed && dye ? std::optional(*dye) : std::nullopt,
                     lit(picture, light, colours, dye)});
    return lit_.front().picture;
}

const content::image& sprite_pictures::dyed_of(const animation::sprite_frame& frame,
                                               const sprite_dye& dye,
                                               const content::palette& colours) {
    if (frame.dye_mask.pixels.empty())
        return frame.picture;
    const auto found = std::ranges::find_if(
        dyed_, [&](const dyed_one& d) { return d.of == &frame && d.dye == dye; });
    if (found != dyed_.end()) {
        dyed_.splice(dyed_.begin(), dyed_, found);
        return dyed_.front().picture;
    }
    if (dyed_.size() >= most_dyed) {
        forget(&dyed_.back().picture);
        dyed_.pop_back();
    }
    dyed_.push_front({&frame, dye, dyed(frame, dye, colours)});
    return dyed_.front().picture;
}

const sized_picture& sprite_pictures::sized_of(const content::image& picture, int left, int top,
                                               int num, int den, bool flipped, int per_unit) {
    const auto found = std::ranges::find_if(sized_, [&](const sized_one& s) {
        return s.of == &picture && s.left == left && s.top == top && s.num == num && s.den == den &&
               s.flipped == flipped && s.per_unit == per_unit;
    });
    if (found != sized_.end()) {
        sized_.splice(sized_.begin(), sized_, found);
        return sized_.front().made;
    }
    if (sized_.size() >= most_) {
        forget(&sized_.back().made.picture);
        sized_.pop_back();
    }
    sized_.push_front({&picture, left, top, num, den, per_unit, flipped,
                       resized(picture, left, top, num, den, flipped, per_unit)});
    return sized_.front().made;
}

content::image recoloured_part(const content::image& picture, const render::rect& area,
                               const content::rgb& from, const content::rgb& to) {
    // How far off `from`, over red, green and blue, a pixel is left as it is.
    constexpr float reach = 96;
    content::image out;
    out.width = picture.width, out.height = picture.height;
    out.format = content::pixel_format::rgba8;
    out.pixels.assign(
        static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4, 0);
    if (picture.format != content::pixel_format::rgba8 || !picture.valid())
        return out;
    const auto was = of(from), now = of(to);
    for (int y = std::max(0, area.y); y < std::min(out.height, area.y + area.h); ++y)
        for (int x = std::max(0, area.x); x < std::min(out.width, area.x + area.w); ++x) {
            const auto i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) +
                            static_cast<std::size_t>(x)) *
                           4;
            const auto* const p = &picture.pixels[i];
            const float off = std::sqrt(apart(of({p[0], p[1], p[2]}), was));
            if (p[3] == 0 || off >= reach)
                continue;
            const float near = 1 - off / reach;
            for (std::size_t c = 0; c < 3; ++c)
                out.pixels[i + c] = static_cast<std::uint8_t>(std::clamp(
                    std::lround(static_cast<float>(p[c]) + (now[c] - was[c]) * near), 0L, 255L));
            out.pixels[i + 3] = p[3];
        }
    return out;
}

const content::image& sprite_pictures::entries_of(const content::image& picture,
                                                  const content::palette& colours) {
    const auto found = std::ranges::find_if(entries_, [&](const entries_one& e) {
        return e.of == &picture && e.colours.colors == colours.colors;
    });
    if (found != entries_.end())
        return found->picture;
    if (entries_.size() >= most_)
        entries_.pop_back();
    entries_.push_front({&picture, colours, render::in_nearest_entries(picture, colours)});
    return entries_.front().picture;
}

} // namespace starspeed::games::screens
