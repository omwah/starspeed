// 3D models in 2D rooms: what the set file says of them, how they stand, walk, turn, speak and hold
// things, that a saved game brings that back, and the pictures they are painted as.
#include "games/wide/present/model_sprite.h"
#include "games/wide/room/live_pictures.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_figure.h"
#include "games/wide/room/room_set.h"
#include "games/wide/supply/mesh_content.h"
#include "moving_models.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <numbers>
#include <set>
#include <string>
#include <tuple>

namespace {

using namespace starspeed;
using namespace starspeed::games;

/// The models of the tests: a gate with its clips by other names, a face, and an arm.
constexpr const char* list = R"({"meshes": [
  {"name": "gate", "file": "gate.glb", "scale": 1, "radius": 9,
   "actions": {"walk": {"clip": "open", "blend": 0}, "back": {"clip": "open", "speed": -200}}},
  {"name": "face", "file": "face.glb", "scale": 1, "radius": 9,
   "expressions": {"glad": {"smile": 60}}},
  {"name": "arm", "file": "arm.glb", "scale": 2, "radius": 9}],
  "marks": {"gate.glb": {"open": [{"at": 0.5, "name": "creak", "sound": "effect.creak"}]}}})";

core::result<core::byte_vector> file_of(const std::string& name) {
    if (name == "ships.json") {
        const std::string text = list;
        return core::byte_vector(text.begin(), text.end());
    }
    const auto made = name == "gate.glb"   ? test::gate_maker().file()
                      : name == "face.glb" ? test::face_maker().file()
                      : name == "arm.glb"  ? test::arm_maker().file()
                                           : decltype(test::arm_maker().file()){};
    if (made.empty())
        return core::fail(core::errc::not_found, name);
    return core::byte_vector(made.begin(), made.end());
}

room::room_set set_of(const std::string& text) {
    auto read = room::read_set(text, "rooms/test.json");
    EXPECT_TRUE(read) << read.error().message;
    return read ? std::move(*read) : room::room_set{};
}

std::string refused(const std::string& text) {
    const auto read = room::read_set(text, "rooms/test.json");
    EXPECT_FALSE(read) << text;
    return read ? std::string() : read.error().message;
}

constexpr const char* floor_of_it = R"(
  "walkable": [{"outline": [[10, 10], [300, 10], [300, 190], [10, 190]]}])";

/// A room with a walker, one who speaks, and a thing in the hand of the walker.
std::string a_room(const std::string& more = {}) {
    return R"({"format": 7, "space": [320, 200],
  "camera": {"down": 20, "scale": 400)" +
           more + R"(},
  "objects": [
    {"id": "face", "name": "A face", "sprite": "ships:face", "tag": "stand", "at": [60, 100]},
    {"id": "tool", "name": "A tool", "sprite": "ships:arm", "height": 20,
     "held": {"by": "walker", "part": "door", "offset": [0, 1, 0]}}],
  "actors": [{"id": "walker", "name": "Who walks", "costume": "ships:gate", "at": [100, 100],
              "speed": 70, "player": true}],)" +
           floor_of_it + "}";
}

room::director director_of(const std::string& text) {
    auto set = set_of(text);
    room::room_setup setup;
    setup.space = set.space;
    setup.model = [store = std::make_shared<room::figure_store>([](const std::string& file) {
                       return file_of(file);
                   })](const std::string& name, const room::figure_ask& ask) {
        return store->find(name, ask);
    };
    room::director out(std::move(setup));
    const auto taken = out.take_set(set);
    EXPECT_TRUE(taken) << taken.error().message;
    return out;
}

void steps(room::director& d, int ticks) {
    for (int i = 0; i < ticks; ++i)
        d.step();
}

const room::live_state& live_of(const room::director& d, const char* id) {
    return *d.at(d.find(id)).live;
}

double degrees_of(const room::director& d, const char* id) {
    return static_cast<double>(static_cast<std::uint32_t>(live_of(d, id).turn_at(d.tick()))) * 360 /
           0x1p32;
}

std::vector<int> all_of(const room::director& d) {
    std::vector<int> out;
    for (int i = 0; i < d.count(); ++i)
        if (d.holder_of(i) < 0)
            out.push_back(i);
    return out;
}

} // namespace

TEST(room_models, the_set_file_holds_models_to_their_format_and_their_keys_to_models) {
    EXPECT_NE(refused(R"({"format": 6, "objects": [{"id": "a", "sprite": "ships:gate"}]})")
                  .find("\"format\": 7"),
              std::string::npos);
    EXPECT_NE(refused(R"({"format": 6, "camera": {"down": 10}})").find("\"format\": 7"),
              std::string::npos);
    EXPECT_NE(refused(R"({"format": 7, "objects": [{"id": "a", "sprite": "crate", "height": 20}]})")
                  .find("'height'"),
              std::string::npos);
    for (const char* wrong :
         {R"("camera": {"wide": 170})", R"("camera": {"pixels": "small"})",
          R"("camera": {"walk": "slow"})", R"("camera": [20])", R"("light": {"strength": -1})",
          R"("light": {"colour": 3})", R"("objects": [{"id": "a", "sprite": "ships:"}])",
          R"("objects": [{"id": "a", "sprite": ":gate"}])",
          R"("objects": [{"id": "a", "sprite": "ships:gate", "height": 0}])",
          R"("objects": [{"id": "a", "sprite": "ships:gate", "held": {"by": "b"}}])"})
        refused(std::string(R"({"format": 7, )") + wrong + "}");
}

TEST(room_models, a_walker_turns_the_way_it_goes_and_takes_its_next_step_at_a_corner) {
    auto d = director_of(a_room());
    const int walker = d.find("walker");
    EXPECT_EQ(degrees_of(d, "walker"), 0);
    ASSERT_TRUE(d.walk(walker, 200, 100, false));
    steps(d, 1);
    EXPECT_GT(degrees_of(d, "walker"), 0) << "it turns";
    EXPECT_LT(degrees_of(d, "walker"), 90) << "and not at once";
    steps(d, 49);
    EXPECT_EQ(degrees_of(d, "walker"), 90);
    EXPECT_EQ(d.at(walker).record.x, 150) << "it walks no slower for its turn";
    EXPECT_EQ(d.at(walker).figure->tag(), "walk_e");
    const int gone = d.gone_in(walker);
    EXPECT_GE(gone, 48);
    // (To the front now: the same clip goes on from where it is.)
    ASSERT_TRUE(d.walk(walker, 150, 150, false));
    steps(d, 1);
    EXPECT_EQ(d.at(walker).figure->tag(), "walk_s");
    EXPECT_EQ(d.gone_in(walker), gone + 1);
    steps(d, 100);
    EXPECT_EQ(d.at(walker).figure->tag(), "stand_s");
    EXPECT_EQ(degrees_of(d, "walker"), 0);
    // (A floor seen at a slant: a way a little up the picture is a way far into the room.)
    ASSERT_TRUE(d.walk(walker, 180, 130, false));
    steps(d, 20);
    EXPECT_GT(degrees_of(d, "walker"), 130);
    EXPECT_LT(degrees_of(d, "walker"), 175);
}

namespace {

/// The same room with a wider floor, its camera looking at it as `camera` says.
std::string a_floor(const std::string& camera) {
    return R"({"format": 7, "space": [1280, 720], "camera": {)" + camera + R"(},
  "scale": {"far": [200, 50], "near": [700, 100]},
  "actors": [{"id": "walker", "costume": "ships:gate", "at": [640, 500], "speed": 140,
              "player": true}],
  "walkable": [{"outline": [[0, 200], [1280, 200], [1280, 700], [0, 700]],
                "holes": [[[500, 300], [600, 300], [600, 400], [500, 400]]]}]})";
}

/// Where a place of the picture is on the floor, worked out apart from the game: the eye is one
/// high over it (or, without a perspective, infinitely far).
std::array<double, 2> floor_place(double x, double y, int down, int wide) {
    const double angle = down * std::numbers::pi / 180;
    if (wide == 0)
        return {x, y / std::sin(angle)};
    const double focal = 640 / std::tan(wide * std::numbers::pi / 360);
    const double under = (y - 360) * std::cos(angle) + focal * std::sin(angle);
    return {(x - 640) / under, -(focal * std::cos(angle) - (y - 360) * std::sin(angle)) / under};
}

} // namespace

TEST(room_models, one_who_walks_on_the_floor_goes_as_fast_every_way_and_is_turned_that_way) {
    for (const int wide : {0, 44})
        for (const auto& [x, y, tx, ty] :
             {std::array{200, 600, 500, 600}, std::array{640, 420, 640, 690},
              std::array{640, 690, 640, 420}, std::array{100, 420, 100, 690},
              std::array{1200, 690, 1200, 420}, std::array{200, 420, 470, 690},
              std::array{1100, 690, 800, 420}}) {
            SCOPED_TRACE(std::format("wide {}: {}, {} to {}, {}", wide, x, y, tx, ty));
            auto d = director_of(a_floor(
                std::format(R"("down": 20, "scale": 400, "walk": "floor", "wide": {})", wide)));
            const int walker = d.find("walker");
            d.place(walker, x, y);
            ASSERT_TRUE(d.walk(walker, tx, ty, false));
            steps(d, 45);
            const auto there = [&] {
                const auto& o = d.at(walker);
                return floor_place(static_cast<double>(o.fx) / 256, static_cast<double>(o.fy) / 256,
                                   20, wide);
            };
            const auto from = there();
            const double row = static_cast<double>(d.at(walker).fy) / 256;
            steps(d, 1);
            ASSERT_TRUE(d.moving(walker));
            const auto to = there();
            // (A unit to the right, where it stands, is as long as the floor is there.)
            const double unit =
                floor_place(641, row, 20, wide)[0] - floor_place(640, row, 20, wide)[0];
            const double right = to[0] - from[0], near = to[1] - from[1];
            EXPECT_NEAR(std::hypot(right, near) / unit, 2.0 * d.scale_of(walker) / 100, 0.03);
            EXPECT_NEAR(std::remainder(degrees_of(d, "walker") -
                                           std::atan2(right, near) * 180 / std::numbers::pi,
                                       360),
                        0, 1);
        }
}

TEST(room_models, a_walk_on_the_floor_goes_its_way_round_corners_to_its_end_and_is_the_same_again) {
    const std::string set = a_floor(R"("down": 20, "wide": 44, "scale": 400, "walk": "floor")");
    const auto walked = [&](const std::string& text, bool restored) {
        auto d = director_of(text);
        const int walker = d.find("walker");
        d.place(walker, 550, 250);
        if (restored) {
            const auto kept = room::kept_from_json(room::kept_json(d.kept()));
            EXPECT_TRUE(kept);
            d = director_of(text);
            d.restore(*kept);
        }
        const auto id = d.walk(walker, 560, 450, true);
        EXPECT_TRUE(id);
        std::vector<std::pair<std::int64_t, std::int64_t>> places;
        for (int i = 0; i < 5000 && d.moving(walker); ++i) {
            d.step();
            places.emplace_back(d.at(walker).fx, d.at(walker).fy);
        }
        EXPECT_EQ(d.take_walk_end(*id), room::walk_end::arrived);
        EXPECT_EQ(d.at(walker).record.x, 560);
        EXPECT_EQ(d.at(walker).record.y, 450);
        return places;
    };
    const auto once = walked(set, false);
    EXPECT_EQ(once, walked(set, false));
    EXPECT_EQ(once, walked(set, true));
    EXPECT_GT(once.size(), walked(a_floor(R"("down": 20, "wide": 44, "scale": 400)"), false).size())
        << "a room that does not ask for it has its models walk as fast on the picture";
    // (A camera that sees no floor: the walk is slow, and ends all the same.)
    walked(a_floor(R"("down": 0, "scale": 400, "walk": "floor")"), false);
    walked(a_floor(R"("down": -30, "wide": 100, "scale": 400, "walk": "floor")"), false);
}

TEST(room_models, the_keys_turn_one_who_walks_on_the_floor_all_the_way_round) {
    // (Turned anew at each tick, by a hair's breadth otherwise each time: it still comes round.)
    for (const auto& [across, down, degrees] :
         {std::tuple{0, -1, 180}, std::tuple{1, 0, 90}, std::tuple{1, -1, 160}}) {
        auto d = director_of(a_floor(R"("down": 20, "wide": 44, "scale": 400, "walk": "floor")"));
        const int walker = d.find("walker");
        for (int i = 0; i < 40; ++i) {
            d.steer(walker, across, down);
            d.step();
        }
        EXPECT_NEAR(degrees_of(d, "walker"), degrees, 8) << across << " " << down;
        d.steer(walker, 0, 0);
        EXPECT_FALSE(d.moving(walker));
    }
}

TEST(room_models, clips_are_played_by_their_names_and_their_marks_are_events_and_sounds) {
    auto d = director_of(a_room());
    const int walker = d.find("walker");
    static_cast<void>(d.take_sounds());
    ASSERT_TRUE(d.play(walker, "open"));
    std::vector<std::pair<int, std::string>> events;
    std::size_t sounds = 0;
    for (int i = 0; i < 200; ++i) {
        d.step();
        for (auto& e : d.take_events())
            events.emplace_back(static_cast<int>(d.tick()), e.second);
        sounds += d.take_sounds().size();
    }
    // (Two seconds long, and no clip that goes round: once at 35 ticks, and then held at its end.)
    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].second, "creak");
    EXPECT_NEAR(events[0].first, 35, 1);
    EXPECT_EQ(sounds, 1u);
    EXPECT_EQ(d.gone_in(walker), 140);
    // (Backwards and twice as fast: the mark is come to from the other side.)
    ASSERT_TRUE(d.play(walker, "back"));
    const auto begun = d.tick();
    while (d.take_events().empty() && d.tick() < begun + 200)
        d.step();
    EXPECT_NEAR(static_cast<double>(d.tick() - begun), 53, 1);
    EXPECT_FALSE(d.play(walker, "dance"));
    // (A way in the name turns it.)
    ASSERT_TRUE(d.play(walker, "open_w"));
    steps(d, 40);
    EXPECT_EQ(degrees_of(d, "walker"), 270);
}

TEST(room_models, a_mouth_moves_while_its_line_is_said_and_shuts_after_it) {
    auto d = director_of(a_room());
    const int face = d.find("face");
    const auto open = [&] {
        double most = 0;
        for (const auto& [shape, level] :
             pose_of(live_of(d, "face"), d.gone_in(face), d.tick()).shapes)
            if (shape == "mouth_open")
                most = std::max(most, static_cast<double>(level));
        return most;
    };
    EXPECT_EQ(open(), 0);
    room::line words;
    words.object = face;
    words.text = "Aaa, oh, all of you";
    words.until = d.tick() + 120;
    words.talk_until = d.tick() + 90;
    ASSERT_TRUE(d.say(words));
    double most = 0;
    for (int i = 0; i < 60; ++i) {
        d.step();
        most = std::max(most, open());
    }
    EXPECT_GT(most, 0.3);
    steps(d, 80);
    EXPECT_EQ(open(), 0);
}

TEST(room_models, what_is_held_goes_with_its_holder_and_is_not_pointed_at) {
    auto d = director_of(a_room());
    const int tool = d.find("tool"), walker = d.find("walker");
    EXPECT_EQ(d.holder_of(tool), walker);
    EXPECT_FALSE(d.pointable(tool));
    ASSERT_TRUE(d.walk(walker, 200, 100, false));
    steps(d, 150);
    EXPECT_EQ(d.at(tool).record.x, 200);
    // (Nobody holds what holds them, by however many hands, and a hand must be there.)
    EXPECT_FALSE(d.hold(walker, {"tool", "elbow", {}, {}}));
    EXPECT_FALSE(d.hold(tool, {"tool", "elbow", {}, {}}));
    const auto no_part = d.hold(tool, {"walker", "tail", {}, {}});
    ASSERT_FALSE(no_part);
    EXPECT_NE(no_part.error().message.find("'tail'"), std::string::npos);
    EXPECT_EQ(d.holder_of(tool), walker) << "as it was";
    d.let_go_of(tool);
    EXPECT_EQ(d.holder_of(tool), -1);
    EXPECT_TRUE(d.pointable(tool));
    ASSERT_TRUE(d.hold(walker, {"tool", "elbow", {}, {}}));
    EXPECT_FALSE(d.hold(tool, {"walker", "door", {}, {}}));
}

TEST(room_models, a_saved_room_brings_back_how_its_models_are_turned_look_and_hold) {
    auto d = director_of(a_room());
    ASSERT_TRUE(d.turn(d.find("face"), 75));
    ASSERT_TRUE(d.express(d.find("face"), "glad", 50, 10, scene3d::ease::linear));
    d.let_go_of(d.find("tool"));
    ASSERT_TRUE(d.hold(d.find("tool"), {"face", "jaw", {128, 0, -64}, {0, 75, 0}}));
    steps(d, 60);
    const auto kept = d.kept();
    const auto text = room::kept_json(kept).dump();
    const auto read = room::kept_from_json(nlohmann::json::parse(text));
    ASSERT_TRUE(read) << read.error().message;
    auto again = director_of(a_room());
    again.restore(*read);
    EXPECT_NEAR(degrees_of(again, "face"), 75, 0.001);
    EXPECT_EQ(again.holder_of(again.find("tool")), again.find("face"));
    EXPECT_EQ(live_of(again, "tool").held, live_of(d, "tool").held);
    EXPECT_EQ(room::kept_json(again.kept()), room::kept_json(kept));
    const auto shapes = pose_of(live_of(again, "face"), 0, again.tick()).shapes;
    ASSERT_EQ(shapes.size(), 1u);
    EXPECT_NEAR(static_cast<double>(shapes[0].level), 0.3, 0.01);
    // (A damaged one is refused, and told of in words.)
    for (const char* wrong :
         {R"({"turned": 360})", R"({"turned": "east"})", R"({"face": 3})",
          R"({"face": {"smile": 1e9}})", R"({"held": {"by": 5}})", R"({"held": true})"}) {
        auto broken = nlohmann::json::parse(text);
        broken["objects"]["face"].update(nlohmann::json::parse(wrong));
        EXPECT_FALSE(room::kept_from_json(broken)) << wrong;
    }
    // (One whose clock stands at the last number there is, goes on from there all the same.)
    auto late = nlohmann::json::parse(text);
    late["tick"] = 9223372036854775807LL;
    const auto last = room::kept_from_json(late);
    ASSERT_TRUE(last) << last.error().message;
    auto after = director_of(a_room());
    after.restore(*last);
    const auto was = after.tick();
    steps(after, 30);
    EXPECT_EQ(after.tick(), was + 30);
}

TEST(room_models, a_picture_is_the_same_every_time_and_painted_only_when_something_moves) {
    auto one = director_of(a_room()), two = director_of(a_room());
    room::live_pictures first, second;
    const room::live_look look;
    for (auto* const d : {&one, &two}) {
        ASSERT_TRUE(d->walk(d->find("walker"), 160, 130, false));
        steps(*d, 25);
    }
    // (The one is drawn every tick and the other now and then, as on a slow machine.)
    for (int i = 0; i < 20; ++i) {
        one.step();
        first.prepare(one, all_of(one), look);
    }
    steps(two, 20);
    second.prepare(two, all_of(two), look);
    for (const int i : all_of(one)) {
        const auto a = first.of(one, i, {}, look), b = second.of(two, i, {}, look);
        ASSERT_TRUE(a.picture && b.picture);
        EXPECT_EQ(a.picture->pixels, b.picture->pixels);
        EXPECT_EQ(a.x, b.x);
    }
    second.prepare(two, all_of(two), look);
    EXPECT_EQ(second.painted(), 0);
    two.step();
    second.prepare(two, all_of(two), look);
    EXPECT_EQ(second.painted(), 1) << "the walker moves, and the face stands still";
}

TEST(room_models, in_a_full_room_they_are_painted_in_turns_and_end_as_they_stand) {
    std::string actors;
    for (int i = 0; i < 8; ++i)
        actors += std::format(R"({}{{"id": "w{}", "costume": "ships:gate", "at": [{}, 120]}})",
                              i == 0 ? "" : ", ", i, 40 + 20 * i);
    auto d = director_of(R"({"format": 7, "space": [320, 200],
      "actors": [)" + actors +
                         "]," + floor_of_it + "}");
    room::live_pictures pictures, at_end;
    pictures.prepare(d, all_of(d), {});
    EXPECT_EQ(pictures.painted(), 8) << "the first time all of them";
    for (int i = 0; i < 8; ++i)
        ASSERT_TRUE(d.walk(i, 60 + 20 * i, 170, false));
    for (int i = 0; i < 10; ++i) {
        d.step();
        pictures.prepare(d, all_of(d), {});
        EXPECT_EQ(pictures.painted(), 4) << i;
    }
    // (Each comes to be as it stands in the end, and where it stands at once.)
    steps(d, 300);
    for (int i = 0; i < 3; ++i) {
        d.step();
        pictures.prepare(d, all_of(d), {});
    }
    at_end.prepare(d, all_of(d), {});
    for (int i = 0; i < 8; ++i) {
        const auto a = pictures.of(d, i, {}, {}), b = at_end.of(d, i, {}, {});
        ASSERT_TRUE(a.picture && b.picture);
        EXPECT_EQ(a.picture->pixels, b.picture->pixels) << i;
    }
}

TEST(room_models, in_a_palette_room_a_model_is_in_its_entries_with_hard_edges) {
    auto d = director_of(a_room());
    content::palette palette;
    palette.colors[1] = {255, 0, 0}, palette.colors[2] = {0, 90, 0}, palette.colors[3] = {9, 9, 9};
    room::live_pictures pictures;
    const room::live_look look{1, &palette};
    pictures.prepare(d, all_of(d), look);
    const auto made = pictures.of(d, d.find("walker"), {}, look);
    ASSERT_TRUE(made.picture);
    EXPECT_EQ(made.picture->format, content::pixel_format::indexed8);
    std::set<int> seen(made.picture->pixels.begin(), made.picture->pixels.end());
    EXPECT_TRUE(seen.contains(0) && (seen.contains(1) || seen.contains(2)));
    EXPECT_LE(*seen.rbegin(), 255);
}

TEST(room_models, a_model_stands_where_the_sprite_made_from_it_does) {
    // (The same model, side and size by both ways: each pixel but those at the edges is the same.)
    const auto bytes = file_of("gate.glb");
    const auto model = formats::decode_gltf(*bytes);
    ASSERT_TRUE(model);
    present::model_sprite_order order;
    order.clips = {{"", "still", false, {}}};
    order.ways = {{"", 30}};
    order.down = 20, order.scale = 4, order.origin_at_feet = true;
    const auto sprite = present::sprite_of_model(*model, order);
    ASSERT_TRUE(sprite) << sprite.error().message;
    auto d = director_of(R"({"format": 7, "space": [320, 200], "camera": {"down": 20, "scale": 400},
      "objects": [{"id": "gate", "sprite": "ships:gate", "at": [100, 100], "turn": 30}]})");
    room::live_pictures pictures;
    pictures.prepare(d, {0}, {});
    const auto live = pictures.of(d, 0, {}, {});
    ASSERT_TRUE(live.picture);
    const auto& frame = sprite->sheet.frames.front();
    int same = 0, other = 0;
    for (int y = 0; y < frame.picture.height; ++y)
        for (int x = 0; x < frame.picture.width; ++x) {
            const auto* const a =
                &frame.picture.pixels[static_cast<std::size_t>(y * frame.picture.width + x) * 4];
            if (a[3] != 255)
                continue;
            const int lx = 100 + frame.part_x - frame.origin_x + x - live.x,
                      ly = 100 + frame.part_y - frame.origin_y + y - live.y;
            const bool in =
                lx >= 0 && ly >= 0 && lx < live.picture->width && ly < live.picture->height;
            const auto* const b =
                in ? &live.picture
                          ->pixels[static_cast<std::size_t>(ly * live.picture->width + lx) * 4]
                   : nullptr;
            bool alike = b && b[3] == 255;
            for (int c = 0; alike && c < 3; ++c)
                alike = std::abs(a[c] - b[c]) <= 3;
            ++(alike ? same : other);
        }
    EXPECT_GT(same, 100);
    EXPECT_LT(other, same / 10);
}

TEST(room_models, one_larger_than_the_room_is_painted_only_where_the_room_is) {
    const auto room_of = [](int height) {
        return director_of(R"({"format": 7, "space": [320, 200],
          "actors": [{"id": "giant", "costume": "ships:gate", "at": [100, 100], "speed": 70,
                      "height": )" +
                           std::to_string(height) + "}]," + floor_of_it + "}");
    };
    auto giant = room_of(9000), person = room_of(60);
    const room::live_look look{3};
    room::live_pictures of_giant, of_person;
    of_giant.prepare(giant, {0}, look), of_person.prepare(person, {0}, look);
    const auto large = of_giant.of(giant, 0, {}, look);
    ASSERT_TRUE(large.picture);
    EXPECT_EQ(large.x, 0);
    EXPECT_EQ(large.y, 0);
    EXPECT_LE(large.w, 320);
    EXPECT_LE(large.h, 200);
    EXPECT_GT(large.w, 200);
    // (It is another picture where it is somewhere else; one the room has place for is not.)
    for (auto* const d : {&giant, &person}) {
        ASSERT_TRUE(d->walk(0, 101, 100, false));
        steps(*d, 200);
    }
    of_giant.prepare(giant, {0}, look), of_person.prepare(person, {0}, look);
    ASSERT_TRUE(giant.walk(0, 102, 100, false));
    steps(giant, 200);
    of_giant.prepare(giant, {0}, look);
    EXPECT_EQ(of_giant.painted(), 1);
    room::live_pictures anew;
    anew.prepare(giant, {0}, look);
    EXPECT_EQ(anew.of(giant, 0, {}, look).picture->pixels,
              of_giant.of(giant, 0, {}, look).picture->pixels);
    of_person.prepare(person, {0}, look);
    EXPECT_EQ(of_person.painted(), 0);
}

TEST(room_models, sizes_past_all_numbers_are_kept_within_them) {
    // (A thing seen from its side alone may reach any way into the room.)
    test::glb_maker deep;
    const auto box = deep.box({-1, 0, -1e11f}, {1, 2, 1e11f});
    deep.json["meshes"] = {
        {{"primitives", {{{"attributes", {{"POSITION", box.first}}}, {"indices", box.second}}}}}};
    deep.json["nodes"] = {{{"mesh", 0}}};
    deep.json["scenes"] = {{{"nodes", {0}}}};
    deep.json["scene"] = 0;
    const auto read = formats::decode_gltf(deep.file());
    ASSERT_TRUE(read) << read.error().message;
    room::figure_ask ask;
    ask.camera.down = 0;
    ask.as.height = 20, ask.as.turn = 0;
    const auto figure = room::figure_of_model(
        std::make_shared<present::mesh_model>(present::make_mesh_model(*read)),
        std::make_shared<supply::model_moves>(), ask);
    ASSERT_TRUE(figure) << figure.error().message;
    EXPECT_LE((*figure)->shape.half, room::ceilings::place);
    EXPECT_EQ((*figure)->shape.tall, 20);
    // (And of what is painted most may be far beside the part that is wanted.)
    present::mesh_model far;
    auto& part = far.parts.emplace_back();
    part.points.resize(6);
    const std::array<std::array<float, 2>, 6> at{
        {{0, 0}, {8, 0}, {0, 8}, {1e18f, 0}, {1e18f, 9}, {2e18f, 0}}};
    for (std::size_t i = 0; i < at.size(); ++i)
        part.points[i].x = at[i][0], part.points[i].y = at[i][1];
    part.indices = {0, 1, 2, 3, 4, 5};
    present::figure_view view;
    view.wanted = {-20, -20, 20, 20};
    present::figure_painter painter;
    present::figure_picture out;
    for (const double turn : {0.0, 180.0}) {
        view.turn = turn;
        painter.paint({{&far, nullptr, {}}}, view, {}, 1, out);
        int seen = 0;
        for (std::size_t i = 3; i < out.picture.pixels.size(); i += 4)
            seen += out.picture.pixels[i] != 0;
        EXPECT_NEAR(seen, 36, 8) << turn;
    }
}
