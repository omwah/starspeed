#pragma once
/// The GPU behind the platform: SDL's GPU API on Vulkan, with SPIR-V shaders.

#include "core/error.h"
#include "render/gpu_surface.h"

#include <memory>

namespace starspeed::platform {

/// Opens a GPU to draw off screen with, without a window. SDL's video must be able to start: with
/// no display that means `SDL_VIDEODRIVER=offscreen` (under `dummy` there is no device). With
/// `VK_ICD_FILENAMES` naming a driver, Vulkan uses that one (lavapipe, for tests).
core::result<std::unique_ptr<render::gpu_surface>> open_gpu();

} // namespace starspeed::platform
