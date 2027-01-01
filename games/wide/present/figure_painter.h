#pragma once
/// Paints a 3D model as a picture of its own, clear about it, many times a second: the live people
/// of a room (games/wide/room/live_pictures.h). It looks at a model as a sprite is made from one
/// (model_sprite.h), from the same side and in the same light, so that either can stand in for the
/// other; or in the perspective of a backdrop. It works on the processor alone, so that a picture
/// is the same with a graphics card and without, and each pixel is looked at in four places.

#include "content/content.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/present/picture_levels.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace starspeed::games::present {

/// How a figure is seen.
struct figure_view {
    double turn = 0;  ///< in degrees: 0 with its front to the viewer, 90 to the picture's right
    double down = 0;  ///< how far the viewer looks down, in degrees
    double scale = 1; ///< pixels to a unit of the model, where its origin is
    std::array<double, 3> origin{}; ///< the point of the model that is (0, 0) of the picture
    /// The eye's distance from the picture, in pixels (0: no perspective), and where the model's
    /// origin is from the middle of the whole view, in pixels across and down.
    double focal = 0, across = 0, below = 0;
    /// The part of the picture that is wanted, in pixels from the origin: left, top, right and
    /// bottom, the last two just past it (none: all of it).
    std::optional<std::array<int, 4>> wanted{};
    /// Where it can be seen at all, in the same way: a figure larger than that either way is
    /// painted only there (`figure_picture::cut`), and any other is painted whole.
    std::optional<std::array<int, 4>> within{};
    friend bool operator==(const figure_view&, const figure_view&) = default;
};

/// The light on it, as `sprite_light` has it: degrees and parts of one.
struct figure_lighting {
    double round = -45, up = 35, strength = 0.65, everywhere = 0.35;
    friend bool operator==(const figure_lighting&, const figure_lighting&) = default;
};

/// A model to paint: its points as they stand, the pictures of its surfaces, and where it is
/// carried to in the space of the figure (its turn and its move, in a mesh's axes).
struct figure_piece {
    const mesh_model* points = nullptr;
    const std::vector<picture_levels>* pictures = nullptr;
    part_carry carry;
};

/// A picture and where its top left corner is from the figure's origin, in pixels.
struct figure_picture {
    content::image picture; ///< in full colour (of no size: nothing of it is seen)
    int left = 0, top = 0;
    bool cut = false; ///< it is of what was `within` alone, and is another where that is another
};

class figure_painter {
public:
    /// The largest a picture may be either way: what of a figure is farther from its origin is left
    /// out.
    static constexpr int most_side = 4096;

    /// Paints `pieces` into `out`, whose storage is used again. The picture's corner is a whole
    /// number of `grid` pixels from the origin, and its size too.
    void paint(const std::vector<figure_piece>& pieces, const figure_view& view,
               const figure_lighting& light, int grid, figure_picture& out);

private:
    struct corner {
        float x = 0, y = 0;
        float nearness = 0; ///< greater is nearer
        float u = 0, v = 0;
        float towards = 0; ///< the light: 1 straight at it, 0 and under away from it
    };
    struct surface_drawn {
        const mesh_model::part* part = nullptr;
        const picture_levels* picture = nullptr;
        std::size_t first = 0; ///< of its corners
    };
    /// A triangle that is drawn: its surface and its corners.
    struct face {
        std::uint32_t surface = 0;
        std::array<std::uint32_t, 3> corners{};
    };
    /// How a triangle lies in the picture: how far a step across and a step down goes toward its
    /// second corner and toward its third.
    struct lie {
        lie(const corner& a, const corner& b, const corner& c);
        float area, over, bx, by, cx, cy;
        /// How far pixel (0, `y`)'s middle is toward both.
        std::array<float, 2> row(const corner& a, int y) const;
    };
    /// Marks the places where `faces_[number]` is the nearest yet.
    void cover(std::uint32_t number);
    /// Its colour in a pixel, or none where its picture is clear there.
    std::optional<std::uint32_t> colour_in(const face& of, int x, int y,
                                           const figure_lighting& light) const;

    std::vector<corner> corners_;
    std::vector<surface_drawn> surfaces_;
    int width_ = 0, height_ = 0;
    /// Of each place looked at, four to a pixel: how near what is seen there is, and which of
    /// `faces_` it is. (Colours are looked up for what is seen in the end alone.)
    std::vector<float> depth_;
    std::vector<std::uint32_t> seen_;
    std::vector<face> faces_;
};

} // namespace starspeed::games::present
