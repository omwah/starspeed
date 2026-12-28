#pragma once
// The boxes shots are tested against, as lists in JSON.

#include "core/error.h"
#include "games/common/combat/hit_boxes.h"

#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The most models a file of boxes may list (a model's number is seven bits), boxes to a model,
/// and enemy species: a reader's bounds.
constexpr std::size_t hit_boxes_most_models = 128;
constexpr std::size_t hit_boxes_most_boxes = 64;
constexpr std::size_t hit_boxes_most_species = 64;
/// The most boxes a body of scenery (a station, a hulk) may have as its `hull`.
constexpr std::size_t hull_most_boxes = 128;

/// Reads the boxes of the models from `text` (the file named `where`):
///
///     {"player": [[{"from": [-6, -11, -4], "size": [12, 22, 9]}], []],
///      "species": [[[{"from": [...], "size": [...]}], ...], ...]}
///
/// `player` lists, for each model of the player's own file, its boxes; `species` lists the same
/// for each enemy species' file. A box is the corner of it with the smallest numbers, `from`, and
/// its length along each axis, `size` (not below 0), as whole numbers from -32768 to 32767 in the
/// model's own units and axes. Both keys may be left out. A key not named, a value of the wrong
/// kind, a number out of range or more models, boxes or species than the bounds above are
/// refused, naming `where` and the place.
core::result<combat::hit_boxes::lists> read_hit_boxes_json(std::string_view text,
                                                           const std::string& where);

/// Reads one list of boxes (as a model's list in the file above, `from`, `size` and the optional
/// `mass` and `turn`) of at most `most` boxes from `list`; `place` names it for an error.
core::result<std::vector<combat::hit_box>> read_hit_box_list(const nlohmann::json& list,
                                                             const std::string& where,
                                                             const std::string& place,
                                                             std::size_t most = hull_most_boxes);

} // namespace starspeed::games::supply
