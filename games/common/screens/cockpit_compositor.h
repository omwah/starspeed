#pragma once
// How the cockpit's picture is put together, byte by byte, from the panel, its instruments, the
// view's stars, the missile's panel and the bay's doors, at the places a `cockpit_layout` gives;
// and how it is shown.

#include "content/content.h"
#include "games/common/flight/sky.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/cockpit_view.h"
#include "games/common/screens/instruments.h"
#include "render/frame.h"
#include "render/renderer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// Puts the pack's own colours of `layout` in their entries.
void show_own_colours(render::renderer& r, const cockpit_layout& layout);

/// The cockpit's picture: palette indices over the whole of the layout's space (over the plain
/// view only, for a fight without a cockpit picture), with what each part of the cockpit puts in
/// it. Shown on any renderer by `show`, a block of pixels to a unit where the renderer has more.
class cockpit_compositor {
public:
    /// `cockpit` says whether there is a cockpit picture (otherwise the picture is the plain
    /// view's rows only).
    explicit cockpit_compositor(const cockpit_layout& layout, bool cockpit = true);

    const cockpit_layout& layout() const { return layout_; }
    int width() const { return layout_.space.width; }
    int height() const { return height_; }
    /// The bytes, `width()` to a row.
    std::vector<std::uint8_t>& picture() { return picture_; }
    const std::vector<std::uint8_t>& picture() const { return picture_; }
    /// Whether (x, y) is in the picture.
    bool holds(int x, int y) const { return x >= 0 && x < width() && y >= 0 && y < height_; }
    /// The byte of (x, y).
    std::uint8_t& at(int x, int y) {
        return picture_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width()) +
                        static_cast<std::size_t>(x)];
    }

    /// The colours of a panel light: not fitted, fitted but not working, working, and hit.
    using light_colours = std::array<std::uint8_t, 4>;
    /// What the instruments of the panel show.
    struct panel_readings {
        int gun_wait = 0; ///< what the gun has still to wait
        int missiles = 0; ///< carried
        int speed = 0;    ///< as the slider shows it (0 to `speed_range`)
        int fuel = 500;   ///< 500 a full tank
        /// The delay of the shot the wait is the rest of (0: not told); a layout with a
        /// `meter_full` drains the meter in proportion to it.
        int gun_delay = 0;
        /// What a slider with `true_speed` shows in place of `speed` (none: `speed`).
        std::optional<true_speed_reading> true_speed{};
        /// Where a slider with `throttle_tick` puts its tick (none: no tick).
        std::optional<throttle_reading> throttle{};
    };
    /// The speed at the top of the slider's column where a layout does not say (`slider.full`).
    static constexpr int speed_range = 64;
    /// The tank's fill when full.
    static constexpr int full_tank = 500;

    /// The panel (`panel`, the cockpit picture with its lights painted) with the view cleared,
    /// the gun's meter, the crosses, the slider and fuel gauge (cut from `cockpit`), and the
    /// hull bar's row and the message bar cleared.
    ///
    /// Where `full` is a cockpit in full colour alone (`cockpit_view::alone`) nothing is found by
    /// its colour number: the slider and the fuel gauge are pieces of that picture (laid on
    /// `full`), the dark rows of the meter and the cells of the crosses, 3 by 4 units each, are
    /// filled, and what is cleared in a palette picture shows the picture.
    void compose_panel(std::span<const std::uint8_t> panel, const content::image& cockpit,
                       const panel_readings& readings, const light_colours& lights,
                       cockpit_view* full = nullptr);
    /// The plain view, all black.
    void clear();

    /// Paints a light of `panel` (a picture of the layout's size): each pixel of `rect` that is
    /// `from` becomes `to`.
    void paint_light(std::span<std::uint8_t> panel, int x, int y, int w, int h, std::uint8_t from,
                     std::uint8_t to) const;

    /// Paints a light of `panel` by filling its whole place with `colour` (a layout whose lights
    /// are `fill`ed has no cells of an unlit colour in its picture to paint over).
    void fill_light(std::span<std::uint8_t> panel, int x, int y, int w, int h,
                    std::uint8_t colour) const;

    /// The layout's bars drawn on the picture, each as full as its reading (one for each of
    /// `layout().bar_count`; a missing one reads nothing) says: its back colour and frame, then
    /// the part of its length that the reading is of its full one. Over that, a bar with an
    /// `over_full` shows in its `over_colour` the part of its length that its entry of `overs` is
    /// of it (nothing for 0 or a missing one).
    void draw_bars(std::span<const int> readings, std::span<const int> overs = {});

    /// The layout's indicator lamps drawn on the picture (one for each of
    /// `layout().indicator_count`): each its `on` colour where its reading is not 0, its `off`
    /// colour where it is (or is missing).
    void draw_indicators(std::span<const int> readings);

    /// What a dial shows (see `cockpit_dial`): for a compass, whether its part works and a place
    /// is chosen, where the place lies and whether the nose is on it; for a gauge, its reading.
    struct dial_state {
        bool fitted = true, chosen = false, in_sight = false;
        int bearing = 0, elevation = 0, reading = 0;
    };
    /// The layout's dials drawn on the picture (one for each of `layout().dial_count`; a missing
    /// one is not drawn), each from its own sheet in `sheets` (a missing or small one draws what
    /// there is of its frames). A compass lays, entry 0 clear: its seat (the frame `socket`, the
    /// dim face where it has none) when the part is not fitted and working; the dim face and the
    /// needle at rest when no place is chosen; otherwise the lit face, the bead, the needle that
    /// is `((bearing + half a frame) / a frame) % needles` frames round and the lamp if the nose
    /// is on the place. Its plate, where it has one, is lit when a place is chosen. A gauge lays
    /// its face and the needle frame that its reading is of its full one, from 0 to the last,
    /// then its lamp (`in_sight`) and its lit plate; one that names an item lays its seat and a
    /// dark plate instead while the part is not fitted and working. A sheet in full colour has its
    /// frames laid on `full` instead (null: it is left out).
    void draw_dials(std::span<const std::shared_ptr<const content::image>> sheets,
                    std::span<const dial_state> states, cockpit_view* full = nullptr);

    /// The stars in `window`, each pushed one as the line of its push; `percent` of the line is
    /// drawn (all of it by default, as the original games do; at 0 each is a point where the push
    /// ended).
    void streaking_stars(const flight::starfield& stars, int left, int top, int width, int height,
                         int percent = 100);
    /// The stars of a sky in the view `left`, `top`, `width`, `height` (`marks` are from its
    /// middle), each in the entry of `colours` for its brightness; a plus is a cross with arms of
    /// the next dimmer entry. With `drawn_out` above 0 (in hundredths of a per cent) each is a line
    /// from that much of the way to the middle out to where it is. (`from_x`, `from_y` move that
    /// middle, from the view's own, to the point the streaks run away from.)
    void sky_stars(std::span<const flight::sky::mark> marks, std::span<const std::uint8_t> colours,
                   int left, int top, int width, int height, int drawn_out = 0, int from_x = 0,
                   int from_y = 0);
    /// The specks of dust in the same view, each a point or the line of its trail, in the entry of
    /// `colours` for its distance.
    void dust_specks(std::span<const flight::dust::speck> specks,
                     std::span<const std::uint8_t> colours, int left, int top, int width,
                     int height);
    /// The stars as points over the top `view_h` rows of the whole width.
    void points(const flight::starfield& stars, int view_h);

    /// The missile's panel (`panel`; the turret's view has none and is all black) with the
    /// view's rows and the radar's field cleared.
    /// `place` is where the craft's own places are (null: the layout's `missile`). `alone`: the
    /// panel is in full colour alone, and is seen in the radar's field too.
    void start_missile_panel(std::span<const std::uint8_t> panel, bool turret,
                             const cockpit_layout::missile_place* place = nullptr,
                             bool alone = false);
    /// What the craft flown reads on the missile's panel: the systems' bars gone dark, and its
    /// hull, speed and charge as pieces of `picture` risen by each. Over a panel in full colour
    /// alone, `full`, the bars are darkened and the pieces are its own.
    struct craft_readings {
        int hull_rise = 0, speed_rise = 0, charge_rise = 0;
    };
    struct dark_place {
        int x = 0, y = 0, w = 0, h = 0;
    };
    void missile_gauges(const content::image& picture, std::span<const dark_place> dark,
                        const craft_readings& craft,
                        const cockpit_layout::missile_place* place = nullptr,
                        cockpit_view* full = nullptr);

    /// The bay's doors `tick` ticks after they appear.
    void doors(const content::image& doors, int tick);

    /// The world's brushes for a GPU: from `begin_world` to `end_world` the stars of the sky and
    /// the dust drawn in the view `left`, `top`, `width`, `height` are drawn on the picture as
    /// ever and also told as strokes at their finer places (`render::world_brushes`). `show` then
    /// shows the units of the view that hold what the brushes left (or what was there before
    /// them, where they left it) as they were before the brushes, and gives the renderer the
    /// brushes to keep (`render::renderer::keep_world`); a unit drawn on after them is shown as it
    /// is. Begun only where the renderer keeps brushes; nothing else changes.
    void begin_world(int left, int top, int width, int height);
    void end_world();
    /// Whether brushes are being told as strokes (between `begin_world` and `end_world`).
    bool world_on() const { return world_ == world_state::drawing; }

    /// Puts the picture on `r` at the top left (with the world's brushes, as `begin_world` says),
    /// over the cockpit's picture in full colour, `under`, where there is one.
    void show(render::renderer& r, cockpit_view* under = nullptr);
    /// The whole screen read from `pixels` further on, as a run of memory: the end of a row is the
    /// start of the next, and the last row runs out into black.
    static void shake(render::renderer& r, const core::layout_space& space, int pixels);
    /// The whole screen moved by (`dx`, `dy`) pixels, either way and on both axes: what is
    /// pushed off one edge is lost and the strip that is left open on the other is black. Only
    /// the wide world's blows use it; the original games' shake is `shake`.
    static void shake2d(render::renderer& r, const core::layout_space& space, int dx, int dy);
    /// Where a blow's shake moves the picture `step` frames after the blow, at `size` pixels: to
    /// and fro on each axis, the two with different beats so that it does not run along one line
    /// (`sign_x` and `sign_y` turn each axis's way). Nothing in it is random.
    static std::pair<int, int> shake_offset(int step, int size, int sign_x, int sign_y);

private:
    void put(const content::image& from, int cut_x, int cut_y, int w, int h, int x, int y,
             int max_y);
    void swap(int x, int y, int w, int h, std::uint8_t from, std::uint8_t to);
    void fill(int x, int y, int w, int h, std::uint8_t colour);

    /// Copies the view's units of the picture into `to`.
    void copy_world(std::vector<std::uint8_t>& to) const;
    /// A stroke of the world's brushes, (`x0`, `y0`) to (`x1`, `y1`) in 256ths of a unit of the
    /// layout's space (the units' corners), in `colour`.
    void stroke(std::int64_t x0, std::int64_t y0, std::int64_t x1, std::int64_t y1,
                std::uint8_t colour);
    /// The farthest a finer place may be from the whole one (256ths of a unit) and be taken.
    static constexpr std::int32_t most_fine_offset = 8 * 256;
    /// `offset` where it is no farther than that, else 0.
    static std::int64_t fine_offset(std::int32_t offset);

    cockpit_layout layout_;
    int height_ = 0;
    std::vector<std::uint8_t> picture_;

    enum class world_state : std::uint8_t { none, drawing, drawn };
    world_state world_ = world_state::none;
    render::world_brushes brushes_;
    render::rect world_clip_{};                ///< the view the strokes are cut to
    std::vector<std::uint8_t> before_, after_; ///< the view's units before and after the brushes
    content::image shown_;                     ///< the picture as shown (kept from frame to frame)
};

} // namespace starspeed::games::screens
