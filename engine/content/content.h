#pragma once

// The neutral content model: what the game logic and renderers see.
//
// Nothing here knows about original file formats. Decoders for the original
// formats (engine/formats/original) and modern ones (engine/formats/modern)
// both produce these types, which is what lets a mod replace an original
// asset with a PNG, or a hi-res image, without the game noticing.

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::content {

struct rgb {
    std::uint8_t r = 0, g = 0, b = 0;
    friend constexpr bool operator==(const rgb&, const rgb&) = default;
};

/// 256 colours, 8 bits per channel. (The original VGA DAC has 6 bits per
/// channel; decoders scale those up with `from_vga6`.)
struct palette {
    std::array<rgb, 256> colors{};

    /// Converts a VGA DAC triple (each 0..63) to 8 bits per channel.
    static constexpr rgb from_vga6(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        auto up = [](std::uint8_t v) {
            return static_cast<std::uint8_t>((v << 2) | (v >> 4));
        };
        return {up(r), up(g), up(b)};
    }
};

enum class pixel_format {
    indexed8,  ///< one byte per pixel, an index into a palette
    rgba8,     ///< four bytes per pixel: r, g, b, a
};

/// A rectangular picture. Not limited to the original 320x200 / 256 colours.
struct image {
    int width = 0;
    int height = 0;
    pixel_format format = pixel_format::indexed8;
    std::vector<std::uint8_t> pixels;      ///< row-major, top row first
    std::optional<palette> pal;            ///< present for indexed8 images that carry one

    int bytes_per_pixel() const { return format == pixel_format::rgba8 ? 4 : 1; }
    bool valid() const {
        return width >= 0 && height >= 0 &&
               pixels.size() == static_cast<std::size_t>(width) * height * bytes_per_pixel();
    }
};

/// Text keyed by a stable identifier, so dialog graphs and UI can refer to
/// strings without caring where they came from (the original EXE, a mod).
class string_table {
public:
    void set(std::string id, std::string text) { strings_[std::move(id)] = std::move(text); }
    const std::string* find(const std::string& id) const {
        auto it = strings_.find(id);
        return it == strings_.end() ? nullptr : &it->second;
    }
    /// The text for `id`, or `id` itself so a missing string is visible on screen.
    const std::string& get(const std::string& id) const {
        const auto* s = find(id);
        return s ? *s : id;
    }
    std::size_t size() const { return strings_.size(); }

    /// Entries of `other` replace entries here with the same id.
    void merge(const string_table& other) {
        for (const auto& [id, text] : other.strings_) strings_[id] = text;
    }

private:
    std::map<std::string, std::string> strings_;
};

}  // namespace starspeed::content
