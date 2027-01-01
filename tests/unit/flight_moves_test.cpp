// What models do in flight: a set's `moves` read and refused, movements that run always, for as
// long as something lasts and as something happens, those a script begins, the named moments come
// to, a picture drawn a little late, and a body's place taken by another.
#include "games/common/present/model_pose.h"
#include "games/common/supply/model_moves.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/screens/flight_moves.h"
#include "games/wide/supply/flight_moves_json.h"
#include "games/wide/supply/mesh_content.h"
#include "unit/moving_models.h"
#include "wide/formats/gltf_read.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace wide = combat::wide;
using screens::flight_moves;
using screens::model_answer;
using screens::model_order;
using json = nlohmann::json;

struct rig {
    combat::weapon_stats weapons{std::vector<std::uint8_t>{0x90, 0x01, 100, 0, 0, 0, 0, 0, 2, 0, 0,
                                                           1, 0, 0, 100, 100, 200, 0}};
    combat::hit_boxes boxes{combat::hit_boxes::lists{}};
    core::msc_lcg rng{1};
    combat::environment env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}};
    rig() { env.shape.objects = 64; }
};

combat::fight_world numbers() {
    combat::fight_world n;
    n.world = combat::fight_world::kind::wide;
    n.scenery_bodies = 2;
    return n;
}

/// The ship alone in the world, its model with a clip "Open" of one second with a mark half way, a
/// loop "Hum" of half a second, and the parts "dish" and "hatch".
struct one_flight {
    rig r;
    wide::wide_world w{r.env, numbers()};
    flight_moves moving;
    flight_moves::moves own;
    std::vector<flight_moves::reached> come;
    int frame = 0, damage = 0;
    bool fight = false;

    explicit one_flight(const json& moves) {
        wide::spawn_player(w);
        supply::model_moves has;
        has.clips.push_back({"Open", 1000000, {{500000, "half"}}});
        has.clips.push_back({"Hum", 500000});
        has.parts = {"dish", "hatch"};
        std::vector<supply::flight_move> read;
        const auto ok = supply::read_flight_moves(moves, read, "ship");
        EXPECT_TRUE(ok) << (ok ? "" : ok.error().message);
        supply::give_flight_moves(read, "ship", has);
        EXPECT_TRUE(has.left_out.empty());
        own = std::make_shared<supply::model_moves>(std::move(has));
    }
    void run(int frames = 1) {
        for (int i = 0; i < frames; ++i, ++frame)
            for (auto& one : moving.step({w, frame, damage, fight}, [this](int) { return own; }))
                come.push_back(std::move(one));
    }
    /// How it stands `late` frames before the last one.
    std::optional<present::model_pose> pose(double late = 0) const {
        return moving.pose(0, w.bodies[0], frame - 1 - late);
    }
    /// How far its first part is slid to the right (0: none is).
    double slid(double late = 0) const {
        const auto p = pose(late);
        return p && !p->parts.empty() ? p->parts[0].slide[0] : 0;
    }
    /// How far its first part is turned about the upright axis, in degrees from 0 to 360.
    double turned() const {
        const auto p = pose();
        if (!p || p->parts.empty())
            return 0;
        const auto& t = p->parts[0].turn;
        const double angle = std::atan2(t[1][0], t[0][0]) * 180 / std::numbers::pi;
        return std::fmod(std::abs(angle), 360.0);
    }
    /// How far into its clip it is, in seconds (-1: it plays none).
    double into() const {
        const auto p = pose();
        return p && !p->from.empty() ? p->from.back().seconds : -1;
    }
    model_answer order(const model_order& o) { return moving.take(o, w, 0, own, "ship"); }
};

std::string refused(const json& moves) {
    std::vector<supply::flight_move> read;
    const auto ok = supply::read_flight_moves(moves, read, "set.json: 'ship'");
    return ok ? std::string() : ok.error().message;
}

} // namespace

TEST(flight_moves, damaged_lists_are_refused_with_the_place_and_what_is_wrong) {
    const auto one = [](const char* text) { return refused(json::array({json::parse(text)})); };
    EXPECT_FALSE(refused(json(4)).empty());
    EXPECT_FALSE(one("3").empty());
    for (const char* text :
         {R"({})", R"({"clip": "Open", "part": "dish"})", R"({"part": "dish"})",
          R"({"part": "dish", "spin": [0, 0, 0]})", R"({"part": "dish", "spin": [1, 0]})",
          R"({"part": "dish", "turn": [1e300, 0, 0]})", R"({"part": "dish", "slide": ["a", 0, 0]})",
          R"({"clip": "Open", "speed": 0})", R"({"clip": "Open", "on": "fire", "while": "fight"})",
          R"({"clip": "Open", "while": "fire"})", R"({"clip": "Open", "on": "tea"})",
          R"({"clip": "Open", "hold": 5})", R"({"clip": "Hum", "loop": true, "on": "fire"})",
          R"({"clip": "Open", "while": "script"})", R"({"clip": "Open", "ticks": 5})"}) {
        const auto why = one(text);
        EXPECT_NE(why.find("set.json: 'ship'"), std::string::npos) << text << ": " << why;
    }
    EXPECT_FALSE(refused(json::parse(R"([{"id": "a", "clip": "Open", "while": "script"},
                                         {"id": "a", "clip": "Hum", "while": "script"}])"))
                     .empty());
}

TEST(flight_moves, what_a_model_has_not_is_left_out_and_the_rest_is_kept) {
    supply::model_moves has;
    has.parts = {"dish"};
    std::vector<supply::flight_move> read;
    ASSERT_TRUE(supply::read_flight_moves(
        json::parse(R"([{"clip": "Gone"}, {"part": "dish", "spin": [1, 0, 0]}])"), read, "ship"));
    supply::give_flight_moves(read, "ship", has);
    ASSERT_EQ(has.flight.size(), 1u);
    EXPECT_EQ(has.flight[0].part, "dish");
    EXPECT_EQ(has.left_out.size(), 1u);
}

TEST(flight_moves, a_dish_turns_all_the_time_at_its_speed) {
    one_flight f(json::parse(R"([{"part": "dish", "spin": [30, 0, 0]}])"));
    f.run(16); // (a second: from frame 0 to frame 15)
    EXPECT_NEAR(f.turned(), 30, .01);
    f.run(15);
    EXPECT_NEAR(f.turned(), 60, .01);
}

TEST(flight_moves, what_lasts_moves_a_part_there_and_back_and_turns_round_half_way) {
    one_flight f(
        json::parse(R"([{"part": "hatch", "slide": [10, 0, 0], "ticks": 70, "while": "fight"}])"));
    f.run(3);
    EXPECT_FALSE(f.pose()) << "at rest it is as its file leaves it";
    f.fight = true;
    f.run();
    f.run(6);
    EXPECT_NEAR(f.slid(), 4, .01);
    f.fight = false;
    f.run();
    EXPECT_NEAR(f.slid(), 4.67, .01) << "it goes back from where it is";
    f.run(3);
    EXPECT_NEAR(f.slid(), 2.67, .01);
    f.run(10);
    EXPECT_FALSE(f.pose());
    f.fight = true;
    f.run(40);
    EXPECT_NEAR(f.slid(), 10, .001) << "it stays there";
}

TEST(flight_moves, what_lasts_as_a_cockpit_opens_has_lasted_for_long) {
    one_flight f(json::parse(R"([{"clip": "Open", "while": "fight"}])"));
    f.fight = true;
    f.run();
    EXPECT_NEAR(f.into(), 1, 1e-6);
    f.run(30);
    EXPECT_TRUE(f.come.empty()) << "its marks were come to long ago";
    f.fight = false;
    f.run(9);
    EXPECT_NEAR(f.into(), 1 - 8 / 15., 1e-3) << "it plays back to its start";
    ASSERT_EQ(f.come.size(), 1u) << "and comes to its mark from the other side";
    EXPECT_EQ(f.come[0].mark.name, "half");
}

TEST(flight_moves, a_shot_kicks_a_part_once_however_many_frames_go_by) {
    one_flight f(
        json::parse(R"([{"part": "hatch", "slide": [10, 0, 0], "ticks": 14, "on": "fire"}])"));
    f.run(3);
    ++f.w.bodies[0].shots;
    double most = 0;
    for (int i = 0; i < 5; ++i) {
        f.run();
        most = std::max(most, f.slid());
    }
    EXPECT_NEAR(most, 10, .01);
    f.run(4);
    EXPECT_FALSE(f.pose());
    f.run(20);
    EXPECT_FALSE(f.pose());
}

TEST(flight_moves, a_hold_keeps_it_up_and_another_event_for_longer) {
    one_flight f(
        json::parse(R"([{"part": "hatch", "slide": [10, 0, 0], "on": "hit", "hold": 70}])"));
    f.run();
    ++f.w.bodies[0].blows;
    f.run(10);
    EXPECT_NEAR(f.slid(), 10, .001);
    ++f.w.bodies[0].blows;
    f.run(14);
    EXPECT_NEAR(f.slid(), 10, .001) << "the second blow began the time again";
    f.run(3);
    EXPECT_FALSE(f.pose());
}

TEST(flight_moves, damage_past_the_bound_lasts) {
    one_flight f(json::parse(
        R"([{"part": "hatch", "slide": [10, 0, 0], "while": "damaged", "above": 30}])"));
    f.damage = 30;
    f.run(3);
    EXPECT_FALSE(f.pose());
    f.damage = 31;
    f.run(2);
    EXPECT_NEAR(f.slid(), 10, .001);
}

TEST(flight_moves, a_clip_that_plays_once_tells_its_mark_once_and_is_over) {
    one_flight f(json::parse(R"([{"id": "door", "clip": "Open", "on": "launch", "blend": 7}])"));
    f.run(2);
    ++f.w.bodies[0].launches;
    f.run(40);
    ASSERT_EQ(f.come.size(), 1u);
    EXPECT_EQ(f.come[0].mark.name, "half");
    EXPECT_EQ(f.come[0].id, "door");
    EXPECT_EQ(f.come[0].clip, "Open");
    EXPECT_FALSE(f.pose());
}

TEST(flight_moves, a_picture_drawn_late_shows_what_was_before_a_change) {
    one_flight f(json::parse(R"([{"part": "hatch", "slide": [10, 0, 0], "while": "fight"}])"));
    f.run(3);
    f.fight = true;
    f.run();
    EXPECT_NEAR(f.slid(), 10, .001);
    EXPECT_EQ(f.slid(.5), 0) << "half a frame ago it had not moved";
}

TEST(flight_moves, a_script_begins_and_ends_a_movement_plays_a_clip_and_moves_a_part) {
    one_flight f(
        json::parse(R"([{"id": "lamp", "clip": "Hum", "loop": true, "while": "script"}])"));
    f.run(2);
    model_order order;
    order.does = model_order::what::move;
    order.id = "lamp";
    EXPECT_EQ(f.order(order).came, model_answer::result::done);
    f.run(4);
    EXPECT_GE(f.into(), 0);
    order.on = false;
    EXPECT_EQ(f.order(order).came, model_answer::result::done);
    f.run(2);
    EXPECT_FALSE(f.pose());
    order.id = "lump";
    const auto wrong = f.order(order);
    EXPECT_EQ(wrong.came, model_answer::result::wrong);
    EXPECT_NE(wrong.why.find("'lamp'"), std::string::npos) << wrong.why;

    model_order play;
    play.does = model_order::what::animate;
    play.clip = "Open";
    const auto played = f.order(play);
    ASSERT_TRUE(played.ticks);
    EXPECT_EQ(*played.ticks, 70);
    f.run(30);
    EXPECT_NEAR(f.into(), 1, 1e-6) << "a script's clip stays at its end";
    play.clip.clear();
    f.order(play);
    f.run();
    EXPECT_FALSE(f.pose());

    model_order slide;
    slide.does = model_order::what::slide;
    slide.part = "hatch";
    slide.to = {512, 0, 0};
    EXPECT_EQ(f.order(slide).came, model_answer::result::done);
    f.run();
    EXPECT_NEAR(f.slid(), 2, .001);
    slide.part = "hutch";
    EXPECT_EQ(f.order(slide).came, model_answer::result::wrong);
}

TEST(flight_moves, another_ship_in_the_same_place_begins_anew) {
    one_flight f(json::parse(
        R"([{"part": "hatch", "slide": [10, 0, 0], "ticks": 70, "on": "fire", "hold": 700}])"));
    f.run();
    ++f.w.bodies[0].shots;
    f.run(20);
    EXPECT_NEAR(f.slid(), 10, .001);
    ++f.w.bodies[0].made;
    EXPECT_FALSE(f.pose()) << "how the last one stood is not the new one's";
    f.run(3);
    EXPECT_FALSE(f.pose());
}

TEST(flight_moves, a_face_takes_its_shapes_from_a_shared_clip_beside_a_part_that_moves) {
    const auto list = supply::read_mesh_list_json(
        R"({"meshes": [{"name": "face", "file": "face.glb", "radius": 9, "clips": ["grins.glb"],
                        "expressions": {"glad": {"smile": 50}},
                        "moves": [{"clip": "grin", "while": "fight"},
                                  {"part": "jaw", "slide": [3, 0, 0], "while": "fight"}]}]})",
        "models/people.json");
    ASSERT_TRUE(list) << list.error().message;
    // (The face has its mouth open at rest, and no clip of its own.)
    auto face = test::face_maker(1, 0);
    face.json.erase("animations");
    auto has = supply::moves_of_mesh(*list, list->entries[0], [&](const std::string& name) {
        return core::result<core::byte_vector>(name == "face.glb" ? face.file()
                                                                  : test::face_maker().file());
    });
    ASSERT_TRUE(has) << has.error().message;
    EXPECT_TRUE(has->left_out.empty());
    EXPECT_EQ(has->expressions.size(), 1u);
    ASSERT_EQ(has->flight.size(), 2u);

    one_flight f(json::array());
    f.own = std::make_shared<supply::model_moves>(std::move(*has));
    f.run(3);
    EXPECT_EQ(f.into(), 0) << "it waits at the clip's start";
    f.fight = true;
    f.run(20); // (more than the second the clip lasts)
    const auto pose = f.pose();
    ASSERT_TRUE(pose);
    const auto made = [](const test::glb_maker& maker) {
        return present::make_mesh_model(formats::decode_gltf(maker.file()).value(), 1);
    };
    const auto rest = made(face), smiling = made(test::face_maker(0, 1));
    present::posed_mesh posed;
    ASSERT_TRUE(present::pose_mesh(rest, f.own->motion.get(), *pose, posed));
    const auto &head = posed.model.parts[0].points, &jaw = posed.model.parts[1].points;
    for (std::size_t i = 0; i < head.size(); ++i) {
        EXPECT_NEAR(head[i].x, smiling.parts[0].points[i].x, 1e-4);
        EXPECT_NEAR(head[i].y, smiling.parts[0].points[i].y, 1e-4);
    }
    EXPECT_NEAR(std::abs(jaw[0].x - rest.parts[1].points[0].x), 3, 1e-4);
}
