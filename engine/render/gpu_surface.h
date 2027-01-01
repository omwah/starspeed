#pragma once
/// The narrow interface the mesh painter draws through: upload a mesh or a picture, draw a list of
/// meshes into an off-screen layer, and read the layer back. The platform makes one on the GPU
/// (Vulkan, through SDL); nothing else knows the device.

#include "content/content.h"
#include "core/error.h"
#include "render/pattern.h"
#include "render/renderer.h"
#include "render/sun.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace starspeed::render {

/// One point of a mesh: where it is, which way its surface faces, where on its picture (or on the
/// marking its face has), and where on the pattern laid on it.
struct gpu_vertex {
    float x = 0, y = 0, z = 0;
    float nx = 0, ny = 0, nz = 1;
    float u = 0, v = 0;
    float s = 0, t = 0;
};

/// What is laid on the surface of a mesh drawn (see pattern.h): numbers of patterns as
/// `upload_pattern` gave them, or -1.
struct gpu_laid {
    int pattern = -1;
    int mark = -1; ///< looked up at the points' `u` and `v`, in place of the mesh's own picture
    pattern_lay lay = pattern_lay::faces;
    float strength = 0;   ///< how far a detail pattern goes at the most
    float mark_share = 1; ///< how much of the marking shows
    float lowest = 0;     ///< the lowest place on a colour run it darkens a lit face to
    bool any() const { return pattern >= 0 || mark >= 0; }
};

/// New points for a mesh the device holds.
struct mesh_update {
    int mesh = -1;                      ///< as `upload_mesh` gave it
    std::span<const gpu_vertex> points; ///< as many as it has
};

/// One mesh to draw in a layer.
struct gpu_draw {
    int mesh = -1;    ///< as `upload_mesh` gave it
    int texture = -1; ///< as `upload_texture` gave it, or -1: plain (white)
    /// Model to clip space, column-major (clip x and y as the GPU's: +y up; depth 1 near to 0
    /// far, the greater kept).
    std::array<float, 16> clip{};
    /// How much nearer its faces turned to `eye` (in model space) are tested, in the depth kept
    /// (0: none is). `eye` is given where `raise` or `shine` is above 0, and with a sun's pattern.
    float raise = 0;
    std::array<float, 3> eye{};
    /// Which faces are left out. 0: none. Else those turned away, taking a face whose corners
    /// run anticlockwise in the model as its front: 1 where `clip` keeps the model's hand (they
    /// run anticlockwise on the picture too), -1 where it mirrors it.
    int cull = 0;
    /// Above 0: a ball painted from a picture (`ball.frag`), the pixels of each side of its cube;
    /// `texture` is that picture and `light` the way to the light (w above 0: not lit).
    int ball = 0;
    /// The ball's picture is of colours, of which the night side shows the part `ball_night` (0 to
    /// 1); else it is of grounds and their tones.
    bool ball_in_colour = false;
    float ball_night = 0;
    /// Towards the light in model space, times the light's strength (x, y, z), and the light
    /// every face has (w). (0, 0, 0, 1): unlit, the colour as it is.
    std::array<float, 4> light{0, 0, 0, 1};
    std::array<float, 4> colour{1, 1, 1, 1}; ///< the base colour, times the picture's
    /// Above 0: the picture cuts holes in the mesh. Where its alpha times `colour`'s is less than
    /// this nothing is drawn, and the rest is drawn solid. (Not for a ball.)
    float cutoff = 0;
    /// A colour run, `steps` of them (0: none, the base colour lit as above): the face shows one
    /// of these as it stands, the first where it is turned from the light, else the entry
    /// `1 + min(steps - 2, floor(t * (steps - 1)))` for `t`, how far it faces `light`'s x, y, z
    /// (which is then of length 1; w is not used).
    std::array<std::array<float, 4>, 8> run{};
    int steps = 0;
    /// The light moves evenly along the run (`run_place` of surface.h) in place of its steps. (A
    /// ball's always does.)
    bool smooth = false;
    /// Lit by a sun (null: not): then `light`'s x, y, z are the way to the sun in model space, of
    /// length 1, and w the light where it does not reach. A device that cannot draw the shadows
    /// draws the face lit by the same way, without them.
    std::shared_ptr<const sun_pass> sun;
    std::array<std::array<float, 16>, sun_maps> in_map{}; ///< model to each map's clip space
    /// How far along its normal (model units) a point is moved before it is looked up in each map,
    /// so that a face does not shade itself.
    std::array<float, sun_maps> sun_offset{};
    /// The lamps that light the face (null: none; only a draw with `sun` is lit by them).
    std::shared_ptr<const lamp_set> lamps;
    /// The part of its light that is its own, 0 to 1, in place of that part of all that falls on it
    /// (the light every face has, the sun's and the lamps'): at 1 its colour as it is. Not for a
    /// ball nor a draw with a colour run.
    float own_light = 0;
    float shine = 0;     ///< how much it catches their light, 0 to 1 (only a draw with `sun`)
    float sun_share = 1; ///< how much of the sun reaches the whole body (a world may hide it)
    gpu_laid laid; ///< its pattern and marking (none: drawn exactly as without them)
};

/// How a lamp's glow is drawn: three discs about the lamp's middle, outermost first, each laying
/// the lamp's colour over what is there by `glow_weight` 256ths, reaching `glow_reach` quarters of
/// the lamp's size out (at least a pixel).
inline constexpr std::array<int, 3> glow_weight{22, 36, 60};
inline constexpr std::array<int, 3> glow_reach{9, 6, 4};

/// How strongly and how far the glows of a model's lamps are drawn: `strength` per cent of
/// `glow_weight` (0 to 100: 0 draws none) and `reach` per cent of `glow_reach` (10 to 400), the
/// outermost disc held to `most` pixels past the lamp's own size where it is above 0 (the others
/// to their share of that), so that a lamp near the eye does not spread over all about it. The
/// default is the glow as it always was.
struct glow_look {
    int strength = 100;
    int reach = 100;
    int most = 0;
    friend constexpr bool operator==(const glow_look&, const glow_look&) = default;
};

/// The largest radius a glow's disc is given, in pixels (a lamp right at the eye can be projected
/// as large as any number).
inline constexpr int most_glow_radius = 1 << 20;

/// The radius in pixels and the weight in 256ths of disc `ring` (0 the outermost) of a glow of
/// `size` pixels drawn with `look`: what both painters and the GPU draw. Worked out in 64 bits and
/// held to 1 to `most_glow_radius`.
constexpr std::array<int, 2> glow_disc(int size, std::size_t ring, const glow_look& look) {
    long long radius = static_cast<long long>(size) * glow_reach[ring] * look.reach / 400;
    if (look.most > 0)
        radius =
            std::min(radius, static_cast<long long>(size) + static_cast<long long>(look.most) *
                                                                glow_reach[ring] / glow_reach[0]);
    radius = std::clamp<long long>(radius, 1, most_glow_radius);
    return {static_cast<int>(radius), glow_weight[ring] * look.strength / 100};
}

/// One lamp's glow for a GPU to draw after the meshes of its pass: the pixel of the lamp's middle,
/// its size in pixels (the discs' radii are worked out from it, as `glow_disc` says), its colour
/// and how it is drawn. It is drawn where the pixel its pass left at the middle (or, with
/// `own_sights`, at one of `sights`) shows the lamp's colour (within 4 a channel), as the painters
/// draw a glow; and there only on the pixels where nothing of the pass is nearer than `depth`.
struct gpu_glow {
    int x = 0, y = 0;
    int size = 2;
    float depth = 1; ///< as the depth kept (1 near to 0 far; 1: nothing hides it)
    std::array<std::uint8_t, 3> colour{};
    glow_look look{};
    bool own_sights = false;
    std::array<std::array<int, 2>, 4> sights{}; ///< pixels, each inside the pass's scissor
};

/// What a particle looks like (the numbers particle.frag knows them by).
enum class particle_shape : std::uint32_t { dot = 0, streak = 1, puff = 2 };

/// A particle drawn over the meshes of a pass (`mesh_layer::pass::particles`), as particle.vert
/// takes it (an instance): in the layer's pixels, its head at `from` and its tail at `to` (the
/// same place for one that is round).
struct gpu_particle {
    std::array<float, 2> from{}, to{};
    float radius = 1;
    float depth = 1; ///< as the depth kept (1 near to 0 far): what is nearer hides it
    std::array<std::uint8_t, 4> rgba{};
    particle_shape shape = particle_shape::dot;
};
static_assert(sizeof(gpu_particle) == 32);

/// A triangle of tinted glass drawn over the meshes of a pass (`mesh_layer::pass::panes`), as
/// pane.vert takes it (an instance): its corners in the layer's pixels, each with its depth as the
/// depth kept (1 near to 0 far), its colour, and how much of what is behind it the colour covers.
struct gpu_pane {
    std::array<std::array<float, 3>, 3> corners{};
    std::array<std::uint8_t, 4> rgba{};
};
static_assert(sizeof(gpu_pane) == 40);

class mesh_layer;

/// The work a device has done on shadow maps since it was opened.
struct shadow_work {
    std::uint64_t maps = 0;    ///< maps drawn
    std::uint64_t casters = 0; ///< meshes drawn into them
};

/// A GPU the painters draw with.
class gpu_surface {
public:
    virtual ~gpu_surface() = default;

    /// The device's name, as the driver gives it.
    virtual std::string name() const = 0;
    /// The graphics driver's name ("vulkan"); empty when unknown.
    virtual std::string driver() const { return {}; }
    /// The driver's version as it gives it; empty when unknown.
    virtual std::string driver_version() const { return {}; }
    /// The times a painter could not have this device draw what it asked: a layer it then drew
    /// itself, or a model left out. A measure of the device's speed is none where this has moved.
    std::uint64_t faults() const { return faults_; }
    void note_fault() { ++faults_; }
    /// The bits of its depth: 32 (a float), or 16 where the device has no 32-bit depth (then a
    /// raised face, `present::raised_depth`, is not raised).
    virtual int depth_bits() const { return 32; }
    virtual shadow_work shadows_drawn() const { return {}; }
    /// For tests: shadow maps of `size` pixels a side or more are from now on not to be had, as
    /// where the device has no memory for them. Faces are then lit without shadows.
    virtual void refuse_shadow_maps(int size) { (void)size; }
    /// Whether the device has gone (it failed, or was lost): nothing more can be drawn with it.
    virtual bool lost() const = 0;

    /// Keeps a mesh on the device: its points and three indices a triangle. Returns its number.
    virtual core::result<int> upload_mesh(std::span<const gpu_vertex> points,
                                          std::span<const std::uint32_t> indices) = 0;
    /// Gives meshes new points, all at once: what is drawn from here on has them, and what was
    /// drawn before is as it was. A device that cannot refuses it, and the meshes are as they were.
    virtual core::result<void> update_meshes(std::span<const mesh_update> meshes) {
        (void)meshes;
        return core::fail(core::errc::unsupported, "gpu: this device changes no meshes");
    }
    /// Keeps an RGBA picture on the device. Returns its number.
    virtual core::result<int> upload_texture(const content::image& rgba) = 0;
    /// Keeps a pattern with its smaller copies on the device. Returns its number. A device that
    /// draws none refuses it, and what would wear it is drawn without.
    virtual core::result<int> upload_pattern(const pattern& laid) {
        (void)laid;
        return core::fail(core::errc::unsupported, "gpu: this device draws no patterns");
    }
    virtual void release_pattern(int laid) { (void)laid; }
    virtual void release_mesh(int mesh) = 0;
    virtual void release_texture(int texture) = 0;

    /// Draws `draws` in order into a layer `width` x `height` pixels, clear to begin with, with a
    /// depth test, only inside `scissor`; and reads it back: an RGBA picture, alpha 0 where
    /// nothing was drawn.
    virtual core::result<content::image> draw_layer(int width, int height, const rect& scissor,
                                                    std::span<const gpu_draw> draws) = 0;

    /// Draws as `draw_layer` does and lays what was drawn over `target`, `width` x `height` RGBA
    /// pixels (see `lay_over`); nothing is written where it fails. This one reads the layer back
    /// as a picture first; a device may lay it from the memory it reads it back into.
    virtual core::result<void> draw_layer_over(int width, int height, const rect& scissor,
                                               std::span<const gpu_draw> draws,
                                               std::uint8_t* target);

    /// Draws a layer whose every pass a GPU may draw (`mesh_layer::all_on_gpu`) whole on the
    /// device, its glows with it, and reads it (of several samples, the mean of them) back into
    /// `rgba` (the layer's size, four bytes a pixel; see `mesh_layer`). Nothing is written where it
    /// fails, as it does on a device that cannot.
    virtual core::result<void> draw_samples(const mesh_layer& layer, std::uint8_t* rgba) {
        (void)layer, (void)rgba;
        return core::fail(core::errc::unsupported, "gpu: this device draws no whole layer");
    }

private:
    std::atomic<std::uint64_t> faults_{0};
};

/// The words of the error that says a GPU device lacks a feature the game needs to draw on it (a
/// depth format for the meshes, storage buffers): "gpu: missing feature: NAME". The game then
/// draws in software, and the reason it gives is "no NAME"
/// (games/common/present/graphics_report.h).
inline std::string missing_feature(std::string_view name) {
    return "gpu: missing feature: " + std::string(name);
}

/// Lays `count` RGBA pixels of a layer over as many of `target`: each pixel drawn (alpha not 0) is
/// written in its colour, opaque; the others are left as they were.
inline void lay_over(const std::uint8_t* layer, std::uint8_t* target, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        const auto* from = layer + i * 4;
        if (from[3] == 0)
            continue;
        auto* to = target + i * 4;
        to[0] = from[0], to[1] = from[1], to[2] = from[2], to[3] = 255;
    }
}

inline core::result<void> gpu_surface::draw_layer_over(int width, int height, const rect& scissor,
                                                       std::span<const gpu_draw> draws,
                                                       std::uint8_t* target) {
    auto layer = draw_layer(width, height, scissor, draws);
    if (!layer)
        return std::unexpected(layer.error());
    if (layer->width != width || layer->height != height || !layer->valid() ||
        layer->format != content::pixel_format::rgba8)
        return core::fail(core::errc::invalid, "gpu: the layer read back is not of the size asked for");
    lay_over(layer->pixels.data(), target,
             static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    return {};
}

} // namespace starspeed::render
