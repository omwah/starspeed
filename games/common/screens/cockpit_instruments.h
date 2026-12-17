#pragma once
// The instruments a fight draws over the cockpit: the sight, the bracket on the chosen target, the bar of its
// hull, and the bars that show how much of the ship's systems still works.
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/projection.h"
#include "games/common/flight/radar.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/instruments.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// Whether the sight shows its box: what lies in it is nearer than the guns reach. Against a
/// species fought unseen the box never shows.
bool sight_shows_box(int gap, int range, bool fought_unseen);

/// The sight about (mx, my): four ticks, or with the box shown, the box on every other frame, in
/// `colour`.
void draw_sight(render::renderer& r, const render::view& window, int mx, int my, bool box,
                int frames, std::uint8_t colour = original_cockpit_layout().sight_colour);

/// Where the radar's marks go on the field under the view, a pixel or a line at a time, with the
/// top left corner of the field at (`x0`, `y0`). Where the field (`w` by `h`) is larger than the
/// drawing (`drawn_w` by `drawn_h`; see `cockpit_layout::radar_field_w`), a mark is a block of the
/// pixels it covers (the blocks tile the field) and a line runs between the middles of the blocks
/// of its ends.
class radar_field final : public flight::radar_canvas {
public:
    radar_field(render::renderer& target, int x0, int y0, int drawn_w, int drawn_h, int w, int h);
    void plot(int x, int y, int colour) override;
    void line(int x0, int y0, int x1, int y1, int colour) override;

private:
    bool scaled() const { return drawn_w_ != w_ || drawn_h_ != h_; }
    /// The first column and row of the block of the drawing's column or row `n` (which may lie
    /// outside the drawing: it is clipped to the field as it is unscaled).
    int across(int n) const { return floor_div(n * w_, drawn_w_); }
    int down(int n) const { return floor_div(n * h_, drawn_h_); }
    int middle_across(int n) const { return floor_div((2 * n + 1) * w_, 2 * drawn_w_); }
    int middle_down(int n) const { return floor_div((2 * n + 1) * h_, 2 * drawn_h_); }
    static int floor_div(int a, int b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0))); }
    render::renderer& r_;
    render::view view_;
    int drawn_w_, drawn_h_, w_, h_;
};

/// The target's hull as a bar about the middle of its row: the whole hull in one colour with what
/// is left of it over that.
void draw_hull_bar(
    render::renderer& r, int hull, int damage_taken,
    const cockpit_layout::hull_bar_place& place = original_cockpit_layout().hull_bar);

/// Where the mark on the chosen target goes in a view, in the view's own units from its top left
/// corner (see `cockpit_layout::target_mark`).
struct target_mark_place {
    /// The target's middle is in the view: `x`, `y` is that middle, `half` the distance from it to
    /// each side of the corners and `stroke` how far each arm reaches back from its corner.
    /// Otherwise `x`, `y` is the tip of the arrow, at the view's edge, and (`way_x`, `way_y`) the
    /// way it points, in 1024ths.
    bool in_view = false;
    int x = 0, y = 0, half = 0, stroke = 0;
    int way_x = 0, way_y = 0;
};

/// The mark's place for a target whose own middle is seen at `seen` (`flight::camera_vector`), in
/// a view `width` by `height` with a picture plane `focal` away, whose pixels are square or (as
/// the original games') taller than wide.
///
/// `drawn` is what its mesh covers of the view, from the view's top left corner (see
/// `present::model_painter::extent_of`). The mark's middle is the middle of that, and how large
/// the target is seen is the larger of its half width and half height. Without it (a target that
/// has no mesh) they are the target's own middle and what its `radius`, in units, shows.
///
/// The corners are the style's `padding` outside what is seen, never nearer the middle than
/// `least` and never further than `most`. A target behind the camera, or whose middle is out of
/// the view, has the arrow, which is on the side of the view the target is on; one dead astern, to
/// the right.
target_mark_place place_target_mark(const flight::camera_point& seen, int radius,
                                    const std::optional<present::seen_extent>& drawn, int width,
                                    int height, int focal, bool square_pixels,
                                    const cockpit_layout::target_mark_style& style);

/// The mark at `at`: four corners, or an arrow `arrow` long. Nothing goes outside `window`.
void draw_target_mark(render::renderer& r, const render::view& window, const target_mark_place& at,
                      std::uint8_t colour, int arrow);

/// Where the flight path marker goes in a view, in the view's own units from its top left corner
/// (see `cockpit_layout::flight_path`).
struct flight_path_place {
    /// The point the ship goes toward is in the view: `x`, `y` is that point. Otherwise `x`, `y`
    /// is the point of the arrow, `inset` inside the view's edge, and (`way_x`, `way_y`) the way
    /// it points, in 1024ths.
    bool in_view = false;
    int x = 0, y = 0;
    int way_x = 0, way_y = 0;
};

/// The marker's place for a velocity seen at `going` (`flight::camera_vector` of the velocity), in
/// a view as `place_target_mark` has it. The place is the nearest unit, so that a ship that goes
/// where it points has it on the view's middle. A velocity out of the view, or behind the camera,
/// has the arrow on its side; one within a few degrees of dead astern, at the foot of the view.
flight_path_place place_flight_path(const flight::camera_point& going, int width, int height,
                                    int focal, bool square_pixels, int inset);

/// The marker at `at`: the ring, its wings and fin, or two open chevrons. Lines of one unit, as
/// the sight's. Nothing goes outside `window`.
void draw_flight_path(render::renderer& r, const render::view& window, const flight_path_place& at,
                      const cockpit_layout::flight_path_style& style);

/// The bracket on the chosen target, which lies (dx, dy, dz) from a viewer turned so, on a view
/// with its centre at (cx, cy). `square_pixels` as for `flight::project_point`.
void draw_bracket(render::renderer& r, const render::view& window, const content::image& bracket,
                  const flight::flight_math& math, std::uint16_t heading, std::uint16_t pitch,
                  std::uint16_t roll, std::int16_t dx, std::int16_t dy, std::int16_t dz, int cx,
                  int cy, int focal = 256, bool square_pixels = false);

/// `draw_bracket` for a target of any distance (offsets of 32 bits, no cap).
void draw_bracket_wide(render::renderer& r, const render::view& window,
                       const content::image& bracket, const flight::flight_math& math,
                       std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll,
                       std::int32_t dx, std::int32_t dy, std::int32_t dz, int cx, int cy,
                       int focal = 256, bool square_pixels = false);

/// `draw_bracket_wide` through a camera that is given (a view out of a window): a target behind
/// the camera has no bracket.
void draw_bracket_wide(render::renderer& r, const render::view& window,
                       const content::image& bracket, const flight::matrix& camera, std::int32_t dx,
                       std::int32_t dy, std::int32_t dz, int cx, int cy, int focal = 256,
                       bool square_pixels = false);

/// The part of one of the five bars that goes dark.
struct dark_bar {
    int x = 0, y = 0, w = 0, h = 0;
    bool operator==(const dark_bar&) const = default;
};
/// What of the bars along the panel is dark: each shows how much of its group of the ship's systems works (two
/// stand upright, three lie across). `table` is the original's: five bars' places, sizes and full counts.
std::vector<dark_bar> dark_bars(const std::array<std::uint8_t, 29>& table, const combat::ship_systems& ship);
/// The same for a ship of any shape: bar `i` is dark by the share of the working total the ship
/// says it shows (see `ship_model::gauge_total`) that is missing from the bar's full count.
std::vector<dark_bar> dark_bars(const std::array<std::uint8_t, 29>& table,
                                const combat::ship_model& ship);

/// What each bar of `layout` (its first `bar_count`) reads of `ship` and of the tank (`fuel`, 500
/// when it is full): the readings the bar's `source` names, none for a source the ship does not
/// have.
std::vector<int> bar_readings(const cockpit_layout& layout, const combat::ship_model& ship,
                              int fuel, int speed = 0, int days = 0, int thrust_use = 0);
/// The same, put into `out` (which is cleared first): a caller that asks every frame keeps one
/// vector and does not allocate each time.
void bar_readings(const cockpit_layout& layout, const combat::ship_model& ship, int fuel,
                  std::vector<int>& out, int speed = 0, int days = 0, int thrust_use = 0);
/// What is laid over each bar of `layout` that says so (`cockpit_bar::over_full`), put into `out`:
/// what the ship turns aside over and above that shield, in percent; 0 for every other bar.
void bar_overs(const cockpit_layout& layout, const combat::ship_model& ship, std::vector<int>& out);

/// How many sockets of the ship hold a working part of the item with this id (0 for a ship that
/// is not declared, or an id it has not).
int working_parts_of(const combat::ship_model& ship, std::string_view item);

/// What each dial of `layout` (its first `dial_count`) shows: a compass works when the item it
/// names is fitted and working (any, for one that names none) and shows `compass`; a gauge reads
/// its source of `ship`, the tank (`fuel`), `speed`, the clock's day and the thrusters' use. A
/// gauge that names an item works as a compass does (an empty seat while it is not fitted and
/// working), and its lamp is lit while the clock gives a warning.
std::vector<cockpit_compositor::dial_state>
dial_states(const cockpit_layout& layout, const combat::ship_model* ship, int fuel, int speed,
            const compass_reading& compass, const clock_reading& clock = {}, int thrust_use = 0);

/// The words on the plate of a gauge for the reading it shows: its `format` with "{}" put for
/// the reading (clamped to 0 up to `full`) and "{full}" for `full`. Empty for a plate with no
/// format.
std::string gauge_plate_words(const cockpit_dial& dial, int reading);

/// The name of the system a hit took, put up under the bars of the missile's panel: centred, in two colours a
/// pixel apart.
void draw_system_name(
    render::renderer& r, const render::view& window, const content::font& font,
    std::string_view name,
    const cockpit_layout::missile_place& place = original_cockpit_layout().missile);

} // namespace starspeed::games::screens
