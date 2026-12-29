#include "formats/modern/png.h"

#include "core/words.h"

#include <array>

namespace starspeed::formats {

using core::byte_vector;
using core::errc;
using core::fail;

namespace {

std::uint32_t crc32(const byte_vector& data, std::size_t from) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = from; i < data.size(); ++i)
        c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void put_be32(byte_vector& b, std::uint32_t v) {
    for (int s = 24; s >= 0; s -= 8)
        b.push_back(static_cast<std::uint8_t>(v >> s));
}

/// Appends a chunk: length, type, data, CRC over type and data.
void chunk(byte_vector& out, const char (&type)[5], const byte_vector& data) {
    put_be32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t crc_from = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    put_be32(out, crc32(out, crc_from));
}

/// zlib stream made of stored deflate blocks.
byte_vector zlib_stored(const byte_vector& raw) {
    byte_vector z = {0x78, 0x01};
    std::uint32_t a = 1, b = 0;
    for (std::uint8_t v : raw) {
        a = (a + v) % 65521;
        b = (b + a) % 65521;
    }
    std::size_t pos = 0;
    do {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - pos);
        const bool last = pos + n == raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(static_cast<std::uint8_t>(n));
        z.push_back(static_cast<std::uint8_t>(n >> 8));
        z.push_back(static_cast<std::uint8_t>(~n));
        z.push_back(static_cast<std::uint8_t>(~n >> 8));
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos),
                 raw.begin() + static_cast<std::ptrdiff_t>(pos + n));
        pos += n;
    } while (pos < raw.size());
    put_be32(z, (b << 16) | a);
    return z;
}

} // namespace

core::result<byte_vector> encode_png(const content::image& img) {
    if (!img.valid() || img.width <= 0 || img.height <= 0) {
        return fail(errc::invalid, core::tr("png.png_image_empty_pixel_data"));
    }
    int color_type;
    int channels;
    if (img.format == content::pixel_format::rgba8) {
        color_type = 6, channels = 4;
    } else if (img.pal) {
        color_type = 3, channels = 1;
    } else {
        color_type = 0, channels = 1;
    }

    byte_vector out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    byte_vector ihdr;
    put_be32(ihdr, static_cast<std::uint32_t>(img.width));
    put_be32(ihdr, static_cast<std::uint32_t>(img.height));
    ihdr.insert(ihdr.end(), {8, static_cast<std::uint8_t>(color_type), 0, 0, 0});
    chunk(out, "IHDR", ihdr);

    if (color_type == 3) {
        byte_vector plte;
        for (const auto& c : img.pal->colors)
            plte.insert(plte.end(), {c.r, c.g, c.b});
        chunk(out, "PLTE", plte);
    }

    const std::size_t row_bytes = static_cast<std::size_t>(img.width) * channels;
    byte_vector raw;
    raw.reserve((row_bytes + 1) * static_cast<std::size_t>(img.height));
    for (int y = 0; y < img.height; ++y) {
        raw.push_back(0); // filter type: none
        const auto row = img.pixels.begin() + static_cast<std::ptrdiff_t>(y * row_bytes);
        raw.insert(raw.end(), row, row + static_cast<std::ptrdiff_t>(row_bytes));
    }
    chunk(out, "IDAT", zlib_stored(raw));
    chunk(out, "IEND", {});
    return out;
}

} // namespace starspeed::formats
