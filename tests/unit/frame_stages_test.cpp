#include "core/frame_stages.h"
#include "games/common/present/graphics_report.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>

using namespace starspeed;
using core::stage;

namespace {

/// A clock the test moves by hand.
std::uint64_t fake_now = 0;
std::uint64_t fake_clock() {
    return fake_now;
}

/// Puts the fake clock in for one test and the real one back after it.
struct with_fake_clock {
    explicit with_fake_clock(std::uint64_t start) {
        fake_now = start;
        core::set_stage_clock(fake_clock);
    }
    ~with_fake_clock() {
        core::stages_end();
        core::set_stage_clock(nullptr);
    }
    with_fake_clock(const with_fake_clock&) = delete;
    with_fake_clock& operator=(const with_fake_clock&) = delete;
};

} // namespace

TEST(FrameStages, OffNothingIsMeasuredOrCounted) {
    const with_fake_clock clock(1000);
    EXPECT_FALSE(core::stages_on());
    {
        const core::stage_scope s(stage::composite);
        fake_now += 500;
        core::count_uploaded(64);
        core::count_read_back(32);
    }
    const auto totals = core::stages_end();
    EXPECT_EQ(totals.total(), 0u);
    EXPECT_EQ(totals.uploaded, 0u);
    EXPECT_EQ(totals.read_back, 0u);
}

TEST(FrameStages, EachStageIsGivenOnlyItsOwnTimeAndTheyAddUpToTheWhole) {
    const with_fake_clock clock(100);
    core::stages_begin();
    EXPECT_TRUE(core::stages_on());
    fake_now = 110; // 10 of the screen's own
    {
        const core::stage_scope world(stage::world);
        fake_now = 130; // 20 of the world
        {
            const core::stage_scope build(stage::mesh_build);
            fake_now = 135; // 5 of building
            {
                const core::stage_scope wait(stage::mesh_wait);
                fake_now = 165; // 30 of waiting
            }
            fake_now = 170; // 5 more of building
        }
        fake_now = 180; // 10 more of the world
    }
    core::count_uploaded(1000);
    core::count_uploaded(24);
    core::count_read_back(4096);
    fake_now = 200; // 20 more of the screen
    const auto totals = core::stages_end();
    EXPECT_FALSE(core::stages_on());
    EXPECT_EQ(totals.at(stage::screen), 30u);
    EXPECT_EQ(totals.at(stage::world), 30u);
    EXPECT_EQ(totals.at(stage::mesh_build), 10u);
    EXPECT_EQ(totals.at(stage::mesh_wait), 30u);
    EXPECT_EQ(totals.at(stage::composite), 0u);
    EXPECT_EQ(totals.total(), 100u) << "the stages add up to the time from begin to end";
    EXPECT_EQ(totals.uploaded, 1024u);
    EXPECT_EQ(totals.read_back, 4096u);
}

TEST(FrameStages, AScopeEndedEarlyEndsOnceAndAStageMayComeBack) {
    const with_fake_clock clock(0);
    core::stages_begin();
    {
        core::stage_scope converting(stage::to_rgba);
        fake_now = 7;
        converting.end();
        fake_now = 10;
        converting.end(); // (no second leave)
        {
            const core::stage_scope again(stage::to_rgba);
            fake_now = 12;
        }
        fake_now = 15;
    }
    const auto totals = core::stages_end();
    EXPECT_EQ(totals.at(stage::to_rgba), 9u);
    EXPECT_EQ(totals.at(stage::screen), 6u);
}

TEST(FrameStages, AScopeOpenAtTheEndChangesNothingAfterItAndTheNextPictureBeginsClean) {
    const with_fake_clock clock(0);
    core::stages_begin();
    std::optional<core::stage_scope> open;
    open.emplace(stage::present);
    fake_now = 40;
    const auto first = core::stages_end();
    EXPECT_EQ(first.at(stage::present), 40u);
    fake_now = 50;
    core::stages_begin();
    fake_now = 60;
    open.reset(); // (left after its picture ended: nothing is moved)
    fake_now = 70;
    const auto second = core::stages_end();
    EXPECT_EQ(second.at(stage::screen), 20u);
    EXPECT_EQ(second.at(stage::present), 0u);
    EXPECT_EQ(second.total(), 20u);
}

TEST(FrameStages, ANameForEveryStage) {
    for (std::size_t i = 0; i < core::stage_count; ++i)
        EXPECT_STRNE(core::stage_name(static_cast<stage>(i)), "?");
    EXPECT_STREQ(core::stage_name(stage::mesh_wait), "gpu wait");
}

TEST(FrameMeter, TheStagesAreAveragedOverTheLastSecondInWholeNanoseconds) {
    games::present::frame_meter meter;
    EXPECT_EQ(meter.stages_log_line(), "");
    constexpr std::uint64_t ms = 1'000'000;
    core::stage_totals a, b;
    a.ns[static_cast<std::size_t>(stage::composite)] = 2 * ms;
    a.ns[static_cast<std::size_t>(stage::mesh_wait)] = 3 * ms + 1;
    a.uploaded = 8'294'400;
    a.read_back = 1001;
    b.ns[static_cast<std::size_t>(stage::composite)] = 4 * ms;
    b.uploaded = 8'294'400;
    meter.add(1000 * ms, 16 * ms, 0, 10 * ms, 2 * ms, a);
    meter.add(1016 * ms, 16 * ms, 0, 10 * ms, 2 * ms, b);
    const auto avg = meter.average_stages();
    EXPECT_EQ(avg.at(stage::composite), 3 * ms);
    EXPECT_EQ(avg.at(stage::mesh_wait), 1'500'000u) << "(3 ms and 1 ns over two frames, cut down)";
    EXPECT_EQ(avg.uploaded, 8'294'400u);
    EXPECT_EQ(avg.read_back, 500u);
    const auto log = meter.stages_log_line();
    EXPECT_EQ(log.rfind("stages, ms a frame: screen 0.000, world 0.000,", 0), 0u) << log;
    EXPECT_NE(log.find(", gpu wait 1.500,"), std::string::npos) << log;
    EXPECT_NE(log.find(", composite 3.000,"), std::string::npos) << log;
    EXPECT_NE(log.find("; kB a frame: up 8294, back 0"), std::string::npos) << log;
    // The readout: six lines more, each fitting the smallest window's 39 characters.
    const auto text = meter.text_lines("p");
    EXPECT_NE(text.find("\nsubmit 0.00 wait 1.50 read 0.00\n"), std::string::npos) << text;
    EXPECT_NE(text.find("\ncopy 0.00 comp 3.00 rgba 0.00\n"), std::string::npos) << text;
    EXPECT_NE(text.find("\nMB a frame: up 8.29 back 0.00"), std::string::npos) << text;
    int lines = 1;
    std::size_t from = 0;
    for (std::size_t to; (to = text.find('\n', from)) != std::string::npos; from = to + 1, ++lines)
        EXPECT_LE(to - from, 39u) << text.substr(from, to - from);
    EXPECT_LE(text.size() - from, 39u);
    EXPECT_EQ(lines, 3 + 6);
}

TEST(FrameMeter, FramesWithoutStagesShowNoStageLines) {
    games::present::frame_meter meter;
    meter.add(1'000'000'000, 16'000'000, 0, 0, 0);
    const auto text = meter.text_lines("p");
    EXPECT_EQ(text.find("world"), std::string::npos);
    EXPECT_NE(meter.stages_log_line().find("screen 0.000"), std::string::npos);
}
