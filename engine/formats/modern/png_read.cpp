#include "formats/modern/png_read.h"

#include <cstdint>
#include <cstdlib>
#include <lodepng.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::formats {

namespace {
constexpr std::uint64_t most_pixels = 64ull * 1024 * 1024; ///< (a picture of 8192 by 8192)
}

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
        if (width == 0 || height == 0 || width > 16384 || height > 16384 ||
            static_cast<std::uint64_t>(width) * height > most_pixels)
            return core::fail(core::errc::bad_format,
                              "a PNG file of a size the game does not read");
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
                              std::string("bad PNG file: ") + lodepng_error_text(error));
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
                          std::string("bad PNG file: ") + lodepng_error_text(error));
    out.format = content::pixel_format::rgba8;
    out.pixels = std::move(rgba);
    return out;
}

} // namespace starspeed::formats
