#pragma once

#include "games/common/flight/attitude.h"
#include "games/common/flight/flight_math.h"
#include "games/common/screens/chart_layout.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

namespace starspeed::games::screens::chart {

/// Where a point of the cluster lies on the chart's view: `visible` is false for a point at or
/// behind the eye (x and y are then -1000).
struct point {
    int x = -1000, y = -1000;
    bool visible = false;
};

/// The turn of the chart: three angles (a full turn is 65536), and how far the eye is pulled back.
struct camera {
    std::uint16_t yaw = 0, pitch = 0, roll = 0;
    std::int16_t zoom = 0; ///< the eye's depth: negative pulls the cluster away from it
};

/// Projects the system at (x, y, z) through `m` (the matrix of the camera's angles) with the eye
/// `zoom` back, onto a view whose middle is (centre_x, centre_y).
point project(const flight::matrix& m, int zoom, int x, int y, int z, int centre_x, int centre_y);

/// The 32 colours a star of the given kind (0..6) shades its sphere with, as the six-bit values
/// the palette takes: gradients from one colour to the next.
std::array<std::array<std::uint8_t, 3>, 32> old_star_colours(int kind);

/// The 32 colours a star of the look shades its sphere with, as the six-bit values the palette
/// takes: a gradient from one colour to the other, or two of 16 by way of the middle one.
std::array<std::array<std::uint8_t, 3>, 32> star_colours(const chart_layout::star_look& look);

/// The 32 colours the game's gradient routine makes from one colour (0..255 a channel) to another,
/// as six-bit values (the status page's planet is 0x60..0x7F: from (0, 0x48, 0) to (0xFA, 0xFF, 0xFF)).
std::array<std::array<std::uint8_t, 3>, 32> gradient_colours(std::array<std::uint8_t, 3> from,
                                                            std::array<std::uint8_t, 3> to);

/// Where the light that falls on the chart's spheres comes from (an angle, 65536 to a turn).
inline constexpr std::uint16_t sphere_light = 0x5E00;

/// How a sphere is shaded: a light from the left that has turned `angle` round, over a palette
/// range that starts at `base` (32 colours, counted up with the light). A sphere given an `upper`
/// range is shaded from both: it turns to `upper` as the shade passes the middle, and back to
/// `base` as it falls below it.
class sphere_shader {
public:
    sphere_shader(const flight::flight_math& math, std::uint16_t angle, int radius, int base,
                  std::optional<int> upper = std::nullopt);
    /// The colour of the point (px, py) from the sphere's middle.
    int colour(int px, int py);
    /// A random number that is added to the shade (the status page's sphere is dithered).
    void set_dither(std::function<int()> random) { dither_ = std::move(random); }

private:
    int radius_;
    int base_;
    int lower_;
    std::optional<int> upper_;
    std::int32_t sin_, cos_;
    std::function<int()> dither_;
};

/// Draws a lit sphere of `radius` with its middle at (cx, cy) in `view` (shaded as
/// `sphere_shader` says).
void draw_sphere(render::renderer& r, const render::view& view, int cx, int cy, int radius,
                 const flight::flight_math& math, std::uint16_t angle, int base,
                 std::function<int()> dither = nullptr, std::optional<int> upper = std::nullopt);

/// The sphere as drawn before its shades' second range was given (a range at 0x50 turns to 0x80).
void old_draw_sphere(render::renderer& r, const render::view& view, int cx, int cy, int radius,
                     const flight::flight_math& math, std::uint16_t angle, int base);

} // namespace starspeed::games::screens::chart
