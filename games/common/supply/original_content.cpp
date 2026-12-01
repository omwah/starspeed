#include "games/common/supply/original_content.h"

#include "games/common/campaign/ending_text.h"

#include <algorithm>
#include <array>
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
    /// The first of the NUL-separated strings of `id`; empty when there is none.
    std::string first_string(const char* id) const {
        const auto* bytes = first(id);
        if (!bytes || bytes->empty())
            return {};
        const auto parts = common::split_strings(*bytes);
        return parts.empty() ? std::string() : parts.front();
    }
    /// The NUL-ended string at `at` of the block `id`; empty past its end.
    std::string text_at(const char* id, std::size_t at) const {
        std::string out;
        if (const auto* bytes = first(id))
            for (auto k = at; k < bytes->size() && (*bytes)[k] != 0; ++k)
                out.push_back(static_cast<char>((*bytes)[k]));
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

fight_words read_fight_words(const blocks& from) {
    fight_words w;
    // The approach's four lines sit at fixed places in one stretch of the program, which begins at
    // the hail or, with a second refusal, at the warning.
    if (const auto* bytes = from.first("combat.messages"); bytes && !bytes->empty()) {
        const auto lines = [&](const std::array<std::size_t, 4>& at) {
            approach_lines a;
            for (std::size_t i = 0; i < at.size(); ++i)
                a.lines[i] = from.text_at("combat.messages", at[i]);
            return a;
        };
        w.from_the_hail = lines({0x42, 0x64, 0x0, 0x29});
        w.from_the_warning = lines({0x0, 0x82, 0x22, 0x4c});
        w.from_the_warning->second_refusal = from.text_at("combat.messages", 0x66);
    }
    w.demand = {from.text_at("combat.demand_text", 0x1D), from.text_at("combat.demand_text", 0x0),
                from.text_at("combat.demand_text", 0xA), from.text_at("combat.demand_text", 0x36)};
    // (The lines for a fleet gone and a fleet destroyed follow each other.)
    w.fleet_gone = from.text_at("combat.scavenge_text", 0x0);
    w.fleet_destroyed = from.text_at("combat.scavenge_text", 0x22);
    w.surrender = from.text("combat.surrender_text");
    w.pod_needs_home = from.first_string("combat.pod_needs_home");
    w.detail_level = from.first_string("combat.detail_level");
    w.frame_rate = from.first_string("combat.frame_rate");
    w.probe_launched = from.first_string("combat.probe_launched");
    w.probe_no_reply = from.first_string("combat.probe_no_reply");
    if (const auto* bytes = from.first("combat.former_text"); bytes && !bytes->empty()) {
        const auto parts = common::split_strings(*bytes);
        if (!parts.empty())
            w.former_name = parts[0];
        if (parts.size() >= 2)
            w.new_name = parts[1];
    }
    if (const auto* bytes = from.first("combat.salvage"))
        w.salvage.assign(bytes->begin(), bytes->end());
    return w;
}

class original_content final : public content_source {
public:
    explicit original_content(const content::game_content& program)
        : cockpit_(read_cockpit(blocks(program))), fight_(read_fight_words(blocks(program))) {}
    const cockpit_content& cockpit() const override { return cockpit_; }
    const fight_words& fight() const override { return fight_; }

private:
    cockpit_content cockpit_;
    fight_words fight_;
};

} // namespace

std::unique_ptr<content_source> make_original_content(const content::game_content& program) {
    return std::make_unique<original_content>(program);
}

} // namespace starspeed::games::supply
