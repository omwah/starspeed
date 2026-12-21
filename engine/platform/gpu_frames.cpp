#include "platform/gpu_frames.h"

#include "core/frame_stages.h"
#include "platform/letterbox.h"
#include "platform/sdl_gpu.h"
#include "platform/shaders/shaders.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <span>
#include <string>
#include <utility>

namespace starspeed::platform {

using core::errc;

namespace {

/// A shader from SPIR-V words.
SDL_GPUShader* make_shader(SDL_GPUDevice* device, std::span<const std::uint32_t> code,
                           SDL_GPUShaderStage stage, std::uint32_t samplers,
                           std::uint32_t uniform_buffers) {
    SDL_GPUShaderCreateInfo info{};
    info.code = reinterpret_cast<const Uint8*>(code.data());
    info.code_size = code.size_bytes();
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_samplers = samplers;
    info.num_uniform_buffers = uniform_buffers;
    return SDL_CreateGPUShader(device, &info);
}

core::error failed(const char* what) {
    return core::error{errc::io, std::string("gpu frames: ") + what + ": " + SDL_GetError()};
}

/// What compose.frag is given (its uniform block).
struct compose_block {
    std::int32_t meshes_at[4]; ///< x, y, w, h (w 0: no meshes)
    std::int32_t rows[4];      ///< the over planes' rows from, to; the kind of frame; unused
    std::int32_t drawn_at[4];  ///< the drawn layer's pixel of the page's (0, 0); 1: drawn; 1: of indices
    std::int32_t brushes[4];   ///< open pixels for the world's brushes; world drawn; effects drawn
};
static_assert(sizeof(compose_block) == 64);

/// What brush.vert is given with a target's strokes.
struct brush_block {
    float size[4]; ///< the target's width and height in pixels, pixels to a unit
};

/// What glow.vert is given with a pass's glows.
struct glow_block {
    std::int32_t size[4]; ///< the layer's width and height
};
static_assert(sizeof(glow_block) == 16);

/// One disc of a glow, as glow.vert takes it (an instance).
struct glow_ring {
    std::int32_t ring[4];   ///< the middle's pixel, the radius, the weight in 256ths
    std::uint8_t rgba[4];   ///< the lamp's colour
    std::int32_t sights[8]; ///< the four pixels it is in sight at (each the middle, unless given)
};
static_assert(sizeof(glow_ring) == 52);

/// What blend.vert is given: the picture's size.
struct size_block {
    std::int32_t size[4];
};

/// What quad.vert is given.
struct quad_block {
    float place[4]; ///< left, top, right, bottom in clip space
    float from[4];  ///< the same on the picture, 0 to 1
};
static_assert(sizeof(quad_block) == 32);

/// A colour laid partly over a pixel, as blend.vert takes it.
struct blend_point {
    std::uint32_t at;
    std::uint8_t rgba[4];
};
static_assert(sizeof(blend_point) == 8);

/// The kinds of frame compose.frag tells apart.
constexpr std::int32_t frame_of_planes = 0, colour_picture = 1, index_picture = 2;

/// Offsets in a transfer buffer are kept to 16 bytes (Vulkan wants a texel's size, and 4).
constexpr std::uint64_t aligned(std::size_t n) {
    return (static_cast<std::uint64_t>(n) + 15u) & ~std::uint64_t{15};
}

bool four_bytes(frame_plane p) {
    return p == frame_plane::under_colour || p == frame_plane::meshes ||
           p == frame_plane::over_colour;
}

SDL_GPUTextureFormat format_of(frame_plane p) {
    return four_bytes(p) ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UINT : SDL_GPU_TEXTUREFORMAT_R8_UINT;
}

SDL_GPUTexture* make_texture(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
                             SDL_GPUTextureUsageFlags usage, int width, int height) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = static_cast<std::uint32_t>(width);
    info.height = static_cast<std::uint32_t>(height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    return SDL_CreateGPUTexture(device, &info);
}

/// A pipeline of no vertex input but `points` (blend.vert's), drawing on targets of `format`,
/// blending by alpha with `blended` (keeping the target's alpha where `keep_alpha`).
SDL_GPUGraphicsPipeline* make_pipeline(SDL_GPUDevice* device, SDL_GPUShader* vertex,
                                       SDL_GPUShader* fragment, SDL_GPUTextureFormat format,
                                       bool blended, bool keep_alpha, bool points) {
    SDL_GPUColorTargetDescription target{};
    target.format = format;
    if (blended) {
        target.blend_state.enable_blend = true;
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_alpha_blendfactor =
            keep_alpha ? SDL_GPU_BLENDFACTOR_ZERO : SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_alpha_blendfactor =
            keep_alpha ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    }
    SDL_GPUGraphicsPipelineCreateInfo pipe{};
    pipe.vertex_shader = vertex;
    pipe.fragment_shader = fragment;
    SDL_GPUVertexBufferDescription buffer{};
    SDL_GPUVertexAttribute attributes[2]{};
    if (points) {
        buffer.slot = 0;
        buffer.pitch = sizeof(blend_point);
        buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
        attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT, offsetof(blend_point, at)};
        attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM,
                         offsetof(blend_point, rgba)};
        pipe.vertex_input_state.vertex_buffer_descriptions = &buffer;
        pipe.vertex_input_state.num_vertex_buffers = 1;
        pipe.vertex_input_state.vertex_attributes = attributes;
        pipe.vertex_input_state.num_vertex_attributes = 2;
    }
    pipe.primitive_type = points ? SDL_GPU_PRIMITIVETYPE_POINTLIST : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.target_info.color_target_descriptions = &target;
    pipe.target_info.num_color_targets = 1;
    return SDL_CreateGPUGraphicsPipeline(device, &pipe);
}

/// A pipeline drawing a glow's discs (glow.vert's squares, as instances) on a layer of
/// R8G8B8A8_UNORM: `colour` lays the lamp's colour over the layer's red, green and blue by the
/// disc's weight; otherwise only the layer's alpha is written (made opaque).
SDL_GPUGraphicsPipeline* make_glow_pipeline(SDL_GPUDevice* device, SDL_GPUShader* vertex,
                                            SDL_GPUShader* fragment, bool colour) {
    SDL_GPUColorTargetDescription target{};
    target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    target.blend_state.enable_color_write_mask = true;
    if (colour) {
        target.blend_state.enable_blend = true;
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.color_write_mask =
            SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
    } else {
        target.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_A;
    }
    SDL_GPUGraphicsPipelineCreateInfo pipe{};
    pipe.vertex_shader = vertex;
    pipe.fragment_shader = fragment;
    SDL_GPUVertexBufferDescription buffer{};
    buffer.slot = 0;
    buffer.pitch = sizeof(glow_ring);
    buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
    SDL_GPUVertexAttribute attributes[4]{};
    attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_INT4, offsetof(glow_ring, ring)};
    attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(glow_ring, rgba)};
    attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_INT4, offsetof(glow_ring, sights)};
    attributes[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_INT4,
                     offsetof(glow_ring, sights) + 4 * sizeof(std::int32_t)};
    pipe.vertex_input_state.vertex_buffer_descriptions = &buffer;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = attributes;
    pipe.vertex_input_state.num_vertex_attributes = 4;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.target_info.color_target_descriptions = &target;
    pipe.target_info.num_color_targets = 1;
    return SDL_CreateGPUGraphicsPipeline(device, &pipe);
}

/// A pipeline drawing strokes (brush.vert's squares, as instances of `render::brush_stroke`) on a
/// target of R8G8B8A8_UNORM, each laid over what is there by its coverage: the target keeps the
/// colour times the coverage, and the coverage (both laid as "over").
SDL_GPUGraphicsPipeline* make_brush_pipeline(SDL_GPUDevice* device, SDL_GPUShader* vertex,
                                             SDL_GPUShader* fragment) {
    SDL_GPUColorTargetDescription target{};
    target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    target.blend_state.enable_blend = true;
    target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    SDL_GPUGraphicsPipelineCreateInfo pipe{};
    pipe.vertex_shader = vertex;
    pipe.fragment_shader = fragment;
    SDL_GPUVertexBufferDescription buffer{};
    buffer.slot = 0;
    buffer.pitch = sizeof(render::brush_stroke);
    buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
    SDL_GPUVertexAttribute attributes[2]{};
    attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(render::brush_stroke, x0)};
    attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT,
                     offsetof(render::brush_stroke, colour)};
    pipe.vertex_input_state.vertex_buffer_descriptions = &buffer;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = attributes;
    pipe.vertex_input_state.num_vertex_attributes = 2;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.target_info.color_target_descriptions = &target;
    pipe.target_info.num_color_targets = 1;
    return SDL_CreateGPUGraphicsPipeline(device, &pipe);
}

/// The pixels of a target `width` x `height` inside `r` (none: an empty one).
SDL_Rect held_to(const render::rect& r, int width, int height) {
    SDL_Rect cut{std::max(0, r.x), std::max(0, r.y), 0, 0};
    cut.w = std::max(0, std::min(r.x + r.w, width) - cut.x);
    cut.h = std::max(0, std::min(r.y + r.h, height) - cut.y);
    return cut;
}

SDL_GPUSampler* make_sampler(SDL_GPUDevice* device, SDL_GPUFilter filter) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = filter;
    info.mag_filter = filter;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    return SDL_CreateGPUSampler(device, &info);
}

/// The rectangle (`x`, `y`, `w`, `h` in pixels of a target `tw` x `th`) in clip space (+y up).
quad_block quad_on(float x, float y, float w, float h, int tw, int th) {
    const float across = static_cast<float>(tw), down = static_cast<float>(th);
    return {{x / across * 2.0f - 1.0f, 1.0f - y / down * 2.0f, (x + w) / across * 2.0f - 1.0f,
             1.0f - (y + h) / down * 2.0f},
            {0.0f, 0.0f, 1.0f, 1.0f}};
}

} // namespace

/// A plane on the device, and what its texture holds as far as it is known.
struct gpu_frame_executor::plane_store {
    SDL_GPUTexture* texture = nullptr;
    int bytes = 1;                    ///< a pixel
    std::vector<std::uint8_t> shadow; ///< the texture's pixels, where `known` says so
    std::vector<std::uint8_t> known;  ///< a byte a row: 1 where the texture's row is the shadow's
};

/// Rows of a plane to be sent: their pixels `x` to `x + w - 1` of rows `y` to `y + h - 1`, from
/// `first` (the first row's first pixel), `stride` bytes a row there, to `offset` in the transfer
/// buffer.
struct gpu_frame_executor::upload {
    frame_plane plane;
    int x, y, w, h;
    const std::uint8_t* first;
    std::size_t stride;
    std::uint32_t offset;
};

core::result<std::unique_ptr<gpu_frame_executor>>
gpu_frame_executor::create(SDL_GPUDevice* device, SDL_GPUTextureFormat target,
                           sdl_gpu_surface* meshes) {
    if (!device)
        return core::fail(errc::invalid, "gpu frames: no device");
    for (const auto format : {SDL_GPU_TEXTUREFORMAT_R8_UINT, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UINT})
        if (!SDL_GPUTextureSupportsFormat(device, format, SDL_GPU_TEXTURETYPE_2D,
                                          SDL_GPU_TEXTUREUSAGE_SAMPLER))
            return core::fail(errc::unsupported,
                              "gpu frames: the device cannot sample planes of whole numbers");
    if (!SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                      SDL_GPU_TEXTURETYPE_2D,
                                      SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER))
        return core::fail(errc::unsupported, "gpu frames: the device cannot draw an RGBA picture");
    std::unique_ptr<gpu_frame_executor> e(new gpu_frame_executor);
    e->device_ = device;

    struct shader_set {
        SDL_GPUDevice* device;
        SDL_GPUShader* frame = nullptr;
        SDL_GPUShader* compose = nullptr;
        SDL_GPUShader* blend_v = nullptr;
        SDL_GPUShader* blend_f = nullptr;
        SDL_GPUShader* quad_v = nullptr;
        SDL_GPUShader* quad_f = nullptr;
        SDL_GPUShader* sharp_f = nullptr;
        SDL_GPUShader* glow_v = nullptr;
        SDL_GPUShader* glow_f = nullptr;
        SDL_GPUShader* brush_v = nullptr;
        SDL_GPUShader* brush_f = nullptr;
        ~shader_set() {
            for (auto* s : {frame, compose, blend_v, blend_f, quad_v, quad_f, sharp_f, glow_v,
                            glow_f, brush_v, brush_f})
                if (s)
                    SDL_ReleaseGPUShader(device, s);
        }
    } shaders_made{device};
    auto& s = shaders_made;
    s.frame = make_shader(device, shaders::frame_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
    s.compose = make_shader(device, shaders::compose_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT,
                            static_cast<std::uint32_t>(frame_plane_count) + 4, 1);
    s.blend_v = make_shader(device, shaders::blend_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    s.blend_f = make_shader(device, shaders::blend_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    s.quad_v = make_shader(device, shaders::quad_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    s.quad_f = make_shader(device, shaders::quad_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
    s.sharp_f = make_shader(device, shaders::sharp_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    s.glow_v = make_shader(device, shaders::glow_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 1, 1);
    s.glow_f = make_shader(device, shaders::glow_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
    s.brush_v = make_shader(device, shaders::brush_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 1, 1);
    s.brush_f = make_shader(device, shaders::brush_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
    if (!s.frame || !s.compose || !s.blend_v || !s.blend_f || !s.quad_v || !s.quad_f ||
        !s.sharp_f || !s.glow_v || !s.glow_f || !s.brush_v || !s.brush_f)
        return std::unexpected(failed("the frame shaders"));
    e->compose_ = make_pipeline(device, s.frame, s.compose, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                false, false, false);
    e->blend_ = make_pipeline(device, s.blend_v, s.blend_f, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                              true, true, true);
    e->show_ = make_pipeline(device, s.quad_v, s.quad_f, target, false, false, false);
    e->show_sharp_ = make_pipeline(device, s.quad_v, s.sharp_f, target, false, false, false);
    e->overlay_ = make_pipeline(device, s.quad_v, s.quad_f, target, true, false, false);
    e->glow_colour_ = make_glow_pipeline(device, s.glow_v, s.glow_f, true);
    e->glow_alpha_ = make_glow_pipeline(device, s.glow_v, s.glow_f, false);
    e->brush_ = make_brush_pipeline(device, s.brush_v, s.brush_f);
    if (!e->compose_ || !e->blend_ || !e->show_ || !e->show_sharp_ || !e->overlay_ ||
        !e->glow_colour_ || !e->glow_alpha_ || !e->brush_)
        return std::unexpected(failed("the frame pipelines"));
    e->nearest_ = make_sampler(device, SDL_GPU_FILTER_NEAREST);
    e->linear_ = make_sampler(device, SDL_GPU_FILTER_LINEAR);
    if (!e->nearest_ || !e->linear_)
        return std::unexpected(failed("a sampler"));
    e->palettes_ = make_texture(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UINT,
                                SDL_GPU_TEXTUREUSAGE_SAMPLER, 256, 2);
    if (!e->palettes_)
        return std::unexpected(failed("the palettes' texture"));
    e->meshes_ = meshes;
    // (The layer drawn here is bound for compose.frag whether or not a frame has one.)
    if (auto made = e->size_layer(1, 1); !made)
        return std::unexpected(made.error());
    return e;
}

gpu_frame_executor::~gpu_frame_executor() {
    if (!device_)
        return;
    release_planes();
    for (auto* p :
         {compose_, blend_, show_, show_sharp_, overlay_, glow_colour_, glow_alpha_, brush_})
        if (p)
            SDL_ReleaseGPUGraphicsPipeline(device_, p);
    for (auto* s : {nearest_, linear_})
        if (s)
            SDL_ReleaseGPUSampler(device_, s);
    for (auto* t : {palettes_, overlay_texture_, layer_, layer_depth_, layer_colours_})
        if (t)
            SDL_ReleaseGPUTexture(device_, t);
    if (transfer_)
        SDL_ReleaseGPUTransferBuffer(device_, transfer_);
    if (blend_buffer_)
        SDL_ReleaseGPUBuffer(device_, blend_buffer_);
    if (glow_buffer_)
        SDL_ReleaseGPUBuffer(device_, glow_buffer_);
    if (stroke_buffer_)
        SDL_ReleaseGPUBuffer(device_, stroke_buffer_);
}

void gpu_frame_executor::release_planes() {
    for (auto& p : planes_)
        if (p && p->texture)
            SDL_ReleaseGPUTexture(device_, p->texture);
    planes_.clear();
    for (auto** t : {&picture_, &world_, &effects_}) {
        if (*t)
            SDL_ReleaseGPUTexture(device_, *t);
        *t = nullptr;
    }
    width_ = height_ = 0;
}

void gpu_frame_executor::forget() {
    for (auto& p : planes_)
        if (p)
            std::fill(p->known.begin(), p->known.end(), std::uint8_t{0});
    palettes_known_ = false;
    overlay_sent_.clear();
    strokes_sent_.clear();
    meshes_sent_at_ = {};
}

core::result<void> gpu_frame_executor::size_planes(int width, int height) {
    if (width == width_ && height == height_ && picture_)
        return {};
    release_planes();
    if (width > 16384 || height > 16384)
        return core::fail(errc::invalid, "gpu frames: a picture is at most 16384 pixels each way");
    for (std::size_t p = 0; p < frame_plane_count; ++p) {
        auto store = std::make_unique<plane_store>();
        const auto plane = static_cast<frame_plane>(p);
        store->bytes = four_bytes(plane) ? 4 : 1;
        store->texture = make_texture(device_, format_of(plane), SDL_GPU_TEXTUREUSAGE_SAMPLER,
                                      width, height);
        store->known.assign(static_cast<std::size_t>(height), 0);
        const bool made = store->texture != nullptr;
        planes_.push_back(std::move(store));
        if (!made) {
            auto why = failed("a plane's texture");
            release_planes();
            return std::unexpected(why);
        }
    }
    for (auto** t : {&picture_, &world_, &effects_})
        *t = make_texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                          SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, width,
                          height);
    if (!picture_ || !world_ || !effects_) {
        auto why = failed("the picture's texture");
        release_planes();
        return std::unexpected(why);
    }
    width_ = width;
    height_ = height;
    meshes_sent_at_ = {};
    return {};
}

core::result<void> gpu_frame_executor::ensure_transfer(std::uint32_t bytes) {
    if (transfer_ && transfer_size_ >= bytes)
        return {};
    if (transfer_)
        SDL_ReleaseGPUTransferBuffer(device_, transfer_);
    transfer_ = nullptr;
    transfer_size_ = 0;
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    // (Room for some more than asked, so that a frame a little larger makes no new one.)
    info.size = static_cast<std::uint32_t>(
        std::clamp<std::uint64_t>(std::uint64_t{bytes} + bytes / 4, 1u << 20,
                                  std::numeric_limits<std::uint32_t>::max()));
    transfer_ = SDL_CreateGPUTransferBuffer(device_, &info);
    if (!transfer_)
        return std::unexpected(failed("a transfer buffer"));
    transfer_size_ = info.size;
    return {};
}

core::result<void> gpu_frame_executor::ensure_blend_buffer(std::uint32_t bytes) {
    if (blend_buffer_ && blend_size_ >= bytes)
        return {};
    if (blend_buffer_)
        SDL_ReleaseGPUBuffer(device_, blend_buffer_);
    blend_buffer_ = nullptr;
    blend_size_ = 0;
    SDL_GPUBufferCreateInfo info{};
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = std::max<std::uint32_t>(bytes + bytes / 4, 64u << 10);
    blend_buffer_ = SDL_CreateGPUBuffer(device_, &info);
    if (!blend_buffer_)
        return std::unexpected(failed("the waiting colours' buffer"));
    blend_size_ = info.size;
    return {};
}

core::result<void> gpu_frame_executor::ensure_glow_buffer(std::uint32_t bytes) {
    if (glow_buffer_ && glow_size_ >= bytes)
        return {};
    if (glow_buffer_)
        SDL_ReleaseGPUBuffer(device_, glow_buffer_);
    glow_buffer_ = nullptr;
    glow_size_ = 0;
    SDL_GPUBufferCreateInfo info{};
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = std::max<std::uint32_t>(bytes + bytes / 4, 16u << 10);
    glow_buffer_ = SDL_CreateGPUBuffer(device_, &info);
    if (!glow_buffer_)
        return std::unexpected(failed("the glows' buffer"));
    glow_size_ = info.size;
    return {};
}

core::result<void> gpu_frame_executor::ensure_stroke_buffer(std::uint32_t bytes) {
    if (stroke_buffer_ && stroke_size_ >= bytes)
        return {};
    strokes_sent_.clear();
    if (stroke_buffer_)
        SDL_ReleaseGPUBuffer(device_, stroke_buffer_);
    stroke_buffer_ = nullptr;
    stroke_size_ = 0;
    SDL_GPUBufferCreateInfo info{};
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = std::max<std::uint32_t>(bytes + bytes / 4, 64u << 10);
    stroke_buffer_ = SDL_CreateGPUBuffer(device_, &info);
    if (!stroke_buffer_)
        return std::unexpected(failed("the strokes' buffer"));
    stroke_size_ = info.size;
    return {};
}

core::result<void> gpu_frame_executor::draw_strokes(SDL_GPUCommandBuffer* cmd,
                                                    SDL_GPUTexture* target,
                                                    const render::brush_strokes& strokes,
                                                    std::uint32_t from, int pixels_per_unit) {
    SDL_GPUColorTargetInfo colour{};
    colour.texture = target;
    colour.clear_color = {0, 0, 0, 0};
    colour.load_op = SDL_GPU_LOADOP_CLEAR;
    colour.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &colour, 1, nullptr);
    if (!pass)
        return std::unexpected(failed("the strokes' render pass"));
    SDL_BindGPUGraphicsPipeline(pass, brush_);
    const SDL_GPUBufferBinding buffer{
        stroke_buffer_, from * static_cast<std::uint32_t>(sizeof(render::brush_stroke))};
    SDL_BindGPUVertexBuffers(pass, 0, &buffer, 1);
    const SDL_GPUTextureSamplerBinding palette{palettes_, nearest_};
    SDL_BindGPUVertexSamplers(pass, 0, &palette, 1);
    const int k = std::max(1, pixels_per_unit);
    const brush_block block{
        {static_cast<float>(width_), static_cast<float>(height_), static_cast<float>(k), 0.0f}};
    SDL_PushGPUVertexUniformData(cmd, 0, &block, sizeof block);
    const std::int32_t mode[4] = {stroke_area_ ? 1 : 0, 0, 0, 0};
    SDL_PushGPUFragmentUniformData(cmd, 0, mode, sizeof mode);
    for (const auto& batch : strokes.batches) {
        // (Each batch cut to its window, at the picture's pixels.)
        const SDL_Rect cut =
            held_to({batch.clip.x * k, batch.clip.y * k, batch.clip.w * k, batch.clip.h * k},
                    width_, height_);
        if (cut.w <= 0 || cut.h <= 0 || batch.count == 0 ||
            batch.first + batch.count > strokes.strokes.size())
            continue;
        SDL_SetGPUScissor(pass, &cut);
        SDL_DrawGPUPrimitives(pass, 6, batch.count, 0, batch.first);
    }
    SDL_EndGPURenderPass(pass);
    return {};
}

core::result<void> gpu_frame_executor::size_layer(int width, int height) {
    if (width == layer_w_ && height == layer_h_ && layer_ && layer_depth_ && layer_colours_)
        return {};
    for (auto** t : {&layer_, &layer_depth_, &layer_colours_}) {
        if (*t)
            SDL_ReleaseGPUTexture(device_, *t);
        *t = nullptr;
    }
    layer_w_ = layer_h_ = 0;
    layer_ = make_texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                          SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, width,
                          height);
    // (Its depth, and the copy of its colours the glows read, only where the painters' GPU is
    // here to draw with it.)
    if (layer_ && meshes_) {
        layer_depth_ = make_texture(device_, meshes_->depth_format(),
                                    SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, width, height);
        layer_colours_ = make_texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                      SDL_GPU_TEXTUREUSAGE_SAMPLER, width, height);
    }
    if (!layer_ || (meshes_ && (!layer_depth_ || !layer_colours_)))
        return std::unexpected(failed("the layer's targets"));
    layer_w_ = width;
    layer_h_ = height;
    return {};
}

bool gpu_frame_executor::draws_layer(const render::mesh_layer& layer) const {
    if (!meshes_ || meshes_->lost() || !layer.all_on_gpu() || layer.width() <= 0 ||
        layer.height() <= 0 || layer.width() > 16384 || layer.height() > 16384)
        return false;
    // (Passes of indices and of colours are not drawn on one layer here: compose reads the whole
    // layer one way.)
    const auto passes = layer.passes();
    return passes.empty() || std::ranges::none_of(passes, [&](const render::mesh_layer::pass& p) {
               return p.indices != passes.front().indices;
           });
}

core::result<void> gpu_frame_executor::draw_layer(SDL_GPUCommandBuffer* cmd,
                                                  const render::mesh_layer& layer) {
    const int width = layer.width(), height = layer.height();
    if (auto sized = size_layer(width, height); !sized)
        return sized;
    std::uint32_t rings_from = 0;
    bool first = true;
    const auto passes = layer.passes();
    for (std::size_t n = 0; n < std::max<std::size_t>(passes.size(), 1); ++n) {
        SDL_GPUColorTargetInfo colour{};
        colour.texture = layer_;
        colour.clear_color = {0, 0, 0, 0};
        colour.load_op = first ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        colour.store_op = SDL_GPU_STOREOP_STORE;
        first = false;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = layer_depth_;
        depth.clear_depth = 1.0f;
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &colour, 1, &depth);
        if (!pass)
            return std::unexpected(failed("the layer's render pass"));
        if (passes.empty()) {
            SDL_EndGPURenderPass(pass);
            break;
        }
        const auto& p = passes[n];
        meshes_->record_draws(cmd, pass, width, height, p.scissor, p.draws);
        SDL_EndGPURenderPass(pass);
        const auto rings = static_cast<std::uint32_t>(p.glows.size() * render::glow_weight.size());
        if (rings == 0)
            continue;
        const SDL_Rect cut = held_to(p.scissor, width, height);
        if (cut.w > 0 && cut.h > 0) {
            // The colours the pass left, inside its scissor, where the glows read them: a lamp is
            // in sight where the pixel at its middle shows its own colour, as the painters take it.
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
            if (!copy)
                return std::unexpected(failed("the copy of the layer's colours"));
            const auto at = [&](SDL_GPUTexture* texture) {
                SDL_GPUTextureLocation l{};
                l.texture = texture;
                l.x = static_cast<std::uint32_t>(cut.x);
                l.y = static_cast<std::uint32_t>(cut.y);
                return l;
            };
            const auto from = at(layer_), to = at(layer_colours_);
            SDL_CopyGPUTextureToTexture(copy, &from, &to, static_cast<std::uint32_t>(cut.w),
                                        static_cast<std::uint32_t>(cut.h), 1, false);
            SDL_EndGPUCopyPass(copy);
            // The pass's glows: their colour laid on, then the layer made opaque under them.
            colour.load_op = SDL_GPU_LOADOP_LOAD;
            SDL_GPURenderPass* glowing = SDL_BeginGPURenderPass(cmd, &colour, 1, nullptr);
            if (!glowing)
                return std::unexpected(failed("the glows' render pass"));
            SDL_SetGPUScissor(glowing, &cut);
            const SDL_GPUBufferBinding buffer{
                glow_buffer_, rings_from * static_cast<std::uint32_t>(sizeof(glow_ring))};
            const SDL_GPUTextureSamplerBinding colours{layer_colours_, nearest_};
            const glow_block block{{width, height, 0, 0}};
            for (const bool alpha : {false, true}) {
                SDL_BindGPUGraphicsPipeline(glowing, alpha ? glow_alpha_ : glow_colour_);
                SDL_BindGPUVertexBuffers(glowing, 0, &buffer, 1);
                SDL_BindGPUVertexSamplers(glowing, 0, &colours, 1);
                SDL_PushGPUVertexUniformData(cmd, 0, &block, sizeof block);
                const std::int32_t mode[4] = {alpha ? 1 : 0, 0, 0, 0};
                SDL_PushGPUFragmentUniformData(cmd, 0, mode, sizeof mode);
                SDL_DrawGPUPrimitives(glowing, 6, rings, 0, 0);
            }
            SDL_EndGPURenderPass(glowing);
        }
        rings_from += rings;
    }
    return {};
}

core::result<void> gpu_frame_executor::compose(SDL_GPUCommandBuffer* cmd,
                                               const render::frame& f) {
    core::stage_scope sending(core::stage::frame_upload);
    {
        // (The pixels' list keeps its memory from frame to frame.)
        auto blended_at = std::move(sent_.blended_at);
        blended_at.clear();
        sent_ = {};
        sent_.blended_at = std::move(blended_at);
    }
    const content::image* whole = f.picture;
    if (whole && (!whole->valid() || (whole->format != content::pixel_format::rgba8 &&
                                       whole->format != content::pixel_format::indexed8)))
        return core::fail(errc::invalid, "gpu frames: a picture neither RGBA nor of indices");
    const int width = whole ? whole->width : f.width;
    const int height = whole ? whole->height : f.height;
    if (width <= 0 || height <= 0)
        return core::fail(errc::invalid, "gpu frames: a frame of no pixels");
    const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const std::int32_t kind =
        !whole ? frame_of_planes
               : whole->format == content::pixel_format::rgba8 ? colour_picture : index_picture;
    const bool meshes = !whole && f.meshes != nullptr;
    if (kind == frame_of_planes &&
        (f.under.index.size() < pixels || f.under.marks.size() < pixels ||
         f.under.rgba.size() < pixels * 4))
        return core::fail(errc::invalid, "gpu frames: the under planes are shorter than the frame");
    if (meshes && (f.over.index.size() < pixels || f.over.marks.size() < pixels ||
                   f.over.rgba.size() < pixels * 4 || f.covers.size() < pixels))
        return core::fail(errc::invalid, "gpu frames: the over planes are shorter than the frame");
    if (auto sized = size_planes(width, height); !sized)
        return sized;

    // The layer of meshes: drawn by the GPU below where its passes allow it; otherwise its passes
    // drawn now (where they are not yet), on the processor and through the GPU's read back as the
    // renderer draws them, and the layer sent as a plane.
    const content::image* layer = nullptr;
    render::layer_place at{};
    const bool drawn_here = meshes && draws_layer(*f.meshes);
    if (meshes) {
        int layer_w = f.meshes->width(), layer_h = f.meshes->height();
        if (!drawn_here) {
            render::draw_layer_passes(f);
            layer = &f.meshes->picture();
            if (!layer->valid() || layer->format != content::pixel_format::rgba8)
                return core::fail(errc::invalid, "gpu frames: the layer is not an RGBA picture");
            layer_w = layer->width, layer_h = layer->height;
        }
        at = f.meshes_at;
        const bool fits = at.w >= 0 && at.h >= 0 && at.x >= 0 && at.y >= 0 && at.from_x >= 0 &&
                          at.from_y >= 0 && at.x + at.w <= width && at.y + at.h <= height &&
                          at.from_x + at.w <= layer_w && at.from_y + at.h <= layer_h;
        if (!fits)
            return core::fail(errc::invalid, "gpu frames: the layer does not lie on the frame");
    }
    const int over_top = meshes ? std::clamp(f.over_top, 0, height) : 0;
    const int over_bottom = meshes ? std::clamp(f.over_bottom, over_top, height) : 0;

    // Which rows changed: each row against what its texture holds (timed on its own: it reads
    // every row of every plane and its copy each frame).
    core::stage_scope comparing(core::stage::frame_compare);
    std::vector<upload> ups;
    // (Counted in 64 bits: a picture of the largest size sends more than 32 bits count, and is
    // refused below.)
    std::uint64_t total = 0;
    std::uint64_t raw = 0;
    const auto scan = [&](frame_plane plane, const std::uint8_t* first, std::size_t stride, int x,
                          int w, int y0, int y1) {
        auto& store = *planes_[static_cast<std::size_t>(plane)];
        const auto bpp = static_cast<std::size_t>(store.bytes);
        if (store.shadow.empty())
            store.shadow.assign(pixels * bpp, 0);
        const auto row_bytes = static_cast<std::size_t>(w) * bpp;
        const auto add = [&](int from, int to) {
            ups.push_back({plane, x, from, w, to - from,
                           first + static_cast<std::size_t>(from - y0) * stride, stride,
                           static_cast<std::uint32_t>(total)});
            const auto bytes = row_bytes * static_cast<std::size_t>(to - from);
            total += aligned(bytes);
            raw += bytes;
            sent_.rows[static_cast<std::size_t>(plane)] += to - from;
        };
        int run = -1;
        for (int y = y0; y < y1; ++y) {
            const auto* src = first + static_cast<std::size_t>(y - y0) * stride;
            const auto* held = store.shadow.data() + (static_cast<std::size_t>(y) *
                                                          static_cast<std::size_t>(width) +
                                                      static_cast<std::size_t>(x)) *
                                                         bpp;
            const bool same = store.known[static_cast<std::size_t>(y)] &&
                              std::memcmp(src, held, row_bytes) == 0;
            if (!same && run < 0)
                run = y;
            else if (same && run >= 0) {
                add(run, y);
                run = -1;
            }
        }
        if (run >= 0)
            add(run, y1);
    };
    const auto across = static_cast<std::size_t>(width);
    if (kind == colour_picture) {
        scan(frame_plane::under_colour, whole->pixels.data(), across * 4, 0, width, 0, height);
    } else if (kind == index_picture) {
        scan(frame_plane::under_index, whole->pixels.data(), across, 0, width, 0, height);
    } else {
        scan(frame_plane::under_index, f.under.index.data(), across, 0, width, 0, height);
        scan(frame_plane::under_marks, f.under.marks.data(), across, 0, width, 0, height);
        scan(frame_plane::under_colour, f.under.rgba.data(), across * 4, 0, width, 0, height);
    }
    if (meshes && !drawn_here) {
        if (at.x != meshes_sent_at_.x || at.w != meshes_sent_at_.w) {
            // (The rows known were known for other columns.)
            auto& known = planes_[static_cast<std::size_t>(frame_plane::meshes)]->known;
            std::fill(known.begin(), known.end(), std::uint8_t{0});
        }
        if (at.w > 0 && at.h > 0)
            scan(frame_plane::meshes,
                 layer->pixels.data() + (static_cast<std::size_t>(at.from_y) *
                                             static_cast<std::size_t>(layer->width) +
                                         static_cast<std::size_t>(at.from_x)) *
                                            4,
                 static_cast<std::size_t>(layer->width) * 4, at.x, at.w, at.y, at.y + at.h);
        meshes_sent_at_ = at;
    }
    if (meshes) {
        const auto top = static_cast<std::size_t>(over_top) * across;
        scan(frame_plane::over_index, f.over.index.data() + top, across, 0, width, over_top,
             over_bottom);
        scan(frame_plane::over_marks, f.over.marks.data() + top, across, 0, width, over_top,
             over_bottom);
        scan(frame_plane::over_colour, f.over.rgba.data() + top * 4, across * 4, 0, width,
             over_top, over_bottom);
        scan(frame_plane::covers, reinterpret_cast<const std::uint8_t*>(f.covers.data()) + top,
             across, 0, width, over_top, over_bottom);
    }
    comparing.end();

    // The palettes: the frame's, and the one the layer was put in under.
    std::array<std::uint8_t, 256 * 2 * 4> palettes{};
    const content::palette& shown_in =
        kind == index_picture && whole->pal ? *whole->pal : f.palette;
    const content::palette& meshes_in = meshes ? f.meshes_palette : shown_in;
    for (std::size_t c = 0; c < 256; ++c)
        for (std::size_t row = 0; row < 2; ++row) {
            const auto colour = (row == 0 ? shown_in : meshes_in).colors[c];
            auto* p = &palettes[(row * 256 + c) * 4];
            p[0] = colour.r, p[1] = colour.g, p[2] = colour.b, p[3] = 255;
        }
    const bool send_palettes = !palettes_known_ || palettes != palettes_sent_;
    std::uint32_t palettes_at = 0;
    if (send_palettes) {
        palettes_at = static_cast<std::uint32_t>(total);
        total += aligned(palettes.size());
        raw += palettes.size();
        sent_.palettes = true;
    }

    // The colours waiting on what is under them, where the picture shows them: on a pixel that
    // took nothing of its own after them, or an index and mark that shows its colour.
    std::vector<blend_point> points;
    if (meshes) {
        points.reserve(f.blends.size());
        for (const auto& b : f.blends) {
            if (b.at >= pixels)
                continue;
            const auto row = static_cast<int>(b.at / across);
            if (row < over_top || row >= over_bottom)
                continue;
            const auto held = f.covers[b.at];
            if (held == render::cover::blends ||
                (held == render::cover::blends_then_index && f.over.marks[b.at] == 0))
                points.push_back({static_cast<std::uint32_t>(b.at),
                                  {b.rgba[0], b.rgba[1], b.rgba[2], b.rgba[3]}});
        }
    }
    sent_.blends = points.size();
    for (const auto& p : points)
        sent_.blended_at.push_back(p.at);
    const auto point_bytes = static_cast<std::uint32_t>(points.size() * sizeof(blend_point));
    std::uint32_t points_at = 0;
    if (!points.empty()) {
        points_at = static_cast<std::uint32_t>(total);
        total += aligned(point_bytes);
        raw += point_bytes;
        if (auto made = ensure_blend_buffer(point_bytes); !made) {
            forget();
            return made;
        }
    }

    // The glows of a layer drawn here: each lamp's discs, outermost first, in the passes' order.
    std::vector<glow_ring> rings;
    if (drawn_here) {
        for (const auto& pass : f.meshes->passes()) {
            sent_.draws += pass.draws.size();
            for (const auto& g : pass.glows)
                for (std::size_t r = 0; r < render::glow_weight.size(); ++r) {
                    const auto [radius, weight] = render::glow_disc(g.size, r, g.look);
                    glow_ring ring{{g.x, g.y, radius, weight},
                                   {g.colour[0], g.colour[1], g.colour[2], 255},
                                   {}};
                    for (std::size_t k = 0; k < 4; ++k) {
                        ring.sights[k * 2] = g.own_sights ? g.sights[k][0] : g.x;
                        ring.sights[k * 2 + 1] = g.own_sights ? g.sights[k][1] : g.y;
                    }
                    rings.push_back(ring);
                }
        }
        sent_.layer_drawn = true;
        sent_.glow_rings = rings.size();
    }
    // (Counted in 64 bits, and refused below where they do not fit in 32.)
    const auto ring_bytes = static_cast<std::uint64_t>(rings.size()) * sizeof(glow_ring);
    std::uint32_t rings_at = 0;
    if (!rings.empty()) {
        rings_at = static_cast<std::uint32_t>(total);
        total += aligned(static_cast<std::size_t>(ring_bytes));
        raw += ring_bytes;
    }

    // The brushes: the world's strokes (a frame of planes) then the effects' (a frame with meshes),
    // each in the order drawn.
    const render::world_brushes* world = kind == frame_of_planes ? f.world : nullptr;
    const render::effect_brushes* effects = meshes ? f.effects : nullptr;
    const std::size_t world_count = world ? world->strokes.strokes.size() : 0;
    const std::size_t effect_count = effects ? effects->strokes.strokes.size() : 0;
    const auto all_stroke_bytes =
        static_cast<std::uint64_t>(world_count + effect_count) * sizeof(render::brush_stroke);
    // (Strokes the same as those last sent are in the buffer still: not sent again.)
    const auto world_bytes = world_count * sizeof(render::brush_stroke);
    const auto same_as_sent = [&](std::size_t at, const render::brush_strokes* list) {
        const auto n = list ? list->strokes.size() * sizeof(render::brush_stroke) : 0;
        return n == 0 || std::memcmp(strokes_sent_.data() + at, list->strokes.data(), n) == 0;
    };
    const bool strokes_held = all_stroke_bytes > 0 && strokes_sent_.size() == all_stroke_bytes &&
                              same_as_sent(0, world ? &world->strokes : nullptr) &&
                              same_as_sent(world_bytes, effects ? &effects->strokes : nullptr);
    const std::uint64_t stroke_bytes = strokes_held ? 0 : all_stroke_bytes;
    std::uint32_t strokes_at = 0;
    if (stroke_bytes > 0) {
        strokes_at = static_cast<std::uint32_t>(total);
        total += aligned(static_cast<std::size_t>(stroke_bytes));
        raw += stroke_bytes;
    }
    sent_.world = world != nullptr;
    sent_.world_strokes = world_count;
    sent_.effect_strokes = effect_count;

    // (A transfer buffer is told its size in 32 bits; nothing has been kept of this frame yet.)
    if (total > std::numeric_limits<std::uint32_t>::max())
        return core::fail(errc::invalid, "gpu frames: the frame's rows are more than a transfer "
                                         "buffer holds");
    if (!rings.empty())
        if (auto made = ensure_glow_buffer(static_cast<std::uint32_t>(ring_bytes)); !made) {
            forget();
            return made;
        }
    if (stroke_bytes > 0)
        if (auto made = ensure_stroke_buffer(static_cast<std::uint32_t>(stroke_bytes)); !made) {
            forget();
            return made;
        }
    if (total > 0) {
        if (auto made = ensure_transfer(static_cast<std::uint32_t>(total)); !made) {
            forget();
            return made;
        }
        auto* to = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device_, transfer_, true));
        if (!to) {
            forget();
            return std::unexpected(failed("mapping a transfer buffer"));
        }
        for (const auto& u : ups) {
            auto& store = *planes_[static_cast<std::size_t>(u.plane)];
            const auto bpp = static_cast<std::size_t>(store.bytes);
            const auto row_bytes = static_cast<std::size_t>(u.w) * bpp;
            for (int r = 0; r < u.h; ++r) {
                const auto* src = u.first + static_cast<std::size_t>(r) * u.stride;
                std::memcpy(to + u.offset + static_cast<std::size_t>(r) * row_bytes, src, row_bytes);
                const auto y = static_cast<std::size_t>(u.y + r);
                std::memcpy(store.shadow.data() + (y * across + static_cast<std::size_t>(u.x)) * bpp,
                            src, row_bytes);
                store.known[y] = 1;
            }
        }
        if (send_palettes)
            std::memcpy(to + palettes_at, palettes.data(), palettes.size());
        if (!points.empty())
            std::memcpy(to + points_at, points.data(), point_bytes);
        if (!rings.empty())
            std::memcpy(to + rings_at, rings.data(), static_cast<std::size_t>(ring_bytes));
        if (stroke_bytes > 0) {
            strokes_sent_.resize(static_cast<std::size_t>(stroke_bytes));
            if (world_count > 0)
                std::memcpy(strokes_sent_.data(), world->strokes.strokes.data(), world_bytes);
            if (effect_count > 0)
                std::memcpy(strokes_sent_.data() + world_bytes, effects->strokes.strokes.data(),
                            effect_count * sizeof(render::brush_stroke));
            std::memcpy(to + strokes_at, strokes_sent_.data(), strokes_sent_.size());
        }
        SDL_UnmapGPUTransferBuffer(device_, transfer_);
        if (send_palettes) {
            palettes_sent_ = palettes;
            palettes_known_ = true;
        }

        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        if (!copy) {
            forget();
            return std::unexpected(failed("a copy pass"));
        }
        for (const auto& u : ups) {
            SDL_GPUTextureTransferInfo from{};
            from.transfer_buffer = transfer_;
            from.offset = u.offset;
            from.pixels_per_row = static_cast<std::uint32_t>(u.w);
            from.rows_per_layer = static_cast<std::uint32_t>(u.h);
            SDL_GPUTextureRegion region{};
            region.texture = planes_[static_cast<std::size_t>(u.plane)]->texture;
            region.x = static_cast<std::uint32_t>(u.x);
            region.y = static_cast<std::uint32_t>(u.y);
            region.w = static_cast<std::uint32_t>(u.w);
            region.h = static_cast<std::uint32_t>(u.h);
            region.d = 1;
            // (Not cycled: the rows not sent are kept.)
            SDL_UploadToGPUTexture(copy, &from, &region, false);
        }
        if (send_palettes) {
            SDL_GPUTextureTransferInfo from{};
            from.transfer_buffer = transfer_;
            from.offset = palettes_at;
            from.pixels_per_row = 256;
            from.rows_per_layer = 2;
            SDL_GPUTextureRegion region{};
            region.texture = palettes_;
            region.w = 256;
            region.h = 2;
            region.d = 1;
            SDL_UploadToGPUTexture(copy, &from, &region, false);
        }
        if (!points.empty()) {
            SDL_GPUTransferBufferLocation from{transfer_, points_at};
            SDL_GPUBufferRegion region{blend_buffer_, 0, point_bytes};
            SDL_UploadToGPUBuffer(copy, &from, &region, true);
        }
        if (!rings.empty()) {
            SDL_GPUTransferBufferLocation from{transfer_, rings_at};
            SDL_GPUBufferRegion region{glow_buffer_, 0, static_cast<std::uint32_t>(ring_bytes)};
            SDL_UploadToGPUBuffer(copy, &from, &region, true);
        }
        if (stroke_bytes > 0) {
            SDL_GPUTransferBufferLocation from{transfer_, strokes_at};
            SDL_GPUBufferRegion region{stroke_buffer_, 0, static_cast<std::uint32_t>(stroke_bytes)};
            SDL_UploadToGPUBuffer(copy, &from, &region, true);
        }
        SDL_EndGPUCopyPass(copy);
        sent_.bytes = raw;
        core::count_uploaded(raw);
    }
    sending.end();

    if (drawn_here) {
        const core::stage_scope drawing(core::stage::frame_meshes);
        if (auto drawn = draw_layer(cmd, *f.meshes); !drawn) {
            forget();
            return drawn;
        }
    }

    const core::stage_scope composing(core::stage::frame_compose);
    if (world_count > 0)
        if (auto drawn = draw_strokes(cmd, world_, world->strokes, 0, f.pixels_per_unit); !drawn) {
            forget();
            return drawn;
        }
    if (effect_count > 0)
        if (auto drawn = draw_strokes(cmd, effects_, effects->strokes,
                                      static_cast<std::uint32_t>(world_count), f.pixels_per_unit);
            !drawn) {
            forget();
            return drawn;
        }
    SDL_GPUColorTargetInfo target{};
    target.texture = picture_;
    target.load_op = SDL_GPU_LOADOP_DONT_CARE; // (every pixel is drawn)
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
    if (!pass)
        return std::unexpected(failed("a render pass"));
    SDL_BindGPUGraphicsPipeline(pass, compose_);
    std::array<SDL_GPUTextureSamplerBinding, frame_plane_count + 4> bound{};
    for (std::size_t p = 0; p < frame_plane_count; ++p)
        bound[p] = {planes_[p]->texture, nearest_};
    bound[frame_plane_count] = {palettes_, nearest_};
    bound[frame_plane_count + 1] = {layer_, nearest_};
    bound[frame_plane_count + 2] = {world_, nearest_};
    bound[frame_plane_count + 3] = {effects_, nearest_};
    SDL_BindGPUFragmentSamplers(pass, 0, bound.data(), static_cast<std::uint32_t>(bound.size()));
    compose_block block{};
    if (meshes) {
        block.meshes_at[0] = at.x;
        block.meshes_at[1] = at.y;
        block.meshes_at[2] = at.w;
        block.meshes_at[3] = at.h;
    }
    block.rows[0] = over_top;
    block.rows[1] = over_bottom;
    block.rows[2] = kind;
    if (drawn_here) {
        block.drawn_at[0] = at.from_x - at.x;
        block.drawn_at[1] = at.from_y - at.y;
        block.drawn_at[2] = 1;
        const auto passes = f.meshes->passes();
        block.drawn_at[3] = !passes.empty() && passes.front().indices ? 1 : 0;
    }
    block.brushes[0] = world ? 1 : 0;
    block.brushes[1] = world_count > 0 ? 1 : 0;
    block.brushes[2] = effect_count > 0 ? 1 : 0;
    SDL_PushGPUFragmentUniformData(cmd, 0, &block, sizeof block);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    if (!points.empty()) {
        SDL_BindGPUGraphicsPipeline(pass, blend_);
        SDL_GPUBufferBinding buffer{blend_buffer_, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &buffer, 1);
        const size_block size{{width, height, 0, 0}};
        SDL_PushGPUVertexUniformData(cmd, 0, &size, sizeof size);
        SDL_DrawGPUPrimitives(pass, static_cast<std::uint32_t>(points.size()), 1, 0, 0);
    }
    SDL_EndGPURenderPass(pass);
    return {};
}

core::result<void> gpu_frame_executor::show(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target,
                                            int width, int height, picture_scaling scaling,
                                            const content::image& overlay, int overlay_top,
                                            picture_size shape) {
    const bool with_overlay = overlay.valid() && overlay.width > 0 && overlay.height > 0 &&
                              overlay.format == content::pixel_format::rgba8;
    if (with_overlay) {
        if (!overlay_texture_ || overlay_w_ != overlay.width || overlay_h_ != overlay.height) {
            if (overlay_texture_)
                SDL_ReleaseGPUTexture(device_, overlay_texture_);
            overlay_texture_ = make_texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                            SDL_GPU_TEXTUREUSAGE_SAMPLER, overlay.width,
                                            overlay.height);
            overlay_w_ = overlay_texture_ ? overlay.width : 0;
            overlay_h_ = overlay_texture_ ? overlay.height : 0;
            overlay_sent_.clear();
            if (!overlay_texture_)
                return std::unexpected(failed("the overlay's texture"));
        }
        if (overlay.pixels != overlay_sent_) {
            const auto bytes = static_cast<std::uint32_t>(overlay.pixels.size());
            SDL_GPUTransferBufferCreateInfo info{};
            info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            info.size = bytes;
            SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(device_, &info);
            void* to = buffer ? SDL_MapGPUTransferBuffer(device_, buffer, false) : nullptr;
            if (!to) {
                if (buffer)
                    SDL_ReleaseGPUTransferBuffer(device_, buffer);
                return std::unexpected(failed("the overlay's transfer buffer"));
            }
            std::memcpy(to, overlay.pixels.data(), bytes);
            SDL_UnmapGPUTransferBuffer(device_, buffer);
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
            if (!copy) {
                SDL_ReleaseGPUTransferBuffer(device_, buffer);
                return std::unexpected(failed("a copy pass"));
            }
            SDL_GPUTextureTransferInfo from{};
            from.transfer_buffer = buffer;
            SDL_GPUTextureRegion region{};
            region.texture = overlay_texture_;
            region.w = static_cast<std::uint32_t>(overlay.width);
            region.h = static_cast<std::uint32_t>(overlay.height);
            region.d = 1;
            SDL_UploadToGPUTexture(copy, &from, &region, true);
            SDL_EndGPUCopyPass(copy);
            // (Released once the copy is done.)
            SDL_ReleaseGPUTransferBuffer(device_, buffer);
            overlay_sent_ = overlay.pixels;
            core::count_uploaded(bytes);
        }
    }
    SDL_GPUColorTargetInfo info{};
    info.texture = target;
    info.clear_color = {0.0f, 0.0f, 0.0f, 1.0f};
    info.load_op = SDL_GPU_LOADOP_CLEAR;
    info.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &info, 1, nullptr);
    if (!pass)
        return std::unexpected(failed("a render pass"));
    if (picture_ && width > 0 && height > 0) {
        // (Placed in its shape, and stretched to it: the sampler takes the picture's pixels from
        // where they fall on that.)
        const bool own_shape = shape.width <= 0 || shape.height <= 0;
        const auto r = letterbox(width, height, own_shape ? width_ : shape.width,
                                 own_shape ? height_ : shape.height);
        const bool sharp = scaling == picture_scaling::sharp;
        SDL_BindGPUGraphicsPipeline(pass, sharp ? show_sharp_ : show_);
        const SDL_GPUTextureSamplerBinding picture{
            picture_, scaling == picture_scaling::nearest ? nearest_ : linear_};
        SDL_BindGPUFragmentSamplers(pass, 0, &picture, 1);
        const auto placed = quad_on(r.x, r.y, r.w, r.h, width, height);
        SDL_PushGPUVertexUniformData(cmd, 0, &placed, sizeof placed);
        if (sharp) {
            const float size[4] = {static_cast<float>(width_), static_cast<float>(height_),
                                   sharp_prescale(r.w, width_), sharp_prescale(r.h, height_)};
            SDL_PushGPUFragmentUniformData(cmd, 0, size, sizeof size);
        }
        SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
        if (with_overlay && overlay_texture_) {
            // (In the picture's pixels, scaled with it, as the window's renderer drew it.)
            const float sx = r.w / static_cast<float>(width_), sy = r.h / static_cast<float>(height_);
            SDL_BindGPUGraphicsPipeline(pass, overlay_);
            const SDL_GPUTextureSamplerBinding text{overlay_texture_, nearest_};
            SDL_BindGPUFragmentSamplers(pass, 0, &text, 1);
            const auto box = quad_on(r.x + 2.0f * sx, r.y + static_cast<float>(overlay_top) * sy,
                                     static_cast<float>(overlay.width) * sx,
                                     static_cast<float>(overlay.height) * sy, width, height);
            SDL_PushGPUVertexUniformData(cmd, 0, &box, sizeof box);
            SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
        }
    }
    SDL_EndGPURenderPass(pass);
    return {};
}

} // namespace starspeed::platform
