// The cinematic views of a game's fights, read from a pack's `layouts/cinematic.json`: the record
// a file gives, every refusal and warning, the schema and the docs page against the reader.
#include "games/common/screens/cinematic_layout.h"
#include "games/wide/supply/cinematic_layout_json.h"

#include <algorithm>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using nlohmann::json;
using screens::cinematic_layout;

namespace {

const std::string source_dir = STARSPEED_SOURCE_DIR;
const std::string file = "layouts/cinematic.json";

std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

core::result<cinematic_layout> read(const std::string& text) {
    return supply::read_cinematic_layout(text, file);
}

/// A file that gives every key the reader knows (the free camera's, a glow, a view of each motion
/// and the automatic shots).
const char* const everything = R"({
  "muzzle": [-200, 520, -40],
  "glow": [{"at": [-120, -540, -60], "radius": 40, "colour": 87, "throttle": false}],
  "burn_glow": {"strength": 55, "reach": 80, "most": 14, "each": "lamp"},
  "free": {"allowed": true, "photo_mode": true, "speed": 480, "max_distance": 30000, "solid": false},
  "banner": {"show": false, "seconds": 7, "colour": 14, "outline": 3, "font": "small",
             "margin": 9},
  "hud": {"port_readout": {"x": 1, "y": 2}},
  "views": [
    {"id": "bow", "label": "BOW SHOT", "at": [720, 1104, 360], "look_at": [0, 96, 24], "frame": "ship", "roll": -10,
     "fov": 50, "for": "ship", "mode": "steer", "shake": 60, "cycle": true, "avoid_hulls": false,
     "motion": {"kind": "fixed"}},
    {"id": "stern", "at": [-624, -1200, -312], "motion": {"kind": "orbit", "degrees_per_second": -2,
     "axis": "ahead"}},
    {"id": "slide", "at": [100, 200, 300], "motion": {"kind": "drift", "to": [-100, 200, 300],
     "seconds": 6, "then": "loop"}},
    {"id": "chase", "at": [0, -1920, 432], "mode": "look", "motion": {"kind": "chase",
     "place_lag": 70, "turn_lag": 20}},
    {"id": "pass", "at": [0, 0, 0], "look_at": [1, 0, 0], "motion": {"kind": "flyby", "ahead": 5000,
     "side": -300, "up": 100, "replace_beyond": 9000}},
    {"id": "dock", "at": [768, -864, 528], "frame": "ship_and_target", "for": "both", "cycle": false,
     "auto": [{"on": "dock_approach", "seconds": 0}, {"on": "docked", "seconds": 0},
              {"on": "launch"}, {"on": "recall_home", "seconds": 60}, {"on": "arrive", "seconds": 1},
              {"on": "destroyed", "seconds": 5}]},
    {"id": "hornet", "for": "craft", "at": [0, -300, 90], "mode": "player"}
  ]
})";

/// The refusal a file draws, or "" if it is read.
std::string refusal(const std::string& text) {
    const auto read_it = read(text);
    return read_it ? std::string() : read_it.error().message;
}

} // namespace

// ------------------------------------------------------------------------------------ reading

TEST(cinematic_layout,
     the_smallest_file_is_a_view_with_a_name_and_a_place_and_the_rest_is_default) {
    const auto got = read(R"({"views": [{"id": "bow", "at": [720, 1104, 360]}]})");
    ASSERT_TRUE(got) << got.error().message;
    ASSERT_EQ(got->views.size(), 1u);
    const auto& v = got->views[0];
    EXPECT_EQ(v.id, "bow");
    EXPECT_EQ(v.at, (screens::cinematic_point{720, 1104, 360}));
    EXPECT_EQ(v.look_at, (screens::cinematic_point{0, 0, 0}));
    EXPECT_EQ(v.frame, screens::cinematic_frame::ship);
    EXPECT_EQ(v.roll, 0);
    EXPECT_EQ(v.fov, 60);
    EXPECT_EQ(v.for_, screens::cinematic_for::ship);
    EXPECT_EQ(v.mode, screens::cinematic_mode::player);
    EXPECT_EQ(v.motion, screens::cinematic_motion{});
    EXPECT_EQ(v.motion.kind, screens::cinematic_motion_kind::fixed);
    EXPECT_EQ(v.shake, 100);
    EXPECT_TRUE(v.cycle);
    EXPECT_TRUE(v.autos.empty());
    EXPECT_TRUE(v.avoid_hulls);
    EXPECT_FALSE(got->muzzle);
    EXPECT_TRUE(got->glows.empty());
    EXPECT_FALSE(got->free);
    // The name shown when the view comes up is its id in capitals; the banner is on, for 5
    // seconds, in the program's own colours and the body font.
    EXPECT_EQ(v.label, "");
    EXPECT_EQ(v.shown_label(), "BOW");
    EXPECT_EQ(got->banner, screens::cinematic_banner{});
    EXPECT_TRUE(got->banner.show);
    EXPECT_EQ(got->banner.seconds, 5);
    EXPECT_EQ(got->banner.colour, -1);
    EXPECT_EQ(got->banner.shadow, -1);
    EXPECT_EQ(got->banner.outline, -1);
    EXPECT_EQ(got->banner.font, screens::cinematic_banner_font::body);
}

TEST(cinematic_layout, a_views_shown_label_is_its_label_or_its_id_in_capitals_with_spaces) {
    const auto got = read(R"({"views": [
        {"id": "craft_chase", "at": [0, -500, 90]},
        {"id": "bow2", "at": [0, -500, 90], "label": "Bow, from ahead"},
        {"id": "a_b_c", "at": [0, -500, 90], "label": "X"}]})");
    ASSERT_TRUE(got) << got.error().message;
    EXPECT_EQ(got->views[0].label, "");
    EXPECT_EQ(got->views[0].shown_label(), "CRAFT CHASE");
    EXPECT_EQ(got->views[1].label, "Bow, from ahead"); // (kept as it was given)
    EXPECT_EQ(got->views[1].shown_label(), "Bow, from ahead");
    EXPECT_EQ(got->views[2].shown_label(), "X");
}

TEST(cinematic_layout, a_label_is_from_one_to_twenty_printable_characters_with_no_space_at_the_ends) {
    const auto with = [](const std::string& label) {
        return R"({"views": [{"id": "a", "at": [0, 0, 0], "label": )" + label + "}]}";
    };
    const std::string why =
        "views[0]: 'label' must be from 1 to 20 printable ASCII characters, with no space at "
        "either end";
    EXPECT_EQ(refusal(with(R"("12345678901234567890")")), ""); // 20
    EXPECT_EQ(refusal(with(R"("A B")")), "");
    EXPECT_NE(refusal(with(R"("123456789012345678901")")).find(why), std::string::npos);
    EXPECT_NE(refusal(with(R"("")")).find(why), std::string::npos);
    EXPECT_NE(refusal(with(R"(" BOW")")).find(why), std::string::npos);
    EXPECT_NE(refusal(with(R"("BOW ")")).find(why), std::string::npos);
    EXPECT_NE(refusal(with(R"("BOW\tSHOT")")).find(why), std::string::npos); // a tab
    EXPECT_NE(refusal(with(R"("BOW\n")")).find(why), std::string::npos);
    EXPECT_NE(refusal(with(R"("B\u00d6W")")).find(why), std::string::npos); // not ASCII
    EXPECT_NE(refusal(with("3")).find(why), std::string::npos);
    EXPECT_NE(refusal(with("null")).find(why), std::string::npos);
    EXPECT_NE(refusal(with(R"(["BOW"])")).find(why), std::string::npos);
}

TEST(cinematic_layout, the_banner_is_read_and_each_part_of_it_checked) {
    const auto with = [](const std::string& banner) {
        return R"({"banner": )" + banner + R"(, "views": [{"id": "a", "at": [0, 0, 0]}]})";
    };
    const auto got = read(with(R"({"seconds": 3, "colour": 200, "shadow": 17, "margin": 0})"));
    ASSERT_TRUE(got) << got.error().message;
    EXPECT_TRUE(got->banner.show);
    EXPECT_EQ(got->banner.seconds, 3);
    EXPECT_EQ(got->banner.colour, 200);
    EXPECT_EQ(got->banner.shadow, 17);
    EXPECT_EQ(got->banner.outline, -1);
    EXPECT_EQ(got->banner.margin, 0);
    EXPECT_EQ(refusal(with("{}")), "");
    EXPECT_EQ(refusal(with(R"({"seconds": 1})")), "");
    EXPECT_EQ(refusal(with(R"({"seconds": 60, "margin": 64})")), "");
    for (const std::string bad :
         {R"({"seconds": 0})", R"({"seconds": 61})", R"({"seconds": 1.5})", R"({"colour": 256})",
          R"({"colour": -1})", R"({"shadow": 256})", R"({"outline": -1})", R"({"margin": 65})",
          R"({"margin": -1})", R"({"show": "yes"})", R"({"font": "big"})", R"({"font": 1})",
          R"({"size": 2})", "3", "[]"}) {
        const auto why = refusal(with(bad));
        EXPECT_NE(why.find("layouts/cinematic.json"), std::string::npos) << bad;
        EXPECT_NE(why.find("banner"), std::string::npos) << bad << ": " << why;
    }
    EXPECT_NE(refusal(with(R"({"shadow": 1, "outline": 2})"))
                  .find("banner: give 'shadow' or 'outline', not both"),
              std::string::npos);
    EXPECT_NE(refusal(with(R"({"font": "big"})"))
                  .find("banner: 'font' must be one of body or small"),
              std::string::npos);
    EXPECT_NE(refusal(with(R"({"seconds": 0})"))
                  .find("banner: 'seconds' must be a whole number from 1 to 60"),
              std::string::npos);
}

TEST(cinematic_layout, a_file_with_every_key_is_kept_as_it_was_given) {
    const auto got = read(everything);
    ASSERT_TRUE(got) << got.error().message;
    using namespace screens;
    ASSERT_TRUE(got->muzzle);
    EXPECT_EQ(*got->muzzle, (cinematic_point{-200, 520, -40}));
    ASSERT_EQ(got->glows.size(), 1u);
    EXPECT_EQ(got->glows[0], (cinematic_glow{{-120, -540, -60}, 40, 87, false}));
    EXPECT_EQ(got->burn_glow, (cinematic_burn_glow{{55, 80, 14}, true}));
    ASSERT_TRUE(got->free);
    EXPECT_EQ(*got->free, (cinematic_free{true, true, 480, 30000, false}));
    ASSERT_EQ(got->views.size(), 7u);
    EXPECT_EQ(got->banner, (cinematic_banner{false, 7, 14, -1, 3, cinematic_banner_font::small, 9}));

    const auto& bow = got->views[0];
    EXPECT_EQ(bow.label, "BOW SHOT");
    EXPECT_EQ(bow.shown_label(), "BOW SHOT");
    EXPECT_EQ(bow.at, (cinematic_point{720, 1104, 360}));
    EXPECT_EQ(bow.look_at, (cinematic_point{0, 96, 24}));
    EXPECT_EQ(bow.roll, -10);
    EXPECT_EQ(bow.fov, 50);
    EXPECT_EQ(bow.mode, cinematic_mode::steer);
    EXPECT_EQ(bow.shake, 60);
    EXPECT_FALSE(bow.avoid_hulls);

    const auto& orbit = got->views[1].motion;
    EXPECT_EQ(orbit.kind, cinematic_motion_kind::orbit);
    EXPECT_EQ(orbit.degrees_per_second, -2);
    EXPECT_EQ(orbit.axis, cinematic_orbit_axis::ahead);

    const auto& drift = got->views[2].motion;
    EXPECT_EQ(drift.kind, cinematic_motion_kind::drift);
    EXPECT_EQ(drift.to, (cinematic_point{-100, 200, 300}));
    EXPECT_EQ(drift.seconds, 6);
    EXPECT_EQ(drift.then, cinematic_drift_end::loop);

    const auto& chase = got->views[3];
    EXPECT_EQ(chase.mode, cinematic_mode::look);
    EXPECT_EQ(chase.motion.kind, cinematic_motion_kind::chase);
    EXPECT_EQ(chase.motion.place_lag, 70);
    EXPECT_EQ(chase.motion.turn_lag, 20);

    const auto& pass = got->views[4].motion;
    EXPECT_EQ(pass.kind, cinematic_motion_kind::flyby);
    EXPECT_EQ(pass.ahead, 5000);
    EXPECT_EQ(pass.side, -300);
    EXPECT_EQ(pass.up, 100);
    EXPECT_EQ(pass.replace_beyond, 9000);

    const auto& dock = got->views[5];
    EXPECT_EQ(dock.frame, cinematic_frame::ship_and_target);
    EXPECT_EQ(dock.for_, cinematic_for::both);
    EXPECT_FALSE(dock.cycle);
    ASSERT_EQ(dock.autos.size(), 6u);
    EXPECT_EQ(dock.autos[0], (cinematic_trigger{cinematic_event::dock_approach, 0}));
    EXPECT_EQ(dock.autos[1], (cinematic_trigger{cinematic_event::docked, 0}));
    EXPECT_EQ(dock.autos[2], (cinematic_trigger{cinematic_event::launch, 4})); // (4: left out)
    EXPECT_EQ(dock.autos[3], (cinematic_trigger{cinematic_event::recall_home, 60}));
    EXPECT_EQ(dock.autos[4], (cinematic_trigger{cinematic_event::arrive, 1}));
    EXPECT_EQ(dock.autos[5], (cinematic_trigger{cinematic_event::destroyed, 5}));

    EXPECT_EQ(got->views[6].for_, cinematic_for::craft);
    EXPECT_EQ(got->find("pass"), &got->views[4]);
    EXPECT_EQ(got->find("nothing"), nullptr);
}

TEST(cinematic_layout, the_burns_glow_is_as_it_always_was_unless_the_file_says) {
    const auto plain = read(R"({"views": [{"id": "a", "at": [0, 0, 0]}]})");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_EQ(plain->burn_glow, screens::cinematic_burn_glow{});
    EXPECT_EQ(plain->burn_glow.look, render::glow_look{});
    EXPECT_FALSE(plain->burn_glow.each_lamp);
    const auto some =
        read(R"({"burn_glow": {"reach": 50}, "views": [{"id": "a", "at": [0, 0, 0]}]})");
    ASSERT_TRUE(some) << some.error().message;
    EXPECT_EQ(some->burn_glow, (screens::cinematic_burn_glow{{100, 50, 0}, false}));
    EXPECT_NE(refusal(R"({"burn_glow": {"each": "part"}, "views": [{"id": "a", "at": [0, 0, 0]}]})")
                  .find("burn_glow: 'each' must be one of"),
              std::string::npos);
    EXPECT_NE(refusal(R"({"burn_glow": {"size": 3}, "views": [{"id": "a", "at": [0, 0, 0]}]})")
                  .find("burn_glow: there is nothing called 'size'"),
              std::string::npos);
    EXPECT_NE(refusal(R"({"burn_glow": [], "views": [{"id": "a", "at": [0, 0, 0]}]})"), "");
}

TEST(cinematic_layout, the_views_keep_the_order_of_the_file_and_two_reads_are_equal) {
    const auto a = read(everything), b = read(everything);
    ASSERT_TRUE(a && b);
    EXPECT_EQ(*a, *b);
    std::vector<std::string> ids;
    for (const auto& v : a->views)
        ids.push_back(v.id);
    EXPECT_EQ(ids, (std::vector<std::string>{"bow", "stern", "slide", "chase", "pass", "dock",
                                             "hornet"}));
}

TEST(cinematic_layout, a_free_camera_alone_is_a_file) {
    const auto got = read(R"({"free": {"allowed": true}})");
    ASSERT_TRUE(got) << got.error().message;
    EXPECT_TRUE(got->views.empty());
    EXPECT_EQ(got->free->speed, 240);
    EXPECT_EQ(got->free->max_distance, 48000);
    EXPECT_TRUE(got->free->solid);
    EXPECT_FALSE(got->free->photo_mode);
}

TEST(cinematic_layout, angles_are_typed_in_degrees_and_turn_into_the_65536_turn) {
    EXPECT_EQ(screens::cinematic_turn_units(0), 0);
    EXPECT_EQ(screens::cinematic_turn_units(90), 16384);
    EXPECT_EQ(screens::cinematic_turn_units(180), 32768);
    EXPECT_EQ(screens::cinematic_turn_units(-180), -32768);
    EXPECT_EQ(screens::cinematic_turn_units(-90), -16384);
    EXPECT_EQ(screens::cinematic_turn_units(1), 182);
    EXPECT_EQ(screens::cinematic_turn_units(60), 10923);
    EXPECT_EQ(screens::cinematic_turn_units(120), 21845);
}

// ----------------------------------------------------------------------------------- refusals

TEST(cinematic_layout, every_refusal_names_the_file_the_place_and_what_is_wrong) {
    const auto view = [](const std::string& extra) {
        return R"({"views": [{"id": "a", "at": [0, 0, 0])" + (extra.empty() ? "" : ", " + extra) +
               "}]}";
    };
    const auto motion = [&](const std::string& body) {
        return view(R"("motion": {)" + body + "}");
    };
    const std::vector<std::pair<std::string, std::string>> more{
        {R"({"views": [], "cockpit": {}})", "there is nothing called 'cockpit'"},
        {"[1]", "must be an object"},
        {view(R"("name": "BOW")"), "views[0]: there is nothing called 'name'"},
        {R"({"views": [{"at": [0, 0, 0]}]})", "views[0]: 'id' is needed"},
        {R"({"views": [{"id": "a"}]})", "views[0]: 'at' is needed"},
        {R"({"views": [{"id": "Bow", "at": [0, 0, 0]}]})",
         "views[0]: 'id' must be lower case letters, digits and '_', starting with a letter, from "
         "1 to 24 characters"},
        {R"({"views": [{"id": "", "at": [0, 0, 0]}]})", "views[0]: 'id' must be lower"},
        {R"({"views": [{"id": "1a", "at": [0, 0, 0]}]})", "views[0]: 'id' must be lower"},
        {R"({"views": [{"id": "abcdefghijklmnopqrstuvwxy", "at": [0, 0, 0]}]})",
         "views[0]: 'id' must be lower"},
        {R"({"views": [{"id": 3, "at": [0, 0, 0]}]})", "views[0]: 'id' must be lower"},
        {R"({"views": [{"id": "bow", "at": [0, 0, 0]}, {"id": "x", "at": [0, 0, 0]},
                       {"id": "bow", "at": [1, 1, 1]}]})",
         "views[2]: 'id' \"bow\" is given twice (views[0] has it)"},
        {R"({"views": [{"id": "a", "at": [0, 0]}]})",
         "views[0]: 'at' must be three whole numbers from -32767 to 32767 (x, y, z)"},
        {R"({"views": [{"id": "a", "at": [0, 0, 32768]}]})",
         "views[0]: 'at' must be three whole numbers from -32767 to 32767 (x, y, z)"},
        {R"({"views": [{"id": "a", "at": [0, 0, 1.5]}]})",
         "views[0]: 'at' must be three whole numbers"},
        {R"({"views": [{"id": "a", "at": "front"}]})",
         "views[0]: 'at' must be three whole numbers"},
        {R"({"views": [{"id": "a", "at": [0, 0, 0], "look_at": [0, 0, -32768]}]})",
         "views[0]: 'look_at' must be three whole numbers"},
        {view(R"("fov": 19)"), "views[0]: 'fov' must be a whole number from 20 to 120"},
        {view(R"("fov": 121)"), "views[0]: 'fov' must be a whole number from 20 to 120"},
        {view(R"("fov": 60.5)"), "views[0]: 'fov' must be a whole number from 20 to 120"},
        {view(R"("roll": 181)"), "views[0]: 'roll' must be a whole number from -180 to 180"},
        {view(R"("roll": -181)"), "views[0]: 'roll' must be a whole number from -180 to 180"},
        {view(R"("shake": 201)"), "views[0]: 'shake' must be a whole number from 0 to 200"},
        {view(R"("shake": -1)"), "views[0]: 'shake' must be a whole number from 0 to 200"},
        {view(R"("cycle": "yes")"), "views[0]: 'cycle' must be true or false"},
        {view(R"("avoid_hulls": 1)"), "views[0]: 'avoid_hulls' must be true or false"},
        {view(R"("frame": "target")"), "views[0]: 'frame' must be one of ship or ship_and_target"},
        {view(R"("for": "tug")"), "views[0]: 'for' must be one of ship, craft or both"},
        {view(R"("mode": "free")"), "views[0]: 'mode' must be one of steer, look or player"},
        {view(R"("mode": 1)"), "views[0]: 'mode' must be one of steer, look or player"},
        // motions
        {motion(R"("kind": "spin")"),
         "views[0].motion: 'kind' must be one of fixed, orbit, drift, chase or flyby"},
        {motion(R"("kind": "free")"),
         "views[0].motion: 'kind' must be one of fixed, orbit, drift, chase or flyby"},
        {motion(R"("kind": "orbit")"), "views[0].motion: 'degrees_per_second' is needed"},
        {motion(R"("kind": "orbit", "degrees_per_second": 0)"),
         "views[0].motion: 'degrees_per_second' must not be 0"},
        {motion(R"("kind": "orbit", "degrees_per_second": 181)"),
         "views[0].motion: 'degrees_per_second' must be a whole number from -180 to 180"},
        {motion(R"("kind": "orbit", "degrees_per_second": 1, "axis": "side")"),
         "views[0].motion: 'axis' must be one of up or ahead"},
        {motion(R"("kind": "drift", "seconds": 5)"), "views[0].motion: 'to' is needed"},
        {motion(R"("kind": "drift", "to": [0, 0, 0])"), "views[0].motion: 'seconds' is needed"},
        {motion(R"("kind": "drift", "to": [0, 0, 0], "seconds": 0)"),
         "views[0].motion: 'seconds' must be a whole number from 1 to 120"},
        {motion(R"("kind": "drift", "to": [0, 0, 0], "seconds": 5, "then": "stop")"),
         "views[0].motion: 'then' must be one of hold, back or loop"},
        {motion(R"("kind": "drift", "to": [0, 0], "seconds": 5)"),
         "views[0].motion: 'to' must be three whole numbers"},
        {motion(R"("kind": "chase", "place_lag": 1001)"),
         "views[0].motion: 'place_lag' must be a whole number from 0 to 1000"},
        {motion(R"("kind": "chase", "turn_lag": -1)"),
         "views[0].motion: 'turn_lag' must be a whole number from 0 to 1000"},
        {motion(R"("kind": "flyby", "replace_beyond": 100)"), "views[0].motion: 'ahead' is needed"},
        {motion(R"("kind": "flyby", "ahead": 100)"), "views[0].motion: 'replace_beyond' is needed"},
        {motion(R"("kind": "flyby", "ahead": 100, "replace_beyond": 0)"),
         "views[0].motion: 'replace_beyond' must be a whole number from 1 to 60000"},
        {motion(R"("kind": "chase", "seconds": 3)"),
         "views[0].motion: 'seconds' is a key of a drift motion, and this one is chase"},
        {motion(R"("kind": "fixed", "place_lag": 3)"),
         "views[0].motion: 'place_lag' is a key of a chase motion, and this one is fixed"},
        {motion(R"("kind": "orbit", "degrees_per_second": 2, "ahead": 3)"),
         "views[0].motion: 'ahead' is a key of a flyby motion, and this one is orbit"},
        {motion(R"("degrees_per_second": 3)"),
         "views[0].motion: 'degrees_per_second' is a key of an orbit motion, and this one is "
         "fixed"},
        {motion(R"("axis": "up")"),
         "views[0].motion: 'axis' is a key of an orbit motion, and this one is fixed"},
        {motion(R"("speed": 3)"), "views[0].motion: there is nothing called 'speed'"},
        {view(R"("motion": "fixed")"), "views[0].motion: must be an object"},
        // automatic shots
        {view(R"("auto": [{"on": "crash"}])"),
         "views[0].auto[0]: 'on' must be one of launch, recall_home, arrive, docked, destroyed or "
         "dock_approach"},
        {view(R"("auto": [{"seconds": 3}])"), "views[0].auto[0]: 'on' is needed"},
        {view(R"("auto": [{"on": "launch", "seconds": 61}])"),
         "views[0].auto[0]: 'seconds' must be a whole number from 0 to 60"},
        {view(R"("auto": [{"on": "launch", "seconds": 0}])"),
         "views[0].auto[0]: 'seconds' 0 (as long as the event lasts) is only for \"docked\" and "
         "\"dock_approach\"; \"launch\" needs a time from 1 to 60"},
        {view(R"("auto": [{"on": "arrive"}, {"on": "arrive", "seconds": 2}])"),
         "views[0].auto[1]: 'on' names \"arrive\" twice in one view"},
        {view(R"("auto": [{"on": "launch", "when": 1}])"),
         "views[0].auto[0]: there is nothing called 'when'"},
        {view(R"("auto": "launch")"), "views[0]: 'auto' must be a list of at most 8 shots"},
        {view(R"("auto": [{"on": "launch"}, {"on": "recall_home"}, {"on": "arrive"},
                          {"on": "docked"}, {"on": "destroyed"}, {"on": "dock_approach"},
                          {"on": "launch"}, {"on": "launch"}, {"on": "launch"}])"),
         "views[0]: 'auto' must be a list of at most 8 shots"},
        // the lists and the other parts
        {R"({"views": "bow"})", "'views' must be a list of at most 16 views"},
        {R"({"glow": 3, "views": []})", "'glow' must be a list of at most 8 glows"},
        {R"({"glow": [{"radius": 1, "colour": 1}], "views": []})", "glow[0]: 'at' is needed"},
        {R"({"glow": [{"at": [0, 0, 0], "colour": 1}], "views": []})",
         "glow[0]: 'radius' is needed"},
        {R"({"glow": [{"at": [0, 0, 0], "radius": 1}], "views": []})",
         "glow[0]: 'colour' is needed"},
        {R"({"glow": [{"at": [0, 0, 0], "radius": 0, "colour": 1}], "views": []})",
         "glow[0]: 'radius' must be a whole number from 1 to 2000"},
        {R"({"glow": [{"at": [0, 0, 0], "radius": 1, "colour": 256}], "views": []})",
         "glow[0]: 'colour' must be a whole number from 0 to 255"},
        {R"({"glow": [{"at": [0, 0, 0], "radius": 1, "colour": 1, "size": 2}], "views": []})",
         "glow[0]: there is nothing called 'size'"},
        {R"({"muzzle": [1, 2], "views": []})", "'muzzle' must be three whole numbers"},
        {R"({"free": {"speed": 0}})", "free: 'speed' must be a whole number from 1 to 9600"},
        {R"({"free": {"max_distance": 60001}})",
         "free: 'max_distance' must be a whole number from 1 to 60000"},
        {R"({"free": {"allowed": 1}})", "free: 'allowed' must be true or false"},
        {R"({"free": {"fast": 5}})", "free: there is nothing called 'fast'"},
        {R"({"free": 1})", "free: must be an object"},
        {R"({})", "gives no view and no free camera: list at least one in 'views', or allow the "
                  "free camera ('free')"},
        {R"({"views": []})", "gives no view and no free camera"},
        {R"({"free": {"allowed": false}})", "gives no view and no free camera"},
    };
    for (const auto& [text, said] : more) {
        const auto message = refusal(text);
        ASSERT_FALSE(message.empty()) << "was read: " << text;
        EXPECT_EQ(message.rfind(file + ": ", 0), 0u) << message;
        EXPECT_NE(message.find(said), std::string::npos)
            << "message: " << message << "\nexpected: " << said << "\nfile: " << text;
    }
}

TEST(cinematic_layout, more_than_sixteen_views_or_eight_glows_are_refused) {
    std::string views = R"({"views": [)";
    for (int i = 0; i < 17; ++i)
        views += std::string(i ? "," : "") + R"({"id": "v)" + std::to_string(i) +
                 R"(", "at": [1, 2, 3]})";
    EXPECT_NE(refusal(views + "]}").find("'views' must be a list of at most 16 views"),
              std::string::npos);
    // (Sixteen are read.)
    std::string sixteen = R"({"views": [)";
    for (int i = 0; i < 16; ++i)
        sixteen += std::string(i ? "," : "") + R"({"id": "v)" + std::to_string(i) +
                   R"(", "at": [1, 2, 3]})";
    EXPECT_EQ(refusal(sixteen + "]}"), "");

    std::string glows = R"({"views": [], "free": {"allowed": true}, "glow": [)";
    for (int i = 0; i < 9; ++i)
        glows += std::string(i ? "," : "") + R"({"at": [0, 0, 0], "radius": 1, "colour": 1})";
    EXPECT_NE(refusal(glows + "]}").find("'glow' must be a list of at most 8 glows"),
              std::string::npos);
}

TEST(cinematic_layout, text_that_is_not_json_is_told_with_its_line_and_column) {
    const auto message =
        refusal("{\n  \"views\": [\n    {\"id\": \"a\" \"at\": [0, 0, 0]}\n  ]\n}");
    EXPECT_EQ(message.rfind(file + ": is not JSON", 0), 0u) << message;
    EXPECT_NE(message.find("line 3"), std::string::npos) << message;
    EXPECT_NE(message.find("column"), std::string::npos) << message;
}

TEST(cinematic_layout, the_first_thing_wrong_is_the_one_told) {
    const auto message = refusal(R"({"views": [{"id": "a", "at": [0, 0]}, {"id": "A", "at": 1}]})");
    EXPECT_NE(message.find("views[0]: 'at'"), std::string::npos) << message;
}

// ------------------------------------------------------------------ the game it is judged by

TEST(cinematic_layout, the_views_need_the_wide_world) {
    const auto layout = read(everything);
    ASSERT_TRUE(layout);
    const auto narrow = supply::check_cinematic_game(*layout, {false, 3}, file);
    ASSERT_FALSE(narrow);
    EXPECT_EQ(
        narrow.error().message,
        "layouts/cinematic.json: views: only a game whose fights are in the wide world has views; "
        "rules/fight_world.json must say \"world\": \"wide\"");
    EXPECT_TRUE(supply::check_cinematic_game(*layout, {true, 3}, file));
}

TEST(cinematic_layout, a_file_with_only_the_free_camera_is_refused_in_a_narrow_game_in_its_own_words) {
    const auto layout = read(R"({"free": {"allowed": true}})");
    ASSERT_TRUE(layout) << layout.error().message;
    const auto narrow = supply::check_cinematic_game(*layout, {false, 3}, file);
    ASSERT_FALSE(narrow);
    EXPECT_EQ(narrow.error().message,
              "layouts/cinematic.json: free: only a game whose fights are in the wide world has a "
              "free camera; rules/fight_world.json must say \"world\": \"wide\"");
    EXPECT_EQ(narrow.error().message.find("views"), std::string::npos);
    EXPECT_TRUE(supply::check_cinematic_game(*layout, {true, 3}, file));
}

TEST(cinematic_layout, a_view_for_craft_needs_a_game_that_launches_craft) {
    const auto layout = read(everything);
    ASSERT_TRUE(layout);
    const auto none = supply::check_cinematic_game(*layout, {true, 0}, file);
    ASSERT_FALSE(none);
    EXPECT_EQ(none.error().message,
              "layouts/cinematic.json: views[6]: 'for' is \"craft\" and the game launches no "
              "craft (rules/fight_shape.json gives no 'launch_types'); use \"ship\" or \"both\"");
    EXPECT_TRUE(supply::check_cinematic_game(*layout, {true, 1}, file));
    // ("both" is for the ship where there is no craft.)
    const auto ship_only = read(R"({"views": [{"id": "a", "at": [1, 2, 3], "for": "both"}]})");
    ASSERT_TRUE(ship_only);
    EXPECT_TRUE(supply::check_cinematic_game(*ship_only, {true, 0}, file));
}

// ------------------------------------------------------------------------------------ warnings

namespace {

std::vector<supply::cinematic_warning> warnings_of(const std::string& text) {
    const auto layout = read(text);
    EXPECT_TRUE(layout) << (layout ? "" : layout.error().message);
    return layout ? supply::cinematic_warnings(*layout) : std::vector<supply::cinematic_warning>{};
}

bool warned(const std::vector<supply::cinematic_warning>& all, std::string_view place,
            std::string_view what) {
    return std::ranges::any_of(all, [&](const auto& w) {
        return w.place == place && w.what.find(what) != std::string::npos;
    });
}

} // namespace

TEST(cinematic_layout, a_file_that_is_all_it_should_be_has_no_warnings) {
    EXPECT_TRUE(warnings_of(everything).empty());
    EXPECT_TRUE(warnings_of(R"({"views": [{"id": "bow", "at": [720, 1104, 360]}]})").empty());
}

TEST(cinematic_layout, a_camera_at_the_point_it_aims_at_is_warned_of) {
    const auto at_centre = warnings_of(R"({"views": [{"id": "a", "at": [0, 0, 0]}]})");
    EXPECT_TRUE(warned(at_centre, "views[0]",
                       "views[0] (\"a\"): 'at' and 'look_at' are the same point, so the camera has "
                       "nothing to aim at"));
    const auto same =
        warnings_of(R"({"views": [{"id": "a", "at": [5, 6, 7], "look_at": [5, 6, 7]}]})");
    EXPECT_EQ(same.size(), 1u);
    // (A view that aims between the ship and its target has no point to aim at.)
    EXPECT_TRUE(warnings_of(R"({"views": [{"id": "a", "at": [0, 0, 0],
                                           "frame": "ship_and_target"}]})")
                    .empty());
}

TEST(cinematic_layout, a_look_at_that_is_not_used_is_warned_of) {
    const auto got = warnings_of(R"({"views": [{"id": "a", "at": [100, 0, 0], "look_at": [0, 1, 0],
                                                "frame": "ship_and_target"}]})");
    EXPECT_TRUE(warned(got, "views[0]",
                       "'look_at' is used by a \"ship_and_target\" view only while it has no "
                       "target (with one, the camera aims between the ship and the target)"));
}

TEST(cinematic_layout, a_flyby_that_is_put_again_at_every_tick_is_warned_of) {
    const auto flyby = [](const std::string& keys) {
        return R"({"views": [{"id": "a", "at": [0, 0, 0], "look_at": [0, 1, 0],
                              "motion": {"kind": "flyby", )" +
               keys + "}}]}";
    };
    // The offset is the length of (ahead, side, up): 3000, 4000, 0 is 5000 units.
    const auto got = warnings_of(flyby(R"("ahead": 3000, "side": 4000, "replace_beyond": 4999)"));
    EXPECT_TRUE(warned(got, "views[0]",
                       "views[0] (\"a\"): the flyby puts the camera 5000 units from the ship, "
                       "which is farther than 'replace_beyond' (4999): it would be put again at "
                       "every tick and never stay still in the world"));
    // (Exactly as far as `replace_beyond` is no problem: the camera is put again only when the ship
    // is farther.)
    EXPECT_TRUE(
        warnings_of(flyby(R"("ahead": 3000, "side": 4000, "replace_beyond": 5000)")).empty());
    EXPECT_TRUE(
        warnings_of(flyby(R"("ahead": 3000, "side": 4000, "replace_beyond": 5001)")).empty());
    // A turn about the ship does not change it: up counts too.
    EXPECT_FALSE(warnings_of(flyby(R"("ahead": 1, "up": 6000, "replace_beyond": 6000)")).empty());
    EXPECT_TRUE(warnings_of(flyby(R"("ahead": 0, "up": 6000, "replace_beyond": 6000)")).empty());
}

TEST(cinematic_layout, a_camera_very_far_from_the_ship_is_warned_of) {
    EXPECT_TRUE(
        warnings_of(R"({"views": [{"id": "a", "at": [20000, 0, 0], "look_at": [1, 0, 0]}]})")
            .empty());
    const auto far = warnings_of(R"({"views": [{"id": "a", "at": [20001, 0, 0]}]})");
    EXPECT_TRUE(warned(far, "views[0]",
                       "'at' is 20001 units from the ship's centre, farther than 20000: the ship "
                       "would be a few pixels across"));
    // (Distance is measured in all three axes.)
    const auto diagonal = warnings_of(R"({"views": [{"id": "a", "at": [15000, 15000, 15000]}]})");
    EXPECT_TRUE(warned(diagonal, "views[0]", "'at' is 25980 units"));
}

TEST(cinematic_layout, a_view_that_nothing_shows_is_warned_of) {
    const auto got = warnings_of(R"({"views": [{"id": "a", "at": [1, 2, 3]},
                                              {"id": "b", "at": [1, 2, 3], "cycle": false}]})");
    EXPECT_TRUE(warned(got, "views[1]",
                       "views[1] (\"b\"): is not in the cinematic key's cycle ('cycle' is false) "
                       "and has no automatic shot ('auto'): only a docking port's 'camera' can "
                       "show it"));
    // (One with an automatic shot is shown by it.)
    EXPECT_TRUE(warnings_of(R"({"views": [{"id": "a", "at": [1, 2, 3]},
                                          {"id": "b", "at": [1, 2, 3], "cycle": false,
                                           "auto": [{"on": "launch"}]}]})")
                    .empty());
}

TEST(cinematic_layout, a_key_that_would_do_nothing_is_warned_of) {
    const auto ship = warnings_of(R"({"views": [{"id": "a", "at": [1, 2, 3], "cycle": false,
                                                 "auto": [{"on": "launch"}]}]})");
    EXPECT_TRUE(warned(ship, "views",
                       "no view for the ship is in the cinematic key's cycle ('cycle' is false in "
                       "every one), so the key does nothing there"));
    // (Views for the craft: their own count. A view for both is in the ship's and the craft's.)
    const auto craft = warnings_of(R"({"views": [
        {"id": "a", "at": [1, 2, 3]},
        {"id": "b", "at": [1, 2, 3], "for": "craft", "cycle": false, "auto": [{"on": "launch"}]}]})");
    EXPECT_TRUE(warned(craft, "views", "no view for the craft is in the cinematic key's cycle"));
    EXPECT_FALSE(warned(craft, "views", "no view for the ship"));
    const auto both = warnings_of(R"({"views": [
        {"id": "a", "at": [1, 2, 3], "for": "both"},
        {"id": "b", "at": [1, 2, 3], "for": "craft", "cycle": false, "auto": [{"on": "launch"}]}]})");
    EXPECT_TRUE(both.empty());
}

TEST(cinematic_layout, two_views_started_by_the_same_event_are_warned_of) {
    const auto got = warnings_of(R"({"views": [
        {"id": "a", "at": [1, 2, 3], "auto": [{"on": "launch"}]},
        {"id": "b", "at": [1, 2, 3], "auto": [{"on": "launch"}]}]})");
    EXPECT_TRUE(warned(got, "views[1]",
                       "views[1] (\"b\"): the event \"launch\" already starts views[0] (\"a\"), "
                       "which is used first, so this shot never starts"));
    // (A view for the ship and then one for both: the craft's half of the later still starts. The other way
    // round, the earlier view takes every start the later one has.)
    EXPECT_TRUE(warnings_of(R"({"views": [
        {"id": "a", "at": [1, 2, 3], "for": "ship", "auto": [{"on": "arrive"}]},
        {"id": "b", "at": [1, 2, 3], "for": "both", "auto": [{"on": "arrive"}]}]})")
                    .empty());
    EXPECT_TRUE(warned(warnings_of(R"({"views": [
        {"id": "a", "at": [1, 2, 3], "for": "both", "auto": [{"on": "arrive"}]},
        {"id": "b", "at": [1, 2, 3], "for": "ship", "auto": [{"on": "arrive"}]}]})"),
                       "views[1]", "so this shot never starts"));
    // (Views for the ship and for the craft together take every start of a later one for both; the
    // warning is one line, naming the first of the earlier views.)
    const auto split = warnings_of(R"({"views": [
        {"id": "a", "at": [1, 2, 3], "for": "ship", "auto": [{"on": "arrive"}]},
        {"id": "b", "at": [1, 2, 3], "for": "craft", "auto": [{"on": "arrive"}]},
        {"id": "c", "at": [1, 2, 3], "for": "both", "auto": [{"on": "arrive"}]}]})");
    EXPECT_TRUE(warned(split, "views[2]",
                       "views[2] (\"c\"): the event \"arrive\" already starts views[0] (\"a\"), "
                       "which is used first, so this shot never starts"));
    EXPECT_EQ(split.size(), 1u);
    // (With only the ship's view before it, a view for both still starts for the craft.)
    EXPECT_TRUE(warnings_of(R"({"views": [
        {"id": "a", "at": [1, 2, 3], "for": "ship", "auto": [{"on": "arrive"}]},
        {"id": "b", "at": [1, 2, 3], "for": "craft", "auto": [{"on": "launch"}]},
        {"id": "c", "at": [1, 2, 3], "for": "both", "auto": [{"on": "arrive"}]}]})")
                    .empty());
    // (Another event, or another ship, is no clash.)
    EXPECT_TRUE(warnings_of(R"({"views": [
        {"id": "a", "at": [1, 2, 3], "auto": [{"on": "launch"}]},
        {"id": "b", "at": [1, 2, 3], "auto": [{"on": "arrive"}]},
        {"id": "c", "at": [1, 2, 3], "for": "craft", "auto": [{"on": "launch"}]}]})")
                    .empty());
}

TEST(cinematic_layout, photo_mode_without_the_free_camera_is_warned_of) {
    const auto got = warnings_of(R"({"views": [{"id": "a", "at": [1, 2, 3]}],
                                     "free": {"photo_mode": true}})");
    EXPECT_TRUE(warned(got, "free", "'photo_mode' is true and 'allowed' is not"));
    EXPECT_TRUE(warnings_of(R"({"views": [{"id": "a", "at": [1, 2, 3]}],
                                "free": {"photo_mode": true, "allowed": true}})")
                    .empty());
}

// ------------------------------------------------------------------------- a docking port's camera

TEST(cinematic_layout, a_ports_camera_must_name_a_view) {
    const auto layout = read(R"({"views": [{"id": "bow", "at": [1, 2, 3]},
                                           {"id": "dock", "at": [1, 2, 3]}]})");
    ASSERT_TRUE(layout);
    EXPECT_EQ(supply::port_camera_problem(&*layout, "harbour.cradle", "dock"), "");
    EXPECT_EQ(supply::port_camera_problem(&*layout, "harbour.cradle", "stern"),
              "rules/ports.json: harbour.cradle: 'camera' names the view \"stern\", which "
              "layouts/cinematic.json does not have (its views: bow, dock)");
    EXPECT_EQ(supply::port_camera_problem(nullptr, "harbour.cradle", "dock"),
              "rules/ports.json: harbour.cradle: 'camera' names the view \"dock\", and the game "
              "has no layouts/cinematic.json to give it");
    const auto none = read(R"({"free": {"allowed": true}})");
    ASSERT_TRUE(none);
    EXPECT_NE(supply::port_camera_problem(&*none, "p", "dock").find("(its views: none)"),
              std::string::npos);
}

// --------------------------------------------------------------------- the schema and the docs

namespace {

json schema() {
    return json::parse(read_text(source_dir + "/docs/modding/schemas/cinematic.schema.json"));
}

/// The names of an enumeration the schema gives, as a list.
std::vector<std::string> enum_of(const json& at) {
    std::vector<std::string> out;
    for (const auto& name : at.at("enum"))
        out.push_back(name.get<std::string>());
    return out;
}

template <class A> std::vector<std::string> names_of(const A& names) {
    return {names.begin(), names.end()};
}

} // namespace

TEST(cinematic_layout, the_schema_names_exactly_the_keys_the_reader_knows) {
    const auto s = schema();
    const auto example = json::parse(everything);
    // Every key of the file that gives every key (each in the object it is in) is in the schema,
    // and each object of the schema has no key the examples never give.
    const auto keys_of = [](const json& properties) {
        std::set<std::string> out;
        for (const auto& [key, v] : properties.items())
            out.insert(key);
        return out;
    };
    const auto written = [](const json& object) {
        std::set<std::string> out;
        for (const auto& [key, v] : object.items())
            out.insert(key);
        return out;
    };
    EXPECT_EQ(keys_of(s.at("properties")), written(example));
    EXPECT_EQ(s.at("additionalProperties"), false);
    EXPECT_EQ(keys_of(s.at("properties").at("free").at("properties")), written(example.at("free")));
    // (The banner has either a shadow or an outline: the example gives the outline.)
    auto banner_keys = written(example.at("banner"));
    banner_keys.insert("shadow");
    EXPECT_EQ(keys_of(s.at("properties").at("banner").at("properties")), banner_keys);
    EXPECT_EQ(s.at("properties").at("banner").at("additionalProperties"), false);
    EXPECT_EQ(keys_of(s.at("properties").at("glow").at("items").at("properties")),
              written(example.at("glow")[0]));
    EXPECT_EQ(keys_of(s.at("properties").at("burn_glow").at("properties")),
              written(example.at("burn_glow")));
    EXPECT_EQ(s.at("properties").at("burn_glow").at("additionalProperties"), false);
    // (The views and their motions and shots: the union of what the views give.)
    std::set<std::string> view_keys, motion_keys, auto_keys;
    for (const auto& v : example.at("views")) {
        for (const auto& k : written(v))
            view_keys.insert(k);
        if (v.contains("motion"))
            for (const auto& k : written(v.at("motion")))
                motion_keys.insert(k);
        if (v.contains("auto"))
            for (const auto& a : v.at("auto"))
                for (const auto& k : written(a))
                    auto_keys.insert(k);
    }
    const auto& view_schema = s.at("properties").at("views").at("items");
    EXPECT_EQ(keys_of(view_schema.at("properties")), view_keys);
    EXPECT_EQ(keys_of(view_schema.at("properties").at("auto").at("items").at("properties")),
              auto_keys);
    EXPECT_EQ(keys_of(s.at("$defs").at("motion").at("properties")), motion_keys);
    EXPECT_EQ(view_schema.at("additionalProperties"), false);
    EXPECT_EQ(s.at("$defs").at("motion").at("additionalProperties"), false);
}

TEST(cinematic_layout, the_schema_needs_a_kind_with_any_other_key_of_a_motion_as_the_reader_does) {
    const auto s = schema();
    const auto& motion = s.at("$defs").at("motion");
    ASSERT_TRUE(motion.contains("dependentRequired"));
    for (const auto& [key, v] : motion.at("properties").items()) {
        if (key == "kind") {
            EXPECT_FALSE(motion.at("dependentRequired").contains(key));
            continue;
        }
        ASSERT_TRUE(motion.at("dependentRequired").contains(key)) << key;
        EXPECT_EQ(motion.at("dependentRequired").at(key), json::array({"kind"})) << key;
    }
}

TEST(cinematic_layout, the_schemas_names_are_the_readers_names) {
    const auto s = schema();
    const auto& view = s.at("properties").at("views").at("items").at("properties");
    EXPECT_EQ(enum_of(view.at("frame")), names_of(screens::cinematic_frame_names));
    EXPECT_EQ(enum_of(view.at("for")), names_of(screens::cinematic_for_names));
    EXPECT_EQ(enum_of(view.at("mode")), names_of(screens::cinematic_mode_names));
    EXPECT_EQ(enum_of(s.at("properties").at("banner").at("properties").at("font")),
              names_of(screens::cinematic_banner_font_names));
    EXPECT_EQ(enum_of(view.at("auto").at("items").at("properties").at("on")),
              names_of(screens::cinematic_event_names));
    const auto& motion = s.at("$defs").at("motion").at("properties");
    EXPECT_EQ(enum_of(motion.at("kind")), names_of(screens::cinematic_motion_names));
    EXPECT_EQ(enum_of(motion.at("axis")), names_of(screens::cinematic_axis_names));
    EXPECT_EQ(enum_of(motion.at("then")), names_of(screens::cinematic_drift_end_names));
}

TEST(cinematic_layout, the_schemas_limits_are_the_readers) {
    const auto s = schema();
    // Each number the schema bounds is read at both its bounds and refused one past each.
    struct place {
        std::vector<std::string> in_file; ///< where the number is in a file (keys, indexes as text)
        std::vector<std::string> in_schema; ///< where its bounds are in the schema
    };
    const auto at = [](std::initializer_list<const char*> keys) {
        std::vector<std::string> out;
        for (const auto* k : keys)
            out.push_back(k);
        return out;
    };
    const std::vector<place> places{
        {at({"views", "0", "roll"}), at({"properties", "views", "items", "properties", "roll"})},
        {at({"views", "0", "fov"}), at({"properties", "views", "items", "properties", "fov"})},
        {at({"views", "0", "shake"}), at({"properties", "views", "items", "properties", "shake"})},
        {at({"views", "5", "auto", "1", "seconds"}),
         at({"properties", "views", "items", "properties", "auto", "items", "properties",
             "seconds"})},
        {at({"views", "1", "motion", "degrees_per_second"}),
         at({"$defs", "motion", "properties", "degrees_per_second"})},
        {at({"views", "2", "motion", "seconds"}), at({"$defs", "motion", "properties", "seconds"})},
        {at({"views", "3", "motion", "place_lag"}),
         at({"$defs", "motion", "properties", "place_lag"})},
        {at({"views", "3", "motion", "turn_lag"}),
         at({"$defs", "motion", "properties", "turn_lag"})},
        {at({"views", "4", "motion", "ahead"}), at({"$defs", "motion", "properties", "ahead"})},
        {at({"views", "4", "motion", "side"}), at({"$defs", "motion", "properties", "side"})},
        {at({"views", "4", "motion", "up"}), at({"$defs", "motion", "properties", "up"})},
        {at({"views", "4", "motion", "replace_beyond"}),
         at({"$defs", "motion", "properties", "replace_beyond"})},
        {at({"glow", "0", "radius"}), at({"properties", "glow", "items", "properties", "radius"})},
        {at({"glow", "0", "colour"}), at({"properties", "glow", "items", "properties", "colour"})},
        {at({"burn_glow", "strength"}), at({"properties", "burn_glow", "properties", "strength"})},
        {at({"burn_glow", "reach"}), at({"properties", "burn_glow", "properties", "reach"})},
        {at({"burn_glow", "most"}), at({"properties", "burn_glow", "properties", "most"})},
        {at({"banner", "seconds"}), at({"properties", "banner", "properties", "seconds"})},
        {at({"banner", "colour"}), at({"properties", "banner", "properties", "colour"})},
        {at({"banner", "outline"}), at({"properties", "banner", "properties", "outline"})},
        {at({"banner", "margin"}), at({"properties", "banner", "properties", "margin"})},
        {at({"free", "speed"}), at({"properties", "free", "properties", "speed"})},
        {at({"free", "max_distance"}), at({"properties", "free", "properties", "max_distance"})},
    };
    const auto step = [](json& node, const std::string& key) -> json& {
        return node.is_array() ? node[std::stoul(key)] : node[key];
    };
    const auto bound = [&](const place& p, const char* which) {
        const json* node = &s;
        for (const auto& key : p.in_schema)
            node = &node->at(key);
        return node->at(which).get<int>();
    };
    for (const auto& p : places) {
        const int low = bound(p, "minimum"), high = bound(p, "maximum");
        const auto with = [&](int value) {
            auto doc = json::parse(everything);
            json* node = &doc;
            for (const auto& key : p.in_file)
                node = &step(*node, key);
            *node = value;
            return refusal(doc.dump());
        };
        std::string where;
        for (const auto& key : p.in_file)
            where += key + "/";
        EXPECT_EQ(with(low), "") << where << " at " << low;
        EXPECT_EQ(with(high), "") << where << " at " << high;
        EXPECT_NE(with(low - 1), "") << where << " at " << low - 1;
        EXPECT_NE(with(high + 1), "") << where << " at " << high + 1;
    }
}

TEST(cinematic_layout, the_schema_says_which_keys_a_view_and_its_parts_need) {
    const auto s = schema();
    const auto& view = s.at("properties").at("views").at("items");
    EXPECT_EQ(view.at("required"), (json::array({"id", "at"})));
    EXPECT_EQ(view.at("properties").at("auto").at("items").at("required"), json::array({"on"}));
    EXPECT_EQ(s.at("properties").at("glow").at("items").at("required"),
              (json::array({"at", "radius", "colour"})));
    // (Taking out a needed key refuses the file; taking out any other key does not.)
    for (const auto& key : view.at("properties").items()) {
        auto doc = json::parse(R"({"views": [{"id": "a", "at": [1, 2, 3], "look_at": [4, 5, 6],
                                              "frame": "ship", "roll": 1, "fov": 60, "for": "ship",
                                              "mode": "look", "motion": {"kind": "fixed"},
                                              "label": "A", "shake": 5, "cycle": true,
                                              "auto": [{"on": "launch"}], "avoid_hulls": true}]})");
        ASSERT_TRUE(read(doc.dump())) << read(doc.dump()).error().message;
        doc["views"][0].erase(key.key());
        const bool needed = key.key() == "id" || key.key() == "at";
        EXPECT_EQ(refusal(doc.dump()).empty(), !needed) << key.key();
    }
}

TEST(cinematic_layout, the_docs_page_gives_examples_the_reader_reads) {
    const auto page = read_text(source_dir + "/docs/modding/experimental/layouts-cinematic.md");
    ASSERT_FALSE(page.empty());
    // Every block of JSON on the page is a file the reader reads (and the first, the smallest, is
    // the one the page leads with).
    std::vector<std::string> blocks;
    for (std::size_t from = page.find("```json"); from != std::string::npos;
         from = page.find("```json", from + 1)) {
        const auto start = page.find('\n', from) + 1;
        blocks.push_back(page.substr(start, page.find("```", start) - start));
    }
    ASSERT_GE(blocks.size(), 2u);
    for (const auto& block : blocks) {
        const auto got = read(block);
        EXPECT_TRUE(got) << (got ? "" : got.error().message) << "\n" << block;
        if (got) {
            EXPECT_TRUE(supply::cinematic_warnings(*got).empty()) << block;
        }
    }
    const auto minimal = read(blocks[0]);
    ASSERT_TRUE(minimal);
    EXPECT_EQ(minimal->views.size(), 1u);
    // (The page names every key of the schema in its tables.)
    const auto s = schema();
    const auto& view = s.at("properties").at("views").at("items").at("properties");
    for (const auto& [key, v] : view.items())
        EXPECT_NE(page.find("| `" + key + "` |"), std::string::npos) << key;
    for (const auto& [key, v] : s.at("$defs").at("motion").at("properties").items())
        EXPECT_NE(page.find("`" + key + "`"), std::string::npos) << key;
    for (const auto& [key, v] : s.at("properties").at("free").at("properties").items())
        EXPECT_NE(page.find("| `" + key + "` |"), std::string::npos) << key;
    for (const auto& [key, v] : s.at("properties").at("banner").at("properties").items())
        EXPECT_NE(page.find("| `" + key + "` |"), std::string::npos) << key;
}

TEST(cinematic_layout, the_readouts_place_in_a_view_is_read_and_checked) {
    const auto read = [](const std::string& hud) {
        return supply::read_cinematic_layout(R"({"free": {"allowed": true}, "hud": )" + hud + "}",
                                             "layouts/cinematic.json");
    };
    const auto none = read("{}");
    ASSERT_TRUE(none) << none.error().message;
    EXPECT_FALSE(none->port_readout);
    const auto got = read(R"({"port_readout": {"x": 480, "y": 460, "line": 16, "colour": 14,
                                              "lit": 212, "shadow": 0}})");
    ASSERT_TRUE(got) << got.error().message;
    ASSERT_TRUE(got->port_readout);
    EXPECT_EQ(*got->port_readout,
              (starspeed::games::screens::port_readout_place{480, 460, 16, 14, 212, 0}));
    for (const char* bad : {R"({"radar": true})", R"({"port_readout": {"x": 1}})",
                            R"({"port_readout": {"x": 1, "y": 2, "colour": 256}})",
                            R"({"port_readout": {"x": 1, "y": 2, "size": 3}})"}) {
        const auto refused = read(bad);
        ASSERT_FALSE(refused) << bad;
        EXPECT_NE(refused.error().message.find("layouts/cinematic.json: hud"), std::string::npos)
            << refused.error().message;
    }
}
