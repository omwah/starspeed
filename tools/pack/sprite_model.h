#pragma once
// A 3D model as a sprite is drawn from it: with the clips it shares with others, and the marked
// moments of its clips, as the lists of the pack's models (`models/<set>.json`) give them.

#include "core/bytes.h"
#include "core/error.h"
#include "games/common/supply/model_moves.h"
#include "games/wide/present/model_sprite.h"
#include "wide/formats/gltf_read.h"

#include <functional>
#include <string>
#include <vector>

namespace starspeed::tools::pack {

/// The files of a pack, by their paths in it.
struct model_files {
    std::function<core::result<core::byte_vector>(const std::string& path)> read;
    std::vector<std::string> paths; ///< those of its folder `models/`, at least
};

struct sprite_model {
    formats::gltf_model model; ///< (its motion has the shared clips too)
    std::vector<games::supply::model_moves::clip> clips;
    std::string file; ///< the model's, as a path in the pack
    std::string list; ///< the list that names the model (empty: none does)
    std::string mesh; ///< `<set>:<mesh>` there
    /// Whether `mesh` is the one taken where none is asked for.
    bool usual = true;
    /// Where none was asked for: the others that name the file.
    std::vector<std::string> others;
    /// What a list asks for that the model is without, a sentence each.
    std::vector<std::string> says;
};

/// The model in the file `file` (`models/<name>.glb`) as the mesh `mesh` (`<set>:<mesh>`) has it.
/// Empty: as the first that names the file, by the lists' names and then in their order; or the
/// file alone, where none does.
core::result<sprite_model> model_for_sprite(const model_files& files, const std::string& file,
                                            const std::string& mesh);

/// Gives the clips of `order` the moments that are marked in them.
void add_marked_moments(games::present::model_sprite_order& order, const sprite_model& model);

/// The sprite, drawn: what it cannot be made for is told with the model's file.
core::result<games::present::model_sprite>
drawn_sprite(const sprite_model& model, const games::present::model_sprite_order& order);

/// The files the sprite is made from, as paths in the pack: the model's, those of the shared clips
/// that are drawn, and the list, where it gave a clip or a moment.
std::vector<std::string> inputs_of(const games::present::model_sprite_order& order,
                                   const sprite_model& model);

} // namespace starspeed::tools::pack
