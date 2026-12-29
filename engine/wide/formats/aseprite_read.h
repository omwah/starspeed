#pragma once
// Reading an Aseprite file (.ase, .aseprite) of indexed colour or in full colour: its frames as
// indices or as colours, with their durations, its tags, slices and palette. The layout of the file
// is Aseprite's own (github.com/aseprite/aseprite, docs/ase-file-specs.md); the vendored
// cute_aseprite.h reads it, behind a walk of the file that refuses what that reader cannot take
// safely.

#include "content/content.h"
#include "core/error.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace starspeed::formats {

/// The most a file may hold, refused before anything of that size is made.
struct aseprite_limits {
    int side = 4096;   ///< the widest and tallest a sprite may be
    int frames = 4096; ///< frames
    /// The pixels of the frames all told (frames times width times height), and of the cels'
    /// pixels all told (what the file's compressed cels come to when they are inflated).
    std::uint64_t pixels = 64ull * 1024 * 1024;
    std::size_t bytes = 64u * 1024 * 1024; ///< the file's size
    /// The pixels composing the frames comes to: the part on the canvas of each drawn layer's cel
    /// of each frame, all told (256 Mpx: four full layers on the largest frames).
    std::uint64_t work = 256ull * 1024 * 1024;
};

/// A tag: a named run of frames. `direction` is Aseprite's: 0 forward, 1 reverse, 2 to and fro,
/// 3 to and fro from the last frame. `repeat` is how many times it plays (0: for ever).
struct aseprite_tag {
    std::string name;
    int from = 0, to = 0;
    int direction = 0;
    int repeat = 0;
};

/// A slice's key: from frame `frame` on (to the next key), the slice is the rectangle `x`, `y`,
/// `w`, `h` of the canvas, with its pivot (from the rectangle's corner) where `has_pivot`.
struct aseprite_slice_key {
    int frame = 0;
    int x = 0, y = 0, w = 0, h = 0;
    bool has_pivot = false;
    int pivot_x = 0, pivot_y = 0;
};

struct aseprite_slice {
    std::string name;
    std::vector<aseprite_slice_key> keys; ///< as the file gives them
};

/// A layer, bottom first, and whether it is drawn into the frames: an image layer that is visible,
/// whose groups are all visible, and that is not a reference layer.
struct aseprite_layer {
    std::string name;
    bool group = false;
    bool drawn = false;
};

/// An Aseprite file, read.
struct aseprite_file {
    bool full_colour = false; ///< its frames are RGBA; the palette is a note, and may be empty
    int width = 0, height = 0;
    int transparent = 0;        ///< the palette entry that is clear
    int colours = 0;            ///< the entries the palette has (1 to 256)
    content::palette pal;       ///< its colours (the entries past `colours` black)
    std::vector<int> durations; ///< of each frame, in milliseconds
    /// Each frame, `width` by `height` indices: the drawn layers' cels laid over each other in the
    /// layers' order, a cel's pixels of the transparent entry leaving what is under them; where no
    /// cel is, the transparent entry. Layer opacity, blend modes and cels' z-index are not used.
    /// Of a file in full colour each is `width` by `height` RGBA: the cels blended over each other
    /// by their own alpha, the cel's opacity and the layer's (z-index and groups' opacity are not
    /// used).
    std::vector<content::image> frames;
    std::vector<aseprite_tag> tags;
    std::vector<aseprite_slice> slices;
    std::vector<aseprite_layer> layers;
};

/// Reads an Aseprite file of indexed colour or in full colour. A file that is neither (no Aseprite
/// file, a grey one, one in full colour with a drawn layer of another blend mode than normal, cut
/// short, with bytes after its end, a chunk out of its frame, a tilemap), or that is larger than
/// `limits` allow, is refused with what is wrong. So is a cel linked to a cel that is linked
/// itself, a palette entry with flags other than a name, an old palette chunk of more than one run,
/// and a pixel of an entry the palette has not.
core::result<aseprite_file> decode_aseprite(std::span<const std::uint8_t> file,
                                            const aseprite_limits& limits = {});

} // namespace starspeed::formats
