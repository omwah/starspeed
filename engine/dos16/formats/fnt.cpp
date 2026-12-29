#include "dos16/formats/fnt.h"

#include "core/words.h"

namespace starspeed::formats {

using core::byte_reader;
using core::errc;
using core::fail;

core::result<std::vector<content::font>> parse_fnt(core::byte_view file) {
    byte_reader dir(file);
    const std::size_t count = dir.u16();
    std::vector<std::size_t> offsets;
    for (std::size_t i = 0; i < count; ++i)
        offsets.push_back(dir.u16());
    if (!dir.ok())
        return fail(errc::bad_format, core::tr("fnt.fnt_directory_truncated"));

    std::vector<content::font> fonts;
    for (std::size_t f = 0; f < count; ++f) {
        if (offsets[f] < 8)
            return fail(errc::bad_format, core::tr("fnt.fnt_font_offset_inside_directory"));
        byte_reader h(file);
        h.seek(offsets[f] - 8);
        const int first = h.u8(), last = h.u8(), bytes_per_row = h.u8(), fixed = h.u8();
        const int height = h.u8(), spacing = h.u8(), descender = h.u8();
        h.u8();
        if (h.ok() && first == 0 && last == 0 && bytes_per_row == 0) {
            // An empty slot: the game fills these at run time with fonts loaded from other files.
            fonts.emplace_back();
            continue;
        }
        if (!h.ok() || last < first || bytes_per_row < 1) {
            return fail(errc::bad_format, core::tr("fnt.fnt_bad_font_header"));
        }
        content::font font;
        font.first_char = first;
        font.glyph_count = last - first + 1;
        font.height = height;
        font.descender = descender;
        font.spacing = spacing;
        font.fixed_width = fixed;
        font.row_bytes = bytes_per_row;

        const std::size_t span = static_cast<std::size_t>(font.glyph_count);
        if (fixed == 0) {
            const std::size_t table = offsets[f] - 8;
            if (table < span)
                return fail(errc::bad_format, core::tr("fnt.fnt_width_table_outside_file"));
            byte_reader w(file);
            w.seek(table - span);
            const auto widths = w.bytes(span);
            if (!w.ok())
                return fail(errc::bad_format, core::tr("fnt.fnt_width_table_truncated"));
            font.widths.assign(widths.begin(), widths.end());
        }

        const std::size_t rows = static_cast<std::size_t>(font.rows());
        byte_reader g(file);
        g.seek(offsets[f]);
        const auto data = g.bytes(rows * span * static_cast<std::size_t>(bytes_per_row));
        if (!g.ok())
            return fail(errc::bad_format, core::tr("fnt.fnt_glyph_data_truncated"));
        font.glyphs.assign(span, std::vector<std::uint8_t>(rows * bytes_per_row));
        for (std::size_t row = 0; row < rows; ++row) {
            for (std::size_t c = 0; c < span; ++c) {
                for (int b = 0; b < bytes_per_row; ++b) {
                    font.glyphs[c][row * bytes_per_row + b] =
                        data[(row * span + c) * bytes_per_row + b];
                }
            }
        }
        fonts.push_back(std::move(font));
    }
    return fonts;
}

} // namespace starspeed::formats
