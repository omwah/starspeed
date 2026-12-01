#pragma once
/// The painters of new models (meshes, from glTF): on the GPU, or in software where there is none.
/// Both place a mesh as the original's renderer places a model, from the game's camera, zoom,
/// window and pixel shape, so that what the game works out in whole numbers (the target's bracket)
/// falls where the mesh is drawn.

#include "formats/modern/gltf_read.h"
#include "games/common/present/presentation.h"
#include "render/gpu_surface.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace starspeed::games::present {

/// A model made of meshes, ready to draw: its points in the game's model space (a unit of the
/// model is a unit of the original models; x across, y and z as theirs).
struct mesh_model {
    struct part {
        std::vector<render::gpu_vertex> points;
        std::vector<std::uint32_t> indices; ///< three a triangle
        std::array<float, 4> colour{1, 1, 1, 1};
        int texture = -1; ///< in `textures`, or -1
    };
    std::vector<part> parts;
    std::vector<content::image> textures; ///< RGBA pictures
};

/// A glTF model's meshes as a `mesh_model`, each point times `scale`, its pictures decoded (one
/// that cannot be read is left out: its parts are drawn in their colour).
mesh_model make_mesh_model(const formats::gltf_model& model, float scale = 1.0f);

/// Finds the mesh model a `model_ref` names, or null (then nothing is drawn for it). A model it
/// gives must stay where it is, unchanged, while a painter that drew it lives: the GPU painter
/// keeps its own copy on the device, found by the model's address.
using mesh_source = std::function<const mesh_model*(const model_ref&)>;

/// Where an object's meshes go: model space to the GPU's clip space for a picture `width` x
/// `height` pixels at `per_unit` to a unit, and to the picture's pixels.
struct mesh_placement {
    /// Model to clip space, column-major: clip x and y with +y up, depth 0 at the nearest the
    /// original draws (a depth of 65,536) to 1 far away.
    std::array<float, 16> clip{};
    /// Model space to the camera's (x, y across and down the picture, z its depth), as the
    /// original works it out: `camera[c] = sum over r of point[r] * axes[r][c] + centre[c]`.
    std::array<std::array<double, 3>, 3> axes{};
    std::array<double, 3> centre{};
    /// Towards the light, in model space, as a unit vector (zero when unlit).
    std::array<float, 3> light{};
    double centre_x = 0, centre_y = 0; ///< the view's centre, in units
    int per_unit = 1;

    /// Where `point` (model space) lands on the picture, in its pixels (continuous: pixel n spans
    /// n to n + 1), and its depth; nothing if it is nearer than the original draws.
    std::optional<std::array<double, 3>> project(const std::array<float, 3>& point) const;
};

/// Where `object` goes in `view`, on a picture `width` x `height` pixels at `per_unit` to a unit.
mesh_placement place_mesh(const view3d& view, const draw_object& object, int width, int height,
                          int per_unit);

/// The software painter: flat-shaded triangles in their base colours, with a depth test, on the
/// target's RGBA picture. Objects that are original models go to the original's renderer, on the
/// indexed one.
std::unique_ptr<model_painter> make_software_painter(const space3d::trig& trig, mesh_source meshes);

/// The GPU painter: meshes drawn on `gpu` (which must outlive it) into a layer laid over the
/// target's RGBA picture, with their pictures and the game's light. If the device is lost it draws
/// as the software painter. Original models go to the original's renderer.
std::unique_ptr<model_painter> make_gpu_painter(const space3d::trig& trig, mesh_source meshes,
                                                render::gpu_surface& gpu);

/// A presentation in true colour: the two-plane renderer at `per_unit` pixels to a unit, and the
/// GPU painter where `gpu` (if given, or later through `use_gpu`; it must outlive the presentation
/// and its painters) has not been lost, else the software painter. It wants a GPU.
std::unique_ptr<presentation> make_truecolour_presentation(int per_unit, mesh_source meshes,
                                                           render::gpu_surface* gpu = nullptr);

} // namespace starspeed::games::present
