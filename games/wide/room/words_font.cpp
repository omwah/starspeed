#include "games/wide/room/words_font.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace starspeed::games::room {

namespace {

/// `font` with each of its pixels a block of `n` each way.
content::font blocks(const content::font& font, int n) {
    if (n <= 1)
        return font;
    content::font out = font;
    out.fine = nullptr;
    out.height *= n, out.descender *= n, out.spacing *= n, out.fixed_width *= n;
    int widest = font.row_bytes * 8;
    if (font.soft())
        widest = std::min(widest, font.coverage_stride);
    out.row_bytes = (widest * n + 7) / 8;
    if (font.soft())
        out.coverage_stride = font.coverage_stride * n;
    // (A letter's advance is kept in a byte: a letter that wide is of a font no page could show.)
    for (auto& w : out.widths)
        w = static_cast<std::uint8_t>(std::min(255, w * n));
    const auto rows = [](std::size_t bytes, int stride) {
        return stride > 0 ? static_cast<int>(bytes) / stride : 0;
    };
    for (auto& glyph : out.glyphs) {
        const auto was = std::move(glyph);
        const int high = rows(was.size(), font.row_bytes);
        glyph.assign(static_cast<std::size_t>(high * n * out.row_bytes), 0);
        for (int y = 0; y < high * n; ++y)
            for (int x = 0; x < widest * n; ++x) {
                const auto from = was[static_cast<std::size_t>(y / n * font.row_bytes + x / n / 8)];
                if (from & (0x80 >> (x / n % 8)))
                    glyph[static_cast<std::size_t>(y * out.row_bytes + x / 8)] |=
                        static_cast<std::uint8_t>(0x80 >> (x % 8));
            }
    }
    for (auto& glyph : out.coverage) {
        const auto was = std::move(glyph);
        const int high = rows(was.size(), font.coverage_stride);
        glyph.assign(static_cast<std::size_t>(high * n * out.coverage_stride), 0);
        for (int y = 0; y < high * n; ++y)
            for (int x = 0; x < out.coverage_stride; ++x)
                glyph[static_cast<std::size_t>(y * out.coverage_stride + x)] =
                    was[static_cast<std::size_t>(y / n * font.coverage_stride + x / n)];
    }
    return out;
}

} // namespace

words_scale words_scale_for(const screens::default_page_frame& frame, const content::font& body,
                            const core::layout_space& space) {
    // (A game that is not drawn in true colour draws its rooms, like its pages, a pixel to a unit
    // in its fonts as they are cut.)
    if (!frame.square)
        return {};
    const auto page = screens::default_metrics_for(frame, body).space;
    if (page.width < 1 || page.height < 1 || space.width < 1 || space.height < 1)
        return {};
    // (Each space is shown as large as goes into the frame, stretched where it does not divide it:
    // a unit of it is the smaller of the frame over it across and down. To the nearest quarter,
    // which keeps the blocks of a font's pixels small.)
    const auto shown = [&](const core::layout_space& of) {
        return std::min(static_cast<double>(frame.width) / of.width,
                        static_cast<double>(frame.height) / of.height);
    };
    const int quarters = static_cast<int>(std::lround(4 * shown(page) / shown(space)));
    if (quarters <= 4)
        return {};
    const int common = std::gcd(quarters, 4);
    return {quarters / common, 4 / common};
}

content::font enlarged(const content::font& font, const words_scale& scale) {
    if (scale.times <= scale.over || scale.over < 1)
        return font;
    // (A pixel of the font is times / (over * detail) of a unit.)
    const int detail = std::max(1, font.detail);
    if (font.fine && font.fine->detail * scale.over % scale.times == 0) {
        content::font out = *font.fine;
        out.detail = font.fine->detail * scale.over / scale.times;
        return out;
    }
    const int common = std::gcd(scale.times, scale.over * detail);
    // (A letter's advance is kept in a byte: letters too wide for it are drawn a whole number of
    // times as large, which takes smaller blocks.)
    int widest = font.fixed_width;
    for (const auto w : font.widths)
        widest = std::max<int>(widest, w);
    if (scale.over > 1 && widest * (scale.times / common) > 255)
        return enlarged(font, {(scale.times + scale.over / 2) / scale.over, 1});
    content::font out = blocks(font, scale.times / common);
    out.fine = nullptr;
    out.detail = scale.over * detail / common;
    return out;
}

} // namespace starspeed::games::room
