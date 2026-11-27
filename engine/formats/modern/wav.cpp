#include "formats/modern/wav.h"

#include <string_view>

namespace starspeed::formats {

core::byte_vector encode_wav(std::span<const std::int16_t> samples, std::uint32_t rate) {
    core::byte_vector out;
    auto text = [&](std::string_view s) { out.insert(out.end(), s.begin(), s.end()); };
    auto put16 = [&](std::uint32_t v) {
        out.push_back(static_cast<std::uint8_t>(v));
        out.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    auto put32 = [&](std::uint32_t v) { put16(v), put16(v >> 16); };
    const auto size = static_cast<std::uint32_t>(samples.size() * 2);
    text("RIFF"), put32(36 + size), text("WAVE");
    text("fmt "), put32(16);
    put16(1), put16(1); // PCM, one channel
    put32(rate), put32(rate * 2), put16(2), put16(16);
    text("data"), put32(size);
    for (const auto s : samples)
        put16(static_cast<std::uint16_t>(s));
    return out;
}

} // namespace starspeed::formats
