#pragma once
// Reads the cinematic views of a game's fights from a pack's `layouts/cinematic.json`.

#include "core/error.h"
#include "games/common/screens/cinematic_layout.h"

#include <cstddef>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// The path of the record in a pack. A pack without the file has no cinematic views.
inline constexpr std::string_view cinematic_layout_path = "layouts/cinematic.json";

/// Reads the views from `text` (the JSON of `file`, which errors name with the place in it).
/// Refused: text that is not JSON (told with its line and column), keys the file does not know,
/// values of the wrong kind, numbers out of range, a view's name used twice, a name that is not
/// lower case letters, digits and '_', a motion or an automatic shot's event that the file does
/// not know, keys of one motion given to another, a motion's key that is needed and left out, more
/// views or glows than a game may have, and a file that gives no view and no free camera.
core::result<screens::cinematic_layout> read_cinematic_layout(std::string_view text,
                                                              const std::string& file);

/// Reads one record of the kind `views` lists (a cinematic view): the same keys, ranges and
/// messages as the file's reader, with `where` for the place the messages name (the file's reader
/// names `views[2]`). A view alone has no other views to share its `id` with: that is for whoever
/// keeps it with others. `furthest` is the largest number of a place, each way: the file's own
/// unless a caller whose cameras may stand further off gives another.
core::result<screens::cinematic_view> read_cinematic_view(const nlohmann::json& one,
                                                          const std::string& file,
                                                          const std::string& where,
                                                          int furthest = 32767);

/// What the game the views are for is like, which the views are judged against.
struct cinematic_game {
    bool wide_world = false;      ///< the fights are flown in the wide world
    std::size_t launch_kinds = 0; ///< how many kinds of craft the ship launches
};

/// What is wrong with `layout` for `game`, as the reader says things (`file: place: what`), or
/// none: the views are drawn only in the wide world, and a view for the craft needs a game that
/// launches craft.
core::result<void> check_cinematic_game(const screens::cinematic_layout& layout,
                                        const cinematic_game& game, const std::string& file);

/// A thing a game runs with that its author would want to know.
struct cinematic_warning {
    std::string place; ///< where, as `views[2]` or `free`
    std::string what;
};

/// The warnings for `layout`: a camera that sits at the point it aims at, or so far from the ship
/// that the ship is a few pixels; an aim that is given and then ignored; a game whose cinematic
/// key would do nothing, or a view that nothing ever shows; two views started by the same event
/// (only the first is used); photo mode without the free camera.
std::vector<cinematic_warning> cinematic_warnings(const screens::cinematic_layout& layout);

/// What is wrong with a docking port's `camera` (`rules/ports.json`, when a game has ports): it
/// must name a view of `layout` (a game with no views has no camera to name). Empty if nothing is.
/// `port` is the port's name, told in the error.
std::string port_camera_problem(const screens::cinematic_layout* layout, std::string_view port,
                                std::string_view camera);

} // namespace starspeed::games::supply
