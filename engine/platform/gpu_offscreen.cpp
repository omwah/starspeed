// The GPU executor with no window: each frame composed and handed over, one in flight.

#include "core/frame_stages.h"
#include "platform/gpu.h"
#include "platform/gpu_frames.h"
#include "platform/sdl_gpu.h"

#include <SDL3/SDL.h>
#include <cstring>
#include <string>
#include <utility>

namespace starspeed::platform {
namespace {

using core::errc;

auto failed(const std::string& what) {
    return core::fail(errc::io, "gpu: " + what + ": " + SDL_GetError());
}

class sdl_offscreen final : public offscreen_executor {
public:
    sdl_offscreen(std::shared_ptr<render::gpu_surface> gpu, SDL_GPUDevice* device,
                  std::unique_ptr<gpu_frame_executor> executor)
        : gpu_(std::move(gpu)), device_(device), executor_(std::move(executor)) {}
    ~sdl_offscreen() override {
        static_cast<void>(finish());
        executor_.reset();
    }

    core::result<void> present(const render::frame& frame) override {
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
        if (!cmd)
            return failed("no command buffer");
        if (auto composed = executor_->compose(cmd, frame); !composed) {
            SDL_CancelGPUCommandBuffer(cmd);
            executor_->forget();
            return composed;
        }
        SDL_GPUFence* const handed = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        if (!handed)
            return failed("the frame was not handed over");
        // (The frame before is waited for: as in the window, one is in flight.)
        auto waited = finish();
        fence_ = handed;
        return waited;
    }

    core::result<void> finish() override {
        if (!fence_)
            return {};
        const core::stage_scope waiting(core::stage::mesh_wait);
        const bool done = SDL_WaitForGPUFences(device_, true, &fence_, 1);
        SDL_ReleaseGPUFence(device_, fence_);
        fence_ = nullptr;
        if (!done)
            return failed("a frame was not finished");
        return {};
    }

    core::result<content::image> picture() override {
        if (auto done = finish(); !done)
            return std::unexpected(done.error());
        const int width = executor_->width(), height = executor_->height();
        if (width <= 0 || height <= 0)
            return core::fail(errc::invalid, "gpu: no frame has been made");
        const std::uint32_t bytes =
            static_cast<std::uint32_t>(width) * static_cast<std::uint32_t>(height) * 4;
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = bytes;
        SDL_GPUTransferBuffer* const back = SDL_CreateGPUTransferBuffer(device_, &info);
        if (!back)
            return failed("no transfer buffer");
        const auto read = [&]() -> core::result<content::image> {
            SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
            if (!cmd)
                return failed("no command buffer");
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
            if (!copy) {
                SDL_CancelGPUCommandBuffer(cmd);
                return failed("no copy pass");
            }
            SDL_GPUTextureRegion from{};
            from.texture = executor_->picture();
            from.w = static_cast<std::uint32_t>(width);
            from.h = static_cast<std::uint32_t>(height);
            from.d = 1;
            SDL_GPUTextureTransferInfo to{};
            to.transfer_buffer = back;
            SDL_DownloadFromGPUTexture(copy, &from, &to);
            SDL_EndGPUCopyPass(copy);
            SDL_GPUFence* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
            const bool done = fence && SDL_WaitForGPUFences(device_, true, &fence, 1);
            if (fence)
                SDL_ReleaseGPUFence(device_, fence);
            const void* const pixels =
                done ? SDL_MapGPUTransferBuffer(device_, back, false) : nullptr;
            if (!pixels)
                return failed("the picture was not read back");
            content::image out;
            out.width = width;
            out.height = height;
            out.format = content::pixel_format::rgba8;
            out.pixels.resize(bytes);
            std::memcpy(out.pixels.data(), pixels, bytes);
            SDL_UnmapGPUTransferBuffer(device_, back);
            return out;
        }();
        SDL_ReleaseGPUTransferBuffer(device_, back);
        return read;
    }

private:
    std::shared_ptr<render::gpu_surface> gpu_; ///< the device's owner, kept while this lasts
    SDL_GPUDevice* device_;
    std::unique_ptr<gpu_frame_executor> executor_;
    SDL_GPUFence* fence_ = nullptr;
};

} // namespace

core::result<std::unique_ptr<offscreen_executor>>
make_offscreen_executor(const std::shared_ptr<render::gpu_surface>& gpu) {
    sdl_gpu_surface* const surface = gpu ? sdl_surface_of(*gpu) : nullptr;
    if (!surface || !surface->device())
        return core::fail(errc::unsupported, "gpu: not a GPU opened to draw off screen with");
    auto made = gpu_frame_executor::create(surface->device(), SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                           surface);
    if (!made)
        return std::unexpected(made.error());
    return std::make_unique<sdl_offscreen>(gpu, surface->device(), std::move(*made));
}

} // namespace starspeed::platform
