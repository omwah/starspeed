#pragma once

#include "engine/formats/original/model.h"
#include "games/common/combat/world.h"
#include "games/common/flight/attitude.h"
#include "games/common/screens/fight_view_shapes.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace starspeed::games::screens {

/// What is seen of the fight from object `eye` in a frame now being drawn, farthest first. Parts
/// that are only places to be hit are not seen. This is a frame passing for what is seen: the
/// flashes of things struck run down and the explosions go on to their next picture. `lit` is
/// whether the last thing drawn before was lit (an explosion is drawn as that was).
/// `tipped` is how far the ships of the species numbered `owner` are tipped in the view (drawing
/// only).
std::vector<seen_object> look_from(combat::world& world, int eye, bool lit = false,
                                   tipped_ships tipped = {});

/// The beams of the frame as seen from `eye` looking through `camera`, over a view whose last
/// column and row are `max_x` and `max_y`. `square_pixels` as for `flight::project_point`.
std::vector<beam_shape> beam_shapes(const combat::world& world, const flight::matrix& camera,
                                    int eye, int max_x, int max_y, bool square_pixels = false);

/// The ray `from` an enemy part on what is being flown: it runs from the part to a place by
/// chance on one of the view's edges (`chance(n)` gives 0 to n - 1).
beam_shape ray_shape(const combat::world& world, const flight::matrix& camera, int eye, int from,
                     int max_x, int max_y, const std::function<int(int)>& chance,
                     bool square_pixels = false);

/// The chosen target as the cockpit's display shows it (see `shown_target`): `target`, `spin` the
/// turn it has got to. A thing blowing up shows the explosion it has got to.
shown_target show_target(combat::world& world, int target, std::uint16_t spin);

} // namespace starspeed::games::screens
