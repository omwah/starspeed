#pragma once
// A scene made of frames shown in turn: a flip-book, in a neutral form that needs no bytecode.

#include "content/content.h"
#include "core/error.h"
#include "formats/original/pan.h"

#include <functional>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The most frames a sheet is cut into, entries in a loop, and ticks a frame is shown: a reader's
/// bounds.
constexpr std::size_t flipbook_most_frames = 250;
constexpr std::size_t flipbook_most_loop = 256;
constexpr int flipbook_most_ticks = 255;

/// Gives the picture `file` (a plain name of the scene's folder): an indexed picture, or why not.
using sheet_loader = std::function<core::result<content::image>(const std::string& file)>;

/// Reads a flip-book scene from `text` (the file named `where`):
///
///     {"kind": "speaker", "picture": "face.png", "at": [640, 20],
///      "frames": [[0, 0, 640, 640], [640, 0, 640, 640]], "loop": [0, 1], "ticks_a_frame": 18}
///
/// `picture` is a palette picture holding the frames (its colour 0 is clear), `frames` the
/// rectangles of it that are the frames, `loop` the order they are shown in, each for
/// `ticks_a_frame` ticks of the game's clock, over and over, and `at` where the frames' top left
/// corners are put on the scene's picture. `kind` (only "speaker"), `speaker`, `species`,
/// `terrain`, `space` and `frame_size` are notes the reader checks for their kind and does not
/// use. The scene is made as the animation the screens run (the same type the original's scenes
/// are), so that conversations and the ending show it as they show an original's.
///
/// A key not named, a value of the wrong kind or out of range, a frame that is not wholly inside
/// the picture, a loop that names a frame there is not, or a picture that is not a palette picture
/// is refused, naming `where` and the place. With `full_colour` the picture may be an RGB or RGBA
/// one too, whose alpha says what is clear: its frames are then RGBA, and the scene has no colours.
core::result<formats::pan_file> read_flipbook_scene(std::string_view text, const std::string& where,
                                                    const sheet_loader& load,
                                                    bool full_colour = false);

/// Reads a terrain scene from `text` (the file named `where`) and gives its picture:
///
///     {"kind": "terrain", "picture": "hall.png", "at": [0, 0], "size": [1920, 680]}
///
/// `picture` is a palette picture or one in full colour (RGB or RGBA, which has no palette), a
/// plain name of the scene's folder; `kind` (only "terrain") and `picture` are needed. `system`,
/// `space`, `at`, `size` and `turns` (runs of `first`, `count` and `way`, which the translator's
/// layout carries too) are notes the reader checks for their kind and does not use, and
/// `sprites` is read by `read_terrain_sprites` (sprite_json.h). A key not named, a value of the
/// wrong kind or out of range, or a picture that has no colours (a grey one) is refused, naming
/// `where` and the place.
core::result<content::image> read_terrain_scene(std::string_view text, const std::string& where,
                                                const sheet_loader& load);

} // namespace starspeed::games::supply
