#pragma once
// What moves in a 3D model: its tree of parts (glTF's nodes), its skins, the shapes its meshes can
// take and its clips, and the place and the shapes of each part at a moment of a clip, or of
// several mixed.

#include "core/error.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::formats {

/// A place, a turn and a stretch in three dimensions: three columns (where a step along x, y and z
/// goes) and where the origin goes.
struct affine {
    std::array<double, 12> m{1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    bool operator==(const affine&) const = default;
    /// Where `p` goes.
    std::array<double, 3> at(const std::array<double, 3>& p) const;
    /// Where its origin goes.
    std::array<double, 3> origin() const { return {m[9], m[10], m[11]}; }
};
/// First `b`, then `a`.
affine operator*(const affine& a, const affine& b);
/// A move by `by`.
affine moved_by(const std::array<double, 3>& by);
/// How much larger what it is given becomes (below 0: turned inside out as well).
double determinant(const affine& a);
/// What undoes `a`; nothing where it folds everything flat.
std::optional<affine> inverse(const affine& a);

/// One part of a model's tree.
struct motion_node {
    std::string name; ///< (empty: the file names it nothing)
    int parent = -1;  ///< in `model_motion::nodes`, or -1
    std::array<double, 3> place{0, 0, 0};
    std::array<double, 4> turn{0, 0, 0, 1}; ///< a quaternion: x, y, z, w
    std::array<double, 3> size{1, 1, 1};
    /// Where the file gives the part's place as a whole matrix, that: a clip cannot move it.
    std::optional<affine> whole;
    /// The shapes the points of its mesh can take (glTF's morph targets), by their names, and how
    /// much of each the file leaves it in: 1 is the whole of a shape.
    std::vector<std::string> shapes;
    std::vector<double> levels; ///< one to a shape
};

/// The joints that bend a mesh, and what takes the mesh, as it was bound, to each joint's own
/// space.
struct motion_skin {
    std::vector<int> joints; ///< in `model_motion::nodes`
    std::vector<affine> binds;
};

/// What a clip does to one thing of one part.
struct motion_channel {
    enum class of : std::uint8_t { place, turn, size, shapes };
    enum class way : std::uint8_t { line, step, curve };
    int node = -1;
    of what = of::place;
    way between = way::line;
    std::vector<float> times; ///< in seconds, never falling
    /// Three numbers a time (four of a turn, one to each of `shapes` of shapes), or three times as
    /// many of a curve (the slope in, the value, the slope out).
    std::vector<float> values;
    /// Of shapes: which of the part's (`motion_node::shapes`) each number is of.
    std::vector<int> shapes;
};

/// A movement of the model the file names.
struct motion_clip {
    std::string name;
    double seconds = 0;
    std::vector<motion_channel> channels;
};

/// What moves in a model.
struct model_motion {
    std::vector<motion_node> nodes;
    /// The nodes in an order that has each after its parent.
    std::vector<int> order;
    std::vector<motion_skin> skins;
    std::vector<motion_clip> clips;

    /// The clip of the name, or null.
    const motion_clip* clip(std::string_view name) const;
    /// The first part of the name, or -1.
    int node(std::string_view name) const;
};

/// A turn and a move of one part laid over what a clip does: about the part's own origin, in the
/// model's axes, carried by the parts it hangs on.
struct part_change {
    int node = -1;
    affine turn; ///< (a turn alone)
    std::array<double, 3> slide{0, 0, 0};
};

/// The clips of one model made another's.
struct shared_clips {
    std::vector<motion_clip> clips;
    /// The parts the clips move that the other model has not, each the end of a limb (a finger, the
    /// place of a tool): nothing is moved for them. So too the shapes it has not on that part.
    std::vector<std::string> lacking;
};

/// The clips of `from` for `to`, a model with the same skeleton: each moves the parts of `to` that
/// have the names of the ones it moves in `from`. A part keeps the length `to` gives it: how far a
/// clip moves it from where it rests is taken over at that measure. Refused, with words that say
/// what does not fit, where `to` has no part of the name of one that others hang on, where a part
/// hangs on another one, and where one stands off the part it hangs on in quite another direction
/// (the bones are then not laid the same way round).
core::result<shared_clips> clips_for(const model_motion& to, const model_motion& from);

/// Where each part is (its own space to the model's), with the model as its file leaves it.
std::vector<affine> rest_places(const model_motion& model);

/// Where each part is at `seconds` of `clip` (null: as the file leaves it), with `changes` over it.
/// The clip may be another model's (`names`: the model it is of): each of its channels then moves
/// the part of this model that has the name of the one it moves there, and those with none here are
/// left out. A moment before the clip's first time, or past its last, is that time's.
std::vector<affine> places_at(const model_motion& model, const motion_clip* clip, double seconds,
                              std::span<const part_change> changes = {},
                              const model_motion* names = nullptr);

/// A moment of a clip, and how much of it is laid over the ones before it.
struct clip_moment {
    const motion_clip* clip = nullptr; ///< (null: as the file leaves it)
    double seconds = 0;
    double share = 1; ///< 0 (nothing of it) to 1 (nothing of the ones before); of the first, 1
    /// It is laid over the parts its clip moves and no others (of the first too, by its share): the
    /// rest stay as the ones before have them.
    bool over = false;
};

/// The same with the clips of `moments` mixed: each part's place, turn and size go from those of
/// the moments before toward those of the next by its share, the turn the short way about.
std::vector<affine> places_at(const model_motion& model, std::span<const clip_moment> moments,
                              std::span<const part_change> changes = {},
                              const model_motion* names = nullptr);

/// How much of each of its shapes each part is in then, mixed the same way (a shape of another
/// model's clip goes by its part's name and its own).
std::vector<std::vector<double>> shapes_at(const model_motion& model,
                                           std::span<const clip_moment> moments,
                                           const model_motion* names = nullptr);

} // namespace starspeed::formats
