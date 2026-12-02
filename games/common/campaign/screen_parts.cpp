#include "games/common/campaign/screen_parts.h"

#include "games/common/campaign/ending_text.h"

#include <algorithm>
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
    if (!a.backdrop->pal)
        return core::fail(core::errc::invalid,
                          "the backdrop '" + a.pictures.backdrop + "' has no colours of its own");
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
    if (ending.words.size() < ending_words::program_count)
        return core::fail(core::errc::invalid, "the ending has fewer than " +
                                                   std::to_string(ending_words::program_count) +
                                                   " words");
    const auto& layout = *ending.layout;
    ending_parts parts;
    parts.scene = content.animation("ending");
    if (!parts.scene)
        return core::fail(core::errc::invalid, "the ending's scene is not there");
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
    // (The planet is cut from the picture: the cut must lie in it.)
    const auto& cut = layout.planet;
    if (cut.cut_x < 0 || cut.cut_y < 0 || cut.width < 0 || cut.height < 0 ||
        cut.cut_x + cut.width > parts.picture->width ||
        cut.cut_y + cut.height > parts.picture->height || !parts.picture->valid() ||
        parts.picture->format != content::pixel_format::indexed8)
        return core::fail(core::errc::invalid,
                          "the ending's planet is not cut from inside its picture");
    return parts;
}

} // namespace starspeed::games::common
