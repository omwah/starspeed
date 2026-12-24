#include "studio/core/ownership.h"

#include "core/sha256.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace starspeed::studio {

namespace {

constexpr std::string_view first_line =
    "-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: ";

std::string checksum(std::string_view body) {
    std::string plain(body);
    std::erase(plain, '\r');
    return core::sha256_hex(
        std::span(reinterpret_cast<const std::uint8_t*>(plain.data()), plain.size()));
}

} // namespace

std::string owned_script(std::string_view body) {
    return std::string(first_line) + checksum(body) + "\n" + std::string(body);
}

script_owner owner_of(std::string_view text) {
    if (!text.starts_with(first_line))
        return script_owner::hand;
    const auto end = text.find('\n');
    if (end == std::string_view::npos)
        return script_owner::changed;
    std::string_view said = text.substr(first_line.size(), end - first_line.size());
    if (said.ends_with('\r'))
        said.remove_suffix(1);
    return said == checksum(text.substr(end + 1)) ? script_owner::studio : script_owner::changed;
}

std::string_view owner_words(script_owner owner) {
    return owner == script_owner::hand     ? "hand-written"
           : owner == script_owner::studio ? "studio"
                                           : "changed by hand";
}

} // namespace starspeed::studio
