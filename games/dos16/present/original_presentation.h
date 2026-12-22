#pragma once
/// The original games' presentation: 320x200 pictures of palette indices, and the original's
/// software renderer for their 3D models (or, in the optional mode, their models drawn by the GPU:
/// original_meshes.h).

#include "games/common/present/presentation.h"
#include "games/common/space3d/trig.h"

#include <memory>

namespace starspeed::games::present {

/// The original games' presentation, with the optional mode of their models drawn by the GPU.
class original_games_presentation : public presentation {
public:
    /// Takes the original games' models drawn by the GPU at `per_unit` pixels a unit
    /// (original_meshes.h), asked before its renderer is made, and draws so only from when
    /// `use_original_meshes(true)`: until then its picture is the original games'. False where
    /// `per_unit` is not above 0.
    virtual bool take_original_meshes(int per_unit) = 0;
    /// Whether the models taken with `take_original_meshes` are drawn by the GPU now (the
    /// executor is in use) or not.
    virtual void use_original_meshes(bool on) = 0;
    /// Whether what a cockpit draws on its own picture after the models (the beams, a ray, the
    /// glare, the bay's doors) goes over its layer of meshes, as the original games draw it: only
    /// while their models are drawn by the GPU. (A pack's presentation draws that picture under
    /// the meshes.)
    virtual bool cockpit_over_meshes() const = 0;
};

/// `drawing` as the original games' presentation, where it is one (null for any other).
original_games_presentation* as_original(presentation& drawing);

/// The original games' presentation.
std::unique_ptr<presentation> make_original_presentation();

/// The original's software renderer as a painter.
std::unique_ptr<model_painter> make_original_painter(const space3d::trig& trig);

/// A painter of `from`'s, or the original's where there is none.
std::unique_ptr<model_painter> make_painter_or_original(presentation* from,
                                                        const space3d::trig& trig);

} // namespace starspeed::games::present
