// 3D scenes without a Lua script: the set file's reader (what it takes and what it refuses, the
// technical ceilings named), the motions in whole numbers (exact ends, never going back, no
// overflow at the edges of the world), the scene's world (the slots, each motion at its ticks, a
// follower in its leader's axes), what a scene is at each tick (waits, words over the picture,
// fades, sounds, the camera), the same on every run, and its screen: the skip key, the ends told,
// and every sound it started stopped however it ends; and the drive's rush (its ramp, the way its
// stars stream, the sky a fight's cockpit draws in the drive).
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "cockpit_test_assets.h"
#include "formats/modern/wav.h"
#include "games/common/present/presentation.h"
#include "games/wide/scene3d/scene3d_between.h"
#include "games/wide/scene3d/scene3d_camera.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_emitters.h"
#include "games/wide/scene3d/scene3d_hold.h"
#include "games/wide/scene3d/scene3d_poses.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/scene3d/scene3d_track.h"
#include "games/wide/scene3d/scene3d_world.h"
#include "games/wide/screens/cinematic_camera.h"
#include "games/wide/screens/fight_view_wide.h"
#include "games/wide/supply/mesh_content.h"
#include "moving_models.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "wide_fight_toys.h"

#include <algorithm>
#include <array>
#include <functional>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed::games::scene3d;
namespace toys = starspeed::test::toys;

// ---- the set file -------------------------------------------------------------------------------

constexpr const char* good_set = R"({
  "format": 1, "seed": 9,
  "sky": {"stars": true, "dust": true},
  "space": [960, 540], "shape": "square",
  "palette_species": "warden",
  "bodies": [
    {"id": "tug", "model": "ships:tug", "kind": "ship", "owner": "player", "at": [0, -9000, 0]},
    {"id": "guard", "model": "fleet.hammers:0", "kind": "craft", "owner": "warden",
     "at": [4194304, -4194304, 7], "turn": [-90, 10, 360], "shown": false, "lights": 5,
     "radius": 80}
  ],
  "cameras": {
    "wide": {"at": [-3000, -16000, 2200], "look_at": [0, -6000, 0], "fov": 50},
    "hero": {"of": "tug", "at": [-1500, 2600, 600], "fov": 60, "motion": {"kind": "fixed"}}
  },
  "paths": {"approach": [[700, -4000, 400], [0, 0, 0]]}
})";

TEST(scene3d_set, a_whole_set_is_read_as_written) {
    const auto read = read_set(good_set, "scenes/3d/s.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->seed, 9);
    EXPECT_TRUE(read->stars && read->dust);
    ASSERT_TRUE(read->space);
    EXPECT_EQ(read->space->width, 960);
    EXPECT_EQ(read->palette_species, "warden");
    ASSERT_EQ(read->bodies.size(), 2u);
    EXPECT_EQ(read->bodies[0].set, "ships");
    EXPECT_EQ(read->bodies[0].entry, "tug");
    EXPECT_EQ(read->bodies[0].owner, "player");
    EXPECT_EQ(read->bodies[1].kind, body_kind::craft);
    EXPECT_EQ(read->bodies[1].at[0], 4194304);
    EXPECT_EQ(read->bodies[1].turn[0], -90);
    EXPECT_FALSE(read->bodies[1].shown);
    EXPECT_EQ(read->bodies[1].lights, 5);
    ASSERT_TRUE(read->bodies[1].radius);
    EXPECT_EQ(*read->bodies[1].radius, 80);
    // (The cameras in the file's order, not the names'.)
    ASSERT_EQ(read->cameras.size(), 2u);
    EXPECT_EQ(read->cameras[0].id, "wide");
    EXPECT_EQ(read->cameras[0].of, "");
    EXPECT_EQ(read->cameras[1].id, "hero");
    EXPECT_EQ(read->cameras[1].of, "tug");
    EXPECT_EQ(read->cameras[1].view.fov, 60);
    EXPECT_EQ(read->cameras[1].view.at.x, -1500);
    ASSERT_EQ(read->paths.at("approach").size(), 2u);
    // (The set alone, with nothing in it, is a scene of empty space.)
    const auto bare = read_set(R"({"format": 1})", "bare.json");
    ASSERT_TRUE(bare);
    EXPECT_TRUE(bare->bodies.empty());
    EXPECT_TRUE(bare->stars);
    EXPECT_FALSE(bare->dust);
}

TEST(scene3d_set, refuses_what_is_wrong_naming_the_place) {
    const std::vector<std::pair<std::string, std::string>> cases{
        {R"({"format": 1,)", "s.json: is not JSON"},
        {R"({"seed": 1})", "'format' is needed"},
        {R"({"format": 2})", "'format' must be a whole number from 1 to 1"},
        {R"({"format": 1, "colour": 3})", "there is nothing called 'colour'"},
        {R"({"format": 1, "timeline": []})", "'timeline' is the script's to say"},
        {R"({"format": 1, "system": {"at": "here", "fleet": "default"}})",
         "system: 'fleet' \"default\" is not read yet"},
        {R"({"format": 1, "system": {}})", "system: 'at' is needed"},
        {R"({"format": 1, "system": {"at": 3}})", "system: 'at' must be a system's name"},
        {R"({"format": 1, "system": {"at": {"cluster": 1}}})",
         "system.at: 'cluster' and 'index' are both needed"},
        {R"({"format": 1, "system": {"at": "here", "hide": ["sys.moon"]}})",
         "system: 'hide' names a star system's bodies"},
        {R"({"format": 1, "system": {"at": "here", "turned": {"sys.world_still": 3}}})",
         "'turned' gives the turn of sys.world, sys.second or sys.sun"},
        {R"({"format": 1, "system": {"at": "here", "turned": {"sys.world": 65536}}})",
         "system.turned: 'sys.world' must be a whole number from 0 to 65535"},
        {R"({"format": 1, "system": {"at": "here", "fleet": "all"}})", "'fleet' must be \"none\""},
        {R"({"format": 1, "system": {"at": "here", "time": 3}})",
         "system: there is nothing called 'time'"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1", "at": "sys.arrival"}]})",
         "bodies[0]: 'at' \"sys.arrival\" is a star system's place, and the set is in no star "
         "system"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1",
                                       "at": {"dock": "sys.second.dock"}}]})",
         "bodies[0]: 'at' names \"sys.second\", a star system's body, and the set is in no star"},
        {R"({"format": 1, "system": {"at": "here"},
             "bodies": [{"id": "a", "model": "s:1", "at": {"dock": "sys.ark.dock"}}]})",
         "bodies[0].at: 'dock' must name a docking place of a star system's body"},
        {R"({"format": 1, "system": {"at": "here"},
             "bodies": [{"id": "a", "model": "s:1", "at": {"dock": "sys.second.dock",
                                                        "turn": "ark"}}]})",
         "bodies[0].at: 'turn' must be \"dock\""},
        {R"({"format": 1, "system": {"at": "here"},
             "bodies": [{"id": "a", "model": "s:1", "at": {"of": "b", "at": [0, 0, 0]}}]})",
         "bodies[0]: 'at' names \"b\", which is no body of the set before this one"},
        {R"({"format": 1, "system": {"at": "here"},
             "bodies": [{"id": "a", "model": "s:1", "at": {"of": "sys.second",
                                                        "optional": true}}]})",
         "bodies[0]: a body's 'at' is not 'optional'"},
        {R"({"format": 1, "system": {"at": "here"},
             "bodies": [{"id": "a", "model": "s:1", "at": {"toward": "sys.sun"}}]})",
         "bodies[0].at: 'distance' must be a whole number from 0 to 4194304"},
        {R"({"format": 1, "system": {"at": "here"},
             "bodies": [{"id": "a", "model": "s:1", "at": {"where": "sys.sun"}}]})",
         "bodies[0]: 'at' must be a place: three whole numbers, \"sys.arrival\""},
        {R"({"format": 1, "system": {"at": "here"},
             "bodies": [{"id": "a", "model": "s:1", "at": "sys.dock"}]})",
         "bodies[0]: 'at' must be a place"},
        {R"({"format": 1, "boxes": {"words": {"kind": "menu"}}})", "'words'"},
        {R"({"format": 1, "boxes": {"corner": {"x": 3}}})", "'kind' is needed"},
        {R"({"format": 1, "boxes": {"words": {"rows": 3}}})", "rows"},
        {R"({"format": 1, "cockpits": {"c": {"layout": "ship"}}})", "cockpits.c: 'of' is needed"},
        {R"({"format": 1, "cockpits": {"c": {"of": "none"}}})",
         "cockpits.c: 'of' names \"none\", which is no body of the set"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "layout": "../seat"}}})",
         "'layout' must be \"ship\""},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "layout": "craft", "window": 1}}})",
         "'window' is a window of the ship: a craft has none"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "layout": "ship", "craft": 1}}})",
         "'craft' is the kind of craft of 'layout' \"craft\""},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "layout": "craft", "craft": 8}}})",
         "'craft' must be a whole number from 0 to 7"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "hud": "layout"}}})",
         "'hud' \"layout\" is the instruments of a layout, which the cockpit has not"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "layout": "ship", "hud": "some"}}})",
         "'hud' must be \"layout\", \"plain\" or \"none\""},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "window": 1}}})",
         "'window' is a window of a layout, which the cockpit has not"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "layout": "ship", "window": 8}}})",
         "'window' must be a whole number from 0 to 7"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "layout": "ship", "picture": "p"}}})",
         "'picture' is the picture of a layout of layouts/cockpits/"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "fov": 10}}})",
         "'fov' must be a whole number from 20 to 120"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "ship": "old"}}})",
         "'ship' must be \"current\""},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cockpits": {"c": {"of": "a", "eye": [0, 0, 0]}}})",
         "cockpits.c: there is nothing called 'eye'"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1", "eye": [0, 1]}]})",
         "bodies[0]: 'eye' must be three whole numbers"},
        {R"({"format": 1, "bodies": [{"id": "Tug", "model": "ships:1"}]})",
         "bodies[0]: 'id' must be a name"},
        {R"({"format": 1, "bodies": [{"id": "tug", "model": "ships"}]})",
         "bodies[0]: 'model' must be \"<set>:<mesh name or number>\""},
        {R"({"format": 1, "bodies": [{"id": "tug"}]})", "bodies[0]: 'model' is needed"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}, {"id": "a", "model": "s:2"}]})",
         "bodies[1]: the id \"a\" is given to two bodies"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1", "kind": "scenery"}]})",
         "'kind' \"scenery\" is not read yet"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1", "at": [0, 4194305, 0]}]})",
         "a technical ceiling"},
        {R"({"format": 1, "cameras": {"c": {"of": "none", "at": [0, 0, 0]}}})",
         "cameras.c: 'of' names \"none\", which is no body of the set"},
        {R"({"format": 1, "cameras": {"c": {"at": [0, 0, 0], "motion": {"kind": "chase"}}}})",
         "cameras.c: a \"chase\" camera follows a body: it needs 'of'"},
        {R"({"format": 1, "cameras": {"c": {"at": [0, 0, 0], "motion": {"kind": "flyby", "ahead": 9, "replace_beyond": 50}}}})",
         "a \"flyby\" camera follows a body"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cameras": {"c": {"of": "a", "at": [0, 0, 0], "frame": "ship_and_target"}}})",
         "cameras.c: a camera with 'frame' \"ship_and_target\" needs 'of' and 'target'"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}, {"id": "b", "model": "s:1"}],
             "cameras": {"c": {"of": "a", "at": [0, 0, 0], "target": "b"}}})",
         "'target' is the second body of 'frame' \"ship_and_target\""},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cameras": {"c": {"of": "a", "at": [0, 0, 0], "target": "a", "frame": "ship_and_target"}}})",
         "'target' names the body the camera is of"},
        {R"({"format": 1, "cameras": {"c": {"target": "b"}}})",
         "cameras.c: 'target' names \"b\", which is no body of the set"},
        {R"({"format": 1, "cameras": {"c": {"look": "b"}}})",
         "cameras.c: 'look' names \"b\", which is no body of the set"},
        {R"({"format": 1, "bodies": [{"id": "a", "model": "s:1"}],
             "cameras": {"c": {"look": "a", "look_at": [0, 1, 0]}}})",
         "'look' and 'look_at' are two aims"},
        {R"({"format": 1, "cameras": {"c": {"look": "sys.world"}}})",
         "cameras.c: 'look' names \"sys.world\", a star system's body, and the set is in no star "
         "system (give 'system')"},
        {R"({"format": 1, "system": {"at": "here"}, "cameras": {"c": {"of": "sys.moon"}}})",
         "cameras.c: 'of' must be a name"},
        {R"({"format": 1, "system": {"at": "here"}, "cameras": {"c": {"look": "sys.sun",
                                                                      "optional": 1}}})",
         "cameras.c: 'optional' must be true or false"},
        {R"({"format": 1, "cameras": {"c": {"cinematic": "hero", "fov": 50}}})",
         "takes only 'of', 'target', 'look' and 'optional' beside 'cinematic', not 'fov'"},
        {R"({"format": 1, "cameras": {"c": {"cinematic": 3}}})",
         "'cinematic' must name a view of layouts/cinematic.json"},
        {R"({"format": 1, "cameras": {"c": {"at": [0, 0, 0], "mode": "look"}}})",
         "a 3D scene's camera has no 'mode'"},
        {R"({"format": 1, "cameras": {"c": {"at": [0, 0, 0], "fov": 500}}})", "cameras.c"},
        {R"({"format": 1, "paths": {"p": [[0, 0, 0]]}})", "paths.p: a path is a list of 2"},
    };
    for (const auto& [text, words] : cases) {
        const auto read = read_set(text, "s.json");
        ASSERT_FALSE(read) << text;
        EXPECT_NE(read.error().message.find(words), std::string::npos)
            << text << "\n" << read.error().message;
        EXPECT_TRUE(read.error().message.starts_with("s.json: ")) << read.error().message;
    }
}

TEST(scene3d_set, a_camera_may_stand_as_far_off_as_the_world_goes) {
    const auto read = read_set(R"({"format": 1, "cameras": {"far": {
        "at": [23000, -4194304, 1000], "look_at": [8300, 40000, 700],
        "motion": {"kind": "drift", "to": [21000, -41000, 1500], "seconds": 7}}}})",
                               "s.json");
    ASSERT_TRUE(read) << read.error().message;
    const auto& view = read->cameras.front().view;
    EXPECT_EQ(view.at.y, -4194304);
    EXPECT_EQ(view.look_at.y, 40000);
    EXPECT_EQ(view.motion.to.y, -41000);
    const auto over =
        read_set(R"({"format": 1, "cameras": {"far": {"at": [0, 4194305, 0]}}})", "s.json");
    ASSERT_FALSE(over);
    EXPECT_NE(over.error().message.find("from -4194304 to 4194304"), std::string::npos)
        << over.error().message;
}

TEST(scene3d_set, reads_cockpits_in_their_order_and_a_bodys_eye) {
    const auto read = read_set(R"({
      "format": 1,
      "bodies": [
        {"id": "tug", "model": "ships:1", "owner": "player", "eye": [0, 400, -100]},
        {"id": "guard", "model": "ships:2"}
      ],
      "cockpits": {
        "seat": {"of": "tug", "layout": "ship", "window": 2, "fov": 70, "ship": "new"},
        "clean": {"of": "tug", "layout": "ship", "hud": "none"},
        "raider": {"of": "guard", "layout": "raider", "picture": "raider_cockpit", "hud": "plain"},
        "bare": {"of": "guard"},
        "hornet": {"of": "guard", "layout": "craft", "craft": 1},
        "missile": {"of": "guard", "layout": "craft", "hud": "none"},
        "wide": {"of": "guard", "layout": "Wide-Seat.v2"}
      }
    })",
                               "s.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->bodies[0].eye, (std::array<std::int64_t, 3>{0, 400, -100}));
    EXPECT_FALSE(read->bodies[1].eye);
    ASSERT_EQ(read->cockpits.size(), 7u);
    using layout = cockpit_record::layout_kind;
    using hud = cockpit_record::hud_kind;
    const auto& seat = read->cockpits[0];
    EXPECT_EQ(seat.id, "seat");
    EXPECT_EQ(seat.of, "tug");
    EXPECT_EQ(seat.layout, layout::ship);
    EXPECT_EQ(seat.window, 2);
    EXPECT_EQ(seat.fov, 70);
    EXPECT_TRUE(seat.new_ship);
    EXPECT_EQ(seat.shown_hud(), hud::layout) << "a layout's instruments, where it has one";
    EXPECT_EQ(read->cockpits[1].shown_hud(), hud::none);
    const auto& raider = read->cockpits[2];
    EXPECT_EQ(raider.layout, layout::named);
    EXPECT_EQ(raider.layout_name, "raider");
    EXPECT_EQ(raider.picture, "raider_cockpit");
    EXPECT_EQ(raider.shown_hud(), hud::plain);
    const auto& bare = read->cockpits[3];
    EXPECT_EQ(bare.layout, layout::none);
    EXPECT_EQ(bare.window, -1);
    EXPECT_EQ(bare.fov, 0);
    EXPECT_FALSE(bare.new_ship);
    EXPECT_EQ(bare.shown_hud(), hud::none) << "nothing over the view, where it has no layout";
    EXPECT_EQ(read->cockpits[4].layout, layout::craft);
    EXPECT_EQ(read->cockpits[4].craft, 1);
    EXPECT_EQ(read->cockpits[4].shown_hud(), hud::layout);
    EXPECT_EQ(read->cockpits[5].craft, -1) << "the missile's panel";
    EXPECT_EQ(read->cockpits[6].layout, layout::named) << "any plain name of a file";
    EXPECT_EQ(read->cockpits[6].layout_name, "Wide-Seat.v2");
    // The script's own: the same keys, its body checked by the scene.
    const auto made = read_cockpit(nlohmann::json::parse(R"({"of": "x", "hud": "plain"})"), "mine",
                                   "s.new_cockpit");
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(made->id, "mine");
    EXPECT_EQ(made->shown_hud(), hud::plain);
    EXPECT_FALSE(read_cockpit(nlohmann::json::parse(R"({"of": "x", "hud": "layout"})"), "mine",
                              "s.new_cockpit"));
}

TEST(scene3d_set, refuses_objects_too_deep_inside_each_other_without_reading_them) {
    const std::string deep =
        R"({"format": 1, "cameras": {"c": )" + std::string(1000000, '[') + std::string(1000000, ']') + "}}";
    const auto read = read_set(deep, "s.json");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("more than 256 deep"), std::string::npos)
        << read.error().message;
    // (Brackets in words are words.)
    const auto worded = read_set(R"({"format": 1, "palette_species": ")" + std::string(300, '[') + "\"}",
                                 "s.json");
    ASSERT_TRUE(worded) << worded.error().message;
}

TEST(scene3d_set, refuses_a_file_past_its_technical_ceiling) {
    std::string big = R"({"format": 1, "paths": {"p": [)";
    for (std::size_t i = 0; i <= ceilings::path_points; ++i)
        big += std::string(i ? "," : "") + "[0,0,0]";
    big += "]}}";
    const auto read = read_set(big, "s.json");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("(a technical ceiling)"), std::string::npos);
    const auto huge = read_set(std::string(ceilings::file_bytes + 1, ' '), "s.json");
    ASSERT_FALSE(huge);
    EXPECT_NE(huge.error().message.find("a technical ceiling of a 3D scene's set file"),
              std::string::npos);
}

// ---- the motions ------------------------------------------------------------------------------

TEST(scene3d_track, every_ease_is_exact_at_both_ends_and_never_goes_back) {
    for (const auto e : {ease::linear, ease::in, ease::out, ease::in_out}) {
        EXPECT_EQ(eased(e, 0), 0);
        EXPECT_EQ(eased(e, whole_share), whole_share);
        std::int64_t last = 0;
        for (std::int64_t s = 0; s <= whole_share; ++s) {
            const auto now = eased(e, s);
            ASSERT_GE(now, last) << static_cast<int>(e) << " at " << s;
            ASSERT_LE(now, whole_share);
            last = now;
        }
    }
    EXPECT_LT(eased(ease::in, whole_share / 2), whole_share / 2);
    EXPECT_GT(eased(ease::out, whole_share / 2), whole_share / 2);
    EXPECT_EQ(eased(ease::in_out, whole_share / 2), whole_share / 2);
    EXPECT_FALSE(ease_named("bounce"));
}

TEST(scene3d_track, a_path_is_exact_at_its_ends_and_through_its_points_at_the_worlds_edges) {
    const std::int64_t edge = ceilings::place * 256;
    const std::vector<vec64> points{{-edge, -edge, -edge}, {edge, edge, 0}, {-edge, edge, edge},
                                    {edge, -edge, edge}};
    for (const bool smooth : {false, true}) {
        EXPECT_EQ(along(points, smooth, 0), points.front());
        EXPECT_EQ(along(points, smooth, whole_share), points.back());
        // (Each stretch takes the same share of the time: the inner points are passed exactly.)
        const std::vector<vec64> three(points.begin(), points.begin() + 3);
        EXPECT_EQ(along(three, smooth, whole_share / 2), three[1]);
        for (std::int64_t s = 0; s <= whole_share; s += 97) {
            const auto p = along(points, smooth, s);
            // (Catmull-Rom may go a little past its points, never past twice the world.)
            ASSERT_LE(std::abs(p.x), 2 * edge);
            ASSERT_LE(std::abs(p.y), 2 * edge);
            ASSERT_LE(std::abs(p.z), 2 * edge);
        }
    }
    // A straight line goes evenly.
    const std::vector<vec64> line{{0, 0, 0}, {65536, -65536, 256}};
    EXPECT_EQ(along(line, false, whole_share / 4), (vec64{16384, -16384, 64}));
}

TEST(scene3d_track, angles_turn_the_short_way_and_a_spin_comes_round_exactly) {
    EXPECT_EQ(angle_of_degrees(90), 1u << 30);
    EXPECT_EQ(angle_of_degrees(-90), 3u << 30);
    EXPECT_EQ(angle_of_degrees(720), 0u);
    // From 350 to 10 degrees is 20 degrees forward, through 0.
    const auto from = angle_of_degrees(350), to = angle_of_degrees(10);
    EXPECT_EQ(angle_between(from, to, whole_share / 2), 0u);
    EXPECT_EQ(angle_between(from, to, whole_share), to);
    turn_track spin;
    spin.what = turn_track::kind::spin;
    spin.from = {angle_of_degrees(30), 0, 0};
    spin.per_second = {360, -720, 7};
    spin.begun = 100;
    const auto later = spun(spin, 100 + 70 * 360, 70); // (7 turns of the third in 360 seconds)
    EXPECT_EQ(later, spin.from);
    EXPECT_EQ(spun(spin, 100 + 35, 70)[0], angle_of_degrees(210));
}

TEST(scene3d_track, a_body_faces_along_the_axes) {
    const auto right = facing_toward({0, 0, 0}, {100, 0, 0});
    ASSERT_TRUE(right);
    EXPECT_EQ((*right)[0], 1u << 30);
    EXPECT_EQ((*right)[1], 0u);
    const auto up = facing_toward({0, 0, 0}, {0, 0, 5});
    ASSERT_TRUE(up);
    EXPECT_EQ((*up)[1], 1u << 30);
    EXPECT_FALSE(facing_toward({1, 2, 3}, {1, 2, 3}));
}

// ---- the world --------------------------------------------------------------------------------

/// Finds every model: the set's first letter's place, the entry's number.
model_finder any_model() {
    return [](std::string_view set, std::string_view) -> starspeed::core::result<found_model> {
        if (set == "none")
            return starspeed::core::fail(starspeed::core::errc::not_found, "no such set");
        return found_model{static_cast<std::uint16_t>((set == "fleet" ? 1 : 0) << 8 | 3), 50};
    };
}

body_record body(std::string id, std::string owner = "none", body_kind kind = body_kind::ship) {
    body_record b;
    b.id = std::move(id);
    b.set = "ships", b.entry = "1";
    b.owner = std::move(owner);
    b.kind = kind;
    return b;
}

struct world_fixture {
    toys::rig rig;
    world w{rig.env(), 70};
};

TEST(scene3d_world, the_players_ship_is_body_0_and_the_others_from_2) {
    world_fixture f;
    auto& w = f.w;
    const auto a = w.add(body("raider"), any_model(), 0);
    const auto tug = w.add(body("tug", "player"), any_model(), 0);
    const auto craft = w.add(body("hornet", "player", body_kind::craft), any_model(), 0);
    const auto second = w.add(body("spare", "player"), any_model(), 0);
    ASSERT_TRUE(a && tug && craft && second);
    EXPECT_EQ(*a, 2);
    EXPECT_EQ(*tug, 0);
    EXPECT_EQ(*craft, 3);
    EXPECT_EQ(*second, 4);
    EXPECT_FALSE(w.add(body("raider"), any_model(), 0)) << "an id is given once";
    auto none = body("x");
    none.set = "none";
    const auto refused = w.add(none, any_model(), 0);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("no such set"), std::string::npos);
    const auto& bodies = w.fight().world_ref().bodies;
    EXPECT_EQ(bodies[0].state(), 0x105);
    EXPECT_EQ(bodies[3].state(), 0x103);
    EXPECT_EQ(bodies[2].state(), 0x205);
    EXPECT_EQ(bodies[1].state(), 0) << "the turret's slot stays empty";
    EXPECT_EQ(bodies[2].model, 3);
    // Hidden, it is in no one's view; shown again, it is as it was.
    w.show(2, false);
    EXPECT_EQ(bodies[2].state(), 0);
    w.show(2, true);
    EXPECT_EQ(bodies[2].state(), 0x205);
    // Taken out, its id may be given again.
    w.remove(2);
    EXPECT_EQ(w.slot_of("raider"), -1);
    EXPECT_TRUE(w.add(body("raider"), any_model(), 0));
}

TEST(scene3d_world, holds_no_more_bodies_than_its_technical_ceiling) {
    world_fixture f;
    for (int i = 0; i < ceilings::bodies; ++i)
        ASSERT_TRUE(f.w.add(body("b" + std::to_string(i)), any_model(), 0)) << i;
    const auto past = f.w.add(body("one_more"), any_model(), 0);
    ASSERT_FALSE(past);
    EXPECT_NE(past.error().message.find("(a technical ceiling)"), std::string::npos);
}

TEST(scene3d_world, a_move_is_at_its_end_at_its_last_tick_and_a_velocity_by_the_ticks_gone) {
    world_fixture f;
    auto& w = f.w;
    const int a = *w.add(body("a"), any_model(), 0);
    const int b = *w.add(body("b"), any_model(), 0);
    w.move(a, {fine_place({1000, 2000, -300})}, false, 70, ease::in_out, true, 10);
    w.velocity(b, fine_place({700, 0, -70}), 10);
    for (std::int64_t t = 10; t <= 80; ++t) {
        w.step(t);
        EXPECT_EQ(w.still(a, t), t >= 80) << t;
    }
    EXPECT_EQ(w.at(a), fine_place({1000, 2000, -300}));
    EXPECT_EQ(w.fight().world_ref().bodies[static_cast<std::size_t>(a)].at.x, 1000 * 256);
    EXPECT_EQ(w.at(b), fine_place({700, 0, -70})) << "a second's velocity in 70 ticks";
    EXPECT_FALSE(w.still(b, 1000));
    // The nose went the way it flew: right and ahead, not up or down at the end.
    const auto& moved = w.fight().world_ref().bodies[static_cast<std::size_t>(a)];
    EXPECT_GT(moved.heading, 0u);
    EXPECT_LT(moved.heading, 1u << 30);
    // A place is at once, and ends the motion.
    w.place(b, fine_place({5, 5, 5}), std::array<angle, 3>{angle_of_degrees(90), 0, 0}, 90);
    w.step(200);
    EXPECT_EQ(w.at(b), fine_place({5, 5, 5}));
    EXPECT_EQ(w.fight().world_ref().bodies[static_cast<std::size_t>(b)].heading, 1u << 30);
}

TEST(scene3d_world, a_follower_keeps_its_place_in_its_leaders_axes) {
    world_fixture f;
    auto& w = f.w;
    const int leader = *w.add(body("leader"), any_model(), 0);
    const int wing = *w.add(body("wing"), any_model(), 0);
    w.place(leader, fine_place({100, 0, 0}), std::array<angle, 3>{angle_of_degrees(90), 0, 0}, 0);
    w.follow(wing, leader, fine_place({-30, 10, 0}), 0);
    w.step(0);
    // (Turned to the right, the leader's ahead is the world's x and its right the world's -y:
    // 30 units to its left and 10 ahead is 30 along y and 10 along x.)
    const auto at = w.at(wing);
    EXPECT_NEAR(static_cast<double>(at.x), 110 * 256, 2);
    EXPECT_NEAR(static_cast<double>(at.y), 30 * 256, 2);
    EXPECT_EQ(at.z, 0);
    // Taken out, the leader leaves its follower where it was.
    w.remove(leader);
    w.step(1);
    EXPECT_EQ(w.at(wing), at);
}

TEST(scene3d_world, keeps_a_follower_and_a_curve_within_the_worlds_range) {
    world_fixture f;
    auto& w = f.w;
    const std::int64_t edge = ceilings::place * 256;
    const int leader = *w.add(body("leader"), any_model(), 0);
    const int wing = *w.add(body("wing"), any_model(), 0);
    const int swing = *w.add(body("swing"), any_model(), 0);
    w.place(leader, fine_place({ceilings::place, 0, 0}), std::nullopt, 0);
    w.follow(wing, leader, fine_place({ceilings::place, 0, 0}), 0);
    // (A curve through the edge goes past it between its points.)
    w.place(swing, fine_place({0, 0, 0}), std::nullopt, 0);
    w.move(swing, {fine_place({ceilings::place, 0, 0}), fine_place({0, 0, 0})}, true, 100,
           ease::linear, false, 0);
    for (std::int64_t t = 0; t <= 100; ++t) {
        w.step(t);
        ASSERT_LE(w.at(swing).x, edge) << t;
    }
    EXPECT_EQ(w.at(wing).x, edge);
    EXPECT_EQ(w.fight().world_ref().bodies[static_cast<std::size_t>(wing)].at.x, edge);
}

// ---- what a scene is at each tick ----------------------------------------------------------------

struct scene_fixture {
    toys::rig rig;
    director d{[this] {
        director_setup s;
        s.env = rig.env();
        s.models = any_model();
        s.seed = 3;
        s.log = true;
        // (The sounds whose names end in "loop", and the hum, play until they are stopped.)
        s.cue_loops = [](std::string_view cue) {
            return cue.ends_with("loop") || cue == "effect.hum";
        };
        return s;
    }()};
};

TEST(scene3d_between, draws_part_of_the_way_only_what_moved_there_and_puts_it_back) {
    scene_fixture f;
    auto& w = f.d.bodies();
    const int flies = *w.add(body("flies"), any_model(), 0);
    const int put = *w.add(body("put"), any_model(), 0);
    w.velocity(flies, fine_place({700, 0, 0}), 0);
    w.step(1);
    between kept;
    kept.keep(f.d);
    const auto& bodies = w.fight().world_ref().bodies;
    const auto was = bodies[static_cast<std::size_t>(flies)].at;
    w.step(2);
    w.place(put, fine_place({500, 500, 0}), std::nullopt, 2);
    const auto now = bodies[static_cast<std::size_t>(flies)].at;
    const auto placed = bodies[static_cast<std::size_t>(put)].at;
    ASSERT_NE(was.x, now.x);
    {
        const between::picture part(&kept, f.d, 32768);
        EXPECT_NEAR(bodies[static_cast<std::size_t>(flies)].at.x, (was.x + now.x) / 2, 1);
        EXPECT_EQ(bodies[static_cast<std::size_t>(put)].at, placed) << "put there, not moved there";
    }
    EXPECT_EQ(bodies[static_cast<std::size_t>(flies)].at, now) << "the scene is as it was";
    // Nothing kept, or a picture of the last tick itself, moves nothing.
    const between::picture none(nullptr, f.d, 32768);
    const between::picture whole_tick(&kept, f.d, 65536);
    EXPECT_EQ(bodies[static_cast<std::size_t>(flies)].at, now);
}

TEST(scene3d_emitters, a_body_put_a_little_farther_every_tick_leaves_a_trail_and_a_burst_stays_in) {
    toys::rig rig;
    director_setup s;
    s.env = rig.env();
    s.models = any_model();
    s.seed = 3;
    starspeed::games::supply::particle_effect puff;
    puff.colours = {{200, 200, 200}};
    puff.life = 1, puff.rate = 50, puff.burst = 30, puff.speed = {100, 100};
    s.particles["puff"] = puff;
    starspeed::games::supply::model_emitter leak;
    leak.id = "leak", leak.effect = "puff", leak.facing = {0, 0, 0.0001f};
    s.emitters["ships:1"] = {leak};
    director d(std::move(s));
    const int slot = *d.bodies().add(body("ship"), any_model(), 0);
    emitters trails(d);
    for (int t = 0; t < 200; ++t) {
        d.bodies().place(slot, fine_place({t * 10, 0, 0}), std::nullopt, d.tick());
        d.settle();
        trails.note(d, d.tick());
        EXPECT_LE(trails.kept(), 3u);
        d.advance();
    }
    // As many as fly at once, each still going as the ship did when it left, and up a little.
    const auto now = static_cast<double>(d.shown_tick());
    const auto seen = trails.at(now, {}, 1);
    EXPECT_NEAR(static_cast<double>(seen.size()), 50, 20);
    double highest = 0;
    for (const auto& p : seen) {
        EXPECT_NEAR(p.at[0], 1990, 30);
        highest = std::max(highest, p.at[1]);
    }
    EXPECT_GT(highest, 60) << "the shortest way it faces is still a way";
    // A burst past the world's edge is let off at the edge, not round on the other side.
    particle_burst burst;
    burst.effect = "puff";
    burst.at = {std::int64_t{1} << 40, 0, 0};
    d.burst(burst);
    d.settle();
    trails.note(d, d.tick());
    d.advance();
    const auto with = trails.at(static_cast<double>(d.shown_tick()) + 1, {}, 1);
    EXPECT_GT(std::ranges::count_if(with, [](const auto& p) { return p.at[0] > 100000; }), 5);
    EXPECT_EQ(std::ranges::count_if(with, [](const auto& p) { return p.at[0] < -100000; }), 0);
}

TEST(scene3d_emitters, follow_their_bodies_and_the_scene_is_the_same_with_them_or_without) {
    // Two scenes alike, the particles of one of them worked out at every tick.
    toys::rig rig;
    const auto made = [&rig] {
        director_setup s;
        s.env = rig.env();
        s.models = any_model();
        s.seed = 3;
        starspeed::games::supply::particle_effect puff;
        puff.colours = {{200, 200, 200}};
        puff.life = 1, puff.rate = 50, puff.burst = 30, puff.speed = {100, 100};
        s.particles["puff"] = puff;
        starspeed::games::supply::model_emitter leak, wake;
        leak.id = "leak", leak.effect = "puff", leak.facing = {1, 0, 0}, leak.from_damage = 40;
        wake.id = "wake", wake.effect = "puff", wake.facing = {0, -1, 0}, wake.drive = true;
        wake.nozzle = {40, 40};
        s.emitters["ships:1"] = {leak, wake};
        return s;
    };
    director with(made()), without(made());
    int slot = -1;
    for (auto* d : {&with, &without}) {
        slot = *d->bodies().add(body("ship"), any_model(), 0);
        d->bodies().velocity(slot, fine_place({700, 0, 0}), 0);
    }
    ASSERT_NE(with.emitters_of(slot), nullptr) << with.bodies().model_of(slot);
    emitters trails(with);
    const auto run = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            for (auto* d : {&with, &without})
                d->settle();
            trails.note(with, with.tick());
            trails.at(static_cast<double>(with.tick()) - 0.5, {}, 1);
            for (auto* d : {&with, &without})
                d->advance();
        }
    };
    const auto count = [&] {
        return trails.at(static_cast<double>(with.shown_tick()), {}, 1).size();
    };
    run(80);
    EXPECT_EQ(count(), 0u) << "the drive does not burn, and the leak waits for damage";
    with.glow(slot, 100), without.glow(slot, 100);
    run(80);
    const auto wake = count();
    EXPECT_GT(wake, 30u);
    // (The ship flies along x, and gives its wake off to one side, across a nozzle 40 high to each
    // side of its middle.)
    double least = 1e9, most = -1e9;
    for (const auto& p : trails.at(static_cast<double>(with.shown_tick()), {}, 1))
        least = std::min(least, p.at[1]), most = std::max(most, p.at[1]);
    EXPECT_GT(most - least, 50);
    EXPECT_LE(most - least, 80 + 1);
    with.emit(slot, "leak", 100), without.emit(slot, "leak", 100);
    run(80);
    EXPECT_GT(count(), wake + 20);
    particle_burst burst;
    burst.effect = "puff", burst.body = slot;
    const auto before = count();
    with.burst(burst), without.burst(burst);
    run(4);
    EXPECT_GT(count(), before + 15);
    with.glow(slot, 0), without.glow(slot, 0);
    with.emit(slot, "leak", 0), without.emit(slot, "leak", 0);
    run(80);
    EXPECT_EQ(count(), 0u) << "each has had its second";
    EXPECT_EQ(with.bodies().at(slot).x, without.bodies().at(slot).x);
    EXPECT_EQ(with.random(30000), without.random(30000));
}

TEST(scene3d_director, a_wait_is_due_at_exactly_its_tick_and_a_body_wait_as_its_motions_end) {
    scene_fixture f;
    auto& d = f.d;
    EXPECT_TRUE(d.due());
    d.wait_ticks(5);
    for (int t = 0; t < 5; ++t) {
        EXPECT_FALSE(d.due()) << t;
        d.settle();
        d.advance();
    }
    EXPECT_EQ(d.tick(), 5);
    EXPECT_TRUE(d.due());
    ASSERT_TRUE(d.take_set(*read_set(good_set, "s.json")));
    const int tug = d.bodies().slot_of("tug");
    d.bodies().move(tug, {fine_place({0, 0, 0})}, true, 30, ease::out, false, d.tick());
    d.wait_body(tug);
    int waited = 0;
    while (!d.due()) {
        d.settle();
        d.advance();
        ++waited;
    }
    EXPECT_EQ(waited, 30);
}

// ---- how the bodies' models stand
// ----------------------------------------------------------------

/// A director whose models are all the gate of moving_models.h, ten units to one of its file's.
struct gate_scene {
    toys::rig rig;
    director d{[this] {
        director_setup s;
        s.env = rig.env();
        s.models = any_model();
        s.moves = [](std::string_view, std::string_view) {
            const auto file = starspeed::test::gate_maker().file();
            auto moves = *starspeed::games::supply::read_model_moves(file, 10);
            // (The door's stop below, where it is half way up, and its stop above.)
            moves.clips[0].marks = {
                {0, "down"}, {1'000'000, "half", "effect.half"}, {2'000'000, "up"}};
            return starspeed::core::result<
                std::shared_ptr<const starspeed::games::supply::model_moves>>(
                std::make_shared<const starspeed::games::supply::model_moves>(std::move(moves)));
        };
        starspeed::games::supply::particle_effect puff;
        puff.colours = {{200, 200, 200}};
        puff.life = 1, puff.rate = 50;
        s.particles["puff"] = puff;
        starspeed::games::supply::model_emitter steam;
        steam.id = "steam", steam.effect = "puff", steam.facing = {0, 0, 1}, steam.node = "door";
        s.emitters["ships:1"] = {steam};
        return s;
    }()};
    int slot = *d.bodies().add(body("gate"), any_model(), 0);
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) {
            d.settle();
            d.advance();
        }
    }
    /// How far up the door has gone at the tick `now`, in the game's units.
    double door_up(double now) const {
        const auto parts = carried_of(d, slot, now);
        return parts ? static_cast<double>(parts->of("door")->place({0, 0, 0})[2]) : 0;
    }
};

TEST(scene3d_poses, a_clip_plays_at_its_speed_holds_its_end_and_a_loop_comes_round) {
    gate_scene f;
    auto& w = f.d.bodies();
    const int rate = w.ticks_per_second();
    EXPECT_FALSE(pose_of(w, f.slot, 0)) << "as its file leaves it";
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = "open"}));
    EXPECT_EQ(w.clip_of(f.slot).ticks(rate), 2 * rate);
    EXPECT_NEAR(f.door_up(rate / 2.0), 10, 0.01) << "a quarter of the way up its 40 units";
    EXPECT_NEAR(f.door_up(rate + 0.5), 20 + 20.0 / rate / 2, 0.01) << "between two ticks";
    f.d.wait_clip(f.slot);
    f.run(2 * rate - 1);
    EXPECT_FALSE(f.d.due());
    f.run(1);
    EXPECT_TRUE(f.d.due());
    EXPECT_NEAR(f.door_up(9.0 * rate), 40, 0.01) << "held at its end";
    // Backwards at twice the speed: from its end, in half the time.
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = "open", .speed = -200}));
    const double begun = static_cast<double>(f.d.tick());
    EXPECT_EQ(w.clip_of(f.slot).ticks(rate), rate);
    EXPECT_NEAR(f.door_up(begun), 40, 0.01);
    EXPECT_NEAR(f.door_up(begun + rate / 2.0), 20, 0.01);
    EXPECT_NEAR(f.door_up(begun + rate), 0, 0.01);
    // A loop begun half a second in.
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = "open", .loop = true, .start = rate / 2}));
    EXPECT_FALSE(w.clip_of(f.slot).ticks(rate));
    EXPECT_NEAR(f.door_up(begun), 10, 0.01);
    EXPECT_NEAR(f.door_up(begun + 2 * rate), 10, 0.01);
    EXPECT_FALSE(w.clip_done(f.slot, f.d.tick() + 100000));
    ASSERT_TRUE(f.d.animate(f.slot, {}));
    EXPECT_FALSE(pose_of(w, f.slot, begun)) << "as its file leaves it again";
}

/// A director whose models are all the face of moving_models.h.
struct face_scene {
    toys::rig rig;
    director d{[this] {
        director_setup s;
        s.env = rig.env();
        s.models = any_model();
        s.moves = [](std::string_view, std::string_view) {
            auto moves = *starspeed::games::supply::read_model_moves(
                starspeed::test::face_maker().file(), 10);
            moves.expressions = {{"happy", {{"smile", 80}}}, {"stern", {}}};
            return starspeed::core::result<
                std::shared_ptr<const starspeed::games::supply::model_moves>>(
                std::make_shared<const starspeed::games::supply::model_moves>(std::move(moves)));
        };
        return s;
    }()};
    int slot = *d.bodies().add(body("face"), any_model(), 0);
    void run(std::int64_t ticks) {
        for (std::int64_t t = 0; t < ticks; ++t) {
            d.settle();
            d.advance();
        }
    }
    /// How much of a shape the face has now.
    double level(const std::string& shape) const {
        const auto pose = pose_of(d.bodies(), slot, static_cast<double>(d.tick()));
        double out = 0;
        if (pose)
            for (const auto& one : pose->shapes)
                out += one.shape == shape ? one.level : 0;
        return out;
    }
    /// The widest its mouth is in so many ticks.
    double widest(std::int64_t ticks) {
        double out = 0;
        for (std::int64_t t = 0; t < ticks; ++t) {
            out = std::max(out, level("mouth_open"));
            run(1);
        }
        return out;
    }
    saying line(const std::string& text, int letters_per_second = 0) const {
        saying s;
        s.box = "words";
        s.text = text;
        s.body = slot;
        s.letters_per_second = letters_per_second;
        return s;
    }
};

TEST(scene3d_poses, a_face_comes_to_an_expression_from_where_it_was_and_back) {
    face_scene f;
    EXPECT_FALSE(pose_of(f.d.bodies(), f.slot, 0));
    ASSERT_TRUE(f.d.express(f.slot, "happy", 100, 10));
    f.run(5);
    EXPECT_NEAR(f.level("smile"), 0.4, 0.01);
    ASSERT_TRUE(f.d.express(f.slot, "stern", 100, 10));
    EXPECT_NEAR(f.level("smile"), 0.4, 0.01) << "no jump";
    f.run(10);
    EXPECT_EQ(f.level("smile"), 0) << "what another expression has not goes";
    ASSERT_TRUE(f.d.express(f.slot, "smile", 50)) << "a shape is an expression by itself";
    ASSERT_TRUE(f.d.shape(f.slot, "mouth_open", 30));
    EXPECT_NEAR(f.level("smile"), 0.5, 1e-9);
    EXPECT_NEAR(f.level("mouth_open"), 0.3, 1e-9);
    ASSERT_TRUE(f.d.express(f.slot, ""));
    EXPECT_EQ(f.level("smile") + f.level("mouth_open"), 0);
    const auto refused = f.d.express(f.slot, "angry");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("'happy', 'stern', 'mouth_open', 'smile'"),
              std::string::npos)
        << refused.error().message;
    EXPECT_FALSE(f.d.shape(f.slot, "happy", 100));
}

TEST(scene3d_poses, the_mouth_of_who_speaks_moves_till_the_line_ends_is_replaced_or_taken_away) {
    face_scene f;
    const std::string text = "All aboard, and away we go again.";
    f.d.say(f.line(text, 30));
    const auto lasts = starspeed::games::animation::ticks_to_say(
        static_cast<std::int64_t>(text.size()), 30, f.d.bodies().ticks_per_second());
    EXPECT_GT(f.widest(lasts), 0.5);
    EXPECT_EQ(f.widest(100), 0) << "the words still stand, and nobody says them";
    // Words that are there at once are said meanwhile; words in their place end them.
    f.d.say(f.line(text));
    EXPECT_GT(f.widest(40), 0.5);
    auto other = f.line("Hush");
    other.body = -1;
    f.d.say(other);
    f.run(8);
    EXPECT_EQ(f.widest(100), 0);
    f.d.say(f.line(text));
    f.run(20);
    f.d.unsay("words");
    f.run(8);
    EXPECT_EQ(f.widest(100), 0);
}

TEST(scene3d_director, a_key_first_shows_all_of_what_is_typed_out_and_then_goes_on) {
    face_scene f;
    f.d.say(f.line("All aboard, and away we go again.", 10));
    f.d.wait_key(-1, "words");
    f.run(35);
    ASSERT_EQ(f.d.sayings(f.d.tick()).size(), 1u);
    const auto shown = [&] {
        return f.d.letters_shown(*f.d.sayings(f.d.tick()).front(), f.d.tick());
    };
    EXPECT_EQ(shown(), 5) << "half a second of ten a second";
    f.d.press_key();
    EXPECT_FALSE(shown()) << "all of them";
    EXPECT_FALSE(f.d.due());
    f.run(8);
    EXPECT_EQ(f.widest(100), 0) << "and the mouth is shut";
    f.d.press_key();
    EXPECT_TRUE(f.d.due());
    EXPECT_TRUE(f.d.sayings(f.d.tick()).empty());
}

TEST(scene3d_poses, a_name_the_model_has_not_is_refused_with_those_it_has) {
    gate_scene f;
    const auto clip = f.d.animate(f.slot, clip_order{.clip = "shut"});
    ASSERT_FALSE(clip);
    EXPECT_NE(clip.error().message.find("no clip 'shut'. Its clips are: 'open', 'swing'"),
              std::string::npos)
        << clip.error().message;
    const auto part = f.d.has_part(f.slot, "window");
    ASSERT_FALSE(part);
    EXPECT_NE(part.error().message.find("'door'"), std::string::npos) << part.error().message;
    scene_fixture none; // (its models have nothing that moves)
    const int slot = *none.d.bodies().add(body("ship"), any_model(), 0);
    EXPECT_FALSE(none.d.animate(slot, clip_order{.clip = "open"}));
    EXPECT_FALSE(none.d.has_part(slot, "door"));
}

TEST(scene3d_poses, a_part_is_turned_and_slid_from_where_it_has_come_to) {
    gate_scene f;
    auto& w = f.d.bodies();
    w.slide_part(f.slot, "door", fine_place({0, 0, 40}), 10, ease::linear, 0);
    f.d.wait_part(f.slot, "door");
    EXPECT_NEAR(f.door_up(5), 20, 0.01);
    EXPECT_NEAR(f.door_up(5.5), 22, 0.01);
    f.run(5);
    // Turned back half way: from there, with no step.
    w.slide_part(f.slot, "door", {}, 10, ease::linear, f.d.tick());
    EXPECT_NEAR(f.door_up(5), 20, 0.01);
    EXPECT_FALSE(f.d.due());
    f.run(10);
    EXPECT_TRUE(f.d.due());
    EXPECT_NEAR(f.door_up(15), 0, 0.01);
    // A quarter turn about its middle leaves its middle and takes what is to its right ahead or
    // astern of it.
    const auto door_way = [&] { return carried_of(f.d, f.slot, 15)->of("door")->way({1, 0, 0}); };
    const auto before = door_way();
    w.turn_part(f.slot, "door", {angle_of_degrees(90), 0, 0}, 0, ease::linear, f.d.tick());
    const auto after = door_way();
    EXPECT_NEAR(before[0] * after[0] + before[1] * after[1] + before[2] * after[2], 0, 0.01);
    w.spin_part(f.slot, "door", {90, 0, 0}, f.d.tick());
    EXPECT_FALSE(w.part_done(f.slot, "door", f.d.tick() + 100000));
}

TEST(scene3d_poses, lamps_and_emitters_go_with_their_part_and_others_stay) {
    gate_scene f;
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = "open"}));
    starspeed::games::supply::model_light on_door, on_gate;
    on_door.at = on_gate.at = {5, 0, 20};
    on_door.node = "door";
    const auto parts = carried_of(f.d, f.slot, 1000);
    ASSERT_TRUE(parts);
    const auto moved = carried_lamps({on_door, on_gate}, *parts);
    EXPECT_NEAR(moved[0].at[2], 60, 0.01);
    EXPECT_EQ(moved[1].at, on_gate.at);
    emitters trails(f.d);
    for (int t = 0; t < 4 * f.d.bodies().ticks_per_second(); ++t) {
        f.d.settle();
        trails.note(f.d, f.d.tick());
        f.d.advance();
    }
    const auto seen = trails.at(static_cast<double>(f.d.shown_tick()), {}, 1);
    ASSERT_FALSE(seen.empty());
    for (const auto& p : seen)
        EXPECT_GE(p.at[1], 39) << "it leaves from where the door has gone to";
}

TEST(scene3d_poses, a_blend_goes_from_what_was_seen_and_another_upon_it_does_not_jump) {
    gate_scene f;
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = "open"}));
    f.run(3 * f.d.bodies().ticks_per_second());
    const auto now = [&] { return static_cast<double>(f.d.tick()); };
    EXPECT_NEAR(f.door_up(now()), 40, 0.01);
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = {}, .blend = 20}));
    EXPECT_NEAR(f.door_up(now()), 40, 0.01) << "not a step at its start";
    EXPECT_NEAR(f.door_up(now() + 10), 20, 0.01) << "half way at half time";
    f.run(10);
    // Broken in upon: from where it is, never farther in a tick than the blends' steepest.
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = "swing", .loop = true, .blend = 20}));
    double was = f.door_up(now());
    EXPECT_NEAR(was, 20, 0.01);
    for (int t = 0; t < 30; ++t) {
        f.run(1);
        const double is = f.door_up(now());
        EXPECT_LT(std::abs(is - was), 4) << t;
        was = is;
    }
    EXPECT_NEAR(was, 0, 0.01);
    EXPECT_TRUE(f.d.bodies().fading(f.slot).empty()) << "nothing is kept of what is gone";
}

TEST(scene3d_poses, a_mark_is_come_to_once_on_its_tick_whichever_way_the_clip_goes) {
    const auto told = [](const clip_order& order, int ticks) {
        gate_scene f;
        EXPECT_TRUE(f.d.animate(f.slot, order));
        std::string out;
        for (int t = 0; t < ticks; ++t) {
            f.d.reach_marks();
            for (const auto& one : f.d.reached())
                out += one.mark + "@" + std::to_string(f.d.tick()) + " ";
            f.run(1);
        }
        return out;
    };
    const int rate = gate_scene().d.bodies().ticks_per_second();
    const auto at = [](const char* mark, int tick) {
        return std::string(mark) + "@" + std::to_string(tick) + " ";
    };
    EXPECT_EQ(told({.clip = "open"}, 5 * rate),
              at("down", 1) + at("half", rate) + at("up", 2 * rate));
    EXPECT_EQ(told({.clip = "open", .speed = -100}, 5 * rate),
              at("up", 1) + at("half", rate) + at("down", 2 * rate));
    EXPECT_EQ(told({.clip = "open", .start = rate}, 5 * rate), at("half", 1) + at("up", rate));
    // A loop comes to them on each round; its end and its start are one moment.
    const auto round = told({.clip = "open", .loop = true}, 4 * rate + 2);
    EXPECT_TRUE(round.contains(at("half", rate)) && round.contains(at("half", 3 * rate))) << round;
    EXPECT_TRUE(round.contains(at("up", 2 * rate)) && round.contains(at("up", 4 * rate))) << round;
    EXPECT_EQ(std::ranges::count(round, 'w'), 3) << round; // ("down": begun, and after two rounds)
    // So fast that a tick is many rounds: each once in every tick.
    const auto fast = told({.clip = "open", .loop = true, .speed = 100000}, 11);
    EXPECT_EQ(std::ranges::count(fast, '@'), 30) << fast;
}

TEST(scene3d_poses, a_script_waits_for_a_mark_and_no_longer_than_it_can_come) {
    gate_scene f;
    const int rate = f.d.bodies().ticks_per_second();
    const auto ticks_of = [&](const char* mark) {
        f.d.wait_mark(f.slot, mark);
        int ticks = 0;
        for (; ticks < 10 * rate; ++ticks) {
            f.d.reach_marks();
            if (f.d.due())
                break;
            f.run(1);
        }
        return ticks;
    };
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = "open"}));
    EXPECT_EQ(ticks_of("half"), rate);
    EXPECT_EQ(f.d.take_resumed().text, "half");
    EXPECT_LE(ticks_of("half"), rate + 1) << "the clip ends and comes to it no more";
    EXPECT_EQ(f.d.take_resumed().text, "");
}

TEST(scene3d_poses, a_held_body_goes_with_the_part_for_the_picture_alone) {
    gate_scene f;
    auto& w = f.d.bodies();
    auto lamp = body("lamp");
    const int slot = *w.add(lamp, any_model(), 0);
    const auto bad = f.d.hold(slot, {.by = "gate", .part = "window"});
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("'door'"), std::string::npos) << bad.error().message;
    EXPECT_FALSE(f.d.hold(slot, {.by = "nobody", .part = "door"}));
    EXPECT_FALSE(f.d.hold(slot, {.by = "lamp", .part = "door"}));
    ASSERT_TRUE(f.d.hold(slot, {.by = "gate", .part = "door", .offset = {0, 0, 5 * 256}}));
    // (What follows what is held goes along.)
    const int flame = *w.add(body("flame"), any_model(), 0);
    w.follow(flame, slot, fine_place({0, 0, 3}), 0);
    ASSERT_TRUE(f.d.animate(f.slot, clip_order{.clip = "open"}));
    f.run(1);
    const auto& placed = w.fight().world_ref().bodies;
    const auto up = [&](int of) {
        return static_cast<double>(placed[static_cast<std::size_t>(of)].at.z -
                                   placed[static_cast<std::size_t>(f.slot)].at.z) /
               256;
    };
    const auto before = placed;
    const double rate = w.ticks_per_second();
    double first = 0, flame_first = 0;
    {
        const held_in_place held(f.d, 0);
        first = up(slot), flame_first = up(flame);
    }
    {
        const held_in_place held(f.d, rate);
        EXPECT_NEAR(up(slot) - first, 20, 0.05) << "as far as the door has gone";
        EXPECT_NEAR(up(flame) - flame_first, 20, 0.05);
    }
    for (std::size_t i = 0; i < before.size(); ++i) {
        EXPECT_EQ(placed[i].at.z, before[i].at.z) << i;
        EXPECT_EQ(placed[i].facing, before[i].facing) << i;
    }
    EXPECT_EQ(up(slot), 0) << "for the scene it is at the middle of what holds it";
}

TEST(scene3d_set, reads_what_holds_a_body) {
    const auto read = [](const std::string& held) {
        return read_set(R"({"format": 1, "bodies": [{"id": "a", "model": "s:m", "held": )" + held +
                            R"(}, {"id": "b", "model": "s:m"}]})",
                        "s.json");
    };
    const auto set =
        read(R"({"by": "b", "part": "hand", "offset": [0, 1.5, 0], "turn": [0, 90, 0]})");
    ASSERT_TRUE(set) << set.error().message;
    EXPECT_EQ(set->bodies[0].held, (hold_order{"b", "hand", {0, 384, 0}, {0, 90, 0}}));
    for (const char* bad :
         {R"("b")", R"({"by": "b"})", R"({"part": "hand"})", R"({"by": "a", "part": "hand"})",
          R"({"by": "c", "part": "hand"})", R"({"by": "b", "part": "hand", "turn": [1, 2]})",
          R"({"by": "b", "part": "hand", "offset": [1e300, 0, 0]})",
          R"({"by": "b", "part": "hand", "at": [0, 0, 0]})"})
        EXPECT_FALSE(read(bad)) << bad;
}

TEST(scene3d_set, reads_the_clip_a_body_plays) {
    const auto read = [](const std::string& animate) {
        return read_set(R"({"format": 1, "bodies": [{"id": "a", "model": "s:m", "animate": )" +
                            animate + "}]}",
                        "s.json");
    };
    const auto set = read(R"({"clip": "Walk", "loop": true, "speed": -50, "start": 7})");
    ASSERT_TRUE(set) << set.error().message;
    EXPECT_EQ(set->bodies[0].animate, (clip_order{"Walk", true, -50, 7}));
    for (const char* bad : {R"("Walk")", R"({"loop": true})", R"({"clip": "a", "speed": 0})",
                            R"({"clip": "a", "start": -1})", R"({"clip": "a", "again": 1})"})
        EXPECT_FALSE(read(bad)) << bad;
}

TEST(scene3d_director, puts_words_up_for_their_ticks_and_fades_by_the_tick) {
    scene_fixture f;
    auto& d = f.d;
    overlay caption;
    caption.text = "HOME";
    caption.until = 3;
    caption.layer = 2;
    overlay rect;
    rect.what = overlay::kind::rect;
    const int first = *d.add_overlay(caption);
    const int second = *d.add_overlay(rect);
    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 2);
    EXPECT_EQ(d.overlays(2).size(), 2u);
    EXPECT_EQ(d.overlays(2).front()->id, second) << "drawn by their layers";
    EXPECT_EQ(d.overlays(3).size(), 1u) << "the caption has gone at its tick";
    d.clear(second);
    EXPECT_TRUE(d.overlays(0).size() == 1u);
    d.clear(0);
    EXPECT_TRUE(d.overlays(0).empty());
    fade out;
    out.ticks = 64;
    d.set_fade(out);
    EXPECT_EQ(d.fading()->amount(0), 0);
    EXPECT_EQ(d.fading()->amount(32), 128);
    EXPECT_EQ(d.fading()->amount(64), 256);
    EXPECT_EQ(d.fading()->amount(1000), 256);
    fade in = out;
    in.out = false;
    EXPECT_EQ(in.amount(0), 256);
    EXPECT_EQ(in.amount(64), 0);
}

TEST(scene3d_director, numbers_its_sounds_its_own_way_and_lets_a_stopped_one_leave_the_count) {
    scene_fixture f;
    auto& d = f.d;
    const int hum = *d.start_sound("effect.hum");
    const int beep = *d.start_sound("effect.beep");
    d.stop_sound(hum, 10);
    EXPECT_TRUE(d.sounds_playing().empty());
    d.music("stop");
    const auto orders = d.take_sounds();
    ASSERT_EQ(orders.size(), 4u);
    EXPECT_EQ(orders[0].handle, 1);
    EXPECT_EQ(orders[1].handle, 2);
    EXPECT_EQ(orders[2].what, sound_order::kind::stop);
    EXPECT_EQ(orders[2].fade_ticks, 10);
    EXPECT_EQ(orders[3].what, sound_order::kind::music);
    EXPECT_TRUE(d.sounds_playing().empty()) << "the beep does not loop: it is not counted";
    // (One that ends by itself may be stopped before it has: the screen stops what still sounds.)
    // A stop of one stopped, or that has ended, stops nothing on the screen; one of no sound of
    // the scene's is not told.
    d.stop_sound(beep, 0);
    d.stop_sound(hum, 0);
    d.stop_sound(99, 0);
    EXPECT_EQ(d.take_sounds().size(), 2u);
    EXPECT_TRUE(d.take_sounds().empty());
}

TEST(scene3d_director, counts_only_its_sounds_that_loop_and_are_not_stopped_against_the_ceiling) {
    scene_fixture f;
    auto& d = f.d;
    // A sound that does not loop ends by itself: as many as asked for, one at a time.
    for (int i = 0; i < 5000; ++i) {
        ASSERT_TRUE(d.start_sound("effect.laser")) << i;
        ASSERT_TRUE(d.start_sound("")) << "a name with no sound";
        d.settle();
        d.advance();
    }
    EXPECT_TRUE(d.sounds_playing().empty());
    const auto orders = d.take_sounds();
    EXPECT_EQ(orders.size(), 5000u) << "a name with no sound plays nothing";
    // Those that loop are counted until they are stopped.
    for (std::size_t i = 0; i < ceilings::sounds; ++i)
        ASSERT_TRUE(d.start_sound("effect.drive.loop")) << i;
    const auto past = d.start_sound("effect.drive.loop");
    ASSERT_FALSE(past);
    EXPECT_NE(past.error().message.find("(a technical ceiling)"), std::string::npos);
    EXPECT_TRUE(d.start_sound("effect.laser")) << "one that ends by itself is not counted";
    d.stop_sound(d.sounds_playing().front(), 0);
    EXPECT_TRUE(d.start_sound("effect.drive.loop")) << "a stopped one has left the count";
}

TEST(scene3d_director, lets_go_of_what_has_had_its_ticks_over_the_picture) {
    scene_fixture f;
    auto& d = f.d;
    // (A caption of two ticks each tick, past the technical ceiling of those up at once.)
    for (int i = 0; i < 3 * static_cast<int>(ceilings::overlays); ++i) {
        overlay caption;
        caption.text = "line";
        caption.until = d.tick() + 2;
        ASSERT_TRUE(d.add_overlay(caption)) << i;
        d.settle();
        d.advance();
    }
    EXPECT_EQ(d.overlays(d.shown_tick()).size(), 2u);
}

TEST(scene3d_director, shows_its_first_camera_until_another_and_plays_the_same_each_run) {
    const auto run = [] {
        scene_fixture f;
        auto& d = f.d;
        EXPECT_TRUE(d.take_set(*read_set(good_set, "s.json")));
        const int tug = d.bodies().slot_of("tug");
        d.bodies().move(tug, {fine_place({700, -4000, 400}), fine_place({0, 0, 0})}, true, 100,
                        ease::in_out, true, 0);
        std::vector<std::uint64_t> seen;
        std::vector<int> random;
        for (int t = 0; t < 120; ++t) {
            if (t == 50)
                d.view(d.camera_of("hero"));
            if (t % 10 == 0)
                random.push_back(d.random(1000));
            d.settle();
            seen.push_back(d.bodies().fight().hash());
            seen.push_back(static_cast<std::uint64_t>(d.eye().at.x) ^
                           static_cast<std::uint64_t>(d.eye().at.y) << 20);
            if (t == 0) {
                EXPECT_EQ(d.viewing(), d.camera_of("wide"));
            }
            d.advance();
        }
        EXPECT_EQ(d.viewing(), d.camera_of("hero"));
        // (The hero camera stands from the tug, in its axes: 1500 to its left.)
        const auto at = d.bodies().at(tug);
        EXPECT_NE(d.eye().at.x, static_cast<std::int32_t>(at.x));
        return std::pair{seen, random};
    };
    const auto first = run(), second = run();
    EXPECT_EQ(first, second);
}

// ---- the cameras --------------------------------------------------------------------------------

namespace screens = starspeed::games::screens;
namespace wide = starspeed::games::combat::wide;

/// A set with a camera of each motion, of a tug that flies and turns, and a mark it can frame.
constexpr const char* camera_set = R"({
  "format": 1,
  "bodies": [
    {"id": "tug", "model": "ships:1", "kind": "ship", "owner": "player", "at": [0, -4000, 0]},
    {"id": "mark", "model": "ships:1", "kind": "ship", "at": [3000, 2000, 500]}
  ],
  "cameras": {
    "fixed": {"of": "tug", "at": [0, -1200, 300], "look_at": [0, 600, 0], "avoid_hulls": false},
    "orbit": {"of": "tug", "at": [0, -1500, 300], "look_at": [0, 0, 0], "roll": 10, "fov": 70,
              "avoid_hulls": false, "motion": {"kind": "orbit", "degrees_per_second": 20}},
    "drift": {"of": "tug", "at": [-800, 0, 200], "avoid_hulls": false,
              "motion": {"kind": "drift", "to": [800, 0, 200], "seconds": 1, "then": "loop"}},
    "chase": {"of": "tug", "at": [0, -1200, 300], "look_at": [0, 600, 0], "avoid_hulls": false,
              "motion": {"kind": "chase", "place_lag": 50, "turn_lag": 30}},
    "flyby": {"of": "tug", "at": [0, 0, 0], "avoid_hulls": false,
              "motion": {"kind": "flyby", "ahead": 3000, "side": 400, "up": 200,
                         "replace_beyond": 5000}},
    "both": {"of": "tug", "target": "mark", "frame": "ship_and_target", "at": [0, -1000, 200],
             "avoid_hulls": false},
    "world": {"at": [0, -6000, 0], "look_at": [0, 0, 0], "fov": 40,
              "motion": {"kind": "orbit", "degrees_per_second": 45}},
    "watch": {"at": [-5000, 0, 1000], "look": "tug"}
  }
})";

/// The tug flies ahead and turns as it goes.
void fly_the_tug(director& d) {
    auto& w = d.bodies();
    const int tug = w.slot_of("tug");
    w.move(tug, {fine_place({1000, 2000, 400}), fine_place({-500, 6000, 0})}, true, 300,
           ease::in_out, true, d.tick());
}

/// The snapshot a camera of the tug is given, made here from the world as a fight's screen makes
/// one from its bodies.
screens::camera_snapshot tug_snapshot(director& d, const camera_record& c) {
    auto& w = d.bodies();
    screens::camera_snapshot s;
    s.tick = static_cast<int>(d.tick());
    const auto at = w.at(w.slot_of("tug"));
    s.at = {static_cast<std::int32_t>(at.x), static_cast<std::int32_t>(at.y),
            static_cast<std::int32_t>(at.z)};
    s.facing = w.facing(w.slot_of("tug"));
    if (!c.target.empty()) {
        const auto t = w.at(w.slot_of(c.target));
        s.target = wide::vec{static_cast<std::int32_t>(t.x), static_cast<std::int32_t>(t.y),
                             static_cast<std::int32_t>(t.z)};
    }
    return s;
}

TEST(scene3d_camera, every_motion_is_the_cinematic_cameras_fed_the_same_snapshots) {
    for (const char* id : {"fixed", "orbit", "drift", "chase", "flyby", "both"}) {
        scene_fixture f;
        auto& d = f.d;
        ASSERT_TRUE(d.take_set(*read_set(camera_set, "s.json")));
        const auto* record = d.camera(d.camera_of(id));
        ASSERT_NE(record, nullptr) << id;
        // (Cut to at tick 20, as the tug flies: the camera begins there.)
        fly_the_tug(d);
        screens::cinematic_camera alone;
        for (int t = 0; t < 400; ++t) {
            if (t == 20) {
                d.view(d.camera_of(id));
                alone.reset(record->view, t, d.bodies().ticks_per_second());
            }
            d.settle();
            if (t >= 20) {
                d.bodies().step(d.tick());
                alone.step(tug_snapshot(d, *record));
                auto expected = alone.eye();
                expected.viewer = 0;
                ASSERT_EQ(d.eye(), expected) << id << " at " << t;
                ASSERT_EQ(d.fov(), record->view.fov);
            }
            d.advance();
        }
    }
}

TEST(scene3d_camera, a_camera_of_the_world_orbits_back_to_its_start_and_one_looks_at_a_body) {
    scene_fixture f;
    auto& d = f.d;
    ASSERT_TRUE(d.take_set(*read_set(camera_set, "s.json")));
    fly_the_tug(d);
    d.view(d.camera_of("world"));
    d.settle();
    const auto start = d.eye();
    EXPECT_EQ(start.at, (wide::vec{0, -6000 * 256, 0})) << "the world's axes, from its middle";
    // (45 degrees a second at 70 ticks a second: round in 8 seconds, 560 ticks.)
    for (int t = 1; t <= 560; ++t) {
        d.advance();
        d.settle();
        if (t == 280) {
            EXPECT_NEAR(d.eye().at.y, 6000 * 256, 256) << "half way round, on the far side";
        }
    }
    EXPECT_EQ(d.eye(), start);
    // A camera that looks at a body keeps it in the middle as it flies.
    d.view(d.camera_of("watch"));
    for (int t = 0; t < 300; ++t) {
        d.advance();
        d.settle();
        if (t % 50 != 0)
            continue;
        const auto tug = d.bodies().at(d.bodies().slot_of("tug"));
        const auto eye = d.eye();
        const auto seen =
            wide::unrotate(eye.facing, {tug.x - eye.at.x, tug.y - eye.at.y, tug.z - eye.at.z});
        EXPECT_GT(seen.y, 0) << "ahead of it";
        EXPECT_LE(std::abs(seen.x), seen.y / 200) << t;
        EXPECT_LE(std::abs(seen.z), seen.y / 200) << t;
    }
}

TEST(scene3d_camera, a_cut_shows_the_new_camera_at_its_tick_and_starts_a_chase_at_rest) {
    scene_fixture f;
    auto& d = f.d;
    ASSERT_TRUE(d.take_set(*read_set(camera_set, "s.json")));
    fly_the_tug(d);
    d.view(d.camera_of("chase"));
    for (int t = 0; t < 150; ++t) {
        d.settle();
        d.advance();
    }
    // (The chase has fallen behind the tug as it sped up and turned.)
    d.view(d.camera_of("fixed"));
    d.settle();
    const auto fixed_now = d.eye();
    d.view(d.camera_of("chase"));
    d.settle();
    EXPECT_EQ(d.viewing(), d.camera_of("chase"));
    EXPECT_EQ(d.eye(), fixed_now) << "cut to at this tick, from where the tug is: at rest, as the "
                                     "fixed camera of the same place";
    d.advance();
    d.settle();
    EXPECT_NE(d.eye(), fixed_now);
}

TEST(scene3d_camera, a_blend_goes_from_one_camera_to_the_other_both_moving) {
    const auto run = [] {
        scene_fixture f;
        auto& d = f.d;
        EXPECT_TRUE(d.take_set(*read_set(camera_set, "s.json")));
        fly_the_tug(d);
        d.view(d.camera_of("orbit"));
        for (int t = 0; t < 10; ++t) {
            d.settle();
            d.advance();
        }
        // The two alone, for what the blend is between.
        scene_fixture g;
        EXPECT_TRUE(g.d.take_set(*read_set(camera_set, "s.json")));
        scene_fixture h;
        EXPECT_TRUE(h.d.take_set(*read_set(camera_set, "s.json")));
        for (auto* other : {&g.d, &h.d}) {
            fly_the_tug(*other);
            other->view(other->camera_of("orbit"));
            for (int t = 0; t < 10; ++t) {
                other->settle();
                other->advance();
            }
        }
        h.d.view(h.d.camera_of("world"));
        d.view(d.camera_of("world"), 40, ease::linear);
        std::vector<wide::free_eye> eyes;
        for (int t = 10; t <= 60; ++t) {
            d.settle();
            g.d.settle();
            h.d.settle();
            const auto from = g.d.eye(), to = h.d.eye();
            if (t == 10) {
                EXPECT_EQ(d.eye(), from) << "the blend begins at the camera shown";
            }
            if (t == 30) {
                EXPECT_TRUE(d.blending());
                EXPECT_EQ(d.eye().at.x, from.at.x + (to.at.x - from.at.x) / 2);
                EXPECT_EQ(d.fov(), 70 + (40 - 70) / 2);
            }
            if (t >= 50) {
                EXPECT_EQ(d.eye(), to) << t;
                EXPECT_FALSE(d.blending());
                EXPECT_EQ(d.fov(), 40);
            }
            eyes.push_back(d.eye());
            d.advance();
            g.d.advance();
            h.d.advance();
        }
        return eyes;
    };
    EXPECT_EQ(run(), run());
    // A blend begun during another starts from the eye shown then, and a cut ends a blend.
    scene_fixture f;
    auto& d = f.d;
    ASSERT_TRUE(d.take_set(*read_set(camera_set, "s.json")));
    d.view(d.camera_of("fixed"));
    d.settle();
    d.advance();
    d.view(d.camera_of("world"), 100);
    d.settle();
    d.advance();
    d.settle();
    const auto between = d.eye();
    d.advance();
    d.view(d.camera_of("orbit"), 50);
    d.settle();
    EXPECT_EQ(d.eye(), between) << "from where the picture was";
    d.advance();
    d.view(d.camera_of("fixed"));
    d.settle();
    EXPECT_FALSE(d.blending());
}

TEST(scene3d_camera, a_shake_dies_away_and_each_camera_takes_its_own_share) {
    scene_fixture f;
    auto& d = f.d;
    ASSERT_TRUE(d.take_set(*read_set(camera_set, "s.json")));
    d.view(d.camera_of("fixed"));
    d.settle();
    const auto still = d.eye();
    d.advance();
    d.shake(200, 40);
    EXPECT_EQ(d.blow(d.tick()), 200);
    EXPECT_EQ(d.blow(d.tick() + 20), 100);
    EXPECT_EQ(d.blow(d.tick() + 40), 0);
    bool shaken = false;
    for (int t = 0; t < 40; ++t) {
        d.settle();
        shaken = shaken || d.eye().facing != still.facing;
        EXPECT_EQ(d.eye().at, still.at) << "the camera's aim shakes, not its place";
        d.advance();
    }
    EXPECT_TRUE(shaken);
    d.settle();
    EXPECT_EQ(d.eye(), still);
}

TEST(scene3d_camera, keeps_a_camera_out_of_a_hull_the_body_it_is_of_passes_through) {
    scene_fixture f;
    auto& d = f.d;
    ASSERT_TRUE(d.take_set(*read_set(R"({
      "format": 1,
      "bodies": [
        {"id": "tug", "model": "ships:1", "owner": "player", "at": [0, -9000, 0]},
        {"id": "station", "model": "ships:2", "at": [1500, 0, 0], "radius": 2000}
      ],
      "cameras": {"side": {"of": "tug", "at": [1500, 0, 0], "look_at": [0, 0, 0]}}
    })",
                                     "s.json")));
    auto& w = d.bodies();
    const int tug = w.slot_of("tug");
    const auto station = w.at(w.slot_of("station"));
    w.move(tug, {fine_place({0, 9000, 0})}, false, 200, ease::linear, false, 0);
    bool kept = false;
    for (int t = 0; t <= 200; ++t) {
        d.settle();
        const auto eye = d.eye();
        const auto gap =
            wide::length({eye.at.x - station.x, eye.at.y - station.y, eye.at.z - station.z});
        ASSERT_GE(gap, 2000 * 256) << "at " << t;
        // (Where the camera's place in the tug's axes is inside the station, it was moved.)
        const auto tug_at = w.at(tug);
        kept = kept || eye.at.x != static_cast<std::int32_t>(tug_at.x + 1500 * 256);
        d.advance();
    }
    EXPECT_TRUE(kept);
}

TEST(scene3d_camera, a_camera_made_from_a_cinematic_view_takes_the_packs_view) {
    screens::cinematic_view hero;
    hero.id = "hero";
    hero.at = {300, 200, 100};
    hero.fov = 55;
    hero.motion.kind = screens::cinematic_motion_kind::chase;
    toys::rig rig;
    director_setup s;
    s.env = rig.env();
    s.models = any_model();
    s.cinematic = [&hero](std::string_view id) { return id == "hero" ? &hero : nullptr; };
    director d(std::move(s));
    const auto set = read_set(R"({"format": 1,
      "bodies": [{"id": "tug", "model": "ships:1", "owner": "player"}],
      "cameras": {"pack": {"cinematic": "hero", "of": "tug"}}})",
                              "s.json");
    ASSERT_TRUE(set) << set.error().message;
    EXPECT_EQ(set->cameras[0].cinematic, "hero");
    ASSERT_TRUE(d.take_set(*set));
    const auto* made = d.camera(d.camera_of("pack"));
    ASSERT_NE(made, nullptr);
    EXPECT_EQ(made->view.fov, 55);
    EXPECT_EQ(made->view.id, "pack");
    EXPECT_EQ(made->view.motion.kind, screens::cinematic_motion_kind::chase);
    // A view the game has not, and one that does not suit the camera (a chase of no body).
    camera_record none;
    none.id = "none";
    none.cinematic = "bow";
    const auto missing = d.add_camera(none);
    ASSERT_FALSE(missing);
    EXPECT_NE(missing.error().message.find("no view of the game's layouts/cinematic.json"),
              std::string::npos);
    camera_record loose;
    loose.id = "loose";
    loose.cinematic = "hero";
    const auto wrong = d.add_camera(loose);
    ASSERT_FALSE(wrong);
    EXPECT_NE(wrong.error().message.find("it needs 'of'"), std::string::npos);
}

TEST(scene3d_camera, a_hull_is_its_models_boxes_where_the_game_gives_them) {
    toys::rig rig;
    director_setup s;
    s.env = rig.env();
    s.models = any_model();
    s.hulls = [](const body_record& b, const found_model&) {
        std::vector<starspeed::games::combat::hit_box> boxes;
        if (b.id == "boxed") {
            starspeed::games::combat::hit_box box;
            box.x = -10, box.y = -20, box.z = -5, box.dx = 20, box.dy = 40, box.dz = 10;
            boxes.push_back(box);
        }
        return boxes;
    };
    director d(std::move(s));
    ASSERT_TRUE(d.bodies().add(body("boxed"), any_model(), 0));
    ASSERT_TRUE(d.bodies().add(body("round"), any_model(), 0));
    ASSERT_TRUE(d.bodies().add(body("shot", "none", body_kind::shot), any_model(), 0));
    const auto& w = d.bodies();
    ASSERT_NE(w.hull(w.slot_of("boxed")), nullptr);
    EXPECT_EQ(w.hull(w.slot_of("boxed"))->boxes.size(), 1u);
    EXPECT_EQ(w.hull(w.slot_of("round")), nullptr) << "the sphere of its radius";
    EXPECT_TRUE(w.solid(w.slot_of("round")));
    EXPECT_FALSE(w.solid(w.slot_of("shot"))) << "a camera is not kept out of a shot";
    // A camera of one of them is kept out of the other two ships, and knows its own.
    camera_record c;
    c.id = "c";
    c.of = "round";
    std::vector<screens::camera_hull> hulls;
    const auto snapshot = camera_snapshot_of(c, w, 0, 0, hulls);
    ASSERT_EQ(snapshot.hulls.size(), 2u);
    EXPECT_TRUE(std::ranges::count_if(snapshot.hulls, [](const auto& h) { return h.own; }) == 1);
    // One of the world is moved out of nothing: it has no body to keep in sight.
    c.of.clear();
    EXPECT_TRUE(camera_snapshot_of(c, w, 0, 0, hulls).hulls.empty());
}

// ---- the cockpits -------------------------------------------------------------------------------

/// A set of a tug (the player's ship, turned to the right) and a guard ahead of it, with a view out
/// of each.
constexpr const char* cockpit_set = R"({
  "format": 1,
  "bodies": [
    {"id": "tug", "model": "ships:1", "kind": "ship", "owner": "player", "at": [0, -4000, 0],
     "turn": [90, 0, 0]},
    {"id": "guard", "model": "ships:1", "kind": "ship", "owner": "warden", "at": [3000, -4000, 0],
     "turn": [-90, 0, 0], "eye": [0, 200, 40]}
  ],
  "cameras": {"wide": {"at": [0, -9000, 1000], "look_at": [0, -4000, 0]}},
  "cockpits": {
    "seat": {"of": "tug", "layout": "ship"},
    "aft": {"of": "tug", "layout": "ship", "window": 1, "hud": "none"},
    "guard": {"of": "guard", "hud": "plain"}
  }
})";

/// A scene whose game's cockpit has its eye 300 ahead of the centre and 60 up, and a window that
/// looks back from 100 behind it.
struct cockpit_fixture {
    toys::rig rig;
    director d{[this] {
        director_setup s;
        s.env = rig.env();
        s.models = any_model();
        s.look_of_cockpit = [](const cockpit_record& c) -> starspeed::core::result<cockpit_look> {
            if (c.layout == cockpit_record::layout_kind::named)
                return starspeed::core::fail(starspeed::core::errc::not_found,
                                             "the game has no layouts/cockpits/" + c.layout_name +
                                                 ".json");
            cockpit_look look;
            look.eye = {0, 300, 60};
            if (c.window == 1)
                look.window = wide::view_window{{0, -100, 0}, 32768, 0, 0};
            return look;
        };
        return s;
    }()};
    cockpit_fixture() { EXPECT_TRUE(d.take_set(*read_set(cockpit_set, "s.json"))); }
    /// Whether the body `id` is among what the view out of `eye` sees.
    bool sees(int eye, const char* id) {
        const auto seen = screens::look_from_wide(d.bodies().fight(), eye, false, {}, false);
        const int slot = d.bodies().slot_of(id);
        return std::ranges::any_of(seen, [slot](const auto& s) { return s.index == slot; });
    }
};

TEST(scene3d_cockpit, looks_out_of_its_bodys_eye_and_the_body_itself_is_not_seen) {
    cockpit_fixture f;
    auto& d = f.d;
    const int tug = d.bodies().slot_of("tug"), guard = d.bodies().slot_of("guard");
    ASSERT_EQ(tug, 0);
    d.view_cockpit(d.cockpit_of("seat"));
    d.settle();
    EXPECT_EQ(d.viewing_cockpit(), d.cockpit_of("seat"));
    EXPECT_EQ(d.cockpit_body(), tug);
    EXPECT_EQ(d.shown_hud(), cockpit_record::hud_kind::layout);
    // The layout's eye of the player's ship, turned with it: 300 ahead is 300 to the world's
    // right, as the tug faces.
    const auto at = d.bodies().at(tug);
    EXPECT_NEAR(d.eye().at.x - at.x, 300 * 256, 256);
    EXPECT_NEAR(d.eye().at.y - at.y, 0, 256);
    EXPECT_NEAR(d.eye().at.z - at.z, 60 * 256, 256);
    EXPECT_EQ(d.eye().facing, d.bodies().facing(tug));
    EXPECT_FALSE(f.sees(tug, "tug"));
    EXPECT_TRUE(f.sees(tug, "guard"));
    // Out of the guard (its own eye, given in the set), the tug is seen and the guard is not.
    d.view_cockpit(d.cockpit_of("guard"));
    d.advance();
    d.settle();
    EXPECT_EQ(d.cockpit_body(), guard);
    EXPECT_EQ(d.shown_hud(), cockpit_record::hud_kind::plain);
    const auto from = d.bodies().at(guard);
    EXPECT_NEAR(d.eye().at.x - from.x, -200 * 256, 256);
    EXPECT_NEAR(d.eye().at.z - from.z, 40 * 256, 256);
    EXPECT_TRUE(f.sees(guard, "tug"));
    EXPECT_FALSE(f.sees(guard, "guard"));
    // A window: its place, and the way it looks, turned from the nose (back, here).
    d.view_cockpit(d.cockpit_of("aft"));
    d.advance();
    d.settle();
    EXPECT_NEAR(d.eye().at.x - at.x, -100 * 256, 256);
    EXPECT_NE(d.eye().facing, d.bodies().facing(tug));
    EXPECT_EQ(d.shown_hud(), cockpit_record::hud_kind::none);
    // (A shot's `hud` in place of the cockpit's own.)
    d.view_cockpit(d.cockpit_of("aft"), cockpit_record::hud_kind::plain);
    EXPECT_EQ(d.shown_hud(), cockpit_record::hud_kind::plain);
}

TEST(scene3d_cockpit, a_cut_from_a_cockpit_to_a_camera_and_back_shows_each_at_its_tick) {
    cockpit_fixture f;
    auto& d = f.d;
    std::vector<starspeed::games::combat::wide::vec> eyes;
    for (int t = 0; t < 13; ++t) {
        if (t == 10)
            d.view_cockpit(d.cockpit_of("seat"));
        if (t == 11)
            d.view(d.camera_of("wide"), 30); // (a blend from a cockpit is a cut)
        if (t == 12)
            d.view_cockpit(d.cockpit_of("guard"));
        d.settle();
        if (t >= 10)
            eyes.push_back(d.eye().at);
        if (t == 11) {
            EXPECT_EQ(d.viewing_cockpit(), -1);
            EXPECT_FALSE(d.blending());
            EXPECT_EQ(d.cockpit_body(), -1);
        }
        d.advance();
    }
    ASSERT_EQ(eyes.size(), 3u);
    EXPECT_NE(eyes[0], eyes[1]);
    EXPECT_NE(eyes[1], eyes[2]);
    EXPECT_NE(eyes[0], eyes[2]);
}

TEST(scene3d_cockpit, refuses_a_cockpit_the_scene_or_the_game_cannot_show) {
    cockpit_fixture f;
    auto& d = f.d;
    cockpit_record c;
    c.id = "seat";
    c.of = "tug";
    EXPECT_NE(d.add_cockpit(c).error().message.find("there is a cockpit \"seat\" already"),
              std::string::npos);
    c.id = "other";
    c.of = "nobody";
    EXPECT_NE(d.add_cockpit(c).error().message.find("'of' names \"nobody\", which is no body"),
              std::string::npos);
    c.of = "tug";
    c.layout = cockpit_record::layout_kind::named;
    c.layout_name = "raider";
    EXPECT_EQ(d.add_cockpit(c).error().message,
              "the cockpit \"other\": the game has no layouts/cockpits/raider.json");
    // A game that shows no cockpit layouts shows the plain view and the view alone.
    scene_fixture plain;
    ASSERT_TRUE(plain.d.take_set(*read_set(R"({"format": 1,
        "bodies": [{"id": "tug", "model": "ships:1", "owner": "player"}]})",
                                           "s.json")));
    c.layout = cockpit_record::layout_kind::ship;
    EXPECT_FALSE(plain.d.add_cockpit(c));
    c.layout = cockpit_record::layout_kind::none;
    EXPECT_TRUE(plain.d.add_cockpit(c));
    // Its readings stay until they are set again.
    cockpit_readings r;
    r.speed = 30;
    r.target = "tug";
    plain.d.set_readings(0, r);
    EXPECT_EQ(*plain.d.readings(0), r);
    EXPECT_EQ(plain.d.readings(1), nullptr);
}

// ---- effects ----------------------------------------------------------------------------------

/// A scene whose bodies called "boxed..." have a box of their hull.
struct effects_fixture {
    toys::rig rig;
    std::int64_t seed = 3;
    std::function<void(director_setup&)> more;
    std::unique_ptr<director> d;
    void make() {
        director_setup s;
        s.env = rig.env();
        s.models = any_model();
        s.seed = seed;
        s.log = true;
        s.hulls = [](const body_record& b, const found_model&) {
            std::vector<starspeed::games::combat::hit_box> boxes;
            if (b.id.starts_with("boxed")) {
                starspeed::games::combat::hit_box box;
                box.x = -10, box.y = -20, box.z = -5, box.dx = 20, box.dy = 40, box.dz = 10;
                boxes.push_back(box);
            }
            return boxes;
        };
        if (more)
            more(s);
        d = std::make_unique<director>(std::move(s));
    }
    int add(const std::string& id, std::array<std::int64_t, 3> at = {},
            const std::string& owner = "none") {
        auto b = body(id, owner);
        b.at = at;
        return *d->bodies().add(b, any_model(), d->tick());
    }
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) {
            d->settle();
            d->advance();
        }
    }
};

TEST(scene3d_effects, a_blast_shows_a_fights_blast_models_frame_by_frame_and_goes_at_its_end) {
    effects_fixture f;
    f.make();
    auto& d = *f.d;
    const int raider = f.add("raider", {100, 200, 300});
    f.run(2);
    blast_order order;
    order.body = raider;
    const auto made = d.blast(order);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(d.bodies().slot_of("raider"), -1) << "the body blown up is taken out";
    EXPECT_TRUE(d.bodies().blast(*made));
    // What a fight's blast shows each frame: `explode` and the models it goes through as it is
    // drawn, until its life has run out.
    const auto env = f.rig.env();
    std::vector<int> fight;
    {
        starspeed::games::combat::wide_fight wide(env, {});
        auto& w = wide.world_ref();
        w.bodies[2].set_state(0x205);
        w.count = 3;
        w.explode(2);
        int at = -1;
        for (int i = 0; i < w.count; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].state() == 0x8000)
                at = i;
        ASSERT_GE(at, 0);
        while (w.bodies[static_cast<std::size_t>(at)].timer > 0) {
            fight.push_back(w.next_explosion_model(at));
            --w.bodies[static_cast<std::size_t>(at)].timer;
        }
    }
    ASSERT_EQ(static_cast<int>(fight.size()), env.numbers.explosion_life);
    // The scene's: a frame at each tick the four divide (its first from the tick it is made in),
    // drawn as the fight's frames, and gone after the last.
    const auto& w = d.bodies().fight().world_ref();
    std::vector<int> scene;
    for (int t = 2; t < 60; ++t) {
        d.settle();
        const auto& b = w.bodies[static_cast<std::size_t>(*made)];
        if (b.state() == 0x8000) {
            const int frame = t / 4;
            ASSERT_EQ(b.cooldown, frame) << t;
            if (t % 4 == 0 || t == 2)
                scene.push_back(w.explosion_model_next(*made) & 0xFF);
            EXPECT_EQ(b.at.x, 100 * 256) << "where the body was";
        } else {
            EXPECT_EQ(t, 2 + 4 * env.numbers.explosion_life - 2) << "gone at its end";
            break;
        }
        d.advance();
    }
    EXPECT_EQ(scene, fight);
    EXPECT_EQ(d.bodies().blasts(), 0);
}

TEST(scene3d_effects,
     a_blast_takes_its_attitude_from_the_scenes_own_numbers_and_goes_on_as_its_body_went) {
    const auto heading_with = [](std::int64_t seed) {
        effects_fixture f;
        f.seed = seed;
        f.make();
        const auto before = f.rig.rng.state();
        const int raider = f.add("raider");
        blast_order order;
        order.body = raider;
        const auto made = f.d->blast(order);
        EXPECT_EQ(f.rig.rng.state(), before) << "no number of the game's stream is drawn";
        return f.d->bodies().fight().world_ref().bodies[static_cast<std::size_t>(*made)].heading;
    };
    EXPECT_EQ(heading_with(3), heading_with(3));
    EXPECT_NE(heading_with(3), heading_with(4));
    // With its body's velocity: on from where the body would be, as it went.
    effects_fixture f;
    f.make();
    auto& d = *f.d;
    const int raider = f.add("raider");
    d.bodies().velocity(raider, fine_place({700, 0, 0}), 0);
    f.run(5);
    blast_order order;
    order.body = raider;
    order.keep_velocity = true;
    const auto made = d.blast(order);
    ASSERT_TRUE(made);
    f.run(7);
    // (The body was at 4 ticks' way at its last settle; a tick's way is 10 units.)
    EXPECT_EQ(d.bodies().at(*made).x, (40 + 10 + 60) * 256);
    // At a place, with a radius.
    blast_order there;
    there.at = fine_place({5, 6, 7});
    there.radius = 90;
    const auto put = d.blast(there);
    ASSERT_TRUE(put);
    EXPECT_EQ(d.bodies().at(*put), fine_place({5, 6, 7}));
    EXPECT_EQ(d.bodies().radius(*put), 90);
}

TEST(scene3d_effects, a_blast_goes_on_only_as_its_body_moved_not_as_it_was_put_or_began_to_follow) {
    effects_fixture f;
    f.make();
    auto& d = *f.d;
    const int raider = f.add("raider");
    const int leader = f.add("leader", {5000, 0, 0});
    d.bodies().velocity(raider, fine_place({700, 0, 0}), 0);
    f.run(5);
    // Put far off in this tick: it went nowhere by its motions.
    d.bodies().place(raider, fine_place({-3000, 0, 0}), std::nullopt, d.tick());
    EXPECT_EQ(d.bodies().went(raider), vec64{});
    blast_order order;
    order.body = raider;
    order.keep_velocity = true;
    const auto made = d.blast(order);
    ASSERT_TRUE(made);
    f.run(10);
    EXPECT_EQ(d.bodies().at(*made), fine_place({-3000, 0, 0})) << "it stays where it was put";
    // Brought to a leader it begins to follow: the jump is not its speed; the leader's is.
    const int wing = f.add("wing");
    d.bodies().follow(wing, leader, fine_place({0, 100, 0}), d.tick());
    d.settle();
    EXPECT_EQ(d.bodies().went(wing), vec64{});
    d.advance();
    d.bodies().velocity(leader, fine_place({0, 0, 700}), d.tick());
    d.settle();
    d.advance();
    d.settle();
    EXPECT_EQ(d.bodies().went(wing), fine_place({0, 0, 10}));
}

TEST(scene3d_effects, an_effects_sound_is_one_that_ends_and_a_hidden_body_shows_no_blow) {
    effects_fixture f;
    f.more = [](director_setup& s) {
        s.cue_loops = [](std::string_view cue) { return cue.ends_with("loop"); };
        s.blast_cue = "effect.blast.loop";
    };
    f.make();
    auto& d = *f.d;
    const int raider = f.add("raider");
    const int ghost = f.add("ghost");
    blast_order order;
    order.body = raider;
    ASSERT_TRUE(d.blast(order));
    hit_order blow;
    blow.body = ghost;
    blow.sound = "effect.hum.loop";
    d.hit(blow);
    EXPECT_TRUE(d.take_sounds().empty()) << "a sound that plays until stopped is not played";
    EXPECT_TRUE(d.sounds_playing().empty());
    (void)d.take_blows();
    // Hidden: nothing of the blow is shown, and it is not lit.
    const int shade = f.add("shade");
    d.bodies().show(shade, false);
    blow.body = shade;
    blow.sound = "effect.thud";
    d.hit(blow);
    EXPECT_TRUE(d.take_blows().empty());
    d.settle();
    EXPECT_FALSE(d.bodies().lit(shade));
    EXPECT_EQ(d.take_sounds().size(), 1u) << "it is heard";
}

TEST(scene3d_effects, a_blast_needs_the_blasts_models_or_a_burst_and_plays_the_fights_blast) {
    effects_fixture f;
    f.more = [](director_setup& s) {
        s.models = [](std::string_view set,
                      std::string_view) -> starspeed::core::result<found_model> {
            if (set == "ships")
                return starspeed::core::fail(starspeed::core::errc::not_found, "no ships");
            return found_model{3, 50};
        };
        s.blast_cue = "effect.cockpit.explosion";
    };
    f.make();
    auto& d = *f.d;
    blast_order there;
    there.radius = 30;
    const auto refused = d.blast(there);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("neither the models of a blast"), std::string::npos);
    // A burst for its radius is enough.
    auto effects = std::make_shared<starspeed::games::combat::fight_effects>();
    effects->given = true;
    starspeed::games::combat::burst_look burst;
    burst.life = 10;
    effects->destroyed.push_back(burst);
    effects_fixture g;
    g.more = [&](director_setup& s) {
        f.more(s);
        s.effects = effects;
    };
    g.make();
    ASSERT_TRUE(g.d->blast(there));
    const auto sounds = g.d->take_sounds();
    ASSERT_EQ(sounds.size(), 1u);
    EXPECT_EQ(sounds[0].cue, "effect.cockpit.explosion");
    there.sound = "";
    ASSERT_TRUE(g.d->blast(there));
    EXPECT_TRUE(g.d->take_sounds().empty()) << "a blast with no sound";
}

TEST(scene3d_effects, a_hit_lights_its_body_as_a_fights_blow_and_strikes_on_the_side_it_came_from) {
    effects_fixture f;
    f.make();
    auto& d = *f.d;
    const int plain = f.add("plain");
    const int boxed = f.add("boxed", {1000, 0, 0}, "player");
    hit_order order;
    order.body = boxed;
    order.from = fine_place({1000, 5000, 0});
    d.hit(order);
    const auto blows = d.take_blows();
    ASSERT_EQ(blows.size(), 1u);
    const auto& s = blows[0].strike;
    EXPECT_EQ(s.victim, boxed);
    EXPECT_TRUE(s.ours) << "a body of the player's side";
    // (On its sphere, ahead of it: the side the blow came from.)
    EXPECT_EQ(s.direction[0], 0);
    EXPECT_EQ(s.direction[1], 50 * 256);
    EXPECT_EQ(s.offset[1], 50 * 256);
    EXPECT_FALSE(blows[0].damage);
    // Lit for a fight's frame of ticks four times over (a hull), then not.
    const auto& w = d.bodies().fight().world_ref();
    const int lit_ticks = 4 * f.rig.env().frame_ticks;
    for (int t = 0; t < lit_ticks + 2; ++t) {
        d.settle();
        EXPECT_EQ(w.bodies[static_cast<std::size_t>(boxed)].flash, t < lit_ticks ? 1 : 0) << t;
        d.advance();
    }
    // A shield's: its boxes, half as long; a body without boxes is lit instead.
    order.what = starspeed::games::combat::strike::result::shield;
    d.hit(order);
    order.body = plain;
    d.hit(order);
    d.settle();
    EXPECT_EQ(w.bodies[static_cast<std::size_t>(boxed)].flash, 0xFF);
    EXPECT_EQ(w.bodies[static_cast<std::size_t>(plain)].flash, 1);
    f.run(lit_ticks / 2);
    d.settle();
    EXPECT_EQ(w.bodies[static_cast<std::size_t>(boxed)].flash, 0);
    // Turned aside: not lit; a flash of its own ticks.
    order.what = starspeed::games::combat::strike::result::turned;
    d.hit(order);
    d.settle();
    EXPECT_EQ(w.bodies[static_cast<std::size_t>(plain)].flash, 0);
    d.flash(plain, 100, false);
    f.run(99);
    EXPECT_TRUE(d.bodies().lit(plain));
    f.run(2);
    EXPECT_FALSE(d.bodies().lit(plain));
    // Given in its own axes: as given, turned into the world's.
    d.bodies().place(plain, {}, std::array<angle, 3>{angle_of_degrees(90), 0, 0}, d.tick());
    d.settle();
    (void)d.take_blows();
    hit_order at;
    at.body = plain;
    at.offset = fine_place({0, 40, 0});
    d.hit(at);
    const auto turned = d.take_blows();
    ASSERT_EQ(turned.size(), 1u);
    EXPECT_NEAR(static_cast<double>(turned[0].strike.offset[0]), 40 * 256, 2);
    EXPECT_EQ(turned[0].strike.direction[1], 40 * 256);
}

TEST(scene3d_effects, a_shot_comes_to_its_target_at_the_tick_its_speed_says_and_strikes_it_then) {
    effects_fixture f;
    f.make();
    auto& d = *f.d;
    const int from = f.add("gun", {0, 0, 0});
    const int to = f.add("mark", {0, 7000, 0});
    shot_order order;
    order.from = from;
    order.target = to;
    order.model = {4, 8};
    order.speed = 7000; // (a second: 70 ticks)
    const auto ticks = d.shoot(order);
    ASSERT_TRUE(ticks);
    EXPECT_EQ(*ticks, 70);
    EXPECT_EQ(d.bodies().shots(), 1);
    for (int t = 0; t < 70; ++t) {
        d.settle();
        ASSERT_TRUE(d.take_blows().empty()) << t;
        d.advance();
    }
    d.settle();
    const auto blows = d.take_blows();
    ASSERT_EQ(blows.size(), 1u) << "struck at its 70th tick";
    EXPECT_EQ(blows[0].strike.victim, to);
    EXPECT_LT(blows[0].strike.direction[1], 0) << "on the side it came from";
    EXPECT_EQ(d.bodies().shots(), 0);
    d.advance();
    // To a body that moves: it follows it, and comes to it on time; its blast takes it.
    d.bodies().velocity(to, fine_place({0, 700, 0}), d.tick());
    order.end = shot_order::then::blast;
    const auto second = d.shoot(order);
    ASSERT_TRUE(second);
    f.run(static_cast<int>(*second) + 1);
    EXPECT_EQ(d.bodies().slot_of("mark"), -1) << "blown up";
    EXPECT_EQ(d.bodies().blasts(), 1);
}

TEST(scene3d_effects, a_beam_is_up_for_its_ticks_between_bodies_still_there) {
    effects_fixture f;
    f.make();
    auto& d = *f.d;
    const int a = f.add("a");
    const int b = f.add("b", {0, 3000, 0});
    ASSERT_TRUE(d.beam(a, b, 10));
    const auto& beams = d.bodies().fight().world_ref().beams;
    for (int t = 0; t < 12; ++t) {
        d.settle();
        EXPECT_EQ(beams.size(), t < 10 ? 1u : 0u) << t;
        d.advance();
    }
    ASSERT_TRUE(d.beam(a, b, 10));
    d.settle();
    EXPECT_EQ(beams.size(), 1u);
    d.bodies().remove(b);
    d.advance();
    d.settle();
    EXPECT_TRUE(beams.empty()) << "its body gone, the beam goes";
    // Glows and lights.
    d.glow(a, 70);
    EXPECT_EQ(d.glow_of(a), 70);
    d.bodies().set_lights(a, 5);
    EXPECT_EQ(d.bodies().fight().world_ref().bodies[static_cast<std::size_t>(a)].light, 5);
    d.bodies().remove(a);
    EXPECT_EQ(d.glow_of(a), 0) << "a body gone glows no more";
}

// ---- the screen -------------------------------------------------------------------------------

/// A script of C++'s: each tick it may do something, and it waits a tick.
class scripted final : public scene_script {
public:
    std::string name_ = "test";
    scene_options options_;
    std::function<bool(director&)> each; ///< false: the story ends
    int skips = 0, ends = 0, drops = 0;
    const std::string& name() const override { return name_; }
    const scene_options& options() const override { return options_; }
    state resume(director& d) override {
        if (!each(d))
            return state::finished;
        d.wait_ticks(1);
        return state::waiting;
    }
    void skipped(director&) override { ++skips; }
    void ended(director&) override { ++ends; }
    void drop() override { ++drops; }
};

/// A scene's screen with a sound player that plays looping recordings into a mixer.
struct screen_fixture {
    toys::rig rig;
    starspeed::audio::cue_map cues = *starspeed::audio::cue_map::parse(R"({"cues": {
        "effect.hum": {"sources": [{"recording": "audio/hum.wav", "loop": true}]}}})");
    struct silent final : starspeed::audio::sound_driver {
        void play(int, int) override {}
        void stop() override {}
        void tick() override {}
        bool closing_tune_done() const override { return true; }
        std::string_view device() const override { return "adlib"; }
    } driver;
    starspeed::audio::mixer mixed;
    starspeed::audio::cue_player player{cues, driver};
    starspeed::content::font font = starspeed::test::block_font();
    starspeed::games::ui::theme theme;
    starspeed::input::bindings bindings = starspeed::games::ui::default_bindings();
    starspeed::input::input_state input{bindings};
    starspeed::render::indexed_renderer r{starspeed::core::layout_space{320, 200}};
    starspeed::games::ui::screen_context ctx{r, input, font, theme};
    std::shared_ptr<scripted> script = std::make_shared<scripted>();
    std::shared_ptr<scene_script> other; ///< played in place of `script` where it is given
    std::unique_ptr<screen> shown;
    std::vector<std::string> told;
    /// What a test adds to the scene's setup and to the screen's assets.
    std::function<void(director_setup&)> more_setup;
    std::function<void(screen::assets&)> more_assets;

    screen_fixture() {
        const std::vector<std::int16_t> samples{100, 100, 100, 100};
        const auto wav = starspeed::formats::encode_wav(samples, 1000);
        player.play_recordings(mixed, [wav](std::string_view) -> starspeed::core::result<
                                                                   starspeed::core::byte_vector> {
            return wav;
        });
        ctx.sound = &player;
    }
    void make() {
        screen::assets a;
        director_setup setup;
        setup.env = rig.env();
        setup.models = any_model();
        setup.cue_loops = [](std::string_view cue) { return cue == "effect.hum"; };
        if (more_setup)
            more_setup(setup);
        a.scene = std::make_unique<director>(std::move(setup));
        a.script = other ? other : script;
        a.models = std::make_shared<model_table>(model_table::source{});
        a.layout = starspeed::games::screens::original_cockpit_layout();
        a.trig = std::make_shared<starspeed::games::space3d::trig>(rig.trig);
        a.began = [this] { told.push_back("began"); };
        a.ended = [this](bool skipped) { told.push_back(skipped ? "skipped" : "ended"); };
        if (more_assets)
            more_assets(a);
        shown = std::make_unique<screen>(std::move(a));
    }
    starspeed::games::ui::screen_action::kind tick() {
        const auto done = shown->update(ctx).what;
        input.end_tick();
        return done;
    }
    void press(const char* code, bool down) {
        starspeed::input::input_event e;
        e.code = code;
        e.pressed = down;
        input.handle(e);
    }
};

using action = starspeed::games::ui::screen_action::kind;

TEST(scene3d_screen, escape_skips_it_at_its_tick_and_its_looping_sound_stops) {
    screen_fixture f;
    int hum = 0;
    f.script->each = [&](director& d) {
        if (d.tick() == 0)
            hum = *d.start_sound("effect.hum");
        return true;
    };
    f.make();
    for (int t = 0; t < 10; ++t)
        ASSERT_EQ(f.tick(), action::none) << t;
    EXPECT_EQ(f.shown->name(), "scene3d.test");
    EXPECT_EQ(hum, 1);
    ASSERT_EQ(f.shown->voices(), 1u);
    EXPECT_EQ(f.mixed.effects_playing(), 1);
    f.press("key:escape", true);
    EXPECT_EQ(f.tick(), action::pop);
    EXPECT_TRUE(f.shown->over() && f.shown->skipped());
    EXPECT_EQ(f.shown->scene().tick(), 10) << "skipped at the tick it was pressed in";
    EXPECT_EQ(f.script->skips, 1);
    EXPECT_EQ(f.script->ends, 0);
    EXPECT_EQ(f.shown->voices(), 0u);
    EXPECT_EQ(f.told, (std::vector<std::string>{"began", "skipped"}));
    // (Its fade is a tenth of a second: then the hum is silent.)
    std::vector<std::int16_t> out(2 * 400);
    f.mixed.render(out, 1000);
    EXPECT_EQ(f.mixed.effects_playing(), 0);
}

TEST(scene3d_screen, a_fade_in_a_palette_leaves_the_toolkits_colours_as_they_are) {
    screen_fixture f;
    f.script->each = [](director& d) {
        if (d.tick() == 0)
            d.set_fade({fade::to::black, 0, true, 0, 10});
        return true;
    };
    f.make();
    // (Colours in every entry, so that a fade to black shows.)
    const std::vector<starspeed::content::rgb> lit(256, starspeed::content::rgb{200, 100, 50});
    f.r.set_palette(0, lit);
    for (int t = 0; t < 12; ++t)
        f.tick();
    f.shown->draw(f.ctx);
    const auto faded = f.r.palette();
    const starspeed::content::rgb kept{200, 100, 50}, black{};
    for (std::size_t i = 0; i < 256; ++i)
        EXPECT_EQ(faded.colors[i], i >= 240 ? kept : black) << i;
}

TEST(scene3d_screen, a_scene_that_ends_or_goes_with_a_game_left_stops_its_sounds_too) {
    {
        screen_fixture f;
        f.script->options_.skip = scene_options::skip_by::none;
        f.script->each = [](director& d) {
            if (d.tick() == 0)
                (void)d.start_sound("effect.hum");
            return d.tick() < 5;
        };
        f.make();
        f.press("key:escape", true);
        for (int t = 0; t < 5; ++t)
            ASSERT_EQ(f.tick(), action::none) << "Escape skips nothing" << t;
        EXPECT_EQ(f.tick(), action::pop);
        EXPECT_EQ(f.script->ends, 1);
        EXPECT_EQ(f.script->skips, 0);
        EXPECT_EQ(f.told, (std::vector<std::string>{"began", "ended"}));
        EXPECT_EQ(f.shown->voices(), 0u);
    }
    screen_fixture f;
    f.script->each = [](director& d) {
        if (d.tick() == 0)
            (void)d.start_sound("effect.hum");
        return true;
    };
    f.make();
    f.tick();
    ASSERT_EQ(f.shown->voices(), 1u);
    f.shown.reset(); // (as the screens start afresh, or a game is loaded over it)
    EXPECT_EQ(f.script->drops, 1);
    std::vector<std::int16_t> out(2 * 400);
    f.mixed.render(out, 1000);
    EXPECT_EQ(f.mixed.effects_playing(), 0);
}

TEST(scene3d_screen, a_cockpit_shows_its_panel_its_plain_lines_or_its_view_alone) {
    screen_fixture f;
    const auto picture = starspeed::test::pattern(320, 200, 7);
    f.more_setup = [](director_setup& s) {
        s.look_of_cockpit = [](const cockpit_record&) -> starspeed::core::result<cockpit_look> {
            return cockpit_look{};
        };
    };
    f.more_assets = [&](screen::assets& a) {
        a.cockpit.panel = [&](const cockpit_record&)
            -> starspeed::core::result<starspeed::games::screens::cockpit_panel::assets> {
            starspeed::games::screens::cockpit_panel::assets art;
            art.picture = picture;
            return art;
        };
    };
    std::string shot;
    f.script->each = [&](director& d) {
        if (d.tick() == 0) {
            EXPECT_TRUE(d.bodies().add(body("tug", "player"), d.setup().models, 0));
            cockpit_record c;
            c.of = "tug";
            c.id = "seat", c.layout = cockpit_record::layout_kind::ship;
            EXPECT_TRUE(d.add_cockpit(c));
            c.id = "clean", c.hud = cockpit_record::hud_kind::none;
            EXPECT_TRUE(d.add_cockpit(c));
            c.id = "bare", c.layout = cockpit_record::layout_kind::none,
            c.hud = cockpit_record::hud_kind::plain;
            EXPECT_TRUE(d.add_cockpit(c));
            cockpit_readings r;
            r.speed = 33;
            r.message = "READY";
            d.set_readings(d.cockpit_of("bare"), r);
        }
        d.view_cockpit(d.cockpit_of(shot));
        return true;
    };
    f.make();
    const auto shown_as = [&](const char* id) {
        shot = id;
        f.tick();
        f.shown->draw(f.ctx);
        // Under the view: how much of it is the panel's picture, and how much the plain view's
        // lettering (the layout's message colour).
        int panel = 0, lettering = 0;
        for (int y = 120; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                const auto at = f.r.get_pixel({}, x, y);
                panel += at == picture->pixels[static_cast<std::size_t>(y * 320 + x)];
                lettering +=
                    y >= 150 &&
                    at == starspeed::games::screens::original_cockpit_layout().message.colour;
            }
        return std::pair{panel, lettering};
    };
    const auto seat = shown_as("seat"), clean = shown_as("clean"), bare = shown_as("bare");
    EXPECT_GT(seat.first, 320 * 80 / 2) << "the panel under the view";
    EXPECT_LT(clean.first, 320 * 80 / 20) << "no pixel of the panel: the view fills the picture";
    EXPECT_EQ(clean.second, 0);
    EXPECT_GT(bare.second, 0) << "the plain view's lines";
    EXPECT_LT(bare.first, 320 * 80 / 20);
}

TEST(scene3d_screen, a_fade_takes_a_cockpit_in_full_colour_with_it) {
    // (On a renderer that draws full colour for a game with no meshes, where a fade is the
    // palette's: the cockpit's picture does not follow the palette.)
    screen_fixture f;
    auto full = std::make_shared<starspeed::content::image>();
    full->width = 320, full->height = 200;
    full->format = starspeed::content::pixel_format::rgba8;
    full->pixels.assign(std::size_t{320} * 200 * 4, 255);
    f.more_setup = [](director_setup& s) {
        s.look_of_cockpit = [](const cockpit_record&) -> starspeed::core::result<cockpit_look> {
            return cockpit_look{};
        };
    };
    f.more_assets = [&](screen::assets& a) {
        a.cockpit.panel = [&](const cockpit_record&)
            -> starspeed::core::result<starspeed::games::screens::cockpit_panel::assets> {
            starspeed::games::screens::cockpit_panel::assets art;
            art.picture = starspeed::test::pattern(320, 200, 7);
            art.view = std::make_shared<starspeed::games::screens::cockpit_picture>(full);
            return art;
        };
    };
    f.script->each = [](director& d) {
        if (d.tick() == 0) {
            EXPECT_TRUE(d.bodies().add(body("tug", "player"), d.setup().models, 0));
            cockpit_record c;
            c.of = "tug", c.id = "seat", c.layout = cockpit_record::layout_kind::ship;
            EXPECT_TRUE(d.add_cockpit(c));
            d.view_cockpit(d.cockpit_of("seat"));
        }
        if (d.tick() == 2)
            d.set_fade({fade::to::black, 0, true, 2, 10});
        return true;
    };
    f.make();
    starspeed::render::two_plane_renderer r(1, {320, 200});
    starspeed::games::ui::screen_context ctx{r, f.input, f.font, f.theme};
    const auto brightest = [&] {
        f.shown->draw(ctx);
        const auto& drawn = r.screen_image();
        int most = 0;
        for (std::size_t i = 0; i < drawn.pixels.size(); i += 4)
            most = std::max<int>(most, drawn.pixels[i]);
        return most;
    };
    f.tick();
    EXPECT_EQ(brightest(), 255) << "the cockpit's picture is seen";
    for (int t = 0; t < 14; ++t)
        f.tick();
    EXPECT_LT(brightest(), 8);
}

/// A scene's screen with a tug and a guard ahead of it, the cockpits of `cockpits` (as the set file
/// has them, of the tug) and a panel art of the original layout `art_layout` with a picture of a
/// pattern; `shot` is cut to each tick.
struct cockpit_screen {
    screen_fixture f;
    std::shared_ptr<starspeed::content::image> picture = starspeed::test::pattern(320, 200, 7);
    starspeed::games::screens::cockpit_layout art_layout =
        starspeed::games::screens::original_cockpit_layout();
    std::string shot;
    cockpit_readings readings;
    explicit cockpit_screen(const char* cockpits) {
        f.more_setup = [](director_setup& s) {
            s.look_of_cockpit = [](const cockpit_record&) -> starspeed::core::result<cockpit_look> {
                return cockpit_look{};
            };
        };
        f.more_assets = [this](screen::assets& a) {
            a.cockpit.panel = [this](const cockpit_record&)
                -> starspeed::core::result<starspeed::games::screens::cockpit_panel::assets> {
                starspeed::games::screens::cockpit_panel::assets art;
                art.picture = picture;
                art.layout = art_layout;
                return art;
            };
            a.cockpit.missile_panel = picture;
        };
        const auto set = *read_set(std::string(R"({"format": 1, "bodies": [
            {"id": "tug", "model": "ships:1", "owner": "player"},
            {"id": "guard", "model": "ships:1", "at": [0, 3000, 0]}], "cockpits": )") +
                                       cockpits + "}",
                                   "s.json");
        f.script->each = [this, set](director& d) {
            if (d.tick() == 0) {
                for (const auto& b : set.bodies)
                    EXPECT_TRUE(d.bodies().add(b, d.setup().models, 0));
                for (const auto& c : set.cockpits)
                    EXPECT_TRUE(d.add_cockpit(c));
            }
            d.view_cockpit(d.cockpit_of(shot));
            d.set_readings(d.cockpit_of(shot), readings);
            return true;
        };
        f.make();
    }
    /// The picture out of the cockpit `id` at the next tick.
    void show(const char* id) {
        shot = id;
        f.tick();
        f.shown->draw(f.ctx);
    }
    /// How many units of the rows `top` to `bottom` (not included) are of the colour `colour` (or,
    /// with -1, are the pattern's).
    int count(int top, int bottom, int colour, int left = 0, int right = 320) {
        int n = 0;
        for (int y = top; y < bottom; ++y)
            for (int x = left; x < right; ++x) {
                const auto at = f.r.get_pixel({}, x, y);
                // (The pattern's units that are not 0, which a cleared view is.)
                const auto drawn = picture->pixels[static_cast<std::size_t>(y * 320 + x)];
                n += colour < 0 ? drawn != 0 && at == drawn : at == colour;
            }
        return n;
    }
};

TEST(scene3d_screen, a_named_layout_shows_its_own_plain_view_and_colours_whatever_its_hud) {
    cockpit_screen s(R"({"own": {"of": "tug", "layout": "other", "hud": "plain"},
                         "game": {"of": "tug", "hud": "plain"}})");
    s.art_layout.message.colour = 77;
    s.readings.message = "OWN";
    s.show("own");
    EXPECT_GT(s.count(150, 200, 77), 0) << "the lines in its own layout's message colour";
    s.show("game");
    EXPECT_EQ(s.count(150, 200, 77), 0);
}

TEST(scene3d_screen, a_crafts_cockpit_shows_the_missiles_panel_under_its_view) {
    cockpit_screen s(R"({"hornet": {"of": "tug", "layout": "craft"}})");
    s.readings.hull = 50;
    s.readings.speed = 100;
    s.show("hornet");
    const auto& missile = starspeed::games::screens::original_cockpit_layout().missile;
    // (The panel under the view, its pieces and radar laid in; the view over it is the sky's.)
    EXPECT_GT(s.count(missile.view_h, 200, -1), 320 * (200 - missile.view_h) / 2);
    EXPECT_LT(s.count(0, missile.view_h, -1), 320 * missile.view_h / 20);
}

TEST(scene3d_screen, the_target_has_its_hull_bar_and_the_view_its_word_and_flight_path) {
    cockpit_screen s(R"({"seat": {"of": "tug", "layout": "ship"}})");
    s.art_layout.flight_path.shown = true;
    s.art_layout.flight_path.colour = 99;
    const auto& l = starspeed::games::screens::original_cockpit_layout();
    const auto bar = [&](int colour) { return s.count(l.hull_bar.y, l.hull_bar.y + 1, colour); };
    s.show("seat");
    const int no_bar = bar(l.hull_bar.left_colour);
    const auto& w = l.window;
    const int no_path = s.count(w.y, w.y + w.h, 99, w.x, w.x + w.w);
    s.readings.target = "guard";
    s.readings.target_hull = 100;
    s.show("seat");
    const int whole = bar(l.hull_bar.left_colour);
    EXPECT_GT(whole, no_bar) << "the bar of what is left of its hull";
    s.readings.target_hull = 40;
    s.show("seat");
    EXPECT_LT(bar(l.hull_bar.left_colour), whole);
    EXPECT_GT(bar(l.hull_bar.whole_colour), 0);
    // The flight path marker, ahead.
    s.readings.flight_path = std::array<std::int64_t, 3>{0, 500, 0};
    s.show("seat");
    EXPECT_GT(s.count(w.y, w.y + w.h, 99, w.x, w.x + w.w), no_path);
    // The view's word, in the window's corner.
    const int x = starspeed::games::screens::view_label_x(l),
              y = starspeed::games::screens::view_label_y(l);
    const int before = s.count(y, y + 8, l.message.colour, x, x + 40);
    s.readings.label = "AFT";
    s.show("seat");
    EXPECT_GT(s.count(y, y + 8, l.message.colour, x, x + 40), before);
}

TEST(scene3d_screen, the_plain_view_fills_a_wider_space_as_it_fills_the_originals) {
    auto l = starspeed::games::screens::original_cockpit_layout();
    EXPECT_EQ(cockpit_plain_place(l), l.plain) << "the original's own";
    l.space = {960, 540};
    const auto p = cockpit_plain_place(l);
    EXPECT_EQ(p.view_w, 960);
    EXPECT_EQ(p.view_h, 150 * 540 / 200);
    EXPECT_EQ(p.text_x, 8 * 3);
    EXPECT_EQ(p.lines, (std::array<int, 3>{6 * 540 / 200, 18 * 540 / 200, 30 * 540 / 200}));
}

// ---- a star system ------------------------------------------------------------------------------

TEST(scene3d_set, reads_a_star_system_and_the_places_found_from_bodies) {
    const auto read = read_set(R"({
      "format": 1,
      "system": {"at": "Harbour", "hide": ["sys.sun"], "fleet": "none",
                 "turned": {"sys.second": 16384}, "frozen": true, "lamps": true},
      "bodies": [
        {"id": "tug", "model": "ships:1", "at": {"dock": "sys.second.dock", "offset": [0, -600, 0],
                                                 "turn": "dock"}},
        {"id": "pod", "model": "ships:2", "at": {"of": "tug", "at": [0, 90, 0]}},
        {"id": "mark", "model": "ships:3", "at": {"toward": "sys.world", "distance": 4000000}},
        {"id": "here", "model": "ships:3", "at": "sys.arrival"}
      ],
      "cameras": {
        "round": {"of": "sys.second", "at": [0, -16000, 4000], "look_at": [0, 0, 0],
                  "motion": {"kind": "orbit", "degrees_per_second": 4}, "optional": true},
        "sun": {"cinematic": "chase", "of": "tug", "optional": false}
      }
    })",
                               "s.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_TRUE(read->system);
    const auto& sys = *read->system;
    EXPECT_EQ(sys.at, system_record::at_kind::name);
    EXPECT_EQ(sys.name, "Harbour");
    EXPECT_EQ(sys.hide, (std::vector<std::string>{"sys.sun"}));
    EXPECT_EQ(sys.turned.at("sys.second"), 16384);
    EXPECT_TRUE(sys.frozen);
    EXPECT_TRUE(sys.lamps);
    ASSERT_EQ(read->bodies.size(), 4u);
    ASSERT_TRUE(read->bodies[0].place);
    EXPECT_EQ(read->bodies[0].place->what, place_ref::kind::dock);
    EXPECT_EQ(read->bodies[0].place->body, "sys.second");
    EXPECT_EQ(read->bodies[0].place->at[1], -600);
    EXPECT_TRUE(read->bodies[0].place->turn);
    EXPECT_EQ(read->bodies[1].place->what, place_ref::kind::of);
    EXPECT_EQ(read->bodies[1].place->body, "tug");
    EXPECT_EQ(read->bodies[2].place->what, place_ref::kind::toward);
    EXPECT_EQ(read->bodies[2].place->distance, 4000000);
    EXPECT_EQ(read->bodies[3].place->what, place_ref::kind::arrival);
    ASSERT_EQ(read->cameras.size(), 2u);
    EXPECT_EQ(read->cameras[0].of, "sys.second");
    EXPECT_TRUE(read->cameras[0].optional);
    EXPECT_EQ(read->cameras[1].cinematic, "chase");
    // The other ways of naming the system.
    for (const auto& [text, at] : std::vector<std::pair<std::string, system_record::at_kind>>{
             {R"({"at": {"cluster": 2, "index": 4}})", system_record::at_kind::place},
             {R"({"at": "here"})", system_record::at_kind::here},
             {R"({"at": "bound"})", system_record::at_kind::bound},
             {R"({"at": "trigger"})", system_record::at_kind::trigger}}) {
        const auto one = read_system(nlohmann::json::parse(text), "");
        ASSERT_TRUE(one) << one.error().message;
        EXPECT_EQ(one->at, at) << text;
        if (at == system_record::at_kind::place) {
            EXPECT_EQ(std::pair(one->cluster, one->index), std::pair(2, 4));
        }
    }
    // A place in each of its forms, as a script gives it.
    EXPECT_EQ(read_place(nlohmann::json::parse("[1, 2, 3]"), "body:move", "to")->at,
              (std::array<std::int64_t, 3>{1, 2, 3}));
    const auto optional =
        read_place(nlohmann::json::parse(R"({"of": "sys.sun", "optional": true})"), "c", "to");
    ASSERT_TRUE(optional);
    EXPECT_TRUE(optional->optional);
    const auto wrong =
        read_place(nlohmann::json::parse(R"({"dock": "sys.second"})"), "body:move", "to");
    ASSERT_FALSE(wrong);
    EXPECT_EQ(wrong.error().message,
              "body:move: to: 'dock' must name a docking place of a star system's body: "
              "\"sys.<body>.dock\" (\"sys.second.dock\")");
}

namespace system_toys {

namespace screens = starspeed::games::screens;
namespace wide = starspeed::games::combat::wide;

/// A system as the campaign would give one: a world that turns once a minute, a second body with
/// a docking place that turns twice as fast, both bodies of its space, and a sun in its sky.
screens::system_look look() {
    screens::system_look out;
    out.bodies.set = "scenery";
    const std::array<std::int32_t, 9> level{wide::one, 0, 0, 0, wide::one, 0, 0, 0, wide::one};
    screens::wide_scenery_bodies::item world;
    world.radius = 6000;
    world.at = {0, 30000 * 256, 0};
    world.facing = level;
    world.turn_seconds = 60;
    world.id = "sys.world";
    out.bodies.items.push_back(world);
    screens::wide_scenery_bodies::item second;
    second.mesh = 1;
    second.radius = 900;
    second.at = {8000 * 256, 20000 * 256, 400 * 256};
    // (Turned a quarter about its up: its nose to the world's left.)
    second.facing = {0, -wide::one, 0, wide::one, 0, 0, 0, 0, wide::one};
    second.turn_seconds = 30;
    second.ports = {screens::wide_scenery_bodies::item::port_item{}};
    second.ports[0].at = {0, 500, 0};
    second.ports[0].turn = {16384, 0, 0};
    second.id = "sys.second";
    out.bodies.items.push_back(second);
    screens::wide_sky_bodies::item sun;
    sun.mesh = 2;
    sun.radius = 1000000;
    sun.at = {std::int64_t{1} << 36, 0, 0};
    sun.facing = level;
    sun.id = "sys.sun";
    out.sky.items.push_back(sun);
    return out;
}

/// A scene whose system is `look`, with room for `room` bodies of scenery and of the sky.
struct scene {
    toys::rig rig;
    std::vector<system_record> asked;
    std::vector<std::string> warned;
    director d;
    explicit scene(int room = 4, screens::system_look given = look(),
                   starspeed::games::supply::model_lights lamps = {})
        : d([this, room, given, lamps] {
              director_setup s;
              s.env = rig.env();
              s.models = any_model();
              s.log = true;
              s.scenery_bodies = room;
              s.looks = lamps;
              s.warn = [this](const std::string& words) { warned.push_back(words); };
              s.sky_bodies = room;
              s.system =
                  [this,
                   given](const system_record& r) -> starspeed::core::result<screens::system_look> {
                  asked.push_back(r);
                  if (r.at == system_record::at_kind::name && r.name != "Harbour")
                      return starspeed::core::fail(starspeed::core::errc::not_found,
                                                   "no cluster of the game has a system called \"" +
                                                       r.name + "\"");
                  return given;
              };
              return s;
          }()) {}
};

system_record harbour() {
    system_record r;
    r.at = system_record::at_kind::name;
    r.name = "Harbour";
    return r;
}

} // namespace system_toys

TEST(scene3d_system, puts_its_bodies_where_a_fight_there_does_and_turns_them_as_its_steps_do) {
    namespace screens = starspeed::games::screens;
    system_toys::scene f;
    auto& d = f.d;
    // (A ship of the scene's own before the system: the system takes neither its slot nor the
    // player's ship's.)
    ASSERT_TRUE(d.bodies().add(body("hidden"), any_model(), 0));
    d.bodies().show(d.bodies().slot_of("hidden"), false);
    const int hidden = d.bodies().slot_of("hidden");
    ASSERT_TRUE(d.set_system(system_toys::harbour()));
    EXPECT_TRUE(d.in_system());
    const int world = d.bodies().slot_of("sys.world"), second = d.bodies().slot_of("sys.second");
    ASSERT_GE(world, 2);
    ASSERT_GE(second, 2);
    EXPECT_NE(world, hidden);
    EXPECT_NE(second, hidden);
    EXPECT_TRUE(d.bodies().of_system(world));
    EXPECT_FALSE(d.bodies().of_system(hidden));
    ASSERT_GE(d.bodies().sky_of("sys.sun"), 0);
    EXPECT_EQ(d.bodies().slot_of("sys.sun"), -1);
    ASSERT_TRUE(d.bodies().add(body("tug", "player"), any_model(), 0));
    EXPECT_EQ(d.bodies().slot_of("tug"), 0);
    // A fight's own world, given the same bodies by the cockpit's one way of putting them.
    starspeed::games::combat::fight_world numbers;
    numbers.scenery_bodies = numbers.sky_bodies = 4;
    starspeed::games::combat::wide_fight fight(f.rig.env(), numbers);
    const auto look = system_toys::look();
    const auto placed = screens::place_system(fight.world_ref(), look.bodies, look.sky, 70);
    ASSERT_EQ(placed.scenery.size(), 2u);
    const auto& theirs = fight.world_ref();
    const int ours[2] = {world, second};
    for (int t = 0; t <= 140; ++t) {
        d.settle();
        for (std::size_t k = 0; k < 2; ++k) {
            const auto& b = theirs.bodies[static_cast<std::size_t>(placed.scenery[k])];
            ASSERT_EQ(d.bodies().at(ours[k]),
                      (starspeed::games::scene3d::vec64{b.at.x, b.at.y, b.at.z}))
                << t;
            ASSERT_EQ(d.bodies().facing(ours[k]), b.facing) << t;
            ASSERT_EQ(
                d.bodies().fight().world_ref().bodies[static_cast<std::size_t>(ours[k])].state(),
                b.state());
        }
        ASSERT_EQ(d.bodies().fight().world_ref().sky_body(d.bodies().sky_of("sys.sun")).facing,
                  theirs.sky_body(placed.sky[0]).facing);
        fight.world_ref().turn_scenery();
        d.advance();
    }
    // (It has turned: a sixtieth of a minute's turn and more.)
    EXPECT_NE(d.bodies().facing(world), starspeed::games::combat::wide::identity());
    // The system's bodies are not moved by a motion; they may be hidden.
    const auto before = d.bodies().at(second);
    d.bodies().place(second, fine_place({0, 0, 0}), std::nullopt, d.tick());
    d.bodies().move(second, {fine_place({0, 0, 0})}, false, 10, ease::linear, false, d.tick());
    d.bodies().remove(second);
    d.settle();
    EXPECT_EQ(d.bodies().at(second), before);
    EXPECT_EQ(d.bodies().slot_of("sys.second"), second);
    EXPECT_TRUE(d.bodies().still(second, d.tick()));
    d.bodies().show(second, false);
    EXPECT_EQ(d.bodies().scenery_shown(), (std::vector<int>{world, -1}));
    // (Hidden from the painter and the cameras only: its body stays in the world, and turns.)
    EXPECT_FALSE(d.bodies().shown(second));
    EXPECT_EQ(d.bodies().fight().world_ref().bodies[static_cast<std::size_t>(second)].state(), 8);
    // A second system is refused.
    EXPECT_FALSE(d.set_system(system_toys::harbour()));
}

TEST(scene3d_system, a_bodys_lamps_light_the_scene_only_where_the_set_asks_for_them) {
    auto given = system_toys::look();
    ASSERT_FALSE(given.bodies.items.empty());
    auto& item = given.bodies.items.back();
    ASSERT_EQ(item.id, "sys.second");
    item.model = "station";
    for (const bool asked : {false, true}) {
        SCOPED_TRACE(asked);
        system_toys::scene f(4, given, {{given.bodies.set + ":" + item.model, {{}}}});
        auto r = system_toys::harbour();
        r.lamps = asked;
        ASSERT_TRUE(f.d.set_system(r));
        const int second = f.d.bodies().slot_of("sys.second");
        ASSERT_GE(second, 0);
        const auto* const lamps = f.d.system_lamps_of(second);
        ASSERT_EQ(lamps != nullptr, asked);
        if (lamps) {
            EXPECT_EQ(lamps->size(), 1u);
        }
        EXPECT_EQ(f.d.system_lamps_of(f.d.bodies().slot_of("sys.world")), nullptr);
    }
}

TEST(scene3d_system, hides_turns_and_freezes_as_the_set_says_and_shows_all_or_none) {
    system_record r = system_toys::harbour();
    r.hide = {"sys.sun", "sys.world"};
    r.frozen = true;
    r.turned["sys.second"] = 16384;
    system_toys::scene f;
    ASSERT_TRUE(f.d.set_system(r));
    // (`turned` is the campaign's to make: it is given on with the record.)
    ASSERT_EQ(f.asked.size(), 1u);
    EXPECT_EQ(f.asked[0].turned.at("sys.second"), 16384);
    EXPECT_EQ(f.d.bodies().slot_of("sys.world"), -1);
    EXPECT_EQ(f.d.bodies().sky_of("sys.sun"), -1);
    const int second = f.d.bodies().slot_of("sys.second");
    ASSERT_GE(second, 0);
    const auto facing = f.d.bodies().facing(second);
    for (int t = 0; t < 100; ++t) {
        f.d.settle();
        f.d.advance();
    }
    EXPECT_EQ(f.d.bodies().facing(second), facing) << "frozen";
    EXPECT_FALSE(f.d.body_problem("sys.world").empty());
    // A world that takes fewer than the system has shows none, and says so.
    system_toys::scene small(1);
    ASSERT_TRUE(small.d.set_system(system_toys::harbour()));
    EXPECT_TRUE(small.d.in_system());
    EXPECT_EQ(small.d.bodies().slot_of("sys.world"), -1);
    EXPECT_EQ(small.d.bodies().fight().world_ref().scenery_count(), 0);
    EXPECT_EQ(small.d.bodies().fight().world_ref().sky_count(), 0);
    // Said as it is, to the author's error stream as well as the log, and given as the cause when
    // one of its bodies is named.
    const std::string why = "the star system has 2 bodies of its scenery and 1 of its sky, and the "
                            "game's fights take 1 and 1 ('scenery_bodies' and 'sky_bodies' of "
                            "rules/fight_world.json): none of them is shown";
    const auto said = small.d.take_log();
    EXPECT_TRUE(std::ranges::any_of(
        said, [&](const std::string& line) { return line.find(why) != std::string::npos; }));
    EXPECT_EQ(small.warned, (std::vector<std::string>{why}));
    EXPECT_EQ(small.d.body_problem("sys.second"), "\"sys.second\" is not in the scene: " + why);
    place_ref at_dock;
    at_dock.what = place_ref::kind::dock;
    at_dock.body = "sys.second";
    const auto refused_dock = small.d.where(at_dock);
    ASSERT_FALSE(refused_dock);
    EXPECT_NE(refused_dock.error().message.find("fights take 1 and 1"), std::string::npos);
    // A system the game has not is an error with its words.
    system_toys::scene other;
    system_record nowhere = system_toys::harbour();
    nowhere.name = "Nowhere";
    const auto refused = other.d.set_system(nowhere);
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().message, "no cluster of the game has a system called \"Nowhere\"");
    EXPECT_FALSE(other.d.in_system());
}

TEST(scene3d_system, finds_places_from_its_bodies_a_dock_turning_with_its_body) {
    system_toys::scene f;
    auto& d = f.d;
    // (Before the scene is in a system, its places are refused.)
    place_ref arrival;
    arrival.what = place_ref::kind::arrival;
    EXPECT_FALSE(d.where(arrival));
    ASSERT_TRUE(d.set_system(system_toys::harbour()));
    ASSERT_TRUE(d.where(arrival));
    EXPECT_EQ((*d.where(arrival))->at, starspeed::games::scene3d::vec64{});
    const int second = d.bodies().slot_of("sys.second");
    place_ref dock;
    dock.what = place_ref::kind::dock;
    dock.body = "sys.second";
    dock.at = {0, -600, 0};
    dock.turn = true;
    std::vector<starspeed::games::scene3d::vec64> seen;
    for (int t = 0; t < 3; ++t) {
        const auto found = d.where(dock);
        ASSERT_TRUE(found && *found);
        const auto mark = d.bodies().dock_of(second);
        ASSERT_TRUE(mark);
        // On the mark's own axes, 600 behind it, with its attitude.
        EXPECT_EQ((*found)->at, in_axes_of(mark->at, mark->facing, fine_place({0, -600, 0})));
        ASSERT_TRUE((*found)->turn);
        std::array<angle, 3> mark_angles{};
        starspeed::games::combat::wide::angles_of(mark->facing, mark_angles[0], mark_angles[1],
                                                  mark_angles[2]);
        EXPECT_EQ(*(*found)->turn, mark_angles);
        seen.push_back((*found)->at);
        for (int k = 0; k < 70; ++k) {
            d.settle();
            d.advance();
        }
    }
    EXPECT_NE(seen[0], seen[1]) << "the mark turns with its body";
    // A body put there in a set: on the mark, with its attitude.
    const auto set = read_set(R"({"format": 1, "system": {"at": "Harbour"},
      "bodies": [{"id": "tug", "model": "ships:1", "owner": "player",
                  "at": {"dock": "sys.second.dock", "turn": "dock"}},
                 {"id": "pod", "model": "ships:2", "at": {"of": "tug", "at": [0, 100, 0]}},
                 {"id": "mark", "model": "ships:3", "at": {"toward": "sys.sun", "distance": 1000}}],
      "cameras": {"round": {"of": "sys.second", "at": [0, -9000, 0], "look_at": [0, 0, 0]},
                  "gone": {"of": "sys.world_still", "at": [0, -9000, 0], "optional": true}}})",
                              "s.json");
    ASSERT_TRUE(set) << set.error().message;
    system_toys::scene g;
    ASSERT_TRUE(g.d.take_set(*set));
    const int tug = g.d.bodies().slot_of("tug");
    const auto mark = g.d.bodies().dock_of(g.d.bodies().slot_of("sys.second"));
    EXPECT_EQ(g.d.bodies().at(tug), mark->at);
    g.d.settle();
    std::array<angle, 3> mark_angles{};
    starspeed::games::combat::wide::angles_of(mark->facing, mark_angles[0], mark_angles[1],
                                              mark_angles[2]);
    EXPECT_EQ(g.d.bodies().facing(tug), starspeed::games::combat::wide::from_angles(
                                            mark_angles[0], mark_angles[1], mark_angles[2]));
    EXPECT_EQ(g.d.bodies().at(g.d.bodies().slot_of("pod")),
              in_axes_of(g.d.bodies().at(tug), g.d.bodies().facing(tug), fine_place({0, 100, 0})));
    // (The sun is 2^36 units along x: a thousand units toward it is a thousand along x.)
    EXPECT_EQ(g.d.bodies().at(g.d.bodies().slot_of("mark")), fine_place({1000, 0, 0}));
    // The camera of a body the system has not, optional: kept, never cut to.
    const int gone = g.d.camera_of("gone");
    ASSERT_GE(gone, 0);
    EXPECT_TRUE(g.d.camera_absent(gone));
    EXPECT_FALSE(g.d.camera_absent(g.d.camera_of("round")));
    g.d.view(gone);
    g.d.settle();
    EXPECT_EQ(g.d.viewing(), g.d.camera_of("round")) << "the first camera, not the absent one";
    // Without `optional` it is an error, naming the body; so is a place of it.
    camera_record still;
    still.id = "still";
    still.of = "sys.world_still";
    const auto refused = g.d.add_camera(still);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("the star system has no body \"sys.world_still\""),
              std::string::npos)
        << refused.error().message;
    place_ref of_sun;
    of_sun.what = place_ref::kind::of;
    of_sun.body = "sys.sun";
    const auto far = g.d.where(of_sun);
    ASSERT_FALSE(far);
    EXPECT_NE(far.error().message.find("too far off"), std::string::npos);
    of_sun.optional = true;
    ASSERT_TRUE(g.d.where(of_sun));
    EXPECT_FALSE(*g.d.where(of_sun));
}

TEST(scene3d_system, its_bodies_are_struck_lit_and_blown_up_and_nothing_else_of_them_changes) {
    system_toys::scene f;
    auto& d = f.d;
    ASSERT_TRUE(d.set_system(system_toys::harbour()));
    const int second = d.bodies().slot_of("sys.second");
    const int world = d.bodies().slot_of("sys.world");
    ASSERT_GE(second, 0);
    ASSERT_GE(world, 0);
    d.settle();
    const auto at = d.bodies().at(second);
    const auto facing = d.bodies().facing(second);
    // A blow on the second body: shown where it struck, the body lit (a shield too: it has no
    // boxes of its own as a ship's shield is drawn).
    hit_order blow;
    blow.body = second;
    blow.what = starspeed::games::combat::strike::result::shield;
    blow.from = fine_place({0, 0, 0});
    d.hit(blow);
    const auto blows = d.take_blows();
    ASSERT_EQ(blows.size(), 1u);
    EXPECT_EQ(blows[0].strike.victim, second);
    d.settle();
    EXPECT_TRUE(d.bodies().lit(second));
    EXPECT_EQ(d.bodies().fight().world_ref().bodies[static_cast<std::size_t>(second)].flash, 1);
    // Blown up: hidden, the blast where it was; the body is the system's still, where it was.
    blast_order order;
    order.body = world;
    const auto made = d.blast(order);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_FALSE(d.bodies().shown(world));
    EXPECT_GE(d.bodies().slot_of("sys.world"), 0);
    EXPECT_EQ(d.bodies().at(*made), d.bodies().at(world));
    EXPECT_EQ(d.bodies().at(second), at);
    EXPECT_EQ(d.bodies().facing(second), facing);
}

TEST(scene3d_system, a_hidden_body_turns_on_and_is_shown_again_where_a_flight_has_it) {
    namespace screens = starspeed::games::screens;
    system_toys::scene f;
    auto& d = f.d;
    ASSERT_TRUE(d.set_system(system_toys::harbour()));
    const int second = d.bodies().slot_of("sys.second");
    starspeed::games::combat::fight_world numbers;
    numbers.scenery_bodies = numbers.sky_bodies = 4;
    starspeed::games::combat::wide_fight fight(f.rig.env(), numbers);
    const auto look = system_toys::look();
    const auto placed = screens::place_system(fight.world_ref(), look.bodies, look.sky, 70);
    const int theirs = placed.scenery[1];
    d.bodies().show(second, false);
    // Thirty seconds hidden.
    for (int t = 0; t <= 2100; ++t) {
        d.settle();
        if (t < 2100) {
            fight.world_ref().turn_scenery();
            d.advance();
        }
    }
    EXPECT_EQ(d.bodies().scenery_shown()[1], -1) << "not drawn while hidden";
    d.bodies().show(second, true);
    EXPECT_EQ(d.bodies().scenery_shown()[1], second);
    EXPECT_EQ(d.bodies().facing(second),
              fight.world_ref().bodies[static_cast<std::size_t>(theirs)].facing);
    ASSERT_TRUE(d.bodies().dock_of(second));
    EXPECT_EQ(d.bodies().dock_of(second)->at, fight.world_ref().dock_place_of(theirs)->at);
    EXPECT_EQ(d.bodies().dock_of(second)->facing, fight.world_ref().dock_place_of(theirs)->facing);
}

TEST(scene3d_system, its_bodies_are_not_counted_against_the_scenes_ceiling_of_bodies) {
    system_toys::scene f;
    ASSERT_TRUE(f.d.set_system(system_toys::harbour()));
    for (int i = 0; i < ceilings::bodies; ++i)
        ASSERT_TRUE(f.d.bodies().add(body("b" + std::to_string(i)), any_model(), 0)) << i;
    const auto more = f.d.bodies().add(body("more"), any_model(), 0);
    ASSERT_FALSE(more);
    EXPECT_EQ(more.error().message,
              "the scene has 4096 bodies of its own already (a technical ceiling); the bodies of "
              "its star system are not counted");
    // (One taken out leaves room for one.)
    f.d.bodies().remove(f.d.bodies().slot_of("b7"));
    EXPECT_TRUE(f.d.bodies().add(body("more"), any_model(), 0));
}

TEST(scene3d_system, an_absent_first_camera_is_passed_over_for_the_next_one_there) {
    const auto set = read_set(R"({"format": 1, "system": {"at": "Harbour"},
      "cameras": {"gone": {"of": "sys.world_still", "at": [0, -9000, 0], "optional": true},
                  "round": {"of": "sys.second", "at": [0, -9000, 0], "look_at": [0, 0, 0]}}})",
                              "s.json");
    ASSERT_TRUE(set) << set.error().message;
    system_toys::scene f;
    ASSERT_TRUE(f.d.take_set(*set));
    f.d.settle();
    EXPECT_EQ(f.d.viewing(), f.d.camera_of("round"));
}

TEST(scene3d_set, takes_any_name_of_a_system_and_any_cluster_the_game_takes) {
    for (
        const auto* text :
        {R"({"at": "Ünïcode Hárbour with spaces, and longer than sixty-four letters of any kind"})",
         R"({"at": {"cluster": 1000000, "index": 2147483647}})"})
        EXPECT_TRUE(read_system(nlohmann::json::parse(text), "")) << text;
    const auto empty = read_system(nlohmann::json::parse(R"({"at": ""})"), "");
    ASSERT_FALSE(empty);
    EXPECT_NE(empty.error().message.find("'at' must be a system's name (not empty)"),
              std::string::npos);
    const auto big =
        read_system(nlohmann::json::parse(R"({"at": {"cluster": 1000001, "index": 0}})"), "");
    ASSERT_FALSE(big);
    EXPECT_NE(big.error().message.find("'cluster' must be a whole number from 0 to 1000000"),
              std::string::npos)
        << big.error().message;
}

} // namespace

// ---- words and choices ----------------------------------------------------------------------------

namespace {

/// A choice of `answers` (each shown), the default `fallback`.
choice_up a_choice(std::vector<std::string> answers, int fallback, std::int64_t timeout = 0) {
    choice_up c;
    c.answers = std::move(answers);
    for (std::size_t i = 0; i < c.answers.size(); ++i)
        c.numbers.push_back(static_cast<int>(i) + 1);
    c.fallback = fallback;
    c.timeout = timeout;
    return c;
}

saying words_of(std::string text, std::int64_t until = -1, std::string box = "words") {
    saying s;
    s.box = std::move(box);
    s.text = std::move(text);
    s.until = until;
    return s;
}

} // namespace

TEST(scene3d_set, reads_its_boxes_as_a_packs_layout_has_them) {
    const auto read = read_set(R"({"format": 1, "boxes": {
        "words": {"y": 300, "panel": -1},
        "corner": {"kind": "words", "x": 20, "y": 20, "w": 300, "h": 60, "font": "talk"},
        "list": {"kind": "menu", "x": 40, "step": 20}}})",
                               "scenes/3d/s.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->boxes.boxes.size(), 3u);
    EXPECT_EQ(read->boxes.find("words")->y, 300);
    EXPECT_EQ(read->boxes.find("words")->panel, -1);
    EXPECT_EQ(read->boxes.find("corner")->kind, starspeed::games::ui::box_kind::words);
    EXPECT_EQ(read->boxes.find("corner")->font, "talk");
    EXPECT_EQ(read->boxes.find("list")->kind, starspeed::games::ui::box_kind::menu);
}

TEST(scene3d_director, lays_the_sets_boxes_over_the_packs_and_refuses_a_font_the_game_has_not) {
    using starspeed::games::ui::box_record;
    toys::rig rig;
    const auto made = [&](bool fonts) {
        director_setup s;
        s.env = rig.env();
        s.models = any_model();
        box_record words;
        words.x = 10, words.y = 400, words.colour = 9;
        s.boxes.boxes.emplace("words", words);
        if (fonts)
            s.has_font = [](std::string_view name) { return name == "talk"; };
        return std::make_unique<director>(std::move(s));
    };
    set_record set;
    box_record over;
    over.y = 200;
    over.font = "talk";
    set.boxes.boxes.emplace("words", over);
    auto none = made(false);
    const auto refused = none->take_set(set);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("no font \"talk\""), std::string::npos)
        << refused.error().message;
    auto with = made(true);
    ASSERT_TRUE(with->take_set(set));
    const auto* words = with->boxes().find("words");
    ASSERT_NE(words, nullptr);
    EXPECT_EQ(words->x, 10) << "the pack's, where the set says nothing";
    EXPECT_EQ(words->y, 200) << "the set's over the pack's";
    EXPECT_EQ(words->colour, 9);
    EXPECT_EQ(words->font, "talk");
}

TEST(scene3d_director, words_stay_their_ticks_take_the_place_of_those_before_and_go_with_a_key) {
    scene_fixture f;
    auto& d = f.d;
    d.say(words_of("FIRST", 5));
    d.say(words_of("CORNER", -1, "corner"));
    ASSERT_EQ(d.sayings(4).size(), 2u);
    EXPECT_EQ(d.sayings(5).size(), 1u) << "gone at its tick";
    d.say(words_of("SECOND"));
    ASSERT_EQ(d.sayings(10).size(), 2u);
    EXPECT_EQ(d.sayings(10).back()->text, "SECOND") << "in the place of the first, said last";
    d.unsay("corner");
    ASSERT_EQ(d.sayings(10).size(), 1u);
    // Words that wait for a key go with it, and the wait gives back that a key came.
    d.wait_key(-1, "words");
    for (int t = 0; t < 200; ++t) {
        EXPECT_FALSE(d.due()) << t;
        d.settle();
        d.advance();
    }
    d.press_key();
    EXPECT_TRUE(d.due());
    EXPECT_TRUE(d.sayings(d.tick()).empty());
    auto back = d.take_resumed();
    EXPECT_EQ(back.what, resumed_with::kind::flag);
    EXPECT_EQ(back.value, 1);
    EXPECT_EQ(d.take_resumed().what, resumed_with::kind::nothing) << "taken once";
    // A key wait with a timeout gives back that none came, at exactly its tick.
    const auto from = d.tick();
    d.wait_key(from + 3);
    for (int t = 0; t < 3; ++t) {
        EXPECT_FALSE(d.due());
        d.settle();
        d.advance();
    }
    EXPECT_TRUE(d.due());
    back = d.take_resumed();
    EXPECT_EQ(back.what, resumed_with::kind::flag);
    EXPECT_EQ(back.value, 0);
}

TEST(scene3d_director, a_choice_holds_the_script_while_a_body_moves_and_its_timeout_takes_the_default) {
    scene_fixture f;
    auto& d = f.d;
    const int ship = *d.bodies().add(body("tug", "player"), any_model(), 0);
    d.bodies().velocity(ship, fine_place({0, 700, 0}), 0);
    auto c = a_choice({"STAND TO", "GO ON", "RUN"}, 3, 50);
    c.name = "hail";
    saying question = words_of("WHICH?");
    d.put_choice(c, question);
    ASSERT_TRUE(d.choice());
    EXPECT_EQ(d.choice()->serial, 1);
    EXPECT_EQ(d.sayings(0).size(), 1u);
    for (int t = 0; t < 50; ++t) {
        EXPECT_FALSE(d.due()) << t;
        d.time_out();
        d.settle();
        d.advance();
    }
    d.settle();
    EXPECT_EQ(d.bodies().at(ship).y, fine_place({0, 500, 0}).y) << "the body went on moving";
    d.time_out();
    EXPECT_FALSE(d.choice()) << "taken down at its timeout";
    EXPECT_TRUE(d.sayings(d.tick()).empty()) << "its question with it";
    const auto taken = d.take_answers();
    ASSERT_EQ(taken.size(), 1u);
    EXPECT_EQ(taken[0].choice, "hail");
    EXPECT_EQ(taken[0].answer, 3);
    const auto back = d.take_resumed();
    EXPECT_EQ(back.what, resumed_with::kind::number);
    EXPECT_EQ(back.value, 3);
    // With no timeout it waits for ever: still up after 100,000 ticks.
    d.put_choice(a_choice({"A", "B"}, 1), std::nullopt);
    EXPECT_EQ(d.choice()->name, "2") << "a choice with no name is named by its number";
    for (int t = 0; t < 100000; ++t) {
        d.time_out();
        d.advance();
    }
    EXPECT_FALSE(d.due());
    EXPECT_TRUE(d.choice());
    EXPECT_TRUE(d.take_answers().empty());
}

namespace {

/// A script of C++'s that waits as a Lua script does: `step` runs at each resume with what the
/// wait gave back, and where it leaves nothing to wait for the script waits a tick.
class asking final : public scene_script {
public:
    std::string name_ = "ask";
    scene_options options_;
    std::function<bool(director&, resumed_with)> step; ///< false: the story ends
    std::vector<resumed_with> given;
    int skips = 0, ends = 0;
    const std::string& name() const override { return name_; }
    const scene_options& options() const override { return options_; }
    state resume(director& d) override {
        const auto back = d.take_resumed();
        given.push_back(back);
        if (!step(d, back))
            return state::finished;
        if (d.due())
            d.wait_ticks(1);
        return state::waiting;
    }
    void skipped(director&) override { ++skips; }
    void ended(director&) override { ++ends; }
    void drop() override {}
};

/// A screen whose script puts up `choice` at its first tick, and then, at each answer, notes it
/// and waits for ever.
struct choice_fixture {
    screen_fixture f;
    std::shared_ptr<asking> script = std::make_shared<asking>();
    std::vector<std::pair<std::string, int>> chose;
    std::vector<int> answers;
    choice_fixture(choice_up choice, std::optional<starspeed::games::ui::box_kind> kind = {}) {
        if (kind)
            choice.look.kind = *kind;
        script->step = [this, choice](director& d, resumed_with back) {
            if (back.what == resumed_with::kind::number)
                answers.push_back(static_cast<int>(back.value));
            else if (d.tick() == 0)
                d.put_choice(choice, std::nullopt);
            else
                d.wait_ticks(100000);
            return true;
        };
        f.other = script;
        f.more_assets = [this](screen::assets& a) {
            a.chose = [this](const std::string& c, int n) { chose.emplace_back(c, n); };
        };
        f.make();
        f.tick(); // (its first tick: the choice comes up)
    }
    void key(const char* code) {
        f.press(code, true);
        f.press(code, false);
    }
    void point(int x, int y) {
        f.input.handle({starspeed::input::input_event::kind::pointer, {}, false, x + 1, y});
        f.tick();
        f.input.handle({starspeed::input::input_event::kind::pointer, {}, false, x, y});
    }
};

} // namespace

TEST(scene3d_screen, the_keys_choose_and_take_an_answer_told_before_the_script_goes_on) {
    choice_fixture c(a_choice({"A", "B", "C"}, 1));
    ASSERT_TRUE(c.f.shown->scene().choice());
    c.key("key:down");
    EXPECT_EQ(c.f.tick(), action::none);
    EXPECT_TRUE(c.answers.empty());
    c.key("key:return");
    const auto at = c.f.shown->scene().tick();
    EXPECT_EQ(c.f.tick(), action::none);
    EXPECT_EQ(c.answers, (std::vector<int>{2})) << "the script given the answer at that tick";
    ASSERT_EQ(c.chose.size(), 1u);
    EXPECT_EQ(c.chose[0], (std::pair<std::string, int>{"1", 2}));
    EXPECT_EQ(c.script->given.size(), 2u);
    EXPECT_FALSE(c.f.shown->scene().choice());
    EXPECT_EQ(at, 2);
}

TEST(scene3d_screen, escape_at_a_choice_takes_its_default_whatever_skips_the_scene) {
    for (const auto skip :
         {scene_options::skip_by::escape, scene_options::skip_by::none, scene_options::skip_by::any}) {
        choice_up up = a_choice({"A", "B", "C", "D"}, 4);
        // (An answer not shown is not among the buttons: the default is the fourth of the list.)
        up.answers.erase(up.answers.begin() + 1);
        up.numbers.erase(up.numbers.begin() + 1);
        choice_fixture c(up);
        c.script->options_.skip = skip;
        if (skip == scene_options::skip_by::any) {
            // (Under "any" the keys still work the choice: Up from the default chooses the third.)
            c.key("key:up");
            EXPECT_EQ(c.f.tick(), action::none);
            EXPECT_TRUE(c.answers.empty()) << "a key that is not Escape skips nothing at a choice";
        }
        c.key("key:escape");
        EXPECT_EQ(c.f.tick(), action::none);
        EXPECT_EQ(c.answers, (std::vector<int>{4}));
        EXPECT_EQ(c.script->skips, 0);
        EXPECT_FALSE(c.f.shown->over()) << "the scene goes on";
    }
}

TEST(scene3d_screen, the_pointer_and_the_wheel_choose_and_a_click_takes_an_answer) {
    choice_fixture c(a_choice({"A", "B", "C", "D", "E", "F"}, 1));
    const auto& up = *c.f.shown->scene().choice();
    const auto look = c.f.shown->answers_look(up, c.f.ctx.font, c.f.ctx.colors);
    EXPECT_EQ(look.rows, 4) << "four buttons at most where the scene says nothing";
    // The wheel moves three; a click on the third button takes the answer shown there.
    c.key("mouse:wheel_down");
    c.f.tick();
    const auto third = c.f.shown->answers_placed(c.f.r, up, c.f.ctx.font, c.f.ctx.colors).band(2);
    c.point(third.x + 2, third.y + 2);
    c.f.tick();
    EXPECT_TRUE(c.answers.empty()) << "a move chooses and takes nothing";
    c.key("mouse:left");
    c.f.tick();
    // (The wheel put the fourth answer at the bottom of the four shown: the third button is C.)
    EXPECT_EQ(c.answers, (std::vector<int>{3}));
    // A click off the buttons takes nothing.
    choice_fixture off(a_choice({"A", "B"}, 2));
    off.point(1, 1);
    off.f.tick();
    off.key("mouse:left");
    off.f.tick();
    EXPECT_TRUE(off.answers.empty());
}

TEST(scene3d_screen, a_menus_lines_are_chosen_by_the_keys_and_the_pointer) {
    choice_fixture c(a_choice({"FULL", "HALF", "STOP"}, 2), starspeed::games::ui::box_kind::menu);
    const auto& up = *c.f.shown->scene().choice();
    const auto look = c.f.shown->menu_look(up, c.f.ctx.font, c.f.ctx.colors);
    const auto third = look.bar_of(2);
    c.point(third.x + 3, third.y + 1);
    c.f.tick();
    c.key("mouse:left");
    c.f.tick();
    EXPECT_EQ(c.answers, (std::vector<int>{3}));
    choice_fixture keys(a_choice({"FULL", "HALF", "STOP"}, 2),
                        starspeed::games::ui::box_kind::menu);
    keys.key("key:up");
    keys.f.tick();
    keys.key("key:return");
    keys.f.tick();
    EXPECT_EQ(keys.answers, (std::vector<int>{1}));
}

TEST(scene3d_screen, words_wait_for_a_key_left_and_right_turn_their_pages_and_escape_skips) {
    const auto play = [](scene_options::skip_by skip) {
        auto c = std::make_unique<screen_fixture>();
        auto script = std::make_shared<asking>();
        script->options_.skip = skip;
        script->step = [](director& d, resumed_with back) {
            if (d.tick() == 0) {
                // (Many words in a small box: pages of them.)
                saying s = words_of(std::string(400, 'A') + " " + std::string(400, 'B'));
                s.look.h = 40;
                d.say(s);
                d.wait_key(-1, "words");
                return true;
            }
            return back.what == resumed_with::kind::nothing;
        };
        c->other = script;
        c->make();
        c->tick();
        return std::pair{std::move(c), script};
    };
    auto [f, script] = play(scene_options::skip_by::escape);
    for (const char* turn : {"key:right", "key:left", "key:right", "key:pagedown", "key:pageup",
                             "mouse:wheel_down", "mouse:wheel_up"}) {
        f->press(turn, true);
        f->press(turn, false);
        EXPECT_EQ(f->tick(), action::none) << turn;
        EXPECT_EQ(f->shown->scene().waiting().what, wait::kind::key) << turn << " goes on";
    }
    f->shown->draw(f->ctx);
    f->press("key:space", true);
    f->press("key:space", false);
    EXPECT_EQ(f->tick(), action::pop) << "a key goes on, and the story ends";
    ASSERT_EQ(script->given.size(), 2u);
    EXPECT_EQ(script->given[1].what, resumed_with::kind::flag);
    EXPECT_EQ(script->given[1].value, 1);
    EXPECT_EQ(script->ends, 1);
    // Escape is no key to go on with: it skips the scene, or, where nothing skips it, does nothing.
    auto [skipped, skipping] = play(scene_options::skip_by::escape);
    skipped->press("key:escape", true);
    EXPECT_EQ(skipped->tick(), action::pop);
    EXPECT_EQ(skipping->skips, 1);
    auto [kept, keeping] = play(scene_options::skip_by::none);
    kept->press("key:escape", true);
    kept->press("key:escape", false);
    EXPECT_EQ(kept->tick(), action::none);
    EXPECT_EQ(kept->shown->scene().waiting().what, wait::kind::key);
    // A click goes on.
    kept->press("mouse:left", true);
    kept->press("mouse:left", false);
    EXPECT_EQ(kept->tick(), action::pop);
    EXPECT_EQ(keeping->skips, 0);
}

TEST(scene3d_screen, with_answers_given_it_takes_them_in_order_and_presses_each_key_at_once) {
    screen_fixture f;
    auto script = std::make_shared<asking>();
    script->step = [](director& d, resumed_with back) {
        if (d.tick() == 0)
            d.wait_key(-1);
        else if (back.what == resumed_with::kind::flag)
            d.put_choice(a_choice({"A", "B", "C"}, 1), std::nullopt);
        else if (back.what == resumed_with::kind::number && back.value != 7)
            d.put_choice(a_choice({"A", "B"}, 2), std::nullopt);
        return d.tick() < 10;
    };
    f.other = script;
    f.more_assets = [](screen::assets& a) { a.answers = std::vector<int>{3, 9}; };
    f.make();
    for (int t = 0; t < 4; ++t)
        f.tick();
    ASSERT_GE(script->given.size(), 4u);
    EXPECT_EQ(script->given[1].what, resumed_with::kind::flag) << "the key pressed at once";
    EXPECT_EQ(script->given[2].value, 3);
    EXPECT_EQ(script->given[3].value, 2) << "an answer it has not: the default";
}

TEST(scene3d_screen, draws_the_words_and_the_answers_over_the_picture_where_their_boxes_are) {
    choice_fixture c(a_choice({"A", "B"}, 1));
    c.f.shown->scene().say(words_of("WORDS"));
    c.f.tick();
    c.f.shown->draw(c.f.ctx);
    const auto& up = *c.f.shown->scene().choice();
    const auto answers = c.f.shown->answers_placed(c.f.r, up, c.f.ctx.font, c.f.ctx.colors);
    const auto theme = starspeed::games::ui::theme_in({}, c.f.r.palette());
    const auto words = c.f.shown->words_look(*c.f.shown->scene().sayings(0).front(), c.f.ctx.font,
                                             c.f.ctx.colors);
    const auto at = [&](int x, int y) { return c.f.r.get_pixel({}, x, y); };
    EXPECT_EQ(at(answers.band(0).x + answers.band(0).w - 2, answers.band(0).y + 2),
              theme.find("focus")->second)
        << "the chosen button lit";
    EXPECT_EQ(at(answers.band(1).x + answers.band(1).w - 2, answers.band(1).y + 2),
              theme.find("button")->second);
    EXPECT_EQ(at(words.area.x + words.area.w - 2, words.area.y + words.area.h - 2),
              c.f.ctx.colors.panel);
    EXPECT_LT(answers.area.y + answers.area.h, words.area.y) << "the answers over the words";
    EXPECT_GE(answers.area.y, 0);
    EXPECT_LT(answers.area.w, words.area.w / 2) << "short answers do not take the picture's width";
}

TEST(scene3d_screen, a_scene_in_a_space_of_its_own_lays_its_boxes_out_with_the_fonts_measures) {
    for (const auto space : {starspeed::core::layout_space{640, 400}, starspeed::core::layout_space{160, 100}}) {
        screen_fixture f;
        f.more_assets = [space](screen::assets& a) { a.space = space; };
        f.make();
        const auto& font = f.ctx.font;
        const auto& colours = f.ctx.colors;
        // The words box as the game lays it out: its lines are the font's, as many as it is
        // tall for (a speaker's name and three).
        saying said = words_of("WORDS");
        said.speaker = "A";
        const auto words = f.shown->words_look(said, font, colours);
        EXPECT_GE(words.row, font.rows_in_units());
        EXPECT_EQ((words.area.h - 2 * words.pad - words.row) / words.row, 3) << space.width;
        EXPECT_LE(words.area.y + words.area.h, 200);
        // A box the scene places in its own space is where that is in the picture, its padding
        // as long in the picture as in the space.
        said.look.y = space.height / 2;
        said.look.h = space.height / 4;
        said.look.padding = space.height / 50;
        const auto placed = f.shown->words_look(said, font, colours);
        EXPECT_EQ(placed.area.y, 100);
        EXPECT_EQ(placed.area.h, 50);
        EXPECT_EQ(placed.pad, 4);
        EXPECT_EQ(placed.row, words.row) << "the font's measure, whatever the space";
        // The answers' buttons hold their words, placed or not.
        auto up = a_choice({"A", "B", "C"}, 1);
        auto buttons = f.shown->answers_look(up, font, colours);
        EXPECT_GE(buttons.button_h, buttons.text + 2);
        ASSERT_TRUE(buttons.foot);
        EXPECT_LT(*buttons.foot, words.area.y);
        up.look.kind = starspeed::games::ui::box_kind::answers;
        up.look.y = space.height / 10;
        up.look.button_h = space.height / 10;
        up.look.step = space.height / 8;
        buttons = f.shown->answers_look(up, font, colours);
        EXPECT_EQ(buttons.y, 20);
        EXPECT_EQ(buttons.button_h, 20);
        EXPECT_EQ(buttons.step, space.height / 8 * 200 / space.height);
        EXPECT_GE(buttons.button_h, buttons.text + 2);
    }
}

TEST(scene3d_screen, a_choice_with_a_corner_and_no_width_stays_in_the_picture) {
    const std::string longest(200, 'M');
    for (const auto kind :
         {starspeed::games::ui::box_kind::answers, starspeed::games::ui::box_kind::menu}) {
        auto asked = a_choice({longest, "B"}, 1);
        asked.look.x = 240;
        choice_fixture c(asked, kind);
        const auto& up = *c.f.shown->scene().choice();
        if (kind == starspeed::games::ui::box_kind::menu) {
            const auto look = c.f.shown->menu_look(up, c.f.ctx.font, c.f.ctx.colors);
            EXPECT_EQ(look.x, 240);
            EXPECT_LT(look.x + look.width, 320);
            continue;
        }
        const auto at = c.f.shown->answers_placed(c.f.r, up, c.f.ctx.font, c.f.ctx.colors);
        EXPECT_EQ(at.area.x, 240);
        EXPECT_LT(at.area.x + at.area.w, 320);
        EXPECT_GT(at.band(0).h, at.band(1).h) << "the long one goes on in more lines";
    }
}

TEST(scene3d_screen, a_menu_of_any_number_of_answers_shows_the_chosen_one_and_scrolls_to_every_other) {
    // (17 fit over the words in 320 by 200 with this font, as they are: 40 and 4000 do not.)
    for (const int count : {17, 40, 4000}) {
        std::vector<std::string> answers;
        for (int i = 0; i < count; ++i)
            answers.push_back("ANSWER " + std::to_string(i + 1));
        choice_fixture c(a_choice(answers, 1), starspeed::games::ui::box_kind::menu);
        const auto& up = *c.f.shown->scene().choice();
        const auto first = c.f.shown->menu_look(up, c.f.ctx.font, c.f.ctx.colors);
        EXPECT_GE(first.y, 0) << "the default, the first, in the picture";
        // Down to the last: the lines scroll, every one of them is shown in its turn.
        const int downs = count < 100 ? count - 1 : 30;
        for (int i = 0; i < downs; ++i) {
            c.key("key:down");
            c.f.tick();
            const auto look = c.f.shown->menu_look(up, c.f.ctx.font, c.f.ctx.colors);
            EXPECT_GE(look.y, 0);
            EXPECT_EQ(look.y, first.y) << "the box stays where it is";
        }
        c.f.shown->draw(c.f.ctx);
        // A click on the top line shown takes the answer shown there.
        const auto look = c.f.shown->menu_look(up, c.f.ctx.font, c.f.ctx.colors);
        const auto top = look.bar_of(0);
        c.point(top.x + 3, top.y + 1);
        c.f.tick();
        c.key("mouse:left");
        c.f.tick();
        ASSERT_EQ(c.answers.size(), 1u);
        if (count == 17)
            EXPECT_EQ(c.answers[0], 1) << "all shown: the top line is the first";
        else
            EXPECT_GT(c.answers[0], 1) << "a line scrolled to";
        EXPECT_LE(c.answers[0], downs + 1);
        // (The window ends at the chosen line: its top is as many lines above it as are shown.)
        const int shown = (downs + 1) - c.answers[0] + 1;
        EXPECT_LE(look.y + shown * look.step, 200);
    }
}

TEST(scene3d_screen, left_and_right_turn_the_pages_of_words_and_neither_skip_nor_go_on) {
    const auto many = std::string(400, 'A') + " " + std::string(400, 'B');
    // Under skip = "any", with words of many pages up.
    {
        screen_fixture f;
        f.script->options_.skip = scene_options::skip_by::any;
        f.script->each = [&](director& d) {
            if (d.tick() == 0) {
                saying s = words_of(many);
                s.look.h = 40;
                d.say(s);
            }
            return true;
        };
        f.make();
        f.tick();
        for (const char* turn : {"key:right", "key:left", "key:pagedown", "mouse:wheel_down"}) {
            f.press(turn, true);
            f.press(turn, false);
            EXPECT_EQ(f.tick(), action::none) << turn << " skips nothing";
        }
        EXPECT_EQ(f.script->skips, 0);
        f.press("key:space", true);
        EXPECT_EQ(f.tick(), action::pop) << "any other key skips";
        EXPECT_EQ(f.script->skips, 1);
    }
    // A key wait of no words, with words of many pages up: Right turns their page, and the wait
    // goes on waiting.
    screen_fixture f;
    auto script = std::make_shared<asking>();
    script->step = [&](director& d, resumed_with back) {
        if (d.tick() == 0) {
            saying s = words_of(many);
            s.look.h = 40;
            d.say(s);
            d.wait_key(-1);
            return true;
        }
        return back.what == resumed_with::kind::nothing;
    };
    f.other = script;
    f.make();
    f.tick();
    f.press("key:right", true);
    f.press("key:right", false);
    EXPECT_EQ(f.tick(), action::none);
    EXPECT_EQ(f.shown->scene().waiting().what, wait::kind::key);
    f.press("key:return", true);
    f.press("key:return", false);
    EXPECT_EQ(f.tick(), action::pop);
}

TEST(scene3d_screen, a_blow_on_a_body_looked_out_of_marks_its_window_and_a_shake_moves_its_view) {
    screen_fixture f;
    auto effects = std::make_shared<starspeed::games::combat::fight_effects>();
    effects->given = true;
    auto& v = effects->viewport;
    v.cabin_box = 0, v.damage_per_mark = 10, v.most_marks = 4, v.life_frames = 50;
    v.fade_frames = 10;
    v.scorch_colour = 3, v.crack_colour = 4;
    starspeed::games::combat::hit_look look;
    look.colours = {5};
    look.life = 6, look.size = 40, look.sparks = 2, look.reach = 100;
    effects->taken[0][0] = look;
    effects->dealt[0][0] = look;
    f.more_setup = [&](director_setup& s) { s.effects = effects; };
    int tug = -1, raider = -1;
    f.script->each = [&](director& d) {
        if (d.tick() == 0) {
            tug = *d.bodies().add(body("tug", "player"), any_model(), 0);
            auto far = body("raider");
            far.at = {0, 2000, 0};
            raider = *d.bodies().add(far, any_model(), 0);
            cockpit_record c;
            c.of = "tug";
            c.layout = cockpit_record::layout_kind::none;
            d.view_cockpit(*d.add_cockpit(c));
        }
        if (d.tick() == 5) {
            hit_order blow;
            blow.body = tug;
            blow.from = fine_place({0, 2000, 0});
            blow.damage = 25;
            d.hit(blow);
            blow.body = raider;
            d.hit(blow);
            d.shake(256, 40);
        }
        return true;
    };
    f.make();
    for (int t = 0; t < 5; ++t)
        f.tick();
    EXPECT_TRUE(f.shown->blows().marks().empty());
    EXPECT_EQ(f.shown->cockpit_shake(), (std::pair<int, int>{0, 0}));
    f.tick();
    // Two marks for 25 of damage at 10 a mark, on the tug's glass; the flash and sparks of both.
    EXPECT_EQ(f.shown->blows().marks().size(), 2u);
    EXPECT_EQ(f.shown->marked(), tug);
    EXPECT_EQ(f.shown->blows().items().size(), 2u);
    // The view out of the cockpit moves by the fights' pattern, as much as the shake is now (24
    // pixels at 256, the fights' own when the pack gives none).
    f.tick();
    EXPECT_EQ(f.shown->cockpit_shake(), starspeed::games::screens::cockpit_compositor::shake_offset(
                                            0, 256 * 39 / 40 * 24 / 256, 1, 1));
    EXPECT_NE(f.shown->cockpit_shake(), (std::pair<int, int>{0, 0}));
    f.shown->draw(f.ctx);
    for (int t = 0; t < 45; ++t)
        f.tick();
    EXPECT_EQ(f.shown->cockpit_shake(), (std::pair<int, int>{0, 0}));
    // The flashes have had their life; the marks stay theirs.
    EXPECT_TRUE(f.shown->blows().items().empty());
    EXPECT_EQ(f.shown->blows().marks().size(), 2u);
    f.shown->draw(f.ctx);
    // Switched off by the player, the blows are not shown.
    screen_fixture off;
    off.more_setup = f.more_setup;
    off.more_assets = [](screen::assets& a) { a.effects.blows_on = std::make_shared<bool>(false); };
    off.script->each = f.script->each;
    off.make();
    for (int t = 0; t < 7; ++t)
        off.tick();
    EXPECT_TRUE(off.shown->blows().items().empty());
    EXPECT_TRUE(off.shown->blows().marks().empty());
}

TEST(scene3d_screen, a_bodys_blows_and_glass_marks_do_not_pass_to_what_takes_its_slot_after_it) {
    screen_fixture f;
    auto effects = std::make_shared<starspeed::games::combat::fight_effects>();
    effects->given = true;
    auto& v = effects->viewport;
    v.cabin_box = 0, v.damage_per_mark = 10, v.most_marks = 4, v.life_frames = 50;
    v.fade_frames = 10;
    starspeed::games::combat::hit_look look;
    look.colours = {5};
    look.life = 20, look.size = 40, look.sparks = 2, look.reach = 100;
    effects->taken[0][0] = look;
    effects->dealt[0][0] = look;
    f.more_setup = [&](director_setup& s) { s.effects = effects; };
    int raider = -1, again = -1;
    f.script->each = [&](director& d) {
        if (d.tick() == 0) {
            (void)d.bodies().add(body("tug", "player"), any_model(), 0);
            raider = *d.bodies().add(body("raider"), any_model(), 0);
            cockpit_record c;
            c.of = "tug";
            c.layout = cockpit_record::layout_kind::none;
            (void)d.add_cockpit(c);
            hit_order blow;
            blow.body = 0;
            blow.damage = 20;
            d.hit(blow);
            blow.body = raider;
            d.hit(blow);
        }
        if (d.tick() == 2) {
            d.bodies().remove(0);
            d.bodies().remove(raider);
            auto other = body("other", "player");
            other.at = {9000, 0, 0};
            (void)d.bodies().add(other, any_model(), 2);
            auto far = body("far");
            far.at = {0, 9000, 0};
            again = *d.bodies().add(far, any_model(), 2);
        }
        return true;
    };
    f.make();
    f.tick();
    ASSERT_EQ(f.shown->marked(), 0);
    EXPECT_EQ(f.shown->blows().marks().size(), 2u);
    ASSERT_EQ(f.shown->blows().items().size(), 2u);
    f.tick();
    f.tick();
    ASSERT_EQ(again, raider) << "the slot is taken again";
    EXPECT_EQ(f.shown->marked(), -1);
    EXPECT_TRUE(f.shown->blows().marks().empty()) << "the glass went with its body";
    ASSERT_EQ(f.shown->blows().items().size(), 2u);
    for (const auto& it : f.shown->blows().items()) {
        EXPECT_EQ(it.victim, -1);
        EXPECT_LT(std::abs(it.where[0]) + std::abs(it.where[1]), 1000 * 256)
            << "left where it was, not taken to what came after";
    }
}

// ---- the drive
// ------------------------------------------------------------------------------------

TEST(scene3d_drive, a_rush_ramps_from_where_it_is_exactly_at_both_ends_and_never_goes_back) {
    scene_fixture f;
    auto& d = f.d;
    EXPECT_EQ(d.drive_level(0), 0) << "the stars are still until the script says";
    d.drive(100);
    EXPECT_EQ(d.drive_level(0), 100) << "at once";
    for (int t = 0; t < 5; ++t)
        d.advance();
    for (const auto how : {ease::linear, ease::in, ease::out, ease::in_out}) {
        d.drive(100);
        d.drive(0, 70, how);
        EXPECT_EQ(d.drive_level(5), 100);
        EXPECT_EQ(d.drive_level(75), 0);
        EXPECT_EQ(d.drive_level(500), 0);
        for (std::int64_t t = 5; t < 75; ++t)
            EXPECT_LE(d.drive_level(t + 1), d.drive_level(t)) << t;
        d.drive(0);
        d.drive(100, 70, how);
        EXPECT_EQ(d.drive_level(5), 0);
        EXPECT_EQ(d.drive_level(75), 100);
        for (std::int64_t t = 5; t < 75; ++t)
            EXPECT_GE(d.drive_level(t + 1), d.drive_level(t)) << t;
    }
    // A ramp begun during another goes on from where the rush is then.
    d.drive(100);
    d.drive(0, 70);
    for (int t = 0; t < 35; ++t)
        d.advance();
    EXPECT_EQ(d.drive_level(d.tick()), 50);
    d.drive(80, 10);
    EXPECT_EQ(d.drive_level(d.tick()), 50);
    EXPECT_EQ(d.drive_level(d.tick() + 5), 65);
    EXPECT_EQ(d.drive_level(d.tick() + 10), 80);
}

TEST(scene3d_drive, goes_along_a_body_while_it_is_there_and_along_nothing_after_it) {
    scene_fixture f;
    auto& d = f.d;
    const int tug = *d.bodies().add(body("tug", "player"), any_model(), 0);
    const int raider = *d.bodies().add(body("raider"), any_model(), 0);
    EXPECT_EQ(d.drive_along(), -1);
    d.drive_along(raider);
    EXPECT_EQ(d.drive_along(), raider);
    d.drive_along(-1);
    EXPECT_EQ(d.drive_along(), -1);
    d.drive_along(raider);
    d.bodies().remove(raider);
    EXPECT_EQ(d.drive_along(), -1) << "gone";
    const int other = *d.bodies().add(body("other"), any_model(), 0);
    EXPECT_EQ(other, raider);
    EXPECT_EQ(d.drive_along(), -1) << "what takes its slot is not what it went along";
    d.drive_along(tug);
    EXPECT_EQ(d.drive_along(), tug);
}

/// A layout with a sky of stars that streak in the drive from the way the ship goes, as the pack
/// games' cockpits have it, and no dust.
starspeed::games::screens::cockpit_layout drive_layout() {
    auto l = starspeed::games::screens::original_cockpit_layout();
    l.sky.stars = 600;
    l.sky.seed = 7;
    l.sky.stretch = 45;
    l.sky.streak_from_motion = true;
    l.streak_sublight = 0;
    l.streak_light = 100;
    return l;
}

/// The picture a screen draws now.
std::vector<std::uint8_t> picture_of(screen_fixture& f) {
    f.shown->draw(f.ctx);
    const auto pixels = f.r.pixels({});
    return {pixels.begin(), pixels.end()};
}

/// A scene out of the tug's cockpit, the view alone, the tug going ahead; with the rush at
/// `rush` from tick 1 where it is given.
void drive_cockpit_scene(screen_fixture& f, std::optional<int> rush) {
    f.more_assets = [](screen::assets& a) { a.layout = drive_layout(); };
    f.script->each = [rush](director& d) {
        if (d.tick() == 0) {
            const int tug = *d.bodies().add(body("tug", "player"), any_model(), 0);
            d.bodies().velocity(tug, fine_place({0, 2400, 0}), 0);
            cockpit_record c;
            c.of = "tug";
            c.layout = cockpit_record::layout_kind::none;
            c.fov = 60;
            d.view_cockpit(*d.add_cockpit(c));
        }
        if (d.tick() == 1 && rush)
            d.drive(*rush);
        return true;
    };
    f.make();
    for (int t = 0; t < 6; ++t)
        f.tick();
}

TEST(scene3d_drive, no_rush_is_the_sky_of_a_scene_with_no_drive) {
    screen_fixture still, none;
    drive_cockpit_scene(still, 0);
    drive_cockpit_scene(none, std::nullopt);
    EXPECT_EQ(picture_of(still), picture_of(none));
}

TEST(scene3d_drive, the_full_rush_out_of_a_cockpit_is_the_sky_a_fight_draws_in_the_drive) {
    namespace ss = starspeed::games::screens;
    screen_fixture f;
    drive_cockpit_scene(f, 100);
    const auto ours = picture_of(f);
    // The cockpit of a fight in the drive, its ship going ahead as the tug goes: its sky drawn by
    // the same painter at the layout's streak for the drive at full speed (the stars stream from
    // the ship's real velocity).
    auto& fight = f.shown->scene().bodies().fight();
    auto& ship = fight.world_ref().bodies[0];
    const auto kept = ship.speed;
    ship.speed = 190;
    const auto layout = drive_layout();
    ss::cockpit_compositor compositor(layout, true);
    const auto painter = starspeed::games::present::make_painter(nullptr, f.rig.trig);
    ss::wide_view_painter view(*painter, compositor);
    ss::wide_view_assets assets;
    assets.layout = &layout;
    view.set_assets(assets);
    starspeed::games::flight::sky sky;
    sky.scatter({layout.sky.stars, layout.sky.seed, layout.sky.bright, layout.sky.band, 5});
    const std::array<std::uint8_t, 5> greys{248, 249, 250, 251, 255};
    ss::wide_sky_layers layers;
    layers.sky = &sky;
    layers.sky_colours = greys;
    layers.streak_percent = layout.streak_light;
    compositor.clear();
    view.draw_sky(fight, 0, layers, 0, 0, 320, 200, ss::cinematic_focal(60, 320));
    starspeed::render::indexed_renderer theirs{starspeed::core::layout_space{320, 200}};
    compositor.show(theirs);
    ship.speed = kept;
    const auto pixels = theirs.pixels({});
    EXPECT_EQ(ours, std::vector<std::uint8_t>(pixels.begin(), pixels.end()));
    // (And it is the rush: not the still sky.)
    screen_fixture still;
    drive_cockpit_scene(still, 0);
    EXPECT_NE(ours, picture_of(still));
}

TEST(scene3d_drive, the_rush_streams_from_the_body_it_goes_along_and_the_dust_goes_the_faster) {
    // From a camera of the world looking across the way the tug goes, the stars stream from the
    // tug's way, not from the middle of the view.
    const auto across = [](std::optional<bool> along) {
        screen_fixture f;
        f.more_assets = [](screen::assets& a) { a.layout = drive_layout(); };
        f.script->each = [along](director& d) {
            if (d.tick() == 0) {
                const int tug = *d.bodies().add(body("tug", "player"), any_model(), 0);
                d.bodies().velocity(tug, fine_place({2400, 0, 0}), 0);
                camera_record c;
                c.id = "side";
                c.view.at.y = -5000;
                c.view.fov = 60;
                d.view(*d.add_camera(c));
                d.drive(100);
                if (along)
                    d.drive_along(*along ? tug : -1);
            }
            return true;
        };
        f.make();
        for (int t = 0; t < 4; ++t)
            f.tick();
        return picture_of(f);
    };
    const auto along_tug = across(true), along_none = across(false), left_out = across({});
    EXPECT_NE(along_tug, along_none);
    EXPECT_EQ(along_none, left_out) << "with no body, the way the view looks";
    // The dust goes by at the layout's pace for the drive, in step with the rush: a picture of
    // the dust moved at four times the eye's way differs from one moved at it.
    const auto dust = [](int rush) {
        screen_fixture f;
        f.more_assets = [](screen::assets& a) {
            a.layout = drive_layout();
            a.layout.sky.stars = 0;
            a.layout.dust.count = 200;
            a.layout.dust.drive_speed = 400;
        };
        f.script->each = [rush](director& d) {
            if (d.tick() == 0) {
                const int tug = *d.bodies().add(body("tug", "player"), any_model(), 0);
                d.bodies().velocity(tug, fine_place({0, 700, 0}), 0);
                cockpit_record c;
                c.of = "tug";
                c.layout = cockpit_record::layout_kind::none;
                d.view_cockpit(*d.add_cockpit(c));
                d.set_sky(false, true);
                d.drive(rush);
            }
            return true;
        };
        f.make();
        for (int t = 0; t < 8; ++t)
            f.tick();
        return picture_of(f);
    };
    EXPECT_NE(dust(100), dust(0));
}
