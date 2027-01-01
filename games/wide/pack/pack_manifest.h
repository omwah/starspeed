#pragma once
// A pack: a game made of files, in a directory with a `game.toml` that says what it is.

#include "core/error.h"
#include "input/input.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::pack {

/// What a game says of how it is shown (the `[display]` table of `game.toml`).
struct pack_display {
    static constexpr int smallest = 160, largest = 7680; ///< what `width` and `height` may be
    /// The game's reference picture, in pixels: the window is this size (or a percent of it) and
    /// shows the picture whole, with bars where its shape is not the picture's.
    int width = 320, height = 200;
    /// Whether the game is drawn in true colour (see the presentation): each screen's space is then
    /// shown at the whole pixels to a unit that fill the reference picture. A game that does not
    /// say is, unless it runs on an original game's module (`original_module_ids`).
    bool truecolour = false;
    /// Whether a soft font (see `read_font_atlas`) is drawn with blended edges (`soft_text`,
    /// default true; false draws such a font's bits, as any other font is drawn). Only a truecolour
    /// game's pictures can blend.
    bool soft_text = true;
    /// Whether the window shows the picture filtered where it is scaled (`smooth`, default
    /// false: the pixels are kept as they are, each as a block).
    bool smooth = false;
    /// Whether the game has a `[display]`. One that has none is shown in the original games' window
    /// (a multiple of 320 by 200), and its default pages have their pixels' shape.
    bool own_size = true;
    friend bool operator==(const pack_display&, const pack_display&) = default;
};

/// What `game.toml` says.
struct pack_manifest {
    std::string
        id; ///< the pack's name for saves and files: lower-case letters, digits, '-' and '_'
    std::string name;   ///< what the player is shown
    /// The pack format the game says it needs (`format`; 0 where it does not say).
    int format = 0;
    /// The module the game runs on (`module` in the file): the common one, or one the program
    /// lists as one a game may run on. (Not called `module`, which C++20 compilers may take for the
    /// start of a module.)
    std::string runs_on;
    /// The game's own script (`script`): a Lua file in the pack, run as a mod of the game's that is
    /// always on (empty: none).
    std::string script;
    /// The most instructions one call into a script may run (`script_instructions`; 0, where the
    /// file does not say: no limit). It holds for the game's script, the mods it bundles and the
    /// player's mods over it.
    std::uint64_t script_instructions = 0;
    static constexpr std::int64_t fewest_script_instructions = 10'000;
    /// The mods the game bundles (`mods`): directories in the pack, each with a `mod.toml`, that
    /// are mounted and enabled at launch.
    std::vector<std::string> bundled_mods;
    /// Whether the game has its own rules (`own_rules`): it then gives every number of
    /// `rules/numbers.json`, and a rule of the original games that its modules do not replace stops
    /// the program when it is reached.
    bool own_rules = false;
    /// The subsystems the game has (`subsystems`: a list of names, any of `chart`, `travel`,
    /// `ship`, `fights`, `trade`, `mining`, `talks`, `ending`). Without the key the game has all
    /// eight; a game may list none. A subsystem that needs another (`fights` needs `ship`, `mining`
    /// needs `trade`) cannot be listed without it.
    std::optional<std::vector<std::string>> subsystems;
    /// The options of the game (the tables of the file other than the reserved ones), as the JSON
    /// of a `game.json`.
    std::string options;
    /// How the game is shown, if it says (`[display]`): without it, the window is the original
    /// games': 320 by 200 and a multiple of it.
    std::optional<pack_display> display;
    /// The keys and buttons the game gives the program's own actions by default (`[bindings]`, in
    /// the settings file's form); an action given none has no key until the player gives it one.
    input::bindings bindings;
    /// The keys and buttons the game means several of its actions to have (`[shared_keys]`: a
    /// code's list of actions): nothing warns of those.
    std::map<input::input_code, std::vector<std::string>> shared_keys;
    /// The id a saved game of this pack says it is for.
    std::string build_id() const { return "pack:" + id; }
};

/// The name of the file that makes a directory a pack.
inline constexpr const char* manifest_file = "game.toml";

/// The pack format this program reads, up to and including: a pack may say `format = N` in its
/// `game.toml` for the format it needs. It is raised when a pack can hold something an earlier
/// program would not read; `docs/modding/experimental/packs.md` lists the formats.
inline constexpr int pack_format = 13;

/// The pack format that brought sprites (`sprites/`) and a talk's speaker that is one (a scene of
/// `scenes/2d/` of kind "sprite"): a pack that has them needs it, as a starspeed from before reads
/// such a pack without them and says nothing.
inline constexpr int sprites_format = 3;

/// The pack format that brought rooms (`rooms/`, and the scripts' `ss.room`): a pack that has them
/// needs it, as a starspeed from before reads such a pack, switches its script off at `ss.room`
/// and leaves its rooms out, saying only that in its log.
inline constexpr int rooms_format = 4;

/// The pack format that brought walking in rooms (a set file of `rooms/` of format 2: walkable
/// areas, walk-behinds, a scale line, actors): a pack that has it needs it, as a starspeed from
/// before refuses such a set file only as the room is entered, in the middle of the game.
inline constexpr int walking_format = 5;

/// The pack format that brought entering rooms by their entries and leaving them by exits, saving
/// in them, the trade page over them and a conversation's `room_state:` (a set file of `rooms/` of
/// format 3, a menu line or a sequence step that enters a room, `room:<name>:<entry>`,
/// `room_state:`, and a room inside a checkpoint in `rules/saving.json`): a pack that has any of
/// them needs it, as a starspeed from before refuses such a set file as the room is entered, and a
/// menu, a sequence or a `rules/saving.json` that has them as the game starts.
inline constexpr int room_exits_format = 6;

/// The pack format that brought the trading table's refusals (`rules/trade_refusals.json`): a
/// pack that has the file needs it, as a starspeed from before leaves the file unread and trades
/// what the pack means it not to. The same format brought `pilot.json`, `content/stand_ins.json`, a
/// talk layout's `live_call`, and the room keys `outline` and, of an actor, `pilot`.
inline constexpr int trade_refusals_format = 7;

/// The pack format that brought the places of a system's bodies (`bodies/`, and `bodies.<id>.place`
/// of an encounter): a pack that has either needs it, as a starspeed from before leaves `bodies/`
/// unread and refuses such an encounter.
inline constexpr int body_places_format = 7;

/// The pack format that brought the scripts' forms (a page of the kind "form", with
/// `layouts/controls/` and `layouts/control_skins/`): a pack that has one needs it, as a starspeed
/// from before switches its script off as the page opens.
inline constexpr int forms_format = 7;

/// The pack format that brought the windows of rooms (a set file of `rooms/` of format 4): a pack
/// that has one needs it, as a starspeed from before refuses the set file as its room is entered.
inline constexpr int room_windows_format = 7;

/// The pack format that brought lighting (`content/lighting.json`): a pack that has the file needs
/// it, as a starspeed from before leaves the file unread.
inline constexpr int lighting_format = 8;

/// The pack format that brought the emitters of rooms (a set file of `rooms/` of format 5): a pack
/// that has one needs it, as a starspeed from before refuses the set file as its room is entered.
inline constexpr int room_emitters_format = 8;

/// The pack format that brought textures (`textures/textures.json`, and `texture`, `marks`, `areas`
/// and `same_as` in `content/model_looks.json`): a pack that has them needs it, as a starspeed from
/// before refuses such looks.
inline constexpr int textures_format = 9;

/// The pack format that brought the star map in three dimensions (`"mode": "space"` in
/// `layouts/chart.json`): a pack that has it needs it, as a starspeed from before refuses the mode.
inline constexpr int star_map_format = 10;

/// The pack format that brought even light on meshes (`smooth` in a list of `models/`) and a
/// texture's `strength` past 100 in `content/model_looks.json`: a pack that has either needs it, as
/// a starspeed from before refuses the list or the looks.
inline constexpr int even_light_format = 10;

/// The pack format that brought sprites in full colour (a sheet of `sprites/` that is an RGB or
/// RGBA PNG, with its `dye_mask`, or an Aseprite file in full colour): a pack that has one needs
/// it, as a starspeed from before refuses the sprite only as its room is entered.
inline constexpr int full_colour_sprites_format = 11;

/// The pack format that brought `rules/new_game.json` (where a new game starts) and a room that is
/// a checkpoint itself in `rules/saving.json`: a pack that has either needs it, as a starspeed from
/// before leaves the first unread and refuses the second.
inline constexpr int new_game_format = 11;

/// The pack format that brought a menu page's and the window pages' picture in full colour
/// (`full_colour` of menus.json and layouts/window_pages.json), a talk's terrain in full colour and
/// the sprites of a terrain.
inline constexpr int full_colour_views_format = 11;

/// The pack format that brought pictures in full colour with no palette picture beside them: the
/// cockpit's, its dials', a craft's panel and the target's bracket, and the cockpit's `glows`; and
/// colours of the cockpit, its radar and the effects of blows that are no palette entries. A
/// pack that has one needs it, as a starspeed from before refuses the pack.
inline constexpr int full_colour_alone_format = 12;

/// The pack format that brought what moves in a 3D model: a body's `animate` in `scenes/3d/`, the
/// scripts' `animate`, `turn_part`, `slide_part`, `wait_clip` and `wait_part`, a timeline's clip of
/// the kind "animate", and the `node` of a lamp or an emitter in `content/model_looks.json`. A pack
/// that has one needs it, as a starspeed from before refuses the set or the looks, and stops the
/// scene at the call. The same format brought the actions a room runs (`r.action`), at which one
/// from before ends the room.
inline constexpr int animation_format = 13;

/// The pack format that brought the data files of a pack's own (`data/`), which its scripts read
/// with `ss.data`: a pack whose scripts do needs it, as a starspeed from before has no such call
/// and switches the script off at it.
inline constexpr int data_files_format = 13;

/// The pack format that brought the file of a pack's colours (`colours.json`): a pack that has it
/// needs it, as a starspeed from before leaves the file unread.
inline constexpr int colours_format = 11;

/// The pack format that brought parts of glass (`glass` in `content/model_looks.json`): a pack that
/// has one needs it, as a starspeed from before refuses the looks.
inline constexpr int glass_format = 11;

/// The pack format that brought balls painted from a picture in full colour, and their `ball_night`
/// (a list of `models/`): a pack that has either needs it, as a starspeed from before draws the
/// mesh in the ball's place and refuses a list with the key.
inline constexpr int full_colour_balls_format = 11;

/// The pack format that brought a game's own default keys (`[bindings]` in `game.toml`): a pack
/// that has them needs it, as a starspeed from before takes the table for one of the game's options
/// and refuses it.
inline constexpr int bindings_format = 11;

/// The pack format that brought the keys a game means its actions to share (`[shared_keys]` in
/// `game.toml`): a pack that has them needs it, as a starspeed from before takes the table for one
/// of the game's options and refuses it.
inline constexpr int shared_keys_format = 11;

/// The pack format that brought the set files of `rooms/` of format 6 (what the arrows do, and
/// what else came with it): a pack with one needs it, as a starspeed from before refuses the set
/// file as its room is entered.
inline constexpr int room_arrows_format = 11;

/// The pack format that brought the weapons a game leaves out (`without` of
/// `rules/fight_shape.json`): a pack that has it needs it, as a starspeed from before refuses the
/// file.
inline constexpr int weapons_left_out_format = 11;

/// The pack format that brought a game's own limit on its scripts' calls (`script_instructions` in
/// `game.toml`): a pack that has it needs it, as a starspeed from before refuses the key.
inline constexpr int script_instructions_format = 11;

/// The most mods a game may bundle.
inline constexpr std::size_t most_bundled_mods = 16;

/// Whether `path` names a file or directory inside the pack: relative, with no `..`, no drive or
/// backslash, and not long.
bool stays_in_pack(std::string_view path);

/// Reads the text of a `game.toml`. Its keys are `id`, `name`, `api` (which must be 1), `format`
/// (the pack format the game needs, a whole number from 1, read first: one above `pack_format` is
/// refused as needing a newer starspeed), `module`, `script`, `script_instructions` (a whole
/// number from 10000), `mods`, `subsystems` and `own_rules` (true or false), the table `display`
/// (`width` and `height` from 160 to 7680, `truecolour`, `soft_text` and `smooth`), the table
/// `bindings` (as the settings file has it: a list of codes for each action), and the tables of the
/// game's options, named as the tables of a `game.json` are. Anything else, or a missing `id`,
/// `name` or `api`, is refused. `module` may name the common module or one of `game_modules` (the
/// built-in modules the program lets a game run on).
core::result<pack_manifest> read_pack_manifest(std::string_view text,
                                               std::span<const std::string_view> game_modules = {});

} // namespace starspeed::games::pack
