// The pictures as a journey begins: the example pack small-flight sent off from the chart its
// cockpit opened, a tick at a time.
#include "games/long_ebb/tests/long_ebb_run.h"
#include "input/recording.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;

} // namespace

TEST(journey_picture, every_tick_from_the_chart_to_the_drive_is_drawn_in_one_size) {
    // (Haven with no people of its own has no page: the first journey ends in the cockpit there,
    // whose chart the next one is begun from.)
    const auto pack = test_files::temp_root() / "journey_picture" / "pack";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", pack,
             fs::copy_options::recursive);
    const auto file = pack / "clusters/1.json";
    nlohmann::json cluster;
    std::ifstream(file) >> cluster;
    cluster["systems"][0].erase("species");
    cluster["systems"][0]["kind"] = "empty";
    std::ofstream(file) << cluster.dump(1);

    long_ebb_tests::long_ebb_run run(test_files::temp_root() / "journey_picture" / "saves",
                                     pack.string());
    const auto keys = input::parse_recording("starspeed-input 1\nseed 3\nintro 0\n"
                                             "10 down key:return\n11 up key:return\n"
                                             "40 down key:return\n41 up key:return\n"
                                             "1000 down key:n\n1001 up key:n\n"
                                             "1040 down key:down\n1041 up key:down\n"
                                             "1060 end\n",
                                             "test");
    ASSERT_TRUE(keys) << keys.error().message;
    run.request.intro = keys->intro;
    ASSERT_TRUE(run.start());
    run.host->random().seed(keys->seed);
    headless_run walk(*run.session, [&] { return run.game->state_hash(); });
    ASSERT_TRUE(walk.play(*keys));
    ASSERT_EQ(run.session->screens().top()->name(), "chart");
    const auto size = run.session->draw().width;
    walk.feed(long_ebb_tests::key("key:return", true));
    walk.feed(long_ebb_tests::key("key:return", false));
    bool gone = false;
    for (int tick = 0; tick < 20; ++tick) {
        ASSERT_TRUE(walk.run_ticks(1));
        gone = gone || run.session->screens().top()->name() == "handoff";
        EXPECT_EQ(run.session->draw().width, size)
            << "tick " << tick << ", on " << run.session->screens().top()->name();
    }
    EXPECT_TRUE(gone) << "the journey was not begun";
}
