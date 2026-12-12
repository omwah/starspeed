#include "games/common/campaign/screen_parts.h"

#include "games/common/campaign/ending_text.h"
#include "games/common/supply/picture_words.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <utility>

namespace starspeed::games::common {

core::result<screens::engine_room::assets>
engine_room_parts(const supply::content_source& content) {
    const auto& from = content.engine_room();
    if (!from)
        return core::fail(core::errc::not_found, "there is no engine room");
    screens::engine_room::assets a;
    static_cast<screens::engine_room_layout&>(a) = from->layout;
    const auto load = [&](const std::string& name) {
        return name.empty() ? nullptr : content.picture(name);
    };
    for (auto [picture, name] :
         {std::pair{&a.backdrop, &a.pictures.backdrop}, std::pair{&a.sheet_a, &a.pictures.sheet_a},
          std::pair{&a.sheet_b, &a.pictures.sheet_b}})
        if (!(*picture = load(*name)))
            return core::fail(core::errc::invalid,
                              "the picture '" + *name + "' is not there or cannot be read");
    if (!a.pictures.fans.empty() && !(a.fan_sheet = load(a.pictures.fans)))
        return core::fail(core::errc::invalid,
                          "the picture '" + a.pictures.fans + "' is not there or cannot be read");
    if (!a.backdrop->pal)
        return core::fail(core::errc::invalid,
                          "the backdrop '" + a.pictures.backdrop + "' (pictures/" +
                              a.pictures.backdrop + ".png) is " +
                              supply::not_palette_words(*a.backdrop) +
                              "; the room takes its colours from its backdrop, which must be " +
                              supply::make_palette_words);
    const auto fonts = content.fonts(a.text_font.name);
    if (!fonts)
        return core::fail(core::errc::invalid, "the font '" + a.text_font.name +
                                                   "' cannot be read: " + fonts.error().message);
    if (a.text_font.index < 0 || static_cast<std::size_t>(a.text_font.index) >= fonts->size())
        return core::fail(core::errc::invalid, "the font '" + a.text_font.name + "' has no font " +
                                                   std::to_string(a.text_font.index));
    a.font = (*fonts)[static_cast<std::size_t>(a.text_font.index)];
    a.palette = *a.backdrop->pal;
    return a;
}

core::result<ending_parts> ending_parts_of(const supply::content_source& content) {
    const auto& ending = content.ending();
    if (!ending.layout || ending.picture.empty())
        return core::fail(core::errc::not_found, "there is no ending");
    const auto& layout = *ending.layout;
    ending_parts parts;
    parts.scene = content.animation("ending");
    if (!parts.scene) {
        // (The reader's own words, where the scene is there and bad.)
        const auto fault = content.animation_fault("ending");
        return core::fail(core::errc::invalid,
                          fault.empty() ? "the ending's scene is not there" : fault);
    }
    parts.picture = content.picture(ending.picture);
    if (!parts.picture)
        return core::fail(core::errc::invalid, "the ending's picture '" + ending.picture +
                                                   "' is not there or cannot be read");
    auto fonts = content.fonts(layout.fonts);
    if (!fonts)
        return core::fail(core::errc::invalid, "the ending's fonts '" + layout.fonts +
                                                   "' cannot be read: " + fonts.error().message);
    if (layout.text_font < 0 || layout.title_font < 0 ||
        fonts->size() <= static_cast<std::size_t>(std::max(layout.text_font, layout.title_font)))
        return core::fail(core::errc::invalid,
                          "the ending's fonts '" + layout.fonts + "' are too few for its layout");
    parts.fonts = std::move(*fonts);
    // (The planet is cut from the picture: the cut must lie in it, and so must each outcome's own.)
    if (parts.picture->valid() && parts.picture->format != content::pixel_format::indexed8)
        return core::fail(
            core::errc::invalid,
            "the ending's picture '" + ending.picture + "' (pictures/" + ending.picture +
                ".png) is " + supply::not_palette_words(*parts.picture) +
                "; the ending's planet is cut from a palette picture, which must be " +
                supply::make_palette_words);
    if (!parts.picture->valid())
        return core::fail(core::errc::invalid,
                          "the ending's planet is not cut from inside its picture");
    const auto inside = [&](int x, int y, int width, int height) {
        return x >= 0 && y >= 0 && width >= 0 && height >= 0 && x + width <= parts.picture->width &&
               y + height <= parts.picture->height;
    };
    const auto& cut = layout.planet;
    if (!inside(cut.cut_x, cut.cut_y, cut.width, cut.height))
        return core::fail(core::errc::invalid,
                          "the ending's planet is not cut from inside its picture");
    for (std::size_t o = 0; o < layout.outcomes.size(); ++o)
        if (const auto& own = layout.outcomes[o].cut;
            own && !inside((*own)[0], (*own)[1], (*own)[2], (*own)[3]))
            return core::fail(core::errc::invalid, "the ending's outcome " + std::to_string(o) +
                                                       " is not cut from inside its picture");
    return parts;
}

content::image ending_planet_of(const content::image& picture, const ending_layout& layout,
                                int variant) {
    std::array<int, 4> cut{layout.planet.cut_x, layout.planet.cut_y, layout.planet.width,
                           layout.planet.height};
    // (A variant outside the list is clamped to the list, as the screen's fades are, so that the
    // cut and the fades come from the same outcome.)
    if (!layout.outcomes.empty()) {
        const auto last = static_cast<int>(layout.outcomes.size()) - 1;
        if (const auto& own =
                layout.outcomes[static_cast<std::size_t>(std::clamp(variant, 0, last))].cut)
            cut = *own;
    }
    content::image planet;
    planet.width = cut[2], planet.height = cut[3];
    planet.pixels.resize(static_cast<std::size_t>(planet.width) *
                         static_cast<std::size_t>(planet.height));
    for (int y = 0; y < planet.height; ++y)
        for (int x = 0; x < planet.width; ++x)
            planet.pixels[static_cast<std::size_t>(y * planet.width + x)] =
                picture.pixels[static_cast<std::size_t>((cut[1] + y) * picture.width + cut[0] + x)];
    return planet;
}

} // namespace starspeed::games::common
