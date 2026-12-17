#pragma once
// A 3D scene's set file, `scenes/3d/<name>.json`: what the scene is made of before its script
// runs (its bodies, its cameras, its sky, the space its words are laid out in, long paths), as
// data that can be judged without running anything. The script then names them by id and says
// what happens to them, and when (docs/modding/experimental/scenes-3d.md).

#include "core/error.h"
#include "core/layout.h"
#include "games/common/screens/cinematic_layout.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::scene3d {

/// The technical ceilings of a 3D scene: kept only so that a damaged or hostile file or script
/// cannot run the program out of memory or out of its numbers' range. None is a rule of how long
/// or how large a scene may be.
struct ceilings {
    /// The bytes of a set file (the reader holds the whole file).
    static constexpr std::size_t file_bytes = std::size_t{16} << 20;
    /// Objects and lists inside each other in a set file (the reader and its copies go down
    /// them one call a level).
    static constexpr int nesting = 256;
    /// Bodies in the scene's world at once (its table is made once, and drawn each tick).
    static constexpr int bodies = 4096;
    /// Points of one path.
    static constexpr std::size_t path_points = 65536;
    /// Each axis of a place, in whole units either way (the wide world's range).
    static constexpr std::int64_t place = std::int64_t{1} << 22;
    /// Captions, pictures and rectangles over the picture at once, and sounds playing at once.
    static constexpr std::size_t overlays = 4096;
    static constexpr std::size_t sounds = 4096;
    /// Cameras of one scene, the set file's and the script's together.
    static constexpr std::size_t cameras = 4096;
    /// Ticks of one wait or one timed motion (2^31 - 1: the counter's range, over a year of play).
    static constexpr std::int64_t ticks = 2147483647;
};

/// What a body of a scene is, as a fight would have it: a ship, a craft, a missile or a shot.
enum class body_kind { ship, craft, missile, shot };

/// A body of the set.
struct body_record {
    std::string id;
    /// `<set>:<mesh name or number>`: a model set of the game's (`models/<set>.json` in a pack)
    /// and one of its meshes.
    std::string set, entry;
    body_kind kind = body_kind::ship;
    /// `player` (the player's side; a ship of it is the player's ship), a species' name, or
    /// `none`.
    std::string owner = "none";
    std::array<std::int64_t, 3> at{}; ///< whole units, the world's axes
    std::array<int, 3> turn{};        ///< heading, pitch, roll in whole degrees
    bool shown = true;
    int lights = 0;                   ///< the eight optional surfaces' bits
    std::optional<std::int64_t> radius; ///< whole units (none: the mesh's)
    friend bool operator==(const body_record&, const body_record&) = default;
};

/// A camera of the set: a cinematic view's record (its place, aim, framing, roll, field of view,
/// motion, shake and keeping out of hulls) measured from a body, or from the world itself.
struct camera_record {
    std::string id;
    std::string of;     ///< the body it is measured from (empty: the world)
    std::string target; ///< with `frame: ship_and_target`, the second body it frames
    std::string look;   ///< a body it aims at instead of `look_at` (empty: `look_at`)
    /// A view of the game's `layouts/cinematic.json` it is made from (empty: `view` is its own);
    /// `view` is that view's once the scene has taken it.
    std::string cinematic;
    screens::cinematic_view view;
    friend bool operator==(const camera_record&, const camera_record&) = default;
};

/// A whole set file.
struct set_record {
    int format = 1;
    std::int64_t seed = 1;
    bool stars = true, dust = false;
    /// The space the scene's words and pictures are laid out in (none: the cockpit layout's).
    std::optional<core::layout_space> space;
    std::string palette_species; ///< (empty: the first species body's)
    std::vector<body_record> bodies;
    std::vector<camera_record> cameras; ///< in the file's order
    std::map<std::string, std::vector<std::array<std::int64_t, 3>>, std::less<>> paths;
    friend bool operator==(const set_record&, const set_record&) = default;
};

/// Whether `name` is a name of a scene, a body, a camera or a path: 1 to 24 of lower case letters,
/// digits and `_`, starting with a letter.
bool scene_name(std::string_view name);

/// The path a scene's set file is read from.
std::string set_path(std::string_view name);

/// Reads a set file: `text` is the JSON of `file`, which the messages name with the place in it.
/// Refused: text that is not JSON, keys it does not know, values of the wrong kind or out of
/// range, an id given twice or not a name, a body's model that is not `<set>:<mesh>`, a camera
/// measured from, framing or aimed at a body the set has not (or wrong as `camera_problem` says),
/// and a file past a technical ceiling (said as such). What later versions add (a star system,
/// cockpit views, boxes) is refused with a word that it is not read yet.
core::result<set_record> read_set(std::string_view text, const std::string& file);

/// A body's record from a table of the same keys (the script's `s.spawn`), with `where` for the
/// place the message names.
core::result<body_record> read_body(const nlohmann::json& one, const std::string& where);

/// A camera's record (the script's `s.new_camera`), `id` given.
core::result<camera_record> read_camera(const nlohmann::json& one, const std::string& id,
                                        const std::string& where);

/// What is wrong with a camera as a whole, its view known (empty: nothing): a chase or a flyby
/// with no body to follow, a frame of a ship and a target without both, a target that is the body
/// it is of, or an aim at a body beside a target.
std::string camera_problem(const camera_record& camera);

} // namespace starspeed::games::scene3d
