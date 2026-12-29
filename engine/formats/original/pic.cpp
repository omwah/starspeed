#include "formats/original/pic.h"

#include "core/words.h"
#include "formats/original/lzw.h"

#include <algorithm>

namespace starspeed::formats {

using core::byte_reader;
using core::byte_view;
using core::errc;
using core::fail;

core::result<content::image> decode_image_block(byte_view body, bool four_bit) {
    byte_reader r(body);
    const int width = r.u16();
    const int height = r.u16();
    const int max_bits = r.u8();
    if (!r.ok())
        return fail(errc::bad_format, core::tr("pic.pic_image_block_too_short"));
    auto raw = decode_lzw_rle(body.subspan(r.pos()), max_bits);
    if (!raw)
        return std::unexpected(raw.error());

    content::image img;
    img.width = width;
    img.height = height;
    img.format = content::pixel_format::indexed8;
    const std::size_t n = static_cast<std::size_t>(width) * height;
    img.pixels.assign(n, 0); // a short stream leaves the rest transparent
    if (four_bit) {
        // Two pixels to a byte (the low nibble first), and each row is a whole number of bytes: a
        // row of odd width ends with half a byte of padding.
        const std::size_t row_pixels = (static_cast<std::size_t>(width) + 1) & ~std::size_t{1};
        for (std::size_t i = 0; i < raw->size(); ++i) {
            for (std::size_t half = 0; half < 2; ++half) {
                const std::size_t at = 2 * i + half;
                const std::size_t x = at % row_pixels, y = at / row_pixels;
                if (row_pixels && x < static_cast<std::size_t>(width) &&
                    y < static_cast<std::size_t>(height))
                    img.pixels[y * static_cast<std::size_t>(width) + x] =
                        half == 0 ? (*raw)[i] & 0x0F : (*raw)[i] >> 4;
            }
        }
    } else {
        std::copy_n(raw->begin(), std::min(n, raw->size()), img.pixels.begin());
    }
    return img;
}

core::result<pic_file> parse_pic(byte_view file) {
    pic_file pic;
    byte_reader r(file);
    while (r.remaining() >= 4) {
        const char t0 = static_cast<char>(r.u8());
        const char t1 = static_cast<char>(r.u8());
        const std::size_t len = r.u16();
        const std::size_t avail = std::min(len, r.remaining());
        const byte_view body = r.bytes(avail);

        if (t0 == 'M') {
            if (body.size() < 2)
                return fail(errc::bad_format, core::tr("pic.pic_palette_block_too_short"));
            palette_range pal;
            pal.first = body[0];
            pal.last = body[1];
            if (pal.last < pal.first || body.size() < 2 + 3u * (pal.last - pal.first + 1)) {
                return fail(errc::bad_format, core::tr("pic.pic_palette_block_shorter_than"));
            }
            for (int i = pal.first; i <= pal.last; ++i) {
                const auto* c = body.data() + 2 + 3 * (i - pal.first);
                pal.colors.colors[i] = content::palette::from_vga6(c[0], c[1], c[2]);
            }
            pic.palette = pal;
        } else if ((t0 == 'E' || t0 == 'C') && body.size() >= 258) {
            std::array<std::uint8_t, 256> m;
            std::copy_n(body.begin() + 2, 256, m.begin());
            (t0 == 'E' ? pic.remap_e0 : pic.remap_c0) = m;
        } else if (t0 == 'X' && body.size() == 4 && body[0] == 0 && body[1] == 0 && body[2] == 0 &&
                   body[3] == 0) {
            // A palette-only file (PAL3D.CAT's members) ends with an image block that has no body.
        } else if (t0 == 'X') {
            auto img = decode_image_block(body, t1 == '1');
            if (!img)
                return std::unexpected(img.error());
            pic.image = std::move(*img);
        } else {
            break;
        }
        if (avail < len)
            break; // truncated file
        r.align2();
        if (!r.ok())
            break; // a missing final pad byte is not an error
    }
    return pic;
}

core::result<content::image> load_pic_image(byte_view file) {
    auto pic = parse_pic(file);
    if (!pic)
        return std::unexpected(pic.error());
    if (!pic->image)
        return fail(errc::bad_format, core::tr("pic.pic_file_contains_no_image"));
    auto img = std::move(*pic->image);
    if (pic->palette) {
        img.pal = pic->palette->colors;
        img.pal_first = pic->palette->first;
        img.pal_last = pic->palette->last;
    }
    return img;
}

} // namespace starspeed::formats
