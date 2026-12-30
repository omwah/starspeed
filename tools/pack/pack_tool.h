#pragma once
// starspeed-pack: the checks and the scaffold of a pack (a game made of files), which judge a pack
// by the code that loads it.

#include "content/content.h"
#include "core/error.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

/// One thing wrong with a pack, told as `file: place: what`. A warning is told as `warning: file:
/// place: what`: the game still runs with it (words that will be cut off, a file nothing reads),
/// and it does not make the check fail.
struct problem {
    std::string file;  ///< the file, as a path in the pack
    std::string place; ///< where in it (a key, a page, a node), or "(file)" for the whole of it
    std::string what;  ///< what is wrong
    bool warning = false;
    friend bool operator==(const problem&, const problem&) = default;
};

/// The line a problem is printed as.
std::string format(const problem& p);

/// Whether any of `found` is a fault and not only a warning.
bool has_errors(const std::vector<problem>& found);

/// What more `check_pack` is asked to look at.
struct check_options {
    /// With `unused`: the files of runs of the game, as `starspeed --trace-files` writes them (a
    /// walk, and the recordings the pack's tests play). A file of the pack that none of them read
    /// is then a warning.
    std::vector<std::filesystem::path> traces;
    bool unused = false;
};

/// Checks the pack in `dir`: its manifest and every data file the pack readers know are read by
/// the readers the game uses, and what the game would find only later is looked for (names that
/// lead nowhere, pictures and fonts that do not decode, conversations whose parts cannot be
/// reached, words wider than their place). Empty when there is nothing to say; a warning is not
/// a fault (see `problem`).
std::vector<problem> check_pack(const std::filesystem::path& dir);
std::vector<problem> check_pack(const std::filesystem::path& dir, const check_options& options);

/// What the encounters of a pack can be made of.
struct encounter_facts {
    struct place {
        std::string system; ///< what files call it (its id, else its name)
        int cluster = 0;
        std::string name; ///< what the game shows
    };
    struct kind {
        std::string name;
        long long size = 0; ///< the radius, in units
        int most = 0;       ///< how many one fight can have (0: any number)
    };
    struct species {
        std::string name;
        std::vector<kind> kinds; ///< empty: its script places no ships
    };
    struct bay {
        std::string name;
        std::vector<std::vector<std::string>> sockets; ///< the item ids each socket takes
    };
    std::vector<place> systems;
    std::vector<species> peoples;
    std::vector<bay> bays;
    long long player_radius = 0;
    bool has_hull = false, has_thrust = false, has_gravity = false;
};

/// One body of a star system on its map: whole units from the middle of the space, across, ahead
/// and up.
struct body_fact {
    std::string id; ///< `sys.world`, `sys.second` or `sys.sun`
    std::array<int, 3> place{};
    long long radius = 0;
};

/// Places of bodies by id, as `bodies/<name>.json` and an encounter give them.
using body_places = std::map<std::string, std::array<int, 3>, std::less<>>;

/// The checker's rules for encounters on their own, with the pack's game loaded once: for a
/// program that changes one and wants to know what is wrong with it.
class encounter_checker {
public:
    explicit encounter_checker(const std::filesystem::path& dir);
    ~encounter_checker();
    encounter_checker(const encounter_checker&) = delete;
    encounter_checker& operator=(const encounter_checker&) = delete;

    const encounter_facts& facts() const;
    /// The bodies the pack's scenery gives the system named `system` (the case does not count),
    /// those of `moved` standing where it says. None where the system shows none.
    std::vector<body_fact> bodies(const std::string& system, const body_places& moved);
    /// What is wrong with `text` as the pack's file `path` (`encounters/<name>.json` or
    /// `bodies/<name>.json`).
    std::vector<problem> check(const std::string& path, std::string_view text);

private:
    struct held;
    std::unique_ptr<held> held_;
};

/// Checks the files of the pack in `dir` against the provenance ledger in `ledger` (see
/// docs/modding/experimental/pack-tool.md): every shipped file is listed with its hash, a licence
/// the ledger allows and what made it.
std::vector<problem> check_provenance(const std::filesystem::path& dir,
                                      const std::filesystem::path& ledger);

/// Writes the smallest pack that starts into `dir`, which must be empty or not yet there.
core::result<void> scaffold_pack(const std::filesystem::path& dir);

/// How `starspeed-pack picture` fits a picture into the size asked for.
enum class picture_fit {
    contain, ///< the whole picture, at its own proportions, centred; the rest is padding
    stretch, ///< the whole picture, made exactly the size asked for
};
/// What the padding of a `contain` is: clear, which the game does not draw (entry 0 on a palette),
/// or black, which it does (on a palette, the allowed entry nearest to it).
enum class picture_pad { clear, black };

/// What `starspeed-pack picture` is asked.
struct picture_options {
    /// The palette the picture is written on: a palette picture of the pack, or a `.json` list of
    /// `[red, green, blue]` (entry 0 first). Empty: the picture is written in full colour.
    std::filesystem::path palette;
    int width = 0, height = 0; ///< the size asked for; 0 keeps the picture's own
    picture_fit fit = picture_fit::contain;
    picture_pad pad = picture_pad::clear;
    /// The entries a pixel that is not clear may take, as runs `{first, last}` from 1 to 255.
    std::vector<std::pair<int, int>> entries{{1, 239}};
    bool entries_given = false; ///< the command line names them
    bool dither = false;        ///< ordered dithering, off unless asked for
};

/// The runs of entries a command line gives as `1-239` or `1-63,96-215`; none if the text is not
/// that, or names entry 0 (which is clear) or an entry above 255.
std::optional<std::vector<std::pair<int, int>>> parse_entry_runs(const std::string& text);

/// Reads the PNG `in` (palette, grey, full colour or with alpha), scales it by area averaging to
/// the size asked for, and writes `out` in full colour with its alpha. With a palette, maps each
/// pixel that is not clear to the nearest allowed entry of it, and writes `out` as an 8-bit palette
/// PNG carrying all 256 entries of that palette.
/// Returns the line that says what was written.
core::result<std::string> convert_picture(const std::filesystem::path& in,
                                          const std::filesystem::path& out,
                                          const picture_options& options);

/// Tells, for each picture of the pack in `dir` (the .png files of `pictures/` and `scenes/`),
/// which is not a palette picture and which has a palette other than the pack's. The pack's is
/// that of `reference` (a picture of the pack, or a path), or without one that of the picture
/// behind the menus.
core::result<std::string> palette_report(const std::filesystem::path& dir,
                                         const std::filesystem::path& reference);

/// Writes into `out`, as PNG files, every picture cut the pack in `dir` uses (the trading page's
/// pieces and item pictures, the talk page's button sprites, each frame of a speaker scene, and
/// each terrain's picture), each scaled up 2 times by nearest neighbour (a terrain: to 640 wide),
/// and `contact.png` that tiles them on a mid grey ground. Returns one line for each cut: its
/// rectangle, the place it is drawn into, and whether the two sizes agree; a cut that lies outside
/// its picture is told as not drawn, and no file is written for it.
core::result<std::string> write_cuts(const std::filesystem::path& dir,
                                     const std::filesystem::path& out);

/// What `starspeed-pack folders` is asked.
struct folders_options {
    bool fix = false; ///< move each file that has one place to go
    bool all = false; ///< also tell (as notes) of the folders of the pack's own
    /// Ledgers beyond the pack's `ASSETS.toml` and `ledger/*.toml` whose paths follow a move,
    /// their paths read from the pack's folder.
    std::vector<std::filesystem::path> ledgers;
};

/// Finds the JSON files of the pack (and of each mod it bundles) in `dir` that lie in the wrong
/// folder, by what they hold (see docs/modding/experimental/pack-tool.md, "Files in the wrong
/// folder"), and tells them to `out`; with `fix`, moves each that has one place to go. Returns
/// the exit status: 0 when nothing is misplaced or unclear (after the moves, with `fix`), 1
/// otherwise, 2 for a folder or ledger that is not there.
int find_folders(const std::filesystem::path& dir, const folders_options& options,
                 std::ostream& out, std::ostream& err);

/// A JSON file of a pack (or of a mod it bundles) that the folder judgement tells of.
struct folder_finding {
    std::string file;   ///< as a path in the pack (`mods/x/...` for a bundled mod's)
    bool error = false; ///< misplaced, or directly in `scenes/`; else a warning
    std::string what;   ///< what is said of it
};

/// The folder judgement `starspeed-pack folders` makes of the pack in `dir` (without --all), one
/// finding for each file it tells of, for `check`. A file left directly in `scenes/` is told as
/// the launcher refuses it.
std::vector<folder_finding> judge_folders(const std::filesystem::path& dir);

/// What `starspeed-pack sprite import` is asked.
struct sprite_import_options {
    std::filesystem::path out; ///< the folder written into; empty: the Aseprite file's own
    /// The palette the sprite is held to (a palette picture, or a `.json` list of colours); empty:
    /// the pack's, where the file is in a pack's `sprites/` folder (that of the picture behind its
    /// menus), else none (its own palette is taken).
    std::filesystem::path palette;
    bool ledger = false; ///< also give the provenance ledger's entries of the files written
    std::string licence; ///< the licence those entries name
};

/// Reads the Aseprite file `ase` as the game reads `sprites/<name>.ase` and writes the same sprite
/// as `<name>.json` and its sheet `<name>.png`; the `events`, `layers` and `hit` of a
/// `<name>.json` there before are kept. What is written is read first as the game reads it, and
/// nothing is written where it cannot be. Returns the lines that say what was written (and the
/// ledger's entries, where asked).
core::result<std::string> import_sprite(const std::filesystem::path& ase,
                                        const sprite_import_options& options);

/// What `starspeed-pack room import` is asked.
struct room_import_options {
    std::filesystem::path out; ///< the folder written into; empty: the Tiled file's own
    /// The palette the backdrop is held to (a palette picture, or a `.json` list of colours);
    /// empty: the pack's, where the Tiled file is in a pack's `rooms/` folder, else none (the
    /// backdrop need only be a palette picture).
    std::filesystem::path palette;
    /// Whether the backdrop is a palette picture and not one in full colour, as where the map's
    /// property `paletted` is true.
    bool paletted = false;
    bool ledger = false; ///< also give the provenance ledger's entry of the file written
    std::string licence; ///< the licence that entry names
    /// The most bytes of the picture the map's tiles are drawn into (a technical ceiling).
    std::uintmax_t most_drawn_bytes = 64u << 20;
};

/// What a Tiled map makes of a room: its set file's text, as `room import` writes it.
struct tiled_room {
    std::string name;               ///< the room's (the Tiled file's name, without `.tmj`)
    std::string text;               ///< the set file
    std::vector<std::string> notes; ///< what is told beside it (a backdrop of another size)
    std::vector<std::string> kept;  ///< the keys kept from the set file there before, each told
    std::string backdrop_from;      ///< the backdrop's picture as found, or empty
    bool backdrop_in_full_colour = false; ///< that picture was judged, and is in full colour
    /// The backdrop drawn from the map's tile layers (none: it has none, or `draw_tiles` is off).
    std::optional<content::image> drawn;
    std::string drawn_name; ///< its name in `pictures/`, without `.png`; empty with no tile layers
    std::vector<std::filesystem::path> drawn_from; ///< the tilesets and pictures it is drawn from
    bool asks_paletted = false;                    ///< the map's property `paletted` is true
};

/// What `room_from_tiled` is given beside the map's text.
struct tiled_context {
    std::filesystem::path file;                ///< the Tiled file (its folder finds the backdrop)
    std::string shown;                         ///< the file as it is told in messages
    std::optional<std::filesystem::path> pack; ///< the pack it lies in, if any
    /// The set file there before (none: there is none), whose hand-written states are kept; one
    /// that cannot be read refuses the import, which would lose them.
    std::optional<std::string> kept_from;
    std::string kept_shown; ///< that file as it is told in messages
    /// Whether the backdrop is a palette picture, and the map's tiles are drawn on the palette, as
    /// where the map's property `paletted` is true. Else it may be in full colour, and the tiles
    /// are drawn so.
    bool paletted = false;
    /// Whether the backdrop's picture is read and judged (a palette picture on `palette`, or, but
    /// where `paletted`, one in full colour).
    bool judge_backdrop = true;
    /// Whether the map's tile layers are drawn (`tiled_room::drawn`), which reads its tilesets.
    bool draw_tiles = true;
    std::optional<content::palette> palette; ///< the game's palette, where it is known
    std::string palette_from;                ///< where it was found, in words
};

/// Reads a Tiled map exported as JSON (`text`) and makes the set file of a room from it, read
/// back by the game's own reader of set files; why not, naming the map's layer and object. See
/// docs/modding/experimental/tiled-rooms.md.
core::result<tiled_room> room_from_tiled(std::string_view text, const tiled_context& context);

/// Reads the Tiled map `tiled` (a `.tmj`, or a `.json` Tiled exported) and writes the room's set
/// file `<name>.json` it makes, in its own folder or `options.out`, and with it the backdrop its
/// tile layers are drawn into, where it has any (in `pictures/`, or `options.out`). Returns the
/// lines that say what was written (and the ledger's entry, where asked).
core::result<std::string> import_room(const std::filesystem::path& tiled,
                                      const room_import_options& options);

/// What `starspeed-pack room preview` is asked.
struct room_preview_options {
    std::filesystem::path out; ///< the picture written; empty: `<name>_preview.png` here
    int scale = 2;             ///< output pixels to a unit of the room, 1 to 4
    bool paletted = false;     ///< a map is drawn as `room import --paletted` would write it
};

/// Draws the room of the set file (or Tiled map) `room` over its backdrop: its walkable areas
/// and holes, objects' areas, hotspots, exits, entries, walk-behinds, baselines and scale line,
/// in colours of their own with small labels, and writes it as a full-colour PNG. Returns the
/// line that says what was written.
core::result<std::string> preview_room(const std::filesystem::path& room,
                                       const room_preview_options& options);

/// Runs the tool with the arguments after its name; the problems and the usage are written to
/// `out` and `err`. Returns the exit status: 0 clean, 1 problems, 2 usage.
int run(const std::vector<std::string>& args, std::ostream& out, std::ostream& err);

} // namespace starspeed::tools::pack
