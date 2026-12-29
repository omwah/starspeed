#include "platform/sdl_platform.h"

#include "content/convert.h"
#include "core/frame_stages.h"
#include "core/words.h"
#include "platform/codes.h"
#include "platform/letterbox.h"
#include "platform/present_mode.h"
#include "platform/texture_frame.h"
#include "platform/window_size.h"
#ifdef STARSPEED_HAVE_GPU
#include "platform/gpu_frames.h"
#include "platform/overlay_text.h"
#include "platform/sdl_gpu.h"
#endif

#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::platform {

using core::errc;
using core::fail;

// (`pad_button_name` counts the buttons as SDL does.)
static_assert(SDL_GAMEPAD_BUTTON_SOUTH == 0 && SDL_GAMEPAD_BUTTON_LEFT_SHOULDER == 9 &&
              SDL_GAMEPAD_BUTTON_DPAD_UP == 11 && SDL_GAMEPAD_BUTTON_TOUCHPAD == 20);
// (And `axis_events` its axes.)
static_assert(SDL_GAMEPAD_AXIS_RIGHTX == 2 && SDL_GAMEPAD_AXIS_RIGHTY == 3 &&
              SDL_GAMEPAD_AXIS_LEFT_TRIGGER == 4 && SDL_GAMEPAD_AXIS_RIGHT_TRIGGER == 5);

struct sdl_platform::impl {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    int texture_w = 0, texture_h = 0;
    SDL_AudioStream* audio = nullptr;
    int sample_rate = 44100;
    std::atomic<audio::audio_source*> source{nullptr};
    std::atomic<float> volume{1.0f};
    std::map<SDL_JoystickID, SDL_Gamepad*> pads;
    /// The window was closed, or Alt-Q pressed since the last `poll` (see `quit_asked`). Atomic, as
    /// an event may come on a thread of SDL's own.
    std::atomic<bool> close_asked{false}, keys_asked{false};
    int stick_x = 0, stick_y = 0;
    std::map<SDL_JoystickID, axis_pushes> pushes; ///< what each gamepad's sticks and triggers hold
    std::vector<std::int16_t> scratch;
    bool captured = false;
    float pointer_x = 0, pointer_y = 0; ///< where the pointer is, in pixels of the picture
    int logical_w = 0, logical_h = 0;   ///< the game's own size
    int picture_w = 0, picture_h = 0;   ///< the size of what is shown
    picture_scaling scaling = picture_scaling::nearest; ///< how the picture is scaled
    bool four_by_three = false;                         ///< a 320 x 200 picture is shown 4:3
    float wheel_rest = 0; ///< a part of a notch the mouse's wheel has turned

    /// The shape the picture is shown in (`shown_shape`).
    picture_size shape() const {
        return shown_shape(picture_w, picture_h, four_by_three, {logical_w, logical_h});
    }

    /// The texture's scale mode for the scaling asked for (sharp-bilinear: SDL's pixel-art
    /// scaling, where SDL has it and the renderer takes it; else linear).
    void apply_scale_mode() {
        if (!texture)
            return;
        if (scaling == picture_scaling::nearest) {
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
            return;
        }
#if SDL_VERSION_ATLEAST(3, 4, 0)
        if (scaling == picture_scaling::sharp &&
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_PIXELART))
            return;
#endif
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    }

    /// The renderer's logical size: the picture's, in the shape it is shown in. (The picture's
    /// texture is drawn over all of it, stretched to the shape.)
    bool apply_shape() {
        const auto s = shape();
        return renderer && SDL_SetRenderLogicalPresentation(renderer, s.width, s.height,
                                                            SDL_LOGICAL_PRESENTATION_LETTERBOX);
    }

    /// A place told in the renderer's logical units (the shape's) as the picture's pixels, and
    /// back. (The same numbers where the shape is the picture's own.)
    void shape_to_picture(float& x, float& y) const {
        const auto s = shape();
        if (s.width != picture_w)
            x = x * static_cast<float>(picture_w) / static_cast<float>(s.width);
        if (s.height != picture_h)
            y = y * static_cast<float>(picture_h) / static_cast<float>(s.height);
    }
    void picture_to_shape(float& x, float& y) const {
        const auto s = shape();
        if (s.width != picture_w)
            x = x * static_cast<float>(s.width) / static_cast<float>(picture_w);
        if (s.height != picture_h)
            y = y * static_cast<float>(s.height) / static_cast<float>(picture_h);
    }
#ifdef STARSPEED_HAVE_GPU
    /// The GPU, while the window is its own and the executor makes the pictures; after its device
    /// was lost it is kept here, lost, until another is opened or the window is closed.
    std::shared_ptr<sdl_gpu_surface> gpu;
    /// The GPU executor, while the window is the GPU's own (then there is no renderer).
    std::unique_ptr<gpu_frame_executor> executor;
    bool window_claimed = false;  ///< the window is the GPU device's
    content::image overlay_shown; ///< the overlay's lines as a picture, for the executor
    bool overlay_stale = true;    ///< the lines changed since it was made
#endif
    std::string executor_trouble; ///< why the executor was asked for and is not in use
    content::image fallback;      ///< a frame's picture made in software, where the executor is not
    std::string gpu_trouble;      ///< why asked for and not had (the device itself)
    bool device_lost = false;     ///< the GPU in use failed while the window was open
    std::vector<std::string> overlay; ///< lines drawn over the window (not the picture)
    bool vsync_wanted = true;         ///< presents asked to wait for the refresh
    bool vsync_working = false;       ///< and they do
    std::string present_mode_told;    ///< the executor's swapchain's mode, as it was set
    bool window_changed =
        true; ///< the picture is to be presented again (see `take_window_changed`)
    std::uint64_t present_faults = 0;   ///< see `present_faults`
    bool vulkan_renderer_first = false; ///< see `platform_config::executor_switchable`
    /// The window has had an OpenGL renderer. SDL keeps its EGL surface until the window is
    /// destroyed, and on Wayland that surface holds the window's one explicit-sync object, so a
    /// Vulkan swapchain made for the window ends the connection (a protocol error).
    bool opengl_used = false;

    /// Puts the renderer's presents in the way asked for (`vsync_wanted`).
    void apply_vsync() {
#ifdef STARSPEED_HAVE_GPU
        if (executor) {
            // (The present mode for the asking among those the window has: vsync is FIFO; low
            // latency immediate, else mailbox, else FIFO; see platform/present_mode.h.)
            const auto has = [&](SDL_GPUPresentMode m) {
                return SDL_WindowSupportsGPUPresentMode(gpu->device(), window, m);
            };
            const auto choice = choose_present_mode(
                vsync_wanted, {has(SDL_GPU_PRESENTMODE_VSYNC), has(SDL_GPU_PRESENTMODE_MAILBOX),
                               has(SDL_GPU_PRESENTMODE_IMMEDIATE)});
            const auto mode = choice.mode == present_mode::immediate ? SDL_GPU_PRESENTMODE_IMMEDIATE
                              : choice.mode == present_mode::mailbox ? SDL_GPU_PRESENTMODE_MAILBOX
                                                                     : SDL_GPU_PRESENTMODE_VSYNC;
            const bool done = SDL_SetGPUSwapchainParameters(gpu->device(), window,
                                                            SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode);
            present_mode_told = present_mode_name(done ? choice.mode : present_mode::vsync);
            // (Only FIFO waits for the refresh: any other mode is paced by the loop's clock.)
            vsync_working = done && choice.waits;
            if (!done)
                std::fprintf(
                    stderr,
                    "graphics: vsync %s not possible (%s); the frames are paced by the clock\n",
                    vsync_wanted ? "on" : "off", SDL_GetError());
            else if (choice.waits != vsync_wanted)
                std::fprintf(stderr,
                             "graphics: %s asked for, the window has no such present mode; "
                             "presenting with %s\n",
                             vsync_wanted ? "vsync" : "low latency",
                             present_mode_name(choice.mode));
            return;
        }
#endif
        if (!renderer) {
            vsync_working = false;
            return;
        }
        bool done = SDL_SetRenderVSync(renderer, vsync_wanted ? 1 : SDL_RENDERER_VSYNC_DISABLED);
        // (Where every refresh cannot be had, adaptive vsync: a picture in time waits for the
        // refresh, a late one is shown at once.)
        if (!done && vsync_wanted)
            done = SDL_SetRenderVSync(renderer, SDL_RENDERER_VSYNC_ADAPTIVE);
        vsync_working = vsync_wanted && done;
        if (!done)
            std::fprintf(
                stderr, "graphics: vsync %s not possible (%s); the frames are paced by the clock\n",
                vsync_wanted ? "on" : "off", SDL_GetError());
    }

    /// Makes the window's renderer, which shows the pictures made on the processor.
    bool make_renderer() {
        // (A driver the player named, by SDL_RENDER_DRIVER, is kept to. And not on Vulkan again
        // once the GPU's device has been lost.)
        const char* named = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
        const bool choose = vulkan_renderer_first && !(named && *named) && !device_lost;
        renderer =
            SDL_CreateRenderer(window, choose ? "gpu,vulkan,opengl,opengles2,software" : nullptr);
        if (renderer && (SDL_GetWindowFlags(window) & SDL_WINDOW_OPENGL))
            opengl_used = true;
        return renderer != nullptr;
    }

    /// The readout's lines, over the picture's top left corner (the bottom left on a small
    /// picture, whose top rows are the game's own readouts), in the picture's pixels.
    void draw_overlay() {
        constexpr float cell = 8; // (SDL's debug font)
        float width = 0;
        for (const auto& line : overlay)
            width = std::max(width, static_cast<float>(line.size()) * cell);
        const float high = static_cast<float>(overlay.size()) * (cell + 2) + 4;
        constexpr int small_picture = 300;
        // (In the renderer's logical units: the shape the picture is shown in.)
        const int shown_h = shape().height;
        const float top = shown_h < small_picture ? static_cast<float>(shown_h) - high - 2 : 2;
        const SDL_FRect box{2, top, width + 4, high};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 190);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        float y = top + 2;
        for (const auto& line : overlay) {
            SDL_RenderDebugText(renderer, 4, y, line.c_str());
            y += cell + 2;
        }
    }

#ifdef STARSPEED_HAVE_GPU
    /// Makes the window the GPU's own and the executor that shows frames on it, as SDL's GPU
    /// renderer has it: a swapchain of unconverted 8-bit colour (SDR: what is written is what is
    /// shown, as the window's texture was), one frame in flight. False, with the window as it was
    /// and `executor_trouble` saying why, where any of it cannot be had.
    bool take_window_for_executor() {
        if (!gpu || gpu->lost()) {
            executor_trouble = "no GPU";
            return false;
        }
        SDL_GPUDevice* device = gpu->device();
        if (!SDL_ClaimWindowForGPUDevice(device, window)) {
            executor_trouble = std::string("the window cannot be the GPU's: ") + SDL_GetError();
            return false;
        }
        window_claimed = true;
        if (!SDL_SetGPUSwapchainParameters(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                           SDL_GPU_PRESENTMODE_VSYNC)) {
            executor_trouble = std::string("the swapchain cannot be set: ") + SDL_GetError();
            release_window();
            return false;
        }
        SDL_SetGPUAllowedFramesInFlight(device, 1);
        auto made = gpu_frame_executor::create(
            device, SDL_GetGPUSwapchainTextureFormat(device, window), gpu.get());
        if (!made) {
            executor_trouble = made.error().message;
            release_window();
            return false;
        }
        executor = std::move(*made);
        executor_trouble.clear();
        return true;
    }

    /// Gives the window back from the GPU's device.
    void release_window() {
        if (window_claimed && gpu && gpu->device()) {
            SDL_WaitForGPUIdle(gpu->device());
            SDL_ReleaseWindowFromGPUDevice(gpu->device(), window);
        }
        window_claimed = false;
    }

    /// Lets the GPU go: from here on it is lost to whoever still holds it, who then draws on the
    /// processor.
    void close_gpu() {
        if (gpu)
            gpu->shut_down();
        gpu.reset();
    }

    /// The executor failed (`why`): the GPU is not drawn with again, the window is given back and
    /// gets a renderer of its own, and frames are made in software from here on.
    void executor_lost(std::string why) {
        executor.reset();
        release_window();
        executor_trouble = std::move(why);
        if (gpu)
            gpu->mark_lost();
        device_lost = true;
        renderer_again();
    }

    /// The executor cannot show a frame even as a whole picture (`why`): it is given up, and the
    /// GPU with it (there is no drawing on the GPU without the executor); the window is given back
    /// and gets a renderer of its own, and frames are made in software from here on.
    void executor_given_up(std::string why) {
        executor.reset();
        release_window();
        executor_trouble = std::move(why);
        close_gpu();
        renderer_again();
    }
#endif

    /// The renderer's device went, or the executor's: the window gets a renderer of its own (with
    /// its picture made again at the next frame), and a GPU in use is not drawn with again.
    void renderer_lost() {
#ifdef STARSPEED_HAVE_GPU
        if (executor)
            return executor_lost("the GPU's device was lost");
#endif
        renderer_again();
    }

    /// Lets the window's renderer go, and the picture's texture with it.
    void drop_renderer() {
        if (texture)
            SDL_DestroyTexture(texture);
        texture = nullptr;
        if (renderer)
            SDL_DestroyRenderer(renderer);
        renderer = nullptr;
    }

    /// The window's renderer made anew (its picture made again at the next frame).
    void renderer_again() {
        drop_renderer();
        if (make_renderer())
            apply_shape();
        apply_vsync();
        window_changed = true;
    }
};

namespace {

/// Called by SDL as each event comes, before it is queued (on whichever thread it comes on).
bool SDLCALL see_quit(void* user, SDL_Event* e) {
    auto* const p = static_cast<sdl_platform::impl*>(user);
    if (e->type == SDL_EVENT_QUIT)
        p->close_asked = true;
    else if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat && e->key.key == SDLK_Q &&
             (e->key.mod & SDL_KMOD_ALT))
        p->keys_asked = true;
    return true;
}

// Called by SDL on its audio thread whenever the device wants more data.
void SDLCALL audio_callback(void* user, SDL_AudioStream* stream, int additional, int /*total*/) {
    auto* p = static_cast<sdl_platform::impl*>(user);
    if (additional <= 0)
        return;
    const auto samples =
        static_cast<std::size_t>(additional) / sizeof(std::int16_t) & ~std::size_t{1};
    if (samples == 0)
        return;
    p->scratch.assign(samples, 0);
    if (auto* src = p->source.load())
        src->render(p->scratch, p->sample_rate);
    const float vol = p->volume.load();
    if (vol != 1.0f) {
        for (auto& s : p->scratch)
            s = static_cast<std::int16_t>(static_cast<float>(s) * vol);
    }
    SDL_PutAudioStreamData(stream, p->scratch.data(),
                           static_cast<int>(p->scratch.size() * sizeof(std::int16_t)));
}

bool on_wayland() {
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver && std::string_view(driver) == "wayland";
}

/// A Vulkan device that is not the processor's: a renderer on one without hardware would present
/// slower than OpenGL does.
bool hardware_vulkan() {
#if defined(STARSPEED_HAVE_GPU) && SDL_VERSION_ATLEAST(3, 4, 0)
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
    SDL_SetBooleanProperty(
        props, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_REQUIRE_HARDWARE_ACCELERATION_BOOLEAN, true);
    SDL_SetStringProperty(props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, "vulkan");
    const bool found = SDL_GPUSupportsProperties(props);
    SDL_DestroyProperties(props);
    return found;
#else
    return false;
#endif
}

} // namespace

sdl_platform::sdl_platform() : impl_(std::make_unique<impl>()) {}

sdl_platform::~sdl_platform() {
    SDL_RemoveEventWatch(&see_quit, impl_.get());
    if (impl_->audio)
        SDL_DestroyAudioStream(impl_->audio); // stops the callback first
    for (auto& [id, pad] : impl_->pads)
        SDL_CloseGamepad(pad);
    if (impl_->texture)
        SDL_DestroyTexture(impl_->texture);
    if (impl_->renderer)
        SDL_DestroyRenderer(impl_->renderer);
#ifdef STARSPEED_HAVE_GPU
    // (The executor and the window's claim before the device goes.)
    if (impl_->gpu && impl_->gpu->device())
        SDL_WaitForGPUIdle(impl_->gpu->device());
    impl_->executor.reset();
    impl_->release_window();
    // (Painters may hold it on, lost.)
    if (impl_->gpu)
        impl_->gpu->shut_down();
    impl_->gpu.reset();
#endif
    if (impl_->window)
        SDL_DestroyWindow(impl_->window);
    SDL_Quit();
}

core::result<std::unique_ptr<sdl_platform>> sdl_platform::create(const platform_config& c) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        return fail(errc::io, core::tr("sdl_platform.sdl_init", {SDL_GetError()}));
    }
    std::unique_ptr<sdl_platform> p(new sdl_platform);
    auto& i = *p->impl_;
    SDL_AddEventWatch(&see_quit, &i);
    i.sample_rate = c.sample_rate;
    i.logical_w = c.logical_width;
    i.logical_h = c.logical_height;
    i.scaling = c.scaling;
    i.four_by_three = c.four_by_three;
    i.picture_w = c.logical_width;
    i.picture_h = c.logical_height;
    // (Asked before there is a window or a device: NVIDIA's driver was seen to crash at a later
    // swapchain where the question was put while the window had one.)
    i.vulkan_renderer_first = c.executor_switchable && on_wayland() && hardware_vulkan();

    // (The path is chosen before the window is made: a GPU first, if asked for.)
#ifdef STARSPEED_HAVE_GPU
    if (c.gpu) {
        if (auto gpu = sdl_gpu_surface::create())
            i.gpu = std::move(*gpu);
        else
            i.gpu_trouble = gpu.error().message;
    }
#else
    if (c.gpu)
        i.gpu_trouble = "gpu: no Vulkan device: this build has no GPU path";
#endif
    SDL_WindowFlags flags = c.fullscreen ? SDL_WINDOW_FULLSCREEN : 0;
    flags |= SDL_WINDOW_RESIZABLE;
    // (A multiple of the shape the picture is shown in, no larger than the display holds: a scale
    // saved for one shape may not fit in the other, 320 x 240 being taller than 320 x 200.)
    const auto shown = shown_shape(c.logical_width, c.logical_height, c.four_by_three);
    SDL_Rect room{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room))
        room = {};
    const int scale = fitting_scale(c.scale, shown.width, shown.height, room.w, room.h);
    const auto extent = window_size(shown.width, shown.height, scale, c.percent);
    window_extent wanted = extent;
    if (c.window_width > 0 && c.window_height > 0) {
        wanted = {c.window_width, c.window_height};
        if (c.window_width > room.w || c.window_height > room.h)
            flags |= SDL_WINDOW_FULLSCREEN;
    }
    i.window = SDL_CreateWindow(c.title.c_str(), wanted.width, wanted.height, flags);
    if (!i.window)
        return fail(errc::io, core::tr("sdl_platform.sdl_createwindow", {SDL_GetError()}));
#ifdef STARSPEED_HAVE_GPU
    // (The window is the GPU's, with no renderer, where the GPU is asked for and its executor can
    // be had. Where it cannot, the device is let go: nothing is drawn on it without the executor.)
    const bool on_gpu = c.gpu && i.take_window_for_executor();
    if (!on_gpu)
        i.close_gpu();
#else
    const bool on_gpu = false;
    if (c.gpu)
        i.executor_trouble = i.gpu_trouble;
#endif
    if (!on_gpu) {
        if (!i.make_renderer())
            return fail(errc::io, core::tr("sdl_platform.sdl_createrenderer", {SDL_GetError()}));
        i.apply_shape();
    }
    i.vsync_wanted = c.vsync;
    i.apply_vsync();

    if (c.sound) {
        SDL_AudioSpec spec{SDL_AUDIO_S16, 2, c.sample_rate};
        if (SDL_InitSubSystem(SDL_INIT_AUDIO))
            i.audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                                audio_callback, p->impl_.get());
        if (i.audio)
            SDL_ResumeAudioStreamDevice(i.audio);
        else
            std::fputs(core::tr("sdl_platform.warning_no_sound", {SDL_GetError()}).c_str(), stderr);
    }
    return p;
}

core::result<void> write_frame(SDL_Texture* texture, const content::image& frame) {
    if (!texture)
        return fail(errc::invalid, core::tr("sdl_platform.no_texture_write_picture_into"));
    void* pixels = nullptr;
    int pitch = 0;
    if (frame.valid() && frame.format == content::pixel_format::rgba8) {
        // (Handed to SDL as it is. Written row by row into the locked texture it was measured
        // slower on SDL's GPU renderer than this, whose own copy is the only one.)
        if (!SDL_UpdateTexture(texture, nullptr, frame.pixels.data(), frame.width * 4))
            return fail(errc::io, core::tr("sdl_platform.sdl_updatetexture", {SDL_GetError()}));
    } else if (frame.valid() && frame.pal && SDL_LockTexture(texture, nullptr, &pixels, &pitch)) {
        // (Locked, the texture's memory is written whole: every row of the picture.)
        auto written = content::write_rgba(frame, static_cast<std::uint8_t*>(pixels),
                                           static_cast<std::size_t>(std::max(0, pitch)));
        SDL_UnlockTexture(texture);
        if (!written)
            return written;
    } else {
        core::stage_scope converting(core::stage::to_rgba);
        auto rgba = content::to_rgba(frame);
        converting.end();
        if (!rgba)
            return std::unexpected(rgba.error());
        if (!SDL_UpdateTexture(texture, nullptr, rgba->pixels.data(), rgba->width * 4))
            return fail(errc::io, core::tr("sdl_platform.sdl_updatetexture", {SDL_GetError()}));
    }
    core::count_uploaded(static_cast<std::uint64_t>(std::max(0, frame.width)) *
                         static_cast<std::uint64_t>(std::max(0, frame.height)) * 4);
    return {};
}

namespace {

/// The pointer held at the same place of the picture when it changes size (`width` x `height`
/// from `picture_w` x `picture_h`), and those its size from here on.
void resize_picture(sdl_platform::impl& i, int width, int height);

} // namespace

core::result<void> sdl_platform::present(const content::image& frame) {
    // (The picture goes into the texture as it is: no RGBA copy of it is made first.)
    if (!frame.valid())
        return fail(errc::invalid, core::tr("sdl_platform.image_pixel_data_does_not"));
    if (frame.format != content::pixel_format::rgba8 && !frame.pal)
        return fail(errc::invalid, core::tr("sdl_platform.image_indexed_image_has_no"));
    auto& i = *impl_;
#ifdef STARSPEED_HAVE_GPU
    if (i.executor) {
        // (A whole picture, as a frame of it alone.)
        render::frame whole;
        whole.picture = &frame;
        whole.width = frame.width;
        whole.height = frame.height;
        if (frame.pal)
            whole.palette = *frame.pal;
        return present_frame(whole);
    }
#endif
    const core::stage_scope timed(core::stage::present);
    if (!i.renderer)
        return fail(errc::io, core::tr("sdl_platform.no_renderer_window"));
    if (!i.texture || i.texture_w != frame.width || i.texture_h != frame.height) {
        if (i.texture)
            SDL_DestroyTexture(i.texture);
        i.texture = SDL_CreateTexture(i.renderer, SDL_PIXELFORMAT_RGBA32,
                                      SDL_TEXTUREACCESS_STREAMING, frame.width, frame.height);
        if (!i.texture)
            return fail(errc::io, core::tr("sdl_platform.sdl_createtexture", {SDL_GetError()}));
        i.apply_scale_mode();
        i.texture_w = frame.width;
        i.texture_h = frame.height;
    }
    if (frame.width != i.picture_w || frame.height != i.picture_h) {
        resize_picture(i, frame.width, frame.height);
        if (!i.apply_shape())
            return fail(errc::io, core::tr("sdl_platform.sdl_setrenderlogicalpresentation",
                                           {SDL_GetError()}));
    }
    {
        const core::stage_scope uploading(core::stage::upload);
        if (auto written = write_frame(i.texture, frame); !written)
            return written;
    }
    // (The clear fills the whole window, the bars round the picture too, in the draw colour, which
    // the overlay leaves white: black, whatever was drawn before.)
    SDL_SetRenderDrawColor(i.renderer, 0, 0, 0, 255);
    SDL_RenderClear(i.renderer);
    SDL_RenderTexture(i.renderer, i.texture, nullptr, nullptr);
    if (!i.overlay.empty())
        i.draw_overlay();
    if (!SDL_RenderPresent(i.renderer))
        ++i.present_faults;
    return {};
}

namespace {

void resize_picture(sdl_platform::impl& i, int width, int height) {
    // (A held pointer stays where it was of the picture.)
    i.pointer_x *= static_cast<float>(width) / static_cast<float>(i.picture_w);
    i.pointer_y *= static_cast<float>(height) / static_cast<float>(i.picture_h);
    i.picture_w = width;
    i.picture_h = height;
}

} // namespace

#ifdef STARSPEED_HAVE_GPU
namespace {

/// What became of a frame given to the executor.
enum class on_gpu { shown, refused, lost };

/// Shows the executor's picture on the window with the commands in `cmd`, which are handed over:
/// shown, or lost.
on_gpu show_picture(sdl_platform::impl& i, SDL_GPUCommandBuffer* cmd);

/// Has the executor make `frame`'s picture and show it on the window: shown; refused (a frame it
/// cannot take: nothing is shown, the executor goes on); or lost (the device failed: the window
/// has a renderer of its own now).
on_gpu show_on_gpu(sdl_platform::impl& i, const render::frame& frame) {
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(i.gpu->device());
    if (!cmd) {
        i.executor_lost(std::string("no command buffer: ") + SDL_GetError());
        return on_gpu::lost;
    }
    if (auto composed = i.executor->compose(cmd, frame); !composed) {
        SDL_CancelGPUCommandBuffer(cmd);
        if (composed.error().code == errc::invalid) {
            i.executor->forget();
            return on_gpu::refused;
        }
        i.executor_lost(composed.error().message);
        return on_gpu::lost;
    }
    return show_picture(i, cmd);
}

on_gpu show_picture(sdl_platform::impl& i, SDL_GPUCommandBuffer* cmd) {
    const int width = i.executor->width(), height = i.executor->height();
    if (width != i.picture_w || height != i.picture_h)
        resize_picture(i, width, height);
    const core::stage_scope presenting(core::stage::frame_present);
    SDL_GPUTexture* target = nullptr;
    Uint32 target_w = 0, target_h = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, i.window, &target, &target_w, &target_h)) {
        SDL_CancelGPUCommandBuffer(cmd);
        i.executor_lost(std::string("no swapchain picture: ") + SDL_GetError());
        return on_gpu::lost;
    }
    core::result<void> shown;
    // (None while the window cannot be shown: the frame's work is handed over all the same.)
    if (target) {
        if (i.overlay_stale) {
            i.overlay_shown = overlay_picture(i.overlay);
            i.overlay_stale = false;
        }
        shown = i.executor->show(cmd, target, static_cast<int>(target_w),
                                 static_cast<int>(target_h), i.scaling, i.overlay_shown,
                                 overlay_top(height, i.overlay_shown.height), i.shape());
    }
    const bool submitted = SDL_SubmitGPUCommandBuffer(cmd);
    if (!shown) {
        i.executor_lost(shown.error().message);
        return on_gpu::lost;
    }
    if (!submitted) {
        i.executor_lost(std::string("the frame was not handed over: ") + SDL_GetError());
        return on_gpu::lost;
    }
    return on_gpu::shown;
}

} // namespace
#endif

core::result<void> sdl_platform::present_frame(const render::frame& frame) {
    auto& i = *impl_;
    // (Where the executor does not make the frame, the layer's passes are drawn before it is made
    // in software, whatever becomes of it after: a pass the GPU draws holds the device's meshes
    // and pictures by number, and one left on the layer would be drawn when the renderer next
    // makes its frame whole, after the ticks and perhaps a screen change. Where they were drawn
    // already, nothing more is drawn or counted. The executor draws them itself, on the GPU where
    // it can; those are left on the layer, to be drawn on the processor only if the renderer
    // makes that frame whole.)
#ifdef STARSPEED_HAVE_GPU
    if (i.executor) {
        const auto done = show_on_gpu(i, frame);
        if (done == on_gpu::shown)
            return {};
        render::draw_layer_passes(frame);
        if (done == on_gpu::refused) {
            // (A frame the executor cannot take is made in software and shown as a whole picture
            // through it: the window is the GPU's, with no renderer.)
            render::execute_software(frame, i.fallback);
            render::frame whole;
            whole.picture = &i.fallback;
            whole.width = i.fallback.width;
            whole.height = i.fallback.height;
            const auto again = show_on_gpu(i, whole);
            if (again == on_gpu::shown)
                return {};
            // (Refused even so, as a picture larger than the executor's textures can be: the
            // executor is given up, and the GPU with it, and the picture made shown on the
            // window's own renderer, as where the GPU is lost.)
            if (again == on_gpu::refused)
                i.executor_given_up("the executor cannot show a picture of " +
                                    std::to_string(i.fallback.width) + " x " +
                                    std::to_string(i.fallback.height) + " pixels");
            return present(i.fallback);
        }
    }
#endif
    // (Made in software: where the executor is not in use, or failed on this frame.)
    render::draw_layer_passes(frame);
    render::execute_software(frame, i.fallback);
    return present(i.fallback);
}

core::result<void> sdl_platform::present_again() {
    auto& i = *impl_;
#ifdef STARSPEED_HAVE_GPU
    if (i.executor) {
        if (!i.executor->picture())
            return {};
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(i.gpu->device());
        if (!cmd)
            i.executor_lost(std::string("no command buffer: ") + SDL_GetError());
        else
            show_picture(i, cmd);
        return {}; // (lost: the next frame is made in software, and its picture shown)
    }
#endif
    const core::stage_scope timed(core::stage::present);
    if (!i.renderer || !i.texture)
        return {};
    SDL_SetRenderDrawColor(i.renderer, 0, 0, 0, 255);
    SDL_RenderClear(i.renderer);
    SDL_RenderTexture(i.renderer, i.texture, nullptr, nullptr);
    if (!i.overlay.empty())
        i.draw_overlay();
    if (!SDL_RenderPresent(i.renderer))
        ++i.present_faults;
    return {};
}

bool sdl_platform::use_executor(bool on) {
    auto& i = *impl_;
#ifdef STARSPEED_HAVE_GPU
    if (on == (i.executor != nullptr))
        return true;
    if (!on) {
        SDL_WaitForGPUIdle(i.gpu->device());
        i.executor.reset();
        i.release_window();
        i.close_gpu();
        i.executor_trouble.clear();
        i.renderer_again();
        return i.renderer != nullptr;
    }
    if (i.opengl_used && on_wayland()) {
        i.executor_trouble = "the window has been drawn with OpenGL, and on Wayland the gpu can "
                             "have it only from the next start";
        return false;
    }
    // (The window has one or the other: its renderer goes first, and comes back where the executor
    // cannot be had. It goes before a device is opened, too: a renderer may be on a device of its
    // own, and on Wayland NVIDIA's driver crashes making the swapchain of a device that was opened
    // while such a renderer was still there.)
    i.drop_renderer();
    // (A GPU that was lost is let go, and one opened anew.)
    i.close_gpu();
    auto made = sdl_gpu_surface::create();
    if (!made) {
        i.gpu_trouble = i.executor_trouble = made.error().message;
        i.renderer_again();
        return false;
    }
    i.gpu = std::move(*made);
    i.gpu_trouble.clear();
    i.device_lost = false;
    if (!i.take_window_for_executor()) {
        const auto why = i.executor_trouble;
        i.close_gpu();
        i.renderer_again();
        i.executor_trouble = why;
        return false;
    }
    i.overlay_stale = true;
    i.apply_vsync();
    i.window_changed = true;
    return true;
#else
    if (on)
        i.executor_trouble = "this build has no GPU path";
    return !on;
#endif
}

bool sdl_platform::gpu_likely() {
#ifdef STARSPEED_HAVE_GPU
    return SDL_GPUSupportsShaderFormats(SDL_GPU_SHADERFORMAT_SPIRV, "vulkan");
#else
    return false;
#endif
}

picture_size sdl_platform::shown_size() const {
    const auto& i = *impl_;
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(i.window, &w, &h);
    const auto shown = shown_shape(i.logical_w, i.logical_h, i.four_by_three);
    const auto r = letterbox(w, h, shown.width, shown.height);
    return {static_cast<int>(r.w), static_cast<int>(r.h)};
}

bool sdl_platform::executor_active() const {
#ifdef STARSPEED_HAVE_GPU
    return impl_->executor != nullptr;
#else
    return false;
#endif
}

std::string sdl_platform::executor_trouble() const {
    return impl_->executor_trouble;
}

std::string sdl_platform::gpu_trouble() const {
    return impl_->gpu_trouble;
}

void sdl_platform::set_overlay(std::vector<std::string> lines) {
#ifdef STARSPEED_HAVE_GPU
    if (lines != impl_->overlay)
        impl_->overlay_stale = true;
#endif
    impl_->overlay = std::move(lines);
}

bool sdl_platform::gpu_lost() const {
    return impl_->device_lost;
}

std::shared_ptr<render::gpu_surface> sdl_platform::gpu() const {
#ifdef STARSPEED_HAVE_GPU
    if (!impl_->executor)
        return nullptr;
    return impl_->gpu;
#else
    return nullptr;
#endif
}

bool sdl_platform::poll(std::vector<input::input_event>& out) {
    using input::input_event;
    auto& i = *impl_;
    bool keep_running = true;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
            keep_running = false;
            break;
        case SDL_EVENT_RENDER_DEVICE_RESET:
            // (What its textures held is gone: the picture's is made again at the next frame.)
            if (i.texture)
                SDL_DestroyTexture(i.texture);
            i.texture = nullptr;
#ifdef STARSPEED_HAVE_GPU
            if (i.executor)
                i.executor->forget();
#endif
            i.window_changed = true;
            break;
        case SDL_EVENT_RENDER_TARGETS_RESET:
        case SDL_EVENT_WINDOW_SHOWN:
        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
        case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
            // (What was presented may be gone, or shown at another size: it is presented again.)
            i.window_changed = true;
            break;
        case SDL_EVENT_RENDER_DEVICE_LOST:
            i.renderer_lost();
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            out.push_back({input_event::kind::button, make_code("key", SDL_GetKeyName(e.key.key)),
                           e.type == SDL_EVENT_KEY_DOWN, 0, 0, e.key.repeat});
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const char* name = e.button.button == SDL_BUTTON_LEFT     ? "left"
                               : e.button.button == SDL_BUTTON_RIGHT  ? "right"
                               : e.button.button == SDL_BUTTON_MIDDLE ? "middle"
                                                                      : "other";
            out.push_back({input_event::kind::button, make_code("mouse", name),
                           e.type == SDL_EVENT_MOUSE_BUTTON_DOWN, 0, 0});
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL:
            // Each notch is its code pressed and let go at once.
            wheel_events(i.wheel_rest,
                         e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y, out);
            break;
        case SDL_EVENT_MOUSE_MOTION: {
            if (i.captured) {
                // Held by the window: only the motion counts, in pixels of the picture.
                // (The window's points to a unit of the shape shown, and that to the picture's
                // pixels: the same scale both ways where the shape is the picture's own.)
                int w = 0, h = 0;
                SDL_GetWindowSize(i.window, &w, &h);
                const auto s = i.shape();
                const float scale = w > 0 && h > 0 ? std::min(static_cast<float>(w) / s.width,
                                                              static_cast<float>(h) / s.height)
                                                   : 1.0f;
                float dx = e.motion.xrel / scale, dy = e.motion.yrel / scale;
                i.shape_to_picture(dx, dy);
                i.pointer_x += dx;
                i.pointer_y += dy;
            } else if (i.renderer) {
                SDL_RenderCoordinatesFromWindow(i.renderer, e.motion.x, e.motion.y, &i.pointer_x,
                                                &i.pointer_y);
                i.shape_to_picture(i.pointer_x, i.pointer_y);
            } else {
                // (The window is the GPU's: the picture is placed as the renderer places it.)
                int w = 0, h = 0, pw = 0, ph = 0;
                SDL_GetWindowSize(i.window, &w, &h);
                SDL_GetWindowSizeInPixels(i.window, &pw, &ph);
                const auto s = i.shape();
                window_to_picture(e.motion.x, e.motion.y, w, h, pw, ph, i.picture_w, i.picture_h,
                                  i.pointer_x, i.pointer_y, s.width, s.height);
            }
            out.push_back({input_event::kind::pointer,
                           {},
                           false,
                           static_cast<int>(std::floor(i.pointer_x)),
                           static_cast<int>(std::floor(i.pointer_y))});
            break;
        }
        case SDL_EVENT_GAMEPAD_ADDED:
            if (SDL_Gamepad* g = SDL_OpenGamepad(e.gdevice.which))
                i.pads[e.gdevice.which] = g;
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (auto it = i.pads.find(e.gdevice.which); it != i.pads.end()) {
                SDL_CloseGamepad(it->second);
                i.pads.erase(it);
                // (What it held is let go.)
                for (const int axis : {2, 3, 4, 5})
                    axis_events(i.pushes[e.gdevice.which], axis, 0, out);
                i.pushes.erase(e.gdevice.which);
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (const auto name = pad_button_name(e.gbutton.button); !name.empty()) {
                out.push_back({input_event::kind::button, make_code("pad", name),
                               e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN, 0, 0});
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
                // The left stick as a signed byte each way (what the original's joystick routine
                // gives).
                (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX ? i.stick_x : i.stick_y) =
                    e.gaxis.value / 256;
                out.push_back({input_event::kind::stick, {}, false, i.stick_x, i.stick_y});
            } else {
                // The right stick and the triggers count as buttons.
                axis_events(i.pushes[e.gaxis.which], e.gaxis.axis, e.gaxis.value, out);
            }
            break;
        default:
            break;
        }
    }
    i.keys_asked = false; // (the game answers them)
    // (A queue that was full, as after a long wait, may have dropped the event itself.)
    return keep_running && !i.close_asked;
}

bool sdl_platform::quit_asked(bool by_keys) {
    SDL_PumpEvents();
    return impl_->close_asked || (by_keys && impl_->keys_asked);
}

void sdl_platform::set_mouse_captured(bool captured) {
    auto& i = *impl_;
    if (captured == i.captured)
        return;
    i.captured = captured;
    SDL_SetWindowRelativeMouseMode(i.window, captured);
}

void sdl_platform::place_pointer(int x, int y) {
    auto& i = *impl_;
    float wx = 0, wy = 0;
    if (i.renderer) {
        float sx = static_cast<float>(x), sy = static_cast<float>(y);
        i.picture_to_shape(sx, sy);
        if (!SDL_RenderCoordinatesToWindow(i.renderer, sx, sy, &wx, &wy))
            return;
    } else {
        int w = 0, h = 0, pw = 0, ph = 0;
        SDL_GetWindowSize(i.window, &w, &h);
        SDL_GetWindowSizeInPixels(i.window, &pw, &ph);
        const auto s = i.shape();
        picture_to_window(static_cast<float>(x), static_cast<float>(y), w, h, pw, ph, i.picture_w,
                          i.picture_h, wx, wy, s.width, s.height);
    }
    // Once while still held, which says where it is to reappear; once more when free.
    if (i.captured) {
        SDL_WarpMouseInWindow(i.window, wx, wy);
        set_mouse_captured(false);
    }
    SDL_WarpMouseInWindow(i.window, wx, wy);
    i.pointer_x = static_cast<float>(x);
    i.pointer_y = static_cast<float>(y);
    SDL_PumpEvents();
    SDL_FlushEvent(SDL_EVENT_MOUSE_MOTION);
}

void sdl_platform::set_audio_source(audio::audio_source* source) {
    impl_->source.store(source);
    if (!impl_->audio)
        return;
    // The callback may be mid-render; locking the stream waits for it to finish.
    SDL_LockAudioStream(impl_->audio);
    SDL_UnlockAudioStream(impl_->audio);
}

void sdl_platform::set_volume(double volume) {
    impl_->volume.store(static_cast<float>(volume < 0 ? 0 : volume > 1 ? 1 : volume));
}

void sdl_platform::set_window(int scale, bool fullscreen, int percent) {
    auto& i = *impl_;
    SDL_SetWindowFullscreen(i.window, fullscreen);
    if (!fullscreen) {
        // (No larger than the window's display holds, in the shape shown: see `create`.)
        const auto shown = shown_shape(i.logical_w, i.logical_h, i.four_by_three);
        SDL_Rect room{};
        if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(i.window), &room))
            room = {};
        const auto extent =
            window_size(shown.width, shown.height,
                        fitting_scale(scale, shown.width, shown.height, room.w, room.h), percent);
        SDL_SetWindowSize(i.window, extent.width, extent.height);
    }
}

void sdl_platform::set_scaling(picture_scaling scaling) {
    auto& i = *impl_;
    if (scaling == i.scaling)
        return;
    i.scaling = scaling;
    i.apply_scale_mode();
    i.window_changed = true;
}

void sdl_platform::set_aspect(bool four_by_three) {
    auto& i = *impl_;
    if (four_by_three == i.four_by_three)
        return;
    i.four_by_three = four_by_three;
    i.apply_shape();
    i.window_changed = true;
}

int sdl_platform::largest_percent() const {
    const auto& i = *impl_;
    SDL_Rect room{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(i.window), &room))
        return 100;
    const auto shown = shown_shape(i.logical_w, i.logical_h, i.four_by_three);
    return platform::largest_percent(shown.width, shown.height, room.w, room.h);
}

int sdl_platform::largest_scale() const {
    const auto& i = *impl_;
    SDL_Rect room{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(i.window), &room))
        return 1;
    const auto shown = shown_shape(i.logical_w, i.logical_h, i.four_by_three);
    const int fits = std::min(room.w / shown.width, room.h / shown.height);
    return std::clamp(fits, 1, 16);
}

bool sdl_platform::set_vsync(bool on) {
    auto& i = *impl_;
    i.vsync_wanted = on;
    i.apply_vsync();
    return i.vsync_working == on;
}

bool sdl_platform::vsync_working() const {
    return impl_->vsync_working;
}

std::uint64_t sdl_platform::present_faults() const {
    return impl_->present_faults;
}

std::uint64_t sdl_platform::refresh_interval_ns() const {
    const auto& i = *impl_;
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(i.window));
    if (!mode || mode->refresh_rate_numerator <= 0 || mode->refresh_rate_denominator <= 0)
        return 0;
    return static_cast<std::uint64_t>(1'000'000'000LL * mode->refresh_rate_denominator /
                                      mode->refresh_rate_numerator);
}

bool sdl_platform::window_visible() const {
    const SDL_WindowFlags flags = SDL_GetWindowFlags(impl_->window);
    return (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)) == 0;
}

bool sdl_platform::window_focused() const {
    return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

window_report sdl_platform::report() const {
    const auto& i = *impl_;
    window_report out;
    SDL_GetWindowSize(i.window, &out.width, &out.height);
    SDL_GetWindowSizeInPixels(i.window, &out.pixel_width, &out.pixel_height);
    out.fullscreen = (SDL_GetWindowFlags(i.window) & SDL_WINDOW_FULLSCREEN) != 0;
    if (const SDL_DisplayMode* mode =
            SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(i.window))) {
        const float density = mode->pixel_density > 0 ? mode->pixel_density : 1.0f;
        out.display_width = static_cast<int>(std::lround(static_cast<float>(mode->w) * density));
        out.display_height = static_cast<int>(std::lround(static_cast<float>(mode->h) * density));
        // (A desktop that scales for windows of its own units tells it in the mode's density,
        // one that leaves it to the program in the display's content scale.)
        out.display_scale = density > 1.0f
                                ? density
                                : SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(i.window));
        // (A window that did not ask for the display's own pixels is enlarged by a desktop that
        // counts in units of its own.)
        if (density > 1.0f && out.width > 0 && out.pixel_width > 0)
            out.desktop_zoom = static_cast<double>(density) * out.width / out.pixel_width;
    }
    if (const auto interval = refresh_interval_ns())
        out.refresh_hz = 1e9 / static_cast<double>(interval);
    if (const char* driver = SDL_GetCurrentVideoDriver())
        out.video_driver = driver;
#ifdef STARSPEED_HAVE_GPU
    if (i.executor) {
        out.presenter = "executor, " + i.present_mode_told;
        return out;
    }
#endif
    if (const char* name = i.renderer ? SDL_GetRendererName(i.renderer) : nullptr)
        out.presenter = std::string(name) + " renderer";
    return out;
}

bool sdl_platform::take_window_changed() {
    return std::exchange(impl_->window_changed, false);
}

std::uint64_t sdl_platform::now_ns() const {
    return SDL_GetTicksNS();
}

} // namespace starspeed::platform
