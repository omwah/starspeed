#pragma once
/// The GPU executor of a frame told in its layers (`render::frame`), private to the platform (it
/// names SDL). It keeps each plane of the frame on the device as a texture of the picture's size,
/// sends only the rows that changed since the frame before, and has the GPU make the picture
/// (`compose`: the palette looked up there, the layer of meshes and the over planes laid on in the
/// frame's order, the colours waiting on what is under them laid on by the GPU's blending) and
/// show it scaled on a target (`show`: the window's swapchain, or a test's texture), with the F3
/// overlay over it. The layer of meshes is drawn by the GPU in the same command buffer where its
/// passes allow it (the GPU painter's: their draws, with depth, and the lamps' glows), with no
/// read back; otherwise it is drawn on the processor and sent as a plane. The software executor
/// (`render::execute_software`) stays the truth: the picture made here is the same but for the
/// blended colours, which may differ by one in a channel each, the glows the GPU draws (their
/// rounding, and whether a lamp is in sight, are the GPU's: see `compose`), and the world's brushes
/// and the effects a frame keeps (`render::world_brushes`, `render::effect_brushes`), which the GPU
/// draws as strokes at the picture's pixels and at their finer places, where the processor draws
/// them a unit at a time where the units are.

#include "content/content.h"
#include "core/error.h"
#include "platform/letterbox.h"
#include "render/frame.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace starspeed::platform {

class sdl_gpu_surface;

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
    /// The layer of meshes was drawn by the GPU in the frame's command buffer (not sent as a
    /// plane), with so many draws and rings of glows (three a glow).
    bool layer_drawn = false;
    std::size_t draws = 0;
    std::size_t glow_rings = 0;
    /// The world's brushes were kept with the frame (their open pixels shown by the GPU), and so
    /// many strokes of them, and of the effects, were drawn by the GPU.
    bool world = false;
    std::size_t world_strokes = 0;
    std::size_t effect_strokes = 0;
    int rows_of(frame_plane p) const { return rows[static_cast<std::size_t>(p)]; }
};

class gpu_frame_executor {
public:
    /// An executor on `device` (not owned; it must outlive the executor) whose pictures are shown
    /// on targets of format `target` (the window's swapchain's); or why not (a plane's format the
    /// device cannot sample, a shader or pipeline it refuses). With `meshes` (the GPU the
    /// painters draw with, on the same device; not owned, it must outlive the executor) the
    /// executor draws a frame's layer of meshes itself where its passes allow it; without, every
    /// layer is drawn on the processor and sent.
    static core::result<std::unique_ptr<gpu_frame_executor>>
    create(SDL_GPUDevice* device, SDL_GPUTextureFormat target, sdl_gpu_surface* meshes = nullptr);
    ~gpu_frame_executor();
    gpu_frame_executor(const gpu_frame_executor&) = delete;
    gpu_frame_executor& operator=(const gpu_frame_executor&) = delete;

    /// Records in `cmd` what makes the picture of `f`: the rows of its planes that changed since
    /// the frame before (and, where its size changed, all of them, in new textures), its palettes
    /// where they changed, its waiting colours; then the picture made of them, in the executor's
    /// picture (`picture()`, the frame's size).
    ///
    /// The layer of meshes: where every pass of it is one a GPU may draw (`mesh_layer::all_on_gpu`)
    /// and the executor has the painters' GPU, it is drawn here, in a target of the layer's size:
    /// each pass's draws with a depth of the pass's own (D32 where the device has it, else D16),
    /// only inside the pass's scissor, a pixel drawn laid over what the passes before drew, then
    /// the pass's glows: each lamp's discs laid on in the lamp's colour by the GPU's blending,
    /// where the pixel the pass left at the lamp's middle shows the lamp's own colour (within 4
    /// a channel, as the painters take it). A
    /// layer whose passes draw palette indices (`mesh_layer::pass::indices`: the original games'
    /// models) has each pixel drawn looked up in the palette the layer was put in under; a layer
    /// with passes of both kinds is drawn on the processor. Its
    /// passes are not drawn on the processor, and are left on the layer. Otherwise (a pass drawn
    /// only on the processor, as the software painter's or the mask a body's fade cuts; no GPU)
    /// the passes are drawn first where they are not yet
    /// (`render::draw_layer_passes`: the GPU's through its read back) and the layer is sent as a
    /// plane.
    ///
    /// The brushes: the strokes of the world's brushes and of the effects are sent (a stroke is
    /// 20 bytes) and drawn on targets of the picture's size, each cut to its batch's window, each
    /// pixel covered by as much of the stroke as falls on it (a stroke whose ends lie on the units'
    /// middles covers its units' pixels wholly, as the processor draws it), in the frame's palette.
    /// A pixel of the under planes left open for the world's brushes shows its index's colour
    /// with the world's strokes laid over it; the effects' strokes are laid over the meshes and
    /// under the over planes.
    ///
    /// Fails where the frame cannot be made here (a plane shorter than the frame, no pixels, a
    /// texture or buffer refused): nothing is recorded then, and the textures are taken to hold
    /// nothing known.
    core::result<void> compose(SDL_GPUCommandBuffer* cmd, const render::frame& f);

    /// Records the picture shown on `target`, `width` x `height` pixels of the format given at
    /// creation: black, with the picture on it as large as fits whole and centred (as SDL's
    /// renderer shows a picture with letterbox presentation), placed in the shape `shape` (its
    /// own where either side is 0; `shown_shape`: 4:3 for a 320 x 200 picture with the aspect
    /// corrected) and stretched to it, scaled as `scaling` says (the nearest pixel, sharp-bilinear
    /// or linear); then `overlay` (an RGBA picture; empty: none) over it at the picture's pixel
    /// (2, `overlay_top`), blended by its alpha, scaled with the picture (the nearest pixel).
    core::result<void> show(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target, int width,
                            int height, picture_scaling scaling, const content::image& overlay,
                            int overlay_top, picture_size shape = {});

    /// The picture's size (that of the last frame composed; 0 before one).
    int width() const { return width_; }
    int height() const { return height_; }
    /// The picture last composed (RGBA, 8 bits a channel, unsigned normalised), for a test to read.
    SDL_GPUTexture* picture() const { return picture_; }
    /// What the last frame composed sent.
    const frame_sent& sent() const { return sent_; }

    /// Takes the textures to hold nothing known: the next frame sends all of each plane.
    void forget();

    /// For tests: every pixel a stroke's rectangle reaches is drawn opaque in its colour, so that
    /// the pixels the GPU runs the strokes' shader on can be counted in the picture.
    void show_stroke_area(bool on) { stroke_area_ = on; }

private:
    struct plane_store;
    struct upload;
    gpu_frame_executor() = default;
    core::result<void> size_planes(int width, int height);
    void release_planes();
    core::result<void> ensure_transfer(std::uint32_t bytes);
    core::result<void> ensure_blend_buffer(std::uint32_t bytes);
    core::result<void> ensure_glow_buffer(std::uint32_t bytes);
    core::result<void> ensure_stroke_buffer(std::uint32_t bytes);
    /// Records `strokes` (in the stroke buffer from `from`, in their order) drawn on `target`,
    /// cleared first, `pixels_per_unit` pixels to a unit.
    core::result<void> draw_strokes(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target,
                                    const render::brush_strokes& strokes, std::uint32_t from,
                                    int pixels_per_unit);
    core::result<void> size_layer(int width, int height);
    /// Whether the GPU can draw `layer` here (see `compose`).
    bool draws_layer(const render::mesh_layer& layer) const;
    /// Records the layer's passes drawn on the GPU (see `compose`); the glows' rings are in the
    /// glow buffer from `glows_at`, in the passes' order.
    core::result<void> draw_layer(SDL_GPUCommandBuffer* cmd, const render::mesh_layer& layer);

    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* compose_ = nullptr;
    SDL_GPUGraphicsPipeline* blend_ = nullptr;
    SDL_GPUGraphicsPipeline* show_ = nullptr;
    SDL_GPUGraphicsPipeline* show_sharp_ = nullptr;
    SDL_GPUGraphicsPipeline* overlay_ = nullptr;
    SDL_GPUGraphicsPipeline* glow_colour_ = nullptr;
    SDL_GPUGraphicsPipeline* glow_alpha_ = nullptr;
    SDL_GPUGraphicsPipeline* brush_ = nullptr;
    sdl_gpu_surface* meshes_ = nullptr; ///< the painters' GPU, or null
    SDL_GPUTexture* layer_ = nullptr;   ///< the layer drawn here (at least 1 x 1, for binding)
    SDL_GPUTexture* layer_depth_ = nullptr;
    /// The layer's colours as a pass left them, before its glows, for glow.vert to read.
    SDL_GPUTexture* layer_colours_ = nullptr;
    int layer_w_ = 0, layer_h_ = 0;
    SDL_GPUBuffer* glow_buffer_ = nullptr;
    std::uint32_t glow_size_ = 0;
    SDL_GPUBuffer* stroke_buffer_ = nullptr;
    std::uint32_t stroke_size_ = 0;
    std::vector<std::uint8_t> strokes_sent_; ///< the strokes the buffer holds, as last sent
    bool stroke_area_ = false;
    /// The strokes of the world's brushes and of the effects drawn, of the picture's size.
    SDL_GPUTexture* world_ = nullptr;
    SDL_GPUTexture* effects_ = nullptr;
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
