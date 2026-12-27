#pragma once
// Reads a pack's `textures/textures.json`, the list of the pictures its models may wear, and what
// `content/model_looks.json` says of who wears which (for `read_model_looks_json`).

#include "content/content.h"
#include "core/error.h"
#include "games/common/supply/lighting.h"

#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The path of the list in a pack, and that of the picture of the texture `name`.
inline constexpr std::string_view textures_path = "textures/textures.json";
std::string texture_picture(const std::string& name);

/// The pixels of a texture's picture file as red, green, blue and alpha. (A grey PNG file has no
/// palette, and is a picture as good as any here.)
core::result<content::image> texture_pixels(const content::image& picture);

/// The most textures of a pack, and the most bytes they may take with their smaller copies.
inline constexpr std::size_t most_textures = 128;
inline constexpr std::size_t most_texture_bytes = std::size_t{64} << 20;

/// Reads the textures from `text` (the JSON of `file`, which errors name). Refused: what is not of
/// the file's form, with what is accepted.
core::result<texture_list> read_textures_json(std::string_view text, const std::string& file);

/// Reads one part's look (`of`: where it stands, for errors) into `out`: its shine, its texture, or
/// both.
core::result<void> read_part_look(const nlohmann::json& look, const std::string& part,
                                  const std::string& file, const std::string& of, part_look& out);

/// Reads the markings (`marks`) and the pieces of parts that look otherwise (`areas`) of the file
/// `in` holds, then gives each model of its `same_as` what the model it names wears.
core::result<void> read_worn(const nlohmann::json& in, const std::string& file, model_looks& out);

} // namespace starspeed::games::supply
