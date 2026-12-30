#pragma once
// Sprites in full colour made ready to be drawn: dyed (a costume's cloth in a colour scheme's
// colours) and drawn at another size with smooth edges. What palette sprites have of the renderer
// (a table of 256, a nearest-neighbour stretch) is done here, once for each picture shown.

#include "content/content.h"
#include "games/common/animation/sprite.h"
#include "render/renderer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <optional>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// A cloth of a costume whose dye mask is in plain colours: the colour the mask has where it is,
/// the colours it is drawn in, from its darkest to its lightest, and those they become (as many).
struct dyed_cloth {
    content::rgb mask;
    std::vector<content::rgb> from, to;
    friend bool operator==(const dyed_cloth&, const dyed_cloth&) = default;
};

/// A costume's cloth in other colours: the palette entry each entry becomes, and the runs of
/// entries (the first, and how many) that are each one cloth from its darkest to its lightest; or,
/// with no palette, its cloths. A palette sprite uses the table alone.
struct sprite_dye {
    std::array<render::color_index, 256> table{};
    std::vector<std::pair<int, int>> runs;
    std::vector<dyed_cloth> cloths{};

    /// Every entry itself.
    static sprite_dye none();
    friend bool operator==(const sprite_dye&, const sprite_dye&) = default;
};

/// The light a figure is drawn in, over its own colours: of each of red, green and blue how much is
/// kept, in 256ths, and how far what is light of it is brought toward full, in 256ths.
struct sprite_light {
    std::array<int, 3> keep{256, 256, 256}, lift{};
    /// Whether it changes nothing.
    bool none() const { return *this == sprite_light{}; }
    friend bool operator==(const sprite_light&, const sprite_light&) = default;
};

/// `picture` in `light`, in full colour; what is clear stays so. A palette picture is in the
/// colours of `colours`, dyed first by the table of `dye` (none: as it is).
content::image lit(const content::image& picture, const sprite_light& light,
                   const content::palette& colours, const sprite_dye* dye = nullptr);

/// `frame`'s picture (in full colour, with a dye mask) in the colours of `dye`, the entries being
/// those of `colours`. A pixel of a cloth lies somewhere between two of its run's colours, from the
/// entry its mask gives: it takes the place as far between the two they become, and keeps how far
/// it was off the run itself, so smooth shading stays smooth. Where a scheme gives a run two ramps
/// by turns (a duller cloth, mixed by the eye in a palette sprite), they are mixed.
///
/// With `cloths` in `dye` a pixel is of the cloth whose mask colour its mask is nearest to (see
/// `cloth_at`), and takes its place between the two of the cloth's colours it lies nearest to.
content::image dyed(const animation::sprite_frame& frame, const sprite_dye& dye,
                    const content::palette& colours);

/// The colours by which `dyed` knows the entries of a sprite's mask: the sheet's palette, or of a
/// mask that is grey or in full colour the 256 greys.
const content::palette& mask_colours(const animation::sprite_sheet& sheet);

/// The place in `cloths` of the cloth that the pixel `i` of `mask` is of: the one whose mask colour
/// is nearest to the pixel's; -1 where black is nearer to it than any, or it is less than half
/// opaque. A mask of one byte a pixel is of the entries of `colours`, its entry 0 of no cloth.
int cloth_at(const content::image& mask, std::size_t i, const std::vector<dyed_cloth>& cloths,
             const content::palette& colours);

/// What of `picture`, one in full colour, is drawn as another colour, to be laid over it: its
/// pixels inside `area` near `from`, moved as far toward `to` as they are near, so that a smooth
/// edge stays smooth. All else is clear. (A renderer's `replace_color` does this for entries.)
content::image recoloured_part(const content::image& picture, const render::rect& area,
                               const content::rgb& from, const content::rgb& to);

/// A full-colour picture at another size, and where its corner lies, in units.
struct sized_picture {
    content::image picture;
    int x = 0, y = 0;
};

/// `picture`, its corner at (`left`, `top`) from the place a sprite's origin is put, `num` units
/// drawn for every `den`: each pixel is the mean of what it covers, and the edges are part clear.
/// Flipped left to right where `flipped`. The grid is the origin's, whatever the corner, so that
/// frames of other sizes do not shiver. With `per_unit` pixels to a unit the picture has as many,
/// and its corner and its size are whole units (what is over is clear).
sized_picture resized(const content::image& picture, int left, int top, int num, int den,
                      bool flipped, int per_unit = 1);

/// The full-colour pictures of one sprite as it plays: those last shown are kept, so that a figure
/// that stands still is dyed and resized once.
class sprite_pictures {
public:
    /// The most dyed ones kept, and the least that are kept of the others.
    static constexpr std::size_t most_dyed = 16, least = 4;

    sprite_pictures() = default;
    /// Keeps as many drawn at another size, and as many lit, as a figure of `parts` pictures (its
    /// body and its layers) shows at once: with fewer kept, each would be made anew every time.
    explicit sprite_pictures(std::size_t parts) : most_(parts > least ? parts : least) {}
    sprite_pictures(sprite_pictures&&) = default;
    sprite_pictures& operator=(sprite_pictures&&) = default;
    // (What is kept is found by the addresses of its own pictures: a copy begins with none.)
    sprite_pictures(const sprite_pictures& other) : most_(other.most_) {}
    sprite_pictures& operator=(const sprite_pictures&) { return *this; }

    const content::image& dyed_of(const animation::sprite_frame& frame, const sprite_dye& dye,
                                  const content::palette& colours);
    const sized_picture& sized_of(const content::image& picture, int left, int top, int num,
                                  int den, bool flipped, int per_unit);
    /// `picture` as `lit` makes it. (Asked for of a frame's picture, or of one kept here.)
    const content::image& lit_of(const content::image& picture, const sprite_light& light,
                                 const content::palette& colours, const sprite_dye* dye = nullptr);
    /// `picture` in the entries of `colours`, for a renderer of 256 colours: the nearest to each
    /// pixel at least half opaque, the others clear.
    const content::image& entries_of(const content::image& picture,
                                     const content::palette& colours);

private:
    struct dyed_one {
        const animation::sprite_frame* of;
        sprite_dye dye;
        content::image picture;
    };
    struct sized_one {
        const content::image* of;
        int left, top, num, den, per_unit;
        bool flipped;
        sized_picture made;
    };
    struct entries_one {
        const content::image* of;
        content::palette colours;
        content::image picture;
    };
    struct lit_one {
        const content::image* of;
        sprite_light light;
        std::optional<content::palette> colours; ///< of a palette picture, and its dye
        std::optional<sprite_dye> dye;
        content::image picture;
    };
    /// Drops what was made of `gone`, which goes.
    void forget(const content::image* gone);
    std::size_t most_ = least; ///< kept of each: drawn at another size, lit, and in entries
    // (The last shown first. A picture made of another here goes with it.)
    std::list<lit_one> lit_;
    std::list<dyed_one> dyed_;
    std::list<sized_one> sized_;
    std::list<entries_one> entries_;
};

} // namespace starspeed::games::screens
