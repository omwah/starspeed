#pragma once
// starspeed-pack: the checks and the scaffold of a pack (a game made of files), which judge a pack
// by the code that loads it.

#include "core/error.h"

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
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
/// What the padding of a `contain` is: entry 0 (clear, which the game does not draw), or black
/// (the allowed entry nearest to black, which it does).
enum class picture_pad { clear, black };

/// What `starspeed-pack picture` is asked.
struct picture_options {
    /// The palette the picture is written on: a palette picture of the pack, or a `.json` list of
    /// `[red, green, blue]` (entry 0 first).
    std::filesystem::path palette;
    int width = 0, height = 0; ///< the size asked for; 0 keeps the picture's own
    picture_fit fit = picture_fit::contain;
    picture_pad pad = picture_pad::clear;
    /// The entries a pixel that is not clear may take, as runs `{first, last}` from 1 to 255.
    std::vector<std::pair<int, int>> entries{{1, 239}};
    bool dither = false; ///< ordered dithering, off unless asked for
};

/// The runs of entries a command line gives as `1-239` or `1-63,96-215`; none if the text is not
/// that, or names entry 0 (which is clear) or an entry above 255.
std::optional<std::vector<std::pair<int, int>>> parse_entry_runs(const std::string& text);

/// Reads the PNG `in` (palette, grey, full colour or with alpha), scales it by area averaging to
/// the size asked for, maps each pixel that is not clear to the nearest allowed entry of the
/// palette, and writes `out` as an 8-bit palette PNG carrying all 256 entries of that palette.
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

/// Runs the tool with the arguments after its name; the problems and the usage are written to
/// `out` and `err`. Returns the exit status: 0 clean, 1 problems, 2 usage.
int run(const std::vector<std::string>& args, std::ostream& out, std::ostream& err);

} // namespace starspeed::tools::pack
