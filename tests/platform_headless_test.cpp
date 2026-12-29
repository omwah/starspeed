// Runs the SDL platform layer with SDL's dummy video and audio drivers, so it
// works on machines with no display or sound card.
#include "content/convert.h"
#include "platform/child_process.h"
#include "platform/sdl_platform.h"
#include "platform/texture_frame.h"

#include <SDL3/SDL.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <gtest/gtest.h>
#include <random>
#include <thread>
#include <vector>

using namespace starspeed;

namespace {

class silence final : public audio::audio_source {
public:
    void render(std::span<std::int16_t> frames, int) override {
        rendered += frames.size();
        for (auto& s : frames)
            s = 0;
    }
    std::atomic<std::size_t> rendered{0};
};

void set_variable(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

class platform_headless : public ::testing::Test {
protected:
    void SetUp() override {
        set_variable("SDL_VIDEODRIVER", "dummy");
        set_variable("SDL_AUDIODRIVER", "dummy");
    }
};

} // namespace

TEST_F(platform_headless, opens_presents_and_polls) {
    auto p = platform::sdl_platform::create({});
    ASSERT_TRUE(p) << p.error().message;

    content::image frame;
    frame.width = 320;
    frame.height = 200;
    frame.pixels.assign(320 * 200, 7);
    frame.pal = content::palette{};
    EXPECT_TRUE((*p)->present(frame));

    content::image bad;
    bad.width = 2;
    bad.height = 2;
    EXPECT_FALSE((*p)->present(bad)); // wrong size and no palette

    std::vector<input::input_event> events;
    EXPECT_TRUE((*p)->poll(events)); // nothing asked to quit
    EXPECT_GT((*p)->now_ns(), 0u);
}

TEST_F(platform_headless, tells_a_script_that_holds_the_game_up_of_a_quit_and_leaves_the_events) {
    auto p = platform::sdl_platform::create({});
    ASSERT_TRUE(p) << p.error().message;
    std::vector<input::input_event> events;
    EXPECT_TRUE((*p)->poll(events));
    events.clear();
    EXPECT_FALSE((*p)->quit_asked(true));
    const auto press = [](SDL_Keycode key, SDL_Keymod mod) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = key;
        e.key.mod = mod;
        e.key.down = true;
        SDL_PushEvent(&e);
    };
    press(SDLK_A, SDL_KMOD_NONE);
    press(SDLK_Q, SDL_KMOD_NONE);
    EXPECT_FALSE((*p)->quit_asked(true));
    // Alt-Q quits only where it is asked for, and is the game's to answer once it can.
    press(SDLK_Q, SDL_KMOD_LALT);
    EXPECT_FALSE((*p)->quit_asked(false));
    EXPECT_TRUE((*p)->quit_asked(true));
    EXPECT_TRUE((*p)->poll(events));
    ASSERT_EQ(events.size(), 3u);
    EXPECT_EQ(events[0].code, "key:a");
    EXPECT_EQ(events[2].code, "key:q");
    EXPECT_FALSE((*p)->quit_asked(true));
    // The window closed is told at once, and by `poll` after it.
    SDL_Event close{};
    close.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&close);
    EXPECT_TRUE((*p)->quit_asked(false));
    EXPECT_FALSE((*p)->poll(events));
}

namespace {

/// The pixel (`x`, `y`) of the whole window as its renderer last drew it (the software renderer
/// keeps it on the window's surface after the present), red, green, blue and alpha.
std::array<std::uint8_t, 4> window_pixel(int x, int y) {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    std::array<std::uint8_t, 4> out{};
    SDL_Renderer* renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
    SDL_free(windows);
    EXPECT_NE(renderer, nullptr);
    if (!renderer)
        return out;
    // (The whole window: the bars too, not the picture's place alone; put back after.)
    int w = 0, h = 0;
    SDL_RendererLogicalPresentation mode{};
    SDL_GetRenderLogicalPresentation(renderer, &w, &h, &mode);
    SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    const SDL_Rect one{x, y, 1, 1};
    SDL_Surface* read = SDL_RenderReadPixels(renderer, &one);
    SDL_SetRenderLogicalPresentation(renderer, w, h, mode);
    EXPECT_NE(read, nullptr) << SDL_GetError();
    if (read)
        SDL_ReadSurfacePixel(read, 0, 0, &out[0], &out[1], &out[2], &out[3]);
    SDL_DestroySurface(read);
    return out;
}

} // namespace

TEST_F(platform_headless, the_bars_round_the_picture_stay_black_with_the_readout_on_and_after) {
    // The readout leaves the renderer's draw colour white; the window is cleared, bars and all, in
    // black all the same.
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    platform::platform_config config;
    config.sound = false;
    config.logical_width = 64;
    config.logical_height = 40;
    config.scale = 2; // (a window 128 x 80: a square picture has bars left and right)
    auto p = platform::sdl_platform::create(config);
    ASSERT_TRUE(p) << p.error().message;
    content::image frame;
    frame.width = 64;
    frame.height = 64;
    frame.format = content::pixel_format::rgba8;
    for (int n = 0; n < 64 * 64; ++n)
        frame.pixels.insert(frame.pixels.end(), {40, 80, 120, 255});
    const auto black = std::array<std::uint8_t, 4>{0, 0, 0, 255};
    ASSERT_TRUE((*p)->present(frame));
    EXPECT_EQ(window_pixel(64, 40), (std::array<std::uint8_t, 4>{40, 80, 120, 255}));
    EXPECT_EQ(window_pixel(2, 40), black);
    (*p)->set_overlay({"frame 1.0 ms"});
    for (int n = 0; n < 3; ++n) {
        ASSERT_TRUE((*p)->present(frame));
        EXPECT_EQ(window_pixel(2, 40), black) << "with the readout, frame " << n;
        EXPECT_EQ(window_pixel(125, 40), black) << "with the readout, frame " << n;
    }
    (*p)->set_overlay({});
    ASSERT_TRUE((*p)->present(frame));
    EXPECT_EQ(window_pixel(2, 40), black) << "after the readout";
    EXPECT_EQ(window_pixel(64, 40), (std::array<std::uint8_t, 4>{40, 80, 120, 255}));
    p->reset();
    SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
}

TEST_F(platform_headless, vsync_is_on_by_default_and_can_be_switched_off_and_on) {
    {
        auto p = platform::sdl_platform::create({});
        ASSERT_TRUE(p) << p.error().message;
        // (SDL keeps time with the display's refresh itself where the renderer cannot.)
        EXPECT_TRUE((*p)->vsync_working());
        EXPECT_TRUE((*p)->set_vsync(false));
        EXPECT_FALSE((*p)->vsync_working());
        EXPECT_TRUE((*p)->set_vsync(true));
        EXPECT_TRUE((*p)->vsync_working());
    }
    platform::platform_config low_latency;
    low_latency.vsync = false;
    low_latency.sound = false;
    auto q = platform::sdl_platform::create(low_latency);
    ASSERT_TRUE(q) << q.error().message;
    EXPECT_FALSE((*q)->vsync_working());
}

TEST_F(platform_headless, a_presented_picture_with_vsync_waits_for_the_refresh) {
    platform::platform_config config;
    config.sound = false;
    auto p = platform::sdl_platform::create(config);
    ASSERT_TRUE(p) << p.error().message;
    content::image frame;
    frame.width = 320;
    frame.height = 200;
    frame.pixels.assign(320 * 200, 7);
    frame.pal = content::palette{};
    ASSERT_TRUE((*p)->present(frame));
    const std::uint64_t refresh =
        (*p)->refresh_interval_ns() > 0 ? (*p)->refresh_interval_ns() : 1'000'000'000 / 60;
    const auto from = (*p)->now_ns();
    for (int i = 0; i < 10; ++i)
        ASSERT_TRUE((*p)->present(frame));
    // Ten presents take about ten refreshes (at least eight: the first may come just before one).
    EXPECT_GE((*p)->now_ns() - from, 8 * refresh);
    // (Without vsync they do not wait; how long they take then depends on the machine's load, so
    // it is not timed here.)
}

TEST_F(platform_headless, the_window_asks_for_its_first_picture_once) {
    platform::platform_config config;
    config.sound = false;
    auto p = platform::sdl_platform::create(config);
    ASSERT_TRUE(p) << p.error().message;
    std::vector<input::input_event> events;
    (*p)->poll(events);
    EXPECT_TRUE((*p)->take_window_changed()) << "a new window has nothing on it";
    (*p)->poll(events);
    EXPECT_FALSE((*p)->take_window_changed()) << "and is shown again only when it changes";
}

TEST_F(platform_headless, pulls_audio_from_the_source) {
    auto p = platform::sdl_platform::create({});
    ASSERT_TRUE(p) << p.error().message;
    silence src;
    (*p)->set_audio_source(&src);
    (*p)->set_volume(0.5);
    for (int i = 0; i < 100 && src.rendered == 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    (*p)->set_audio_source(nullptr);
    EXPECT_GT(src.rendered.load(), 0u);
}

TEST_F(platform_headless, plays_in_silence_without_an_audio_device) {
    platform::platform_config config;
    config.sound = false;
    auto without = platform::sdl_platform::create(config);
    ASSERT_TRUE(without) << without.error().message;
    silence src;
    (*without)->set_audio_source(&src);
    (*without)->set_volume(0.5);
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    (*without)->set_audio_source(nullptr);
    EXPECT_EQ(src.rendered.load(), 0u);
    without->reset();

    // A device that cannot be had does not stop the program.
    set_variable("SDL_AUDIODRIVER", "no-such-driver");
    auto none = platform::sdl_platform::create({});
    ASSERT_TRUE(none) << none.error().message;
    (*none)->set_audio_source(&src);
    (*none)->set_audio_source(nullptr);
}

TEST_F(platform_headless, shows_pictures_of_a_games_own_size_whole_whatever_the_window) {
    platform::platform_config config;
    config.logical_width = 1920;
    config.logical_height = 1080;
    config.percent = 50;
    config.sound = false;
    auto p = platform::sdl_platform::create(config);
    ASSERT_TRUE(p) << p.error().message;
    EXPECT_GE((*p)->largest_percent(), 1);
    EXPECT_LE((*p)->largest_percent(), 400);
    for (const int width : {960, 1920}) {
        content::image frame;
        frame.width = width;
        frame.height = width * 9 / 16;
        frame.pixels.assign(static_cast<std::size_t>(frame.width) * frame.height * 4, 200);
        frame.format = content::pixel_format::rgba8;
        EXPECT_TRUE((*p)->present(frame)) << width;
    }
    (*p)->set_window(1, false, 75);
    (*p)->set_window(1, false, 0);
}

namespace {

/// What a software renderer drawing onto a `target_w` x `target_h` surface shows of `frame`, put
/// into a streaming texture by `put`, letterboxed and scaled as the window's renderer does it.
std::vector<std::uint8_t> shown(const content::image& frame, int target_w, int target_h, bool smooth,
                                const std::function<bool(SDL_Texture*)>& put) {
    SDL_Surface* surface = SDL_CreateSurface(target_w, target_h, SDL_PIXELFORMAT_RGBA32);
    EXPECT_NE(surface, nullptr);
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
    EXPECT_NE(renderer, nullptr);
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STREAMING, frame.width, frame.height);
    EXPECT_NE(texture, nullptr);
    SDL_SetTextureScaleMode(texture, smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    SDL_SetRenderLogicalPresentation(renderer, frame.width, frame.height,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    EXPECT_TRUE(put(texture));
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, nullptr, nullptr);
    SDL_Surface* read = SDL_RenderReadPixels(renderer, nullptr);
    EXPECT_NE(read, nullptr);
    SDL_Surface* rgba = read ? SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32) : nullptr;
    std::vector<std::uint8_t> out;
    if (rgba)
        for (int y = 0; y < rgba->h; ++y) {
            const auto* row = static_cast<const std::uint8_t*>(rgba->pixels) +
                              static_cast<std::ptrdiff_t>(y) * rgba->pitch;
            out.insert(out.end(), row, row + static_cast<std::ptrdiff_t>(rgba->w) * 4);
        }
    SDL_DestroySurface(rgba);
    SDL_DestroySurface(read);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    return out;
}

content::image random_frame(std::mt19937& rng, int w, int h, content::pixel_format format) {
    content::image frame;
    frame.width = w, frame.height = h, frame.format = format;
    frame.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) *
                        (format == content::pixel_format::rgba8 ? 4 : 1));
    for (auto& b : frame.pixels)
        b = static_cast<std::uint8_t>(rng());
    if (format == content::pixel_format::indexed8) {
        content::palette pal;
        for (auto& c : pal.colors)
            c = {static_cast<std::uint8_t>(rng()), static_cast<std::uint8_t>(rng()),
                 static_cast<std::uint8_t>(rng())};
        frame.pal = pal;
    } else {
        // (The pictures the window is given are opaque.)
        for (std::size_t i = 3; i < frame.pixels.size(); i += 4)
            frame.pixels[i] = 255;
    }
    return frame;
}

} // namespace

TEST_F(platform_headless, a_picture_written_into_the_textures_memory_shows_as_its_rgba_copy_did) {
    std::mt19937 rng(5);
    // (Odd sizes, letterboxed both ways, scaled up and down, with and without the filter.)
    struct trial {
        int w, h, target_w, target_h;
    };
    const trial trials[] = {{97, 61, 333, 251}, {320, 200, 640, 480}, {33, 17, 31, 40},
                            {1, 1, 5, 3},       {161, 99, 160, 99},   {192, 108, 401, 199}};
    for (const auto& t : trials) {
        for (const auto format : {content::pixel_format::rgba8, content::pixel_format::indexed8}) {
            const auto frame = random_frame(rng, t.w, t.h, format);
            for (const bool smooth : {false, true}) {
                const auto by_copy =
                    shown(frame, t.target_w, t.target_h, smooth, [&](SDL_Texture* texture) {
                        const auto rgba = content::to_rgba(frame);
                        return rgba && SDL_UpdateTexture(texture, nullptr, rgba->pixels.data(),
                                                         rgba->width * 4);
                    });
                const auto in_place =
                    shown(frame, t.target_w, t.target_h, smooth, [&](SDL_Texture* texture) {
                        return static_cast<bool>(platform::write_frame(texture, frame));
                    });
                // (What is read back is the letterboxed picture's place in the surface.)
                ASSERT_FALSE(by_copy.empty());
                EXPECT_EQ(in_place, by_copy) << t.w << "x" << t.h << " in " << t.target_w << "x"
                                             << t.target_h << (smooth ? " smooth" : "");
            }
        }
    }
}

TEST_F(platform_headless, a_picture_the_rgba_copy_refuses_is_refused_by_the_texture_and_the_window) {
    content::image no_palette;
    no_palette.width = 2, no_palette.height = 2;
    no_palette.pixels.assign(4, 1);
    std::mt19937 rng(1);
    shown(random_frame(rng, 2, 2, content::pixel_format::rgba8), 4, 4, false,
          [&](SDL_Texture* texture) { return !platform::write_frame(texture, no_palette); });
    EXPECT_FALSE(platform::write_frame(nullptr, random_frame(rng, 2, 2, content::pixel_format::rgba8)));
    auto p = platform::sdl_platform::create({});
    ASSERT_TRUE(p) << p.error().message;
    EXPECT_FALSE((*p)->present(no_palette));
    content::image short_rows;
    short_rows.width = 3, short_rows.height = 3, short_rows.format = content::pixel_format::rgba8;
    short_rows.pixels.assign(20, 0);
    EXPECT_FALSE((*p)->present(short_rows));
    // (And the window goes on presenting good pictures, of both kinds.)
    EXPECT_TRUE((*p)->present(random_frame(rng, 7, 5, content::pixel_format::indexed8)));
    EXPECT_TRUE((*p)->present(random_frame(rng, 7, 5, content::pixel_format::rgba8)));
}

#ifndef _WIN32
TEST(child_process, waits_for_a_child_and_stops_one_that_runs_too_long) {
    using namespace starspeed::platform;
    using std::chrono::milliseconds;
    const child_environment unchanged;
    const auto ended = run_child({"/bin/sh", "-c", "exit 3"}, unchanged, milliseconds(60000));
    ASSERT_TRUE(ended) << ended.error().message;
    EXPECT_EQ(*ended, 3);
    const auto hung = run_child({"/bin/sleep", "600"}, unchanged, milliseconds(200));
    ASSERT_FALSE(hung);
    EXPECT_NE(hung.error().message.find("was stopped"), std::string::npos);
    // (One that goes on saying it goes on is left to; one that says no more is not.)
    std::uint64_t beats = 0;
    const child_watch talking{[&beats] { return ++beats; }, milliseconds(300)};
    const auto slow = run_child({"/bin/sleep", "1"}, unchanged, milliseconds(60000), talking);
    ASSERT_TRUE(slow) << slow.error().message;
    EXPECT_EQ(*slow, 0);
    const child_watch quiet{[] { return std::uint64_t{7}; }, milliseconds(300)};
    const auto stuck = run_child({"/bin/sleep", "600"}, unchanged, milliseconds(60000), quiet);
    ASSERT_FALSE(stuck);
    EXPECT_NE(stuck.error().message.find("no sign of life"), std::string::npos);
}
#endif
