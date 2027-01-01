#include "wide/formats/picture_read.h"

#include "core/words.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <memory>
#include <stb_image.h>
#include <string>
#include <string_view>

namespace starspeed::formats {

namespace {

bool starts(std::span<const std::uint8_t> file, std::string_view with, std::size_t at = 0) {
    return file.size() >= at + with.size() &&
           std::equal(with.begin(), with.end(), file.begin() + static_cast<std::ptrdiff_t>(at),
                      [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; });
}

core::result<content::image> decode_jpeg(std::span<const std::uint8_t> file) {
    const auto bad = [](const std::string& why) {
        return core::fail(core::errc::bad_format, core::tr("picture_read.bad_jpeg", {why}));
    };
    // (Told in numbers of an int's width. And the size comes first, so that a huge picture is
    // refused before its pixels are made.)
    if (file.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return core::fail(core::errc::bad_format, core::tr("picture_read.jpeg_too_large"));
    const int size = static_cast<int>(file.size());
    int width = 0, height = 0, channels = 0;
    if (!stbi_info_from_memory(file.data(), size, &width, &height, &channels))
        return bad(stbi_failure_reason());
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384 ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > most_png_pixels)
        return core::fail(core::errc::bad_format, core::tr("picture_read.jpeg_too_large"));
    const std::unique_ptr<stbi_uc, void (*)(void*)> pixels(
        stbi_load_from_memory(file.data(), size, &width, &height, &channels, 4), stbi_image_free);
    if (!pixels)
        return bad(stbi_failure_reason());
    content::image out;
    out.width = width;
    out.height = height;
    out.format = content::pixel_format::rgba8;
    out.pixels.assign(pixels.get(), pixels.get() + static_cast<std::size_t>(width) *
                                                       static_cast<std::size_t>(height) * 4);
    return out;
}

} // namespace

core::result<content::image> decode_picture(std::span<const std::uint8_t> file) {
    if (starts(file, "\xFF\xD8\xFF"))
        return decode_jpeg(file);
    if (starts(file, "\x89PNG"))
        return decode_png(file);
    // (The forms models come with that are told by name.)
    struct form {
        std::string_view marks;
        std::size_t at;
        const char* name;
    };
    static constexpr std::array<form, 5> others{{{"WEBP", 8, "WebP"},
                                                 {"\xABKTX", 0, "KTX"},
                                                 {"DDS ", 0, "DDS"},
                                                 {"GIF8", 0, "GIF"},
                                                 {"BM", 0, "BMP"}}};
    for (const auto& other : others)
        if (starts(file, other.marks, other.at))
            return core::fail(core::errc::bad_format,
                              core::tr("picture_read.other_form", {other.name}));
    return core::fail(core::errc::bad_format, core::tr("picture_read.no_picture"));
}

core::result<content::image> decode_picture_rgba(std::span<const std::uint8_t> file) {
    return starts(file, "\x89PNG") ? decode_png_rgba(file) : decode_picture(file);
}

} // namespace starspeed::formats
