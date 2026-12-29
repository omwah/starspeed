#include "games/wide/supply/pack_palette.h"

#include "core/words.h"
#include "wide/formats/png_read.h"

#include <cstddef>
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

std::optional<game_palette> game_palette_in(const vfs::vfs& files) {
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
