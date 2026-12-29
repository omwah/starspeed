#pragma once
/// The layer of meshes of a frame drawn on the GPU (private to the platform): the passes' draws
/// and their glows, and for a layer of several samples a pixel the mean of them. The frame executor
/// draws a frame's layer with one in its own command buffer; the painters' GPU draws a layer of
/// several samples with another, to be read back (`sdl_gpu_surface::draw_samples`).

#include "core/error.h"
#include "render/frame.h"

#include <SDL3/SDL.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace starspeed::platform {

class sdl_gpu_surface;

/// One disc of a glow, as glow.vert takes it (an instance).
struct glow_ring {
    std::int32_t ring[4];   ///< the middle's pixel, the radius, the weight in 256ths
    std::uint8_t rgba[4];   ///< the lamp's colour
    std::int32_t sights[8]; ///< the four pixels it is in sight at (each the middle, unless given)
    float depth;            ///< what the pass drew nearer than this hides it
};
static_assert(sizeof(glow_ring) == 56);

/// The glows of a layer the GPU draws: each lamp's discs, outermost first, in the passes' order.
std::vector<glow_ring> rings_of(const render::mesh_layer& layer);
/// The layer's particles, in the passes' order.
std::vector<render::gpu_particle> particles_of(const render::mesh_layer& layer);
/// Its panes of glass, in the passes' order.
std::vector<render::gpu_pane> panes_of(const render::mesh_layer& layer);
/// What the buffer `gpu_layer_drawer::instances` is to hold for a layer: its glows' discs, then its
/// particles, then its panes.
std::vector<std::byte> instances_of(std::span<const glow_ring> rings,
                                    std::span<const render::gpu_particle> particles,
                                    std::span<const render::gpu_pane> panes);

class gpu_layer_drawer {
public:
    /// One on `device`, drawing the meshes of `meshes` (the painters' GPU on that device; null: it
    /// draws no layer, and has a clear texture of one pixel to bind). Neither is owned. Or why not.
    static core::result<std::unique_ptr<gpu_layer_drawer>> create(SDL_GPUDevice* device,
                                                                  const sdl_gpu_surface* meshes);
    ~gpu_layer_drawer();
    gpu_layer_drawer(const gpu_layer_drawer&) = delete;
    gpu_layer_drawer& operator=(const gpu_layer_drawer&) = delete;

    /// Whether it can draw `layer`: every pass is one a GPU may draw, all of colours or all of
    /// indices; and of several samples, no more than `render::most_samples`, all of colours, on a
    /// device that can add them up (blend on a target of half floats).
    bool draws(const render::mesh_layer& layer) const;

    /// The buffer the layer's glows, particles and panes are read from, which the caller fills with
    /// `instances_of` the layer before `record`; made to hold at least `bytes`.
    core::result<void> size_instances(std::uint32_t bytes);
    SDL_GPUBuffer* instances() const { return instances_; }

    /// Makes all that `layer` (one it `draws`) is drawn with, for the `record` that follows; with
    /// `lay_particles`, that is to lay its particles over it too. Nothing may be recorded yet in
    /// the command buffer it is to be recorded in: SDL submits a command buffer of its own for each
    /// texture it makes, and a submission may move other textures in the device's memory, as they
    /// are at that moment. What an open command buffer has drawn on a texture so moved is lost (SDL
    /// before 3.4.24, on Vulkan, with no window on the device).
    core::result<void> ready(const render::mesh_layer& layer, bool lay_particles);

    /// Records `layer`, the one `ready` was last called for, drawn on `texture()`: each pass's
    /// draws with a depth of the pass's own, then its glows. Of a layer of several samples, that
    /// for each of them, each then added to the sums of them, and the mean of the sums at the end.
    /// Panes and particles are drawn on a picture of their own, `particles()`, against the depths
    /// of their pass: for compose.frag to lay over the layer, or, where `ready` was told so, laid
    /// over it here last of all. A device that cannot draw them has them left out. It makes nothing
    /// on the device (see `ready`).
    core::result<void> record(SDL_GPUCommandBuffer* cmd, const render::mesh_layer& layer);

    /// What the last layer recorded is on (at least 1 x 1): R8G8B8A8_UNORM, of the layer's size; of
    /// a layer of several samples, the mean, its alpha the share of the samples that drew.
    SDL_GPUTexture* texture() const { return averaged_ ? average_ : layer_; }
    /// Whether the alpha of `texture()` is the share of the pixel that is covered (a mean);
    /// otherwise a pixel with any alpha is wholly drawn.
    bool shares() const { return averaged_; }
    /// The last layer's panes and particles, their colour times their coverage, still to be laid
    /// over it: of use inside `particles_box()` alone (0 wide: there are none, and this is any
    /// texture).
    SDL_GPUTexture* particles() const { return particles_ ? particles_ : layer_; }
    const render::rect& particles_box() const { return box_; }
    /// What the particles were laid on before that was copied over the layer, right inside
    /// `particles_box()` alone (null: none has been laid here). For a test to read.
    SDL_GPUTexture* laid() const { return laid_; }

private:
    gpu_layer_drawer() = default;
    core::result<void> size_layer(int width, int height);
    core::result<void> size_sums(int width, int height);
    /// Has what particles are drawn with, and their picture, ready, and with `laid_here` what they
    /// are laid over the layer with: false where the device cannot.
    bool ready_particles(int width, int height, bool laid_here);
    void release_particles();
    /// Lays the last layer's particles over it, inside their box.
    core::result<void> lay_particles(SDL_GPUCommandBuffer* cmd);
    /// Some of the instances: `count` of them that begin `at` bytes into the buffer.
    struct instance_run {
        std::uint32_t at = 0, count = 0;
    };
    /// Has what panes are drawn with ready: false where the device cannot draw them.
    bool ready_panes();
    /// Records the panes and then the particles, drawn inside `cut` against the depths the last
    /// pass left.
    core::result<void> record_particles(SDL_GPUCommandBuffer* cmd, const SDL_Rect& cut,
                                        const instance_run& panes, const instance_run& particles);
    /// Records the passes of sample `sample`, on a clear layer.
    core::result<void> record_sample(SDL_GPUCommandBuffer* cmd, const render::mesh_layer& layer,
                                     int sample);
    /// Records every sample of `layer`, and the mean of them.
    core::result<void> record_mean(SDL_GPUCommandBuffer* cmd, const render::mesh_layer& layer);
    /// Records every pixel of `target` (inside `cut`, if given) drawn by `pipeline` from `from` (and
    /// `also`, if given).
    core::result<void> fill(SDL_GPUCommandBuffer* cmd, SDL_GPUGraphicsPipeline* pipeline,
                            SDL_GPUTexture* from, const SDL_GPUColorTargetInfo& target,
                            SDL_GPUTexture* also = nullptr, const SDL_Rect* cut = nullptr);

    SDL_GPUDevice* device_ = nullptr;
    const sdl_gpu_surface* meshes_ = nullptr;
    SDL_GPUGraphicsPipeline* glow_colour_ = nullptr;
    SDL_GPUGraphicsPipeline* glow_alpha_ = nullptr;
    SDL_GPUGraphicsPipeline* add_ = nullptr;  ///< a sample added to the sums (null: it cannot)
    SDL_GPUGraphicsPipeline* mean_ = nullptr; ///< the mean of the sums (null: it cannot)
    /// Made when a layer with particles is first drawn; `no_particles_`: they could not be.
    SDL_GPUGraphicsPipeline* particle_ = nullptr;
    SDL_GPUGraphicsPipeline* lay_ = nullptr; ///< the particles laid over the layer
    bool no_particles_ = false;
    /// The same for the panes of glass.
    SDL_GPUGraphicsPipeline* pane_ = nullptr;
    bool no_panes_ = false;
    SDL_GPUSampler* nearest_ = nullptr;
    SDL_GPUTexture* layer_ = nullptr;
    SDL_GPUTexture* depth_ = nullptr;
    /// The layer's colours as a pass left them, before its glows, for glow.vert to read.
    SDL_GPUTexture* colours_ = nullptr;
    int layer_w_ = 0, layer_h_ = 0;
    /// The sums of the samples and the mean of them, made when a layer of several is first drawn.
    SDL_GPUTexture* sums_ = nullptr;
    SDL_GPUTexture* average_ = nullptr;
    int sums_w_ = 0, sums_h_ = 0;
    bool averaged_ = false; ///< the last layer recorded was of several samples
    /// The particles' own picture (colour times coverage), and one the layer with them laid over it
    /// is made on. Made when first drawn on, and let go of once many layers have had none.
    SDL_GPUTexture* particles_ = nullptr;
    SDL_GPUTexture* laid_ = nullptr;
    int particles_w_ = 0, particles_h_ = 0;
    bool lay_here_ = false;       ///< the layer's particles are to be laid over it here
    int without_ = 0;             ///< layers drawn since the last with particles
    bool particles_clear_ = true; ///< no pane or particle of this layer is recorded yet
    render::rect box_{};          ///< round all the last layer's panes and particles
    SDL_GPUBuffer* instances_ = nullptr;
    std::uint32_t instances_size_ = 0;
};

} // namespace starspeed::platform
