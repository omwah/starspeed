#pragma once
// `starspeed-pack sprite render`: a sprite drawn from a 3D model's clips, with its entry in the
// pack's provenance ledger. The studio makes its sprites with the same parts.

#include "core/error.h"
#include "games/wide/present/model_sprite.h"
#include "pack/sprite_files.h"
#include "pack/sprite_model.h"

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

/// What made the files, as a ledger names it.
inline constexpr std::string_view sprite_renderer = "starspeed-pack sprite render";

/// Whether `name` may be a sprite's: 1 to 64 letters, digits, `.`, `-` and `_`, not beginning with
/// `.` (and short enough that its sheet's name, with `.png`, is one too).
bool is_sprite_name(std::string_view name);

/// A sprite drawn, not yet written.
struct rendered_sprite {
    sprite_files files;
    int frames = 0, tags = 0, width = 0, height = 0; ///< (the size of each frame)
    /// What of the model is not drawn, or was not to be had for it, a sentence each.
    std::vector<std::string> says;
};

/// Draws the sprite `place` names from `model`.
core::result<rendered_sprite> render_sprite(const sprite_model& model,
                                            const games::present::model_sprite_order& order,
                                            const sprite_place& place);

/// The command that draws it again, from the pack's folder. What is as it is by itself is left out.
/// `mesh`: the mesh of a list asked for (empty: none); `marks`: whether the moments marked in the
/// clips are events.
std::string render_command(const std::string& model, const std::string& name,
                           const games::present::model_sprite_order& order,
                           const std::string& mesh = {}, bool marks = true);

/// What is to be written of a sprite in a ledger.
struct sprite_origin {
    std::string name;    ///< the sprite's
    std::string model;   ///< the model's file, as a path in the pack (or its name alone)
    bool in_pack = true; ///< whether the pack has that file
    std::vector<std::string> beside; ///< what else it is made from, as `model`
    std::string command;
    std::string licence; ///< (empty: the model's own, as a ledger has it)
    std::string source;  ///< who made the model and where it is from, or empty
};

/// A ledger of a pack: its path in the pack, and its text.
using ledger_text = std::pair<std::string, std::string>;

/// The one of `ledgers` the sprite belongs in, with the entries of its two files (`files`) new or
/// in the place of those it had; none where the pack has no ledger. Refused where nothing tells the
/// licence or the source, where a file it is made from has another licence than the model and none
/// was given, or where the ledger does not allow the licence.
core::result<std::optional<ledger_text>> ledger_with_sprite(const std::vector<ledger_text>& ledgers,
                                                            const sprite_origin& origin,
                                                            const sprite_files& files);

/// The entries alone, for a pack that keeps no ledger.
std::string sprite_entries(const sprite_origin& origin, const sprite_files& files);

/// Whether a ledger says that the file `path` was made by `sprite_renderer`.
bool made_by_render(const std::vector<ledger_text>& ledgers, const std::string& path);

/// The files a ledger's text says `sprite_renderer` made, and that text without the entries of
/// `files`.
std::set<std::string> rendered_in(std::string_view ledger);
std::string without_files(std::string_view ledger, const std::set<std::string>& files);

/// What `starspeed-pack sprite render` is asked.
struct sprite_render_options {
    games::present::model_sprite_order order;
    std::string name;          ///< the sprite's; empty: the model file's
    std::filesystem::path out; ///< the folder written into; empty: `sprites/` of the model's pack
    bool replace = false;      ///< a sprite there that this did not make is written over
    std::string licence, source;
    std::string mesh;  ///< the model of a list, `<set>:<mesh>`; empty: the first that has the file
    bool marks = true; ///< the moments marked in the clips become events
};

/// Draws the sprite and writes its two files and its entry in the pack's ledger, all of them or
/// none. Returns the lines that say what was written.
core::result<std::string> render_sprite_files(const std::filesystem::path& model,
                                              const sprite_render_options& options);

} // namespace starspeed::tools::pack
