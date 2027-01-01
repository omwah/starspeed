#pragma once
// A 3D scene's set file, `scenes/3d/<name>.json`: what the scene is made of before its script
// runs (its bodies, its cameras, its sky, the space its words are laid out in, long paths), as
// data that can be judged without running anything. The script then names them by id and says
// what happens to them, and when (docs/modding/experimental/scenes-3d.md).

#include "core/error.h"
#include "core/layout.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/supply/body_layout.h"
#include "games/common/supply/lighting.h"
#include "games/common/ui/talk_boxes.h"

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
    /// Cameras of one scene, the set file's and the script's together; and its cockpits.
    static constexpr std::size_t cameras = 4096;
    static constexpr std::size_t cockpits = 4096;
    /// Letters of the message a cockpit's readings put up, and of a speaker's name.
    static constexpr std::size_t message = 4000;
    /// Letters of the words said in a box, of a choice's question and of one of its answers.
    static constexpr std::size_t words = 65536;
    /// Answers of one choice.
    static constexpr std::size_t answers = 4096;
    /// Blasts shown at once, shots in flight at once, beams shown at once and blows waiting to be
    /// shown in one tick (the world's table holds the blasts and the shots beside the bodies).
    static constexpr int blasts = 4096;
    static constexpr int shots = 4096;
    static constexpr std::size_t beams = 4096;
    static constexpr std::size_t blows = 4096;
    /// Ticks of one wait or one timed motion (2^31 - 1: the counter's range, over a year of play).
    static constexpr std::int64_t ticks = 2147483647;
};

/// A place as a set file or a script gives it: three whole numbers in the world's axes, or a place
/// found from a body of the scene or of its star system as it is when the place is taken.
struct place_ref {
    enum class kind {
        point,   ///< `at`, whole units in the world's axes
        arrival, ///< `sys.arrival`: where a ship comes in to the star system (the origin)
        of,      ///< `at` in the axes of the body `body` (right, ahead, up), from its middle
        dock,    ///< `at` along the axes of the docking place of the body `body`, from its mark
        toward   ///< `distance` whole units from the origin toward the body `body`
    };
    kind what = kind::point;
    std::array<std::int64_t, 3> at{};
    std::string body;
    std::int64_t distance = 0;
    /// `dock`: a body put or moved there takes the mark's attitude (a body "at the dock").
    bool turn = false;
    /// Where the scene has no body `body` (its star system has not that one), the call that gives
    /// the place does nothing; without it, that is an error.
    bool optional = false;
    friend bool operator==(const place_ref&, const place_ref&) = default;
};

/// Whether `id` names a body a star system brings to a scene: `sys.world`, `sys.world_still`,
/// `sys.second` or `sys.sun`.
bool system_body_name(std::string_view id);
/// Whether `id` names a body of a scene (a name, as `scene_name` says) or of its star system.
bool body_name(std::string_view id);

/// The star system a scene is set in: its worlds, sun and second bodies as a flight there has
/// them, which the script names by the ids of `system_body_name`.
struct system_record {
    /// Which system: one by its name, one by its cluster and its place in that cluster's file,
    /// the one the ship is at, the one its journey is bound for, or the one the scene was played
    /// for (`args.system`, a place in the cluster being played).
    enum class at_kind { name, place, here, bound, trigger };
    at_kind at = at_kind::trigger;
    std::string name;
    int cluster = 0, index = 0;
    /// Its bodies left out of the scene, by their ids.
    std::vector<std::string> hide;
    /// A body's starting turn (65536 to the turn) in place of the data's, by its id.
    std::map<std::string, int, std::less<>> turned;
    /// Bodies that turn do not turn.
    bool frozen = false;
    /// Its bodies have the lamps of their models, as in flight.
    bool lamps = false;
    /// A body's place in place of the pack's, by its id (no file of a scene gives it: a tool
    /// sets it).
    supply::body_places moved;
    friend bool operator==(const system_record&, const system_record&) = default;
};

/// What a body of a scene is, as a fight would have it: a ship, a craft, a missile or a shot.
enum class body_kind { ship, craft, missile, shot };

/// A body held by a named part of another's model (`held` of a body, `b:follow` with a `part`).
struct hold_order {
    std::string by;   ///< the other body
    std::string part; ///< of its model
    /// Where the body's middle is from the part's own place (right, ahead, up; fine units) and how
    /// the body is turned there (heading, pitch, roll; whole degrees), in the axes a model has
    /// whose file's space lies on the part's own.
    std::array<std::int64_t, 3> offset{};
    std::array<int, 3> turn{};
    friend bool operator==(const hold_order&, const hold_order&) = default;
};

/// A clip of its model for a body to play (`animate` of a body, `b:animate`).
struct clip_order {
    std::string clip; ///< (empty: none, the model stands as its file leaves it)
    bool loop = false;
    int speed = 100; ///< per cent of its own; below 0 backwards, from its end
    /// Where in the clip it begins, in ticks at its own speed (none: at its start, or backwards at
    /// its end).
    std::optional<std::int64_t> start{};
    /// How many ticks the model takes to come to it from how it stood (0: it is there at once).
    std::int64_t blend = 0;
    friend bool operator==(const clip_order&, const clip_order&) = default;
    /// The fastest it may go either way.
    static constexpr int most_speed = 100000;
};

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
    /// Its place given as a place of its star system's or of another body's (none: `at`).
    std::optional<place_ref> place;
    std::array<int, 3> turn{};        ///< heading, pitch, roll in whole degrees
    bool shown = true;
    int lights = 0;                   ///< the eight optional surfaces' bits
    std::optional<std::int64_t> radius; ///< whole units (none: the mesh's)
    /// Where a pilot's eye is in it, from its centre along its own axes (right, ahead, up), in
    /// whole units (none: the cockpit layout's eye for the player's ship, its centre for others).
    std::optional<std::array<std::int64_t, 3>> eye;
    clip_order animate; ///< the clip its model plays from the scene's start
    std::string expression; ///< the look of its model's face from the scene's start (empty: none)
    std::optional<hold_order> held; ///< what holds it from the scene's start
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
    /// It names a body of the star system that the system may not have: where it has not, the
    /// camera is not cut to (without it, the scene is not played).
    bool optional = false;
    friend bool operator==(const camera_record&, const camera_record&) = default;
};

/// A pilot's view out of a body of the set (a cockpit): the body is not drawn, and what it looks
/// out at is, through the cockpit's picture and instruments as its `hud` says.
struct cockpit_record {
    std::string id;
    std::string of; ///< the body looked out of
    /// Its cockpit: the game's own (`layouts/cockpit.json` and the cockpit's picture), a craft's
    /// panel of the game's cockpit layout (its `crafts` record of the kind `craft`, or the
    /// missile's), one of the pack's `layouts/cockpits/<name>.json` (with `picture`, a picture of
    /// `pictures/`), or none: the plain view.
    enum class layout_kind { none, ship, craft, named };
    layout_kind layout = layout_kind::none;
    std::string layout_name; ///< `named`'s
    std::string picture;     ///< `named`'s (empty: a panel all black)
    /// What is over the view: the layout's picture and instruments, the plain view's sight and
    /// lines, or nothing (the view fills the picture). None: `layout` with a layout, `none`
    /// without.
    enum class hud_kind { layout, plain, none };
    std::optional<hud_kind> hud;
    int window = -1; ///< a window of the layout's `windows` the view looks out of (-1: the eye)
    int fov = 0;     ///< degrees across, 20 to 120 (0: the layout's focal length)
    /// For `craft`: the kind of craft, a number of the game's `launch_types` from 0, whose
    /// `crafts` record of the layout gives the panel (-1: the missile's panel).
    int craft = -1;
    /// The ship the panel's lights, bars and dials show: a copy of the player's as it is, or a new
    /// one's fitting.
    bool new_ship = false;
    /// The `hud` it is shown with.
    hud_kind shown_hud() const {
        return hud ? *hud : layout == layout_kind::none ? hud_kind::none : hud_kind::layout;
    }
    friend bool operator==(const cockpit_record&, const cockpit_record&) = default;
};

/// What a cockpit's instruments show, as the script sets them (nothing reads the game's ship but
/// the panel's lights, bars and dials, from the cockpit's `ship`).
struct cockpit_readings {
    int speed = 0;               ///< the speed slider's, in its units
    std::optional<int> throttle; ///< a slider's throttle tick (none: no tick)
    std::optional<int> hull;     ///< per cent: the bars of the hull (none: the ship's)
    std::optional<std::array<int, 2>> shields; ///< per cent, before and behind (none: the ship's)
    int fuel = 500;                            ///< 500 a full tank
    int missiles = 0;                          ///< carried
    int gun_wait = 0;                          ///< the gun's meter
    std::string target;  ///< a body of the scene marked as the chosen target (empty: none)
    int target_hull = 100; ///< per cent: the target's hull bar
    std::string message; ///< the line under the view
    int charge = 0;      ///< per cent: a craft's blasters' charge
    /// The way the body goes, in the world's axes, for the flight path marker (none: no marker).
    std::optional<std::array<std::int64_t, 3>> flight_path;
    /// The word that names the view, in the window's corner (empty: none), and whether it is dim
    /// (as the forward view's is).
    std::string label;
    bool label_dim = false;
    /// What the compass shows: a place chosen, its bearing round to the right of the nose and its
    /// elevation above the level, in whole degrees, its name and whether the nose is on it (none:
    /// no place chosen).
    struct compass_place {
        int bearing = 0, elevation = 0;
        std::string name;
        bool in_sight = false;
        friend bool operator==(const compass_place&, const compass_place&) = default;
    };
    std::optional<compass_place> compass;
    /// The layout's lamps in order, each lit or not (none given: as a fight has them, the lamp of
    /// the window looked out of).
    std::optional<std::vector<bool>> lamps;
    friend bool operator==(const cockpit_readings&, const cockpit_readings&) = default;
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
    std::vector<cockpit_record> cockpits; ///< in the file's order
    std::map<std::string, std::vector<std::array<std::int64_t, 3>>, std::less<>> paths;
    std::optional<system_record> system; ///< (none: empty space)
    /// The words and choice boxes, over the pack's `layouts/boxes.json` (none: the pack's).
    ui::boxes_layout boxes;
    /// The scene's own lighting, over the pack's `content/lighting.json` (none: the pack's).
    std::optional<supply::scene_light> light;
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
/// measured from, framing or aimed at a body the set has not and that is no body of a star system
/// (or wrong as `camera_problem` says), a cockpit of a body the set has not, a star system's
/// body named where the set is in none, and a file past a technical ceiling (said as such). What
/// later versions add (a system's fleet, a body of the scenery) is refused with a word that it is
/// not read yet. Its `boxes` are read as a pack's `layouts/boxes.json` is.
/// (`names`: the colours the pack names, see `sequence::json_reader`.)
core::result<set_record> read_set(std::string_view text, const std::string& file,
                                  const ui::colour_names* names = nullptr);

/// A body's record from a table of the same keys (the script's `s.spawn`), with `where` for the
/// place the message names.
core::result<body_record> read_body(const nlohmann::json& one, const std::string& where);

/// A clip's order from a table of its keys (`clip` needed), with `where` for the place the message
/// names.
core::result<clip_order> read_clip(const nlohmann::json& one, const std::string& where);

/// A star system's record (the script's `s.system`).
core::result<system_record> read_system(const nlohmann::json& one, const std::string& where);

/// A place (as the script gives one to `at`, `to`, `toward` or a path): three whole numbers,
/// `"sys.arrival"`, `{of, at}`, `{dock, offset, turn}` or `{toward, distance}`, each of the last
/// three with `optional`. The messages name `call` and `key`.
core::result<place_ref> read_place(const nlohmann::json& one, const std::string& call,
                                   const std::string& key);

/// A camera's record (the script's `s.new_camera`), `id` given.
core::result<camera_record> read_camera(const nlohmann::json& one, const std::string& id,
                                        const std::string& where);

/// A cockpit's record (the script's `s.new_cockpit`), `id` given; the body it is of is checked by
/// the caller.
core::result<cockpit_record> read_cockpit(const nlohmann::json& one, const std::string& id,
                                          const std::string& where);

/// What is wrong with a camera as a whole, its view known (empty: nothing): a chase or a flyby
/// with no body to follow, a frame of a ship and a target without both, a target that is the body
/// it is of, or an aim at a body beside a target.
std::string camera_problem(const camera_record& camera);

} // namespace starspeed::games::scene3d
