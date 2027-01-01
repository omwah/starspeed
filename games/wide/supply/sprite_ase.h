#pragma once
// A sprite drawn in Aseprite: `sprites/<name>.ase` (an Aseprite file of indexed colour, on the
// game's palette, or in full colour), read by the game as it is, in place of `sprites/<name>.json`
// and its sheet; and what `starspeed-pack sprite import` writes of one (that JSON and its sheet).
// Told in docs/modding/experimental/sprites.md.

#include "core/error.h"
#include "games/common/animation/sprite.h"
#include "games/wide/supply/pack_palette.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// The name of the slice whose pivot (or, without one, middle) is the frames' origin.
inline constexpr std::string_view origin_slice = "origin";

/// The ticks of the game's clock (70 a second) of frames that last `ms` milliseconds each: each
/// frame ends at the tick nearest the moment it ends (a half rounded up), counted from the first
/// frame's start, and lasts at least one tick. So the frames come to `round(sum * 70 / 1000)`
/// ticks, unless frames shorter than a tick were each given their one; and a frame's ticks do not
/// depend on how the others round.
std::vector<int> ticks_of_milliseconds(const std::vector<int>& ms);

/// Where a sprite's frames of `width` by `height` lie on its sheet: in rows, left to right, as
/// many to a row as fit 4096 wide. None if they do not fit a sheet of 4096 by 4096.
struct frame_grid {
    int columns = 1, rows = 1;
};
std::optional<frame_grid> grid_of(int frames, int width, int height);

/// Reads `sprites/<name>.ase` (the file named `where`, `bytes`):
///
///  - each frame is the canvas, its pixels the indices (or, of a file in full colour, the colours,
///    by the layers' and cels' opacity) of its visible layers laid over each other (hidden layers,
///    reference layers and layers inside a hidden group are not drawn), its ticks from its
///    milliseconds (`ticks_of_milliseconds`), its cut where `grid_of` puts it;
///  - each tag is a tag, its direction and repeat as Aseprite has them;
///  - the slice `origin` gives the frames' origin, from each of its keys to the next: its pivot,
///    or without one its middle (rounded down); every other slice is a point, the same way, and a
///    key of no size leaves the point off its frames;
///  - of indexed colour, its transparent colour must be entry 0, the game's clear colour, and,
///  where `palette` is
///    given, every entry its palette has from 1 on must be the game's: the sprite is drawn on it.
///
/// Anything else is refused, naming `where` and what is wrong; so is a file larger than a sprite
/// may be (`sprite_limits`), before anything of that size is made.
core::result<animation::sprite_sheet> read_aseprite_sprite(std::span<const std::uint8_t> bytes,
                                                           const std::string& where,
                                                           const game_palette* palette);

/// The sheet of a sprite read from an .ase: its frames at their cuts, on its palette or in full
/// colour.
content::image sheet_of(const animation::sprite_sheet& sprite);

/// The text of `sprites/<name>.json` for a sprite read from an .ase, or made from a model, whose
/// sheet is called `sheet`: its frames, tags and points; and what an Aseprite file cannot say, from
/// `kept` (the text of a sprite's JSON there before; nothing where it is empty or not an object of
/// JSON): its `events`, `layers`, `dye_mask` and `hit`, and the `next` and `mirror_as` of each tag
/// the .ase has too. A tag of `sprite` with events of its own has those and none of the kept. With
/// `points_kept`, the points of `kept` that `sprite` has not are kept as well (an .ase has slices
/// for all of them; a model has not).
std::string sprite_json_text(const animation::sprite_sheet& sprite, const std::string& sheet,
                             std::string_view kept, bool points_kept = false);

/// The first way the frames, tags and points of `json` (a sprite's JSON, read) differ from those
/// of `ase` (the sprite's .ase, read), in words ("frame 3 is shown for 8 ticks, in the .ase 9");
/// empty if they are the same. What the import keeps (a tag's `next`, the tags `mirror_as` makes,
/// events, layers, hit) is not a difference.
std::string sprite_difference(const animation::sprite_sheet& json,
                              const animation::sprite_sheet& ase);

} // namespace starspeed::games::supply
