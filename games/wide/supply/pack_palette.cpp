#include "games/wide/supply/pack_palette.h"

#include "core/words.h"
#include "games/common/ui/ui.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>

namespace starspeed::games::supply {

using nlohmann::json;

std::optional<menu_background> menu_background_in(std::string_view menus_json) {
    const auto menus = json::parse(menus_json, nullptr, false);
    if (menus.is_discarded() || !menus.is_object() || !menus.contains("pages") ||
        !menus.at("pages").is_object())
        return std::nullopt;
    const auto& pages = menus.at("pages");
    const auto background_of = [&](const std::string& page) -> std::optional<menu_background> {
        const auto it = pages.find(page);
        if (it == pages.end() || !it->is_object() || !it->contains("background") ||
            !it->at("background").is_string() || it->at("background").get<std::string>().empty())
            return std::nullopt;
        return menu_background{"pictures/" + it->at("background").get<std::string>() + ".png",
                               core::tr("pack_palette.menus_json_page_background", {page})};
    };
    if (menus.contains("first") && menus.at("first").is_string())
        if (auto first = background_of(menus.at("first").get<std::string>()))
            return first;
    for (const auto& [name, page] : pages.items())
        if (auto any = background_of(name))
            return any;
    return std::nullopt;
}

namespace {

/// The palette of the picture behind the menus, where it is a palette picture.
std::optional<game_palette> menu_palette_in(const vfs::vfs& files) {
    if (!files.exists("menus.json"))
        return std::nullopt;
    const auto menus = files.read("menus.json");
    if (!menus)
        return std::nullopt;
    const auto background = menu_background_in(
        std::string_view(reinterpret_cast<const char*>(menus->data()), menus->size()));
    if (!background || !files.exists(background->path))
        return std::nullopt;
    const auto bytes = files.read(background->path);
    if (!bytes)
        return std::nullopt;
    const auto picture = formats::decode_png(*bytes);
    if (!picture || !picture->pal)
        return std::nullopt;
    return game_palette{*picture->pal, core::tr("pack_palette.behind_menus", {background->path})};
}

} // namespace

const content::palette& built_in_palette() {
    static const content::palette made = [] {
        content::palette p;
        constexpr std::array<content::rgb, 16> plain{{{0, 0, 0},
                                                      {0, 0, 170},
                                                      {0, 170, 0},
                                                      {0, 170, 170},
                                                      {170, 0, 0},
                                                      {170, 0, 170},
                                                      {170, 85, 0},
                                                      {170, 170, 170},
                                                      {85, 85, 85},
                                                      {85, 85, 255},
                                                      {85, 255, 85},
                                                      {85, 255, 255},
                                                      {255, 85, 85},
                                                      {255, 85, 255},
                                                      {255, 255, 85},
                                                      {255, 255, 255}}};
        std::ranges::copy(plain, p.colors.begin());
        const auto step = [](std::size_t n) { return static_cast<std::uint8_t>(n * 51); };
        for (std::size_t i = 0; i < 216; ++i)
            p.colors[16 + i] = {step(i / 36), step(i / 6 % 6), step(i % 6)};
        for (std::size_t i = 0; i < 8; ++i) {
            const auto grey = static_cast<std::uint8_t>(20 + i * 30);
            p.colors[232 + i] = {grey, grey, grey};
        }
        std::ranges::copy(ui::toolkit_colours(), p.colors.begin() + 240);
        return p;
    }();
    return made;
}

game_palette palette_with(const pack_colours& colours, const game_palette* menu) {
    game_palette out;
    if (menu)
        out.colours = menu->colours;
    else
        out.colours = built_in_palette(), out.stated.reset();
    out.from = core::tr("pack_palette.that_of", {colours_file});
    std::bitset<256> taken;
    for (const auto& one : colours.colours)
        if (one.entry) {
            const auto at = static_cast<std::size_t>(*one.entry);
            out.colours.colors[at] = one.colour;
            out.stated.set(at), taken.set(at);
            out.named.emplace(one.name, *one.entry);
        }
    // (First those that are there already, so that none of them is given away below.)
    const auto& entries = out.colours.colors;
    for (const auto& one : colours.colours)
        if (!one.entry)
            if (const auto found = std::find(entries.begin() + 1, entries.end(), one.colour);
                found != entries.end()) {
                const auto at = static_cast<std::size_t>(found - entries.begin());
                taken.set(at);
                out.named.emplace(one.name, static_cast<int>(at));
            }
    std::size_t free = 239;
    for (const auto& one : colours.colours) {
        if (menu || out.named.contains(one.name))
            continue;
        // (Two names of one colour share what the first was given.)
        const auto same = std::ranges::find_if(out.named, [&](const auto& other) {
            return entries[static_cast<std::size_t>(other.second)] == one.colour;
        });
        if (same != out.named.end()) {
            out.named.emplace(one.name, same->second);
            continue;
        }
        while (free >= 16 && taken.test(free))
            --free;
        if (free < 16)
            continue;
        out.colours.colors[free] = one.colour;
        taken.set(free);
        out.named.emplace(one.name, static_cast<int>(free));
    }
    return out;
}

core::result<std::optional<game_palette>> game_palette_in(const vfs::vfs& files) {
    const auto colours = pack_colours_in(files);
    if (!colours)
        return std::unexpected(colours.error());
    auto menu = menu_palette_in(files);
    if (!*colours)
        return menu;
    return palette_with(**colours, menu ? &*menu : nullptr);
}

std::vector<std::pair<int, int>> differing_entries(const content::palette& own,
                                                   const game_palette& pack) {
    auto wanted = own;
    for (std::size_t i = 0; i < 256; ++i)
        if (pack.stated.test(i))
            wanted.colors[i] = pack.colours.colors[i];
    return differing_entries(own, wanted);
}

std::vector<std::pair<int, int>> differing_entries(const content::palette& a,
                                                   const content::palette& b) {
    std::vector<std::pair<int, int>> runs;
    for (int i = 0; i < 256; ++i) {
        const auto& x = a.colors[static_cast<std::size_t>(i)];
        const auto& y = b.colors[static_cast<std::size_t>(i)];
        if (x.r == y.r && x.g == y.g && x.b == y.b)
            continue;
        if (!runs.empty() && runs.back().second == i - 1)
            runs.back().second = i;
        else
            runs.emplace_back(i, i);
    }
    return runs;
}

std::string runs_text(const std::vector<std::pair<int, int>>& runs) {
    std::string out;
    for (const auto& [first, last] : runs) {
        if (!out.empty())
            out += ", ";
        out += std::to_string(first);
        if (last != first)
            out += "-" + std::to_string(last);
    }
    return out;
}

} // namespace starspeed::games::supply
