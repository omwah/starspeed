#pragma once
// The reader of a pack's sprites (`sprites/<name>.json` with the picture it names beside it) and of
// a talk's speaker that is a sprite (`scenes/2d/<name>.json` of kind "sprite"). The files are told
// in docs/modding/experimental/sprites.md.

#include "core/error.h"
#include "games/common/animation/sprite.h"
#include "games/wide/supply/flipbook_scene.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// The folder a pack's sprites are in.
inline constexpr std::string_view sprites_folder = "sprites/";

/// Gives the sprite `name` (`sprites/<name>.json`, or else `sprites/<name>.ase`: see
/// sprite_ase.h), read, or why not.
using sprite_loader =
    std::function<core::result<std::shared_ptr<const animation::sprite_sheet>>(const std::string&)>;

/// Reads a sprite from `text` (the file named `where`):
///
///     {"format": 1, "sheet": "ila.png",
///      "frames": [{"cut": [0, 0, 64, 96], "origin": [32, 95], "ticks": 12}, ...],
///      "tags": {"idle": {"from": 0, "to": 3, "direction": "pingpong"},
///               "talk": {"from": 4, "to": 7}},
///      "events": {"talk": {"5": "blink"}},
///      "points": {"mouth": {"at": [30, 40]}},
///      "layers": {"mouth": {"sprite": "ila_mouth", "at_point": "mouth"}},
///      "hit": "pixels"}
///
/// `sheet` is a picture beside the file, given by `load`: a palette picture (its colour 0 is
/// clear), or one in full colour with its own transparency, which may have a `dye_mask`, a
/// picture of its size whose entries (0: none) say which palette entry each pixel is dyed as. A
/// layer's sprite is given by `layers` (none: a sprite with layers is refused). A key not named, a
/// value of the wrong kind or out of range, a cut not wholly inside the sheet, a tag's frames out
/// of the sprite, a `mirror_as` or a `next` that names no tag or a tag there is already, an event
/// on a frame not in its tag, points that overlap, or a layer naming a sprite that cannot be read,
/// has layers of its own or lacks a tag it is to play, is refused, naming `where` and the place.
core::result<animation::sprite_sheet> read_sprite(std::string_view text, const std::string& where,
                                                  const sheet_loader& load,
                                                  const sprite_loader& layers);

/// Gives the first `rows` rows of the picture `file` beside a sprite (0: all of it), or why not.
using sheet_top_loader =
    std::function<core::result<content::image>(const std::string& file, int rows)>;

/// The sprite of `text` with the picture of one frame alone, the first of the tag `tag`, for a page
/// that shows a figure standing: the other frames have their places and no pictures, and the sheet
/// is unpacked only as far down as that frame. A sprite without the tag is read whole. What is
/// wrong with the other frames' cuts is found as the whole sprite is read, not here.
core::result<animation::sprite_sheet>
read_sprite_standing(std::string_view text, const std::string& where, std::string_view tag,
                     const sheet_top_loader& load, const sprite_loader& layers);

/// A picture's pixels, a row at a time from the first.
class picture_rows {
public:
    virtual ~picture_rows() = default;
    /// The next row, good until the one after it is asked for; null where it cannot be had.
    virtual const std::uint8_t* next() = 0;
};

/// A picture beside a sprite: as a loader gives it (`unpack` empty), or its size, format and
/// palette alone, with what unpacks it: `unpack` all at once, and `rows`, where it is given and
/// does not give null, a row at a time, which takes much less memory. (`unpack` is then asked only
/// where a row cannot be had, and says why.) They may be called later and on another thread.
struct opened_sheet {
    content::image about;
    std::function<core::result<content::image>()> unpack;
    std::function<std::unique_ptr<picture_rows>()> rows = {};
};

/// Opens the picture `file` beside a sprite, for its first `rows` rows (0: all), or says why not.
using sheet_opener = std::function<core::result<opened_sheet>(const std::string& file, int rows)>;

/// The sprite of `text` as `read_sprite` gives it, or with `tag` not empty as
/// `read_sprite_standing` does, but for a sheet in full colour that `open` gives with an `unpack`:
/// that is unpacked as one of its frames is first drawn (`sprite_sheet::late`). Pixels that then
/// turn out bad are told of on the console, and the frames that have them are not drawn.
core::result<animation::sprite_sheet>
read_sprite_late(std::string_view text, const std::string& where, std::string_view tag,
                 const sheet_opener& open, const sprite_loader& layers);

/// Reads a talk's speaker that is a sprite from `text` (the file named `where`):
///
///     {"kind": "sprite", "sprite": "ila", "at": [238, 176], "idle": "idle", "talk": "talk",
///      "talk_ticks": {"least": 70, "per_letter": 4, "most": 1400}}
///
/// `sprite` names `sprites/<name>.json`, given by `load`; `at` is where its origin is put on the
/// scene; `idle` and `talk` (by default "idle" and "talk") the tags it plays while it is silent and
/// while it speaks, which the sprite must have. `speaker`, `species`, `terrain` and `space` are
/// notes (`space` the size of the scene, which the plain talk page fits to its frame). With
/// `models`, `sprite` may be a 3D model too ("ships:marine"), which `load` then gives the sheet of.
core::result<animation::sprite_speaker> read_sprite_speaker(std::string_view text,
                                                            const std::string& where,
                                                            const sprite_loader& load,
                                                            bool models = false);

/// Reads the sprites that play over a terrain from the terrain's scene `text` (the file named
/// `where`; see `read_terrain_scene`, which reads the rest of it):
///
///     {"kind": "terrain", "picture": "camp.png",
///      "sprites": [{"sprite": "fire", "at": [412, 300], "tag": "idle"}]}
///
/// `sprite` names `sprites/<name>.json`, given by `load`; `at` is where its origin is put on the
/// terrain's picture; `tag` (by default "idle") the tag it plays, which the sprite must have. None
/// where the scene names none.
core::result<std::vector<animation::placed_sprite>>
read_terrain_sprites(std::string_view text, const std::string& where, const sprite_loader& load);

/// Whether `text` is a 2D scene of kind "sprite" (it is JSON, an object, and says so).
bool is_sprite_scene(std::string_view text);

} // namespace starspeed::games::supply
