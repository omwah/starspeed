#pragma once
/// The platform's GPU surface on an SDL GPU device (private to the platform: it names SDL).

#include "render/gpu_surface.h"

#include <SDL3/SDL.h>
#include <cstdint>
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

    /// The device, for a 2D renderer that shares it (null once shut down).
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
    core::result<int> upload_texture(const content::image& rgba) override;
    void begin_uploads() override { batching_ = true; }
    void end_uploads() override;
    void release_mesh(int mesh) override;
    void release_texture(int texture) override;
    core::result<content::image> draw_layer(int width, int height, const render::rect& scissor,
                                            std::span<const render::gpu_draw> draws) override;
    core::result<void> draw_layer_over(int width, int height, const render::rect& scissor,
                                       std::span<const render::gpu_draw> draws,
                                       std::uint8_t* target) override;
    core::result<void> draw_samples(const render::mesh_layer& layer, std::uint8_t* rgba) override;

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

private:
    struct mesh_buffers {
        SDL_GPUBuffer* points = nullptr;
        SDL_GPUBuffer* indices = nullptr;
        std::uint32_t index_count = 0;
    };
    sdl_gpu_surface() = default;
    /// Draws the layer, reads it back and maps what was read: its pixels until the read-back
    /// buffer is unmapped (by the caller).
    core::result<const std::uint8_t*> draw_and_map(int width, int height, const render::rect& scissor,
                                                   std::span<const render::gpu_draw> draws);
    /// Records into `copy` the copy of `size` bytes from `data` to `buffer` (or, with `texture`,
    /// of a w x h picture there).
    core::result<void> record_upload(SDL_GPUCopyPass* copy, const void* data, std::uint32_t size,
                                     SDL_GPUBuffer* buffer, SDL_GPUTexture* texture = nullptr,
                                     std::uint32_t w = 0, std::uint32_t h = 0);
    /// Sends the same: with the others where uploads are being gathered, else at once. What is
    /// submitted later runs after it, so nothing is waited for.
    core::result<void> upload(const void* data, std::uint32_t size, SDL_GPUBuffer* buffer,
                              SDL_GPUTexture* texture = nullptr, std::uint32_t w = 0,
                              std::uint32_t h = 0);
    /// Makes the layer's targets and read-back buffer for a size, keeping them for the next.
    core::result<void> size_layer(int width, int height);
    /// Says the device failed at `what` (a command buffer, a submission), and keeps it from
    /// being used again.
    core::error device_failed(const char* what);
    /// Says one thing could not be had (a buffer, a texture too large): it is refused, and the
    /// device goes on.
    static core::error refused(const char* what);
    void release_layer();

    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    SDL_GPUSampler* sampler_ = nullptr;
    SDL_GPUTexture* white_ = nullptr;
    SDL_GPUTextureFormat depth_format_ = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    SDL_GPUTexture* colour_ = nullptr;
    SDL_GPUTexture* depth_ = nullptr;
    SDL_GPUTransferBuffer* read_back_ = nullptr;
    int layer_w_ = 0, layer_h_ = 0;
    /// What draws the layers of several samples (made for the first of them), and the memory they
    /// are read back into.
    std::unique_ptr<gpu_layer_drawer> samples_;
    SDL_GPUTransferBuffer* samples_back_ = nullptr;
    std::uint32_t samples_back_size_ = 0;
    std::map<int, mesh_buffers> meshes_;
    std::map<int, SDL_GPUTexture*> textures_;
    int next_ = 1;
    /// Whether uploads are being gathered, whether a mesh is among them (then they are waited
    /// for), and the commands they are gathered in (from the first).
    bool batching_ = false;
    bool batch_meshes_ = false;
    SDL_GPUCommandBuffer* batch_ = nullptr;
    SDL_GPUCopyPass* batch_copy_ = nullptr;
    /// What is uploaded goes through one buffer, filled from the front and begun again (cycled)
    /// when it is full: making and freeing one for each upload costs many times the copy.
    SDL_GPUTransferBuffer* staging_ = nullptr;
    std::uint32_t staging_at_ = 0;
    int staging_cycles_ = 0;
    bool lost_ = false;
};

/// The device's own surface behind a GPU `open_gpu` made (null: `gpu` is no such GPU).
sdl_gpu_surface* sdl_surface_of(render::gpu_surface& gpu);

} // namespace starspeed::platform
