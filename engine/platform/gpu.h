#pragma once
/// The GPU behind the platform: SDL's GPU API on Vulkan, with SPIR-V shaders.

#include "content/content.h"
#include "core/error.h"
#include "render/frame.h"
#include "render/gpu_surface.h"

#include <memory>

namespace starspeed::platform {

/// Opens a GPU to draw off screen with, without a window. SDL's video must be able to start: with
/// no display that means `SDL_VIDEODRIVER=offscreen` (under `dummy` there is no device). With
/// `VK_ICD_FILENAMES` naming a driver, Vulkan uses that one (lavapipe, for tests).
core::result<std::shared_ptr<render::gpu_surface>> open_gpu();

/// The GPU executor with no window to show on: a frame told in its layers is made into a picture on
/// the device, and goes no further.
class offscreen_executor {
public:
    virtual ~offscreen_executor() = default;
    /// Makes `frame`'s picture and hands the work over, then waits for the frame before, as the
    /// window does with one frame in flight. Fails where the executor cannot make the frame or the
    /// device fails.
    virtual core::result<void> present(const render::frame& frame) = 0;
    /// Waits for the last frame handed over.
    virtual core::result<void> finish() = 0;
    /// The last frame's picture, read back (RGBA): what a test compares.
    virtual core::result<content::image> picture() = 0;
};

/// One on the device of `gpu`, which `open_gpu` made (and which the painters then draw with).
core::result<std::unique_ptr<offscreen_executor>>
make_offscreen_executor(const std::shared_ptr<render::gpu_surface>& gpu);

} // namespace starspeed::platform
