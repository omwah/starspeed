#include "platform/sdl_gpu.h"

#include "core/frame_stages.h"
#include "platform/gpu.h"
#include "platform/gpu_layer.h"
#include "platform/gpu_parts.h"
#include "platform/shaders/shaders.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <utility>

namespace starspeed::platform {

using core::errc;

namespace {

/// The bytes of the buffer uploads go through (more than a model is, as a rule) and the largest
/// upload that goes through it. The device keeps a copy of the buffer for each time it was begun
/// again while the last was in use, until the buffer is let go: after so many it is made anew.
constexpr std::uint32_t staging_size = 4u << 20, largest_staged = 1u << 20;
constexpr int most_cycles = 2;

/// What the vertex shader is given with each draw (its uniform block).
struct draw_block {
    float clip[16];
    float light[4];
    float raised[4]; ///< the eye in model space, and how much nearer what is turned to it is
};
static_assert(sizeof(draw_block) == 96);

/// What the fragment shader is given with each draw.
struct paint_block {
    float colour[4];
    float run[8][4];
    std::int32_t steps;
    std::int32_t unused[3];
};
static_assert(sizeof(paint_block) == 160);

} // namespace

core::error sdl_gpu_surface::device_failed(const char* what) {
    lost_ = true;
    return core::error{errc::io, std::string("gpu: ") + what + ": " + SDL_GetError()};
}

core::error sdl_gpu_surface::refused(const char* what) {
    return core::error{errc::invalid, std::string("gpu: ") + what + ": " + SDL_GetError()};
}

core::result<std::unique_ptr<sdl_gpu_surface>> sdl_gpu_surface::create() {
    std::unique_ptr<sdl_gpu_surface> s(new sdl_gpu_surface);
    s->device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan");
    if (!s->device_)
        return core::fail(errc::unsupported,
                          std::string("gpu: no Vulkan device: ") + SDL_GetError());

    // (The features the meshes need, before anything is made with them: a depth format to draw
    // into, 32-bit where the device has it, else 16-bit, which Vulkan devices are to have. A device
    // with neither is refused in the words `missing_feature` names, and the game draws in
    // software.)
    if (SDL_GPUTextureSupportsFormat(s->device_, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
                                     SDL_GPU_TEXTURETYPE_2D,
                                     SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET))
        s->depth_format_ = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    else if (!SDL_GPUTextureSupportsFormat(s->device_, SDL_GPU_TEXTUREFORMAT_D16_UNORM,
                                           SDL_GPU_TEXTURETYPE_2D,
                                           SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET))
        return core::fail(errc::unsupported, render::missing_feature("depth format"));

    SDL_GPUShader* vertex =
        make_shader(s->device_, shaders::mesh_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    SDL_GPUShader* fragment =
        make_shader(s->device_, shaders::mesh_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    if (!vertex || !fragment) {
        auto why = s->device_failed("the mesh shaders");
        if (vertex)
            SDL_ReleaseGPUShader(s->device_, vertex);
        if (fragment)
            SDL_ReleaseGPUShader(s->device_, fragment);
        return std::unexpected(why);
    }
    SDL_GPUVertexBufferDescription buffer{};
    buffer.slot = 0;
    buffer.pitch = sizeof(render::gpu_vertex);
    buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute attributes[3]{};
    attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(render::gpu_vertex, x)};
    attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(render::gpu_vertex, nx)};
    attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(render::gpu_vertex, u)};
    SDL_GPUColorTargetDescription target{};
    target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_GPUGraphicsPipelineCreateInfo pipe{};
    pipe.vertex_shader = vertex;
    pipe.fragment_shader = fragment;
    pipe.vertex_input_state.vertex_buffer_descriptions = &buffer;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = attributes;
    pipe.vertex_input_state.num_vertex_attributes = 3;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.depth_stencil_state.enable_depth_test = true;
    pipe.depth_stencil_state.enable_depth_write = true;
    pipe.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;
    pipe.target_info.color_target_descriptions = &target;
    pipe.target_info.num_color_targets = 1;
    pipe.target_info.has_depth_stencil_target = true;
    pipe.target_info.depth_stencil_format = s->depth_format_;
    s->pipeline_ = SDL_CreateGPUGraphicsPipeline(s->device_, &pipe);
    SDL_ReleaseGPUShader(s->device_, vertex);
    SDL_ReleaseGPUShader(s->device_, fragment);
    if (!s->pipeline_)
        return std::unexpected(s->device_failed("the mesh pipeline"));

    SDL_GPUSamplerCreateInfo sampler{};
    sampler.min_filter = SDL_GPU_FILTER_NEAREST;
    sampler.mag_filter = SDL_GPU_FILTER_NEAREST;
    sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    s->sampler_ = SDL_CreateGPUSampler(s->device_, &sampler);
    if (!s->sampler_)
        return std::unexpected(s->device_failed("a sampler"));

    content::image white;
    white.width = white.height = 1;
    white.format = content::pixel_format::rgba8;
    white.pixels = {255, 255, 255, 255};
    auto plain = s->upload_texture(white);
    if (!plain)
        return std::unexpected(plain.error());
    s->white_ = s->textures_[*plain];
    s->textures_.erase(*plain);
    return s;
}

sdl_gpu_surface::~sdl_gpu_surface() {
    shut_down();
}

void sdl_gpu_surface::shut_down() {
    lost_ = true;
    if (!device_)
        return;
    if (batch_) {
        SDL_EndGPUCopyPass(batch_copy_);
        SDL_CancelGPUCommandBuffer(batch_);
        batch_ = nullptr;
        batch_copy_ = nullptr;
    }
    batching_ = batch_meshes_ = false;
    if (staging_)
        SDL_ReleaseGPUTransferBuffer(device_, staging_);
    staging_ = nullptr;
    staging_at_ = 0;
    staging_cycles_ = 0;
    SDL_WaitForGPUIdle(device_);
    for (auto& [id, m] : meshes_) {
        SDL_ReleaseGPUBuffer(device_, m.points);
        SDL_ReleaseGPUBuffer(device_, m.indices);
    }
    for (auto& [id, t] : textures_)
        SDL_ReleaseGPUTexture(device_, t);
    release_layer();
    samples_.reset();
    if (samples_back_)
        SDL_ReleaseGPUTransferBuffer(device_, samples_back_);
    samples_back_ = nullptr;
    samples_back_size_ = 0;
    if (white_)
        SDL_ReleaseGPUTexture(device_, white_);
    if (sampler_)
        SDL_ReleaseGPUSampler(device_, sampler_);
    if (pipeline_)
        SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
    SDL_DestroyGPUDevice(device_);
    meshes_.clear();
    textures_.clear();
    white_ = nullptr;
    sampler_ = nullptr;
    pipeline_ = nullptr;
    device_ = nullptr;
}

std::string sdl_gpu_surface::name() const {
    if (!device_)
        return "(shut down)";
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (const char* name = SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device_),
                                                 SDL_PROP_GPU_DEVICE_NAME_STRING, nullptr))
        return name;
#endif
    const char* driver = SDL_GetGPUDeviceDriver(device_);
    return driver ? driver : "?";
}

std::string sdl_gpu_surface::driver() const {
    if (!device_)
        return {};
    const char* driver = SDL_GetGPUDeviceDriver(device_);
    return driver ? driver : "";
}

std::string sdl_gpu_surface::driver_version() const {
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (device_) {
        const auto properties = SDL_GetGPUDeviceProperties(device_);
        const char* told =
            SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING, nullptr);
        if (!told)
            told = SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING,
                                         nullptr);
        if (told)
            return told;
    }
#endif
    return {};
}

core::result<void> sdl_gpu_surface::record_upload(SDL_GPUCopyPass* copy, const void* data,
                                                  std::uint32_t size, SDL_GPUBuffer* buffer,
                                                  SDL_GPUTexture* texture, std::uint32_t w,
                                                  std::uint32_t h) {
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    // (A large upload has a buffer of its own.)
    const bool alone = size > largest_staged;
    info.size = alone ? size : staging_size;
    bool full = !alone && staging_ && staging_at_ > staging_size - size;
    if (full && staging_cycles_ == most_cycles) {
        SDL_ReleaseGPUTransferBuffer(device_, staging_);
        staging_ = nullptr;
        staging_at_ = 0;
        staging_cycles_ = 0;
        full = false;
    }
    SDL_GPUTransferBuffer* transfer = alone ? nullptr : staging_;
    if (!transfer)
        transfer = SDL_CreateGPUTransferBuffer(device_, &info);
    if (!transfer)
        return std::unexpected(refused("a transfer buffer"));
    if (!alone)
        staging_ = transfer;
    // (Copies take their pictures' pixels and their buffers' bytes at a multiple of these.)
    constexpr std::uint32_t step = 16;
    const std::uint32_t at = alone || full ? 0 : staging_at_;
    void* to = SDL_MapGPUTransferBuffer(device_, transfer, full);
    if (!to) {
        if (alone)
            SDL_ReleaseGPUTransferBuffer(device_, transfer);
        return std::unexpected(refused("mapping a transfer buffer"));
    }
    std::memcpy(static_cast<std::uint8_t*>(to) + at, data, size);
    SDL_UnmapGPUTransferBuffer(device_, transfer);
    if (!alone) {
        staging_at_ = std::min(staging_size, (at + size + step - 1) / step * step);
        staging_cycles_ += full ? 1 : 0;
    }
    core::count_uploaded(size);
    if (texture) {
        SDL_GPUTextureTransferInfo from{};
        from.transfer_buffer = transfer;
        from.offset = at;
        SDL_GPUTextureRegion region{};
        region.texture = texture;
        region.w = w;
        region.h = h;
        region.d = 1;
        SDL_UploadToGPUTexture(copy, &from, &region, false);
    } else {
        SDL_GPUTransferBufferLocation from{};
        from.transfer_buffer = transfer;
        from.offset = at;
        SDL_GPUBufferRegion region{};
        region.buffer = buffer;
        region.size = size;
        SDL_UploadToGPUBuffer(copy, &from, &region, false);
    }
    // (The device keeps it until the commands that read it are done.)
    if (alone)
        SDL_ReleaseGPUTransferBuffer(device_, transfer);
    return {};
}

core::result<void> sdl_gpu_surface::upload(const void* data, std::uint32_t size,
                                           SDL_GPUBuffer* buffer, SDL_GPUTexture* texture,
                                           std::uint32_t w, std::uint32_t h) {
    if (lost())
        return core::fail(errc::io, "gpu: the device is lost");
    SDL_GPUCommandBuffer* cmd = batch_;
    SDL_GPUCopyPass* copy = batch_copy_;
    if (!cmd) {
        cmd = SDL_AcquireGPUCommandBuffer(device_);
        if (!cmd)
            return std::unexpected(device_failed("a command buffer"));
        copy = SDL_BeginGPUCopyPass(cmd);
        if (!copy) {
            SDL_CancelGPUCommandBuffer(cmd);
            return std::unexpected(refused("a copy pass"));
        }
    }
    auto recorded = record_upload(copy, data, size, buffer, texture, w, h);
    if (batching_) {
        batch_ = cmd;
        batch_copy_ = copy;
        return recorded;
    }
    SDL_EndGPUCopyPass(copy);
    if (!recorded) {
        SDL_CancelGPUCommandBuffer(cmd);
        return recorded;
    }
    if (!SDL_SubmitGPUCommandBuffer(cmd))
        return std::unexpected(device_failed("an upload"));
    return {};
}

void sdl_gpu_surface::end_uploads() {
    batching_ = false;
    const bool meshes = std::exchange(batch_meshes_, false);
    if (!batch_)
        return;
    SDL_EndGPUCopyPass(batch_copy_);
    SDL_GPUCommandBuffer* cmd = std::exchange(batch_, nullptr);
    batch_copy_ = nullptr;
    if (!meshes) {
        if (!SDL_SubmitGPUCommandBuffer(cmd))
            (void)device_failed("an upload");
        return;
    }
    // (A batch with a mesh in it is waited for, once for the whole of it. SDL orders a later draw
    // after the copies; this is for a driver that does not, as one is suspected not to.)
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    const bool done = fence && SDL_WaitForGPUFences(device_, true, &fence, 1);
    if (fence)
        SDL_ReleaseGPUFence(device_, fence);
    if (!done)
        (void)device_failed("an upload");
}

core::result<int> sdl_gpu_surface::upload_mesh(std::span<const render::gpu_vertex> points,
                                               std::span<const std::uint32_t> indices) {
    if (lost())
        return core::fail(errc::io, "gpu: the device is lost");
    if (points.empty() || indices.empty() || indices.size() % 3 != 0)
        return core::fail(errc::invalid, "gpu: a mesh needs points and whole triangles");
    for (const auto i : indices)
        if (i >= points.size())
            return core::fail(errc::invalid, "gpu: a mesh's index is past its points");
    mesh_buffers m;
    m.index_count = static_cast<std::uint32_t>(indices.size());
    SDL_GPUBufferCreateInfo info{};
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = static_cast<std::uint32_t>(points.size_bytes());
    m.points = SDL_CreateGPUBuffer(device_, &info);
    info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
    info.size = static_cast<std::uint32_t>(indices.size_bytes());
    m.indices = SDL_CreateGPUBuffer(device_, &info);
    auto done =
        m.points && m.indices
            ? upload(points.data(), static_cast<std::uint32_t>(points.size_bytes()), m.points)
            : core::result<void>(std::unexpected(refused("a mesh's buffers")));
    if (done)
        done = upload(indices.data(), static_cast<std::uint32_t>(indices.size_bytes()), m.indices);
    if (!done) {
        if (m.points)
            SDL_ReleaseGPUBuffer(device_, m.points);
        if (m.indices)
            SDL_ReleaseGPUBuffer(device_, m.indices);
        return std::unexpected(done.error());
    }
    batch_meshes_ = batch_meshes_ || batching_;
    meshes_[next_] = m;
    return next_++;
}

core::result<int> sdl_gpu_surface::upload_texture(const content::image& rgba) {
    if (lost())
        return core::fail(errc::io, "gpu: the device is lost");
    if (rgba.format != content::pixel_format::rgba8 || !rgba.valid() || rgba.width <= 0 ||
        rgba.height <= 0)
        return core::fail(errc::invalid, "gpu: a texture must be an RGBA picture");
    // (What every Vulkan device takes; a driver may take more, but a pack may not count on it.)
    if (rgba.width > 16384 || rgba.height > 16384)
        return core::fail(errc::invalid, "gpu: a texture is at most 16384 pixels each way");
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<std::uint32_t>(rgba.width);
    info.height = static_cast<std::uint32_t>(rgba.height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
    if (!texture)
        return std::unexpected(refused("a texture"));
    if (auto done = upload(rgba.pixels.data(), static_cast<std::uint32_t>(rgba.pixels.size()),
                           nullptr, texture, info.width, info.height);
        !done) {
        SDL_ReleaseGPUTexture(device_, texture);
        return std::unexpected(done.error());
    }
    textures_[next_] = texture;
    return next_++;
}

void sdl_gpu_surface::release_mesh(int mesh) {
    if (!device_)
        return;
    if (const auto it = meshes_.find(mesh); it != meshes_.end()) {
        SDL_ReleaseGPUBuffer(device_, it->second.points);
        SDL_ReleaseGPUBuffer(device_, it->second.indices);
        meshes_.erase(it);
    }
}

void sdl_gpu_surface::release_texture(int texture) {
    if (!device_)
        return;
    if (const auto it = textures_.find(texture); it != textures_.end()) {
        SDL_ReleaseGPUTexture(device_, it->second);
        textures_.erase(it);
    }
}

void sdl_gpu_surface::release_layer() {
    if (colour_)
        SDL_ReleaseGPUTexture(device_, colour_);
    if (depth_)
        SDL_ReleaseGPUTexture(device_, depth_);
    if (read_back_)
        SDL_ReleaseGPUTransferBuffer(device_, read_back_);
    colour_ = depth_ = nullptr;
    read_back_ = nullptr;
    layer_w_ = layer_h_ = 0;
}

core::result<void> sdl_gpu_surface::size_layer(int width, int height) {
    if (width == layer_w_ && height == layer_h_ && colour_)
        return {};
    release_layer();
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    info.width = static_cast<std::uint32_t>(width);
    info.height = static_cast<std::uint32_t>(height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    colour_ = SDL_CreateGPUTexture(device_, &info);
    info.format = depth_format_;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    depth_ = SDL_CreateGPUTexture(device_, &info);
    SDL_GPUTransferBufferCreateInfo back{};
    back.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    back.size = static_cast<std::uint32_t>(width) * static_cast<std::uint32_t>(height) * 4;
    read_back_ = SDL_CreateGPUTransferBuffer(device_, &back);
    if (!colour_ || !depth_ || !read_back_) {
        auto why = refused("a layer");
        release_layer();
        return std::unexpected(why);
    }
    layer_w_ = width;
    layer_h_ = height;
    return {};
}

void sdl_gpu_surface::record_draws(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, int width,
                                   int height, const render::rect& scissor,
                                   std::span<const render::gpu_draw> draws) const {
    SDL_BindGPUGraphicsPipeline(pass, pipeline_);
    SDL_Rect cut{std::max(0, scissor.x), std::max(0, scissor.y), 0, 0};
    cut.w = std::max(0, std::min(scissor.x + scissor.w, width) - cut.x);
    cut.h = std::max(0, std::min(scissor.y + scissor.h, height) - cut.y);
    SDL_SetGPUScissor(pass, &cut);
    for (const auto& d : draws) {
        const auto mesh = meshes_.find(d.mesh);
        if (mesh == meshes_.end() || cut.w == 0 || cut.h == 0)
            continue;
        const auto texture = textures_.find(d.texture);
        SDL_GPUBufferBinding points{mesh->second.points, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &points, 1);
        SDL_GPUBufferBinding indices{mesh->second.indices, 0};
        SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_GPUTextureSamplerBinding picture{texture == textures_.end() ? white_ : texture->second,
                                             sampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &picture, 1);
        draw_block block{};
        std::memcpy(block.clip, d.clip.data(), sizeof block.clip);
        std::memcpy(block.light, d.light.data(), sizeof block.light);
        std::memcpy(block.raised, d.eye.data(), 3 * sizeof(float));
        block.raised[3] = d.raise;
        SDL_PushGPUVertexUniformData(cmd, 0, &block, sizeof block);
        paint_block paint{};
        std::memcpy(paint.colour, d.colour.data(), sizeof paint.colour);
        std::memcpy(paint.run, d.run.data(), sizeof paint.run);
        paint.steps = std::clamp(d.steps, 0, 8);
        SDL_PushGPUFragmentUniformData(cmd, 0, &paint, sizeof paint);
        SDL_DrawGPUIndexedPrimitives(pass, mesh->second.index_count, 1, 0, 0, 0);
    }
}

core::result<const std::uint8_t*> sdl_gpu_surface::draw_and_map(
    int width, int height, const render::rect& scissor, std::span<const render::gpu_draw> draws) {
    const core::stage_scope timed(core::stage::mesh_submit);
    if (lost())
        return core::fail(errc::io, "gpu: the device is lost");
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384)
        return core::fail(errc::invalid, "gpu: a layer must be 1 to 16384 pixels each way");
    if (auto sized = size_layer(width, height); !sized)
        return std::unexpected(sized.error());
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd)
        return std::unexpected(device_failed("a command buffer"));
    SDL_GPUColorTargetInfo colour{};
    colour.texture = colour_;
    colour.clear_color = {0, 0, 0, 0};
    colour.load_op = SDL_GPU_LOADOP_CLEAR;
    colour.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = depth_;
    depth.clear_depth = 0.0f;
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &colour, 1, &depth);
    if (!pass) {
        SDL_CancelGPUCommandBuffer(cmd);
        return std::unexpected(refused("a render pass"));
    }
    record_draws(cmd, pass, width, height, scissor, draws);
    SDL_EndGPURenderPass(pass);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        SDL_CancelGPUCommandBuffer(cmd);
        return std::unexpected(refused("a copy pass"));
    }
    SDL_GPUTextureRegion from{};
    from.texture = colour_;
    from.w = static_cast<std::uint32_t>(width);
    from.h = static_cast<std::uint32_t>(height);
    from.d = 1;
    SDL_GPUTextureTransferInfo to{};
    to.transfer_buffer = read_back_;
    SDL_DownloadFromGPUTexture(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    core::stage_scope waiting(core::stage::mesh_wait);
    const bool done = fence && SDL_WaitForGPUFences(device_, true, &fence, 1);
    waiting.end();
    if (fence)
        SDL_ReleaseGPUFence(device_, fence);
    if (!done)
        return std::unexpected(device_failed("drawing a layer"));
    const core::stage_scope reading(core::stage::mesh_read);
    const auto* pixels =
        static_cast<const std::uint8_t*>(SDL_MapGPUTransferBuffer(device_, read_back_, false));
    if (!pixels)
        return std::unexpected(refused("reading a layer back"));
    core::count_read_back(static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) * 4);
    return pixels;
}

core::result<content::image> sdl_gpu_surface::draw_layer(int width, int height,
                                                         const render::rect& scissor,
                                                         std::span<const render::gpu_draw> draws) {
    const auto pixels = draw_and_map(width, height, scissor, draws);
    if (!pixels)
        return std::unexpected(pixels.error());
    const core::stage_scope reading(core::stage::mesh_read);
    content::image layer;
    layer.width = width;
    layer.height = height;
    layer.format = content::pixel_format::rgba8;
    layer.pixels.assign(*pixels, *pixels + static_cast<std::size_t>(width) *
                                               static_cast<std::size_t>(height) * 4);
    SDL_UnmapGPUTransferBuffer(device_, read_back_);
    return layer;
}

core::result<void> sdl_gpu_surface::draw_layer_over(int width, int height,
                                                    const render::rect& scissor,
                                                    std::span<const render::gpu_draw> draws,
                                                    std::uint8_t* target) {
    const auto pixels = draw_and_map(width, height, scissor, draws);
    if (!pixels)
        return std::unexpected(pixels.error());
    // (Laid over from the memory it was read back into: no picture of the layer is made.)
    const core::stage_scope copying(core::stage::mesh_copy);
    render::lay_over(*pixels, target, static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    SDL_UnmapGPUTransferBuffer(device_, read_back_);
    return {};
}

core::result<void> sdl_gpu_surface::draw_samples(const render::mesh_layer& layer,
                                                 std::uint8_t* rgba) {
    core::stage_scope timed(core::stage::mesh_submit);
    if (lost())
        return core::fail(errc::io, "gpu: the device is lost");
    if (!samples_) {
        auto made = gpu_layer_drawer::create(device_, this);
        if (!made)
            return std::unexpected(made.error());
        samples_ = std::move(*made);
    }
    if (!samples_->draws(layer))
        return core::fail(errc::unsupported, "gpu: the device cannot draw the layer whole");
    const auto w = static_cast<std::uint32_t>(layer.width());
    const auto h = static_cast<std::uint32_t>(layer.height());
    const std::uint32_t bytes = w * h * 4;
    if (!samples_back_ || samples_back_size_ != bytes) {
        if (samples_back_)
            SDL_ReleaseGPUTransferBuffer(device_, samples_back_);
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = bytes;
        samples_back_ = SDL_CreateGPUTransferBuffer(device_, &info);
        samples_back_size_ = samples_back_ ? bytes : 0;
        if (!samples_back_)
            return std::unexpected(refused("a layer"));
    }
    const auto rings = rings_of(layer);
    const auto rings_size = static_cast<std::uint32_t>(rings.size() * sizeof(glow_ring));
    if (!rings.empty())
        if (auto sized = samples_->size_glows(rings_size); !sized)
            return sized;
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd)
        return std::unexpected(device_failed("a command buffer"));
    if (!rings.empty()) {
        SDL_GPUCopyPass* send = SDL_BeginGPUCopyPass(cmd);
        if (!send) {
            SDL_CancelGPUCommandBuffer(cmd);
            return std::unexpected(refused("a copy pass"));
        }
        auto sent = record_upload(send, rings.data(), rings_size, samples_->glows());
        SDL_EndGPUCopyPass(send);
        if (!sent) {
            SDL_CancelGPUCommandBuffer(cmd);
            return sent;
        }
    }
    if (auto recorded = samples_->record(cmd, layer); !recorded) {
        SDL_CancelGPUCommandBuffer(cmd);
        return recorded;
    }
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        SDL_CancelGPUCommandBuffer(cmd);
        return std::unexpected(refused("a copy pass"));
    }
    SDL_GPUTextureRegion from{};
    from.texture = samples_->texture();
    from.w = w;
    from.h = h;
    from.d = 1;
    SDL_GPUTextureTransferInfo to{};
    to.transfer_buffer = samples_back_;
    SDL_DownloadFromGPUTexture(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    core::stage_scope waiting(core::stage::mesh_wait);
    const bool done = fence && SDL_WaitForGPUFences(device_, true, &fence, 1);
    waiting.end();
    if (fence)
        SDL_ReleaseGPUFence(device_, fence);
    if (!done)
        return std::unexpected(device_failed("drawing a layer's samples"));
    const core::stage_scope reading(core::stage::mesh_copy);
    const void* pixels = SDL_MapGPUTransferBuffer(device_, samples_back_, false);
    if (!pixels)
        return std::unexpected(refused("reading a layer back"));
    std::memcpy(rgba, pixels, bytes);
    SDL_UnmapGPUTransferBuffer(device_, samples_back_);
    core::count_read_back(bytes);
    return {};
}

namespace {

/// A GPU opened on its own: the video subsystem kept started while it lasts.
class own_gpu final : public render::gpu_surface {
public:
    explicit own_gpu(std::unique_ptr<sdl_gpu_surface> gpu) : gpu_(std::move(gpu)) {}
    ~own_gpu() override {
        gpu_->shut_down();
        gpu_.reset();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    std::string name() const override { return gpu_->name(); }
    std::string driver() const override { return gpu_->driver(); }
    std::string driver_version() const override { return gpu_->driver_version(); }
    int depth_bits() const override { return gpu_->depth_bits(); }
    bool lost() const override { return gpu_->lost(); }
    core::result<int> upload_mesh(std::span<const render::gpu_vertex> points,
                                  std::span<const std::uint32_t> indices) override {
        return gpu_->upload_mesh(points, indices);
    }
    core::result<int> upload_texture(const content::image& rgba) override {
        return gpu_->upload_texture(rgba);
    }
    void begin_uploads() override { gpu_->begin_uploads(); }
    void end_uploads() override { gpu_->end_uploads(); }
    void release_mesh(int mesh) override { gpu_->release_mesh(mesh); }
    void release_texture(int texture) override { gpu_->release_texture(texture); }
    core::result<content::image> draw_layer(int width, int height, const render::rect& scissor,
                                            std::span<const render::gpu_draw> draws) override {
        return gpu_->draw_layer(width, height, scissor, draws);
    }
    core::result<void> draw_layer_over(int width, int height, const render::rect& scissor,
                                       std::span<const render::gpu_draw> draws,
                                       std::uint8_t* target) override {
        return gpu_->draw_layer_over(width, height, scissor, draws, target);
    }
    core::result<void> draw_samples(const render::mesh_layer& layer, std::uint8_t* rgba) override {
        return gpu_->draw_samples(layer, rgba);
    }
    sdl_gpu_surface* surface() const { return gpu_.get(); }

private:
    std::unique_ptr<sdl_gpu_surface> gpu_;
};

} // namespace

sdl_gpu_surface* sdl_surface_of(render::gpu_surface& gpu) {
    const auto* const own = dynamic_cast<const own_gpu*>(&gpu);
    return own ? own->surface() : nullptr;
}

core::result<std::shared_ptr<render::gpu_surface>> open_gpu() {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        return core::fail(errc::unsupported, std::string("gpu: no video: ") + SDL_GetError());
    auto gpu = sdl_gpu_surface::create();
    if (!gpu) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return std::unexpected(gpu.error());
    }
    return std::make_shared<own_gpu>(std::move(*gpu));
}

} // namespace starspeed::platform
