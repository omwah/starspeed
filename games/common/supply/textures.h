#pragma once
// What a game's files say of the textures its models wear: the list `textures/textures.json`, and
// what `content/model_looks.json` puts where (see `games/wide/supply/textures_json.h`).

#include "render/pattern.h"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// A texture of the pack: `textures/<name>.png`.
struct texture_entry {
    render::pattern::kind kind = render::pattern::kind::detail;
    std::string title;
    float size = 1; ///< how much of a model one repeat covers, in the units of the model's file
    std::vector<std::string> tags;
    friend bool operator==(const texture_entry&, const texture_entry&) = default;
};

/// The textures of a pack, by name.
using texture_list = std::map<std::string, texture_entry>;

/// How a texture is laid on a part of a model. Lengths are in the units of the model's file.
struct texture_look {
    /// How the places on it are found: on each flat face; by the direction from the model's middle
    /// (a world); that on a body that gives light itself (a sun); as the model's file has them.
    enum class way { faces, round, sun, file };
    std::string texture; ///< its name (empty: the part is left bare)
    std::optional<way> lay;
    std::optional<float> size;   ///< of one repeat (none: the texture's own)
    std::optional<int> strength; ///< per cent (none: `usual_strength`)
    float turn = 0;              ///< degrees
    std::array<float, 2> shift{}; ///< in repeats, along and across
    friend bool operator==(const texture_look&, const texture_look&) = default;
};

/// The strength of a pattern whose look gives none: on a plain colour, in per cent of its
/// brightness, and on a colour run, in per cent of the way to the next colour.
inline constexpr int usual_strength = 15, usual_strength_on_run = 50;

/// The most a look may ask for. Past 100 a pattern goes over more than one colour of a run (the
/// steps of a world's run lie close together: one is hardly seen); a plain colour stops at 100,
/// where the darkest grey is black.
inline constexpr int most_strength = 400, most_strength_on_plain = 100;

/// The most of what is behind it a part of glass may cover (`part_look::glass`), in per cent.
inline constexpr int most_glass = 90;

/// The part's name that stands for every part that can wear a texture and is not named itself.
inline constexpr const char* all_parts = "all";

/// A marking on a model: laid once, on the faces that look its way. Places are to the right,
/// ahead and up on the model, in the units of its file.
struct model_mark {
    std::string texture;
    std::array<float, 3> at{}, facing{};
    std::array<float, 2> size{1, 1}; ///< its width and height
    float turn = 0;                  ///< degrees, clockwise as it is looked at
    std::vector<std::string> parts;  ///< the parts it may fall on (none named: any but lamps)
    friend bool operator==(const model_mark&, const model_mark&) = default;
};

/// A piece of a part that looks otherwise: its faces whose middles are in a box.
struct model_area {
    std::string part;
    std::array<float, 3> min{}, max{}; ///< to the right, ahead and up, as a marking's place
    texture_look look;
    friend bool operator==(const model_area&, const model_area&) = default;
};

/// The most markings, and the most areas, of one model.
inline constexpr std::size_t most_model_marks = 16, most_model_areas = 64;

/// The markings and the areas of models, by a model's name as in `lighting.h`.
using model_marks = std::map<std::string, std::vector<model_mark>>;
using model_areas = std::map<std::string, std::vector<model_area>>;

} // namespace starspeed::games::supply
