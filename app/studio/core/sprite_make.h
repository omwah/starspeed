#pragma once
// Sprites drawn from the clips of a 3D model, for the rooms and talks: what the command
// `sprite.make` and the window's form of it share.

#include "games/wide/present/model_sprite.h"
#include "studio/core/project.h"

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace starspeed::studio {

/// Whether `path` is a file of a sprite the studio may make: `sprites/<name>.json` or its sheet.
bool is_sprite_file(std::string_view path);

/// What the arguments of `sprite.make` ask to be drawn: an error says what is wrong with them.
core::result<games::present::model_sprite_order>
sprite_order_of(const nlohmann::ordered_json& args);

/// The glTF file of the model `model` (`<set>:<mesh>`), as a path in the pack.
core::result<std::string> file_of_model(const project& pack, const std::string& model);

/// The sprite the arguments of `sprite.make` ask for, of the model `model` (`<set>:<mesh>`), drawn
/// and not kept.
core::result<games::present::model_sprite>
sprite_drawn(const project& pack, const std::string& model, const nlohmann::ordered_json& args);

/// The ledger `after` is `before` with the entries of sprites drawn from models added or changed,
/// and nothing else but checksums.
bool only_sprites_listed(std::string_view before, std::string_view after);

} // namespace starspeed::studio
