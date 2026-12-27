#pragma once
/// Puts the textures a pack gives its models on them, as the models are loaded: patterns laid on
/// their faces, markings at their places. No point of a model is moved.

#include "games/common/supply/textures.h"
#include "games/wide/present/mesh_painter.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::present {

/// What one model wears.
struct model_dress {
    std::map<std::string, supply::texture_look> parts; ///< by material, or `supply::all_parts`
    std::vector<supply::model_area> areas;
    std::vector<supply::model_mark> marks;
    bool empty() const { return parts.empty() && areas.empty() && marks.empty(); }
};

/// A texture found by its name: its picture (null: it cannot be had) and how much of a model one
/// repeat covers.
struct found_texture {
    std::shared_ptr<const render::pattern> pattern;
    float size = 1;
};
using texture_source = std::function<found_texture(const std::string& name)>;

/// What came of dressing a model.
struct dressed {
    std::vector<std::size_t> marked; ///< how many faces each marking fell on
    std::vector<std::size_t> shown;  ///< and how many of those show it (not one before it)
    std::vector<std::size_t> areas;  ///< how many faces were in each area
};

/// Puts `dress` on `model`, whose points are its file's times `scale`. A lamp wears nothing. Run
/// after `raise_decals`.
///
/// A pattern laid on `faces` has one direction along the model's length, measured from its middle,
/// so that seams run on round the hull from face to face, and the other across the face; on a face
/// that looks nearly ahead or astern they are across and up. A marking falls on the faces turned to
/// within 60 degrees of its way whose planes pass within its longer side of its place, and not on
/// a part that has a picture of the model file's own. Where two markings fall on one face beside
/// each other the model's faces are cut in half there (with every face that shares the edge) until
/// each has one alone, or some hundreds of faces have been added; of two that lie over each other
/// on a face the first is drawn, and the face is not cut for them. The faces keep the file's order.
dressed dress_model(mesh_model& model, const model_dress& dress, float scale,
                    const texture_source& find);

} // namespace starspeed::games::present
