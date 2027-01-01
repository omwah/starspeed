#pragma once
/// The platform's GPU surface on an SDL GPU device (private to the platform: it names SDL).

#include "render/gpu_surface.h"

#include <SDL3/SDL.h>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>

namespace starspeed::platform {

class gpu_layer_drawer;

/// A GPU surface on its own SDL GPU device, which it owns. The video subsystem must be started
/// before it is made, and `shut_down` called before the subsystem stops; the object itself may
/// live on after that (painters may hold it), lost, and does nothing more.
class sdl_gpu_surface final : public render::gpu_surface {
public:
    /// A device made for SPIR-V on Vulkan, with the mesh painter's pipeline; or why not.
    static core::result<std::unique_ptr<sdl_gpu_surface>> create();
    ~sdl_gpu_surface() override;
    sdl_gpu_surface(const sdl_gpu_surface&) = delete;
    sdl_gpu_surface& operator=(const sdl_gpu_surface&) = delete;

    /// The device, for what draws on it beside the painters (null once shut down).
    SDL_GPUDevice* device() const { return device_; }
    /// Marks the device lost (the platform was told so): nothing more is drawn with it.
    void mark_lost() { lost_ = true; }
    /// Lets go of everything on the device and the device itself; from here on it is lost.
    void shut_down();

    std::string name() const override;
    std::string driver() const override;
    std::string driver_version() const override;
    int depth_bits() const override {
        return depth_format_ == SDL_GPU_TEXTUREFORMAT_D32_FLOAT ? 32 : 16;
    }
    bool lost() const override { return lost_ || !device_; }
    core::result<int> upload_mesh(std::span<const render::gpu_vertex> points,
                                  std::span<const std::uint32_t> indices) override;
    core::result<void> update_meshes(std::span<const render::mesh_update> meshes) override;
    core::result<int> upload_texture(const content::image& rgba) override;
    core::result<int> upload_pattern(const render::pattern& laid) override;
    void release_pattern(int laid) override;
    void release_mesh(int mesh) override;
    void release_texture(int texture) override;
    core::result<content::image> draw_layer(int width, int height, const render::rect& scissor,
                                            std::span<const render::gpu_draw> draws) override;
    core::result<void> draw_layer_over(int width, int height, const render::rect& scissor,
                                       std::span<const render::gpu_draw> draws,
                                       std::uint8_t* target) override;
    core::result<void> draw_samples(const render::mesh_layer& layer, std::uint8_t* rgba) override;

    /// What `draw_samples` draws layers with, and holds the last of them still, for a test to read
    /// again (null: it has drawn none).
    const gpu_layer_drawer* layers_drawn_with() const { return samples_.get(); }

    /// The format of the depth a layer's draws are drawn with (D32 where the device can draw it,
    /// else D16).
    SDL_GPUTextureFormat depth_format() const { return depth_format_; }
    /// Records `draws` into `pass`, as `draw_layer` draws them: a render pass on a colour target
    /// of R8G8B8A8_UNORM, `width` x `height`, and a depth target of `depth_format()`, the draws
    /// only inside `scissor` (held to the target). A draw of a mesh this device does not hold (let
    /// go of, or refused) is left out. For the frame executor, which draws a frame's meshes in its
    /// own command buffer.
    void record_draws(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, int width, int height,
                      const render::rect& scissor, std::span<const render::gpu_draw> draws) const;
    /// Makes what `record_shadows` of `draws` draws with, where it is not made yet: before anything
    /// is recorded in the command buffer that is for (see `gpu_layer_drawer::ready`).
    void ready_shadows(std::span<const render::gpu_draw> draws) const;
    /// Records the shadow maps of the sun that `draws` are lit by, in passes of their own:
    /// before the render pass that `record_draws` draws them in. (Nothing where none of them is lit
    /// by a sun, or the maps hold that sun's already in `cmd`.) Where the device cannot draw
    /// shadow maps the draws are drawn lit by the same way, without them.
    void record_shadows(SDL_GPUCommandBuffer* cmd,
                        std::span<const render::gpu_draw> draws) const;
    render::shadow_work shadows_drawn() const override { return shadow_work_; }
    void refuse_shadow_maps(int size) override;

private:
    struct mesh_buffers {
        SDL_GPUBuffer* points = nullptr;
        SDL_GPUBuffer* indices = nullptr;
        std::uint32_t index_count = 0;
        std::uint32_t size = 0; ///< of its points, in bytes
    };
    /// The pipelines of one sort of mesh, one to each `gpu_draw::cull` (0, 1 and -1).
    struct three_pipelines {
        SDL_GPUGraphicsPipeline* both = nullptr;
        SDL_GPUGraphicsPipeline* kept = nullptr;
        SDL_GPUGraphicsPipeline* mirrored = nullptr;
        SDL_GPUGraphicsPipeline* of(int cull) const {
            return cull > 0 ? kept : cull < 0 ? mirrored : both;
        }
    };
    /// A pattern on the device.
    struct kept_pattern {
        SDL_GPUTexture* texture = nullptr;
        bool round = false;
        render::pattern::kind what = render::pattern::kind::detail;
    };
    /// What the draw `d` has laid on it of what the device holds (null: nothing of that).
    struct found_laid {
        const kept_pattern* pattern = nullptr;
        const kept_pattern* mark = nullptr;
        bool any() const { return pattern || mark; }
    };
    found_laid laid_on(const render::gpu_draw& d) const;
    /// Binds the pictures of a patterned draw and gives its shader the rest: its pattern after the
    /// first `samplers` pictures.
    void bind_laid(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, const render::gpu_draw& d,
                   const found_laid& laid, std::uint32_t samplers) const;
    /// Makes the pipelines of what has a pattern or a marking, and their samplers, with the first
    /// pattern. Where one cannot be had none is kept, and it is an error.
    core::result<void> make_patterned();
    /// Three pipelines of a mesh's shaders with patterns (none: one could not be made).
    three_pipelines make_three(std::span<const std::uint32_t> vertex_code,
                               std::span<const std::uint32_t> fragment_code,
                               std::uint32_t samplers) const;
    void release_three(three_pipelines& three) const;
    /// The pipelines of a mesh whose picture cuts holes in it, made when first asked for (none:
    /// they could not be had, and the mesh is drawn whole).
    const three_pipelines& cutting(bool sunlit, bool patterned) const;
    /// And of its shadow, in the sun's maps or a lamp's.
    SDL_GPUGraphicsPipeline* cutting_shadow(bool lamps) const;
    void release_cutting() const;
    void release_patterned();
    sdl_gpu_surface() = default;
    /// Draws the layer, reads it back and maps what was read: its pixels until the read-back
    /// buffer is unmapped (by the caller).
    core::result<const std::uint8_t*> draw_and_map(int width, int height, const render::rect& scissor,
                                                   std::span<const render::gpu_draw> draws);
    /// Copies `size` bytes from `data` to `buffer` (or, with `texture`, a w x h picture there),
    /// waiting until it is done.
    core::result<void> upload(const void* data, std::uint32_t size, SDL_GPUBuffer* buffer,
                              SDL_GPUTexture* texture = nullptr, std::uint32_t w = 0,
                              std::uint32_t h = 0);
    /// The same with the copying left to `record`, from the transfer buffer that holds `data`.
    core::result<void> upload(
        const void* data, std::uint32_t size,
        const std::function<void(SDL_GPUCopyPass*, SDL_GPUTransferBuffer*)>& record);
    /// Makes the layer's targets and read-back buffer for a size, keeping them for the next.
    core::result<void> size_layer(int width, int height);
    /// Says the device failed at `what` (a command buffer, a submission), and keeps it from
    /// being used again.
    core::error device_failed(const char* what);
    /// Says one thing could not be had (a buffer, a texture too large): it is refused, and the
    /// device goes on.
    static core::error refused(const char* what);
    void release_layer();
    /// Makes the pipelines of the faces lit by a sun or lamps, at the first draw that has one;
    /// where one cannot be had, none is kept and the faces are lit without shadows or lamps.
    void make_sunlit() const;
    void release_sunlit() const;
    /// Has the shadow maps at `size` pixels a side. False where they cannot be had, which is said
    /// once and remembered: that size is not asked for again.
    bool size_shadow_maps(int size) const;
    /// The same of the lamps' shadow maps, of `render::lamp_map_size` pixels a side.
    bool have_lamp_maps() const;
    /// Makes each of `maps` anew, `size` pixels a side; false, and none kept, where one cannot be.
    bool make_shadow_maps(std::span<SDL_GPUTexture*> maps, int size) const;
    void drop_shadow_maps(std::span<SDL_GPUTexture*> maps) const;
    /// What was recorded of the shadow maps was submitted: the maps hold it for later command
    /// buffers too. Or it was not: they hold nothing.
    void shadows_submitted() const { shadows_in_ = nullptr; }
    void shadows_dropped() const { shadows_of_ = 0; }

    SDL_GPUDevice* device_ = nullptr;
    mutable bool sunlit_tried_ = false;
    mutable SDL_GPUGraphicsPipeline* sunlit_ = nullptr; ///< the three of `pipeline_`, sunlit
    mutable SDL_GPUGraphicsPipeline* sunlit_kept_ = nullptr;
    mutable SDL_GPUGraphicsPipeline* sunlit_mirrored_ = nullptr;
    mutable SDL_GPUGraphicsPipeline* shadow_ = nullptr; ///< a mesh drawn into a shadow map
    mutable SDL_GPUGraphicsPipeline* lamp_shadow_ = nullptr; ///< and into a lamp's
    mutable SDL_GPUSampler* shadow_sampler_ = nullptr;
    mutable SDL_GPUTextureFormat shadow_format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    /// The shadow maps, of `shadow_size_` pixels each way, made when first drawn; the sun's pass
    /// they hold (`shadows_none_`: that pass has no shadows), and the command buffer it was
    /// recorded in while that is not yet submitted.
    mutable SDL_GPUTexture* shadow_maps_[render::sun_maps] = {};
    mutable int shadow_size_ = 0;
    mutable int shadow_size_refused_ = 1 << 30;
    mutable std::uint64_t shadows_of_ = 0;
    mutable bool shadows_none_ = false;
    /// The lamps' shadow maps, made when first drawn, and whether that pass has any.
    mutable SDL_GPUTexture* lamp_maps_[render::lamp_maps] = {};
    mutable bool lamp_maps_refused_ = false;
    mutable bool lamp_shadows_none_ = true;
    mutable SDL_GPUCommandBuffer* shadows_in_ = nullptr;
    mutable render::shadow_work shadow_work_;
    SDL_GPUTexture* black_ = nullptr; ///< bound for a map where there is none: nothing is shaded
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* pipeline_kept_ = nullptr;     ///< `gpu_draw::cull` of 1
    SDL_GPUGraphicsPipeline* pipeline_mirrored_ = nullptr; ///< and of -1
    SDL_GPUGraphicsPipeline* ball_ = nullptr;              ///< the same three for a ball
    SDL_GPUGraphicsPipeline* ball_kept_ = nullptr;         ///< (`gpu_draw::ball`)
    SDL_GPUGraphicsPipeline* ball_mirrored_ = nullptr;
    /// The same three of each sort for what has a pattern or a marking, and what those are looked
    /// up with: smoothly, between a picture's smaller copies too.
    bool patterned_tried_ = false;
    three_pipelines patterned_, patterned_ball_;
    mutable bool patterned_sunlit_tried_ = false;
    mutable three_pipelines patterned_sunlit_;
    /// The same of `sunlit_` and `patterned_sunlit_` where shadows have sharp edges and no lamp
    /// throws any: the same picture, drawn quicker (none: the others draw it).
    mutable bool sharp_tried_ = false, patterned_sharp_tried_ = false;
    mutable three_pipelines sharp_sunlit_, patterned_sharp_;
    /// Those of what has holes cut in it by its picture: plain, sunlit, patterned, and both.
    mutable std::array<bool, 4> cutting_tried_{};
    mutable std::array<three_pipelines, 4> cutting_{};
    mutable bool cutting_shadow_tried_ = false;
    mutable SDL_GPUGraphicsPipeline* cutting_shadow_ = nullptr;
    mutable SDL_GPUGraphicsPipeline* cutting_lamp_shadow_ = nullptr;
    SDL_GPUSampler* pattern_sampler_ = nullptr; ///< repeated
    SDL_GPUSampler* mark_sampler_ = nullptr;    ///< held to its edge
    static constexpr int none_yet = -1, being_made = -2;
    int no_round_ = none_yet; ///< a round pattern that changes nothing, bound where there is none
    std::map<int, kept_pattern> patterns_;
    SDL_GPUSampler* sampler_ = nullptr;
    SDL_GPUTexture* white_ = nullptr;
    SDL_GPUTextureFormat depth_format_ = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    SDL_GPUTexture* colour_ = nullptr;
    SDL_GPUTexture* depth_ = nullptr;
    SDL_GPUTransferBuffer* read_back_ = nullptr;
    /// What new points of meshes are sent through (`update_meshes`), and its size.
    SDL_GPUTransferBuffer* moved_ = nullptr;
    std::uint32_t moved_size_ = 0;
    int layer_w_ = 0, layer_h_ = 0;
    /// What draws the layers of several samples (made for the first of them), and the memory they
    /// are read back into.
    std::unique_ptr<gpu_layer_drawer> samples_;
    SDL_GPUTransferBuffer* samples_back_ = nullptr;
    std::uint32_t samples_back_size_ = 0;
    std::map<int, mesh_buffers> meshes_;
    std::map<int, SDL_GPUTexture*> textures_;
    int next_ = 1;
    bool lost_ = false;
};

/// The device's own surface behind a GPU `open_gpu` made (null: `gpu` is no such GPU).
sdl_gpu_surface* sdl_surface_of(render::gpu_surface& gpu);

} // namespace starspeed::platform
