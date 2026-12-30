#include "games/common/screens/window_backdrop.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace starspeed::games::screens {

content::image window_backdrop(const window_pages_layout& layout, cockpit_panel* panel,
                               const instrument_readings& readings,
                               const std::shared_ptr<const content::image>& backdrop) {
    content::image picture;
    if (panel && layout.over_cockpit()) {
        picture.width = panel->space().width, picture.height = panel->space().height;
        picture.pixels = panel->compose(readings);
        return picture;
    }
    picture.width = layout.space.width, picture.height = layout.space.height;
    picture.pixels.assign(static_cast<std::size_t>(picture.width) *
                              static_cast<std::size_t>(picture.height),
                          static_cast<std::uint8_t>(layout.clear));
    if (!backdrop || layout.over_cockpit())
        return picture;
    const int w = std::min(backdrop->width, picture.width),
              h = std::min(backdrop->height, picture.height);
    for (int y = 0; y < h; ++y)
        std::copy_n(backdrop->pixels.begin() + static_cast<std::ptrdiff_t>(y) * backdrop->width, w,
                    picture.pixels.begin() + static_cast<std::ptrdiff_t>(y) * picture.width);
    return picture;
}

void draw_window_backdrop(render::renderer& r, const content::image& picture,
                          cockpit_panel* panel) {
    if (panel)
        panel->show(r, picture);
    else
        r.draw_sprite({}, 0, 0, picture);
}

void draw_full_colour_view(render::renderer& r, const core::layout_space& space,
                           const content::image* view) {
    if (view && view->format == content::pixel_format::rgba8 && r.draws_full_colour())
        r.draw_sprite_scaled({}, 0, 0, space.width, space.height, *view);
}

std::unique_ptr<cockpit_panel> window_panel(const window_pages_layout& layout,
                                            const cockpit_panel::assets& cockpit,
                                            const content::palette& palette,
                                            const instrument_readings& readings) {
    if (!layout.over_cockpit() || !cockpit.picture)
        return nullptr;
    auto panel = std::make_unique<cockpit_panel>(cockpit, palette);
    if (readings.model)
        panel->refresh_lights(*readings.model);
    return panel;
}

} // namespace starspeed::games::screens
