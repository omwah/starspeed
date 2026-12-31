#pragma once
/// What the GPU path's drawing is made of, shared by its files (private to the platform): shaders
/// from SPIR-V, textures, samplers, and rectangles held to a target.

#include "render/renderer.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <span>

namespace starspeed::platform {

/// A shader from SPIR-V words.
inline SDL_GPUShader* make_shader(SDL_GPUDevice* device, std::span<const std::uint32_t> code,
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

inline SDL_GPUTexture* make_texture(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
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

/// Clears the colour targets `made` (null ones are left out), textures nothing has drawn on, and
/// waits until that is done. To be called for each target when it is made, before the drawing it is
/// for. On Intel's driver for Windows (seen on a UHD 630) the first drawing on a new texture now
/// and then came out as blocks of 4 x 4 pixels of compressed bytes, or of nothing, and stayed so
/// until the texture was cleared and drawn on again; nothing drawn on it later was seen to. So the
/// first is one that nobody sees. Where it fails, what is drawn next tells of it.
inline void settle_targets(SDL_GPUDevice* device, std::initializer_list<SDL_GPUTexture*> made) {
    SDL_GPUCommandBuffer* const cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd)
        return;
    for (auto* texture : made) {
        if (!texture)
            continue;
        SDL_GPUColorTargetInfo target{};
        target.texture = texture;
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        if (auto* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr))
            SDL_EndGPURenderPass(pass);
    }
    if (SDL_GPUFence* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd)) {
        SDL_WaitForGPUFences(device, true, &fence, 1);
        SDL_ReleaseGPUFence(device, fence);
    }
}

/// The pixels of a target `width` x `height` inside `r` (none: an empty one).
inline SDL_Rect held_to(const render::rect& r, int width, int height) {
    SDL_Rect cut{std::max(0, r.x), std::max(0, r.y), 0, 0};
    cut.w = std::max(0, std::min(r.x + r.w, width) - cut.x);
    cut.h = std::max(0, std::min(r.y + r.h, height) - cut.y);
    return cut;
}

inline SDL_GPUSampler* make_sampler(SDL_GPUDevice* device, SDL_GPUFilter filter) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = filter;
    info.mag_filter = filter;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    return SDL_CreateGPUSampler(device, &info);
}

} // namespace starspeed::platform
