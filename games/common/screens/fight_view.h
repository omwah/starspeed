#pragma once

#include "games/common/combat/world.h"
#include "engine/formats/original/model.h"
#include "games/common/flight/attitude.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace starspeed::games::screens {

/// One thing in view from the eye of a fight, in the order it is drawn.
struct seen_object {
    enum class as {
        ship,      ///< its model
        explosion, ///< the explosion's model of this frame
        shield,    ///< struck shields: the solid boxes of its shape instead of it
    };
    as how = as::ship;
    int index = 0;
    std::uint16_t model = 0;
    std::int16_t x = 0, y = 0, z = 0; ///< from the eye, along the world's axes
    std::uint16_t heading = 0, pitch = 0, roll = 0; ///< as it is turned for drawing
    bool lit = false;          ///< drawn all in the one bright colour: it has just been hit
    std::int16_t radius = 0;   ///< of an explosion
    std::uint8_t light = 0;    ///< which of its optional surfaces show
    bool parts_shown = false;  ///< `light` counts (not for shots and craft)
};

/// What is seen of the fight from object `eye` in a frame now being drawn, farthest first. Parts
/// that are only places to be hit are not seen. This is a frame passing for what is seen: the
/// flashes of things struck run down and the explosions go on to their next picture. `lit` is
/// whether the last thing drawn before was lit (an explosion is drawn as that was).
/// `tipped` is how far the ships of the species numbered `owner` are tipped in the view (drawing
/// only).
struct tipped_ships {
    int owner = -1;
    std::uint16_t pitch = 0;
};
std::vector<seen_object> look_from(combat::world& world, int eye, bool lit = false,
                                   tipped_ships tipped = {});

/// An explosion seen from `eye` is drawn as if the whole scene were smaller: where it is then.
void shrink_explosion(seen_object& item);

/// The eight corners of a hit box, put in place of those of the box model.
formats::model_object box_shape(const formats::model_object& box, const combat::hit_box& at);

/// A flat three-cornered shape drawn over the view: a beam, or its glare.
struct beam_shape {
    std::array<std::array<std::int16_t, 2>, 3> at{};
    std::uint8_t colour = 0;
};

/// The beams of the frame as seen from `eye` looking through `camera`, over a view whose last
/// column and row are `max_x` and `max_y`. `square_pixels` as for `flight::project_point`.
std::vector<beam_shape> beam_shapes(const combat::world& world, const flight::matrix& camera,
                                    int eye, int max_x, int max_y, bool square_pixels = false);

/// The ray `from` an enemy part on what is being flown: it runs from the part to a place by
/// chance on one of the view's edges (`chance(n)` gives 0 to n - 1).
beam_shape ray_shape(const combat::world& world, const flight::matrix& camera, int eye, int from,
                     int max_x, int max_y, const std::function<int(int)>& chance,
                     bool square_pixels = false);

/// Fills a three-cornered shape into a picture of bytes, `stride` wide, at the window whose top
/// left byte is `origin` and whose last column and row are `max_x` and `max_y`, to the original's
/// edge.
void fill_shape(std::uint8_t* origin, int stride, int max_x, int max_y, const beam_shape& shape);

/// The chosen target as the cockpit's display shows it: turning slowly about its middle, seen
/// from a slant, at four times its size away.
struct shown_target {
    std::uint16_t model = 0;
    std::uint16_t heading = 0;
    std::int16_t y = 0, z = 0; ///< where it is drawn, down and away from the display's eye
    bool lit = false;
    std::array<std::int16_t, 32> animation{};
};
/// `target`, `spin` the turn it has got to. A thing blowing up shows the explosion it has got to.
shown_target show_target(combat::world& world, int target, std::uint16_t spin);

} // namespace starspeed::games::screens
