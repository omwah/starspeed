#pragma once
// The lamps and the shine a pack gives its models (`content/model_looks.json`) as the studio's
// commands and its window look at them, and the models themselves: their parts and their hulls.

#include "engine/render/sun.h"
#include "games/common/supply/lighting.h"
#include "games/common/supply/model_moves.h"
#include "studio/core/project.h"

#include <array>
#include <cstddef>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

struct held_game;

inline constexpr const char* looks_file = "content/model_looks.json";
inline constexpr const char* lighting_file = "content/lighting.json";

/// The lamps the game draws at most: in one picture, and on one body at Medium and at High. The
/// strongest are kept.
inline constexpr std::size_t lamps_a_picture = render::most_lamps, lamps_a_body_medium = 6,
                             lamps_a_body_high = 8;
/// The emitters a scene has at most: those of the bodies after that give nothing off.
inline constexpr std::size_t emitters_a_scene = 128;

/// What the pack's looks give, with the changes held (nothing where it has no such file).
core::result<games::supply::model_looks> looks_of(const project& pack);

/// The models called `name` (`tug`, or `ships:tug`), each as `<set>:<mesh>`.
std::vector<std::string> models_called(const project& pack, const held_game& game,
                                       const std::string& name);

/// The name `looks` (the lamps or the parts of a looks file) has the model `model`
/// (`<set>:<mesh>`, or a mesh's name) under: that name, else the mesh's alone (empty: none).
template <class Look>
std::string entry_of(const std::map<std::string, Look>& looks, const std::string& model) {
    if (looks.contains(model))
        return model;
    const auto colon = model.find(':');
    const auto mesh = colon == std::string::npos ? std::string() : model.substr(colon + 1);
    return looks.contains(mesh) ? mesh : std::string();
}

/// A part of a model: what one of its materials covers.
struct model_part {
    std::string name;
    bool lamp = false; ///< it gives light itself, and cannot shine
};

/// A model as the studio takes hold of it, in its own axes and units (right, ahead, up).
struct model_shape {
    int radius = 0;
    std::vector<model_part> parts;
    std::vector<std::array<std::array<float, 3>, 3>> faces;
};

/// The shape of the model `model` (`<set>:<mesh>`); an error where its file cannot be read.
core::result<model_shape> shape_of(const held_game& game, const std::string& model);

/// The 3D models of the pack, as "set:mesh", by its lists: what a room or a talk may name where a
/// sprite goes.
nlohmann::json models_of(const project& pack);

/// What of the model `model` (`<set>:<mesh>`) can be moved, its clips and its parts, with the
/// changes held (nothing, where the pack has no such model); an error where a file of it cannot be
/// read.
core::result<games::supply::model_moves> moves_of_model(const project& pack,
                                                        const std::string& model);

/// What the mesh of the model `model` is told to do in flight, as its file has it (none: nothing).
nlohmann::ordered_json flight_of_model(const project& pack, const std::string& model);

/// The format a pack's `game.toml` asks for (0: none).
int format_of(const project& pack);

/// Where the face of a model is, in its own axes and units (right, ahead, up).
struct model_face {
    std::array<double, 3> middle{};
    double radius = 0; ///< of a ball about the middle that holds all its shapes move
};

/// The face of the model `model` (`<set>:<mesh>`): the points its shapes move, where its file
/// leaves them (none: it has no shapes, or its file cannot be read).
std::optional<model_face> face_of_model(const project& pack, const std::string& model);

/// The bodies of a scene's set file, each with its model as `<set>:<mesh>`.
std::vector<std::pair<std::string, std::string>> bodies_of_scene(const project& pack,
                                                                 const std::string& scene);

/// The names of the pack's scenes that have a set file.
std::vector<std::string> scenes_with_sets(const project& pack);

} // namespace starspeed::studio
