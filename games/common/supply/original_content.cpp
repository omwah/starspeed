#include "games/common/supply/original_content.h"

#include "games/common/campaign/ending_text.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

namespace {

/// The blocks of bytes the program file holds, by the names its manifest gives them.
class blocks {
public:
    explicit blocks(const content::game_content& program) : program_(program) {}
    /// The first row of `id`; null when the program has none.
    const core::byte_vector* first(const char* id) const {
        const auto it = program_.blobs.find(id);
        return it == program_.blobs.end() || it->second.empty() ? nullptr : &it->second.front();
    }
    /// A NUL-ended string, such as a file's name.
    std::string text(const char* id) const {
        std::string out;
        if (const auto* bytes = first(id))
            for (const auto c : *bytes) {
                if (c == 0)
                    break;
                out.push_back(static_cast<char>(c));
            }
        return out;
    }

private:
    const content::game_content& program_;
};

/// The little-endian word at `at`; 0 past the end.
std::int16_t word_at(const core::byte_vector& bytes, std::size_t at) {
    return at + 1 < bytes.size() ? static_cast<std::int16_t>(bytes[at] | bytes[at + 1] << 8)
                                 : std::int16_t{0};
}

cockpit_content read_cockpit(const blocks& from) {
    cockpit_content c;
    c.picture = from.text("cockpit.picture");
    c.bracket_picture = from.text("cockpit.bracket_picture");
    if (const auto* bytes = from.first("cockpit.star_tables")) {
        auto& stars = c.stars.emplace();
        for (std::size_t i = 0; i < stars.colours.size(); ++i)
            stars.colours[i] = word_at(*bytes, 2 * i);
        for (std::size_t i = 0; i < stars.speeds.size(); ++i)
            stars.speeds[i] = word_at(*bytes, 8 + 2 * i);
        stars.vga_ramp = true; // (the game runs in VGA)
    }
    if (const auto* bytes = from.first("cockpit.lights"))
        for (std::size_t at = 0; at + 8 <= bytes->size(); at += 8)
            c.lights.push_back({(*bytes)[at] | (*bytes)[at + 1] << 8,
                                (*bytes)[at + 2] | (*bytes)[at + 3] << 8, (*bytes)[at + 4],
                                (*bytes)[at + 5]});
    if (const auto* bytes = from.first("cockpit.gauge_bars"))
        c.gauge_bars.assign(bytes->begin(), bytes->end());
    if (const auto* bytes = from.first("cockpit.system_names"))
        c.system_names = common::split_strings(*bytes);
    if (const auto* bytes = from.first("cockpit.glow_shades"))
        for (std::size_t at = 0; at + 1 < bytes->size(); at += 2)
            c.glow_shades.push_back((*bytes)[at] | (*bytes)[at + 1] << 8);
    if (const auto* bytes = from.first("cockpit.blink_tables")) {
        auto& blink = c.blink.emplace();
        const auto colour = [&](std::size_t at) {
            return at + 3 <= bytes->size()
                       ? flight::palette_blink::colour{(*bytes)[at], (*bytes)[at + 1],
                                                       (*bytes)[at + 2]}
                       : flight::palette_blink::colour{};
        };
        for (std::size_t i = 0; i < blink.pulse.size(); ++i)
            blink.pulse[i] = colour(3 * i);
        for (std::size_t i = 0; i < blink.amber.size(); ++i)
            blink.amber[i] = colour(12 + 3 * i);
        for (std::size_t i = 0; i < blink.blue.size(); ++i)
            blink.blue[i] = colour(60 + 3 * i);
    }
    if (const auto* bytes = from.first("cockpit.radar_tables")) {
        auto& radar = c.radar.emplace();
        for (std::size_t i = 0; i < radar.box_width.size(); ++i)
            radar.box_width[i] = word_at(*bytes, 2 * i);
        for (std::size_t i = 0; i < radar.box_height.size(); ++i)
            radar.box_height[i] = word_at(*bytes, 0x0E + 2 * i);
        for (std::size_t i = 0; i < radar.range.size(); ++i)
            radar.range[i] = word_at(*bytes, 0x1C + 2 * i);
    }
    return c;
}

class original_content final : public content_source {
public:
    explicit original_content(const content::game_content& program)
        : cockpit_(read_cockpit(blocks(program))) {}
    const cockpit_content& cockpit() const override { return cockpit_; }

private:
    cockpit_content cockpit_;
};

} // namespace

std::unique_ptr<content_source> make_original_content(const content::game_content& program) {
    return std::make_unique<original_content>(program);
}

} // namespace starspeed::games::supply
