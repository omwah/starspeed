#pragma once
/// A sprite made from a 3D model: its clips drawn from one side or several, frame by frame, in full
/// colour on a clear ground, for the rooms and talks that draw sprites and no models. It is drawn
/// on the processor alone, so the same model and the same order give the same pixels on every
/// machine, with a graphics card or without.
///
/// The model is read, scaled and posed by what the painters of meshes use, and its faces take the
/// colours the painter on a graphics card gives them (`render/surface.h`): its pictures are painted
/// on it, which the painter in software does not do, and its edges are soft. There is no
/// perspective: a figure is as large wherever in a room it stands.

#include "core/error.h"
#include "games/common/animation/sprite.h"
#include "wide/formats/gltf_read.h"

#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::present {

/// A named moment of a clip (a foot that comes down), which becomes an event of the sprite on the
/// frame shown at it.
struct clip_moment {
    double seconds = 0; ///< from the clip's start
    std::string name;
};

/// A clip to draw, and the tag it becomes.
struct sprite_clip {
    std::string clip; ///< (empty: none, one frame of the model as its file leaves it)
    std::string tag;  ///< (empty: the clip's own name)
    /// Played once, to its very end, and held there. Otherwise it goes round for ever, and its last
    /// frame is the one before the first comes again.
    bool once = false;
    std::vector<clip_moment> moments;
};

/// A side the model is seen from.
struct sprite_way {
    std::string name; ///< added to each tag as `<tag>_<name>` (empty: nothing is)
    /// How far the model is turned, in degrees: 0 with its front to the viewer, 90 with its front
    /// to the picture's right, 180 with its back to the viewer.
    double turn = 0;
};

/// The light, which stays where it is as the model turns.
struct sprite_light {
    double round = -45; ///< from where, in degrees: 0 the viewer's side, -90 the left, 90 the right
    double up = 35;     ///< how high it stands over the ground, in degrees
    double strength = 65;   ///< what a face turned to it has of it, in per cent
    double everywhere = 35; ///< the light every face has, in per cent
};

struct model_sprite_order {
    std::vector<sprite_clip> clips;
    std::vector<sprite_way> ways{{}};
    double down = 0; ///< how far the viewer looks down on it, in degrees (-90 to 90)
    /// How tall it is, in pixels, standing as its file leaves it and seen level; or, where `scale`
    /// is given, that many pixels to a unit of its file.
    double height = 96;
    std::optional<double> scale;
    double frames_a_second = 12; ///< 0.1 to 70
    /// The sprite's origin is under the middle of the model as its file leaves it, at its lowest
    /// point, and not at the model's own origin.
    bool origin_at_feet = false;
    sprite_light light;
};

struct model_sprite {
    /// Its frames, in rows on a sheet, each of the same size; its tags; and the point `head`, over
    /// the middle of the model at the height it stands.
    animation::sprite_sheet sheet;
    /// What of the model is not drawn, a sentence each (a picture that cannot be read).
    std::vector<std::string> says;
};

/// Makes the sprite, or says what of the order or the model it cannot be made with.
core::result<model_sprite> sprite_of_model(const formats::gltf_model& model,
                                           const model_sprite_order& order);

/// The eight ways a figure of a room faces (`s` to the viewer, `e` to the right), or nothing for
/// another name.
std::optional<double> turn_of_way(std::string_view way);

} // namespace starspeed::games::present
