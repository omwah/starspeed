#include "platform/gpu_layer.h"

#include "platform/gpu_parts.h"
#include "platform/sdl_gpu.h"
#include "platform/shaders/shaders.h"
#include "render/panes.h"
#include "render/particles.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <utility>

namespace starspeed::platform {

using core::errc;

namespace {

core::error failed(const char* what) {
    return core::error{errc::io, std::string("gpu frames: ") + what + ": " + SDL_GetError()};
}

/// What glow.vert is given with a pass's glows.
struct glow_block {
    std::int32_t size[4]; ///< the layer's width and height
};
static_assert(sizeof(glow_block) == 16);

/// The format the samples are added up in: half floats hold every whole number up to 2048, and
/// `render::most_samples` samples of 255 come to less.
constexpr SDL_GPUTextureFormat sums_format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
static_assert(render::most_samples * 255 <= 2048);

/// The layers drawn without particles after which their pictures are let go of (some seconds).
constexpr int layers_kept = 600;

/// A pipeline drawing a glow's discs (glow.vert's squares, as instances) on a layer of
/// R8G8B8A8_UNORM: `colour` lays the lamp's colour over the layer's red, green and blue by the
/// disc's weight; otherwise only the layer's alpha is written (made opaque). Where `depth` is a
/// depth format, a disc is drawn only where the pass's depth is no nearer than the glow's.
SDL_GPUGraphicsPipeline* make_glow_pipeline(SDL_GPUDevice* device, SDL_GPUShader* vertex,
                                            SDL_GPUShader* fragment, bool colour,
                                            SDL_GPUTextureFormat depth) {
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
    SDL_GPUVertexAttribute attributes[5]{};
    attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_INT4, offsetof(glow_ring, ring)};
    attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(glow_ring, rgba)};
    attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_INT4, offsetof(glow_ring, sights)};
    attributes[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_INT4,
                     offsetof(glow_ring, sights) + 4 * sizeof(std::int32_t)};
    attributes[4] = {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, offsetof(glow_ring, depth)};
    pipe.vertex_input_state.vertex_buffer_descriptions = &buffer;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = attributes;
    pipe.vertex_input_state.num_vertex_attributes = 5;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.target_info.color_target_descriptions = &target;
    pipe.target_info.num_color_targets = 1;
    if (depth != SDL_GPU_TEXTUREFORMAT_INVALID) {
        pipe.depth_stencil_state.enable_depth_test = true;
        pipe.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
        pipe.target_info.has_depth_stencil_target = true;
        pipe.target_info.depth_stencil_format = depth;
    }
    return SDL_CreateGPUGraphicsPipeline(device, &pipe);
}

/// A pipeline drawing particles (particle.vert's boxes, as instances) on a target of
/// R8G8B8A8_UNORM, each colour, already times its coverage, over what is there; only where the
/// depths of their pass are no nearer. With `panes`, one drawing panes (pane.vert's triangles)
/// the same way.
SDL_GPUGraphicsPipeline* make_particle_pipeline(SDL_GPUDevice* device, SDL_GPUShader* vertex,
                                                SDL_GPUShader* fragment, SDL_GPUTextureFormat depth,
                                                bool panes) {
    SDL_GPUColorTargetDescription target{};
    target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    target.blend_state.enable_blend = true;
    target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    using instance = render::gpu_particle;
    SDL_GPUVertexBufferDescription buffer{};
    buffer.slot = 0;
    buffer.pitch = panes ? sizeof(render::gpu_pane) : sizeof(instance);
    buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
    SDL_GPUVertexAttribute attributes[5]{};
    static_assert(offsetof(instance, to) == offsetof(instance, from) + 2 * sizeof(float));
    attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(instance, from)};
    attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, offsetof(instance, radius)};
    attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, offsetof(instance, depth)};
    attributes[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(instance, rgba)};
    attributes[4] = {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT, offsetof(instance, shape)};
    if (panes) {
        for (std::uint32_t k = 0; k < 3; ++k)
            attributes[k] = {k, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
                             static_cast<std::uint32_t>(offsetof(render::gpu_pane, corners) +
                                                        k * 3 * sizeof(float))};
        attributes[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM,
                         offsetof(render::gpu_pane, rgba)};
    }
    SDL_GPUGraphicsPipelineCreateInfo pipe{};
    pipe.vertex_shader = vertex;
    pipe.fragment_shader = fragment;
    pipe.vertex_input_state.vertex_buffer_descriptions = &buffer;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = attributes;
    pipe.vertex_input_state.num_vertex_attributes = 5;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.target_info.color_target_descriptions = &target;
    pipe.target_info.num_color_targets = 1;
    if (depth != SDL_GPU_TEXTUREFORMAT_INVALID) {
        pipe.depth_stencil_state.enable_depth_test = true;
        pipe.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
        pipe.target_info.has_depth_stencil_target = true;
        pipe.target_info.depth_stencil_format = depth;
    }
    return SDL_CreateGPUGraphicsPipeline(device, &pipe);
}

/// A pipeline drawing every pixel of a target of `format` with `fragment`, added to what is there
/// where `adding`.
SDL_GPUGraphicsPipeline* make_filling_pipeline(SDL_GPUDevice* device, SDL_GPUShader* vertex,
                                               SDL_GPUShader* fragment, SDL_GPUTextureFormat format,
                                               bool adding) {
    SDL_GPUColorTargetDescription target{};
    target.format = format;
    if (adding) {
        target.blend_state.enable_blend = true;
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    }
    SDL_GPUGraphicsPipelineCreateInfo pipe{};
    pipe.vertex_shader = vertex;
    pipe.fragment_shader = fragment;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.target_info.color_target_descriptions = &target;
    pipe.target_info.num_color_targets = 1;
    return SDL_CreateGPUGraphicsPipeline(device, &pipe);
}

} // namespace

std::vector<glow_ring> rings_of(const render::mesh_layer& layer) {
    std::vector<glow_ring> rings;
    for (const auto& pass : layer.passes())
        for (const auto& g : pass.glows)
            for (std::size_t r = 0; r < render::glow_weight.size(); ++r) {
                const auto [radius, weight] = render::glow_disc(g.size, r, g.look);
                glow_ring ring{{g.x, g.y, radius, weight},
                               {g.colour[0], g.colour[1], g.colour[2], 255},
                               {},
                               g.depth};
                for (std::size_t k = 0; k < 4; ++k) {
                    ring.sights[k * 2] = g.own_sights ? g.sights[k][0] : g.x;
                    ring.sights[k * 2 + 1] = g.own_sights ? g.sights[k][1] : g.y;
                }
                rings.push_back(ring);
            }
    return rings;
}

std::vector<render::gpu_particle> particles_of(const render::mesh_layer& layer) {
    std::vector<render::gpu_particle> out;
    for (const auto& pass : layer.passes())
        out.insert(out.end(), pass.particles.begin(), pass.particles.end());
    return out;
}

std::vector<render::gpu_pane> panes_of(const render::mesh_layer& layer) {
    std::vector<render::gpu_pane> out;
    for (const auto& pass : layer.passes())
        out.insert(out.end(), pass.panes.begin(), pass.panes.end());
    return out;
}

std::vector<std::byte> instances_of(std::span<const glow_ring> rings,
                                    std::span<const render::gpu_particle> particles,
                                    std::span<const render::gpu_pane> panes) {
    std::vector<std::byte> out(rings.size_bytes() + particles.size_bytes() + panes.size_bytes());
    if (!rings.empty())
        std::memcpy(out.data(), rings.data(), rings.size_bytes());
    if (!particles.empty())
        std::memcpy(out.data() + rings.size_bytes(), particles.data(), particles.size_bytes());
    if (!panes.empty())
        std::memcpy(out.data() + rings.size_bytes() + particles.size_bytes(), panes.data(),
                    panes.size_bytes());
    return out;
}

core::result<std::unique_ptr<gpu_layer_drawer>>
gpu_layer_drawer::create(SDL_GPUDevice* device, const sdl_gpu_surface* meshes) {
    std::unique_ptr<gpu_layer_drawer> d(new gpu_layer_drawer);
    d->device_ = device;
    d->meshes_ = meshes;
    struct shader_set {
        SDL_GPUDevice* device;
        SDL_GPUShader* glow_v = nullptr;
        SDL_GPUShader* glow_f = nullptr;
        SDL_GPUShader* frame_v = nullptr;
        SDL_GPUShader* add_f = nullptr;
        SDL_GPUShader* average_f = nullptr;
        ~shader_set() {
            for (auto* s : {glow_v, glow_f, frame_v, add_f, average_f})
                if (s)
                    SDL_ReleaseGPUShader(device, s);
        }
    } s{device};
    s.glow_v = make_shader(device, shaders::glow_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 1, 1);
    s.glow_f = make_shader(device, shaders::glow_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
    if (!s.glow_v || !s.glow_f)
        return std::unexpected(failed("the frame shaders"));
    const auto depth = meshes ? meshes->depth_format() : SDL_GPU_TEXTUREFORMAT_INVALID;
    d->glow_colour_ = make_glow_pipeline(device, s.glow_v, s.glow_f, true, depth);
    d->glow_alpha_ = make_glow_pipeline(device, s.glow_v, s.glow_f, false, depth);
    if (!d->glow_colour_ || !d->glow_alpha_)
        return std::unexpected(failed("the frame pipelines"));
    // (What adds the samples of a layer up: a device that cannot has no layer of several drawn
    // here, and is not refused for it.)
    if (SDL_GPUTextureSupportsFormat(device, sums_format, SDL_GPU_TEXTURETYPE_2D,
                                     SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
                                         SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        s.frame_v = make_shader(device, shaders::frame_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
        s.add_f = make_shader(device, shaders::add_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
        s.average_f =
            make_shader(device, shaders::average_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
        if (s.frame_v && s.add_f && s.average_f) {
            d->add_ = make_filling_pipeline(device, s.frame_v, s.add_f, sums_format, true);
            d->mean_ = make_filling_pipeline(device, s.frame_v, s.average_f,
                                             SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, false);
        }
    }
    d->nearest_ = make_sampler(device, SDL_GPU_FILTER_NEAREST);
    if (!d->nearest_)
        return std::unexpected(failed("a sampler"));
    if (auto made = d->size_layer(1, 1); !made)
        return std::unexpected(made.error());
    return d;
}

gpu_layer_drawer::~gpu_layer_drawer() {
    for (auto* p : {glow_colour_, glow_alpha_, add_, mean_, particle_, pane_, lay_})
        if (p)
            SDL_ReleaseGPUGraphicsPipeline(device_, p);
    if (nearest_)
        SDL_ReleaseGPUSampler(device_, nearest_);
    for (auto* t : {layer_, depth_, colours_, sums_, average_, particles_, laid_})
        if (t)
            SDL_ReleaseGPUTexture(device_, t);
    if (instances_)
        SDL_ReleaseGPUBuffer(device_, instances_);
}

core::result<void> gpu_layer_drawer::size_instances(std::uint32_t bytes) {
    if (instances_ && instances_size_ >= bytes)
        return {};
    if (instances_)
        SDL_ReleaseGPUBuffer(device_, instances_);
    instances_ = nullptr;
    instances_size_ = 0;
    SDL_GPUBufferCreateInfo info{};
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = std::max<std::uint32_t>(bytes + bytes / 4, 16u << 10);
    instances_ = SDL_CreateGPUBuffer(device_, &info);
    if (!instances_)
        return std::unexpected(failed("the buffer of the glows, particles and panes"));
    instances_size_ = info.size;
    return {};
}

core::result<void> gpu_layer_drawer::size_layer(int width, int height) {
    if (width == layer_w_ && height == layer_h_ && layer_ && depth_ && colours_)
        return {};
    for (auto** t : {&layer_, &depth_, &colours_}) {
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
        depth_ = make_texture(device_, meshes_->depth_format(),
                              SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, width, height);
        colours_ = make_texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                SDL_GPU_TEXTUREUSAGE_SAMPLER, width, height);
    }
    if (!layer_ || (meshes_ && (!depth_ || !colours_)))
        return std::unexpected(failed("the layer's targets"));
    settle_targets(device_, {layer_});
    layer_w_ = width;
    layer_h_ = height;
    return {};
}

core::result<void> gpu_layer_drawer::size_sums(int width, int height) {
    if (width == sums_w_ && height == sums_h_ && sums_ && average_)
        return {};
    for (auto** t : {&sums_, &average_}) {
        if (*t)
            SDL_ReleaseGPUTexture(device_, *t);
        *t = nullptr;
    }
    sums_w_ = sums_h_ = 0;
    const auto usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    sums_ = make_texture(device_, sums_format, usage, width, height);
    average_ = make_texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, usage, width, height);
    if (!sums_ || !average_)
        return std::unexpected(failed("the samples' targets"));
    settle_targets(device_, {sums_, average_});
    sums_w_ = width;
    sums_h_ = height;
    return {};
}

void gpu_layer_drawer::release_particles() {
    for (auto** t : {&particles_, &laid_}) {
        if (*t)
            SDL_ReleaseGPUTexture(device_, *t);
        *t = nullptr;
    }
    particles_w_ = particles_h_ = 0;
}

bool gpu_layer_drawer::ready_particles(int width, int height, bool laid_here) {
    if (no_particles_)
        return false;
    if (!particle_) {
        auto* vertex =
            make_shader(device_, shaders::particle_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
        auto* fragment =
            make_shader(device_, shaders::particle_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
        if (vertex && fragment)
            particle_ =
                make_particle_pipeline(device_, vertex, fragment, meshes_->depth_format(), false);
        for (auto* shader : {vertex, fragment})
            if (shader)
                SDL_ReleaseGPUShader(device_, shader);
        // (Not asked for again: a picture without them is better than none.)
        no_particles_ = !particle_;
        if (no_particles_)
            return false;
    }
    if (width != particles_w_ || height != particles_h_ || !particles_) {
        release_particles();
        particles_ = make_texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                  SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
                                  width, height);
        if (!particles_)
            return false;
        settle_targets(device_, {particles_});
        particles_w_ = width;
        particles_h_ = height;
    }
    if (!laid_here)
        return true;
    if (!lay_) {
        auto* vertex = make_shader(device_, shaders::frame_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
        auto* fragment =
            make_shader(device_, shaders::lay_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1);
        if (vertex && fragment)
            lay_ = make_filling_pipeline(device_, vertex, fragment,
                                         SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, false);
        for (auto* shader : {vertex, fragment})
            if (shader)
                SDL_ReleaseGPUShader(device_, shader);
    }
    if (!laid_) {
        laid_ = make_texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                             SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, particles_w_, particles_h_);
        settle_targets(device_, {laid_});
    }
    no_particles_ = !lay_ || !laid_;
    return !no_particles_;
}

bool gpu_layer_drawer::ready_panes() {
    if (pane_ || no_panes_)
        return pane_;
    auto* vertex = make_shader(device_, shaders::pane_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    auto* fragment =
        make_shader(device_, shaders::pane_fragment, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    if (vertex && fragment)
        pane_ = make_particle_pipeline(device_, vertex, fragment, meshes_->depth_format(), true);
    for (auto* shader : {vertex, fragment})
        if (shader)
            SDL_ReleaseGPUShader(device_, shader);
    no_panes_ = !pane_;
    return pane_;
}

core::result<void> gpu_layer_drawer::lay_particles(SDL_GPUCommandBuffer* cmd) {
    // Made on a picture of its own, since a pass cannot read what it draws on, and copied back.
    SDL_GPUColorTargetInfo target{};
    target.texture = laid_;
    target.load_op = SDL_GPU_LOADOP_DONT_CARE; // (every pixel of the box is drawn)
    target.store_op = SDL_GPU_STOREOP_STORE;
    const SDL_Rect cut{box_.x, box_.y, box_.w, box_.h};
    const std::int32_t shares[4] = {averaged_ ? 1 : 0, 0, 0, 0};
    SDL_PushGPUFragmentUniformData(cmd, 0, shares, sizeof shares);
    if (auto drawn = fill(cmd, lay_, texture(), target, particles_, &cut); !drawn)
        return drawn;
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy)
        return std::unexpected(failed("the copy of the particles"));
    SDL_GPUTextureLocation from{}, to{};
    from.texture = laid_;
    to.texture = texture();
    from.x = to.x = static_cast<std::uint32_t>(box_.x);
    from.y = to.y = static_cast<std::uint32_t>(box_.y);
    SDL_CopyGPUTextureToTexture(copy, &from, &to, static_cast<std::uint32_t>(box_.w),
                                static_cast<std::uint32_t>(box_.h), 1, false);
    SDL_EndGPUCopyPass(copy);
    return {};
}

core::result<void> gpu_layer_drawer::record_particles(SDL_GPUCommandBuffer* cmd,
                                                      const SDL_Rect& cut,
                                                      const instance_run& panes,
                                                      const instance_run& particles) {
    SDL_GPUColorTargetInfo colour{};
    colour.texture = particles_;
    colour.clear_color = {0, 0, 0, 0};
    colour.load_op =
        std::exchange(particles_clear_, false) ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    colour.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = depth_;
    depth.load_op = SDL_GPU_LOADOP_LOAD;
    depth.store_op = SDL_GPU_STOREOP_STORE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &colour, 1, &depth);
    if (!pass)
        return std::unexpected(failed("the particles' render pass"));
    if (cut.w > 0 && cut.h > 0) {
        SDL_SetGPUScissor(pass, &cut);
        const glow_block block{{layer_w_, layer_h_, 0, 0}};
        SDL_PushGPUVertexUniformData(cmd, 0, &block, sizeof block);
        const auto draw = [&](SDL_GPUGraphicsPipeline* pipeline, const instance_run& run,
                              std::uint32_t points) {
            if (run.count == 0 || !pipeline)
                return;
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            const SDL_GPUBufferBinding buffer{instances_, run.at};
            SDL_BindGPUVertexBuffers(pass, 0, &buffer, 1);
            SDL_DrawGPUPrimitives(pass, points, run.count, 0, 0);
        };
        draw(pane_, panes, 3);
        draw(particle_, particles, 6);
    }
    SDL_EndGPURenderPass(pass);
    return {};
}

bool gpu_layer_drawer::draws(const render::mesh_layer& layer) const {
    if (!meshes_ || meshes_->lost() || !layer.all_on_gpu() || layer.width() <= 0 ||
        layer.height() <= 0 || layer.width() > 16384 || layer.height() > 16384)
        return false;
    // (Passes of indices and of colours are not drawn on one layer here: compose reads the whole
    // layer one way. And there is no mean of indices.)
    const auto passes = layer.passes();
    if (layer.samples() > 1 &&
        (layer.samples() > render::most_samples || !add_ || !mean_ ||
         std::ranges::any_of(passes, [](const render::mesh_layer::pass& p) { return p.indices; })))
        return false;
    return passes.empty() || std::ranges::none_of(passes, [&](const render::mesh_layer::pass& p) {
               return p.indices != passes.front().indices;
           });
}

core::result<void> gpu_layer_drawer::record_sample(SDL_GPUCommandBuffer* cmd,
                                                   const render::mesh_layer& layer, int sample) {
    const int width = layer.width(), height = layer.height();
    std::uint32_t rings_from = 0;
    bool first = true;
    const auto passes = layer.passes();
    // (The particles lie behind all the glows' discs in the buffer, and the panes behind them.)
    std::size_t particles_at = 0, panes_at = 0;
    for (const auto& p : passes) {
        particles_at += p.glows.size() * render::glow_weight.size() * sizeof(glow_ring);
        panes_at += p.particles.size() * sizeof(render::gpu_particle);
    }
    panes_at += particles_at;
    // (A layer of no passes in this sample is cleared all the same.)
    const bool none = std::ranges::none_of(
        passes, [&](const render::mesh_layer::pass& p) { return p.in_sample(sample); });
    for (std::size_t n = 0; n < std::max<std::size_t>(passes.size(), 1); ++n) {
        const auto rings =
            passes.empty()
                ? 0u
                : static_cast<std::uint32_t>(passes[n].glows.size() * render::glow_weight.size());
        instance_run specks, panes;
        if (!passes.empty()) {
            specks = {static_cast<std::uint32_t>(particles_at),
                      static_cast<std::uint32_t>(passes[n].particles.size())};
            panes = {static_cast<std::uint32_t>(panes_at),
                     static_cast<std::uint32_t>(passes[n].panes.size())};
            particles_at += passes[n].particles.size() * sizeof(render::gpu_particle);
            panes_at += passes[n].panes.size() * sizeof(render::gpu_pane);
        }
        if (!none && !passes[n].in_sample(sample)) {
            rings_from += rings;
            continue;
        }
        if (!none)
            meshes_->record_shadows(cmd, passes[n].draws);
        SDL_GPUColorTargetInfo colour{};
        colour.texture = layer_;
        colour.clear_color = {0, 0, 0, 0};
        colour.load_op = first ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        colour.store_op = SDL_GPU_STOREOP_STORE;
        first = false;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = depth_;
        depth.clear_depth = 0.0f;
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &colour, 1, &depth);
        if (!pass)
            return std::unexpected(failed("the layer's render pass"));
        if (none) {
            SDL_EndGPURenderPass(pass);
            break;
        }
        const auto& p = passes[n];
        meshes_->record_draws(cmd, pass, width, height, p.scissor, p.draws);
        SDL_EndGPURenderPass(pass);
        const SDL_Rect cut = held_to(p.scissor, width, height);
        if ((specks.count > 0 || panes.count > 0) && box_.w > 0)
            if (auto drawn = record_particles(cmd, cut, panes, specks); !drawn)
                return drawn;
        if (rings == 0)
            continue;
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
            const auto from = at(layer_), to = at(colours_);
            SDL_CopyGPUTextureToTexture(copy, &from, &to, static_cast<std::uint32_t>(cut.w),
                                        static_cast<std::uint32_t>(cut.h), 1, false);
            SDL_EndGPUCopyPass(copy);
            // The pass's glows: their colour laid on, then the layer made opaque under them.
            colour.load_op = SDL_GPU_LOADOP_LOAD;
            depth.load_op = SDL_GPU_LOADOP_LOAD;
            SDL_GPURenderPass* glowing = SDL_BeginGPURenderPass(cmd, &colour, 1, &depth);
            if (!glowing)
                return std::unexpected(failed("the glows' render pass"));
            SDL_SetGPUScissor(glowing, &cut);
            const SDL_GPUBufferBinding buffer{
                instances_, rings_from * static_cast<std::uint32_t>(sizeof(glow_ring))};
            const SDL_GPUTextureSamplerBinding colours{colours_, nearest_};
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

core::result<void> gpu_layer_drawer::fill(SDL_GPUCommandBuffer* cmd,
                                          SDL_GPUGraphicsPipeline* pipeline, SDL_GPUTexture* from,
                                          const SDL_GPUColorTargetInfo& target,
                                          SDL_GPUTexture* also, const SDL_Rect* cut) {
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
    if (!pass)
        return std::unexpected(failed("the samples' render pass"));
    if (cut)
        SDL_SetGPUScissor(pass, cut);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    const SDL_GPUTextureSamplerBinding bound[2]{{from, nearest_}, {also, nearest_}};
    SDL_BindGPUFragmentSamplers(pass, 0, bound, also ? 2 : 1);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    return {};
}

core::result<void> gpu_layer_drawer::ready(const render::mesh_layer& layer, bool lay_particles) {
    const int width = layer.width(), height = layer.height();
    if (auto sized = size_layer(width, height); !sized)
        return sized;
    if (layer.samples() > 1)
        if (auto sized = size_sums(width, height); !sized)
            return sized;
    for (const auto& p : layer.passes())
        meshes_->ready_shadows(p.draws);
    lay_here_ = lay_particles;
    box_ = {};
    for (const auto& p : layer.passes()) {
        const auto held = held_to(p.scissor, width, height);
        const render::rect cut{held.x, held.y, held.w, held.h};
        box_ = render::around(box_, render::particles_box(p.particles, cut));
        if (!p.panes.empty() && ready_panes())
            box_ = render::around(box_, render::panes_box(p.panes, cut));
    }
    if (box_.w > 0) {
        without_ = 0;
        if (!ready_particles(width, height, lay_particles))
            box_ = {};
    } else if (particles_ && ++without_ > layers_kept) {
        release_particles();
    }
    return {};
}

core::result<void> gpu_layer_drawer::record(SDL_GPUCommandBuffer* cmd,
                                            const render::mesh_layer& layer) {
    averaged_ = false;
    particles_clear_ = true;
    if (auto drawn = layer.samples() <= 1 ? record_sample(cmd, layer, 0) : record_mean(cmd, layer);
        !drawn)
        return drawn;
    if (!lay_here_ || box_.w <= 0)
        return {};
    return lay_particles(cmd);
}

core::result<void> gpu_layer_drawer::record_mean(SDL_GPUCommandBuffer* cmd,
                                                 const render::mesh_layer& layer) {
    for (int s = 0; s < layer.samples(); ++s) {
        if (auto drawn = record_sample(cmd, layer, s); !drawn)
            return drawn;
        SDL_GPUColorTargetInfo sums{};
        sums.texture = sums_;
        sums.clear_color = {0, 0, 0, 0};
        sums.load_op = s == 0 ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        sums.store_op = SDL_GPU_STOREOP_STORE;
        if (auto added = fill(cmd, add_, layer_, sums); !added)
            return added;
    }
    SDL_GPUColorTargetInfo mean{};
    mean.texture = average_;
    mean.load_op = SDL_GPU_LOADOP_DONT_CARE; // (every pixel is drawn)
    mean.store_op = SDL_GPU_STOREOP_STORE;
    const std::int32_t count[4] = {layer.samples(), 0, 0, 0};
    SDL_PushGPUFragmentUniformData(cmd, 0, count, sizeof count);
    if (auto drawn = fill(cmd, mean_, sums_, mean); !drawn)
        return drawn;
    averaged_ = true;
    return {};
}

} // namespace starspeed::platform
