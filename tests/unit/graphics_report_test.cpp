// What the game says of the path it draws on: the log line, the reasons for software, the forced
// choice, and the frame-time readout's numbers.
#include "games/common/present/graphics_report.h"

#include <gtest/gtest.h>
#include <span>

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
    EXPECT_EQ(
        meter.text_lines("software (forced)"),
        "software (forced)\nframe 20.0 ms avg, 30.0 worst\nsim 2.00  draw 3.00  present 4.00 ms");
    meter.clear();
    EXPECT_TRUE(meter.empty());
}
