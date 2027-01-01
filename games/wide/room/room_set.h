#pragma once
// A room's set file, `rooms/<name>.json`: the space the room is laid out in, the picture behind it,
// and the objects it starts with (a sprite at a place, played in named states, and the area a
// pointer finds it by). What the file says is told in docs/modding/experimental/rooms.md; the room
// itself, the script that runs it and the screen it is shown on are room_director.h,
// room_script.h and room_screen.h.

#include "core/error.h"
#include "core/layout.h"
#include "games/common/ui/colour_places.h"
#include "games/wide/room/walkable.h"
#include "games/wide/scene3d/scene3d_set.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::sequence {
class json_reader;
}

namespace starspeed::games::room {

/// The technical ceilings of rooms, in one place: kept only so that a damaged or hostile file or
/// script cannot run the program out of memory or out of its numbers' range.
namespace ceilings {
constexpr std::size_t file_bytes = 16u << 20; ///< a set file's size
constexpr int nesting = 256;                  ///< objects and lists inside each other in a file
constexpr int objects = 4096;                 ///< objects of a room at once
constexpr int states = 256;                   ///< states of one object
constexpr int points = 256;                   ///< corners of one area
constexpr int place = 65536;                  ///< a place's either way, in the room's units
constexpr int captions = 4096;                ///< captions up at once
constexpr int letters = 4000;                 ///< letters of a caption or an object's name
constexpr int text_bytes = 4 * letters;       ///< bytes of one such text (four a letter)
constexpr int sounds = 4096;                  ///< sounds that loop playing at once
constexpr int sound_orders = 4096;            ///< sounds started or stopped and tunes, in one tick
constexpr int events = 65536;                 ///< names the objects' frames fire, in one tick
constexpr std::int64_t ticks = 2147483647;    ///< ticks of one wait or one caption
constexpr int lines = 4096;                   ///< words said up at once
constexpr int answers = 4096;                 ///< answers of one choice
constexpr std::size_t said_bytes = 1u << 20;  ///< bytes of all the words said up at once
constexpr std::size_t answer_bytes = 1u << 20; ///< bytes of one choice's answers together
constexpr int walk_behinds = 256;              ///< walk-behinds of a room
constexpr int speed = 65536;                   ///< an actor's speed, in units a second
constexpr int percent = 400;                   ///< a scale, in percent
/// The units the boxes about a room's walk-behinds come to all told (each is cut from the backdrop
/// once, as the room is entered).
constexpr long long walk_behind_area = 16LL << 20;
constexpr int entries = 256; ///< entries of a room (its set file's)
constexpr int windows = 64;  ///< windows of a room
/// The units either way of the box about a window's corners, and what the boxes of a room's windows
/// come to all told (each is drawn once, as the room is entered).
constexpr int window_side = 4096;
constexpr long long window_area = 16LL << 20;
constexpr int emitters = 64;        ///< emitters of a room
constexpr int emitter_lines = 4;    ///< depth lines its emitters may have between them
constexpr int window_eye = 1 << 20; ///< units an eye may be from the middle of what it is on
/// The bytes of what a saved game keeps of a room (its name, arguments and state, as JSON).
constexpr std::size_t saved_bytes = 1u << 20;
/// Tables inside tables in the arguments a saved game keeps of a room (as a script's tables go).
constexpr int saved_depth = 64;
/// Rooms gone to one after another (`r.go_to`, an exit), each from the first tick of the one
/// before, before the next is refused: a room that goes on at once is not gone through for ever
/// with no tick the player could leave in.
constexpr int goes_at_once = 16;
/// How strongly the look of a person is drawn at the most (its shadow, the light
/// on it), and a lamp shines, in per cent of the usual.
constexpr int look_strength = 200;
} // namespace ceilings

/// The way an actor faces: the four straight ways and the four between them, as the room is seen
/// (south is down the picture, toward the player).
enum class facing : std::uint8_t { s, sw, w, nw, n, ne, e, se };
/// A facing's name, as files and scripts give it: "s", "sw", "w", "nw", "n", "ne", "e", "se".
std::string_view facing_name(facing f);
std::optional<facing> facing_of(std::string_view name);

/// Where a pointer finds an object: the frame its sprite shows (as the sprite's `hit` says), a box,
/// or a polygon, each from the object's place.
struct area_record {
    enum class kind { sprite, box, poly };
    kind what = kind::sprite;
    int x = 0, y = 0, w = 0, h = 0;          ///< box
    std::vector<std::pair<int, int>> points; ///< poly: 3 or more corners, in order
};

/// One named state of an object: the tag its sprite plays in it, and the state it goes to as that
/// tag ends (none: it stays, holding the tag's last frame).
struct state_record {
    std::string tag;
    std::string next;
};

/// Where acting on an object takes the player (format 3): back to what the room was entered from
/// (`leave`), or to another room at one of its entries.
struct exit_record {
    bool leave = false;
    std::string room;  ///< (not `leave`) the room gone to
    std::string entry; ///< and its entry (empty: none, its actors as its set file has them)
    friend bool operator==(const exit_record&, const exit_record&) = default;
};

/// A named place a room is entered at (format 3): the player's actor is put there, facing that
/// way, as the room is entered by it.
struct entry_record {
    std::string id;
    int x = 0, y = 0;
    std::optional<facing> faces; ///< none: as the actor faces in the set file
};

/// The set file's format that brought 3D models.
inline constexpr int models_format = 7;

/// How the room's 3D models are seen (format 7), all of them alike: as a sprite made from one is
/// (`present::sprite_of_model`), or, where the backdrop was made with a perspective, in that.
struct camera_record {
    int down = 0;    ///< how far it looks down on them, in whole degrees
    int scale = 100; ///< the room's units to a unit of a model, in per cent (at a scale of 100)
    /// How much the whole room's width takes in, in degrees (0: no perspective).
    int wide = 0;
    bool fine = false; ///< drawn in the window's own pixels and not the room's
    /// Drawn in the palette's colours with hard edges, or in their own with soft ones (none: as the
    /// backdrop is).
    std::optional<bool> in_palette;
    /// An actor that is a model walks as fast on the floor whichever way it goes, as this camera
    /// sees the floor, and not as fast on the picture.
    bool floor_walks = false;
    friend bool operator==(const camera_record&, const camera_record&) = default;
};

/// The light on them (format 7), as a sprite made from a model has it: where it comes from, in
/// degrees (round from the viewer to the right, and up), how much of a colour it gives a face that
/// is turned to it, and how much each has from everywhere, in per cent.
struct figure_light {
    int round = -45, up = 35, strength = 65, everywhere = 35;
    friend bool operator==(const figure_light&, const figure_light&) = default;
};

/// What an object whose sprite is a 3D model (format 7) says of it.
struct model_record {
    std::optional<int> height; ///< how tall it is in the room's units (none: by the camera's scale)
    bool own_origin = false;   ///< put by its own origin, and not by the middle of its foot
    /// How far a thing is turned, in degrees: 0 with its front to the viewer, 90 to the right.
    std::optional<int> turn;
    std::optional<scene3d::hold_order> held; ///< what holds it from the start
    friend bool operator==(const model_record&, const model_record&) = default;
};

/// What makes an object an actor: its sprite (`costume`) has its tags by action and facing
/// (`stand_s`, `walk_e`, `talk_n`...), and it walks in the room's walkable areas.
struct actor_record {
    facing faces = facing::s; ///< the way it faces as it is made
    int speed = 100;          ///< units a second it walks (at a scale of 100 percent)
    bool player = false;      ///< the player's actor: a click on the floor walks it there
    bool pilot = false;       ///< wears the chosen pilot's costume, where the game has a pilot
    bool scaled = true;       ///< drawn at the room's scale for where it stands, where it has one
    bool scale_speed = true;  ///< and walks as much slower or faster
};

/// An object of a room.
struct object_record {
    std::string id;
    /// The words a pointer over it shows; an object without them is not pointed at (scenery).
    std::optional<std::string> name;
    /// Empty: none (a hotspot: an area, drawn as nothing). With a colon in it, a 3D model
    /// (`names_model`), which `model` then tells more of.
    std::string sprite;
    model_record model{};
    int x = 0, y = 0;   ///< where the sprite's origin is put, in the room's units
    int layer = 0;      ///< drawn in the order of the layers, then of `y`, then as made
    bool shown = true;
    /// The states by name, and the one it starts in. An object with a sprite and no states has
    /// one state, `idle`, playing `tag`.
    std::map<std::string, state_record, std::less<>> states;
    std::string state;
    area_record area;
    /// The `y` it is drawn in the order of (none: its place's), among those of its layer: an
    /// object with a baseline below an actor's feet is drawn over the actor (a walk-behind).
    std::optional<int> baseline;
    /// Where the player's actor walks to before the object is acted on (none: it is acted on
    /// where the actor stands), and the way the actor then faces (none: toward the object).
    std::optional<std::pair<int, int>> walk_to;
    std::optional<facing> walk_facing;
    /// Whether it is drawn at the room's scale for where it stands, as an actor is (format 6).
    bool scaled = false;
    /// How strong the shadow drawn at its feet is, in per cent (format 6; none: an actor's is as
    /// the room and the game have it, and another object has none).
    std::optional<int> shadow;
    /// How strongly the light of the room's lamps falls on it, in the same way.
    std::optional<int> light;
    /// Its actor's keys, where it is one (its `sprite` is then its costume).
    std::optional<actor_record> actor;
    /// Where acting on it takes the player (format 3; none: its `on_click` runs).
    std::optional<exit_record> exit;
};

/// A part of the backdrop drawn again over what stands behind it: the backdrop's pixels inside a
/// polygon, in the order of `baseline` among the objects and actors of layer 0.
struct walk_behind_record {
    std::vector<std::pair<int, int>> points;
    int baseline = 0;
};

/// A window of the room (format 4): a pane of its backdrop through which what is truly outside is
/// seen, as a picture taken when the room is entered (window_glass.h, screens/outside_view.h).
struct window_record {
    std::string id;
    /// The pane in the room's picture: its top left, top right, bottom right and bottom left
    /// corners, in the room's units.
    std::array<std::pair<int, int>, 4> corners{};
    /// The mask of its glass, a grey picture of `pictures/` as large as the box about the corners
    /// (empty: the whole pane is glass).
    std::string glass;
    /// What the room is on: the player's ship ("ship"), or a body of the system ("sys.second").
    std::string on = "ship";
    /// The system it is in, by its name (empty: the one the ship is at).
    std::string system;
    /// Where on that ship or body the one who looks out stands: whole units from its middle, to its
    /// right, ahead and up.
    std::array<int, 3> eye{};
    int right = 0, up = 0;   ///< the way the window looks from its nose, in degrees
    int wide = 60;           ///< how much is seen across, in degrees
    std::optional<int> high; ///< and from top to bottom (none: as the pane's shape has it)
};

/// Where particles leave from in a room (format 5): dust in a beam of light, steam from a valve,
/// drips (see room_particles.h).
struct emitter_record {
    std::string id;
    std::string effect; ///< its kind, by its name in `content/particles.json`
    int x = 0, y = 0;   ///< in the room's units
    /// The box or the polygon, from its place, that they leave from anywhere in (none: they leave
    /// from its place itself).
    std::optional<area_record> area;
    std::array<int, 2> facing{0, -1}; ///< the way they leave, across and down, of any length
    /// The depth line: they are drawn among the objects of layer 0 in the order of this `y`, over
    /// one of the same (none: in front of everything but words).
    std::optional<int> baseline;
};

/// A lamp of the room (format 6), whose light falls on the people near it. The lamp itself, and its
/// light on the walls and the floor, are the backdrop's.
struct lamp_record {
    std::string id;
    int x = 0, y = 0; ///< in the room's units
    std::array<std::uint8_t, 3> colour{255, 255, 255};
    int reach = 1;      ///< how far its light goes, in the room's units
    int strength = 100; ///< in per cent
    int flicker = 0;    ///< how much of its light comes and goes, in per cent (0: it burns evenly)
};

/// A lamp as it burns.
struct lamp {
    lamp_record record;
    int level = 100; ///< in per cent: a script turns it down, and off (`r.lamp`)
};

/// The scale of the actors by where they stand: `near` percent at `y` of `near_y` and below,
/// `far` at `far_y` and above, and in between in a straight line, rounded down.
struct scale_line {
    int far_y = 0, far = 100;
    int near_y = 1, near = 100;
    /// The scale at `y`, in percent.
    int at(int y) const;
};

/// A room's set file as it is read.
struct room_set {
    core::layout_space space{};
    bool space_given = false;
    std::string backdrop;  ///< a picture of `pictures/` (empty: none)
    int colour = 0; ///< what is under everything, as a layout holds a colour (colour_places.h)
    bool outline = true;   ///< a frame about what the keys or a pad chose
    std::int64_t seed = 1; ///< the room's own random numbers'
    std::vector<object_record> objects;
    /// The font of `fonts/` its words are in (format 6; empty: the game's own).
    std::string font;
    /// How strong the shadows of its people are, in per cent (format 6; none: as the game has
    /// them).
    std::optional<int> people_shadow;
    /// And how strongly the light of its lamps falls on them.
    std::optional<int> people_light;
    /// Its lamps (format 6), in the file's order.
    std::vector<lamp_record> lamps;
    /// The arrows walk the player's actor (format 6); else they go from one thing to the next.
    bool arrows_walk = false;
    /// And other keys have it jump and act on what is nearest to it (format 7).
    bool keys_play = false;
    /// The set file's format: 2 where it has anything of walking, 3 where it has entries or
    /// exits, 4 where it has windows, 5 where it has emitters, 6 where it says what the arrows do,
    /// what font its words are in or how its people are drawn, or has lamps or an object that is
    /// `scaled`, 7 where it has 3D models, a camera and a light for them, or
    /// keys that play the player's actor.
    int format = 1;
    camera_record camera;
    figure_light light;
    /// Where its actors walk (none: nowhere), its walk-behinds, its scale line and its actors.
    std::shared_ptr<const walk_map> walks;
    std::vector<walk_behind_record> walk_behinds;
    std::optional<scale_line> scale;
    std::vector<object_record> actors;
    /// Where it may be entered (format 3), in the file's order.
    std::vector<entry_record> entries;
    /// Its windows (format 4), in the file's order.
    std::vector<window_record> windows;
    /// What gives off particles in it (format 5), in the file's order.
    std::vector<emitter_record> emitters;
    /// The entry of that id (null: none).
    const entry_record* entry(std::string_view id) const;
};

/// Whether `name` is a room's or an object's name: 1 to 24 lower case letters, digits and `_`,
/// starting with a letter.
bool room_name(std::string_view name);

/// Whether a pointer over an object of this name shows no tip: the name is only spaces (the space,
/// a tab, a line break or carriage return, the no-break space, U+2000 to U+200A, the narrow
/// no-break space, the ideographic space) and invisible characters (a zero-width space, joiner or
/// non-joiner, a word joiner, a byte-order mark, a soft hyphen). The object is still pointed at and
/// clicked; only the tip's box is not drawn.
bool silent_name(std::string_view name);

/// Whether `text` is at most `most` letters (of UTF-8: the bytes that begin a character) and at
/// most four bytes a letter of them (`4 * most` bytes all told), as UTF-8 never takes more.
bool letters_within(std::string_view text, int most);

/// Whether `text` is UTF-8: each character whole, in its shortest form, no surrogate, at most
/// U+10FFFF (what a saved game, which is JSON, can hold).
bool utf8_text(std::string_view text);

/// How the ceiling of a text is said: "4000 letters (and 16000 bytes)".
std::string text_ceiling();

/// The path of the set file `name` names: `rooms/<name>.json`.
std::string set_path(std::string_view name);

/// Reads a room's set file from `text` (the file named `file`). Anything it does not know, a value
/// of the wrong kind or out of range, two objects of one id, a state that names a state the object
/// has not, and the technical ceilings, are refused, naming the file and the place.
/// (`names`: the colours the pack names, see `sequence::json_reader`.)
core::result<room_set> read_set(std::string_view text, const std::string& file,
                                const ui::colour_names* names = nullptr);

/// Reads one object from `in` (an object of a set file's `objects`, or what a script gives to make
/// one), told as being at `where` of `file`.
core::result<object_record> read_object(const nlohmann::json& in, const std::string& file,
                                        const std::string& where);

/// Reads the light on 3D models from `value`, the object at the key `light`, into `out`. False
/// where something of it is wrong, which `in` then tells.
bool read_light(sequence::json_reader& in, const nlohmann::json& value, figure_light& out);

/// Reads one actor from `in` (an actor of a set file's `actors`, or what a script gives to make
/// one).
core::result<object_record> read_actor(const nlohmann::json& in, const std::string& file,
                                       const std::string& where);

} // namespace starspeed::games::room
