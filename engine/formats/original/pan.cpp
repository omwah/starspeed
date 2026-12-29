#include "formats/original/pan.h"

#include "core/words.h"

#include <algorithm>

namespace starspeed::formats {

using core::byte_reader;
using core::byte_view;
using core::errc;
using core::fail;

namespace {

/// Reads tagged blocks until `stop_at_x` finds the first image block or the
/// walk reaches the control data. Shared by the header and sprite phases.
struct block_walker {
    byte_reader& r;
    pan_file& pan;
    bool image_is_background = false; ///< the next image block is the background, not a sprite

    /// Handles one block; returns false if there is no recognisable block here.
    core::result<bool> next() {
        if (r.remaining() < 4)
            return false;
        const std::size_t save = r.pos();
        const char t0 = static_cast<char>(r.u8());
        const char t1 = static_cast<char>(r.u8());
        const std::size_t len = r.u16();
        if (!((t0 == 'M' || t0 == 'E' || t0 == 'C' || t0 == 'X') && t1 >= '0' && t1 <= '9')) {
            r.seek(save);
            return false;
        }
        if (len > r.remaining())
            return fail(errc::bad_format, core::tr("pan.pan_block_extends_past_end"));
        const byte_view body = r.bytes(len);
        r.align2();
        if (t0 == 'M' && t1 == '0') {
            auto pic = parse_pic_block_palette(body);
            if (!pic)
                return std::unexpected(pic.error());
            pan.palette = *pic;
        } else if ((t0 == 'E' || t0 == 'C') && t1 == '0' && body.size() >= 258) {
            std::array<std::uint8_t, 256> m;
            std::copy_n(body.begin() + 2, 256, m.begin());
            (t0 == 'E' ? pan.remap_e0 : pan.remap_c0) = m;
        } else if (t0 == 'X') {
            auto img = decode_image_block(body, t1 == '1');
            if (!img)
                return std::unexpected(img.error());
            if (image_is_background) {
                pan.background = std::move(*img);
                image_is_background = false;
            } else {
                pan.sprites.push_back(std::move(*img));
                pan.sprite_four_bit.push_back(t1 == '1');
            }
        }
        return true;
    }

    static core::result<palette_range> parse_pic_block_palette(byte_view body) {
        if (body.size() < 2)
            return fail(errc::bad_format, core::tr("pan.pan_palette_block_too_short"));
        palette_range pal;
        pal.first = body[0];
        pal.last = body[1];
        if (pal.last < pal.first || body.size() < 2 + 3u * (pal.last - pal.first + 1)) {
            return fail(errc::bad_format, core::tr("pan.pan_palette_block_shorter_than"));
        }
        for (int i = pal.first; i <= pal.last; ++i) {
            const auto* c = body.data() + 2 + 3 * (i - pal.first);
            pal.colors.colors[i] = content::palette::from_vga6(c[0], c[1], c[2]);
        }
        return pal;
    }
};

} // namespace

core::result<pan_file> parse_pan(byte_view file) {
    byte_reader r(file);
    if (r.text(4) != "PANI")
        return fail(errc::bad_format, core::tr("pan.pan_missing_pani_magic"));
    pan_file pan;
    for (auto& v : pan.version)
        v = r.u8();

    block_walker walk{r, pan};
    // Header blocks (palette etc.) come before the info block.
    for (;;) {
        auto more = walk.next();
        if (!more)
            return std::unexpected(more.error());
        if (!*more)
            break;
    }

    pan.min_x = r.u16();
    pan.min_y = r.u16();
    pan.max_x = r.u16();
    pan.max_y = r.u16();
    r.u16();
    pan.background_type = r.u8();
    if (!r.ok())
        return fail(errc::bad_format, core::tr("pan.pan_info_block_truncated"));
    if (pan.background_type == 1) {
        // Blocks (remap tables) may precede the background image block; the
        // cel table follows the image.
        r.align2();
        walk.image_is_background = true;
        while (walk.image_is_background) {
            auto more = walk.next();
            if (!more)
                return std::unexpected(more.error());
            if (!*more)
                return fail(errc::bad_format, core::tr("pan.pan_background_image_block_missing"));
        }
    } else if (pan.background_type == 2) {
        pan.background_fill = r.u16();
    }

    for (auto& c : pan.cel_table)
        c = r.u16();
    if (!r.ok())
        return fail(errc::bad_format, core::tr("pan.pan_cel_table_truncated"));
    r.align2(); // blocks are word aligned; the table can end on an odd offset

    for (;;) {
        auto more = walk.next();
        if (!more)
            return std::unexpected(more.error());
        if (!*more)
            break;
    }

    // Control data: paragraph count, then that many 16-byte paragraphs.
    const std::size_t paragraphs = r.u16();
    const byte_view control = r.bytes(paragraphs * 16);
    if (!r.ok())
        return fail(errc::bad_format, core::tr("pan.pan_control_data_truncated"));
    pan.control.assign(control.begin(), control.end());
    return pan;
}

} // namespace starspeed::formats
