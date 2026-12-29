#pragma once

#include "audio/audio_source.h"
#include "content/content.h"
#include "core/error.h"
#include "core/layout.h"
#include "input/input.h"
#include "platform/letterbox.h"
#include "render/frame.h"
#include "render/gpu_surface.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::platform {

struct platform_config {
    std::string title = "starspeed";
    int logical_width =
        core::layout_space::default_width; ///< the game's own size, which windows are multiples of
    int logical_height = core::layout_space::default_height;
    int scale = 3; ///< initial window size as a multiple of the game's size
    int percent =
        0; ///< above 0: the window is this percent of the game's size instead (see `window_size.h`)
    /// How the picture is scaled to the window: by repeating pixels (the nearest pixel, the
    /// default), sharp-bilinear, or with a linear filter (a picture shown at half size is the mean
    /// of each block of four pixels). See `set_scaling`.
    picture_scaling scaling = picture_scaling::nearest;
    /// A picture of 320 x 200 is shown 4:3 (its pixels taller than wide, as on the displays the
    /// original games were made for), and the window is sized to that shape. See `set_aspect`.
    bool four_by_three = false;
    bool fullscreen = false;
    int sample_rate = 44100;
    bool sound = true; ///< open an audio device (without one, or if none can be had, the game is silent)
    /// Have the GPU make the pictures (Vulkan): a GPU is opened, the window is its own (its
    /// swapchain) and frames told in their layers are made on it (`present_frame`: the GPU
    /// executor), the mesh painters drawing on the same device (`gpu()`). Chosen before the window
    /// is made. Where the GPU cannot be had, the window cannot be had for it or the executor not
    /// made, the game goes on without any of it: `gpu()` is null and everything is drawn on the
    /// processor (`executor_trouble` says why).
    bool gpu = false;
    /// Presents wait for the display's refresh (vsync); false: they do not (the low-latency
    /// choice: mailbox or immediate, which may tear).
    bool vsync = true;
    /// Above 0 (both): the window is made this size in place of a multiple of the game's, or, where
    /// the display has no room for it, filling the display.
    int window_width = 0;
    int window_height = 0;
    /// `use_executor` may be called while the window is open. On Wayland a window that has been
    /// drawn with OpenGL cannot become the GPU's, so where this is set and there is a hardware
    /// Vulkan device, the window's own renderer is made on Vulkan there.
    bool executor_switchable = true;
};

/// What the window and its display are, as far as the system tells.
struct window_report {
    int width = 0, height = 0;                 ///< the window, in the desktop's units
    int pixel_width = 0, pixel_height = 0;     ///< and in pixels
    int display_width = 0, display_height = 0; ///< the display's mode, in pixels
    double display_scale = 0;                  ///< the desktop's scaling (0: not told)
    /// How much the desktop itself enlarges the window's pixels to show them (1: each is one of
    /// the display's).
    double desktop_zoom = 1;
    double refresh_hz = 0; ///< (0: not told)
    bool fullscreen = false;
    std::string video_driver; ///< SDL's: "wayland", "x11", "windows", ...
    /// What presents the pictures: the GPU executor's present mode, else the window renderer's
    /// name.
    std::string presenter;
};

/// The operating-system side of the game, on SDL3: one window showing the
/// game's picture, keyboard / mouse / gamepad input, and an audio output.
///
/// This is the only code in the engine that includes SDL headers. The picture
/// is scaled to fit the window with its shape preserved (its own, or 4:3 for
/// a 320 x 200 picture with the aspect corrected) and, unless the scaling
/// says otherwise, nearest-neighbour sampling, so the pixels stay crisp.
class sdl_platform {
public:
    /// Initialises SDL and opens the window and, if asked for, the audio device. An audio device that cannot
    /// be opened is warned about and done without.
    /// Set SDL_VIDEODRIVER=dummy / SDL_AUDIODRIVER=dummy for headless runs.
    static core::result<std::unique_ptr<sdl_platform>> create(const platform_config& config);
    ~sdl_platform();
    sdl_platform(const sdl_platform&) = delete;
    sdl_platform& operator=(const sdl_platform&) = delete;

    /// Shows an image (any size; indexed images must carry a palette). From here on pointer
    /// positions are told in its pixels.
    core::result<void> present(const content::image& frame);

    /// Shows the picture of a frame told in its layers, made by the GPU executor while it is in
    /// use (`executor_active`), else made in software (`render::execute_software`) and presented
    /// as `present` does. The frame's layer has its passes drawn first, where they are not yet,
    /// whichever way the frame is then made (none is left for a later tick). A frame the executor
    /// cannot take is made in software and shown through it as a whole picture; where it cannot
    /// show that either, the executor is given up and the GPU with it (`executor_active` false,
    /// `executor_trouble` saying why, `gpu()` null and whoever held it finds it lost) and the
    /// window gets a renderer of its own. Should the GPU fail on the way, the same happens and
    /// `gpu_lost` says so; this frame and those after are made in software. From here on pointer positions
    /// are told in the picture's pixels.
    core::result<void> present_frame(const render::frame& frame);

    /// The presents the window's renderer has refused since the window opened (`present` and the
    /// others do not fail over them).
    std::uint64_t present_faults() const;

    /// Shows the last picture again as it was made (nothing where none was shown). Where the GPU
    /// executor made it, nothing is sent or drawn anew.
    core::result<void> present_again();

    /// Has the GPU executor make the pictures from the next present on (true), or the window's own
    /// renderer again (false), while the game runs. Turned on, the GPU is opened where it is not
    /// yet; where it or the executor cannot be had, the window is as it was and `executor_trouble`
    /// says why. (On Wayland it cannot be had once the window has been drawn with OpenGL: see
    /// `platform_config::executor_switchable`.) Turned off, the GPU is closed again
    /// (`gpu()` null; one held elsewhere is lost from then on). Returns whether the pictures are
    /// now made as asked.
    bool use_executor(bool on);

    /// Whether a GPU could be opened, as far as can be told without opening one (it may take some
    /// tenths of a second to find out).
    static bool gpu_likely();

    /// How large a picture of the game's own size is shown in the window now, in the display's
    /// pixels (the window without its bars).
    picture_size shown_size() const;

    /// Whether the GPU executor makes the pictures now: it was asked for, had the window, and has
    /// not failed.
    bool executor_active() const;
    /// Why the GPU executor was asked for and is not in use (empty while it is, or when it was not
    /// asked for).
    std::string executor_trouble() const;

    /// Collects pending input into `out` (appending). Pointer positions are in pixels of the
    /// picture shown (the game's size, before one has been). @return false once the user asked to
    /// quit.
    bool poll(std::vector<input::input_event>& out);

    /// Whether the user has asked to quit since, for a script that holds the game up between two
    /// calls of `poll`: the window was closed or, where `by_keys`, Alt-Q pressed (which the game
    /// would answer with a question, were it not held up). Every event stays for `poll`, in its
    /// order. On the thread `poll` is called on.
    bool quit_asked(bool by_keys);
    /// How long a script holds the game up before Alt-Q quits it.
    static constexpr std::chrono::seconds keys_quit_after{2};

    /// Holds the mouse in the window (hidden, reporting only how far it moves) or lets it go.
    /// Pointer events keep coming in pixels of the picture either way.
    void set_mouse_captured(bool captured);

    /// Lets the mouse go (if held) and puts the pointer at a place of the picture, in its pixels.
    /// No pointer event tells of the move. (Some window systems move a pointer only as it is let
    /// go.)
    void place_pointer(int x, int y);

    /// Sets (or, with nullptr, clears) the audio source. The source must
    /// outlive its use here; clear it before destroying the source.
    void set_audio_source(audio::audio_source* source);
    void set_volume(double volume);

    /// Sizes the window to `scale` times the logical size (in the shape it is shown in: 320 x 240
    /// for 320 x 200 with the aspect corrected; `scale` held to the largest that the display
    /// holds in that shape, `fitting_scale`, as the window made at creation is), or to `percent`
    /// of it if that is above 0 (kept for when it leaves full screen), and enters or leaves full
    /// screen. The picture is shown whole in the window with bars where the shapes differ,
    /// whatever the size.
    void set_window(int scale, bool fullscreen, int percent = 0);

    /// Scales the picture to the window as `scaling` says, from the next present. The GPU
    /// executor does each of the three itself (sharp-bilinear in a shader); the window's own
    /// renderer takes the nearest pixel and the linear filter as SDL has them, and sharp-bilinear
    /// as SDL's pixel-art scaling (SDL 3.4 and later; the linear filter before, or where the
    /// renderer refuses it).
    void set_scaling(picture_scaling scaling);
    /// Shows a picture of 320 x 200 in the shape 4:3 (`shown_shape`), or in its own. The window
    /// is not resized here (`set_window` sizes it to the shape); the picture is placed in it at
    /// the next present, and the pointer is told in the picture's pixels either way.
    void set_aspect(bool four_by_three);

    /// The largest such scale whose window fits on the window's display (at least 1).
    int largest_scale() const;
    /// The largest percent of the logical size whose window fits on the window's display (1 to
    /// 400).
    int largest_percent() const;

    /// The GPU, while the executor makes the pictures (null otherwise: nothing is drawn on a GPU
    /// without it). Once the device is lost, or the executor given up, one held says so
    /// (`lost()`), and its painters draw on the processor. It may be held past the platform: it is
    /// lost from then on, and does nothing.
    std::shared_ptr<render::gpu_surface> gpu() const;

    /// Whether the GPU's device failed or was lost while the window was open (false where the
    /// executor alone was given up).
    bool gpu_lost() const;

    /// Why a GPU was asked for and not had (the creation's message; empty when had or not asked
    /// for).
    std::string gpu_trouble() const;

    /// Lines of text drawn over the window's top left corner after the picture (none: nothing
    /// drawn). The picture itself is not touched.
    void set_overlay(std::vector<std::string> lines);

    /// Asks for presents that wait for the display's refresh (vsync) or for ones that do not (low
    /// latency: immediate, which may tear, where the window has it, else mailbox; see
    /// `platform/present_mode.h` for the GPU executor's swapchain, and adaptive vsync where the
    /// window's renderer cannot wait for every refresh). Returns whether the presents do as asked;
    /// where they do not wait, the caller paces them itself (`vsync_working` says so).
    bool set_vsync(bool on);
    /// Whether presents wait for the display's refresh now.
    bool vsync_working() const;
    /// The refresh interval of the window's display in nanoseconds (0 where it is not known).
    std::uint64_t refresh_interval_ns() const;
    /// Whether the window has been shown, uncovered, resized or moved to another display, or the
    /// renderer's device was reset, since the last call: the picture is to be presented again.
    bool take_window_changed();
    /// Whether the window can be seen now: not minimised, hidden or covered by other windows (a
    /// present to one that cannot may block). When it is shown again it says it has changed
    /// (`take_window_changed`).
    bool window_visible() const;
    /// Whether the window has the keyboard's focus.
    bool window_focused() const;
    window_report report() const;

    /// Wall-clock time since SDL started, in nanoseconds.
    std::uint64_t now_ns() const;

    struct impl; ///< SDL state; defined in sdl_platform.cpp

private:
    sdl_platform();
    std::unique_ptr<impl> impl_;
};

} // namespace starspeed::platform
