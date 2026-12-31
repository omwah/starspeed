#include "games/common/screens/window_backdrop.h"

#include "games/common/ui/colour_places.h"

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
                          render::ink(layout.clear).entry());
    if (!backdrop || layout.over_cockpit())
        return picture;
    const int w = std::min(backdrop->width, picture.width),
              h = std::min(backdrop->height, picture.height);
    for (int y = 0; y < h; ++y)
        std::copy_n(backdrop->pixels.begin() + static_cast<std::ptrdiff_t>(y) * backdrop->width, w,
                    picture.pixels.begin() + static_cast<std::ptrdiff_t>(y) * picture.width);
    return picture;
}

window_places place_window_colours(window_pages_layout& layout, content::palette& palette,
                                   cockpit_panel* panel, const instrument_readings& readings,
                                   const std::shared_ptr<const content::image>& backdrop,
                                   const std::bitset<256>& also, bool planet) {
    window_places placed;
    placed.menu_own = ui::is_own_colour(layout.menu.green);
    placed.page_own = ui::is_own_colour(layout.page.green);
    const auto colours = window_colours(layout);
    if (layout.in_full_colour ||
        std::ranges::none_of(colours, [](const int* c) { return ui::is_own_colour(*c); }))
        return placed;
    ui::colour_places places(palette);
    places.keep(also);
    if (panel && layout.over_cockpit()) {
        // (Its picture, the frames of its dials, and it as it now reads.)
        places.keep(ui::entries_used(window_backdrop(layout, panel, readings, backdrop)));
        places.keep(panel->entries_drawn());
        for (const int entry : panel->written_entries())
            places.leave(entry);
    } else if (backdrop) {
        places.keep(ui::entries_used(*backdrop));
    }
    for (int i = 0; planet && i < 32; ++i)
        places.leave(layout.status.planet_colour + i);
    if (placed.menu_own) {
        for (const int* const colour : colours)
            places.keep(*colour);
        if (const auto alone = places.entry_alone(layout.menu.green))
            layout.menu.green = *alone, placed.menu_alone = true;
    }
    places.place(colours);
    palette = places.palette();
    for (const auto& [entry, colour] : places.placed())
        placed.entries.set(static_cast<std::size_t>(entry));
    return placed;
}

void clear_window(render::renderer& r, const window_pages_layout& layout,
                  const content::image* backdrop) {
    r.clear(0, 0);
    if (layout.over_cockpit() || !render::ink(layout.clear).is_own())
        return;
    r.clear(0, render::ink(layout.clear));
    if (backdrop) // (what the picture leaves clear shows entry 0, as in 256 colours)
        r.fill_rect({}, {0}, {0, 0, backdrop->width, backdrop->height});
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
