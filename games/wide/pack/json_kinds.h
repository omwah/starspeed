#pragma once
// Which kind of pack file a JSON file is, told two ways: by where it lies (the paths the program
// reads) and by what it holds (the keys of the reader of each kind). `starspeed-pack folders` uses
// it to find a file in the wrong folder and say where it goes (see
// docs/modding/experimental/pack-tool.md, "Files in the wrong folder"). Nothing here reads or
// writes a file.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::pack {

/// What a key's value must be for a file to be of a kind.
enum class json_value {
    any,     ///< anything
    object,  ///< an object
    array,   ///< a list of anything
    objects, ///< a list of objects
    arrays,  ///< a list of lists
    string,  ///< a text
    integer, ///< a whole number
    number,  ///< a number
    boolean, ///< true or false
    constant ///< one text (`constant` of the key)
};

/// A key the reader of a kind takes.
struct json_kind_key {
    std::string name;
    json_value value = json_value::any;
    std::string constant; ///< the text a `constant` key holds
};

/// A kind of pack JSON file: what its reader takes, and where the program reads it.
struct json_kind {
    std::string name;   ///< short, as tests and messages name it: "sequence", "3d scene"
    std::string what;   ///< as a line says it: "a sequence", "the species' prices"
    std::string schema; ///< its schema in docs/modding/schemas, or empty for a reader without one
    /// Where the program reads it: a path (`menus.json`), or a folder and `*` for the file's own
    /// name (`sequences/*.json`), `#` for a number (`clusters/#.json`), `**/` for any folders
    /// below (`pictures/**/*.cuts.json`). The first is where a file of the kind is moved to,
    /// but a fixed path whose file name is not the file's own gives way to a by-name home.
    std::vector<std::string> homes;
    bool list = false; ///< a list of objects (the keys are its entries'), not an object
    std::vector<std::string> required; ///< keys that must all be there
    std::vector<std::string> one_of;   ///< keys of which at least one must be there
    std::vector<json_kind_key> keys;   ///< every key its reader takes
    /// Its reader takes keys it does not list (a table by item or species names, a picture's
    /// cuts): a file is judged as of this kind only where the program reads one, never moved
    /// to it.
    bool open = false;
    bool notes = false; ///< keys starting with `_` are notes the reader passes over
};

/// Every kind of pack JSON file the program reads, and the 3D scene's set file.
const std::vector<json_kind>& json_kinds();

/// The kind called `name`, or null.
const json_kind* find_json_kind(std::string_view name);

/// The schemas of docs/modding/schemas that are not of pack JSON files (`game.toml`, a ledger).
const std::vector<std::string>& schemas_of_other_files();

/// The kinds the program reads at `path` (a path in the pack, with `/`): none for a path no
/// reader opens. More than one where a folder holds two kinds (`dialog/`: the conversations'
/// list and the conversations).
std::vector<const json_kind*> kinds_of_place(std::string_view path);

/// How well a file fits a kind.
struct json_fit {
    const json_kind* kind = nullptr;
    /// It has a key no other kind takes with such a value (or a value only this kind gives that
    /// key), or it has every key the kind needs and fits no other kind. A weak fit has only keys
    /// other kinds share (`space`, `shape`, `picture`...).
    bool strong = false;
};

/// The kinds (not `open` ones) whose keys the file `text` fits: empty if it is not JSON or fits
/// none.
std::vector<json_fit> kinds_of_content(std::string_view text);

/// Whether `text` fits `kind`: its shape, the keys it needs, and no key its reader does not take,
/// each holding a value of the right sort. An `open` kind needs only the shape.
bool fits_kind(const json_kind& kind, std::string_view text);

/// Whether a key of `kind` alone tells a file is of that kind (no other kind takes the key with
/// a value of that sort).
bool telling_key(const json_kind& kind, std::string_view key);

/// Where a file of `kind` at `path` goes: its first home, with the file's own name for a by-name
/// home. None when the name cannot be one there (not a number for `clusters/#.json`).
std::optional<std::string> home_of(const json_kind& kind, std::string_view path);

/// A home as a line tells it: `clusters/<number>.json`, `sequences/<name>.json`.
std::string home_words(std::string_view home);

/// Whether `path` lies where the folder judgement looks (the pack's own top-level files and the
/// folders the program reads), rather than in a folder of the pack's own (`tools/`, `lua/`...).
bool judged_place(std::string_view path);

/// The folder the 2D scenes (the flip-books, terrains and the ending's scene) are read from, with
/// the pictures they name.
inline constexpr std::string_view scenes_2d = "scenes/2d/";

/// Whether `path` is a JSON file directly in `scenes/`, where the program read the picture
/// scenes before they went to `scenes/2d/`.
bool in_old_scenes_folder(std::string_view path);

/// What the folder judgement says of one file.
struct json_verdict {
    enum class rule {
        not_json,     ///< not JSON: not judged here
        right,        ///< read where it is, as the kind it is
        misplaced,    ///< exactly one kind fits it strongly, and it is not where that kind is read
        unclear,      ///< more than one kind fits it, or only one and weakly: never moved
        unlike_place, ///< read where it is, but it does not fit that kind
        unknown,      ///< nothing reads it where it is, and it fits no kind
    };
    rule found = rule::not_json;
    std::vector<const json_kind*> place;   ///< the kinds read where it is
    std::vector<const json_kind*> kinds;   ///< `misplaced`: the kind; `unclear`: the kinds
    std::optional<std::string> target;     ///< `misplaced`: where it goes, if it can be named
    bool error = false; ///< misplaced, or anything in the old `scenes/` folder
};

/// Judges the file at `path` (in the pack, with `/`) holding `text`.
json_verdict judge_json_file(std::string_view path, std::string_view text);

/// The line a verdict is told in (without the `error: ` or `warning: `), or empty for a file in
/// its right place or not JSON. `picture`, for a 2D scene that takes its picture along.
std::string verdict_words(std::string_view path, const json_verdict& verdict,
                          std::string_view picture = {});

/// What a 2D scene left in the old `scenes/` folder is told (its picture's name, if it names
/// one): where it goes and the command that moves it.
std::string old_scene_words(std::string_view path, std::string_view picture);

/// The picture a 2D scene (`text`) names, from its own folder: empty if it names none.
std::string scene_picture(std::string_view text);

} // namespace starspeed::games::pack
