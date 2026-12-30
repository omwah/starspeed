#include "games/common/campaign/screen_parts.h"

#include "core/words.h"
#include "games/common/campaign/ending_text.h"
#include "games/common/screens/page_draw.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <utility>

namespace starspeed::games::common {

core::result<screens::engine_room::assets> engine_room_parts(const supply::content_source& content,
                                                             bool full_colour) {
    const auto& from = content.engine_room();
    if (!from)
        return core::fail(core::errc::not_found, core::tr("screen_parts.there_no_engine_room"));
    screens::engine_room::assets a;
    static_cast<screens::engine_room_layout&>(a) = from->layout;
    // (Colours that cannot be read have stopped the game already.)
    const auto game = content.game_colours();
    const auto colours = game && *game ? **game : content::palette{};
    const auto load = [&](const std::string& name) {
        auto read = name.empty() ? nullptr : content.picture(name);
        if (read && !full_colour && read->format == content::pixel_format::rgba8)
            read = std::make_shared<const content::image>(
                screens::entries_nearest(*read, colours, {}));
        return read;
    };
    for (auto [picture, name] :
         {std::pair{&a.sheet_a, &a.pictures.sheet_a}, std::pair{&a.sheet_b, &a.pictures.sheet_b}})
        if (!(*picture = load(*name)))
            return core::fail(core::errc::invalid,
                              core::tr("screen_parts.picture_not_there_cannot_read", {*name}));
    // (A backdrop in full colour is as large as the rest of the page, right and down of its place.)
    auto laid = screens::lay_picture(
        content.picture(a.pictures.backdrop),
        {a.space.width - a.backdrop_at.x, a.space.height - a.backdrop_at.y, a.space.shape}, colours,
        full_colour);
    if (!laid.entries)
        return core::fail(
            core::errc::invalid,
            core::tr("screen_parts.picture_not_there_cannot_read", {a.pictures.backdrop}));
    a.backdrop = std::move(laid.entries);
    if (!a.pictures.fans.empty() && !(a.fan_sheet = load(a.pictures.fans)))
        return core::fail(
            core::errc::invalid,
            core::tr("screen_parts.picture_not_there_cannot_read", {a.pictures.fans}));
    a.view = laid.full                        ? std::move(laid.full)
             : a.pictures.full_colour.empty() ? nullptr // (then the backdrop is seen)
                                              : content.picture(a.pictures.full_colour);
    if (!a.backdrop->pal)
        return core::fail(
            core::errc::invalid,
            core::tr("screen_parts.backdrop_pictures_png_room_takes", {a.pictures.backdrop}));
    const auto fonts = content.fonts(a.text_font.name);
    if (!fonts)
        return core::fail(core::errc::invalid, core::tr("screen_parts.font_cannot_read",
                                                        {a.text_font.name, fonts.error().message}));
    if (a.text_font.index < 0 || static_cast<std::size_t>(a.text_font.index) >= fonts->size())
        return core::fail(core::errc::invalid,
                          core::tr("screen_parts.font_has_no_font",
                                   {a.text_font.name, std::to_string(a.text_font.index)}));
    a.font = (*fonts)[static_cast<std::size_t>(a.text_font.index)];
    a.palette = *a.backdrop->pal;
    return a;
}

core::result<ending_parts> ending_parts_of(const supply::content_source& content) {
    const auto& ending = content.ending();
    if (!ending.layout || ending.picture.empty())
        return core::fail(core::errc::not_found, core::tr("screen_parts.there_no_ending"));
    const auto& layout = *ending.layout;
    ending_parts parts;
    parts.scene = content.ending_scene("ending");
    if (!parts.scene) {
        // (The reader's own words, where the scene is there and bad.)
        const auto fault = content.ending_scene_fault("ending");
        return core::fail(core::errc::invalid,
                          fault.empty() ? core::tr("screen_parts.endings_scene_not_there") : fault);
    }
    parts.picture = content.picture(ending.picture);
    if (!parts.picture)
        return core::fail(
            core::errc::invalid,
            core::tr("screen_parts.endings_picture_not_there_cannot", {ending.picture}));
    auto fonts = content.fonts(layout.fonts);
    if (!fonts)
        return core::fail(core::errc::invalid, core::tr("screen_parts.endings_fonts_cannot_read",
                                                        {layout.fonts, fonts.error().message}));
    if (layout.text_font < 0 || layout.title_font < 0 ||
        fonts->size() <= static_cast<std::size_t>(std::max(layout.text_font, layout.title_font)))
        return core::fail(core::errc::invalid,
                          core::tr("screen_parts.endings_fonts_too_few_layout", {layout.fonts}));
    parts.fonts = std::move(*fonts);
    // (The planet is cut from the picture: the cut must lie in it, and so must each outcome's own.)
    if (!parts.picture->valid())
        return core::fail(core::errc::invalid,
                          core::tr("screen_parts.endings_planet_not_cut_from"));
    const auto inside = [&](int x, int y, int width, int height) {
        return x >= 0 && y >= 0 && width >= 0 && height >= 0 && x + width <= parts.picture->width &&
               y + height <= parts.picture->height;
    };
    const auto& cut = layout.planet;
    if (!inside(cut.cut_x, cut.cut_y, cut.width, cut.height))
        return core::fail(core::errc::invalid,
                          core::tr("screen_parts.endings_planet_not_cut_from"));
    for (std::size_t o = 0; o < layout.outcomes.size(); ++o)
        if (const auto& own = layout.outcomes[o].cut;
            own && !inside((*own)[0], (*own)[1], (*own)[2], (*own)[3]))
            return core::fail(
                core::errc::invalid,
                core::tr("screen_parts.endings_outcome_not_cut_from", {std::to_string(o)}));
    if (parts.picture->format == content::pixel_format::rgba8) {
        auto colours = content.game_colours();
        if (!colours)
            return std::unexpected(colours.error());
        parts.colours = colours->value_or(content::palette{});
    }
    if (ending.glow.empty())
        return parts;
    parts.glow = content.picture(ending.glow);
    if (!parts.glow || !parts.glow->valid())
        return core::fail(core::errc::invalid,
                          core::tr("screen_parts.endings_glow_cannot_read", {ending.glow}));
    if (parts.glow->format != content::pixel_format::rgba8)
        return core::fail(core::errc::invalid,
                          core::tr("screen_parts.endings_glow_not_full_colour", {ending.glow}));
    if (parts.glow->width != parts.picture->width || parts.glow->height != parts.picture->height)
        return core::fail(core::errc::invalid,
                          core::tr("screen_parts.endings_glow_size",
                                   {ending.glow, std::to_string(parts.glow->width),
                                    std::to_string(parts.glow->height), ending.picture,
                                    std::to_string(parts.picture->width),
                                    std::to_string(parts.picture->height)}));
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
    planet.format = picture.format;
    const auto bytes = static_cast<std::size_t>(picture.bytes_per_pixel());
    const auto row = static_cast<std::size_t>(planet.width) * bytes;
    planet.pixels.resize(row * static_cast<std::size_t>(planet.height));
    for (int y = 0; y < planet.height; ++y)
        std::copy_n(&picture.pixels[(static_cast<std::size_t>(cut[1] + y) *
                                         static_cast<std::size_t>(picture.width) +
                                     static_cast<std::size_t>(cut[0])) *
                                    bytes],
                    row, &planet.pixels[static_cast<std::size_t>(y) * row]);
    return planet;
}

} // namespace starspeed::games::common
