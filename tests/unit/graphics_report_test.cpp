// What the game says of the path it draws on: the log line, the reasons for software, the forced
// choice, and the frame-time readout's numbers.
#include "games/common/present/graphics_report.h"
#include "render/raster.h"

#include <gtest/gtest.h>
#include <optional>
#include <span>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games::present;

namespace {

/// A GPU that only has a name and a driver, and may be lost.
class fake_gpu final : public render::gpu_surface {
public:
    std::string name() const override { return "Test Device 9000"; }
    std::string driver() const override { return driver_name; }
    bool lost() const override { return gone; }
    core::result<int> upload_mesh(std::span<const render::gpu_vertex>,
                                  std::span<const std::uint32_t>) override {
        return 0;
    }
    core::result<int> upload_texture(const content::image&) override { return 0; }
    void release_mesh(int) override {}
    void release_texture(int) override {}
    core::result<content::image> draw_layer(int, int, const render::rect&,
                                            std::span<const render::gpu_draw>) override {
        return content::image{};
    }
    bool gone = false;
    std::string driver_name = "vulkan 1.3";
};

} // namespace

TEST(GraphicsReport, WorkingGpuIsNamedWithDeviceAndDriver) {
    fake_gpu gpu;
    EXPECT_EQ(graphics_line(&gpu, "unused"), "graphics: vulkan, Test Device 9000, vulkan 1.3");
    gpu.driver_name.clear();
    EXPECT_EQ(graphics_line(&gpu, "unused"), "graphics: vulkan, Test Device 9000");
}

TEST(GraphicsReport, NoGpuIsSoftwareWithItsReason) {
    EXPECT_EQ(graphics_line(nullptr, "forced"), "graphics: software (forced)");
    EXPECT_EQ(graphics_path(nullptr, "no vulkan device"), "software (no vulkan device)");
}

TEST(GraphicsReport, LostGpuIsSoftware) {
    fake_gpu gpu;
    gpu.gone = true;
    EXPECT_EQ(graphics_path(&gpu, "forced"), "software (device lost)");
}

TEST(GraphicsReport, ReasonFromTheCreationError) {
    EXPECT_EQ(software_reason(""), "unknown");
    EXPECT_EQ(software_reason("gpu: no Vulkan device: nothing"), "no vulkan device");
    EXPECT_EQ(software_reason("gpu: the mesh shaders: failed"), "device creation failed");
}

TEST(GraphicsReport, SoftwareIsForcedByTheFlagOrTheEnvironment) {
    EXPECT_TRUE(software_forced(true, nullptr));
    EXPECT_TRUE(software_forced(false, "1"));
    EXPECT_TRUE(software_forced(false, "yes"));
    EXPECT_FALSE(software_forced(false, nullptr));
    EXPECT_FALSE(software_forced(false, ""));
    EXPECT_FALSE(software_forced(false, "0"));
    for (const char* off : {"false", "False", "NO", "off", "Off"})
        EXPECT_FALSE(software_forced(false, off)) << off;
    EXPECT_TRUE(software_forced(false, "on"));
    EXPECT_TRUE(software_forced(true, "off")) << "the flag wins";
}

TEST(GraphicsReport, LongLinesAreCutToTheWidthWithDots) {
    EXPECT_EQ(ellipsize("short", 10), "short");
    EXPECT_EQ(ellipsize("exactly10!", 10), "exactly10!");
    EXPECT_EQ(ellipsize("a rather long device name", 10), "a rathe...");
    EXPECT_EQ(ellipsize("abcdef", 2), "ab");
    EXPECT_EQ(ellipsize("", 0), "");
}

TEST(FrameMeter, AveragesAndWorstOverTheLastSecond) {
    frame_meter meter;
    EXPECT_TRUE(meter.text_lines("software (forced)").empty());
    constexpr std::uint64_t ms = 1'000'000;
    meter.add(100 * ms, 100 * ms, 0, 0, 0); // (too old by the time of the last)
    meter.add(1200 * ms, 10 * ms, 1 * ms, 2 * ms, 3 * ms);
    meter.add(1300 * ms, 30 * ms, 3 * ms, 4 * ms, 5 * ms);
    EXPECT_DOUBLE_EQ(meter.average_frame_ms(), 20.0);
    EXPECT_DOUBLE_EQ(meter.worst_frame_ms(), 30.0);
    // (Two frames 100 ms apart: one gap, ten frames a second.)
    EXPECT_DOUBLE_EQ(meter.average_fps(), 10.0);
    EXPECT_EQ(meter.text_lines("software (forced)"),
              "software (forced)\nframe 20.0 ms avg, 30.0 worst, 10.0 fps\n"
              "sim 2.00  draw 3.00  present 4.00 ms");
    meter.clear();
    EXPECT_TRUE(meter.empty());
}

TEST(FrameMeter, FramesPerSecondAreMeasuredFromTheTimesOfTheFramesHeld) {
    constexpr std::uint64_t ms = 1'000'000;
    frame_meter meter;
    EXPECT_DOUBLE_EQ(meter.average_fps(), 0);
    // One frame says nothing of a rate.
    meter.add(1000 * ms, 16 * ms, 0, 0, 0);
    EXPECT_DOUBLE_EQ(meter.average_fps(), 0);
    EXPECT_EQ(meter.text_lines("p"),
              "p\nframe 16.0 ms avg, 16.0 worst, - fps\nsim 0.00  draw 0.00  present 0.00 ms");
    // A steady 60 Hz (a frame every 1/60 s) over more than a second is 60.
    meter.clear();
    for (std::uint64_t i = 0; i < 90; ++i)
        meter.add(1'000'000'000 + i * 1'000'000'000 / 60, 16'666'667, 0, 0, 0);
    EXPECT_NEAR(meter.average_fps(), 60.0, 0.01);
    EXPECT_NE(meter.text_lines("p").find(", 60.0 fps\n"), std::string::npos);
    // The frames that are older than a second no longer count.
    meter.add(10'000'000'000, 100 * ms, 0, 0, 0);
    EXPECT_DOUBLE_EQ(meter.average_fps(), 0) << "only the one frame is left";
    meter.add(10'500'000'000, 500 * ms, 0, 0, 0);
    EXPECT_DOUBLE_EQ(meter.average_fps(), 2.0);
    // The readout's lines fit the smallest window's 39 characters at an ordinary frame time.
    meter.clear();
    for (std::uint64_t i = 0; i < 90; ++i)
        meter.add(1'000'000'000 + i * 1'000'000'000 / 60, 16'666'667, 0, 0, 0);
    const auto text = meter.text_lines("p");
    const auto first = text.find('\n') + 1;
    EXPECT_LE(text.find('\n', first) - first, 39u);
}

namespace {

/// A proportional font of ASCII: 'i', 'l' and '.' are 2 wide, 'W' and 'M' 8, the rest 5, a column
/// of space after each, so that the widths are not a count of characters.
content::font proportional_font() {
    content::font f;
    f.first_char = 32, f.glyph_count = 95, f.height = 8, f.spacing = 1;
    f.widths.assign(95, 5);
    for (const char narrow : {'i', 'l', '.'})
        f.widths[static_cast<std::size_t>(narrow - 32)] = 2;
    for (const char wide : {'W', 'M'})
        f.widths[static_cast<std::size_t>(wide - 32)] = 8;
    f.glyphs.assign(95, std::vector<std::uint8_t>(8, 0));
    return f;
}

} // namespace

TEST(GraphicsReport, TextIsCutToAWidthInTheFontsOwnGlyphsWithDots) {
    const auto font = proportional_font();
    const auto width = [&font](std::string_view text) {
        return render::raster::text_width(font, text);
    };
    // Text that fits is not touched, to the last column.
    EXPECT_EQ(ellipsize_to_width("Graphics: vulkan", font, 1000), "Graphics: vulkan");
    EXPECT_EQ(ellipsize_to_width("WWW", font, width("WWW")), "WWW");
    EXPECT_EQ(ellipsize_to_width("", font, 0), "");
    // A long card name is cut, ends in dots and fits; one more letter would not.
    const std::string long_card =
        "Graphics: vulkan, NVIDIA GeForce RTX 4090 Laptop GPU, 555.42.06 (proprietary)";
    for (const int room : {60, 100, 137, 200, 300}) {
        const auto cut = ellipsize_to_width(long_card, font, room);
        EXPECT_LE(width(cut), room) << room;
        ASSERT_TRUE(cut.ends_with("...")) << room;
        const auto kept = cut.substr(0, cut.size() - 3);
        EXPECT_EQ(long_card.substr(0, kept.size()), kept) << "what is kept is the start";
        EXPECT_GT(width(long_card.substr(0, kept.size() + 1) + "..."), room)
            << "as much as fits is kept, " << room;
    }
    // Wide letters take more of the room than narrow ones: the same room keeps fewer of them.
    EXPECT_LT(ellipsize_to_width("WWWWWWWWWWWWWWWWWWWW", font, 100).size(),
              ellipsize_to_width("illllllllllllllllllll", font, 100).size());
    // Where not even the dots fit, as many of them as do.
    EXPECT_EQ(ellipsize_to_width("WWWWWWWW", font, width("...")), "...");
    EXPECT_EQ(ellipsize_to_width("WWWWWWWW", font, width("..")), "..");
    EXPECT_EQ(ellipsize_to_width("WWWWWWWW", font, 2), "");
}

TEST(TickMeter, CountsTicksRunFramesNeverDrawnAndTheLongestGap) {
    constexpr std::uint64_t ms = 1'000'000;
    tick_meter meter;
    EXPECT_TRUE(meter.empty());
    EXPECT_TRUE(meter.text_lines().empty());
    EXPECT_EQ(meter.ticks_run(), 0);
    EXPECT_DOUBLE_EQ(meter.longest_gap_ms(), 0);
    // One tick a picture: every tick drawn. (The first picture has no gap before it.)
    meter.add(1000 * ms, 1);
    meter.add(1014 * ms, 1);
    EXPECT_EQ(meter.ticks_run(), 2);
    EXPECT_EQ(meter.frames(), 2);
    EXPECT_EQ(meter.never_drawn(), 0);
    EXPECT_DOUBLE_EQ(meter.longest_gap_ms(), 14.0);
    // Two ticks in a pass: one is never drawn; three: two are.
    meter.add(1042 * ms, 2);
    EXPECT_EQ(meter.never_drawn(), 1);
    EXPECT_DOUBLE_EQ(meter.longest_gap_ms(), 28.0);
    meter.add(1060 * ms, 3);
    EXPECT_EQ(meter.ticks_run(), 7);
    EXPECT_EQ(meter.frames(), 4);
    EXPECT_EQ(meter.never_drawn(), 3);
    EXPECT_DOUBLE_EQ(meter.longest_gap_ms(), 28.0);
    // A pass with no tick draws a picture and never leaves a tick undrawn.
    meter.add(1070 * ms, 0);
    EXPECT_EQ(meter.ticks_run(), 7);
    EXPECT_EQ(meter.frames(), 5);
    EXPECT_EQ(meter.never_drawn(), 3);
    EXPECT_EQ(meter.log_line(), "ticks 7/s, frames 5/s, never drawn 3/s, longest gap 28.0 ms");
    EXPECT_EQ(meter.text_lines(), "ticks 7/s  frames 5/s\nnever drawn 3/s  gap 28.0 ms");
    meter.clear();
    EXPECT_TRUE(meter.empty());
    meter.add(5000 * ms, 1);
    EXPECT_DOUBLE_EQ(meter.longest_gap_ms(), 0) << "clearing forgets the picture before";
}

TEST(TickMeter, TheNumbersAreOfTheLastSecondOnly) {
    constexpr std::uint64_t ms = 1'000'000;
    tick_meter meter;
    meter.add(1000 * ms, 3);
    meter.add(1100 * ms, 2);
    EXPECT_EQ(meter.ticks_run(), 5);
    EXPECT_EQ(meter.never_drawn(), 3);
    EXPECT_DOUBLE_EQ(meter.longest_gap_ms(), 100.0);
    // A second and a bit on, those passes no longer count (the gap that ended in the first
    // picture held still does).
    meter.add(2200 * ms, 1);
    meter.add(2214 * ms, 1);
    EXPECT_EQ(meter.ticks_run(), 2);
    EXPECT_EQ(meter.frames(), 2);
    EXPECT_EQ(meter.never_drawn(), 0);
    EXPECT_DOUBLE_EQ(meter.longest_gap_ms(), 1100.0);
    // And once that is a second old too, it is gone.
    meter.add(3300 * ms, 1);
    EXPECT_EQ(meter.frames(), 1);
    EXPECT_DOUBLE_EQ(meter.longest_gap_ms(), 1086.0);
}

TEST(GraphicsReport, ThePacingIsToldAsVsyncLowLatencyOrPacedByTheClock) {
    EXPECT_EQ(pacing_words(true, true), "vsync on");
    EXPECT_EQ(pacing_words(true, false), "vsync asked, not possible: paced");
    EXPECT_EQ(pacing_words(false, false), "low latency (no vsync)");
    EXPECT_EQ(pacing_words(false, true), "low latency (no vsync)");
    // (Each fits the readout's narrowest line of 39 characters.)
    for (const bool asked : {true, false})
        for (const bool working : {true, false})
            EXPECT_LE(pacing_words(asked, working).size(), 39u);
}

TEST(GraphicsReport, VsyncIsChosenOnOrLowLatencyByTheCommandLineOrTheEnvironment) {
    for (const char* on : {"on", "1", "vsync", "ON", "Vsync"})
        EXPECT_EQ(vsync_choice(on), std::optional<bool>(true)) << on;
    for (const char* off : {"low-latency", "low_latency", "off", "0", "Low-Latency", "OFF"})
        EXPECT_EQ(vsync_choice(off), std::optional<bool>(false)) << off;
    for (const char* neither : {"", "yes", "2", "low latency", " on"})
        EXPECT_EQ(vsync_choice(neither), std::nullopt) << neither;
    EXPECT_EQ(vsync_choice(nullptr), std::nullopt);
}

TEST(TickMeter, OnlyTheValueOneAsksForTheLog) {
    EXPECT_TRUE(tick_stats_wanted("1"));
    EXPECT_FALSE(tick_stats_wanted(nullptr));
    EXPECT_FALSE(tick_stats_wanted(""));
    EXPECT_FALSE(tick_stats_wanted("0"));
    EXPECT_FALSE(tick_stats_wanted("yes"));
}

TEST(GraphicsReport, TheExecutorIsAskedForByTheFlagOrTheEnvironmentAndToldInTheReadout) {
    EXPECT_TRUE(gpu_executor_wanted(true, nullptr));
    EXPECT_TRUE(gpu_executor_wanted(false, "1"));
    EXPECT_FALSE(gpu_executor_wanted(false, nullptr));
    EXPECT_FALSE(gpu_executor_wanted(false, "0"));
    EXPECT_FALSE(gpu_executor_wanted(false, "off"));
    EXPECT_EQ(executor_words(true), "frames made by the gpu executor");
    EXPECT_EQ(executor_words(false), "frames made in software");
    for (const bool gpu : {true, false})
        EXPECT_LE(executor_words(gpu).size(), 39u);
}

TEST(FrameMeter, TheExecutorsStagesAreALineOfTheirOwnWithTheShareOfLayersDrawnOnTheProcessor) {
    using core::stage;
    frame_meter meter;
    core::stage_totals software;
    software.ns[static_cast<std::size_t>(stage::composite)] = 1'000'000;
    meter.add(1'000'000'000, 16'000'000, 0, 0, 0, software);
    EXPECT_EQ(meter.text_lines("p").find("gpu:"), std::string::npos);
    EXPECT_EQ(meter.text_lines("p").find(" cpu "), std::string::npos);
    meter.clear();
    for (int n = 0; n < 4; ++n) {
        core::stage_totals gpu;
        gpu.ns[static_cast<std::size_t>(stage::frame_upload)] = 250'000;
        gpu.ns[static_cast<std::size_t>(stage::frame_compare)] = 1'230'000;
        gpu.ns[static_cast<std::size_t>(stage::frame_compose)] = 30'000;
        gpu.ns[static_cast<std::size_t>(stage::frame_present)] = 10'470'000;
        gpu.cpu_layers = n == 0 ? 1 : 0;
        meter.add(1'000'000'000 + static_cast<std::uint64_t>(n) * 16'000'000, 16'000'000, 0, 0, 0,
                  gpu);
    }
    const auto text = meter.text_lines("p");
    EXPECT_NE(text.find("\ngpu: up 0.25 comp 0.03 present 10.47\n"), std::string::npos) << text;
    EXPECT_NE(text.find("\ngpu: rows compared 1.23\n"), std::string::npos) << text;
    EXPECT_NE(text.find(" cpu 25%"), std::string::npos) << text;
    EXPECT_EQ(meter.cpu_layer_percent(), 25);
    for (std::size_t from = 0; from < text.size();) {
        const auto to = std::min(text.find('\n', from), text.size());
        EXPECT_LE(to - from, 39u) << text.substr(from, to - from);
        from = to + 1;
    }
    EXPECT_NE(meter.stages_log_line().find(
                  "frame upload 0.250, compose 0.030, gpu present 10.470, row compare 1.230"),
              std::string::npos);
    EXPECT_NE(meter.stages_log_line().find("; cpu layers 25%"), std::string::npos);
}
