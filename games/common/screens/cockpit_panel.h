#pragma once

#include "content/content.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/cockpit_parts.h"
#include "games/common/screens/cockpit_view.h"
#include "games/common/screens/instruments.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace starspeed::games::screens {

/// The cockpit as the ship's instruments show it when nothing is being flown: the picture, the
/// lights on its panels for what is fitted and working, the gun's meter, the missiles carried, the
/// fuel gauge and the red glow and blinking colours that run along the panels.
class cockpit_panel {
public:
    static constexpr int width = 320, height = 200;
    /// The view's window in the picture.
    static constexpr int window_x = 0x20, window_y = 1, window_w = 256, window_h = 106;
    /// The bar under the view that lines are put up in.
    static constexpr int message_x = 74, message_y = 109, message_w = 174;
    /// The speed at the top of the speed slider's column: the most that any fitting of the engines gives.
    static constexpr int speed_range = 64;

    struct assets {
        std::shared_ptr<const content::image> picture;
        /// The same in full colour, seen where nothing live is drawn (null: none).
        std::shared_ptr<cockpit_picture> view;
        std::vector<light_rect> lights;
        std::array<std::uint16_t, 6> glow_shades{163, 163, 164, 165, 165, 164};
        std::array<std::uint8_t, 4> light_colours{73, 168, 174, 13};
        /// The sheet of each of the layout's dials (see `cockpit_dial`), in their order.
        std::vector<std::shared_ptr<const content::image>> dial_sheets;
        /// The picture of each of the layout's glows (see `cockpit_glow`), in their order.
        std::vector<std::shared_ptr<const content::image>> glow_pictures;
        flight::palette_blink::tables blink_tables;
        /// Where the panel's instruments are (the picture is the layout's space).
        cockpit_layout layout = original_cockpit_layout();
    };
    /// `palette` is what the screen is shown with: the glow's five entries are taken from it. A
    /// picture of another size than the layout's space is refused: the panel is then all black.
    cockpit_panel(assets a, const content::palette& palette);

    /// Whether `picture` can be the panel of `layout`: it is the layout's space in size.
    static bool fits(const content::image& picture, const cockpit_layout& layout) {
        return picture.width == layout.space.width && picture.height == layout.space.height &&
               picture.pixels.size() == static_cast<std::size_t>(layout.space.width) *
                                            static_cast<std::size_t>(layout.space.height);
    }
    /// The space the panel's picture fills (its layout's).
    const core::layout_space& space() const { return assets_.layout.space; }

    /// One tick of the game's clock: the blinking colours move on.
    void tick() { blink_.step(); }
    /// One frame of the game's loop: the glow moves along.
    void frame() { glow_.step(); }
    /// Paints the panels' lights as the ship shows them (see `ship_model::light_at`).
    void refresh_lights(const combat::ship_model& ship);

    /// The picture with the lights as last refreshed and the meter, the missiles and the gauges as
    /// `readings` has them, the view and the bar under it cleared.
    const std::vector<std::uint8_t>& compose(const instrument_readings& readings);

    /// What a picture composed by a script (a 3D scene's cockpit) shows in place of the ship's:
    /// the bars of its hull and of its shields at so many per cent of their full readings (none:
    /// as the ship has them), and the layout's lamps (none: not drawn; one missing is dark).
    struct shown_instead {
        std::optional<int> hull, shield_front, shield_back;
        std::optional<std::vector<int>> lamps;
        /// What a bar or a gauge of `from` whose full reading is `full` reads: `otherwise` where
        /// nothing is shown in its place.
        int reading(bar_source from, int full, int otherwise) const;
    };
    /// `compose`, with what `instead` says.
    const std::vector<std::uint8_t>& compose(const instrument_readings& readings,
                                             const shown_instead& instead);
    /// The layout it is drawn with.
    const cockpit_layout& layout() const { return assets_.layout; }
    /// The dials' sheets.
    const std::vector<std::shared_ptr<const content::image>>& dial_sheets() const {
        return assets_.dial_sheets;
    }
    /// Sets the glow's and the blinking colours in the renderer's palette.
    void apply_colours(render::renderer& r) const;

    /// Draws `picture`, the panel as composed (and what a page has drawn on it), at (`x`, `y`),
    /// over the panel's picture in full colour where there is one.
    void show(render::renderer& r, const content::image& picture, int x = 0, int y = 0);
    /// The panel's picture in full colour.
    cockpit_view& view() { return view_; }

    /// The palette entries `apply_colours` may write: the glow and the blinking lamps.
    std::vector<int> written_entries() const;
    /// The entries its picture, its dials' sheets and its lights are drawn in, however it reads.
    std::bitset<256> entries_drawn() const;

private:
    assets assets_;
    std::vector<std::uint8_t> panel_, light_now_;
    cockpit_compositor compositor_;
    cockpit_view view_;
    content::image shown_; ///< what `show` draws over the view (kept from frame to frame)
    flight::palette_cycle glow_;
    flight::palette_blink blink_;
};

} // namespace starspeed::games::screens
