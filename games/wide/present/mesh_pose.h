#pragma once
/// Posing the meshes of a model: each point is moved by the shapes its mesh takes, and then taken
/// from where the file leaves it to where the parts and joints that hold it are at a moment of a
/// clip. It is done on the processor, for both
/// painters.

#include "games/common/present/model_pose.h"
#include "games/wide/present/mesh_painter.h"
#include "wide/formats/model_motion.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::present {

/// What holds the points of a model (`mesh_model::part::hold`).
struct mesh_rig {
    std::shared_ptr<const formats::model_motion> motion;
    float scale = 1; ///< the model's units to one of the file's
    /// A part or a joint that holds points, and what takes a point of the model, as its file leaves
    /// it, to that part's own space.
    struct holder {
        int node = -1;
        formats::affine before;
        bool joint = false;
        /// The box about the points it holds, in the model's own units.
        std::array<float, 3> lo{}, hi{};
        bool any = false;
        /// The farthest the whole of all the shapes together takes any of them along each axis.
        std::array<float, 3> shifted{};
    };
    std::vector<holder> holders;
    /// How much of a point a holder has.
    struct pull {
        std::uint32_t holder = 0;
        float weight = 1;
        friend auto operator<=>(const pull&, const pull&) = default;
    };
    /// The ways a point is held: way n is `pulls[from[n]]` up to, not with, `pulls[from[n + 1]]`,
    /// whose weights come to 1.
    std::vector<std::uint32_t> from{0};
    std::vector<pull> pulls;

    /// A shape the points of a part's mesh can take: in `motion_node::shapes` of the part.
    struct shape {
        int node = -1, number = -1;
    };
    std::vector<shape> shapes;
    /// How far the whole of a shape moves a point and tips its normal, in the model's own units.
    struct shift {
        std::uint32_t shape = 0; ///< in `shapes`
        std::array<float, 3> by{}, tip{};
    };
    /// What the shapes do to the points they move (`mesh_model::part::shifts`): to one of them
    /// `shifts[shifts_from[n]]` up to, not with, `shifts[shifts_from[n + 1]]`.
    std::vector<std::uint32_t> shifts_from{0};
    std::vector<shift> shifts;

    /// Adds a way of being held, and returns its number.
    std::uint32_t add(std::span<const pull> held);
    /// The way a point halfway between two held as `a` and `b` is held.
    std::uint32_t between(std::uint32_t a, std::uint32_t b);
    /// Adds what the shapes do to a point, and returns its number; and to a point halfway between
    /// two (either may be `not_held`).
    std::uint32_t add_shifts(std::span<const shift> of);
    std::uint32_t shifted_between(std::uint32_t a, std::uint32_t b);
};

/// Gives `out`, made from `model` with each of its meshes a part (the first `out.parts` in order)
/// in units of `scale` to one of the file's, what its points are held by. A mesh its file folds
/// flat as it stands is held by nothing: nothing tells what it would be unfolded.
void give_rig(mesh_model& out, const formats::gltf_model& model, float scale);

/// Finds the boxes of the points each holder of `model` has. Run when its points are final.
void bound_rig(mesh_model& model);

/// A model posed: the points, the boxes and the lamps of `of` where the pose has them. Its parts
/// are those of `of`, in order; it has neither its pictures nor its coarser forms.
struct posed_mesh {
    const mesh_model* of = nullptr;
    std::shared_ptr<const mesh_rig> rig; ///< that of `of`: another there now is another model
    model_pose pose;
    mesh_model model;
    std::vector<bool> moved;   ///< of each part: whether any of its points is not as in `of`
    std::uint64_t version = 0; ///< told anew at each posing
};

/// Poses `of`, one of the forms of the model whose clips are `clips` (its own, or the finest
/// form's: parts are then found by their names), into `out`, whose storage is used again where it
/// was last posed from the same model. False where `of` has nothing that can be posed.
bool pose_mesh(const mesh_model& of, const formats::model_motion* clips, const model_pose& pose,
               posed_mesh& out);

/// A box that holds all of `of` posed so, worked out without its points (none: it has no rig).
std::optional<mesh_model::mesh_box>
posed_box(const mesh_model& of, const formats::model_motion* clips, const model_pose& pose);

/// The models posed for the pictures of one painter. One that nothing drawn still holds is used
/// again for the next pose of its model, and let go of when it has not been for a while.
class posed_meshes {
public:
    /// A picture begins. `gone` is told of each that is let go of.
    void begin(const std::function<void(const posed_mesh&)>& gone = {});
    /// `of` in `pose` (see `pose_mesh`), or null.
    std::shared_ptr<const posed_mesh> take(const mesh_model& of, const formats::model_motion* clips,
                                           const model_pose& pose);

private:
    struct kept {
        std::shared_ptr<posed_mesh> mesh;
        std::uint64_t used = 0;
    };
    std::vector<kept> kept_;
    std::uint64_t picture_ = 0, versions_ = 0;
};

/// How a part of a model is moved by a pose from where its file leaves it, in the model's units,
/// right, ahead and up: a place `p` there goes to `turn * p + move`.
struct part_carry {
    std::array<std::array<double, 3>, 3> turn{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    std::array<double, 3> move{0, 0, 0};
    std::array<float, 3> place(const std::array<float, 3>& p) const;
    /// A way turned (not moved, and as long as it was).
    std::array<float, 3> way(const std::array<float, 3>& d) const;
};

/// Where a pose takes each part of a model, for what is fixed to its parts (a lamp, a nozzle).
class carried_parts {
public:
    carried_parts(const formats::model_motion& motion, float scale, const model_pose& pose);
    /// Of the part called `name` (none: the model has no such part, or the file folds it flat).
    std::optional<part_carry> of(std::string_view name) const;
    /// What takes a model that hangs on the part `name` (its file's space laid on the part's own)
    /// to where it is then, both right, ahead and up: a turn alone, whatever the part is stretched
    /// by, and the part's own place (none: no such part).
    std::optional<part_carry> hung_on(std::string_view name) const;
    /// Keeps `owner`, which holds the model given above, for as long as this is kept.
    void keep(std::shared_ptr<const void> owner) {
        owner_ = std::move(owner);
    }

private:
    std::shared_ptr<const void> owner_;
    const formats::model_motion& motion_;
    double scale_;
    std::vector<formats::affine> rest_, now_;
};

} // namespace starspeed::games::present
