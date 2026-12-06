#pragma once
// The instruments a fight draws over the cockpit: the sight, the bracket on the chosen target, the bar of its
// hull, and the bars that show how much of the ship's systems still works.
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/flight/flight_math.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/instruments.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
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

/// The target's hull as a bar about the middle of its row: the whole hull in one colour with what
/// is left of it over that.
void draw_hull_bar(
    render::renderer& r, int hull, int damage_taken,
    const cockpit_layout::hull_bar_place& place = original_cockpit_layout().hull_bar);

/// The bracket on the chosen target, which lies (dx, dy, dz) from a viewer turned so, on a view with its
/// centre at (cx, cy).
void draw_bracket(render::renderer& r, const render::view& window, const content::image& bracket,
                  const flight::flight_math& math, std::uint16_t heading, std::uint16_t pitch,
                  std::uint16_t roll, std::int16_t dx, std::int16_t dy, std::int16_t dz, int cx,
                  int cy, int focal = 256);

/// `draw_bracket` for a target of any distance (offsets of 32 bits, no cap).
void draw_bracket_wide(render::renderer& r, const render::view& window,
                       const content::image& bracket, const flight::flight_math& math,
                       std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll,
                       std::int32_t dx, std::int32_t dy, std::int32_t dz, int cx, int cy,
                       int focal = 256);

/// `draw_bracket_wide` through a camera that is given (a view out of a window): a target behind
/// the camera has no bracket.
void draw_bracket_wide(render::renderer& r, const render::view& window,
                       const content::image& bracket, const flight::matrix& camera, std::int32_t dx,
                       std::int32_t dy, std::int32_t dz, int cx, int cy, int focal = 256);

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
