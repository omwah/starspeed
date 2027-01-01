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

/// What the vertex shader is given with each draw (its uniform block).
struct draw_block {
    float clip[16];
    float light[4];
    float raised[4]; ///< the eye in model space, and how much nearer what is turned to it is
};
static_assert(sizeof(draw_block) == 96);

/// What a ball's fragment shader is given with each draw.
struct ball_block {
    float light[4];
    std::int32_t side, in_colour;
    float night;
    std::int32_t unused;
};
static_assert(sizeof(ball_block) == 32);

/// What the fragment shader is given with each draw.
struct paint_block {
    float colour[4];
    float run[8][4];
    std::int32_t steps, smooth;
    float cutoff; ///< (read only by the shaders of what has holes)
    std::int32_t unused;
};
static_assert(sizeof(paint_block) == 160);

/// What the vertex shader of a face lit by a sun is given with each draw.
struct sunlit_block {
    float clip[16];
    float light[4];
    float raised[4];
    float in_map[render::sun_maps][16];
    float offset[4];
};
static_assert(sizeof(sunlit_block) == 304);

/// And its fragment shader.
struct sunlit_paint_block {
    float colour[4];
    float run[8][4];
    std::int32_t steps;
    float ambient, diffuse, turned;
    float share, soft;
    std::int32_t smooth, unused;
    float bias[4];
    float fill;
    std::int32_t lamps;
    float cutoff; ///< (read only by the shaders of what has holes)
    std::int32_t unused2;
    float lamp_at[render::lamps_a_body][4];
    float lamp_colour[render::lamps_a_body][4];
    float lamp_facing[render::lamps_a_body][4];
    float eye[4];
    float light_way[4];
    float glints[4];
    float thrown[4];
    float lamp_texel[4];
    float to_lamp_map[render::lamp_maps][16];
};
static_assert(sizeof(sunlit_paint_block) == 800);

/// And of what is laid on a mesh (pattern.glsl).
struct laid_block {
    float seen_from[4];
    std::int32_t pattern_kind, pattern_lay, marked;
    float strength;
    float mark_share, lowest;
    float unused[2];
};
static_assert(sizeof(laid_block) == 48);

/// How many pictures a sunlit mesh's shader has before those of its pattern.
constexpr std::uint32_t sunlit_samplers = 1 + render::sun_maps + render::lamp_maps;

} // namespace

sdl_gpu_surface::three_pipelines sdl_gpu_surface::make_three(
    std::span<const std::uint32_t> vertex_code, std::span<const std::uint32_t> fragment_code,
    std::uint32_t samplers) const {
    three_pipelines made;
    auto* vertex = make_shader(device_, vertex_code, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    auto* fragment =
        make_shader(device_, fragment_code, SDL_GPU_SHADERSTAGE_FRAGMENT, samplers, 2);
    if (vertex && fragment) {
        SDL_GPUVertexBufferDescription buffer{};
        buffer.slot = 0;
        buffer.pitch = sizeof(render::gpu_vertex);
        buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
        SDL_GPUVertexAttribute attributes[4]{};
        attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
                         offsetof(render::gpu_vertex, x)};
        attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
                         offsetof(render::gpu_vertex, nx)};
        attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
                         offsetof(render::gpu_vertex, u)};
        attributes[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
                         offsetof(render::gpu_vertex, s)};
        SDL_GPUColorTargetDescription target{};
        target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        SDL_GPUGraphicsPipelineCreateInfo pipe{};
        pipe.vertex_shader = vertex;
        pipe.fragment_shader = fragment;
        pipe.vertex_input_state.vertex_buffer_descriptions = &buffer;
        pipe.vertex_input_state.num_vertex_buffers = 1;
        pipe.vertex_input_state.vertex_attributes = attributes;
        pipe.vertex_input_state.num_vertex_attributes = 4;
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
        pipe.target_info.depth_stencil_format = depth_format_;
        made.both = SDL_CreateGPUGraphicsPipeline(device_, &pipe);
        pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
        made.kept = SDL_CreateGPUGraphicsPipeline(device_, &pipe);
        pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
        made.mirrored = SDL_CreateGPUGraphicsPipeline(device_, &pipe);
    }
    if (vertex)
        SDL_ReleaseGPUShader(device_, vertex);
    if (fragment)
        SDL_ReleaseGPUShader(device_, fragment);
    if (!made.both || !made.kept || !made.mirrored)
        release_three(made);
    return made;
}

void sdl_gpu_surface::release_three(three_pipelines& three) const {
    for (auto* pipeline : {three.both, three.kept, three.mirrored})
        if (pipeline)
            SDL_ReleaseGPUGraphicsPipeline(device_, pipeline);
    three = {};
}

const sdl_gpu_surface::three_pipelines& sdl_gpu_surface::cutting(bool sunlit,
                                                                 bool patterned) const {
    const std::size_t which = (sunlit ? 1u : 0u) + (patterned ? 2u : 0u);
    auto& made = cutting_[which];
    if (std::exchange(cutting_tried_[which], true))
        return made;
    const std::uint32_t samplers = (sunlit ? sunlit_samplers : 1) + (patterned ? 2 : 0);
    if (sunlit)
        made = patterned
                   ? make_three(shaders::sunlit_patterned_vertex,
                                shaders::sunlit_patterned_cutout_fragment, samplers)
                   : make_three(shaders::sunlit_vertex, shaders::sunlit_cutout_fragment, samplers);
    else
        made = patterned
                   ? make_three(shaders::mesh_patterned_vertex,
                                shaders::mesh_patterned_cutout_fragment, samplers)
                   : make_three(shaders::mesh_vertex, shaders::mesh_cutout_fragment, samplers);
    return made;
}

SDL_GPUGraphicsPipeline* sdl_gpu_surface::cutting_shadow(bool lamps) const {
    if (!std::exchange(cutting_shadow_tried_, true)) {
        auto* vertex =
            make_shader(device_, shaders::shadow_cutout_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
        auto* fragment = make_shader(device_, shaders::shadow_cutout_fragment,
                                     SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
        if (vertex && fragment) {
            SDL_GPUVertexBufferDescription buffer{};
            buffer.slot = 0;
            buffer.pitch = sizeof(render::gpu_vertex);
            buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
            SDL_GPUVertexAttribute attributes[2]{};
            attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
                             offsetof(render::gpu_vertex, x)};
            attributes[1] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
                             offsetof(render::gpu_vertex, u)};
            SDL_GPUGraphicsPipelineCreateInfo pipe{};
            pipe.vertex_shader = vertex;
            pipe.fragment_shader = fragment;
            pipe.vertex_input_state.vertex_buffer_descriptions = &buffer;
            pipe.vertex_input_state.num_vertex_buffers = 1;
            pipe.vertex_input_state.vertex_attributes = attributes;
            pipe.vertex_input_state.num_vertex_attributes = 2;
            pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pipe.depth_stencil_state.enable_depth_test = true;
            pipe.depth_stencil_state.enable_depth_write = true;
            pipe.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;
            pipe.target_info.has_depth_stencil_target = true;
            pipe.target_info.depth_stencil_format = shadow_format_;
            cutting_shadow_ = SDL_CreateGPUGraphicsPipeline(device_, &pipe);
            // (As the solid meshes' in a lamp's map: see `make_sunlit`.)
            pipe.rasterizer_state.enable_depth_clip = true;
            cutting_lamp_shadow_ = SDL_CreateGPUGraphicsPipeline(device_, &pipe);
        }
        if (vertex)
            SDL_ReleaseGPUShader(device_, vertex);
        if (fragment)
            SDL_ReleaseGPUShader(device_, fragment);
    }
    return lamps ? cutting_lamp_shadow_ : cutting_shadow_;
}

void sdl_gpu_surface::release_cutting() const {
    for (auto& three : cutting_)
        release_three(three);
    for (auto** pipeline : {&cutting_shadow_, &cutting_lamp_shadow_}) {
        if (*pipeline)
            SDL_ReleaseGPUGraphicsPipeline(device_, *pipeline);
        *pipeline = nullptr;
    }
}

core::result<void> sdl_gpu_surface::make_patterned() {
    if (!patterned_tried_) {
        patterned_tried_ = true;
        patterned_ =
            make_three(shaders::mesh_patterned_vertex, shaders::mesh_patterned_fragment, 3);
        patterned_ball_ =
            make_three(shaders::ball_patterned_vertex, shaders::ball_patterned_fragment, 3);
        SDL_GPUSamplerCreateInfo sampler{};
        sampler.min_filter = SDL_GPU_FILTER_LINEAR;
        sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
        sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        sampler.max_lod = 16;
        sampler.enable_anisotropy = true;
        sampler.max_anisotropy = 4;
        for (auto* mode :
             {&sampler.address_mode_u, &sampler.address_mode_v, &sampler.address_mode_w})
            *mode = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        pattern_sampler_ = SDL_CreateGPUSampler(device_, &sampler);
        for (auto* mode :
             {&sampler.address_mode_u, &sampler.address_mode_v, &sampler.address_mode_w})
            *mode = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        mark_sampler_ = SDL_CreateGPUSampler(device_, &sampler);
        if (!patterned_.both || !patterned_ball_.both || !pattern_sampler_ || !mark_sampler_)
            release_patterned();
    }
    if (!patterned_.both)
        return core::fail(errc::unsupported, "gpu: the device cannot draw patterns on models");
    return {};
}

void sdl_gpu_surface::release_patterned() {
    release_three(patterned_);
    release_three(patterned_ball_);
    release_three(patterned_sunlit_);
    release_three(patterned_sharp_);
    for (auto** sampler : {&pattern_sampler_, &mark_sampler_}) {
        if (*sampler)
            SDL_ReleaseGPUSampler(device_, *sampler);
        *sampler = nullptr;
    }
}

core::result<int> sdl_gpu_surface::upload_pattern(const render::pattern& laid) {
    if (lost())
        return core::fail(errc::io, "gpu: the device is lost");
    if (laid.levels.empty() || laid.width() <= 0 || laid.height() <= 0)
        return core::fail(errc::invalid, "gpu: a pattern must have a picture");
    if (auto made = make_patterned(); !made)
        return std::unexpected(made.error());
    if (no_round_ == none_yet) {
        // (The shaders have a round pattern too: one that changes nothing.)
        no_round_ = being_made;
        render::pattern plain;
        plain.round = true;
        content::image grey;
        grey.width = 1, grey.height = 6;
        grey.format = content::pixel_format::indexed8;
        grey.pixels.assign(6, render::middle_grey);
        plain.levels.push_back(std::move(grey));
        auto kept = upload_pattern(plain);
        no_round_ = kept ? *kept : none_yet;
        if (!kept)
            return kept;
    }
    const std::uint32_t faces = laid.round ? 6 : 1;
    const bool grey = laid.levels.front().format == content::pixel_format::indexed8;
    const std::uint32_t channels = grey ? 1 : 4;
    SDL_GPUTextureCreateInfo info{};
    info.type = laid.round ? SDL_GPU_TEXTURETYPE_CUBE : SDL_GPU_TEXTURETYPE_2D;
    info.format = grey ? SDL_GPU_TEXTUREFORMAT_R8_UNORM : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<std::uint32_t>(laid.width());
    info.height = static_cast<std::uint32_t>(laid.height());
    info.layer_count_or_depth = faces;
    info.num_levels = static_cast<std::uint32_t>(laid.levels.size());
    // (All its copies in one piece of memory, each square at a multiple of four bytes.)
    const auto padded = [](std::uint32_t n) { return (n + 3) & ~3u; };
    std::vector<std::uint8_t> bytes;
    std::vector<SDL_GPUTextureRegion> regions;
    std::vector<std::uint32_t> offsets;
    for (std::size_t level = 0; level < laid.levels.size(); ++level) {
        const auto& image = laid.levels[level];
        const auto w = static_cast<std::uint32_t>(image.width);
        const auto h = static_cast<std::uint32_t>(image.height) / faces;
        const std::uint32_t size = w * h * channels;
        if (image.pixels.size() != std::size_t{size} * faces)
            return core::fail(errc::invalid, "gpu: a pattern's copy has too few pixels");
        for (std::uint32_t face = 0; face < faces; ++face) {
            SDL_GPUTextureRegion region{};
            region.mip_level = static_cast<std::uint32_t>(level);
            region.layer = face;
            region.w = w, region.h = h, region.d = 1;
            regions.push_back(region);
            offsets.push_back(static_cast<std::uint32_t>(bytes.size()));
            const auto from = image.pixels.begin() + static_cast<std::ptrdiff_t>(face * size);
            bytes.insert(bytes.end(), from, from + static_cast<std::ptrdiff_t>(size));
            bytes.resize(padded(static_cast<std::uint32_t>(bytes.size())));
        }
    }
    SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
    if (!texture)
        return std::unexpected(refused("a pattern"));
    if (auto done = upload(bytes.data(), static_cast<std::uint32_t>(bytes.size()),
                           [&](SDL_GPUCopyPass* copy, SDL_GPUTransferBuffer* transfer) {
                               for (std::size_t n = 0; n < regions.size(); ++n) {
                                   regions[n].texture = texture;
                                   SDL_GPUTextureTransferInfo from{};
                                   from.transfer_buffer = transfer;
                                   from.offset = offsets[n];
                                   SDL_UploadToGPUTexture(copy, &from, &regions[n], false);
                               }
                           });
        !done) {
        SDL_ReleaseGPUTexture(device_, texture);
        return std::unexpected(done.error());
    }
    patterns_[next_] = {texture, laid.round, laid.what};
    return next_++;
}

void sdl_gpu_surface::release_pattern(int laid) {
    if (!device_)
        return;
    if (const auto it = patterns_.find(laid); it != patterns_.end()) {
        SDL_ReleaseGPUTexture(device_, it->second.texture);
        patterns_.erase(it);
    }
}

sdl_gpu_surface::found_laid sdl_gpu_surface::laid_on(const render::gpu_draw& d) const {
    found_laid out;
    if (!d.laid.any() || !patterned_.both || no_round_ < 0)
        return out;
    const bool round = d.laid.lay != render::pattern_lay::faces;
    if (const auto at = patterns_.find(d.laid.pattern);
        at != patterns_.end() && at->second.round == round)
        out.pattern = &at->second;
    if (const auto at = patterns_.find(d.laid.mark); at != patterns_.end() && d.ball <= 0)
        out.mark = &at->second;
    return out;
}

void sdl_gpu_surface::bind_laid(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                                const render::gpu_draw& d, const found_laid& laid,
                                std::uint32_t samplers) const {
    if (laid.mark) {
        const SDL_GPUTextureSamplerBinding mark{laid.mark->texture, mark_sampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &mark, 1);
    }
    const bool round = laid.pattern && laid.pattern->round;
    const SDL_GPUTextureSamplerBinding pictures[2] = {
        {laid.pattern && !round ? laid.pattern->texture : white_, pattern_sampler_},
        {round ? laid.pattern->texture : patterns_.at(no_round_).texture, pattern_sampler_}};
    SDL_BindGPUFragmentSamplers(pass, samplers, pictures, 2);
    laid_block block{};
    std::memcpy(block.seen_from, d.eye.data(), 3 * sizeof(float));
    block.pattern_kind = !laid.pattern ? 0
                         : laid.pattern->what == render::pattern::kind::detail ? 1
                                                                               : 2;
    block.pattern_lay = static_cast<std::int32_t>(d.laid.lay);
    block.marked = laid.mark ? 1 : 0;
    block.strength = d.laid.strength;
    block.mark_share = d.laid.mark_share;
    block.lowest = d.laid.lowest;
    SDL_PushGPUFragmentUniformData(cmd, 1, &block, sizeof block);
}

void sdl_gpu_surface::make_sunlit() const {
    sunlit_tried_ = true;
    for (const auto format : {SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D16_UNORM})
        if (SDL_GPUTextureSupportsFormat(device_, format, SDL_GPU_TEXTURETYPE_2D,
                                         SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
                                             SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
            shadow_format_ = format;
            break;
        }
    if (shadow_format_ == SDL_GPU_TEXTUREFORMAT_INVALID)
        return;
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
    pipe.target_info.has_depth_stencil_target = true;
    const auto made = [&](SDL_GPUShader* vertex, SDL_GPUShader* fragment) {
        pipe.vertex_shader = vertex;
        pipe.fragment_shader = fragment;
        return vertex && fragment ? SDL_CreateGPUGraphicsPipeline(device_, &pipe) : nullptr;
    };
    const auto release = [&](SDL_GPUShader* vertex, SDL_GPUShader* fragment) {
        if (vertex)
            SDL_ReleaseGPUShader(device_, vertex);
        if (fragment)
            SDL_ReleaseGPUShader(device_, fragment);
    };
    // (The maps are depth alone.)
    auto* vertex =
        make_shader(device_, shaders::shadow_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    auto* fragment =
        make_shader(device_, shaders::shadow_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    pipe.target_info.depth_stencil_format = shadow_format_;
    shadow_ = made(vertex, fragment);
    // (What is nearer to a lamp than its map begins is cut off, and not pressed onto the map.)
    pipe.rasterizer_state.enable_depth_clip = true;
    lamp_shadow_ = made(vertex, fragment);
    pipe.rasterizer_state.enable_depth_clip = false;
    release(vertex, fragment);
    vertex = make_shader(device_, shaders::sunlit_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    fragment = make_shader(device_, shaders::sunlit_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT,
                           1 + render::sun_maps + render::lamp_maps, 1);
    pipe.target_info.depth_stencil_format = depth_format_;
    pipe.target_info.color_target_descriptions = &target;
    pipe.target_info.num_color_targets = 1;
    sunlit_ = made(vertex, fragment);
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    sunlit_kept_ = made(vertex, fragment);
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
    sunlit_mirrored_ = made(vertex, fragment);
    release(vertex, fragment);
    SDL_GPUSamplerCreateInfo sampler{};
    sampler.min_filter = SDL_GPU_FILTER_NEAREST;
    sampler.mag_filter = SDL_GPU_FILTER_NEAREST;
    sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    shadow_sampler_ = SDL_CreateGPUSampler(device_, &sampler);
    if (!shadow_ || !lamp_shadow_ || !sunlit_ || !sunlit_kept_ || !sunlit_mirrored_ || !shadow_sampler_) {
        std::fprintf(stderr, "graphics: the gpu cannot draw shadows (%s); the sun lights without "
                             "them\n",
                     SDL_GetError());
        release_sunlit();
    }
}

void sdl_gpu_surface::release_sunlit() const {
    for (auto** pipeline : {&sunlit_, &sunlit_kept_, &sunlit_mirrored_, &shadow_, &lamp_shadow_}) {
        if (*pipeline)
            SDL_ReleaseGPUGraphicsPipeline(device_, *pipeline);
        *pipeline = nullptr;
    }
    if (shadow_sampler_)
        SDL_ReleaseGPUSampler(device_, shadow_sampler_);
    shadow_sampler_ = nullptr;
    release_three(sharp_sunlit_);
    drop_shadow_maps(shadow_maps_);
    drop_shadow_maps(lamp_maps_);
    shadow_size_ = 0;
    shadows_of_ = 0;
    shadows_in_ = nullptr;
}

void sdl_gpu_surface::refuse_shadow_maps(int size) {
    shadow_size_refused_ = size;
    lamp_maps_refused_ = render::lamp_map_size >= size;
    drop_shadow_maps(shadow_maps_);
    if (lamp_maps_refused_)
        drop_shadow_maps(lamp_maps_);
    shadow_size_ = 0;
    shadows_of_ = 0;
}

void sdl_gpu_surface::drop_shadow_maps(std::span<SDL_GPUTexture*> maps) const {
    for (auto*& map : maps) {
        if (map)
            SDL_ReleaseGPUTexture(device_, map);
        map = nullptr;
    }
}

bool sdl_gpu_surface::make_shadow_maps(std::span<SDL_GPUTexture*> maps, int size) const {
    drop_shadow_maps(maps);
    for (auto*& map : maps)
        map = make_texture(device_, shadow_format_,
                           SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
                               SDL_GPU_TEXTUREUSAGE_SAMPLER,
                           size, size);
    if (std::ranges::all_of(maps, [](auto* m) { return m != nullptr; }))
        return true;
    std::fprintf(stderr,
                 "graphics: the gpu cannot make shadow maps of %d by %d pixels (%s); ships are "
                 "lit without %s\n",
                 size, size, SDL_GetError(),
                 maps.data() == lamp_maps_ ? "the shadows of lamps" : "shadows");
    drop_shadow_maps(maps);
    return false;
}

bool sdl_gpu_surface::have_lamp_maps() const {
    if (!lamp_maps_refused_ && !lamp_maps_[0])
        lamp_maps_refused_ = !make_shadow_maps(lamp_maps_, render::lamp_map_size);
    return !lamp_maps_refused_;
}

bool sdl_gpu_surface::size_shadow_maps(int size) const {
    if (size >= shadow_size_refused_)
        return false;
    if (shadow_size_ == size)
        return true;
    shadow_size_ = 0;
    if (make_shadow_maps(shadow_maps_, size)) {
        shadow_size_ = size;
        return true;
    }
    shadow_size_refused_ = size;
    return false;
}

void sdl_gpu_surface::ready_shadows(std::span<const render::gpu_draw> draws) const {
    const auto lit = std::ranges::find_if(
        draws, [](const render::gpu_draw& d) { return d.sun != nullptr; });
    if (lit == draws.end())
        return;
    if (!sunlit_tried_)
        make_sunlit();
    const auto& sun = *lit->sun;
    if (!shadow_ || sun.casters.empty())
        return;
    if (sun.sun_shadows)
        size_shadow_maps(sun.map_size);
    if (sun.lamp_shadows > 0)
        have_lamp_maps();
}

void sdl_gpu_surface::record_shadows(SDL_GPUCommandBuffer* cmd,
                                     std::span<const render::gpu_draw> draws) const {
    const auto lit = std::ranges::find_if(
        draws, [](const render::gpu_draw& d) { return d.sun != nullptr; });
    if (lit == draws.end())
        return;
    ready_shadows(draws);
    if (!shadow_)
        return;
    const auto& sun = *lit->sun;
    // (Drawn once a picture: also where each sample of it has a command buffer of its own.)
    if (shadows_of_ == sun.number && (!shadows_in_ || shadows_in_ == cmd))
        return;
    shadows_of_ = 0;
    shadows_none_ =
        sun.casters.empty() || !sun.sun_shadows || !size_shadow_maps(sun.map_size);
    lamp_shadows_none_ = sun.casters.empty() || sun.lamp_shadows <= 0 || !have_lamp_maps();
    // (The sun's maps, then the lamps'.)
    for (int n = 0; n < render::sun_maps + render::lamp_maps; ++n) {
        const int of_lamp = n - render::sun_maps;
        if (of_lamp < 0 ? shadows_none_ || sun.map_of[static_cast<std::size_t>(n)] != n
                        : lamp_shadows_none_ || of_lamp >= sun.lamp_shadows)
            continue;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = of_lamp < 0 ? shadow_maps_[n] : lamp_maps_[of_lamp];
        depth.clear_depth = 0.0f;
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &depth);
        if (!pass)
            return;
        ++shadow_work_.maps;
        auto* const solid = of_lamp < 0 ? shadow_ : lamp_shadow_;
        SDL_GPUGraphicsPipeline* bound = nullptr;
        for (const auto& caster : sun.casters) {
            const auto mesh = meshes_.find(caster.mesh);
            if (mesh == meshes_.end() || !(caster.maps >> n & 1u))
                continue;
            auto* wanted = solid;
            if (const auto picture = textures_.find(caster.texture);
                caster.cutoff > 0 && picture != textures_.end())
                if (auto* const cut = cutting_shadow(of_lamp >= 0)) {
                    wanted = cut;
                    const SDL_GPUTextureSamplerBinding on{picture->second, sampler_};
                    SDL_BindGPUFragmentSamplers(pass, 0, &on, 1);
                    const float limit[4]{caster.alpha, caster.cutoff, 0, 0};
                    SDL_PushGPUFragmentUniformData(cmd, 0, limit, sizeof limit);
                }
            if (wanted != bound)
                SDL_BindGPUGraphicsPipeline(pass, bound = wanted);
            const auto& to_map = of_lamp < 0
                                     ? caster.in_map[static_cast<std::size_t>(n)]
                                     : caster.in_lamp_map[static_cast<std::size_t>(of_lamp)];
            SDL_PushGPUVertexUniformData(cmd, 0, to_map.data(), sizeof to_map);
            SDL_GPUBufferBinding points{mesh->second.points, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &points, 1);
            SDL_GPUBufferBinding indices{mesh->second.indices, 0};
            SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_DrawGPUIndexedPrimitives(pass, mesh->second.index_count, 1, 0, 0, 0);
            ++shadow_work_.casters;
        }
        SDL_EndGPURenderPass(pass);
    }
    shadows_of_ = sun.number;
    shadows_in_ = cmd;
}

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
    // (And two that leave out the faces turned away: see `gpu_draw::cull`.)
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    s->pipeline_kept_ = SDL_CreateGPUGraphicsPipeline(s->device_, &pipe);
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
    s->pipeline_mirrored_ = SDL_CreateGPUGraphicsPipeline(s->device_, &pipe);
    SDL_ReleaseGPUShader(s->device_, vertex);
    SDL_ReleaseGPUShader(s->device_, fragment);
    // (The same three for a ball painted from a picture, which needs only its points' places.)
    vertex = make_shader(s->device_, shaders::ball_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    fragment = make_shader(s->device_, shaders::ball_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    if (vertex && fragment) {
        pipe.vertex_shader = vertex;
        pipe.fragment_shader = fragment;
        pipe.vertex_input_state.num_vertex_attributes = 1;
        s->ball_mirrored_ = SDL_CreateGPUGraphicsPipeline(s->device_, &pipe);
        pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        s->ball_kept_ = SDL_CreateGPUGraphicsPipeline(s->device_, &pipe);
        pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        s->ball_ = SDL_CreateGPUGraphicsPipeline(s->device_, &pipe);
    }
    if (vertex)
        SDL_ReleaseGPUShader(s->device_, vertex);
    if (fragment)
        SDL_ReleaseGPUShader(s->device_, fragment);
    if (!s->pipeline_ || !s->pipeline_kept_ || !s->pipeline_mirrored_ || !s->ball_ ||
        !s->ball_kept_ || !s->ball_mirrored_)
        return std::unexpected(s->device_failed("the mesh pipelines"));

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
    white.pixels = {0, 0, 0, 0};
    auto nothing = s->upload_texture(white);
    if (!nothing)
        return std::unexpected(nothing.error());
    s->black_ = s->textures_[*nothing];
    s->textures_.erase(*nothing);
    return s;
}

sdl_gpu_surface::~sdl_gpu_surface() {
    shut_down();
}

void sdl_gpu_surface::shut_down() {
    lost_ = true;
    if (!device_)
        return;
    SDL_WaitForGPUIdle(device_);
    for (auto& [id, m] : meshes_) {
        SDL_ReleaseGPUBuffer(device_, m.points);
        SDL_ReleaseGPUBuffer(device_, m.indices);
    }
    for (auto& [id, t] : textures_)
        SDL_ReleaseGPUTexture(device_, t);
    for (auto& [id, p] : patterns_)
        SDL_ReleaseGPUTexture(device_, p.texture);
    patterns_.clear();
    no_round_ = none_yet;
    release_patterned();
    release_cutting();
    release_layer();
    release_sunlit();
    samples_.reset();
    if (samples_back_)
        SDL_ReleaseGPUTransferBuffer(device_, samples_back_);
    samples_back_ = nullptr;
    samples_back_size_ = 0;
    if (moved_)
        SDL_ReleaseGPUTransferBuffer(device_, moved_);
    moved_ = nullptr;
    moved_size_ = 0;
    if (white_)
        SDL_ReleaseGPUTexture(device_, white_);
    if (black_)
        SDL_ReleaseGPUTexture(device_, black_);
    if (sampler_)
        SDL_ReleaseGPUSampler(device_, sampler_);
    for (auto* pipeline :
         {pipeline_, pipeline_kept_, pipeline_mirrored_, ball_, ball_kept_, ball_mirrored_})
        if (pipeline)
            SDL_ReleaseGPUGraphicsPipeline(device_, pipeline);
    SDL_DestroyGPUDevice(device_);
    meshes_.clear();
    textures_.clear();
    white_ = nullptr;
    black_ = nullptr;
    sampler_ = nullptr;
    pipeline_ = pipeline_kept_ = pipeline_mirrored_ = nullptr;
    ball_ = ball_kept_ = ball_mirrored_ = nullptr;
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

core::result<void> sdl_gpu_surface::upload(const void* data, std::uint32_t size,
                                           SDL_GPUBuffer* buffer, SDL_GPUTexture* texture,
                                           std::uint32_t w, std::uint32_t h) {
    return upload(data, size, [&](SDL_GPUCopyPass* copy, SDL_GPUTransferBuffer* transfer) {
        if (texture) {
            SDL_GPUTextureTransferInfo from{};
            from.transfer_buffer = transfer;
            SDL_GPUTextureRegion region{};
            region.texture = texture;
            region.w = w;
            region.h = h;
            region.d = 1;
            SDL_UploadToGPUTexture(copy, &from, &region, false);
        } else {
            SDL_GPUTransferBufferLocation from{};
            from.transfer_buffer = transfer;
            SDL_GPUBufferRegion region{};
            region.buffer = buffer;
            region.size = size;
            SDL_UploadToGPUBuffer(copy, &from, &region, false);
        }
    });
}

core::result<void> sdl_gpu_surface::upload(
    const void* data, std::uint32_t size,
    const std::function<void(SDL_GPUCopyPass*, SDL_GPUTransferBuffer*)>& record) {
    if (lost())
        return core::fail(errc::io, "gpu: the device is lost");
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = size;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &info);
    if (!transfer)
        return std::unexpected(refused("a transfer buffer"));
    void* to = SDL_MapGPUTransferBuffer(device_, transfer, false);
    if (!to) {
        SDL_ReleaseGPUTransferBuffer(device_, transfer);
        return std::unexpected(refused("mapping a transfer buffer"));
    }
    std::memcpy(to, data, size);
    SDL_UnmapGPUTransferBuffer(device_, transfer);
    core::count_uploaded(size);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd) {
        SDL_ReleaseGPUTransferBuffer(device_, transfer);
        return std::unexpected(device_failed("a command buffer"));
    }
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        SDL_CancelGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(device_, transfer);
        return std::unexpected(refused("a copy pass"));
    }
    record(copy, transfer);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    const bool done = fence && SDL_WaitForGPUFences(device_, true, &fence, 1);
    if (fence)
        SDL_ReleaseGPUFence(device_, fence);
    SDL_ReleaseGPUTransferBuffer(device_, transfer);
    if (!done)
        return std::unexpected(device_failed("an upload"));
    return {};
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
    m.size = static_cast<std::uint32_t>(points.size_bytes());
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
    meshes_[next_] = m;
    return next_++;
}

core::result<void> sdl_gpu_surface::update_meshes(std::span<const render::mesh_update> meshes) {
    if (lost())
        return core::fail(errc::io, "gpu: the device is lost");
    std::uint64_t size = 0;
    for (const auto& one : meshes) {
        const auto at = meshes_.find(one.mesh);
        if (at == meshes_.end() || at->second.size != one.points.size_bytes())
            return core::fail(errc::invalid, "gpu: new points are as many as the mesh has");
        size += one.points.size_bytes();
    }
    if (size == 0)
        return {};
    if (size > (1u << 30))
        return core::fail(errc::invalid, "gpu: more new points than are sent at once");
    if (!moved_ || moved_size_ < size) {
        if (moved_)
            SDL_ReleaseGPUTransferBuffer(device_, moved_);
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = static_cast<std::uint32_t>(size + size / 2);
        moved_ = SDL_CreateGPUTransferBuffer(device_, &info);
        moved_size_ = moved_ ? info.size : 0;
        if (!moved_)
            return std::unexpected(refused("a transfer buffer"));
    }
    // (Cycled: a picture still being drawn keeps the points it was given, and nothing is waited
    // for.)
    auto* const to = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device_, moved_, true));
    if (!to)
        return std::unexpected(refused("mapping a transfer buffer"));
    std::size_t at = 0;
    for (const auto& one : meshes) {
        std::memcpy(to + at, one.points.data(), one.points.size_bytes());
        at += one.points.size_bytes();
    }
    SDL_UnmapGPUTransferBuffer(device_, moved_);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd)
        return std::unexpected(device_failed("a command buffer"));
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        SDL_CancelGPUCommandBuffer(cmd);
        return std::unexpected(refused("a copy pass"));
    }
    std::uint32_t from = 0;
    for (const auto& one : meshes) {
        const auto& mesh = meshes_.at(one.mesh);
        SDL_GPUTransferBufferLocation location{};
        location.transfer_buffer = moved_;
        location.offset = from;
        SDL_GPUBufferRegion region{};
        region.buffer = mesh.points;
        region.size = mesh.size;
        SDL_UploadToGPUBuffer(copy, &location, &region, true);
        from += mesh.size;
    }
    SDL_EndGPUCopyPass(copy);
    if (!SDL_SubmitGPUCommandBuffer(cmd))
        return std::unexpected(device_failed("sending new points"));
    core::count_uploaded(size);
    return {};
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
    settle_targets(device_, {colour_});
    layer_w_ = width;
    layer_h_ = height;
    return {};
}

void sdl_gpu_surface::record_draws(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, int width,
                                   int height, const render::rect& scissor,
                                   std::span<const render::gpu_draw> draws) const {
    SDL_GPUGraphicsPipeline* bound = nullptr;
    SDL_Rect cut{std::max(0, scissor.x), std::max(0, scissor.y), 0, 0};
    cut.w = std::max(0, std::min(scissor.x + scissor.w, width) - cut.x);
    cut.h = std::max(0, std::min(scissor.y + scissor.h, height) - cut.y);
    SDL_SetGPUScissor(pass, &cut);
    for (const auto& d : draws) {
        const auto mesh = meshes_.find(d.mesh);
        if (mesh == meshes_.end() || cut.w == 0 || cut.h == 0)
            continue;
        const bool ball = d.ball > 0;
        auto* wanted = d.cull > 0   ? (ball ? ball_kept_ : pipeline_kept_)
                             : d.cull < 0 ? (ball ? ball_mirrored_ : pipeline_mirrored_)
                                          : (ball ? ball_ : pipeline_);
        // (A face in the sun is drawn with the shadow maps where they hold that sun's.)
        const bool sunlit = !ball && d.sun && sunlit_ && shadows_of_ == d.sun->number &&
                            (!shadows_in_ || shadows_in_ == cmd);
        if (sunlit)
            wanted = d.cull > 0 ? sunlit_kept_ : d.cull < 0 ? sunlit_mirrored_ : sunlit_;
        const bool sharp =
            sunlit && d.sun->soft <= 0 && (lamp_shadows_none_ || d.sun->lamp_shadows <= 0);
        // (What has a pattern or a marking has shaders of its own; all else is drawn as ever.)
        auto laid = laid_on(d);
        if (laid.any() && sunlit && !std::exchange(patterned_sunlit_tried_, true))
            patterned_sunlit_ = make_three(shaders::sunlit_patterned_vertex,
                                           shaders::sunlit_patterned_fragment,
                                           sunlit_samplers + 2);
        if (sharp && !std::exchange(laid.any() ? patterned_sharp_tried_ : sharp_tried_, true))
            (laid.any() ? patterned_sharp_ : sharp_sunlit_) =
                laid.any()
                    ? make_three(shaders::sunlit_patterned_vertex,
                                 shaders::sunlit_patterned_sharp_fragment, sunlit_samplers + 2)
                    : make_three(shaders::sunlit_vertex, shaders::sunlit_sharp_fragment,
                                 sunlit_samplers);
        if (sharp && !laid.any() && sharp_sunlit_.both)
            wanted = sharp_sunlit_.of(d.cull);
        if (laid.any()) {
            const auto& three = sharp && patterned_sharp_.both ? patterned_sharp_
                                : sunlit                       ? patterned_sunlit_
                                : ball                         ? patterned_ball_
                                                               : patterned_;
            if (three.both)
                wanted = three.of(d.cull);
            else
                laid = {};
        }
        if (d.cutoff > 0 && !ball)
            if (const auto& three = cutting(sunlit, laid.any()); three.both)
                wanted = three.of(d.cull);
        if (wanted != bound)
            SDL_BindGPUGraphicsPipeline(pass, bound = wanted);
        const auto texture = textures_.find(d.texture);
        SDL_GPUBufferBinding points{mesh->second.points, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &points, 1);
        SDL_GPUBufferBinding indices{mesh->second.indices, 0};
        SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_GPUTextureSamplerBinding picture{texture == textures_.end() ? white_ : texture->second,
                                             sampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &picture, 1);
        // (Light of its own takes the place of a part of what falls on it.)
        const float own = d.steps > 0 ? 0.0f : std::clamp(d.own_light, 0.0f, 1.0f);
        const float fallen = 1 - own;
        if (sunlit) {
            sunlit_block block{};
            std::memcpy(block.clip, d.clip.data(), sizeof block.clip);
            std::memcpy(block.light, d.light.data(), sizeof block.light);
            std::memcpy(block.raised, d.eye.data(), 3 * sizeof(float));
            block.raised[3] = d.raise;
            std::memcpy(block.in_map, d.in_map.data(), sizeof block.in_map);
            std::memcpy(block.offset, d.sun_offset.data(), sizeof d.sun_offset);
            SDL_PushGPUVertexUniformData(cmd, 0, &block, sizeof block);
            SDL_GPUTextureSamplerBinding maps[render::sun_maps + render::lamp_maps];
            for (int n = 0; n < render::sun_maps; ++n)
                maps[n] = {shadows_none_ ? black_
                                         : shadow_maps_[d.sun->map_of[static_cast<std::size_t>(n)]],
                           shadow_sampler_};
            for (int n = 0; n < render::lamp_maps; ++n)
                maps[render::sun_maps + n] = {lamp_shadows_none_ ? black_ : lamp_maps_[n],
                                              shadow_sampler_};
            SDL_BindGPUFragmentSamplers(pass, 1, maps, render::sun_maps + render::lamp_maps);
            sunlit_paint_block paint{};
            std::memcpy(paint.colour, d.colour.data(), sizeof paint.colour);
            std::memcpy(paint.run, d.run.data(), sizeof paint.run);
            paint.steps = std::clamp(d.steps, 0, 8);
            paint.smooth = d.smooth ? 1 : 0;
            paint.cutoff = d.cutoff;
            paint.ambient = own + d.light[3] * fallen;
            paint.diffuse = d.sun->diffuse * fallen;
            paint.turned = d.sun->turned;
            paint.share = d.sun_share;
            std::memcpy(paint.bias, d.sun->bias.data(), sizeof d.sun->bias);
            paint.soft = d.sun->soft;
            paint.fill = d.sun->fill;
            std::memcpy(paint.eye, d.eye.data(), 3 * sizeof(float));
            paint.eye[3] = std::clamp(d.shine, 0.0f, 1.0f);
            std::memcpy(paint.light_way, d.light.data(), 3 * sizeof(float));
            paint.light_way[3] = d.sun->from_eye * fallen;
            paint.glints[0] = d.sun->sun_glint;
            paint.glints[1] = d.sun->lamp_glint;
            for (std::size_t n = 0; n < render::lamp_maps; ++n) {
                const bool thrown = d.lamps && !lamp_shadows_none_ &&
                                    static_cast<int>(n) < d.sun->lamp_shadows;
                paint.thrown[n] = thrown ? static_cast<float>(d.lamps->thrown[n]) : -1.0f;
                paint.thrown[2 + n] = d.sun->lamp_dark[n];
                paint.lamp_texel[n] = d.sun->lamp_texel[n];
                if (thrown)
                    std::memcpy(paint.to_lamp_map[n], d.lamps->to_map[n].data(),
                                sizeof paint.to_lamp_map[n]);
            }
            if (d.lamps) {
                paint.lamps = std::clamp(d.lamps->count, 0, render::lamps_a_body);
                std::memcpy(paint.lamp_at, d.lamps->at_reach.data(), sizeof paint.lamp_at);
                std::memcpy(paint.lamp_colour, d.lamps->colour_strength.data(),
                            sizeof paint.lamp_colour);
                for (auto& lamp : paint.lamp_colour)
                    lamp[3] *= fallen;
                std::memcpy(paint.lamp_facing, d.lamps->facing_cone.data(),
                            sizeof paint.lamp_facing);
            }
            SDL_PushGPUFragmentUniformData(cmd, 0, &paint, sizeof paint);
            if (laid.any())
                bind_laid(cmd, pass, d, laid, sunlit_samplers);
            SDL_DrawGPUIndexedPrimitives(pass, mesh->second.index_count, 1, 0, 0, 0);
            continue;
        }
        draw_block block{};
        std::memcpy(block.clip, d.clip.data(), sizeof block.clip);
        std::memcpy(block.light, d.light.data(), sizeof block.light);
        std::memcpy(block.raised, d.eye.data(), 3 * sizeof(float));
        block.raised[3] = d.raise;
        // (A face of the sun's where there are no shadow maps: lit by the same way, without them.)
        if (!ball && d.sun) {
            const float along = d.steps > 0 ? d.sun->turned : d.sun->diffuse * d.sun_share;
            for (int k = 0; k < 3; ++k)
                block.light[k] *= along;
        }
        if (!ball && own > 0) {
            for (float& part : block.light)
                part *= fallen;
            block.light[3] += own;
        }
        SDL_PushGPUVertexUniformData(cmd, 0, &block, sizeof block);
        if (ball) {
            ball_block look{};
            std::memcpy(look.light, d.light.data(), sizeof look.light);
            look.side = d.ball;
            look.in_colour = d.ball_in_colour ? 1 : 0;
            look.night = d.ball_night;
            SDL_PushGPUFragmentUniformData(cmd, 0, &look, sizeof look);
            if (laid.any())
                bind_laid(cmd, pass, d, laid, 1);
            SDL_DrawGPUIndexedPrimitives(pass, mesh->second.index_count, 1, 0, 0, 0);
            continue;
        }
        paint_block paint{};
        std::memcpy(paint.colour, d.colour.data(), sizeof paint.colour);
        std::memcpy(paint.run, d.run.data(), sizeof paint.run);
        paint.steps = std::clamp(d.steps, 0, 8);
        paint.smooth = d.smooth ? 1 : 0;
        paint.cutoff = d.cutoff;
        SDL_PushGPUFragmentUniformData(cmd, 0, &paint, sizeof paint);
        if (laid.any())
            bind_laid(cmd, pass, d, laid, 1);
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
    record_shadows(cmd, draws);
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
        shadows_dropped();
        return std::unexpected(refused("a render pass"));
    }
    record_draws(cmd, pass, width, height, scissor, draws);
    SDL_EndGPURenderPass(pass);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        SDL_CancelGPUCommandBuffer(cmd);
        shadows_dropped();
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
    fence ? shadows_submitted() : shadows_dropped();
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
    const auto instances = instances_of(rings_of(layer), particles_of(layer), panes_of(layer));
    if (!instances.empty()) {
        const auto size = static_cast<std::uint32_t>(instances.size());
        if (auto sized = samples_->size_instances(size); !sized)
            return sized;
        if (auto sent = upload(instances.data(), size, samples_->instances()); !sent)
            return sent;
    }
    if (auto made = samples_->ready(layer, true); !made)
        return made;
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd)
        return std::unexpected(device_failed("a command buffer"));
    if (auto recorded = samples_->record(cmd, layer); !recorded) {
        SDL_CancelGPUCommandBuffer(cmd);
        shadows_dropped();
        return recorded;
    }
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        SDL_CancelGPUCommandBuffer(cmd);
        shadows_dropped();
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
    fence ? shadows_submitted() : shadows_dropped();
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
    render::shadow_work shadows_drawn() const override { return gpu_->shadows_drawn(); }
    void refuse_shadow_maps(int size) override { gpu_->refuse_shadow_maps(size); }
    core::result<int> upload_mesh(std::span<const render::gpu_vertex> points,
                                  std::span<const std::uint32_t> indices) override {
        return gpu_->upload_mesh(points, indices);
    }
    core::result<void> update_meshes(std::span<const render::mesh_update> meshes) override {
        return gpu_->update_meshes(meshes);
    }
    core::result<int> upload_texture(const content::image& rgba) override {
        return gpu_->upload_texture(rgba);
    }
    core::result<int> upload_pattern(const render::pattern& laid) override {
        return gpu_->upload_pattern(laid);
    }
    void release_pattern(int laid) override { gpu_->release_pattern(laid); }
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
