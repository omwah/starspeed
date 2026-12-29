#include "wide/formats/png_read.h"

#include "core/words.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <lodepng.h>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::formats {

core::result<content::image> decode_png(std::span<const std::uint8_t> file) {
    lodepng::State state;
    state.decoder.color_convert = 0; // (what the file holds, so that a palette's indices are kept)
    unsigned width = 0, height = 0;
    {
        // The size comes first, so that a huge picture is refused before its pixels are made.
        const unsigned error = lodepng_inspect(&width, &height, &state, file.data(), file.size());
        if (error)
            return core::fail(core::errc::bad_format,
                              core::tr("png_read.not_png_file", {lodepng_error_text(error)}));
        if (width == 0 || height == 0 || width > 16384 || height > 16384 ||
            static_cast<std::uint64_t>(width) * height > most_png_pixels)
            return core::fail(core::errc::bad_format, core::tr("png_read.png_file_size_game_does"));
    }
    const LodePNGColorMode& mode =
        state.info_png.color; // (its palette is read after the decode, which makes it)
    const bool palette = mode.colortype == LCT_PALETTE;
    const bool grey = mode.colortype == LCT_GREY && mode.bitdepth <= 8;
    // (what inflating may give is what the picture needs, with a byte for each row's filter, and no
    // more)
    state.decoder.zlibsettings.max_output_size =
        static_cast<std::size_t>(width) * height * 8 + height + 64;
    content::image out;
    out.width = static_cast<int>(width);
    out.height = static_cast<int>(height);
    if (palette || grey) {
        unsigned char* data = nullptr;
        const unsigned error =
            lodepng_decode(&data, &width, &height, &state, file.data(), file.size());
        if (error)
            return core::fail(core::errc::bad_format,
                              core::tr("png_read.bad_png_file", {lodepng_error_text(error)}));
        std::unique_ptr<unsigned char, void (*)(void*)> raw(data, [](void* p) { std::free(p); });
        out.format = content::pixel_format::indexed8;
        out.pixels.resize(static_cast<std::size_t>(width) * height);
        const unsigned depth = mode.bitdepth;
        // (the bits of a picture of fewer than 8 to a pixel come one after the other, a row's end
        // not padded)
        for (std::size_t i = 0; i < out.pixels.size(); ++i) {
            const std::size_t bit = i * depth;
            const std::uint8_t byte = raw.get()[bit / 8];
            const unsigned value =
                depth == 8 ? byte : (byte >> (8 - depth - bit % 8)) & ((1u << depth) - 1u);
            // (a grey of fewer bits is spread over the range, as a grey picture is seen)
            out.pixels[i] = static_cast<std::uint8_t>(
                !palette && depth < 8 ? value * 255 / ((1u << depth) - 1u) : value);
        }
        if (palette) {
            content::palette pal;
            for (std::size_t i = 0; i < mode.palettesize && i < 256; ++i)
                pal.colors[i] = {mode.palette[i * 4], mode.palette[i * 4 + 1],
                                 mode.palette[i * 4 + 2]};
            out.pal = pal;
            out.pal_first = 0;
            out.pal_last = 255;
        }
        return out;
    }
    // Anything else is read as 8-bit RGBA, in one go.
    lodepng::State colour;
    colour.decoder.zlibsettings.max_output_size = state.decoder.zlibsettings.max_output_size;
    std::vector<unsigned char> rgba;
    if (const unsigned error =
            lodepng::decode(rgba, width, height, colour, file.data(), file.size());
        error)
        return core::fail(core::errc::bad_format,
                          core::tr("png_read.bad_png_file", {lodepng_error_text(error)}));
    out.format = content::pixel_format::rgba8;
    out.pixels = std::move(rgba);
    return out;
}

namespace {

/// Puts back what the PNG filter `kind` took from a row of `size` bytes, `bpp` to a pixel; `above`
/// is the row over it (zeros for the first). False: there is no such filter.
bool unfilter(unsigned kind, std::uint8_t* row, const std::uint8_t* above, std::size_t size,
              std::size_t bpp) {
    for (std::size_t i = 0; i < size; ++i) {
        const int left = i >= bpp ? row[i - bpp] : 0, up = above[i];
        const int corner = i >= bpp ? above[i - bpp] : 0;
        int add = 0;
        switch (kind) {
        case 0:
            return true;
        case 1:
            add = left;
            break;
        case 2:
            add = up;
            break;
        case 3:
            add = (left + up) / 2;
            break;
        case 4: {
            const int a = std::abs(up - corner), b = std::abs(left - corner),
                      c = std::abs(left + up - 2 * corner);
            add = a <= b && a <= c ? left : b <= c ? up : corner;
            break;
        }
        default:
            return false;
        }
        row[i] = static_cast<std::uint8_t>(row[i] + add);
    }
    return true;
}

} // namespace

core::result<content::image> decode_png_top(std::span<const std::uint8_t> file, int rows) {
    lodepng::State state;
    unsigned width = 0, height = 0;
    const auto whole = [&]() -> core::result<content::image> {
        auto all = decode_png(file);
        if (all && rows > 0 && rows < all->height) {
            all->pixels.resize(all->pixels.size() / static_cast<std::size_t>(all->height) *
                               static_cast<std::size_t>(rows));
            all->height = rows;
        }
        return all;
    };
    if (lodepng_inspect(&width, &height, &state, file.data(), file.size()) != 0 || rows <= 0 ||
        static_cast<unsigned>(rows) >= height || width == 0 || width > 16384 || height > 16384)
        return whole();
    const auto& mode = state.info_png.color;
    const std::size_t bpp = mode.colortype == LCT_PALETTE ? 1
                            : mode.colortype == LCT_RGB   ? 3
                            : mode.colortype == LCT_RGBA  ? 4
                                                          : 0;
    if (bpp == 0 || mode.bitdepth != 8 || state.info_png.interlace_method != 0)
        return whole();
    std::vector<std::uint8_t> packed;
    content::palette pal;
    bool colours = false;
    // (The chunks come after the eight bytes a PNG file starts with: a length, a name, as many
    // bytes and a check of them.)
    for (std::size_t at = 8; file.size() - at >= 12;) {
        const std::size_t size = (std::size_t{file[at]} << 24) | (std::size_t{file[at + 1]} << 16) |
                                 (std::size_t{file[at + 2]} << 8) | file[at + 3];
        if (size > file.size() - at - 12)
            return whole(); // (which tells what is wrong with it)
        const std::string_view name(reinterpret_cast<const char*>(file.data()) + at + 4, 4);
        const auto body = file.subspan(at + 8, size);
        if (name == "PLTE") {
            for (std::size_t i = 0; i < size / 3 && i < 256; ++i)
                pal.colors[i] = {body[i * 3], body[i * 3 + 1], body[i * 3 + 2]};
            colours = true;
        } else if (name == "tRNS" && mode.colortype == LCT_RGB) {
            return whole(); // (one colour of it is clear)
        } else if (name == "IDAT") {
            packed.insert(packed.end(), body.begin(), body.end());
        } else if (name == "IEND") {
            break;
        }
        at += size + 12;
    }
    if (mode.colortype == LCT_PALETTE && !colours)
        return whole();
    const std::size_t line = width * bpp, needed = (line + 1) * static_cast<std::size_t>(rows);
    LodePNGDecompressSettings settings;
    lodepng_decompress_settings_init(&settings);
    settings.max_output_size = needed; // (it stops there, and says so: 109)
    unsigned char* data = nullptr;
    std::size_t made = 0;
    const unsigned error =
        lodepng_zlib_decompress(&data, &made, packed.data(), packed.size(), &settings);
    std::unique_ptr<unsigned char, void (*)(void*)> raw(data, [](void* p) { std::free(p); });
    if ((error != 0 && error != 109) || made < needed)
        return whole();
    content::image out;
    out.width = static_cast<int>(width), out.height = rows;
    const bool indexed = mode.colortype == LCT_PALETTE;
    out.format = indexed ? content::pixel_format::indexed8 : content::pixel_format::rgba8;
    if (indexed)
        out.pal = pal, out.pal_first = 0, out.pal_last = 255;
    out.pixels.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(rows) *
                       (indexed ? 1 : 4));
    const std::vector<std::uint8_t> nothing(line, 0);
    const std::uint8_t* above = nothing.data();
    for (int y = 0; y < rows; ++y) {
        std::uint8_t* const row = raw.get() + static_cast<std::size_t>(y) * (line + 1);
        if (!unfilter(row[0], row + 1, above, line, bpp))
            return whole();
        above = row + 1;
        if (bpp != 3) {
            out.pixels.insert(out.pixels.end(), above, above + line);
            continue;
        }
        for (std::size_t x = 0; x < line; x += 3)
            for (const std::uint8_t v : {above[x], above[x + 1], above[x + 2], std::uint8_t{255}})
                out.pixels.push_back(v);
    }
    return out;
}

core::result<content::image> describe_png(std::span<const std::uint8_t> file) {
    lodepng::State state;
    unsigned width = 0, height = 0;
    if (const unsigned error = lodepng_inspect(&width, &height, &state, file.data(), file.size()))
        return core::fail(core::errc::bad_format,
                          core::tr("png_read.not_png_file", {lodepng_error_text(error)}));
    if (width == 0 || height == 0 || width > 16384 || height > 16384 ||
        static_cast<std::uint64_t>(width) * height > most_png_pixels)
        return core::fail(core::errc::bad_format, core::tr("png_read.png_file_size_game_does"));
    const auto& mode = state.info_png.color;
    const bool palette = mode.colortype == LCT_PALETTE;
    content::image out;
    out.width = static_cast<int>(width), out.height = static_cast<int>(height);
    out.format = palette || (mode.colortype == LCT_GREY && mode.bitdepth <= 8)
                     ? content::pixel_format::indexed8
                     : content::pixel_format::rgba8;
    // (The chunks, as `decode_png_top` goes through them, to the one that ends the file.)
    for (std::size_t at = 8; file.size() - at >= 12;) {
        const std::size_t size = (std::size_t{file[at]} << 24) | (std::size_t{file[at + 1]} << 16) |
                                 (std::size_t{file[at + 2]} << 8) | file[at + 3];
        if (size > file.size() - at - 12)
            break;
        const std::string_view name(reinterpret_cast<const char*>(file.data()) + at + 4, 4);
        if (name == "PLTE" && palette) {
            content::palette pal;
            for (std::size_t i = 0; i < size / 3 && i < 256; ++i)
                pal.colors[i] = {file[at + 8 + i * 3], file[at + 9 + i * 3], file[at + 10 + i * 3]};
            out.pal = pal;
            out.pal_first = 0, out.pal_last = 255;
        }
        if (name == "IEND") {
            if (palette && !out.pal)
                break;
            return out;
        }
        at += size + 12;
    }
    return core::fail(core::errc::bad_format, core::tr("png_read.bad_png_file_cut_short"));
}

} // namespace starspeed::formats
