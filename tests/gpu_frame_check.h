#pragma once
/// A GPU device and the frame executor on it, for tests: frames made into pictures on the device
/// and read back, to be compared with the software executor's. On Linux on SDL's `offscreen`
/// video driver and, where VK_ICD_FILENAMES is not set already, on lavapipe where it is installed;
/// on Windows on the `windows` driver.

#include "content/content.h"
#include "platform/gpu_frames.h"
#include "platform/gpu_parts.h"
#include "platform/sdl_gpu.h"
#include "render/frame.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::test {

inline void set_environment(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

/// Sets the video driver (and on Linux the Vulkan driver) the GPU tests run on.
inline void choose_gpu_drivers() {
#ifdef _WIN32
    set_environment("SDL_VIDEODRIVER", "windows");
#else
    set_environment("SDL_VIDEODRIVER", "offscreen");
    const char* lavapipe = "/usr/share/vulkan/icd.d/lvp_icd.json";
    // (A run that names a display's driver, by SDL_VIDEO_DRIVER, keeps the display's Vulkan.)
    if (!std::getenv("VK_ICD_FILENAMES") && !std::getenv("SDL_VIDEO_DRIVER") &&
        std::filesystem::exists(lavapipe))
        set_environment("VK_ICD_FILENAMES", lavapipe);
#endif
}

inline bool gpu_required() {
    const char* required = std::getenv("STARSPEED_REQUIRE_GPU");
    return required && std::string(required) == "1";
}

/// How two RGBA pictures of a size differ: the largest difference of a channel, and how many
/// pixels differ by more than `tolerance` in any channel.
struct picture_difference {
    int worst = 0;
    std::size_t beyond = 0;
    std::size_t pixels = 0;
    std::size_t first = 0; ///< the first pixel beyond the tolerance (row-major)
    bool same_size = true;
    /// The share of pixels within the tolerance.
    double within() const {
        return pixels ? 1.0 - static_cast<double>(beyond) / static_cast<double>(pixels) : 1.0;
    }
};

inline picture_difference compare_pictures(const content::image& a, const content::image& b,
                                           int tolerance = 2) {
    picture_difference d;
    if (a.width != b.width || a.height != b.height || a.pixels.size() != b.pixels.size()) {
        d.same_size = false;
        return d;
    }
    d.pixels = a.pixels.size() / 4;
    for (std::size_t i = 0; i < d.pixels; ++i) {
        int most = 0;
        for (std::size_t c = 0; c < 3; ++c)
            most = std::max(most, std::abs(int{a.pixels[i * 4 + c]} - int{b.pixels[i * 4 + c]}));
        d.worst = std::max(d.worst, most);
        if (most > tolerance && d.beyond++ == 0)
            d.first = i;
    }
    return d;
}

/// The first pixel two pictures of a size differ on, in words, with what each holds there.
inline std::string told_difference(const content::image& got, const content::image& wanted) {
    const auto d = compare_pictures(got, wanted, 0);
    if (!d.same_size)
        return "the sizes differ (" + std::to_string(got.width) + "x" + std::to_string(got.height) +
               ")";
    if (d.beyond == 0)
        return "the same";
    const auto colour = [&](const content::image& p) {
        std::string out;
        for (std::size_t c = 0; c < 4; ++c)
            out += (c ? "," : "") + std::to_string(int{p.pixels[d.first * 4 + c]});
        return out;
    };
    const auto across = static_cast<std::size_t>(got.width);
    return std::to_string(d.beyond) + " pixels differ, the first at " +
           std::to_string(d.first % across) + "," + std::to_string(d.first / across) + ": " +
           colour(got) + " for " + colour(wanted);
}

/// How the executor's picture of a frame differs from the software executor's, pixel by pixel: on
/// the pixels the GPU laid a waiting colour on (its blending rounds as it does) each channel may
/// differ by the tolerance; every other pixel, the layer's included, must be the same byte for
/// byte, alpha too.
/// Where `discs` is given (see `glow_discs`), a pixel of the glows may differ by as many as the
/// discs laid on it, where that is more than the tolerance: each disc's blend rounds on its own.
struct frame_difference {
    bool same_size = true;
    std::size_t inexact = 0;  ///< pixels the GPU blended nothing on that differ at all
    int worst_inexact = 0;    ///< the largest difference of a channel on them
    std::size_t first_inexact = 0; ///< the first of them (row-major)
    std::size_t blended = 0;  ///< pixels the GPU blended a colour on
    int worst_blended = 0;    ///< the largest difference of a channel on them
    std::size_t beyond = 0;   ///< of them, those beyond the tolerance
    std::size_t brushed = 0;  ///< pixels the brushes may differ on (not compared)
    std::size_t brushed_differ = 0; ///< of them, those that differ
    std::vector<std::size_t> wrong; ///< the pixels that make it not `ok` (row-major)
    bool ok() const { return same_size && inexact == 0 && beyond == 0; }
    std::string told() const {
        if (!same_size)
            return "the sizes differ";
        return std::to_string(inexact) + " pixels not blended differ (worst " +
               std::to_string(worst_inexact) + ", the first at " + std::to_string(first_inexact) +
               "), " + std::to_string(beyond) + " of " + std::to_string(blended) +
               " blended beyond the tolerance (worst " + std::to_string(worst_blended) + ")";
    }
};

inline frame_difference compare_frame_pictures(const content::image& made,
                                               const content::image& truth,
                                               const std::vector<std::uint32_t>& blended_at,
                                               int tolerance = 2,
                                               const std::vector<std::uint32_t>& brushed_at = {},
                                               const std::vector<std::uint8_t>& discs = {}) {
    frame_difference d;
    if (made.width != truth.width || made.height != truth.height ||
        made.pixels.size() != truth.pixels.size() || made.pixels.size() % 4 != 0) {
        d.same_size = false;
        return d;
    }
    const std::size_t pixels = made.pixels.size() / 4;
    std::vector<std::uint8_t> masked(pixels, 0);
    for (const auto at : blended_at)
        if (at < pixels)
            masked[at] = 1;
    for (const auto at : brushed_at)
        if (at < pixels)
            masked[at] = 2;
    for (std::size_t i = 0; i < pixels; ++i) {
        int most = 0;
        for (std::size_t c = 0; c < 4; ++c)
            most = std::max(most, std::abs(int{made.pixels[i * 4 + c]} - int{truth.pixels[i * 4 + c]}));
        if (masked[i] == 2) {
            ++d.brushed;
            d.brushed_differ += most != 0 ? 1 : 0;
        } else if (masked[i]) {
            ++d.blended;
            d.worst_blended = std::max(d.worst_blended, most);
            // (Where `discs` counts the glows' discs laid on a pixel, it may differ by one a disc.)
            if (most > std::max(tolerance, i < discs.size() ? int{discs[i]} : 0))
                ++d.beyond, d.wrong.push_back(i);
        } else if (most != 0) {
            d.wrong.push_back(i);
            if (d.inexact++ == 0)
                d.first_inexact = i;
            d.worst_inexact = std::max(d.worst_inexact, most);
        }
    }
    return d;
}

/// The pixels (row-major, of a picture `width` across) the glows of `f`'s layer may lay a colour
/// on, where a GPU draws them: each glow's outermost disc, inside its pass's scissor, where the
/// layer lands on the picture. Read before the passes are drawn on the layer (they are taken from
/// it).
inline std::vector<std::uint32_t> glow_pixels(const render::frame& f) {
    std::vector<std::uint32_t> out;
    if (!f.meshes)
        return out;
    const auto& at = f.meshes_at;
    for (const auto& pass : f.meshes->passes())
        for (const auto& g : pass.glows) {
            const int r = std::max(1, g.size * render::glow_reach[0] / 4);
            for (int y = g.y - r; y <= g.y + r; ++y)
                for (int x = g.x - r; x <= g.x + r; ++x) {
                    if ((x - g.x) * (x - g.x) + (y - g.y) * (y - g.y) > r * r)
                        continue;
                    if (x < pass.scissor.x || y < pass.scissor.y ||
                        x >= pass.scissor.x + pass.scissor.w ||
                        y >= pass.scissor.y + pass.scissor.h)
                        continue;
                    const int px = x - at.from_x + at.x, py = y - at.from_y + at.y;
                    if (x < at.from_x || y < at.from_y || x >= at.from_x + at.w ||
                        y >= at.from_y + at.h)
                        continue;
                    out.push_back(static_cast<std::uint32_t>(py * f.width + px));
                }
        }
    return out;
}

/// How many discs of the glows of `f`'s layer a GPU may lay on each pixel (row-major, of a picture
/// `f.width` across): each glow's discs, inside its pass's scissor, where the layer lands on the
/// picture (at most 255). Read before the passes are drawn on the layer.
inline std::vector<std::uint8_t> glow_discs(const render::frame& f) {
    std::vector<std::uint8_t> out;
    if (!f.meshes || f.width <= 0 || f.height <= 0)
        return out;
    out.assign(static_cast<std::size_t>(f.width) * static_cast<std::size_t>(f.height), 0);
    const auto& at = f.meshes_at;
    for (const auto& pass : f.meshes->passes())
        for (const auto& g : pass.glows)
            for (const int reach : render::glow_reach) {
                const int r = std::max(1, g.size * reach / 4);
                for (int y = g.y - r; y <= g.y + r; ++y)
                    for (int x = g.x - r; x <= g.x + r; ++x) {
                        if ((x - g.x) * (x - g.x) + (y - g.y) * (y - g.y) > r * r ||
                            x < pass.scissor.x || y < pass.scissor.y ||
                            x >= pass.scissor.x + pass.scissor.w ||
                            y >= pass.scissor.y + pass.scissor.h || x < at.from_x ||
                            y < at.from_y || x >= at.from_x + at.w || y >= at.from_y + at.h)
                            continue;
                        const int px = x - at.from_x + at.x, py = y - at.from_y + at.y;
                        if (px < 0 || py < 0 || px >= f.width || py >= f.height)
                            continue;
                        auto& n =
                            out[static_cast<std::size_t>(py) * static_cast<std::size_t>(f.width) +
                                static_cast<std::size_t>(px)];
                        n = static_cast<std::uint8_t>(std::min(255, n + 1));
                    }
            }
    return out;
}

/// The pixels (row-major, of a picture `f.width` across) where the brushes a frame keeps may make
/// the GPU's picture differ from the software executor's: where the processor paints them (each
/// open unit of the world's brushes that takes a colour, each unit the effects' calls draw) and
/// where a GPU draws their strokes at their finer places (each stroke's square, a pixel more each
/// way, cut to its window). Everywhere else the two pictures are to be the same byte for byte.
inline std::vector<std::uint32_t> brush_pixels(const render::frame& f) {
    std::vector<std::uint32_t> out;
    if (f.width <= 0 || f.height <= 0)
        return out;
    const int k = std::max(1, f.pixels_per_unit);
    std::vector<std::uint8_t> mask(
        static_cast<std::size_t>(f.width) * static_cast<std::size_t>(f.height), 0);
    const auto mark = [&](int x, int y) {
        if (x >= 0 && y >= 0 && x < f.width && y < f.height)
            mask[static_cast<std::size_t>(y) * static_cast<std::size_t>(f.width) +
                 static_cast<std::size_t>(x)] = 1;
    };
    const auto strokes = [&](const render::brush_strokes& list) {
        for (const auto& b : list.batches)
            for (std::uint32_t n = b.first; n < b.first + b.count && n < list.strokes.size(); ++n) {
                const auto& s = list.strokes[n];
                const float half = 0.5f * static_cast<float>(k) + 1.0f;
                const int x0 = static_cast<int>(std::floor(std::min(s.x0, s.x1) * k - half));
                const int x1 = static_cast<int>(std::ceil(std::max(s.x0, s.x1) * k + half));
                const int y0 = static_cast<int>(std::floor(std::min(s.y0, s.y1) * k - half));
                const int y1 = static_cast<int>(std::ceil(std::max(s.y0, s.y1) * k + half));
                for (int y = std::max(y0, b.clip.y * k); y <= y1 && y < (b.clip.y + b.clip.h) * k;
                     ++y)
                    for (int x = std::max(x0, b.clip.x * k);
                         x <= x1 && x < (b.clip.x + b.clip.w) * k; ++x)
                        mark(x, y);
            }
    };
    if (f.world) {
        const auto& w = *f.world;
        strokes(w.strokes);
        for (int y = 0; y < w.units.h; ++y)
            for (int x = 0; x < w.units.w; ++x) {
                const auto u = static_cast<std::size_t>(y) * static_cast<std::size_t>(w.units.w) +
                               static_cast<std::size_t>(x);
                if (u < w.open.size() && w.open[u] && w.colours[u] != 0)
                    for (int py = 0; py < k; ++py)
                        for (int px = 0; px < k; ++px)
                            mark((w.units.x + x) * k + px, (w.units.y + y) * k + py);
            }
    }
    if (f.effects) {
        strokes(f.effects->strokes);
        const auto pixels = mask.size();
        std::vector<std::uint8_t> index(pixels, 0), marks(pixels, 0), rgba(pixels * 4, 0);
        render::replay_effects({index.data(), marks.data(), rgba.data(), f.width, f.height}, k,
                               *f.effects);
        for (std::size_t i = 0; i < pixels; ++i)
            if (marks[i])
                mask[i] = 1;
    }
    for (std::size_t i = 0; i < mask.size(); ++i)
        if (mask[i])
            out.push_back(static_cast<std::uint32_t>(i));
    return out;
}

/// How the brushes came out: the summed light (red + green + blue) of the GPU's picture and of the
/// software executor's over `pixels`, to compare how much of them each drew.
struct brush_light {
    std::uint64_t made = 0, truth = 0;
};
inline brush_light light_over(const content::image& made, const content::image& truth,
                              const std::vector<std::uint32_t>& pixels) {
    brush_light l;
    for (const auto at : pixels) {
        const auto i = static_cast<std::size_t>(at) * 4;
        if (i + 3 >= made.pixels.size() || i + 3 >= truth.pixels.size())
            continue;
        for (std::size_t c = 0; c < 3; ++c) {
            l.made += made.pixels[i + c];
            l.truth += truth.pixels[i + c];
        }
    }
    return l;
}

/// Adds the download of `texture` to `cmd`, submits it, waits, and returns the pixels (none where it
/// fails, with `error` saying why).
inline content::image read_texture(SDL_GPUDevice* device, SDL_GPUCommandBuffer* cmd,
                                   SDL_GPUTexture* texture, int width, int height,
                                   std::string& error) {
    const auto bytes = static_cast<std::uint32_t>(width) * static_cast<std::uint32_t>(height) * 4;
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = bytes;
    SDL_GPUTransferBuffer* back = SDL_CreateGPUTransferBuffer(device, &info);
    SDL_GPUCopyPass* copy = back ? SDL_BeginGPUCopyPass(cmd) : nullptr;
    if (!copy) {
        SDL_CancelGPUCommandBuffer(cmd);
        if (back)
            SDL_ReleaseGPUTransferBuffer(device, back);
        error = SDL_GetError();
        return {};
    }
    SDL_GPUTextureRegion from{};
    from.texture = texture;
    from.w = static_cast<std::uint32_t>(width);
    from.h = static_cast<std::uint32_t>(height);
    from.d = 1;
    SDL_GPUTextureTransferInfo to{};
    to.transfer_buffer = back;
    SDL_DownloadFromGPUTexture(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    const bool done = fence && SDL_WaitForGPUFences(device, true, &fence, 1);
    if (fence)
        SDL_ReleaseGPUFence(device, fence);
    content::image out;
    if (done) {
        if (const auto* p = static_cast<const std::uint8_t*>(
                SDL_MapGPUTransferBuffer(device, back, false))) {
            out.width = width;
            out.height = height;
            out.format = content::pixel_format::rgba8;
            out.pixels.assign(p, p + bytes);
            SDL_UnmapGPUTransferBuffer(device, back);
        }
    }
    if (out.pixels.empty())
        error = SDL_GetError();
    SDL_ReleaseGPUTransferBuffer(device, back);
    return out;
}

/// The device, the executor, and a way to read what they made.
class gpu_frames {
public:
    /// A device and executor; null (with `why`) where none can be had.
    static std::unique_ptr<gpu_frames> open(std::string& why) {
        choose_gpu_drivers();
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            why = std::string("no video: ") + SDL_GetError();
            return nullptr;
        }
        std::unique_ptr<gpu_frames> g(new gpu_frames);
        auto gpu = platform::sdl_gpu_surface::create();
        if (!gpu) {
            why = gpu.error().message;
            return nullptr;
        }
        g->gpu_ = std::move(*gpu);
        auto made = platform::gpu_frame_executor::create(
            g->gpu_->device(), SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, g->gpu_.get());
        if (!made) {
            why = made.error().message;
            return nullptr;
        }
        g->executor_ = std::move(*made);
        return g;
    }
    ~gpu_frames() {
        if (gpu_ && gpu_->device()) {
            SDL_WaitForGPUIdle(gpu_->device());
            if (target_)
                SDL_ReleaseGPUTexture(gpu_->device(), target_);
        }
        executor_.reset();
        if (gpu_)
            gpu_->shut_down();
        gpu_.reset();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    platform::gpu_frame_executor& executor() { return *executor_; }
    platform::sdl_gpu_surface& gpu() { return *gpu_; }
    /// The device as the painters take it (not owned: it lasts as long as this).
    std::shared_ptr<render::gpu_surface> painters_gpu() {
        return std::shared_ptr<render::gpu_surface>(std::shared_ptr<void>{}, gpu_.get());
    }

    /// The picture of `f` made by `other` (an executor on this device), read back.
    content::image make_with(platform::gpu_frame_executor& other, const render::frame& f) {
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(gpu_->device());
        if (!cmd) {
            error = SDL_GetError();
            return {};
        }
        if (auto composed = other.compose(cmd, f); !composed) {
            SDL_CancelGPUCommandBuffer(cmd);
            error = composed.error().message;
            return {};
        }
        return read(cmd, other.picture(), other.width(), other.height());
    }

    /// The executor's picture of `f`, read back (empty where it fails, with `error` saying why).
    content::image make(const render::frame& f) { return make_with(*executor_, f); }

    /// The executor's last picture shown on a target `width` x `height` (as on the window), in
    /// the shape `shape` (its own where 0). The target is kept from one call to the next of the
    /// same size, as a window's own pictures are.
    content::image show(int width, int height, platform::picture_scaling scaling,
                        const content::image& overlay = {}, int overlay_top = 2,
                        platform::picture_size shape = {}) {
        SDL_GPUDevice* device = gpu_->device();
        if (!target_ || target_w_ != width || target_h_ != height) {
            if (target_)
                SDL_ReleaseGPUTexture(device, target_);
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.width = static_cast<std::uint32_t>(width);
            info.height = static_cast<std::uint32_t>(height);
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            target_ = SDL_CreateGPUTexture(device, &info);
            if (target_) // (a window's own pictures are not made here: see settle_targets)
                platform::settle_targets(device, {target_});
            target_w_ = width;
            target_h_ = height;
        }
        SDL_GPUCommandBuffer* cmd = target_ ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
        if (!cmd) {
            error = SDL_GetError();
            return {};
        }
        if (auto shown =
                executor_->show(cmd, target_, width, height, scaling, overlay, overlay_top, shape);
            !shown) {
            SDL_CancelGPUCommandBuffer(cmd);
            error = shown.error().message;
            return {};
        }
        return read(cmd, target_, width, height);
    }

    /// Where a picture shown (`shown`, as `show` gave it for `scaling` on a target of its size) is
    /// not the one wanted: what differs, and which step is at fault. The target is read again
    /// undrawn (right then: the read back was wrong, not the drawing), the executor's picture is
    /// read again (wrong then: it was spoilt after it was made) and shown again (right then: the
    /// drawing goes wrong only at times).
    std::string shown_wrongly(const content::image& shown, const content::image& wanted,
                              const content::image& made, platform::picture_scaling scaling) {
        std::string out = "shown: " + told_difference(shown, wanted);
        const auto again = [&](SDL_GPUTexture* texture, int width, int height) {
            SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(gpu_->device());
            return cmd ? read(cmd, texture, width, height) : content::image{};
        };
        out += "\n  the target read again: " +
               told_difference(again(target_, shown.width, shown.height), wanted);
        out += "\n  the picture read again: " +
               told_difference(again(executor_->picture(), executor_->width(), executor_->height()),
                               made);
        out +=
            "\n  shown again: " + told_difference(show(shown.width, shown.height, scaling), wanted);
        return out;
    }

    /// What is told of a picture `made` of `f` that is not the one wanted, `truth`: `made` was the
    /// last this made, `wrong` are its wrong pixels, and `wrong_in` gives those of another picture
    /// of `f`. Where they are (the first rows, each from its first to its last), what one holds, how
    /// many hold what the picture `before` (empty: none) had there, what the frame sent, and which
    /// step is at fault: the picture is read again undrawn (right then: the read back was wrong, not
    /// the drawing), made again of what the device holds (right then: the drawing was wrong; wrong
    /// then: a texture holds what was not sent to it) and made again with all of it sent anew (wrong
    /// then: it goes wrong every time).
    std::string
    made_wrongly(const render::frame& f, const content::image& made, const content::image& truth,
                 const content::image& before, const std::vector<std::size_t>& wrong,
                 const std::function<std::vector<std::size_t>(const content::image&)>& wrong_in) {
        const auto sent = executor_->sent();
        if (wrong.empty() || made.width <= 0 || made.pixels.size() != truth.pixels.size())
            return "nothing to tell: no wrong pixels, or pictures of two sizes";
        const auto across = static_cast<std::size_t>(made.width);
        const auto same = [](const content::image& a, const content::image& b, std::size_t at) {
            return std::equal(a.pixels.begin() + static_cast<std::ptrdiff_t>(at * 4),
                              a.pixels.begin() + static_cast<std::ptrdiff_t>(at * 4 + 4),
                              b.pixels.begin() + static_cast<std::ptrdiff_t>(at * 4));
        };
        const auto colour = [](const content::image& p, std::size_t at) {
            std::string out;
            for (std::size_t c = 0; c < 4; ++c)
                out += (c ? "," : "") + std::to_string(int{p.pixels[at * 4 + c]});
            return out;
        };
        std::string out = "on " + gpu_->name() + ", " + gpu_->driver_version() + ", a picture of " +
                          std::to_string(made.width) + "x" + std::to_string(made.height) +
                          "\n  the first wrong pixel: " + colour(made, wrong.front()) + " for " +
                          colour(truth, wrong.front());
        if (before.pixels.size() == made.pixels.size()) {
            const auto held = std::ranges::count_if(
                wrong, [&](std::size_t at) { return same(made, before, at); });
            out += "\n  of " + std::to_string(wrong.size()) + " wrong pixels, " +
                   std::to_string(held) + " hold what the picture before had there";
        }
        out += "\n  rows (first to last wrong pixel, how many):";
        constexpr int most_rows = 48;
        int rows = 0;
        for (std::size_t i = 0; i < wrong.size(); ++rows) {
            const auto y = wrong[i] / across;
            std::size_t end = i;
            while (end < wrong.size() && wrong[end] / across == y)
                ++end;
            if (rows < most_rows)
                out += " " + std::to_string(y) + ": " + std::to_string(wrong[i] % across) + "-" +
                       std::to_string(wrong[end - 1] % across) + " (" + std::to_string(end - i) +
                       ")";
            i = end;
        }
        if (rows > most_rows)
            out += " and " + std::to_string(rows - most_rows) + " rows more";
        out += "\n  rows sent, by plane:";
        for (const int n : sent.rows)
            out += " " + std::to_string(n);
        out += sent.palettes ? ", and the palettes" : "";
        out += sent.layer_drawn ? ", the layer drawn by the GPU" : "";
        const auto told = [&](const content::image& p) {
            if (p.pixels.size() != made.pixels.size())
                return "no picture (" + error + ")";
            const auto off = wrong_in(p);
            return off.empty() ? std::string("right")
                               : std::to_string(off.size()) + " wrong pixels" +
                                     (off == wrong ? ", the same ones" : "");
        };
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(gpu_->device());
        out += "\n  read again: " +
               told(cmd ? read(cmd, executor_->picture(), executor_->width(), executor_->height())
                        : content::image{});
        out += "\n  made again of what the device holds: " + told(make(f));
        executor_->forget();
        out += "\n  made again, all of it sent anew: " + told(make(f));
        return out;
    }

    std::string error;

private:
    gpu_frames() = default;

    content::image read(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* texture, int width, int height) {
        return read_texture(gpu_->device(), cmd, texture, width, height, error);
    }

    std::unique_ptr<platform::sdl_gpu_surface> gpu_;
    std::unique_ptr<platform::gpu_frame_executor> executor_;
    SDL_GPUTexture* target_ = nullptr; ///< what `show` draws on, and its size
    int target_w_ = 0, target_h_ = 0;
};

} // namespace starspeed::test
