#pragma once
/// The GPU executor of a frame told in its layers (`render::frame`), private to the platform (it
/// names SDL). It keeps each plane of the frame on the device as a texture of the picture's size,
/// sends only the rows that changed since the frame before, and has the GPU make the picture
/// (`compose`: the palette looked up there, the layer of meshes and the over planes laid on in the
/// frame's order, the colours waiting on what is under them laid on by the GPU's blending) and
/// show it scaled on a target (`show`: the window's swapchain, or a test's texture), with the F3
/// overlay over it. The software executor (`render::execute_software`) stays the truth: the
/// picture made here is the same but for the blended colours, which may differ by one in a
/// channel each.

#include "content/content.h"
#include "core/error.h"
#include "render/frame.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace starspeed::platform {

/// The planes kept on the device, each a texture of the picture's size: the under planes (index,
/// marks, colour), the layer of meshes where it lands, the over planes and their covers.
enum class frame_plane : std::uint8_t {
    under_index,
    under_marks,
    under_colour,
    meshes,
    over_index,
    over_marks,
    over_colour,
    covers,
    count
};
inline constexpr std::size_t frame_plane_count = static_cast<std::size_t>(frame_plane::count);

/// What the executor sent the device for a frame.
struct frame_sent {
    std::array<int, frame_plane_count> rows{}; ///< rows of each plane sent
    std::uint64_t bytes = 0;                   ///< all that was sent: planes, palettes, colours
    bool palettes = false;                     ///< the palettes were sent (they changed)
    std::size_t blends = 0;                    ///< colours laid on by the GPU's blending
    /// The pixels (row-major) those colours were laid on, in the order laid (a pixel once for each
    /// colour): the only pixels of the picture that may differ from the software executor's.
    std::vector<std::uint32_t> blended_at;
    int rows_of(frame_plane p) const { return rows[static_cast<std::size_t>(p)]; }
};

class gpu_frame_executor {
public:
    /// An executor on `device` (not owned; it must outlive the executor) whose pictures are shown
    /// on targets of format `target` (the window's swapchain's); or why not (a plane's format the
    /// device cannot sample, a shader or pipeline it refuses).
    static core::result<std::unique_ptr<gpu_frame_executor>> create(SDL_GPUDevice* device,
                                                                    SDL_GPUTextureFormat target);
    ~gpu_frame_executor();
    gpu_frame_executor(const gpu_frame_executor&) = delete;
    gpu_frame_executor& operator=(const gpu_frame_executor&) = delete;

    /// Records in `cmd` what makes the picture of `f`: the rows of its planes that changed since
    /// the frame before (and, where its size changed, all of them, in new textures), its palettes
    /// where they changed, its waiting colours; then the picture made of them, in the executor's
    /// picture (`picture()`, the frame's size). The layer's passes are drawn first where they are
    /// not yet (`render::draw_layer_passes`). Fails where the frame cannot be made here (a plane
    /// shorter than the frame, no pixels, a texture or buffer refused): nothing is recorded then,
    /// and the textures are taken to hold nothing known.
    core::result<void> compose(SDL_GPUCommandBuffer* cmd, const render::frame& f);

    /// Records the picture shown on `target`, `width` x `height` pixels of the format given at
    /// creation: black, with the picture on it as large as fits whole and centred (as SDL's
    /// renderer shows a picture with letterbox presentation), sampled linearly with `smooth`, else
    /// the nearest pixel; then `overlay` (an RGBA picture; empty: none) over it at the picture's
    /// pixel (2, `overlay_top`), blended by its alpha, scaled with the picture.
    core::result<void> show(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target, int width,
                            int height, bool smooth, const content::image& overlay,
                            int overlay_top);

    /// The picture's size (that of the last frame composed; 0 before one).
    int width() const { return width_; }
    int height() const { return height_; }
    /// The picture last composed (RGBA, 8 bits a channel, unsigned normalised), for a test to read.
    SDL_GPUTexture* picture() const { return picture_; }
    /// What the last frame composed sent.
    const frame_sent& sent() const { return sent_; }

    /// Takes the textures to hold nothing known: the next frame sends all of each plane.
    void forget();

private:
    struct plane_store;
    struct upload;
    gpu_frame_executor() = default;
    core::result<void> size_planes(int width, int height);
    void release_planes();
    core::result<void> ensure_transfer(std::uint32_t bytes);
    core::result<void> ensure_blend_buffer(std::uint32_t bytes);

    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* compose_ = nullptr;
    SDL_GPUGraphicsPipeline* blend_ = nullptr;
    SDL_GPUGraphicsPipeline* show_ = nullptr;
    SDL_GPUGraphicsPipeline* overlay_ = nullptr;
    SDL_GPUSampler* nearest_ = nullptr;
    SDL_GPUSampler* linear_ = nullptr;
    SDL_GPUTexture* picture_ = nullptr;
    SDL_GPUTexture* palettes_ = nullptr;
    SDL_GPUTexture* overlay_texture_ = nullptr;
    int overlay_w_ = 0, overlay_h_ = 0;
    std::vector<std::uint8_t> overlay_sent_; ///< the overlay's pixels as last sent
    SDL_GPUTransferBuffer* transfer_ = nullptr;
    std::uint32_t transfer_size_ = 0;
    SDL_GPUBuffer* blend_buffer_ = nullptr;
    std::uint32_t blend_size_ = 0;
    std::vector<std::unique_ptr<plane_store>> planes_;
    std::array<std::uint8_t, 256 * 2 * 4> palettes_sent_{};
    bool palettes_known_ = false;
    render::layer_place meshes_sent_at_{}; ///< where the layer's rows last sent were
    int width_ = 0, height_ = 0;
    frame_sent sent_;
};

} // namespace starspeed::platform
