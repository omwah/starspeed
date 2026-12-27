// A recording's camera: the take made into keys, the file and what it refuses.
#include "games/wide/screens/film_camera.h"

#include <gtest/gtest.h>

using namespace starspeed::games::screens;
namespace wide = starspeed::games::combat::wide;

namespace {

free_camera::pose at(long long x, int yaw = 0, int fov = 60) {
    free_camera::pose p;
    p.offset = {x, -5000, 200};
    p.yaw = static_cast<std::int32_t>(static_cast<std::uint32_t>(yaw) << 16);
    p.fov = fov;
    return p;
}

} // namespace

TEST(film_camera, an_even_move_is_two_keys_and_the_path_is_the_take) {
    camera_take take;
    take.note(9, std::nullopt, false);
    for (int t = 10; t <= 110; ++t)
        take.note(static_cast<std::uint64_t>(t), at(t * 1000, t * 10), t == 10);
    take.note(111, std::nullopt, false);
    take.note(200, at(5), true);
    const auto path = take.path();
    ASSERT_EQ(path.keys.size(), 4u) << path.text(); // cut, to, game, cut
    EXPECT_FALSE(path.at(9));
    EXPECT_TRUE(path.jumps_at(10));
    EXPECT_EQ(path.at(60)->offset.x, 60000);
    EXPECT_FALSE(path.jumps_at(60));
    EXPECT_FALSE(path.at(150));
    EXPECT_EQ(path.at(5000)->offset.x, 5);
    const auto read = camera_path::parse(path.text(), "a.camera");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->text(), path.text());
    EXPECT_EQ(*read->at(60), *path.at(60));
}

TEST(film_camera, a_move_while_the_replay_stands_is_a_cut) {
    camera_take take;
    take.note(1, at(0), true);
    take.note(2, at(100), false);
    take.note(3, at(200), false);
    take.note(3, at(90000), true);
    take.note(3, at(90000), false);
    take.note(4, at(90100), false);
    const auto path = take.path();
    EXPECT_TRUE(path.jumps_at(3)) << path.text();
    EXPECT_EQ(path.at(2)->offset.x, 100);
    EXPECT_EQ(path.at(3)->offset.x, 90000);
    EXPECT_FALSE(camera_take{}.used());
    EXPECT_TRUE(take.used());
}

TEST(film_camera, a_bend_keeps_its_keys_and_angles_go_the_shorter_way) {
    camera_take take;
    for (int t = 0; t <= 20; ++t)
        take.note(static_cast<std::uint64_t>(t), at(t <= 10 ? t * 1000 : 10000 - (t - 10) * 1000),
                  t == 0);
    const auto path = take.path();
    for (int t = 0; t <= 20; ++t)
        EXPECT_NEAR(static_cast<double>(path.at(static_cast<std::uint64_t>(t))->offset.x),
                    t <= 10 ? t * 1000 : 10000 - (t - 10) * 1000, 128)
            << t;
    const auto half = camera_between(at(0, 32000), at(0, -32000), 32768);
    EXPECT_EQ(static_cast<std::uint32_t>(half.yaw) >> 16, 32768u);
}

TEST(film_camera, a_file_that_is_wrong_says_its_line_and_what_is_accepted) {
    const auto why = [](const std::string& text) {
        const auto r = camera_path::parse(text, "f.camera");
        return r ? std::string() : r.error().message;
    };
    const std::string head = "starspeed-camera 1\n";
    EXPECT_EQ(why(head + "# nothing\n5 cut 0 0 0 0 0 0 60\n9 to 1 1 1 1 1 1 15\n12 game\n"), "");
    EXPECT_NE(why("").find("first line"), std::string::npos);
    EXPECT_NE(why("hello\n").find("line 1"), std::string::npos);
    EXPECT_NE(why(head + "5 jump\n").find("line 2"), std::string::npos);
    EXPECT_NE(why(head + "5 to 0 0 0 0 0 0 60\n").find("begin with `cut`"), std::string::npos);
    EXPECT_NE(why(head + "5 cut 0 0 0 0 0 0 200\n").find("15 to 100"), std::string::npos);
    EXPECT_NE(why(head + "5 cut 0 0 0\n").find("for example"), std::string::npos);
    EXPECT_NE(why(head + "5 game\n5 game\n").find("later tick"), std::string::npos);
    EXPECT_NE(why(head + "5 game now\n").find("nothing after"), std::string::npos);
}
