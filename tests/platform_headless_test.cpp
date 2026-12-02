// Runs the SDL platform layer with SDL's dummy video and audio drivers, so it
// works on machines with no display or sound card.
#include "platform/sdl_platform.h"

#include <atomic>
#include <cstdlib>
#include <gtest/gtest.h>
#include <thread>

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
