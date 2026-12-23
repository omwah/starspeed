#pragma once

#include "games/common/screens/fight_view_shapes.h"
#include "games/wide/combat/wide_fight.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

/// What is seen of a wide fight, as `fight_view.h` says it of the original games': places that do
/// not wrap, drawn with the wide projection. The shapes drawn over the view (`beam_shape`) and
/// `fill_shape` are the same.
namespace starspeed::games::screens {

/// One thing in view from the eye of a wide fight, in the order it is drawn.
struct seen_wide {
    /// What it is drawn as: `seen_object::as`, or a body of scenery (a mesh at a size of its own).
    seen_object::as how = seen_object::as::ship;
    bool scenery = false;
    /// A body of the sky (`index` is its number in the sky; `x`, `y` and `z` are where it is drawn,
    /// at the sky's drawing distance, and `radius` the size it has there: the same angle as the
    /// true body has from the eye).
    bool sky = false;
    int index = 0;
    std::uint16_t model = 0;
    std::int32_t x = 0, y = 0, z = 0; ///< units from the eye, along the world's axes
    /// The parts of a unit past `x`, `y` and `z`, in 256ths (0 to 255: the fine units), where the
    /// look was asked for them (a picture drawn between the ticks); 0 otherwise, and for a blast
    /// and a body of the sky.
    std::array<std::int32_t, 3> part{};
    space3d::mat3 orientation{};      ///< as it is turned for drawing
    /// The attitude it is turned by (`orientation` is `combat::orientation_of` it, rounded): the
    /// painters of meshes take it unrounded (`real_orientation_of`).
    combat::wide::mat facing = combat::wide::identity();
    bool lit = false;                 ///< drawn all in the one bright colour: it has just been hit
    std::int32_t radius = 0;          ///< of an explosion, or of a body of scenery in units
    std::uint8_t light = 0;           ///< which of its optional surfaces show
    bool parts_shown = false;         ///< `light` counts (not for shots and craft)
    /// Of a body of the sky: how far off it truly is and how far off it is drawn, in fine units
    /// (0: it is drawn where it is).
    std::int64_t away = 0, drawn_away = 0;
};

/// Turns `s` as `facing` says: its `orientation` and its `facing`.
void turn_seen(seen_wide& s, const combat::wide::mat& facing);

/// How far off the farthest body of the sky is drawn, in units (within 65,538, where the painters'
/// depth once ended), and each nearer body is drawn `sky_draw_step` nearer, so that the nearer is
/// over the farther where they overlap; its depth is tested as at its true distance
/// (`seen_wide::away`), so that whatever flies in front of it is over it.
constexpr std::int32_t sky_draw_distance = 60000, sky_draw_step = 500;

/// What is seen of the fight from body `eye` in a frame now being drawn, farthest first (the
/// distances compared exactly). Parts that are only places to be hit are not seen. As
/// `look_from`, this is a frame passing for what is seen: the flashes of things struck run down
/// and the explosions go on to their next picture. `lit` is whether the last thing drawn before
/// was lit.
///
/// With `advance` false the look is read-only: nothing is counted down or moved on (a flash is
/// shown as it stands, a blast shows the picture it would be moved on to), and the fight is as it
/// was.
///
/// A ship of the `tipped` owner is drawn nose down by `tipped.pitch`, a turn of the ship about its
/// own right axis made after its attitude (the tip follows the ship's roll). A view that adds the
/// tip to the pitch angle before the attitude is made tips about another axis when the ship is
/// rolled (they are the same for a ship that is not).
///
/// From a free eye (`wide_fight::set_free_eye`) the body whose view it is (the ship, for the
/// turret too) is in the list as well, drawn from outside like any other ship. It is drawn read-
/// only: its `flash` is not counted down (the view's own count, `wide_world::camera_flash`, is),
/// it is not moved on if it is a blast (it is left out), and the `lit` chain is not touched. What
/// is counted down, moved on and drawn of every other body is what it is without the eye, so the
/// fight's hash comes out the same.
///
/// With `parts` each body's place keeps what is past its whole units (`seen_wide::part`), for a
/// picture drawn between the ticks; without, those are 0, as every picture at a tick has them.
std::vector<seen_wide> look_from_wide(combat::wide_fight& fight, int eye, bool lit = false,
                                      tipped_ships tipped = {}, bool advance = true,
                                      bool parts = false);

/// How a ship's body is turned where it is drawn: as it is, or nose down for one of the `tipped`
/// owner.
combat::wide::mat drawn_facing(const combat::wide::body& b, tipped_ships tipped);

/// An explosion seen from `eye` is drawn as if the whole scene were smaller: where it is then.
void shrink_explosion_wide(seen_wide& item);

/// The beams of the frame as seen from `eye` looking through `camera` (what
/// `combat::wide_fight::projection` gives), over a view whose last column and row are `max_x` and
/// `max_y`. `square_pixels` as for `flight::project_point`. A beam on what is flown spreads to the
/// foot of the view, as it would strike the glass; from a free eye outside the body flown it is a
/// beam like any other, to the body's own place.
std::vector<beam_shape> beams_wide(const combat::wide_fight& fight, const flight::matrix& camera,
                                   int eye, int max_x, int max_y, bool square_pixels = false);

/// The ray `from` an enemy part on what is being flown: it runs from the part to a place by chance
/// on one of the view's edges (`chance(n)` gives 0 to n - 1). It asks `chance` twice, once for the
/// edge and once for the place along it, whatever the eye: from a free eye outside the body flown
/// the ray runs to that body instead (a few pixels wide, across the way the edge's run), and the
/// numbers are drawn all the same, so that the game's stream of chance goes on as it would without
/// the eye.
beam_shape ray_shape_wide(const combat::wide_fight& fight, const flight::matrix& camera, int eye,
                          int from, int max_x, int max_y, const std::function<int(int)>& chance,
                          bool square_pixels = false);

/// The chosen target as the cockpit's display shows it (see `show_target`). The display stands four
/// radii away: the numbers of its place are 16 bits, so a body of radius over 8191 is shown as far
/// as they reach (-32768), not wrapped round to somewhere near.
shown_target show_target_wide(combat::wide_fight& fight, int target, std::uint16_t spin);

} // namespace starspeed::games::screens
