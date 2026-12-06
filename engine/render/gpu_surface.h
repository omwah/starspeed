#pragma once
/// The narrow interface the mesh painter draws through: upload a mesh or a picture, draw a list of
/// meshes into an off-screen layer, and read the layer back. The platform makes one on the GPU
/// (Vulkan, through SDL); nothing else knows the device.

#include "content/content.h"
#include "core/error.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace starspeed::render {

/// One point of a mesh: where it is, which way its surface faces, and where on its picture.
struct gpu_vertex {
    float x = 0, y = 0, z = 0;
    float nx = 0, ny = 0, nz = 1;
    float u = 0, v = 0;
};

/// One mesh to draw in a layer.
struct gpu_draw {
    int mesh = -1;    ///< as `upload_mesh` gave it
    int texture = -1; ///< as `upload_texture` gave it, or -1: plain (white)
    /// Model to clip space, column-major (clip x and y as the GPU's: +y up; depth 0 to 1).
    std::array<float, 16> clip{};
    /// Towards the light in model space, times the light's strength (x, y, z), and the light
    /// every face has (w). (0, 0, 0, 1): unlit, the colour as it is.
    std::array<float, 4> light{0, 0, 0, 1};
    std::array<float, 4> colour{1, 1, 1, 1}; ///< the base colour, times the picture's
    /// A colour run, `steps` of them (0: none, the base colour lit as above): the face shows one
    /// of these as it stands, the first where it is turned from the light, else the entry
    /// `1 + min(steps - 2, floor(t * (steps - 1)))` for `t`, how far it faces `light`'s x, y, z
    /// (which is then of length 1; w is not used).
    std::array<std::array<float, 4>, 8> run{};
    int steps = 0;
};

/// A GPU the painters draw with.
class gpu_surface {
public:
    virtual ~gpu_surface() = default;

    /// The device's name, as the driver gives it.
    virtual std::string name() const = 0;
    /// The graphics driver's name ("vulkan"); empty when unknown.
    virtual std::string driver() const { return {}; }
    /// Whether the device has gone (it failed, or was lost): nothing more can be drawn with it.
    virtual bool lost() const = 0;

    /// Keeps a mesh on the device: its points and three indices a triangle. Returns its number.
    virtual core::result<int> upload_mesh(std::span<const gpu_vertex> points,
                                          std::span<const std::uint32_t> indices) = 0;
    /// Keeps an RGBA picture on the device. Returns its number.
    virtual core::result<int> upload_texture(const content::image& rgba) = 0;
    virtual void release_mesh(int mesh) = 0;
    virtual void release_texture(int texture) = 0;

    /// Draws `draws` in order into a layer `width` x `height` pixels, clear to begin with, with a
    /// depth test, only inside `scissor`; and reads it back: an RGBA picture, alpha 0 where
    /// nothing was drawn.
    virtual core::result<content::image> draw_layer(int width, int height, const rect& scissor,
                                                    std::span<const gpu_draw> draws) = 0;
};

} // namespace starspeed::render
