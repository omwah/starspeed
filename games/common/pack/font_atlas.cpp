#include "games/common/pack/font_atlas.h"

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::games::pack {

namespace {

using nlohmann::json;

core::error bad(const std::string& why) {
    return core::error{core::errc::invalid, "font: " + why};
}

} // namespace

core::result<content::font> read_font_atlas(const content::image& atlas,
                                            std::string_view measures) {
    const auto parsed = json::parse(measures.begin(), measures.end(), nullptr, false);
    if (!parsed.is_object())
        return std::unexpected(bad("the measures are not a JSON object"));
    static const char* const known[] = {"first_char", "glyphs",    "cell_width", "cell_height",
                                        "height",     "descender", "spacing",    "fixed_width",
                                        "widths",     "atlas",     "detail",     "soft",
                                        "fine_of"};
    for (const auto& [key, value] : parsed.items()) {
        bool found = false;
        for (const char* name : known)
            found = found || key == name;
        if (!found)
            return std::unexpected(bad("there is nothing called '" + key + "'"));
    }
    const auto number = [&](const char* key, int low, int high, bool needed,
                            int otherwise) -> core::result<int> {
        const auto it = parsed.find(key);
        if (it == parsed.end()) {
            if (needed)
                return std::unexpected(bad(std::string("'") + key + "' is needed"));
            return otherwise;
        }
        if (!it->is_number_integer() || it->get<long long>() < low || it->get<long long>() > high)
            return std::unexpected(bad(std::string("'") + key + "' must be a whole number from " +
                                       std::to_string(low) + " to " + std::to_string(high)));
        return it->get<int>();
    };
    content::font font;
    const auto first = number("first_char", 0, 0xFFFF, true, 0);
    const auto glyphs = number("glyphs", 1, 4096, true, 0);
    const auto cell_w = number("cell_width", 1, 128, true, 0);
    const auto cell_h = number("cell_height", 1, 128, true, 0);
    const auto height = number("height", 1, 128, true, 0);
    const auto descender = number("descender", 0, 128, false, 0);
    const auto spacing = number("spacing", 0, 128, false, 0);
    const auto fixed = number("fixed_width", 0, 128, false, 0);
    const auto detail = number("detail", 1, 16, false, 1);
    const auto soft = number("soft", 0, 1, false, 0);
    for (const auto* r :
         {&first, &glyphs, &cell_w, &cell_h, &height, &descender, &spacing, &fixed, &detail, &soft})
        if (!*r)
            return std::unexpected(r->error());
    if (*height + *descender > *cell_h)
        return std::unexpected(
            bad("'height' and 'descender' together are more than 'cell_height'"));
    if (*fixed > *cell_w)
        return std::unexpected(bad("'fixed_width' is more than 'cell_width'"));
    if (!atlas.valid() || atlas.width < *cell_w || atlas.height < *cell_h)
        return std::unexpected(bad("the picture is smaller than a glyph"));
    const int columns = atlas.width / *cell_w;
    const int rows = atlas.height / *cell_h;
    if (columns * rows < *glyphs)
        return std::unexpected(bad("the picture has room for " + std::to_string(columns * rows) +
                                   " glyphs, not " + std::to_string(*glyphs)));
    font.first_char = *first;
    font.glyph_count = *glyphs;
    font.height = *height;
    font.descender = *descender;
    font.spacing = *spacing;
    font.fixed_width = *fixed;
    font.detail = *detail;
    font.row_bytes = (*cell_w + 7) / 8;
    if (!*fixed) {
        const auto it = parsed.find("widths");
        if (it == parsed.end() || !it->is_array() || static_cast<int>(it->size()) != *glyphs)
            return std::unexpected(
                bad("'widths' must give a width for each glyph when 'fixed_width' is 0"));
        for (const auto& w : *it) {
            if (!w.is_number_integer() || w.get<long long>() < 0 || w.get<long long>() > *cell_w)
                return std::unexpected(bad("a width is not a whole number up to 'cell_width'"));
            font.widths.push_back(static_cast<std::uint8_t>(w.get<int>()));
        }
    }
    // How much of a pixel is ink, 0 to full_coverage: a soft font's shade (a palette or grey
    // picture's value, a colour one's alpha), else all or nothing.
    const auto shade = [&](int x, int y) -> int {
        const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(atlas.width) +
                               static_cast<std::size_t>(x);
        const bool colour = atlas.format == content::pixel_format::rgba8;
        const int v = colour ? atlas.pixels[at * 4 + 3] : atlas.pixels[at];
        if (!*soft)
            return v != 0 ? content::font::full_coverage : 0;
        return colour ? (v * content::font::full_coverage + 127) / 255 : v;
    };
    const int shown = *height + *descender;
    if (*soft) {
        font.coverage_stride = *cell_w;
        for (int g = 0; g < *glyphs; ++g)
            for (int y = 0; y < shown; ++y)
                for (int x = 0; x < *cell_w; ++x)
                    if (shade((g % columns) * *cell_w + x, (g / columns) * *cell_h + y) >
                        content::font::full_coverage)
                        return std::unexpected(bad("a soft font's pixels are 0 to " +
                                                   std::to_string(content::font::full_coverage)));
    }
    for (int g = 0; g < *glyphs; ++g) {
        const int x0 = (g % columns) * *cell_w, y0 = (g / columns) * *cell_h;
        std::vector<std::uint8_t> bits(static_cast<std::size_t>(shown * font.row_bytes), 0);
        std::vector<std::uint8_t> shades;
        for (int y = 0; y < shown; ++y)
            for (int x = 0; x < *cell_w; ++x) {
                const int s = shade(x0 + x, y0 + y);
                if (*soft)
                    shades.push_back(static_cast<std::uint8_t>(s));
                if (*soft ? s * 2 >= content::font::full_coverage : s != 0)
                    bits[static_cast<std::size_t>(y * font.row_bytes + x / 8)] |=
                        static_cast<std::uint8_t>(0x80 >> (x % 8));
            }
        font.glyphs.push_back(std::move(bits));
        if (*soft)
            font.coverage.push_back(std::move(shades));
    }
    return font;
}

} // namespace starspeed::games::pack
