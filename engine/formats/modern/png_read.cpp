#include "formats/modern/png_read.h"

#include <cstdint>
#include <cstdlib>
#include <lodepng.h>
#include <string>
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
                              std::string("not a PNG file: ") + lodepng_error_text(error));
        if (width == 0 || height == 0 || width > 16384 || height > 16384)
            return core::fail(core::errc::bad_format,
                              "a PNG file of a size the game does not read");
    }
    std::vector<unsigned char> raw;
    {
        unsigned char* data = nullptr;
        const unsigned error =
            lodepng_decode(&data, &width, &height, &state, file.data(), file.size());
        if (error)
            return core::fail(core::errc::bad_format,
                              std::string("bad PNG file: ") + lodepng_error_text(error));
        // (the size is that of the file's own mode: the conversion was switched off)
        raw.assign(data, data + lodepng_get_raw_size(width, height, &state.info_png.color));
        std::free(data);
    }

    const LodePNGColorMode& mode = state.info_png.color;
    const bool palette = mode.colortype == LCT_PALETTE;
    const bool grey = mode.colortype == LCT_GREY && mode.bitdepth <= 8;
    content::image out;
    out.width = static_cast<int>(width);
    out.height = static_cast<int>(height);
    if (palette || grey) {
        out.format = content::pixel_format::indexed8;
        out.pixels.resize(static_cast<std::size_t>(width) * height);
        const unsigned depth = mode.bitdepth;
        // (the bits of a picture of fewer than 8 to a pixel come one after the other, a row's end
        // not padded)
        for (std::size_t i = 0; i < out.pixels.size(); ++i) {
            const std::size_t bit = i * depth;
            const std::uint8_t byte = raw[bit / 8];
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
    // Anything else is read as 8-bit RGBA.
    std::vector<unsigned char> rgba;
    if (const unsigned error = lodepng::decode(rgba, width, height, file.data(), file.size());
        error)
        return core::fail(core::errc::bad_format,
                          std::string("bad PNG file: ") + lodepng_error_text(error));
    out.format = content::pixel_format::rgba8;
    out.pixels.assign(rgba.begin(), rgba.end());
    return out;
}

} // namespace starspeed::formats
