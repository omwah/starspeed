#include "wide/formats/png_read.h"

#include "core/words.h"
#include "wide/formats/png_rows.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <lodepng.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::formats {

namespace {

/// The first `rows` rows of a picture (all, for 0 or more than it has), where `png_rows` reads it.
std::optional<content::image> first_rows(std::span<const std::uint8_t> file, int rows) {
    const auto from = png_rows::open(file);
    if (!from)
        return std::nullopt;
    content::image out;
    out.width = from->width();
    out.height = rows > 0 ? std::min(rows, from->height()) : from->height();
    out.format = from->format();
    if (from->palette())
        out.pal = from->palette(), out.pal_first = 0, out.pal_last = 255;
    const auto line = static_cast<std::size_t>(out.width * out.bytes_per_pixel());
    out.pixels.resize(line * static_cast<std::size_t>(out.height));
    for (std::size_t at = 0; at < out.pixels.size(); at += line) {
        const auto* const row = from->next();
        if (!row)
            return std::nullopt;
        std::memcpy(out.pixels.data() + at, row, line);
    }
    return out;
}

} // namespace

core::result<content::image> decode_png(std::span<const std::uint8_t> file) {
    // (Nearly every file: a row at a time, with no second copy of the picture.)
    if (auto all = first_rows(file, 0))
        return std::move(*all);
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

core::result<content::image> decode_png_rgba(std::span<const std::uint8_t> file) {
    auto said = describe_png(file); // (which refuses one too large before its pixels are made)
    if (!said)
        return std::unexpected(said.error());
    lodepng::State state;
    state.decoder.zlibsettings.max_output_size =
        static_cast<std::size_t>(said->width) * static_cast<std::size_t>(said->height) * 8 +
        static_cast<std::size_t>(said->height) + 64;
    std::vector<unsigned char> rgba;
    unsigned width = 0, height = 0;
    if (const unsigned error =
            lodepng::decode(rgba, width, height, state, file.data(), file.size());
        error)
        return core::fail(core::errc::bad_format,
                          core::tr("png_read.bad_png_file", {lodepng_error_text(error)}));
    content::image out;
    out.width = static_cast<int>(width);
    out.height = static_cast<int>(height);
    out.format = content::pixel_format::rgba8;
    out.pixels = std::move(rgba);
    return out;
}

core::result<content::image> decode_png_top(std::span<const std::uint8_t> file, int rows) {
    if (auto top = first_rows(file, rows))
        return std::move(*top);
    auto all = decode_png(file); // (which tells what is wrong with it)
    if (all && rows > 0 && rows < all->height) {
        all->pixels.resize(all->pixels.size() / static_cast<std::size_t>(all->height) *
                           static_cast<std::size_t>(rows));
        all->height = rows;
    }
    return all;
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
    // (The chunks, as `png_rows` goes through them, to the one that ends the file.)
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
