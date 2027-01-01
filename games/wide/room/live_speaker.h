#pragma once
// A talk's speaker that is a 3D model and not a sprite: `"sprite": "ships:officer"` in a scene of
// kind "sprite" (`scenes/2d/<name>.json`). It is a model as a room has one (room_figure.h), with
// its tags, its face and its mouth, painted by the painter of the rooms' models; where the scene
// gives it no height it is seen from the front with its head and its shoulders in the picture.

#include "core/error.h"
#include "games/common/animation/sprite.h"
#include "games/wide/room/room_figure.h"
#include "games/wide/room/room_set.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::room {

/// How a speaker that is a model is seen, beside what a sprite has.
struct speaker_look {
    figure_light light;
    int down = 0;      ///< how far it is looked down on, in degrees
    int wide = 0;      ///< how much its space's width takes in, in degrees (0: no perspective)
    int zoom = 100;    ///< of the head and the shoulders, in per cent
    bool fine = false; ///< in the window's own pixels, up to 720 down, and not the page's
    std::optional<bool> in_palette; ///< in the palette's colours alone (none: as the scene is)
    model_record as;                ///< its height (none: it is framed), its origin and its turn
    int at_x = 0, at_y = 0;         ///< where its origin is put, where it has a height
    std::string expression;         ///< the face it has of itself (empty: as its file leaves it)
};

/// Where the head of a model is as it stands, in the axes and the units of its mesh.
struct head_place {
    std::array<double, 3> middle{};
    double tall = 1;  ///< from the neck to the crown
    double half = 1;  ///< from its middle to its side
    double below = 1; ///< from the neck to the foot
};
/// The head of `figure` as it stands in its action `action`: what is above its part called "head",
/// or else the top of it.
head_place head_of(const model_figure& figure, int action);

/// Whether the scene `text` is a speaker that is a 3D model.
bool is_model_speaker(std::string_view text);

/// Reads a talk's speaker that is a 3D model from `text` (the file named `where`), its model from
/// `models`. It has the keys of one that is a sprite, and `height`, `origin`, `turn`, `expression`,
/// `camera` and `light`; `at` is needed only with a `height`.
core::result<animation::sprite_speaker>
read_model_speaker(std::string_view text, const std::string& where, figure_store& models);

/// Why `text` has a key that only a 3D model takes, where its `sprite` is not one (empty: it has
/// none).
std::string key_of_a_model(std::string_view text);

} // namespace starspeed::games::room
