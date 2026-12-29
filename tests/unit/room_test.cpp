// Rooms: the reader of a room's set file (and its refusals, a file cut or spoilt anywhere among
// them), the room as it is played (the hit test, the keys' order, states and their tags, its own
// numbers, captions), and the example pack small-trade's lamp wheel through its real screens:
// entered from Pell's talk, pointed at and pulled with the mouse, gone through with the keys and a
// pad, left by its door and by Escape, the same in every replay.
#include "games/common/campaign/campaign.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/room/room_set.h"
#include "games/wide/supply/sprite_json.h"
#include "input/recording.h"
#include "render/indexed_renderer.h"
#include "temp_root.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path example = source / "packs/examples/small-trade";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// What reading `text` as a set file says is wrong (empty: nothing).
std::string refusal(const std::string& text) {
    const auto read = room::read_set(text, "rooms/test.json");
    return read ? std::string() : read.error().message;
}

// ---- a sprite of the tests' own -----------------------------------------------------------------

/// A sheet of `n` frames side by side, 8 x 8 each, frame k in colour k + 1, its left half clear in
/// its top row.
content::image strip(int n) {
    content::image s;
    s.width = 8 * n, s.height = 8;
    s.pixels.assign(static_cast<std::size_t>(s.width) * 8, 0);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < s.width; ++x)
            if (!(y == 0 && x % 8 < 4))
                s.pixels[static_cast<std::size_t>(y * s.width + x)] =
                    static_cast<std::uint8_t>(x / 8 + 1);
    s.pal.emplace();
    return s;
}

/// A sprite of four frames, its origin at the middle of each frame's foot (4, 7): `idle` (frames 0
/// and 1, 3 ticks each, for ever), `spin` (2, twice, firing "click" on it) and `shut` (3).
std::shared_ptr<const animation::sprite_sheet> wheel_sheet(const std::string& hit = "pixels") {
    const std::string text = R"({"format": 1, "sheet": "s.png", "hit": ")" + hit + R"(", "frames": [
        {"cut": [0, 0, 8, 8], "origin": [4, 7], "ticks": 3},
        {"cut": [8, 0, 8, 8], "origin": [4, 7], "ticks": 3},
        {"cut": [16, 0, 8, 8], "origin": [4, 7], "ticks": 2},
        {"cut": [24, 0, 8, 8], "origin": [4, 7], "ticks": 5}],
      "tags": {"idle": {"from": 0, "to": 1}, "spin": {"from": 2, "to": 2, "repeat": 2},
               "shut": {"from": 3, "to": 3, "repeat": 1}},
      "events": {"spin": {"2": "click"}}})";
    auto read = supply::read_sprite(
        text, "sprites/wheel.json",
        [](const std::string&) -> core::result<content::image> { return strip(4); }, {});
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return read ? std::make_shared<const animation::sprite_sheet>(std::move(*read)) : nullptr;
}

room::room_setup setup_with(std::shared_ptr<const animation::sprite_sheet> sheet,
                            std::int64_t seed = 1) {
    room::room_setup s;
    s.space = {64, 48};
    s.seed = seed;
    s.sprite = [sheet](const std::string& name)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> {
        if (name == "wheel")
            return sheet;
        return core::fail(core::errc::not_found, "sprites/" + name + ".json: no such file");
    };
    return s;
}

room::object_record object_of(const std::string& json_text) {
    auto read = room::read_object(nlohmann::json::parse(json_text), "test", "the object");
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return read ? *read : room::object_record{};
}

} // namespace

// ---- the set file -------------------------------------------------------------------------------

TEST(room_set, a_set_is_read_with_its_space_backdrop_and_objects) {
    const auto read =
        room::read_set(text_of(example / "rooms/lamp_wheel.json"), "rooms/lamp_wheel.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(read->space_given);
    EXPECT_EQ(read->space.width, 640);
    EXPECT_EQ(read->space.height, 360);
    EXPECT_EQ(read->backdrop, "lamp_hall");
    EXPECT_EQ(read->seed, 7);
    EXPECT_TRUE(read->outline) << "unless it says otherwise";
    const auto plain = room::read_set(R"({"format": 1, "outline": false})", "rooms/plain.json");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_FALSE(plain->outline);
    EXPECT_FALSE(room::read_set(R"({"format": 1, "outline": 0})", "rooms/plain.json"));
    ASSERT_EQ(read->objects.size(), 5u);
    EXPECT_EQ(read->objects[4].exit, (room::exit_record{false, "store_room", "hall"}));
    ASSERT_EQ(read->entries.size(), 1u);
    EXPECT_EQ(read->entries[0].id, "store");
    const auto& door = read->objects[0];
    EXPECT_EQ(door.id, "door");
    EXPECT_EQ(door.name, "The door to the quay");
    EXPECT_TRUE(door.sprite.empty());
    EXPECT_EQ(door.area.what, room::area_record::kind::box);
    EXPECT_EQ(door.area.w, 104);
    const auto& wheel = read->objects[2];
    EXPECT_EQ(wheel.sprite, "lamp_wheel");
    EXPECT_EQ(wheel.x, 320);
    EXPECT_EQ(wheel.y, 296);
    EXPECT_EQ(wheel.states.size(), 4u);
    EXPECT_EQ(wheel.states.at("win").next, "idle");
    EXPECT_EQ(wheel.state, "idle");
    EXPECT_EQ(wheel.area.what, room::area_record::kind::sprite);
    EXPECT_EQ(wheel.walk_to, (std::pair{404, 312}));
    EXPECT_EQ(wheel.walk_facing, room::facing::w);
    // (Its walking: the floor, a notch about the wheel's foot; the scale line; the captain.)
    EXPECT_EQ(read->format, 3) << "its exit and entry";
    ASSERT_TRUE(read->walks);
    EXPECT_EQ(read->walks->areas().size(), 1u);
    ASSERT_TRUE(read->scale);
    EXPECT_EQ(read->scale->at(290), 92);
    EXPECT_EQ(read->scale->at(354), 108);
    ASSERT_EQ(read->actors.size(), 1u);
    EXPECT_EQ(read->actors[0].id, "captain");
    EXPECT_EQ(read->actors[0].sprite, "captain");
    ASSERT_TRUE(read->actors[0].actor);
    EXPECT_TRUE(read->actors[0].actor->player);
    EXPECT_EQ(read->actors[0].actor->faces, room::facing::w);
    // (An object with a sprite and no states has one, idle, playing its tag.)
    const auto lone = object_of(R"({"id": "lamp", "sprite": "wheel", "tag": "spin"})");
    EXPECT_EQ(lone.states.at("idle").tag, "spin");
    EXPECT_EQ(lone.state, "idle");
    EXPECT_FALSE(lone.name.has_value());
    const auto poly = object_of(
        R"({"id": "rug", "name": "A rug", "at": [10, 20], "area": {"poly": [[0, 0], [8, 0], [0, 6]]}})");
    EXPECT_EQ(poly.area.what, room::area_record::kind::poly);
    EXPECT_EQ(poly.area.points.size(), 3u);
}

TEST(room_set, what_is_wrong_is_refused_naming_the_file_and_the_place) {
    const std::string head = R"({"format": 1, "objects": [)";
    const std::vector<std::pair<std::string, std::string>> cases{
        {"[]", "must be an object"},
        {"{}", "'format' is needed (1)"},
        {R"({"format": 7})",
         "'format' must be 1, 2 for a room with walking, 3 for one with entries or exits, 4 for "
         "one with windows, 5 for one with emitters, or 6 for one with 'arrows'"},
        {R"({"format": 1, "bodies": []})", "there is nothing called 'bodies'"},
        {R"({"format": 1, "space": [8, 8]})", "'space' must be two whole numbers from 16 to 4096"},
        {R"({"format": 1, "backdrop": "../x"})", "'backdrop' must be a plain name"},
        {R"({"format": 1, "colour": 256})", "'colour' must be a whole number from 0 to 255"},
        {R"({"format": 1, "seed": -1})", "'seed' must be a whole number from 0 to 2147483647"},
        {R"({"format": 1, "objects": {}})", "'objects' must be a list of objects"},
        {head + R"(3]})", "objects[0]: an object is an object, with 'id'"},
        {head + R"({"name": "x"}]})", "objects[0]: 'id' is needed"},
        {head + R"({"id": "Door"}]})", "objects[0]: 'id' must be a name of 1 to 24 lower case"},
        {head + R"({"id": "door", "name": "x", "area": {"box": [0, 0, 4, 4]}},
                  {"id": "door", "name": "y", "area": {"box": [0, 0, 4, 4]}}]})",
         "objects[1]: there is an object with the id 'door' already"},
        {head + R"({"id": "door", "name": "x"}]})",
         "objects[0] (door): an object without a 'sprite' (a hotspot) needs an 'area'"},
        {head + R"({"id": "door", "area": {"box": [0, 0, 4, 4]}}]})",
         "objects[0] (door): an object without a 'sprite' is a hotspot, which is only found by its "
         "'name'"},
        {head + R"({"id": "door", "name": "", "area": {"box": [0, 0, 4, 4]}}]})",
         "'name' must be words, 1 to 4000 letters"},
        {head + R"({"id": "door", "name": "x", "area": {"box": [0, 0, 0, 4]}}]})",
         "objects[0] (door).area: 'box' must be four whole numbers"},
        {head + R"({"id": "door", "name": "x", "area": {"poly": [[0, 0], [1, 1]]}}]})",
         "'poly' must be a list of 3 to 256 corners"},
        {head + R"({"id": "door", "name": "x", "area": {"circle": 3}}]})",
         "'area' must be {\"box\": [x, y, width, height]} or {\"poly\""},
        {head + R"({"id": "door", "name": "x", "area": {"poly": [[0, 0], [1, 1], [2, "a"]]}}]})",
         "objects[0] (door).area.poly[2]: a corner must be two whole numbers"},
        {head + R"({"id": "w", "sprite": "wheel", "at": [70000, 0]}]})",
         "objects[0] (w): 'at' must be two whole numbers from -65536 to 65536"},
        {head +
             R"({"id": "w", "sprite": "wheel", "tag": "idle", "states": {"idle": {"tag": "idle"}}}]})",
         "give 'states' or 'tag', not both"},
        {head + R"({"id": "w", "name": "x", "area": {"box": [0, 0, 1, 1]}, "tag": "idle"}]})",
         "'states', 'state' and 'tag' are of an object with a 'sprite'"},
        {head +
             R"({"id": "w", "sprite": "wheel", "states": {"idle": {"tag": "idle", "next": "gone"}}}]})",
         "objects[0] (w).states.idle: 'next' names the state 'gone', which the object has not"},
        {head + R"({"id": "w", "sprite": "wheel", "states": {"spin": {"tag": "spin"}}}]})",
         "'state' names the state 'idle', which the object has not"},
        {head + R"({"id": "w", "sprite": "wheel", "states": {"spin": {}}}]})",
         "objects[0] (w).states.spin: 'tag' is needed"},
        {head + R"({"id": "w", "sprite": "wheel", "states": {"Spin": {"tag": "spin"}}}]})",
         "'Spin' is no name of a state"},
        {head + R"({"id": "w", "sprite": "wheel", "state": "idle"}]})",
         "'state' is of an object with 'states'"},
        {head + R"({"id": "w", "sprite": "wheel", "tag": "a b"}]})", "'tag' must name a tag"},
        {"{\"format\": 1,", "is not JSON"},
    };
    for (const auto& [text, want] : cases) {
        const auto said = refusal(text);
        EXPECT_NE(said.find("rooms/test.json: "), std::string::npos) << text << "\n" << said;
        EXPECT_NE(said.find(want), std::string::npos)
            << text << "\nsaid: " << said << "\nwanted: " << want;
    }
}

TEST(room_set, a_damaged_file_is_refused_cut_or_spoilt_anywhere_and_its_ceilings_hold) {
    const auto good = text_of(example / "rooms/lamp_wheel.json");
    ASSERT_TRUE(room::read_set(good, "rooms/lamp_wheel.json"));
    // (Every length it may be cut to, and every byte spoilt three ways: refused or read, never a
    // crash.)
    for (std::size_t n = 0; n < good.size(); ++n)
        static_cast<void>(room::read_set(good.substr(0, n), "cut"));
    for (std::size_t i = 0; i < good.size(); ++i)
        for (const char spoilt : {'\0', '[', '9'}) {
            auto text = good;
            text[i] = spoilt;
            static_cast<void>(room::read_set(text, "spoilt"));
        }
    std::mt19937 random(11);
    for (int round = 0; round < 400; ++round) {
        auto text = good;
        for (int k = 0; k < 6; ++k)
            text[random() % text.size()] = static_cast<char>(random() & 0xFF);
        static_cast<void>(room::read_set(text, "random"));
    }
    // The technical ceilings: lists inside lists, objects, corners, the file's size.
    EXPECT_NE(refusal(std::string(300, '[') + std::string(300, ']')).find("more than 256 deep"),
              std::string::npos);
    std::string many = R"({"format": 1, "objects": [)";
    for (int i = 0; i <= room::ceilings::objects; ++i)
        many += (i ? "," : "") + std::string(R"({"id": "o)") + std::to_string(i) +
                R"(", "name": "o", "area": {"box": [0, 0, 1, 1]}})";
    EXPECT_NE(refusal(many + "]}").find("more than 4096 objects (a technical ceiling)"),
              std::string::npos);
    EXPECT_NE(refusal(std::string(room::ceilings::file_bytes + 1, ' ')).find("larger than 16 MiB"),
              std::string::npos);
}

// ---- the room as it is played -------------------------------------------------------------------

TEST(room_director, a_point_finds_the_topmost_object_by_its_area_or_its_sprites_pixels) {
    room::director d(setup_with(wheel_sheet()));
    ASSERT_TRUE(d.add(
        object_of(R"({"id": "floor", "name": "The floor", "area": {"box": [0, 30, 64, 18]}})")));
    ASSERT_TRUE(d.add(object_of(
        R"({"id": "rug", "name": "A rug", "at": [20, 30], "area": {"poly": [[0, 0], [16, 0], [0, 12]]}})")));
    ASSERT_TRUE(d.add(
        object_of(R"({"id": "wheel", "name": "The wheel", "sprite": "wheel", "at": [40, 37]})")));
    ASSERT_TRUE(d.add(object_of(R"({"id": "lamp", "sprite": "wheel", "at": [10, 10]})")));
    // (The wheel's frame lies from (36, 30) to (43, 37); its top row's left half is clear.)
    EXPECT_EQ(d.hit(38, 33), 2);
    EXPECT_EQ(d.hit(37, 30), 0) << "a clear pixel of the wheel: the floor under it";
    EXPECT_EQ(d.hit(41, 30), 2);
    EXPECT_EQ(d.hit(22, 31), 1) << "inside the rug's triangle";
    EXPECT_EQ(d.hit(34, 41), 0) << "outside it: the floor";
    EXPECT_EQ(d.hit(8, 8), -1) << "the lamp has no name: it is not pointed at";
    EXPECT_EQ(d.hit(5, 5), -1);
    // A layer over the others draws later and is found first; a hidden object is never found.
    ASSERT_TRUE(d.add(object_of(
        R"({"id": "sign", "name": "A sign", "layer": 1, "area": {"box": [36, 30, 8, 8]}})")));
    EXPECT_EQ(d.hit(38, 33), 4);
    d.show(4, false);
    EXPECT_EQ(d.hit(38, 33), 2);
    // The draw order: by layer, then by the place's down, then as made.
    EXPECT_EQ(d.draw_order(), (std::vector<int>{0, 3, 1, 2, 4}));
    // A sprite whose hit is its box is hit at a clear pixel too.
    room::director boxed(setup_with(wheel_sheet("box")));
    ASSERT_TRUE(
        boxed.add(object_of(R"({"id": "wheel", "name": "W", "sprite": "wheel", "at": [40, 37]})")));
    EXPECT_EQ(boxed.hit(37, 30), 0);
    EXPECT_EQ(boxed.bounds(0), (render::rect{36, 30, 8, 8}));
}

TEST(room_set, a_name_of_only_invisible_characters_shows_no_tip) {
    EXPECT_TRUE(room::silent_name("\xE2\x80\x8B"));
    EXPECT_TRUE(room::silent_name(" \xE2\x80\x8B\xEF\xBB\xBF "));
    EXPECT_FALSE(room::silent_name("Pull"));
    EXPECT_FALSE(room::silent_name("\xE2\x80\x8Bx"));
    EXPECT_FALSE(room::silent_name("\xE2\x80"));
    // The spaces that draw as blank, the soft hyphen and a carriage return are silent too.
    for (const char* blank :
         {"\xC2\xA0", "\xC2\xAD", "\xE2\x80\x80", "\xE2\x80\x85", "\xE2\x80\x8A", "\xE2\x80\xAF",
          "\xE3\x80\x80", "\r", " \r\n\t\xC2\xA0\xE2\x80\x8B"})
        EXPECT_TRUE(room::silent_name(blank)) << blank;
    // (Not the characters beside them: a hyphen, a left-to-right mark, an ideographic full stop,
    // an inverted exclamation mark.)
    for (const char* seen : {"\xE2\x80\x90", "\xE2\x80\x8E", "\xE3\x80\x82", "\xC2\xA1"})
        EXPECT_FALSE(room::silent_name(seen)) << seen;
}

TEST(room_director, the_keys_go_through_what_is_pointed_at_from_left_to_right) {
    room::director d(setup_with(wheel_sheet()));
    ASSERT_TRUE(
        d.add(object_of(R"({"id": "right", "name": "R", "area": {"box": [50, 0, 4, 4]}})")));
    ASSERT_TRUE(d.add(object_of(R"({"id": "low", "name": "L", "area": {"box": [0, 30, 4, 4]}})")));
    ASSERT_TRUE(d.add(object_of(R"({"id": "high", "name": "H", "area": {"box": [0, 2, 4, 4]}})")));
    ASSERT_TRUE(d.add(object_of(R"({"id": "unnamed", "sprite": "wheel", "at": [20, 20]})")));
    ASSERT_TRUE(d.add(object_of(
        R"({"id": "hidden", "name": "X", "shown": false, "area": {"box": [9, 9, 2, 2]}})")));
    EXPECT_EQ(d.key_order(), (std::vector<int>{2, 1, 0}));
}

TEST(room_director, a_state_plays_its_tag_and_goes_to_its_next_as_the_tag_ends) {
    room::director d(setup_with(wheel_sheet()));
    const auto made = d.add(object_of(R"({"id": "wheel", "name": "W", "sprite": "wheel",
        "states": {"idle": {"tag": "idle"}, "spin": {"tag": "spin", "next": "shut"},
                   "shut": {"tag": "shut", "next": "idle"}}})"));
    ASSERT_TRUE(made) << made.error().message;
    const auto& o = d.at(*made);
    EXPECT_EQ(o.state, "idle");
    EXPECT_EQ(o.figure->body().frame(), 0);
    static_cast<void>(d.take_events());
    const auto before = o.ends;
    ASSERT_TRUE(d.set_state(*made, "spin"));
    EXPECT_EQ(o.ends, before + 1) << "a tag played over counts as one ended";
    // (Its first frame fires its name as the state begins, and again as the frame comes round.)
    EXPECT_EQ(d.take_events(), (std::vector<std::pair<int, std::string>>{{0, "click"}}));
    std::vector<std::string> states;
    std::vector<std::pair<int, std::string>> events;
    for (int t = 0; t < 12; ++t) {
        d.step();
        states.push_back(o.state);
        for (auto& e : d.take_events())
            events.push_back(std::move(e));
    }
    // spin: two passes of 2 ticks, then shut for 5, then idle.
    EXPECT_EQ(states, (std::vector<std::string>{"spin", "spin", "spin", "shut", "shut", "shut",
                                                "shut", "shut", "idle", "idle", "idle", "idle"}));
    EXPECT_EQ(events, (std::vector<std::pair<int, std::string>>{{0, "click"}}));
    EXPECT_EQ(d.tick(), 12);
    EXPECT_FALSE(d.set_state(*made, "gone"));
    EXPECT_FALSE(d.play(*made, "nothing"));
    EXPECT_TRUE(d.play(*made, "shut"));
    EXPECT_EQ(o.state, "idle") << "a tag played leaves the state as it is";
}

TEST(room_director, an_object_is_refused_for_a_sprite_it_cannot_have_or_an_id_taken) {
    room::director d(setup_with(wheel_sheet()));
    const auto missing = d.add(object_of(R"({"id": "w", "sprite": "nothing", "tag": "idle"})"));
    ASSERT_FALSE(missing);
    EXPECT_NE(
        missing.error().message.find("the object 'w': the sprite 'nothing': sprites/nothing.json"),
        std::string::npos)
        << missing.error().message;
    const auto no_tag = d.add(object_of(R"({"id": "w", "sprite": "wheel", "tag": "dance"})"));
    ASSERT_FALSE(no_tag);
    EXPECT_NE(
        no_tag.error().message.find("the state 'idle': the sprite 'wheel' has no tag 'dance'"),
        std::string::npos)
        << no_tag.error().message;
    ASSERT_TRUE(d.add(object_of(R"({"id": "w", "sprite": "wheel"})")));
    const auto again = d.add(object_of(R"({"id": "w", "sprite": "wheel"})"));
    ASSERT_FALSE(again);
    EXPECT_NE(again.error().message.find("there is an object with the id 'w' already"),
              std::string::npos);
}

TEST(room_director, its_own_numbers_follow_its_seed_and_captions_go_at_their_ticks) {
    const auto draws = [](std::int64_t seed) {
        room::director d(setup_with(wheel_sheet(), seed));
        std::vector<int> out;
        for (int i = 0; i < 20; ++i)
            out.push_back(d.random(100));
        return out;
    };
    EXPECT_EQ(draws(7), draws(7));
    EXPECT_NE(draws(7), draws(8));
    room::director d(setup_with(wheel_sheet()));
    room::caption brief;
    brief.text = "brief";
    brief.until = 3;
    const auto first = d.add_caption(brief);
    room::caption kept;
    kept.text = "kept";
    const auto second = d.add_caption(kept);
    ASSERT_TRUE(first && second);
    for (int t = 0; t < 3; ++t) {
        EXPECT_EQ(d.captions().size(), 2u) << t;
        d.step();
    }
    ASSERT_EQ(d.captions().size(), 1u);
    EXPECT_EQ(d.captions().front().text, "kept");
    d.clear_caption(*second);
    EXPECT_TRUE(d.captions().empty());
}

// ---- the example's lamp wheel, through its real screens -----------------------------------------

namespace {

/// The pixels of the picture a place of the room (in its units) is at: two to a unit.
std::pair<int, int> pixels_of(int x, int y) {
    return {x * 2, y * 2};
}

/// small-trade run as the launcher runs it, played by its recording recordings/wheel.input to its
/// tick `until` (none: its end), with the seed it says.
struct wheel_run {
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    explicit wheel_run(const std::string& name, std::optional<std::uint64_t> until = std::nullopt)
        : run(test_files::temp_root() / ("room_saves_" + name), example.string()) {
        const auto file = example / "recordings/wheel.input";
        auto recording = input::parse_recording(text_of(file), file.string());
        EXPECT_TRUE(recording) << recording.error().message;
        if (!recording)
            return;
        if (until) {
            std::erase_if(recording->steps,
                          [&](const input::recorded_step& s) { return s.tick >= *until; });
            recording->end = *until;
        }
        run.request.intro = recording->intro;
        EXPECT_TRUE(run.start());
        if (!run.session)
            return;
        // (On the menus' pages it was recorded with, as the program replays it.)
        run.preferences->change(
            [&](settings::settings& s) { s.menus.new_pages = recording->new_menus; });
        run.host->random().seed(recording->seed);
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        EXPECT_TRUE(walk->play(*recording));
    }
    room::screen* room() const {
        return run.session ? dynamic_cast<room::screen*>(run.session->screens().top()) : nullptr;
    }
    std::int64_t variable(const std::string& name) const {
        auto* vars = run.game->mod_variables();
        const auto at = vars ? vars->find(name) : decltype(vars->end()){};
        return vars && at != vars->end() ? at->second : 0;
    }
    void point(int x, int y) {
        const auto [px, py] = pixels_of(x, y);
        walk->feed({input::input_event::kind::pointer, {}, false, px - 2, py - 2});
        walk->run_ticks(1);
        walk->feed({input::input_event::kind::pointer, {}, false, px, py});
        walk->run_ticks(1);
    }
    void click() {
        walk->feed(long_ebb_tests::key("mouse:left", true));
        walk->feed(long_ebb_tests::key("mouse:left", false));
        walk->run_ticks(2);
    }
    /// Runs until the wheel offers another pull (its choice is up), `ticks` at the most.
    bool to_the_choice(int ticks = 800) {
        for (int t = 0; t < ticks; ++t) {
            if (room() && room()->room().choice())
                return true;
            if (!walk->run_ticks(1))
                return false;
        }
        return room() && room()->room().choice();
    }
};

} // namespace

TEST(room_screen, the_wheel_is_entered_from_pells_talk_pointed_at_pulled_and_left_by_its_door) {
    // (The recording to the tick before the wheel is pointed at: the room has been entered.)
    wheel_run w("door", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << "on top: " << w.walk->screen_name();
    EXPECT_EQ(w.walk->screen_name(), "room.lamp_wheel");
    EXPECT_EQ(w.variable("room.lamp_wheel.entered"), 1);
    const int wheel = room->room().find("wheel"), door = room->room().find("door");
    ASSERT_GE(wheel, 0);
    ASSERT_GE(door, 0);
    // (The pointer rests where the talk's line was, on the wheel's tray: what is under it is
    // pointed at from the room's first tick, though it has not moved.)
    EXPECT_EQ(room->pointed(), wheel);
    // The pointer over the wheel points at it, by its pixels (and not over the clear corner of its
    // frame, at its top right: the wall).
    w.point(320, 230);
    EXPECT_EQ(room->pointed(), wheel);
    EXPECT_FALSE(room->chosen_by_keys());
    w.point(373, 155);
    EXPECT_EQ(room->pointed(), -1);
    // A click pulls it: a token is spent at once, and the reels turn while it blocks.
    w.point(320, 230);
    w.click();
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 1);
    EXPECT_TRUE(room->blocked());
    EXPECT_EQ(room->room().at(wheel).state, "spin");
    // While it blocks, nothing is pointed at and a click does nothing.
    w.point(88, 190);
    w.click();
    EXPECT_EQ(w.walk->screen_name(), "room.lamp_wheel");
    // The reels stop at 105 ticks, and the wheel says how the pull came out, over itself.
    ASSERT_TRUE(w.walk->run_ticks(105));
    EXPECT_NE(room->room().at(wheel).state, "spin");
    ASSERT_EQ(room->room().lines().size(), 1u);
    EXPECT_EQ(room->room().lines()[0].object, wheel);
    EXPECT_TRUE(room->room().lines()[0].skippable);
    // Then, its lights done, it offers another pull in the strip: the pointer takes the second
    // answer, and it is idle and open to the pointer again.
    ASSERT_TRUE(w.to_the_choice());
    EXPECT_TRUE(room->blocked());
    EXPECT_EQ(room->room().choice()->answers,
              (std::vector<std::string>{"Pull again.", "Leave the wheel be."}));
    EXPECT_EQ(room->strip_chosen(), 1) << "the default is chosen as it comes up";
    ASSERT_EQ(room->room().lines().size(), 1u) << "its question, over the wheel";
    EXPECT_EQ(room->room().lines()[0].text, "Another pull?");
    render::indexed_renderer measuring;
    const auto keys = ui::default_bindings();
    input::input_state idle(keys);
    ui::theme colours;
    const ui::screen_context drawing{measuring, idle, w.run.game->font(), colours, 9};
    const auto strip = room->strip_drawn(drawing);
    ASSERT_TRUE(strip);
    ASSERT_EQ(strip->bands.size(), 2u);
    EXPECT_LT(strip->area.w, 640 / 2) << "two short answers are not the room's width";
    const auto spoke = room->room().bounds(wheel);
    ASSERT_TRUE(spoke);
    EXPECT_GE(strip->area.y, spoke->y + spoke->h / 2) << "clear of who asks";
    const auto second = strip->band(1);
    // Beside the menu there is nothing to click.
    w.point(strip->area.x - 8, second.y + second.h / 2);
    w.click();
    EXPECT_TRUE(room->room().choice());
    w.point(second.x + second.w / 2, second.y + second.h / 2);
    w.click();
    EXPECT_FALSE(room->room().choice());
    EXPECT_TRUE(room->room().lines().empty()) << "the question goes with the choice";
    ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_FALSE(room->blocked());
    EXPECT_EQ(room->room().at(wheel).state, "idle");
    // The door, a hotspot, leaves the room: back to Pell's talk, which goes on.
    w.point(88, 190);
    EXPECT_EQ(room->pointed(), door);
    w.click();
    EXPECT_EQ(w.walk->screen_name(), "talk");
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 1);
}

TEST(room_screen, the_keys_and_a_pad_go_through_the_room_and_act_and_escape_leaves) {
    wheel_run w("keys", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    const int door = room->room().find("door"), rules = room->room().find("rules"),
              wheel = room->room().find("wheel"), window = room->room().find("window"),
              back = room->room().find("back");
    // Tab goes from left to right (the door, the rules, the wheel, the window, the way to the
    // store room) and round, from the wheel the pointer rests on; Shift-Tab back; the arrows too.
    // (The captain, who has no name, is not among them.)
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_EQ(room->pointed(), window);
    EXPECT_TRUE(room->chosen_by_keys());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_EQ(room->pointed(), back);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_EQ(room->pointed(), door);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_EQ(room->pointed(), rules);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:right"));
    EXPECT_EQ(room->pointed(), wheel);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_EQ(room->pointed(), window);
    ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_shift", "key:tab"));
    EXPECT_EQ(room->pointed(), wheel);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:up"));
    EXPECT_EQ(room->pointed(), rules);
    // A pad: its shoulders go through them, its South acts, its East leaves.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "pad:right_shoulder"));
    EXPECT_EQ(room->pointed(), wheel);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "pad:left_shoulder"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "pad:right_shoulder"));
    EXPECT_EQ(room->pointed(), wheel);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "pad:south"));
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 1);
    EXPECT_TRUE(room->blocked());
    // While it blocks the keys go nowhere; Return (the keys' act) waits for it.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_EQ(room->pointed(), wheel);
    // At its choice the keys go through the answers (Up, Tab) and Return takes one: another pull.
    ASSERT_TRUE(w.to_the_choice());
    EXPECT_EQ(room->strip_chosen(), 1);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:up"));
    EXPECT_EQ(room->strip_chosen(), 0);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_EQ(room->strip_chosen(), 1);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "pad:right_shoulder"));
    EXPECT_EQ(room->strip_chosen(), 0) << "round from the last to the first";
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 2);
    // Escape leaves however it is, in the middle of the spin: the pull was settled as it began.
    ASSERT_TRUE(room->blocked());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    EXPECT_EQ(w.walk->screen_name(), "talk");
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 2);
}

TEST(room_screen, the_wheel_plays_the_same_in_every_replay_and_draws_the_same_pictures) {
    // Two runs of the whole recording: the same state, the same wins, the same pictures at each
    // of their ticks.
    std::vector<std::uint64_t> states;
    std::vector<std::vector<std::uint8_t>> pictures;
    for (int run = 0; run < 2; ++run) {
        wheel_run w("again_" + std::to_string(run));
        ASSERT_TRUE(w.walk);
        ASSERT_NE(w.room(), nullptr);
        states.push_back(w.walk->state_hash());
        // (Drawn: the rules read, framed by the keys, the wheel's reels at rest.)
        const auto& image = w.run.session->draw();
        pictures.push_back(image.pixels);
        EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 2);
    }
    EXPECT_EQ(states[0], states[1]);
    EXPECT_EQ(pictures[0], pictures[1]);
}

TEST(room_screen, a_room_named_by_a_talk_that_no_script_registers_is_not_entered) {
    // (A copy of the example whose script registers no room: the talk's line goes on, and the
    // error stream says why.)
    const fs::path dir = test_files::temp_root() / "room_no_script" / "small-trade";
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    fs::copy(example, dir, fs::copy_options::recursive);
    std::ofstream(dir / "scripts/wheel.lua", std::ios::binary) << "-- no rooms\n";
    long_ebb_tests::long_ebb_run run(test_files::temp_root() / "room_no_script_saves",
                                     dir.string());
    ASSERT_TRUE(run.start());
    ASSERT_TRUE(run.game->begin_new_game(1));
    std::string why;
    EXPECT_EQ(run.game->make_room("lamp_wheel", "", why), nullptr);
    EXPECT_EQ(why, "no script registered a room called 'lamp_wheel'");
}

TEST(room_screen, what_is_under_a_still_pointer_is_found_again_at_every_tick) {
    wheel_run w("still", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    const int wheel = room->room().find("wheel");
    // The pointer on the wall to the wheel's right: nothing.
    w.point(420, 230);
    EXPECT_EQ(room->pointed(), -1);
    // The wheel moved under the still pointer is pointed at, and hidden is let go, at the next
    // tick.
    room->room().place(wheel, 420, 296);
    ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_EQ(room->pointed(), wheel);
    room->room().show(wheel, false);
    ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_EQ(room->pointed(), -1);
    room->room().show(wheel, true);
    ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_EQ(room->pointed(), wheel);
    // Pulled with the pointer still: as the handler that blocks ends, the wheel is pointed at again
    // with no move of the pointer.
    w.click();
    EXPECT_TRUE(room->blocked());
    // (Its choice answered with the keys: the pointer stays where it is.)
    ASSERT_TRUE(w.to_the_choice());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    for (int t = 0; t < 400 && room->blocked(); ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_FALSE(room->blocked());
    ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_EQ(room->pointed(), wheel);
    EXPECT_FALSE(room->chosen_by_keys());
    // What the keys chose stays chosen while the pointer stays still.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_TRUE(room->chosen_by_keys());
    const int chosen = room->pointed();
    EXPECT_NE(chosen, wheel);
    ASSERT_TRUE(w.walk->run_ticks(5));
    EXPECT_EQ(room->pointed(), chosen);
}

TEST(room_director, its_captions_and_sounds_numbers_are_never_given_twice_and_its_ceilings_hold) {
    room::director d(setup_with(wheel_sheet()));
    // (A sound or a caption is numbered in 64 bits: no number comes round to one given before.)
    room::caption c;
    c.text = "one";
    const auto first = d.add_caption(c);
    ASSERT_TRUE(first);
    EXPECT_EQ(*first, 1);
    d.clear_caption(std::int64_t{1} << 40); // (no such caption: nothing is taken away)
    EXPECT_EQ(d.captions().size(), 1u);
    // Sounds started, stopped and tunes asked for: 4096 in a tick, the next refused.
    for (int i = 0; i < room::ceilings::sound_orders; ++i)
        ASSERT_TRUE(i % 2 ? d.music("tune") : d.stop_sound(std::int64_t{1} << 40, 0)) << i;
    const auto past = d.sound("cue");
    ASSERT_FALSE(past);
    EXPECT_NE(past.error().message.find("more than 4096 sounds started or stopped and tunes asked "
                                        "for in one tick (a technical ceiling)"),
              std::string::npos)
        << past.error().message;
    EXPECT_FALSE(d.music("tune"));
    EXPECT_EQ(d.take_sounds().size(), 4096u);
    EXPECT_TRUE(d.sound("cue")) << "taken, the orders of the next tick are counted afresh";
    // The names frames fire: past 65536 in a tick a tag played is refused.
    const auto made = d.add(object_of(R"({"id": "w", "sprite": "wheel",
        "states": {"idle": {"tag": "idle"}, "spin": {"tag": "spin"}}})"));
    ASSERT_TRUE(made);
    static_cast<void>(d.take_events());
    bool refused = false;
    for (int i = 0; i <= room::ceilings::events + 1 && !refused; ++i)
        if (const auto played = d.set_state(*made, "spin"); !played) {
            refused = true;
            EXPECT_NE(played.error().message.find("65536 names of their frames in this tick "
                                                  "already (a technical ceiling)"),
                      std::string::npos)
                << played.error().message;
            EXPECT_EQ(i, room::ceilings::events);
        }
    EXPECT_TRUE(refused);
    EXPECT_TRUE(d.fault().empty()) << "refused, not dropped";
    EXPECT_EQ(d.take_events().size(), static_cast<std::size_t>(room::ceilings::events));
    d.step();
    EXPECT_TRUE(d.set_state(*made, "spin")) << "a new tick";
}

TEST(room_set, names_and_captions_count_letters_not_bytes) {
    EXPECT_TRUE(room::letters_within(std::string(8000, 'a'), 8000));
    EXPECT_FALSE(room::letters_within(std::string(8001, 'a'), 8000));
    std::string two_byte;
    for (int i = 0; i < 4000; ++i)
        two_byte += "\xC3\xA9"; // (e with an acute accent)
    EXPECT_TRUE(room::letters_within(two_byte, 4000));
    EXPECT_FALSE(room::letters_within(two_byte + "\xC3\xA9", 4000));
    const auto read = room::read_object(
        nlohmann::json{{"id", "door"}, {"name", two_byte}, {"area", {{"box", {0, 0, 1, 1}}}}},
        "test", "the object");
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
}
