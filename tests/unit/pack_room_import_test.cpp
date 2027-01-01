// `starspeed-pack room import` (a room's set file from a map of the Tiled editor, exported as JSON)
// and `starspeed-pack room preview` (a picture of a room for its author): what each layer, shape
// and property becomes, what is refused and how it is told, hostile maps (and a fuzz of mutated
// ones), the example store room's round trip, the preview's bytes and pixels, the check's warning
// of a map its set file is no longer imported from, and the command line.
#include "games/wide/room/room_set.h"
#include "pack/pack_tool.h"
#include "pack/tiled_tiles.h"
#include "pack/written_together.h"
#include "pack_picture_files.h"
#include "temp_root.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <random>
#include <span>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed;
using namespace starspeed::tools::pack;
using namespace starspeed::test_files;
using json = nlohmann::json;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path example = source / "packs/examples/small-trade";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write_text(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

json prop(const std::string& name, const std::string& type, json value) {
    return {{"name", name}, {"type", type}, {"value", std::move(value)}};
}

int next_id = 1;

json shape(const std::string& name, double x, double y, double w, double h, json props) {
    json o = {{"id", next_id++}, {"name", name},  {"x", x},     {"y", y},         {"width", w},
              {"height", h},     {"rotation", 0}, {"type", ""}, {"visible", true}};
    if (!props.empty())
        o["properties"] = std::move(props);
    return o;
}

json rect(const std::string& name, double x, double y, double w, double h,
          json props = json::array()) {
    return shape(name, x, y, w, h, std::move(props));
}

json point(const std::string& name, double x, double y, json props = json::array()) {
    auto o = shape(name, x, y, 0, 0, std::move(props));
    o["point"] = true;
    return o;
}

json poly(const std::string& name, double x, double y,
          const std::vector<std::pair<double, double>>& corners, json props = json::array()) {
    auto o = shape(name, x, y, 0, 0, std::move(props));
    o["polygon"] = json::array();
    for (const auto& [px, py] : corners)
        o["polygon"].push_back({{"x", px}, {"y", py}});
    return o;
}

json layer(const std::string& name, json objects) {
    return {{"type", "objectgroup"},
            {"name", name},
            {"objects", std::move(objects)},
            {"opacity", 1},
            {"visible", true},
            {"x", 0},
            {"y", 0}};
}

/// A map of 640 by 360 (80 by 45 tiles of 8), with the layers given.
json map_of(json layers, json props = json::array()) {
    json m = {{"type", "map"},
              {"orientation", "orthogonal"},
              {"infinite", false},
              {"width", 80},
              {"height", 45},
              {"tilewidth", 8},
              {"tileheight", 8},
              {"layers", std::move(layers)},
              {"tilesets", json::array()}};
    if (!props.empty())
        m["properties"] = std::move(props);
    return m;
}

tiled_context context_in(const fs::path& file = temp_root() / "tiled/rooms/test.tmj") {
    tiled_context c;
    c.file = file;
    c.shown = "rooms/test.tmj";
    return c;
}

core::result<tiled_room> import_text(const std::string& text, const std::string& kept = "") {
    auto c = context_in();
    if (!kept.empty())
        c.kept_from = kept;
    return room_from_tiled(text, c);
}

core::result<tiled_room> import(const json& map, const std::string& kept = "") {
    return import_text(map.dump(), kept);
}

/// The set file a map makes, read as JSON (a failure fails the test).
json set_of(const json& map, const std::string& kept = "") {
    const auto made = import(map, kept);
    EXPECT_TRUE(made) << (made ? "" : made.error().message);
    return made ? json::parse(made->text) : json();
}

/// That the map is refused with words that hold each of `words`.
void refused(const json& map, const std::vector<std::string>& words) {
    const auto made = import(map);
    ASSERT_FALSE(made) << map.dump();
    for (const auto& w : words)
        EXPECT_NE(made.error().message.find(w), std::string::npos)
            << "'" << w << "' not in: " << made.error().message;
    EXPECT_TRUE(made.error().message.starts_with("rooms/test.tmj: ")) << made.error().message;
}

int run_tool(const std::vector<std::string>& args, std::string* out_text = nullptr,
             std::string* err_text = nullptr) {
    std::ostringstream out, err;
    const int status = run(args, out, err);
    if (out_text)
        *out_text = out.str();
    if (err_text)
        *err_text = err.str();
    return status;
}

/// The colour of a pixel of a full-colour PNG.
std::array<int, 3> pixel(const content::image& image, int x, int y) {
    const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                     static_cast<std::size_t>(x)) *
                    4;
    return {image.pixels[at], image.pixels[at + 1], image.pixels[at + 2]};
}

content::image decoded(const fs::path& png) {
    const auto text = text_of(png);
    auto image = formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
    EXPECT_TRUE(image);
    return image ? *image : content::image{};
}

} // namespace

TEST(room_import, a_rectangle_is_a_hotspot_and_its_properties_are_the_set_files_keys) {
    const auto set = set_of(map_of(json::array({layer(
        "objects",
        json::array({rect("door", 36, 92, 104, 190,
                          json::array({prop("name", "string", "The door"), prop("layer", "int", 2),
                                       prop("shown", "bool", false), prop("baseline", "int", 300),
                                       prop("walk_to", "string", "92, 318"),
                                       prop("facing", "string", "w")}))}))})));
    EXPECT_EQ(set["format"], 2);
    EXPECT_EQ(set["space"], json::array({640, 360}));
    EXPECT_EQ(set["objects"][0],
              json::parse(R"({"id": "door", "name": "The door", "area": {"box": [36, 92, 104, 190]},
                             "walk_to": [92, 318], "facing": "w", "layer": 2, "baseline": 300,
                             "shown": false})"));
}

TEST(room_import, a_polygon_is_an_area_from_the_at_and_a_point_or_a_tile_object_places_a_sprite) {
    json gid_tile =
        rect("lamp", 100.25, 200, 31, 40,
             json::array({prop("sprite", "string", "lamp"), prop("tag", "string", "glow")}));
    gid_tile["gid"] = 3;
    const auto set = set_of(map_of(json::array({layer(
        "objects",
        json::array(
            {poly("plate", 10, 20, {{0, 0}, {30, 0}, {15, 25}},
                  json::array({prop("name", "string", "A plate"), prop("at", "string", "5, 5")})),
             point("wheel", 320, 296, json::array({prop("sprite", "string", "lamp_wheel")})),
             gid_tile}))})));
    EXPECT_EQ(set["format"], 1);
    EXPECT_EQ(set["objects"][0], json::parse(R"({"id": "plate", "name": "A plate", "at": [5, 5],
        "area": {"poly": [[5, 15], [35, 15], [20, 40]]}})"));
    EXPECT_EQ(set["objects"][1],
              json::parse(R"({"id": "wheel", "sprite": "lamp_wheel", "at": [320, 296]})"));
    // (A tile object stands on the middle of its bottom edge: Tiled's place of it is its bottom
    // left corner. 100.25 + 15.5 = 115.75, rounded to 116.)
    EXPECT_EQ(set["objects"][2],
              json::parse(R"({"id": "lamp", "sprite": "lamp", "at": [116, 200], "tag": "glow"})"));
}

TEST(room_import, places_are_rounded_to_whole_units_halves_up) {
    const auto set = set_of(map_of(json::array({layer(
        "objects",
        json::array({rect("a", 10.5, 20.49, 9.5, 10.01, json::array({prop("name", "string", "A")})),
                     poly("b", -0.5, 3.5, {{0, 0}, {10.25, 0.5}, {4.5, 7.49}},
                          json::array({prop("name", "string", "B")}))}))})));
    // (Each corner rounded, then the size taken: 10.5 -> 11, 20.49 -> 20, 20 -> 20, 30.5 -> 31.)
    EXPECT_EQ(set["objects"][0]["area"]["box"], json::array({11, 20, 9, 11}));
    // (The corners are the object's place plus each point, rounded: -0.5 -> 0, 3.5 -> 4, 9.75 ->
    // 10, 4.0 -> 4, 10.99 -> 11.)
    EXPECT_EQ(set["objects"][1]["area"]["poly"], json::parse("[[0, 4], [10, 4], [4, 11]]"));
}

TEST(room_import, walk_to_and_at_are_two_numbers_or_points_of_the_layer_marks) {
    json mark = point("stand", 441.6, 313.5);
    const int mark_id = mark["id"];
    json no_mark = rect("cup", 1, 1, 4, 4,
                        json::array({prop("name", "string", "Cup"), prop("walk_to", "object", 0)}));
    const auto set = set_of(map_of(json::array(
        {layer("marks", json::array({mark})),
         layer("objects", json::array({rect("ledger", 418, 244, 48, 12,
                                            json::array({prop("name", "string", "Ledger"),
                                                         prop("walk_to", "object", mark_id)})),
                                       rect("plate", 10, 10, 8, 8,
                                            json::array({prop("name", "string", "Plate"),
                                                         prop("walk_to", "string", " -3 ,  12 ")})),
                                       no_mark}))})));
    EXPECT_EQ(set["objects"][0]["walk_to"], json::array({442, 314}));
    EXPECT_EQ(set["objects"][1]["walk_to"], json::array({-3, 12}));
    // (A reference to nothing, as Tiled writes an empty one, gives none.)
    EXPECT_FALSE(set["objects"][2].contains("walk_to"));
}

TEST(room_import, an_exit_is_leave_a_room_or_a_room_and_its_entry) {
    const auto set = set_of(map_of(json::array({layer(
        "objects",
        json::array(
            {rect("a", 0, 0, 10, 10,
                  json::array({prop("name", "string", "A"), prop("exit", "string", "leave")})),
             rect("b", 20, 0, 10, 10,
                  json::array({prop("name", "string", "B"), prop("exit", "string", "hall")})),
             rect("c", 40, 0, 10, 10,
                  json::array(
                      {prop("name", "string", "C"), prop("exit", "string", "hall:door")}))}))})));
    EXPECT_EQ(set["format"], 3);
    EXPECT_EQ(set["objects"][0]["exit"], "leave");
    EXPECT_EQ(set["objects"][1]["exit"], json::parse(R"({"room": "hall"})"));
    EXPECT_EQ(set["objects"][2]["exit"], json::parse(R"({"room": "hall", "entry": "door"})"));
}

TEST(room_import, walkable_areas_their_holes_and_walk_behinds) {
    json hole = rect("crate", 100, 310, 20, 10);
    hole["type"] = "hole";
    json hole2 = poly("pit", 500, 320, {{0, 0}, {10, 0}, {5, 8}});
    hole2["class"] = "hole";
    const auto set = set_of(map_of(json::array(
        {layer("walkable",
               json::array({poly("floor", 16, 302, {{0, 0}, {300, 0}, {300, 52}, {-12, 52}}), hole,
                            rect("far", 400, 290, 200, 60), hole2})),
         layer("walk_behinds",
               json::array(
                   {rect("counter", 392, 254, 216, 46, json::array({prop("baseline", "int", 300)})),
                    poly("post", 50, 50, {{0, 0}, {10, 0}, {10, 40}},
                         json::array({prop("baseline", "float", 90.0)}))}))})));
    EXPECT_EQ(set["format"], 2);
    EXPECT_EQ(set["walkable"], json::parse(R"([
        {"outline": [[16, 302], [316, 302], [316, 354], [4, 354]],
         "holes": [[[100, 310], [120, 310], [120, 320], [100, 320]]]},
        {"outline": [[400, 290], [600, 290], [600, 350], [400, 350]],
         "holes": [[[500, 320], [510, 320], [505, 328]]]}])"));
    EXPECT_EQ(set["walk_behinds"], json::parse(R"([
        {"poly": [[392, 254], [608, 254], [608, 300], [392, 300]], "baseline": 300},
        {"poly": [[50, 50], [60, 50], [60, 90]], "baseline": 90}])"));
}

TEST(room_import, entries_and_actors) {
    json dobb =
        rect("keeper", 504.5, 290, 31, 60,
             json::array({prop("name", "string", "Dobb"), prop("costume", "string", "keeper"),
                          prop("facing", "string", "s"), prop("speed", "int", 80),
                          prop("layer", "int", 1), prop("shown", "bool", true),
                          prop("scaled", "bool", false), prop("scale_speed", "bool", false)}));
    dobb["gid"] = 7;
    const auto set = set_of(map_of(json::array(
        {layer("entries", json::array({point("hall", 100.4, 321.5,
                                             json::array({prop("facing", "string", "e")})),
                                       point("back", 10, 300)})),
         layer("walkable", json::array({rect("floor", 0, 280, 640, 80)})),
         layer("actors", json::array({point("captain", 100, 322,
                                            json::array({prop("costume", "string", "captain"),
                                                         prop("player", "bool", true)})),
                                      dobb}))})));
    EXPECT_EQ(set["format"], 3);
    EXPECT_EQ(set["entries"], json::parse(R"([{"id": "hall", "at": [100, 322], "facing": "e"},
                                              {"id": "back", "at": [10, 300]}])"));
    EXPECT_EQ(set["actors"][0],
              json::parse(
                  R"({"id": "captain", "costume": "captain", "at": [100, 322], "player": true})"));
    EXPECT_EQ(set["actors"][1], json::parse(R"({"id": "keeper", "name": "Dobb", "costume": "keeper",
        "at": [520, 290], "facing": "s", "layer": 1, "shown": true, "speed": 80, "scaled": false,
        "scale_speed": false})"));
}

TEST(room_import, lamps_and_how_people_are_lit_are_carried) {
    const auto set = set_of(map_of(
        json::array(
            {layer("lamps", json::array({point("stove", 620.5, 519.6,
                                               json::array({prop("colour", "color", "#ffFF963c"),
                                                            prop("reach", "int", 240),
                                                            prop("strength", "int", 80),
                                                            prop("flicker", "int", 40)})),
                                         point("red", 30, 40,
                                               json::array({prop("colour", "color", "#ff0000"),
                                                            prop("reach", "float", 90.0)}))})),
             layer("objects", json::array({point("drone", 5, 6,
                                                 json::array({prop("sprite", "string", "drone"),
                                                              prop("light", "int", 50)}))})),
             layer("actors", json::array({point("ghost", 7, 8,
                                                json::array({prop("costume", "string", "ghost"),
                                                             prop("shadow", "int", 0),
                                                             prop("light", "int", 150)}))}))}),
        json::array({prop("people_shadow", "int", 70), prop("people_light", "int", 120)})));
    EXPECT_EQ(set.at("format"), 6);
    EXPECT_EQ(set.at("lamps"), json::parse(R"([
        {"id": "stove", "at": [621, 520], "colour": [255, 150, 60], "reach": 240, "strength": 80,
         "flicker": 40},
        {"id": "red", "at": [30, 40], "colour": [255, 0, 0], "reach": 90}])"));
    EXPECT_EQ(set.at("people"), json::parse(R"({"shadow": 70, "light": 120})"));
    EXPECT_EQ(set.at("objects")[0].at("light"), 50);
    EXPECT_EQ(set.at("actors")[0].at("shadow"), 0);
    EXPECT_EQ(set.at("actors")[0].at("light"), 150);
    // (Any one of them is enough to need the format that has them.)
    EXPECT_EQ(
        set_of(map_of(json::array(), json::array({prop("people_light", "int", 0)}))).at("format"),
        6);
    EXPECT_EQ(set_of(map_of(json::array({layer(
                         "actors", json::array({point("ghost", 7, 8,
                                                      json::array({prop("costume", "string", "g"),
                                                                   prop("light", "int", 9)}))}))})))
                  .at("format"),
              6);
}

TEST(room_import, a_lamp_that_is_not_one_is_refused_naming_it) {
    const auto lamps = [](json o) {
        return map_of(json::array({layer("lamps", json::array({std::move(o)}))}));
    };
    const auto with = [](const json& colour, const std::string& type = "color") {
        return json::array({prop("colour", type, colour), prop("reach", "int", 90)});
    };
    refused(lamps(rect("red", 0, 0, 5, 5, with("#ffff0000"))),
            {"layer 'lamps', object", "'red': is a rectangle, and a lamp must be a point"});
    refused(lamps(point("", 0, 0, with("#ffff0000"))), {"has no name"});
    refused(lamps(point("red", 0, 0, with("255, 0, 0", "string"))),
            {"its property 'colour' must be of the type color"});
    // (Tiled writes an unset colour as no words, and a partly clear one with its alpha.)
    for (const char* wrong : {"", "#80ff0000", "#ff00", "ffff0000", "#ffff00zz", "#fffff00000"})
        refused(lamps(point("red", 0, 0, with(wrong))), {"'red'", "is not a colour"});
    // (What the game's reader judges is told with where in the map it came from.)
    refused(lamps(point("red", 0, 0, json::array({prop("colour", "color", "#ff0000")}))),
            {"'reach' is needed", "(in the map: layer 'lamps', object", "'red')"});
    refused(map_of(json::array(), json::array({prop("people_shadow", "int", 300)})),
            {"people: 'shadow'", "(in the map: the map's own properties people_shadow"});
}

TEST(room_import, the_maps_properties_give_its_backdrop_seed_colour_shape_and_scale_line) {
    const auto set = set_of(map_of(
        json::array(),
        json::array({prop("backdrop", "string", "store_room"), prop("seed", "int", 11),
                     prop("colour", "int", 3), prop("outline", "bool", false),
                     prop("shape", "string", "square"), prop("scale_far", "string", "284, 90"),
                     prop("scale_near", "string", "354,108")})));
    EXPECT_EQ(set, json::parse(R"({"format": 2, "space": [640, 360], "shape": "square",
        "backdrop": "store_room", "colour": 3, "outline": false, "seed": 11,
        "scale": {"far": [284, 90], "near": [354, 108]}})"));
    // (The order the keys are written in.)
    const auto made = import(map_of(
        json::array(), json::array({prop("seed", "int", 11), prop("backdrop", "string", "x")})));
    ASSERT_TRUE(made);
    EXPECT_EQ(made->text, "{\n  \"format\": 1,\n  \"space\": [640, 360],\n  \"backdrop\": \"x\",\n "
                          " \"seed\": 11\n}\n");
}

TEST(room_import, the_states_of_the_set_file_there_before_are_kept) {
    const std::string before = R"({"format": 1, "objects": [
        {"id": "wheel", "sprite": "lamp_wheel", "at": [1, 1],
         "states": {"idle": {"tag": "idle"}, "spin": {"tag": "spin", "next": "idle"}}, "state": "spin"},
        {"id": "other", "sprite": "x", "states": {"idle": {"tag": "idle"}}}]})";
    const auto map = map_of(json::array(
        {layer("objects",
               json::array(
                   {point("wheel", 320, 296, json::array({prop("sprite", "string", "lamp_wheel")})),
                    point("lamp", 10, 10, json::array({prop("sprite", "string", "lamp")}))}))}));
    const auto made = import(map, before);
    ASSERT_TRUE(made) << made.error().message;
    const auto set = json::parse(made->text);
    EXPECT_EQ(set["objects"][0]["states"]["spin"],
              json::parse(R"({"tag": "spin", "next": "idle"})"));
    EXPECT_EQ(set["objects"][0]["state"], "spin");
    EXPECT_FALSE(set["objects"][1].contains("states"));
    EXPECT_EQ(made->kept,
              (std::vector<std::string>{"objects: wheel: states", "objects: wheel: state"}));
    // (Kept states that the map's own keys do not allow are told, and nothing is made.)
    const auto broken = import(
        map,
        R"({"objects": [{"id": "wheel", "states": {"idle": {"tag": "idle"}}, "state": "gone"}]})");
    ASSERT_FALSE(broken);
    EXPECT_NE(broken.error().message.find("with what was kept from the set file there before"),
              std::string::npos)
        << broken.error().message;
    // (A map that gives a tag keeps no states.)
    const auto tagged = set_of(
        map_of(json::array({layer(
            "objects", json::array({point("wheel", 1, 1,
                                          json::array({prop("sprite", "string", "w"),
                                                       prop("tag", "string", "idle")}))}))})),
        before);
    EXPECT_FALSE(tagged["objects"][0].contains("states"));
}

TEST(room_import, the_backdrop_is_a_palette_picture_of_pictures_on_the_games_palette) {
    const fs::path pack = temp_root() / "tiled_backdrop";
    fs::remove_all(pack);
    const auto pal = spread_palette();
    write_palette_picture(pack / "pictures/hall.png", 640, 360, pal,
                          [](int x, int) { return x % 7; });
    write_palette_picture(pack / "pictures/small.png", 320, 200, pal, [](int, int) { return 1; });
    write_rgba_picture(pack / "pictures/full.png", 16, 16,
                       [](int, int) { return std::array{1, 2, 3, 255}; });
    write_palette_picture(pack / "elsewhere/hall.png", 640, 360, pal, [](int, int) { return 1; });
    const auto with_image = [](const std::string& image) {
        return map_of(
            json::array({{{"type", "imagelayer"}, {"name", "backdrop"}, {"image", image}}}));
    };
    auto c = context_in(pack / "rooms/hall.tmj");
    c.palette = pal;
    c.palette_from = "the test's";
    auto made = room_from_tiled(with_image("../pictures/full.png").dump(), c);
    ASSERT_TRUE(made) << "in full colour, unless it is said not to be: " << made.error().message;
    EXPECT_TRUE(made->backdrop_in_full_colour);
    c.paletted = true;
    made = room_from_tiled(with_image("../pictures/hall.png").dump(), c);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(json::parse(made->text)["backdrop"], "hall");
    EXPECT_TRUE(made->notes.empty());
    made = room_from_tiled(with_image("../pictures/small.png").dump(), c);
    ASSERT_TRUE(made);
    ASSERT_EQ(made->notes.size(), 1u);
    EXPECT_NE(made->notes[0].find("is 320 by 200, and the room's space 640 by 360"),
              std::string::npos);
    for (const auto& [image, words] : std::vector<std::pair<std::string, std::string>>{
             {"../pictures/full.png", "is a full-colour picture, and this map is imported with a "
                                      "palette picture as its backdrop"},
             {"../pictures/full.png",
              "leave out --paletted, and take the property paletted off the map"},
             {"../elsewhere/hall.png", "is not in a folder pictures"},
             {"../pictures/hall.bmp", "is not a PNG file"},
             {"../pictures/none.png", "cannot be read"}}) {
        made = room_from_tiled(with_image(image).dump(), c);
        ASSERT_FALSE(made) << image;
        EXPECT_NE(made.error().message.find("layer 'backdrop': its picture " + image),
                  std::string::npos)
            << made.error().message;
        EXPECT_NE(made.error().message.find(words), std::string::npos) << made.error().message;
    }
    auto other = pal;
    other.colors[5] = {9, 9, 9};
    c.palette = other;
    made = room_from_tiled(with_image("../pictures/hall.png").dump(), c);
    ASSERT_FALSE(made);
    EXPECT_NE(made.error().message.find("differs from the game's (the test's) in entries 5"),
              std::string::npos)
        << made.error().message;
    // (In a pack, the pack's own pictures/ only.)
    write_text(pack / "game.toml", "id = \"x\"\n");
    c.pack = pack;
    c.palette = pal;
    made = room_from_tiled(with_image("../pictures/hall.png").dump(), c);
    EXPECT_TRUE(made);
    write_palette_picture(pack / "other/pictures/hall.png", 640, 360, pal,
                          [](int, int) { return 1; });
    made = room_from_tiled(with_image("../other/pictures/hall.png").dump(), c);
    ASSERT_FALSE(made);
    EXPECT_NE(made.error().message.find("is not in the pack's folder pictures/"),
              std::string::npos);
}

TEST(room_import, what_it_cannot_map_is_refused_naming_the_layer_and_the_object) {
    const auto objects = [](json o) {
        return map_of(json::array({layer("objects", json::array({std::move(o)}))}));
    };
    const auto named = json::array({prop("name", "string", "A")});
    json turned = rect("door", 0, 0, 10, 10, named);
    turned["rotation"] = 15.5;
    refused(objects(turned),
            {"layer 'objects', object", "'door'", "is turned (its rotation is 15.5 degrees)"});
    json oval = rect("oval", 0, 0, 10, 10, named);
    oval["ellipse"] = true;
    refused(objects(oval), {"'oval': is an ellipse, which an object is not drawn as"});
    json line = rect("line", 0, 0, 0, 0, named);
    line["polyline"] = json::array({{{"x", 0}, {"y", 0}}, {{"x", 5}, {"y", 5}}});
    refused(objects(line), {"'line': is a polyline"});
    json words = rect("words", 0, 0, 10, 10, named);
    words["text"] = {{"text", "hi"}};
    refused(objects(words), {"'words': is a text"});
    json flipped = rect("lamp", 0, 10, 10, 10, json::array({prop("sprite", "string", "x")}));
    flipped["gid"] = 0x80000003u;
    refused(objects(flipped), {"'lamp': is a tile object drawn flipped"});
    json from_template = rect("t", 0, 0, 10, 10, named);
    from_template["template"] = "door.tx";
    refused(objects(from_template), {"'t': is made from a template"});
    refused(objects(rect("door", 0, 0, 10, 10, json::array({prop("colour", "int", 3)}))),
            {"'door': has the property 'colour', which an object of the layer objects has not "
             "(name, sprite"});
    refused(objects(rect("door", 0, 0, 10, 10, json::array({prop("layer", "string", "2")}))),
            {"its property 'layer' must be of the type int (a whole number), and it is of the type "
             "string"});
    refused(objects(rect("door", 0, 0, 10, 10, json::array({prop("walk_to", "string", "1 2")}))),
            {"its property 'walk_to' must be two whole numbers"});
    refused(objects(rect("door", 0, 0, 10, 10, json::array({prop("walk_to", "object", 999)}))),
            {"names object 999, which is no point of the layer marks"});
    refused(objects(rect("door", 0, 0, 10, 10,
                         json::array({prop("name", "string", "A"), prop("name", "string", "B")}))),
            {"has the property 'name' twice"});
    refused(objects(rect("", 0, 0, 10, 10, named)),
            {"has no name: an object's name in Tiled is its id in the room"});
    refused(objects(rect("door", 0, 0, 0.2, 10, named)),
            {"is a rectangle of no size", "(it is 0.2 by 10)"});
    refused(objects(rect("lamp", 0, 0, 10, 10, json::array({prop("sprite", "string", "x")}))),
            {"has a sprite, and is a rectangle with no property 'at'"});
    refused(objects(point("spot", 0, 0, named)),
            {"needs an 'area'", "(in the map: layer 'objects', object"});
    refused(
        objects(point("spot", 0, 0,
                      json::array({prop("sprite", "string", "x"), prop("at", "string", "1, 1")}))),
        {"is a point and has the property 'at'"});
    json classed = rect("door", 0, 0, 10, 10, named);
    classed["type"] = "hole";
    refused(objects(classed),
            {"has the class 'hole', which an object of the layer objects has not"});
    // (What the game's reader refuses is told with where in the map it came from.)
    refused(
        objects(rect("door", 0, 0, 10, 10,
                     json::array({prop("name", "string", "A"), prop("facing", "string", "up")}))),
        {"'facing' must be one of", "(in the map: layer 'objects', object", "'door')"});
    refused(objects(rect("Door", 0, 0, 10, 10, named)),
            {"'id' must be a name of 1 to 24 lower case letters"});
    refused(map_of(json::array({layer("objects", json::array({rect("a", 0, 0, 5, 5, named),
                                                              rect("a", 9, 9, 5, 5, named)}))})),
            {"has the name of another object or actor ('a')"});
    json twin = rect("b", 9, 9, 5, 5, named);
    twin["id"] = 1;
    json first = rect("a", 0, 0, 5, 5, named);
    first["id"] = 1;
    refused(map_of(json::array({layer("objects", json::array({first, twin}))})),
            {"has the number of another object (layer 'objects', object 1 'a')"});
    // Layers.
    refused(map_of(json::array({layer("furniture", json::array())})),
            {"layer 'furniture': is no layer the import knows (an object layer is named one of: "
             "objects, actors, entries, walkable, walk_behinds, lamps, marks)"});
    refused(map_of(json::array({layer("objects", json::array()), layer("objects", json::array())})),
            {"layer 'objects': is a second layer of that name"});
    refused(map_of(json::array({{{"type", "group"}, {"name", "g"}, {"layers", json::array()}}})),
            {"layer 'g': is a group of layers"});
    json moved = layer("objects", json::array());
    moved["offsetx"] = 4;
    refused(map_of(json::array({moved})), {"layer 'objects': is moved (its 'offsetx' is not 0)"});
    json with_props = layer("objects", json::array());
    with_props["properties"] = json::array({prop("x", "int", 1)});
    refused(map_of(json::array({with_props})), {"layer 'objects': has properties"});
    refused(
        map_of(json::array(
            {{{"type", "tilelayer"}, {"name", "Tile Layer 1"}, {"data", json::array({0, 0, 3})}}})),
        {"layer 'Tile Layer 1': has 3 cells and is not of the map's size, which is 80 by 45 "
         "cells"});
    EXPECT_TRUE(import(map_of(json::array(
        {{{"type", "tilelayer"}, {"name", "Tile Layer 1"}, {"data", json::array({0, 0, 0})}}}))));
    refused(map_of(json::array(
                {{{"type", "imagelayer"}, {"name", "a"}, {"image", "../pictures/a.png"}},
                 {{"type", "imagelayer"}, {"name", "b"}, {"image", "../pictures/b.png"}}})),
            {"layer 'b': is a second image layer"});
    refused(map_of(json::array(
                {{{"type", "imagelayer"}, {"name", "a"}, {"image", "x.png"}, {"repeatx", true}}})),
            {"layer 'a': repeats its picture"});
    refused(map_of(json::array(
                       {{{"type", "imagelayer"}, {"name", "a"}, {"image", "../pictures/a.png"}}}),
                   json::array({prop("backdrop", "string", "a")})),
            {"has a property 'backdrop' and an image layer"});
    refused(map_of(json::array({layer("marks", json::array({rect("m", 0, 0, 5, 5)}))})),
            {"layer 'marks', object", "is a rectangle: the layer marks holds points only"});
    refused(map_of(json::array({layer("entries", json::array({rect("e", 0, 0, 5, 5)}))})),
            {"an entry is a point"});
    refused(map_of(json::array({layer("actors", json::array({rect("a", 0, 0, 5, 5)}))})),
            {"is a rectangle: an actor is a point"});
    refused(map_of(json::array({layer("walkable", json::array({point("p", 0, 0)}))})),
            {"is a point: a walkable area or a hole is a polygon or a rectangle"});
    refused(map_of(json::array({layer("walk_behinds", json::array({rect("w", 0, 0, 5, 5)}))})),
            {"has no property 'baseline'"});
    json stray = rect("crate", 600, 10, 5, 5);
    stray["type"] = "hole";
    refused(map_of(json::array(
                {layer("walkable", json::array({rect("floor", 0, 300, 100, 50), stray}))})),
            {"'crate': is a hole in no walkable area"});
    refused(map_of(json::array(
                {layer("walkable",
                       json::array({poly("bow", 0, 300, {{0, 0}, {50, 50}, {50, 0}, {0, 50}})}))})),
            {"walkable[0]", "(in the map: layer 'walkable', object", "'bow')"});
    refused(map_of(json::array({layer(
                "walkable", json::array({poly("thin", 0, 300, {{0, 0}, {50, 0.2}, {100, 0}})}))})),
            {"(in the map: layer 'walkable', object", "'thin')"});
    // The map.
    json bad = map_of(json::array());
    bad["infinite"] = true;
    refused(bad, {"(map): is an infinite map"});
    bad = map_of(json::array());
    bad["orientation"] = "isometric";
    refused(bad, {"(map): is not orthogonal"});
    refused(map_of(json::array(), json::array({prop("music", "string", "x")})),
            {"(map): has the property 'music', which a map has not (seed, colour, outline, shape, "
             "backdrop, paletted, "
             "scale_far, scale_near, arrows, font, people_shadow, people_light, "
             "camera_down, camera_scale, camera_wide, "});
    refused(map_of(json::array(), json::array({prop("scale_far", "string", "1, 2")})),
            {"give both (\"y, percent\" each) or neither"});
    bad = map_of(json::array());
    bad["properties"] = {{"seed", 3}};
    refused(bad, {"in the form of Tiled before 1.2"});
    bad = map_of(json::array());
    bad["type"] = "tileset";
    refused(bad, {"(file): is not a map of Tiled's"});
}

TEST(room_import, hostile_maps_are_refused_with_a_named_ceiling_and_never_crash) {
    json big = map_of(json::array());
    big["width"] = 1000000;
    refused(big, {"'width' must be a whole number from 1 to 65536"});
    big["width"] = 65536;
    big["tilewidth"] = 65536;
    refused(big, {"is 4294967296 by 360 pixels: a room's space is 16 to 4096 units each way"});
    big = map_of(json::array());
    big["height"] = 1;
    refused(big, {"is 640 by 8 pixels"});
    refused(map_of(json::array({layer("objects", json::array({rect("a", 1e300, 0, 5, 5)}))})),
            {"'x' is further than 65536 units"});
    // (A number too large for a double is told as such.)
    const auto inf =
        import_text(R"({"type": "map", "orientation": "orthogonal", "width": 80, "height": 45,
        "tilewidth": 8, "tileheight": 8, "layers": [{"type": "objectgroup", "name": "objects",
        "objects": [{"id": 1, "name": "a", "x": 1e999, "y": 0, "width": 5, "height": 5}]}]})");
    ASSERT_FALSE(inf);
    EXPECT_NE(inf.error().message.find("rooms/test.tmj: is not JSON"), std::string::npos)
        << inf.error().message;
    EXPECT_NE(inf.error().message.find("(number overflow parsing '1e999')"), std::string::npos)
        << inf.error().message;
    // (So too the game's reader of set files, which once let the parser's exception out.)
    const auto set = games::room::read_set(R"({"format": 1, "seed": 1e999})", "rooms/x.json");
    ASSERT_FALSE(set);
    EXPECT_EQ(set.error().message, "rooms/x.json: is not JSON (number overflow parsing '1e999')");
    std::vector<std::pair<double, double>> many;
    for (int i = 0; i < 300; ++i)
        many.emplace_back(i, i % 2);
    refused(map_of(json::array({layer("walkable", json::array({poly("big", 0, 300, many)}))})),
            {"its polygon must have 3 to 256 corners (a technical ceiling of rooms)"});
    refused(
        map_of(json::array({layer(
            "walkable", json::array({poly("far", 60000, 300, {{0, 0}, {10000, 0}, {0, 10}})}))})),
        {"corner 1: lies further than 65536 units"});
    json layers = json::array();
    for (int i = 0; i < 300; ++i)
        layers.push_back({{"type", "tilelayer"}, {"name", "t"}, {"data", json::array()}});
    refused(map_of(layers), {"has more than 256 layers"});
    json crowd = json::array();
    for (int i = 0; i < 8200; ++i)
        crowd.push_back(point("m" + std::to_string(i), 1, 1));
    refused(map_of(json::array({layer("marks", crowd)})), {"more than 8192 objects"});
    json props = json::array();
    for (int i = 0; i < 70; ++i)
        props.push_back(prop("p" + std::to_string(i), "int", i));
    refused(map_of(json::array(), props), {"has more than 64 properties"});
    std::string deep = std::string(100, '[') + std::string(100, ']');
    auto made = import_text(deep);
    ASSERT_FALSE(made);
    EXPECT_NE(made.error().message.find("go more than 64 deep"), std::string::npos);
    made = import_text(map_of(json::array()).dump().substr(0, 60));
    ASSERT_FALSE(made);
    EXPECT_NE(made.error().message.find("rooms/test.tmj: is not JSON"), std::string::npos);
    made = import_text("{\"type\": \"map\", \"x\": \"\xff\xfe\"}");
    ASSERT_FALSE(made);
    EXPECT_NE(made.error().message.find("is not JSON"), std::string::npos);
    made = import_text(std::string((16u << 20) + 1, ' '));
    ASSERT_FALSE(made);
    EXPECT_NE(made.error().message.find("larger than 16 MiB"), std::string::npos);
    json huge_id = map_of(json::array({layer("objects", json::array({rect("a", 0, 0, 5, 5)}))}));
    huge_id["layers"][0]["objects"][0]["id"] = 18446744073709551615u;
    refused(huge_id, {"its 'id' is too large"});
    json huge_int =
        map_of(json::array(), json::array({prop("seed", "int", 9223372036854775807LL)}));
    refused(huge_int, {"its property 'seed' must be of the type int"});
    json long_seed = map_of(json::array(), json::array({prop("seed", "int", 4294967296LL)}));
    refused(long_seed, {"'seed' must be a whole number from 0 to 2147483647"});
    for (
        const auto& text :
        {std::string("null"), std::string("[]"), std::string("{}"), std::string("\"map\""),
         std::string(
             R"({"orientation": "orthogonal", "width": 80, "height": 45, "tilewidth": 8, "tileheight": 8})"),
         std::string(
             R"({"orientation": "orthogonal", "width": 80, "height": 45, "tilewidth": 8, "tileheight": 8, "layers": [1, null, {}]})")})
        EXPECT_FALSE(import_text(text)) << text;
}

TEST(room_import, the_example_store_room_imports_to_its_set_file_byte_for_byte) {
    tiled_context c;
    c.file = example / "rooms/store_room.tmj";
    c.pack = example;
    c.shown = "rooms/store_room.tmj";
    // (Imported with no set file there before, and with the one there: the same.)
    for (const bool with_kept : {false, true}) {
        if (with_kept)
            c.kept_from = text_of(example / "rooms/store_room.json");
        else
            c.kept_from.reset();
        const auto made = room_from_tiled(text_of(c.file), c);
        ASSERT_TRUE(made) << made.error().message;
        EXPECT_EQ(made->text, text_of(example / "rooms/store_room.json"));
        EXPECT_TRUE(made->kept.empty());
        EXPECT_EQ(made->name, "store_room");
        EXPECT_EQ(made->backdrop_from, "pictures/store_room.png");
    }
}

TEST(room_import, a_mutated_map_is_imported_or_refused_and_never_crashes) {
    const std::string original = text_of(example / "rooms/store_room.tmj");
    tiled_context c;
    c.file = example / "rooms/store_room.tmj";
    c.pack = example;
    c.shown = "rooms/store_room.tmj";
    std::mt19937 random(20261219);
    const std::vector<std::string> plants = {"1e999",
                                             "-1e308",
                                             "4294967296",
                                             "-2147483649",
                                             "NaN",
                                             "null",
                                             "[[[[[[",
                                             "\"\xff\"",
                                             "{}",
                                             "0.5",
                                             "true",
                                             "\"hole\"",
                                             "\"polygon\": [",
                                             "\"gid\": 2147483651,",
                                             "\"rotation\": 90,"};
    int made = 0;
    for (int round = 0; round < 3000; ++round) {
        std::string text = original;
        const int changes = 1 + static_cast<int>(random() % 4);
        for (int k = 0; k < changes && !text.empty(); ++k) {
            const auto at = random() % text.size();
            switch (random() % 6) {
            case 0:
                text[at] = static_cast<char>(random() % 256);
                break;
            case 1:
                text.erase(at, 1 + random() % 40);
                break;
            case 2:
                text.insert(at, text.substr(random() % text.size(), 1 + random() % 200));
                break;
            case 3:
                text.insert(at, plants[random() % plants.size()]);
                break;
            case 4:
                text.resize(at);
                break;
            default: {
                // (A number replaced by another.)
                const auto digit = text.find_first_of("0123456789", at);
                if (digit != std::string::npos)
                    text.replace(digit, 1, plants[random() % 5]);
            }
            }
        }
        const auto result = room_from_tiled(text, c);
        if (result) {
            ++made;
            // (What is made is a set file the game reads.)
            EXPECT_FALSE(json::parse(result->text, nullptr, false).is_discarded());
        } else {
            EXPECT_TRUE(result.error().message.starts_with("rooms/store_room.tmj: "))
                << result.error().message;
        }
    }
    // (Some mutations change nothing that matters: the map is still a room.)
    EXPECT_GT(made, 0);
    // Values of the parsed map changed one at a time, to every kind.
    const json base = json::parse(original);
    const std::vector<json> values = {json(),
                                      json(true),
                                      json(-1),
                                      json(0),
                                      json(1e300),
                                      json(-1e300),
                                      json(18446744073709551615u),
                                      json(-9223372036854775807LL - 1),
                                      json("x"),
                                      json::array(),
                                      json::object(),
                                      json(0.5),
                                      json(65537)};
    for (int round = 0; round < 2000; ++round) {
        json doc = base;
        std::vector<json*> places;
        const std::function<void(json&)> walk = [&](json& v) {
            places.push_back(&v);
            if (v.is_structured())
                for (auto& child : v)
                    walk(child);
        };
        walk(doc);
        *places[random() % places.size()] = values[random() % values.size()];
        const auto result = room_from_tiled(doc.dump(), c);
        if (!result) {
            EXPECT_TRUE(result.error().message.starts_with("rooms/store_room.tmj: "))
                << result.error().message;
        }
    }
}

TEST(room_import,
     import_room_writes_the_set_file_beside_the_map_or_into_out_with_the_ledgers_entry) {
    const fs::path dir = temp_root() / "tiled_write/rooms";
    fs::remove_all(dir.parent_path());
    const auto map = map_of(json::array({layer(
        "objects",
        json::array({rect("door", 0, 0, 10, 10, json::array({prop("name", "string", "D")}))}))}));
    write_text(dir / "hall.tmj", map.dump());
    std::string out, err;
    ASSERT_EQ(run_tool({"room", "import", (dir / "hall.tmj").string(), "--ledger", "--licence",
                        "CC0-1.0"},
                       &out, &err),
              0)
        << err;
    EXPECT_NE(out.find("hall.json (format 1): 1 object, 0 actors, 0 entries, 0 walkable areas (0 "
                       "holes), 0 walk-behinds"),
              std::string::npos)
        << out;
    EXPECT_NE(out.find("generator = \"starspeed-pack room import\""), std::string::npos) << out;
    EXPECT_NE(out.find("licence = \"CC0-1.0\""), std::string::npos) << out;
    const auto written = text_of(dir / "hall.json");
    EXPECT_EQ(json::parse(written)["objects"][0]["id"], "door");
    ASSERT_EQ(run_tool({"room", "import", (dir / "hall.tmj").string(), "--out",
                        (dir / "elsewhere").string()},
                       &out, &err),
              0)
        << err;
    EXPECT_EQ(text_of(dir / "elsewhere/hall.json"), written);
    // (What is refused writes nothing, and keeps what was there.)
    write_text(
        dir / "hall.tmj",
        map_of(json::array({layer("objects", json::array({rect("Door", 0, 0, 10, 10)}))})).dump());
    EXPECT_EQ(run_tool({"room", "import", (dir / "hall.tmj").string()}, &out, &err), 1);
    EXPECT_NE(err.find("nothing is written"), std::string::npos) << err;
    EXPECT_EQ(text_of(dir / "hall.json"), written);
    write_text(dir / "Hall.tmj", map.dump());
    EXPECT_EQ(run_tool({"room", "import", (dir / "Hall.tmj").string()}, &out, &err), 1);
    EXPECT_NE(err.find("'Hall' is no room's name"), std::string::npos) << err;
    write_text(dir / "hall.tmx", "<map/>");
    EXPECT_EQ(run_tool({"room", "import", (dir / "hall.tmx").string()}, &out, &err), 1);
    EXPECT_NE(err.find("Tiled's XML form"), std::string::npos) << err;
    write_text(dir / "copy.json", map.dump());
    EXPECT_EQ(run_tool({"room", "import", (dir / "copy.json").string()}, &out, &err), 1);
    EXPECT_NE(err.find("would be written over the map"), std::string::npos) << err;
    EXPECT_EQ(
        run_tool({"room", "import", (dir / "copy.json").string(), "--out", (dir / "x").string()},
                 &out, &err),
        0)
        << err;
    EXPECT_EQ(run_tool({"room", "import", (dir / "none.tmj").string()}, &out, &err), 1);
    EXPECT_NE(err.find("cannot be read"), std::string::npos) << err;
}

TEST(room_import, the_command_line) {
    std::string out, err;
    EXPECT_EQ(run_tool({"room"}, &out, &err), 2);
    EXPECT_NE(err.find("starspeed-pack room import <file.tmj>"), std::string::npos) << err;
    EXPECT_NE(err.find("starspeed-pack room preview"), std::string::npos) << err;
    EXPECT_EQ(run_tool({"room", "export", "x.tmj"}, &out, &err), 2);
    EXPECT_EQ(run_tool({"room", "import"}, &out, &err), 2);
    EXPECT_EQ(run_tool({"room", "import", "a.tmj", "b.tmj"}, &out, &err), 2);
    EXPECT_EQ(run_tool({"room", "import", "a.tmj", "--ledger"}, &out, &err), 2);
    EXPECT_NE(err.find("--ledger needs --licence"), std::string::npos) << err;
    EXPECT_EQ(run_tool({"room", "import", "a.tmj", "--scale", "2"}, &out, &err), 2);
    EXPECT_EQ(run_tool({"room", "preview", "a.json", "--ledger"}, &out, &err), 2);
    EXPECT_EQ(run_tool({"room", "preview", "a.json", "--scale", "5"}, &out, &err), 2);
    EXPECT_NE(err.find("--scale is the pixels of the picture to a unit of the room, 1 to 4"),
              std::string::npos);
    EXPECT_EQ(
        run_tool({"room", "preview", "a.json", "--out", "x.png", "--out", "y.png"}, &out, &err), 2);
    EXPECT_EQ(run_tool({"room", "preview", (temp_root() / "no_such.json").string()}, &out, &err),
              1);
}

TEST(room_preview, is_the_same_bytes_each_time_and_draws_each_kind_in_its_colour) {
    const fs::path dir = temp_root() / "tiled_preview";
    fs::create_directories(dir);
    std::string out, err;
    ASSERT_EQ(run_tool({"room", "preview", (example / "rooms/store_room.json").string(), "--out",
                        (dir / "a.png").string()},
                       &out, &err),
              0)
        << err;
    EXPECT_EQ(
        out,
        "wrote " + (dir / "a.png").generic_string() +
            ": 1280 by 720 pixels, the room store_room at 2 pixels to a unit over its backdrop\n");
    ASSERT_EQ(run_tool({"room", "preview", (example / "rooms/store_room.json").string(), "--out",
                        (dir / "b.png").string()}),
              0);
    // (The map draws the same room.)
    ASSERT_EQ(run_tool({"room", "preview", (example / "rooms/store_room.tmj").string(), "--out",
                        (dir / "c.png").string()}),
              0);
    EXPECT_EQ(text_of(dir / "a.png"), text_of(dir / "b.png"));
    EXPECT_EQ(text_of(dir / "a.png"), text_of(dir / "c.png"));
    const auto image = decoded(dir / "a.png");
    ASSERT_EQ(image.width, 1280);
    ASSERT_EQ(image.height, 720);
    // The doorway, an exit (orange), at its left edge x = 36; the floor's top edge (green) at
    // y = 302; the counter's walk-behind (blue) at its left edge x = 392; the entry hall's diamond
    // (pink) between its bottom and left corners.
    EXPECT_EQ(pixel(image, 72, 400), (std::array{255, 140, 0}));
    EXPECT_EQ(pixel(image, 600, 604), (std::array{64, 230, 96}));
    EXPECT_EQ(pixel(image, 784, 540), (std::array{80, 160, 255}));
    EXPECT_EQ(pixel(image, 196, 648), (std::array{255, 96, 208}));
    // (Inside the floor, the backdrop is tinted green: more green than red.)
    const auto floor = pixel(image, 700, 680);
    EXPECT_GT(floor[1], floor[0]);
    // At a scale of 1, a picture of 640 by 360.
    ASSERT_EQ(run_tool({"room", "preview", (example / "rooms/lamp_wheel.json").string(), "--out",
                        (dir / "d.png").string(), "--scale", "1"}),
              0);
    const auto small = decoded(dir / "d.png");
    EXPECT_EQ(small.width, 640);
    EXPECT_EQ(small.height, 360);
}

TEST(room_preview, a_room_without_a_backdrop_is_drawn_on_grey) {
    const fs::path dir = temp_root() / "tiled_preview_bare/rooms";
    fs::create_directories(dir);
    write_text(dir / "bare.json", R"({"format": 1, "space": [100, 50], "objects": [
        {"id": "box", "name": "Box", "area": {"box": [10, 10, 20, 20]}}]})");
    std::string out, err;
    ASSERT_EQ(run_tool({"room", "preview", (dir / "bare.json").string(), "--out",
                        (dir / "bare.png").string(), "--scale", "1"},
                       &out, &err),
              0)
        << err;
    EXPECT_NE(out.find("without a backdrop"), std::string::npos);
    const auto image = decoded(dir / "bare.png");
    EXPECT_EQ(image.width, 100);
    EXPECT_EQ(pixel(image, 90, 45), (std::array{40, 40, 48}));
    EXPECT_EQ(pixel(image, 10, 25), (std::array{255, 214, 0}));
    // (A set file the game refuses is told as the game tells it.)
    write_text(dir / "wrong.json", R"({"format": 1, "objects": [{"id": "x"}]})");
    EXPECT_EQ(run_tool({"room", "preview", (dir / "wrong.json").string(), "--out",
                        (dir / "w.png").string()},
                       &out, &err),
              1);
    EXPECT_NE(err.find("needs an 'area'"), std::string::npos) << err;
}

TEST(room_preview, a_rooms_colour_that_is_no_entry_is_drawn_under_it) {
    const fs::path pack = temp_root() / "tiled_preview_colour";
    fs::create_directories(pack / "rooms");
    write_text(pack / "colours.json", R"({"named_colours": {"gold": [240, 201, 61]}})");
    std::string out, err;
    const auto preview = [&](const std::string& colour) {
        write_text(pack / "rooms/tinted.json",
                   R"({"format": 1, "space": [100, 50], "colour": )" + colour + "}");
        return run_tool({"room", "preview", (pack / "rooms/tinted.json").string(), "--out",
                         (pack / "tinted.png").string(), "--scale", "1"},
                        &out, &err);
    };
    ASSERT_EQ(preview("[151, 71, 41]"), 0) << err;
    EXPECT_EQ(pixel(decoded(pack / "tinted.png"), 90, 45), (std::array{151, 71, 41}));
    ASSERT_EQ(preview("\"gold\""), 0) << err;
    EXPECT_EQ(pixel(decoded(pack / "tinted.png"), 90, 45), (std::array{240, 201, 61}));
    EXPECT_EQ(preview("\"tin\""), 1);
}

TEST(room_import_check, the_check_warns_of_a_set_file_its_map_no_longer_imports_to) {
    const fs::path pack = temp_root() / "tiled_check";
    fs::remove_all(pack);
    fs::copy(example, pack, fs::copy_options::recursive);
    const auto about = [](const std::vector<problem>& found) {
        std::string out;
        for (const auto& p : found)
            if (p.file.find("store_room") != std::string::npos)
                out += format(p) + "\n";
        return out;
    };
    EXPECT_EQ(about(check_pack(pack)), "");
    // (The map is the author's own file: a run that never reads it does not make it unused.)
    write_text(pack / "trace.txt", "rooms/store_room.json\tpack\trooms/store_room.json\n");
    check_options options;
    options.unused = true;
    options.traces = {pack / "trace.txt"};
    for (const auto& p : check_pack(pack, options))
        EXPECT_NE(p.file, "rooms/store_room.tmj") << format(p);
    // A map changed since: the set file is not what it imports to.
    auto map = text_of(pack / "rooms/store_room.tmj");
    const auto at = map.find("\"value\": 300");
    ASSERT_NE(at, std::string::npos);
    write_text(pack / "rooms/store_room.tmj",
               map.substr(0, at) + "\"value\": 301" + map.substr(at + 12));
    auto found = check_pack(pack);
    EXPECT_EQ(about(found), "warning: rooms/store_room.json: (file): is not what "
                            "rooms/store_room.tmj imports to (they differ at "
                            "/walk_behinds/0/baseline), and the game reads this file, not the map: "
                            "import it again (starspeed-pack "
                            "room import rooms/store_room.tmj), or take the map away\n");
    EXPECT_FALSE(has_errors(found));
    // A map that cannot be imported.
    write_text(pack / "rooms/store_room.tmj", map.substr(0, 100));
    EXPECT_NE(about(check_pack(pack))
                  .find("warning: rooms/store_room.tmj: (file): cannot be imported again (is not "
                        "JSON"),
              std::string::npos)
        << about(check_pack(pack));
    // A map with no set file beside it.
    write_text(pack / "rooms/attic.tmj", map);
    bool told = false;
    for (const auto& p : check_pack(pack))
        told = told || (p.file == "rooms/attic.tmj" && p.warning &&
                        p.what.find("is a Tiled map with no set file rooms/attic.json beside it") !=
                            std::string::npos);
    EXPECT_TRUE(told);
}

TEST(room_import_check, a_number_past_any_a_double_holds_is_told_and_does_not_stop_the_check) {
    // (The parser refuses 1e999 as out of range, not as a parse error: the readers once let that
    // out, and the check stopped.)
    const fs::path pack = temp_root() / "tiled_overflow";
    fs::remove_all(pack);
    fs::copy(example, pack, fs::copy_options::recursive);
    auto set = text_of(pack / "rooms/store_room.json");
    set.replace(set.find("\"seed\": 11"), 10, "\"seed\": 1e999");
    write_text(pack / "rooms/store_room.json", set);
    write_text(pack / "dialog/conversations.json", "[1e999]");
    std::string all;
    for (const auto& p : check_pack(pack))
        all += format(p) + "\n";
    EXPECT_NE(
        all.find("rooms/store_room.json: (file): is not JSON (number overflow parsing '1e999')"),
        std::string::npos)
        << all;
    EXPECT_NE(
        all.find(
            "dialog/conversations.json: (file): is not JSON (number overflow parsing '1e999')"),
        std::string::npos)
        << all;
}

// ------------------------------------------------------------ what review asked of the import

TEST(room_import,
     a_set_file_there_before_that_cannot_be_read_refuses_the_import_and_is_left_alone) {
    const auto map = map_of(json::array({layer(
        "objects",
        json::array({point("wheel", 1, 1, json::array({prop("sprite", "string", "w")}))}))}));
    std::string deep = std::string(300, '[') + std::string(300, ']');
    for (const auto& [old, why] : std::vector<std::pair<std::string, std::string>>{
             {"{\"objects\": [", "it is not JSON (line 1"},
             {"{\"format\": 1, \"objects\": [],}", "it is not JSON"},
             {"[]", "it is not a JSON object"},
             {"{\"objects\": {}}", "its 'objects' is not a list"},
             {deep, "its objects and lists go more than 256 deep"},
             {std::string((16u << 20) + 1, ' '), "it is larger than 16 MiB"}}) {
        auto c = context_in();
        c.kept_from = old;
        c.kept_shown = "rooms/test.json";
        const auto made = room_from_tiled(map.dump(), c);
        ASSERT_FALSE(made) << why;
        EXPECT_NE(made.error().message.find(
                      "rooms/test.tmj: the set file there before, rooms/test.json, cannot be "
                      "read (" +
                      why),
                  std::string::npos)
            << made.error().message;
        EXPECT_NE(made.error().message.find("(each object's states) would be lost"),
                  std::string::npos);
    }
    // (By the command: the file there before stays as it was, and nothing else is written.)
    const fs::path dir = temp_root() / "tiled_unreadable/rooms";
    fs::remove_all(dir.parent_path());
    write_text(dir / "hall.tmj", map.dump());
    write_text(
        dir / "hall.json",
        "{\"objects\": [{\"id\": \"wheel\", \"states\": {\"idle\": {\"tag\": \"idle\"}},}]}");
    std::string out, err;
    EXPECT_EQ(run_tool({"room", "import", (dir / "hall.tmj").string()}, &out, &err), 1);
    EXPECT_NE(err.find("cannot be read (it is not JSON"), std::string::npos) << err;
    EXPECT_NE(err.find("nothing is written"), std::string::npos) << err;
    EXPECT_EQ(text_of(dir / "hall.json"),
              "{\"objects\": [{\"id\": \"wheel\", \"states\": {\"idle\": {\"tag\": \"idle\"}},}]}");
    EXPECT_FALSE(fs::exists(dir / ".hall.json.importing"));
}

TEST(room_import, the_states_of_an_object_no_longer_in_the_map_are_named) {
    const auto made = import(
        map_of(json::array({layer(
            "objects",
            json::array({point("lamp", 1, 1, json::array({prop("sprite", "string", "l")}))}))})),
        R"({"objects": [{"id": "wheel", "sprite": "w", "states": {"idle": {"tag": "idle"}}},
                                             {"id": "plate", "name": "P", "area": {"box": [0, 0, 2, 2]}}]})");
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(made->notes, (std::vector<std::string>{
                               "note: the states of 'wheel' in the set file there before are "
                               "not kept: the map has no object 'wheel'"}));
    // (And the command prints it.)
    const fs::path dir = temp_root() / "tiled_gone/rooms";
    fs::remove_all(dir.parent_path());
    write_text(
        dir / "hall.tmj",
        map_of(json::array({layer(
                   "objects", json::array({point("lamp", 1, 1,
                                                 json::array({prop("sprite", "string", "l")}))}))}))
            .dump());
    write_text(
        dir / "hall.json",
        R"({"format": 1, "objects": [{"id": "wheel", "sprite": "w", "states": {"idle": {"tag": "idle"}}}]})");
    std::string out, err;
    ASSERT_EQ(run_tool({"room", "import", (dir / "hall.tmj").string()}, &out, &err), 0) << err;
    EXPECT_NE(out.find("note: the states of 'wheel'"), std::string::npos) << out;
}

TEST(room_import, the_set_file_is_written_whole_by_a_rename_and_never_over_the_map_by_any_name) {
    const fs::path dir = temp_root() / "tiled_atomic";
    fs::remove_all(dir);
    const auto map = map_of(json::array({layer(
        "objects",
        json::array({rect("door", 0, 0, 10, 10, json::array({prop("name", "string", "D")}))}))}));
    write_text(dir / "rooms/map.json", map.dump());
    std::string out, err;
    // (A link in --out to the map is the map.)
    fs::create_directories(dir / "linked");
    // (Windows makes symbolic links only for an account allowed to: elsewhere it must be made.)
    std::error_code no_link;
    fs::create_symlink(dir / "rooms/map.json", dir / "linked/map.json", no_link);
#ifndef _WIN32
    ASSERT_FALSE(no_link) << no_link.message();
#endif
    if (!no_link) {
        EXPECT_EQ(run_tool({"room", "import", (dir / "rooms/map.json").string(), "--out",
                            (dir / "linked").string()},
                           &out, &err),
                  1);
        EXPECT_NE(err.find("would be written over the map"), std::string::npos) << err;
    }
    fs::create_directories(dir / "hard");
    fs::create_hard_link(dir / "rooms/map.json", dir / "hard/map.json");
    EXPECT_EQ(run_tool({"room", "import", (dir / "rooms/map.json").string(), "--out",
                        (dir / "hard").string()},
                       &out, &err),
              1);
    EXPECT_NE(err.find("would be written over the map"), std::string::npos) << err;
    EXPECT_EQ(text_of(dir / "rooms/map.json"), map.dump());
    // (A folder that cannot be written into: the set file there before stays, and no part file.)
    write_text(dir / "locked/hall.tmj", map.dump());
    write_text(dir / "locked/hall.json", "{\"format\": 1}");
    fs::permissions(dir / "locked", fs::perms::owner_read | fs::perms::owner_exec);
    if (!std::ofstream(dir / "locked/probe")) {
        EXPECT_EQ(run_tool({"room", "import", (dir / "locked/hall.tmj").string()}, &out, &err), 1);
        EXPECT_NE(err.find("cannot be written"), std::string::npos) << err;
        EXPECT_EQ(text_of(dir / "locked/hall.json"), "{\"format\": 1}");
        EXPECT_FALSE(fs::exists(dir / "locked/.hall.json.importing"));
    }
    fs::permissions(dir / "locked", fs::perms::owner_all);
    // (Written: no part file is left.)
    ASSERT_EQ(run_tool({"room", "import", (dir / "locked/hall.tmj").string()}, &out, &err), 0)
        << err;
    EXPECT_EQ(json::parse(text_of(dir / "locked/hall.json"))["objects"][0]["id"], "door");
    EXPECT_FALSE(fs::exists(dir / "locked/.hall.json.importing"));
}

TEST(room_import, what_was_passed_over_before_is_refused) {
    const auto named = json::array({prop("name", "string", "A")});
    json entry = point("hall", 1, 1);
    entry["type"] = "door";
    refused(map_of(json::array({layer("entries", json::array({entry}))})),
            {"'hall': has the class 'door', which an entry has not"});
    json wb = rect("counter", 0, 0, 10, 10, json::array({prop("baseline", "int", 5)}));
    wb["class"] = "hole";
    refused(map_of(json::array({layer("walk_behinds", json::array({wb}))})),
            {"which a walk-behind has not"});
    json mark = point("m", 1, 1);
    mark["type"] = "x";
    refused(map_of(json::array({layer("marks", json::array({mark}))})), {"which a mark has not"});
    json old_form = layer("objects", json::array());
    old_form["properties"] = {{"x", 1}};
    refused(map_of(json::array({old_form})), {"layer 'objects': has properties"});
    json both = poly("door", 0, 0, {{0, 0}, {5, 0}, {0, 5}}, named);
    both["point"] = true;
    refused(map_of(json::array({layer("objects", json::array({both}))})),
            {"'door': is drawn as two shapes at once"});
    json backwards = rect("lamp", 10, 10, -31, 40, json::array({prop("sprite", "string", "x")}));
    backwards["gid"] = 3;
    refused(map_of(json::array({layer("objects", json::array({backwards}))})),
            {"'lamp': has a size below nothing (-31 by 40)"});
}

TEST(room_import, the_walkable_corners_are_held_to_the_ceiling_before_holes_are_fitted) {
    json shapes = json::array({rect("floor", 0, 0, 640, 360)});
    for (int i = 0; i < 2000; ++i) {
        json hole = rect("h" + std::to_string(i), 1 + (i % 600), 1 + (i / 600) * 3, 1, 1);
        hole["type"] = "hole";
        shapes.push_back(hole);
    }
    const auto started = std::chrono::steady_clock::now();
    refused(map_of(json::array({layer("walkable", shapes)})),
            {"layer 'walkable': has 8004 corners, its holes' counted: more than 256"});
    EXPECT_LT(std::chrono::steady_clock::now() - started, std::chrono::seconds(5));
}

TEST(room_import, names_with_control_characters_are_shown_escaped_and_the_ledger_escapes_them) {
    const auto made = import(map_of(json::array({layer(
        "objects",
        json::array({rect(std::string("a\x1b") + "b" + std::string(1, '\0'), 0, 0, 5, 5)}))})));
    ASSERT_FALSE(made);
    EXPECT_NE(made.error().message.find("'a\\x1Bb\\x00'"), std::string::npos)
        << made.error().message;
    EXPECT_EQ(made.error().message.find('\x1b'), std::string::npos);
    // (The ledger's entry: --out in its command, and control characters as \uXXXX.)
    const fs::path dir = temp_root() / "tiled_ledger/rooms";
    fs::remove_all(dir.parent_path());
    write_text(
        dir / "hall.tmj",
        map_of(json::array({layer(
                   "objects", json::array({rect("door", 0, 0, 5, 5,
                                                json::array({prop("name", "string", "D")}))}))}))
            .dump());
    std::string out, err;
    ASSERT_EQ(run_tool({"room", "import", (dir / "hall.tmj").string(), "--out",
                        (dir / "made").string(), "--ledger", "--licence", "CC0\x01"},
                       &out, &err),
              0)
        << err;
    EXPECT_NE(out.find("command = \"starspeed-pack room import " +
                       (dir / "hall.tmj").generic_string() + " --out " +
                       (dir / "made").generic_string() + "\""),
              std::string::npos)
        << out;
    EXPECT_NE(out.find("licence = \"CC0\\u0001\""), std::string::npos) << out;
}

TEST(room_import, a_number_of_thousands_of_digits_is_told_cut_short) {
    const auto made =
        import_text("{\"type\": \"map\", \"width\": 1" + std::string(5000, '0') + "}");
    ASSERT_FALSE(made);
    EXPECT_LT(made.error().message.size(), 300u) << made.error().message;
    EXPECT_NE(made.error().message.find("number overflow parsing '100000000000000000000000...'"),
              std::string::npos)
        << made.error().message;
}

TEST(room_preview, a_picture_past_the_ceiling_is_refused_before_anything_is_decoded) {
    const fs::path pack = temp_root() / "tiled_preview_big";
    fs::remove_all(pack);
    // (A backdrop whose header says 16384 by 4096: only the header is there, so a preview that
    // decoded it would fail otherwise, and slowly.)
    std::string header = "\x89PNG\r\n\x1a\n";
    header += std::string("\0\0\0\x0dIHDR", 8);
    header += std::string("\0\0\x40\0\0\0\x10\0\x08\x03\0\0\0", 13);
    write_text(pack / "pictures/vast.png", header);
    write_text(pack / "rooms/vast.json", R"({"format": 1, "backdrop": "vast"})");
    std::string out, err;
    const auto started = std::chrono::steady_clock::now();
    EXPECT_EQ(run_tool({"room", "preview", (pack / "rooms/vast.json").string(), "--scale", "4",
                        "--out", (pack / "vast.png").string()},
                       &out, &err),
              1);
    EXPECT_NE(err.find("its preview would be 65536 by 16384 pixels, more than 16777216 (a "
                       "technical ceiling of the "
                       "preview): give a lower --scale, or preview a smaller room"),
              std::string::npos)
        << err;
    EXPECT_LT(std::chrono::steady_clock::now() - started, std::chrono::seconds(2));
    // (A room of 4096 by 4096 at a scale of 4 too; at 1 it is drawn.)
    write_text(pack / "rooms/wide.json", R"({"format": 1, "space": [4096, 4096]})");
    EXPECT_EQ(run_tool({"room", "preview", (pack / "rooms/wide.json").string(), "--scale", "4",
                        "--out", (pack / "wide.png").string()},
                       &out, &err),
              1);
    EXPECT_NE(err.find("16384 by 16384 pixels"), std::string::npos) << err;
    // (A backdrop past the ceiling, in a room of a small space.)
    write_text(pack / "rooms/small.json",
               R"({"format": 1, "space": [64, 64], "backdrop": "vast"})");
    EXPECT_EQ(run_tool({"room", "preview", (pack / "rooms/small.json").string(), "--out",
                        (pack / "s.png").string()},
                       &out, &err),
              1);
    EXPECT_NE(err.find("is 16384 by 4096 pixels, more than the preview reads"), std::string::npos)
        << err;
    EXPECT_FALSE(fs::exists(pack / "vast.png"));
    // (The same backdrop as a map's image layer: judged by its header too, not decoded as the
    // import judges it.)
    json m = map_of(json::array({{{"type", "imagelayer"},
                                  {"name", "backdrop"},
                                  {"image", "../pictures/vast.png"},
                                  {"opacity", 1},
                                  {"visible", true},
                                  {"x", 0},
                                  {"y", 0}}}));
    m["width"] = 8;
    m["height"] = 8;
    write_text(pack / "rooms/vast_map.tmj", m.dump());
    EXPECT_EQ(run_tool({"room", "preview", (pack / "rooms/vast_map.tmj").string(), "--out",
                        (pack / "m.png").string()},
                       &out, &err),
              1);
    EXPECT_NE(err.find("is 16384 by 4096 pixels, more than the preview reads"), std::string::npos)
        << err;
    EXPECT_FALSE(fs::exists(pack / "m.png"));
}

TEST(room_preview, a_maps_backdrop_the_import_would_refuse_is_refused_in_its_words_not_drawn) {
    // (Full colour where the backdrop is to be paletted, or a palette picture on another palette
    // than the game's, that of the picture behind its menus: the import refuses either, so the
    // preview of the map, which draws what the import would write, does too.)
    const fs::path pack = temp_root() / "tiled_preview_judged";
    fs::remove_all(pack);
    const auto pal = spread_palette();
    write_palette_picture(pack / "pictures/title.png", 64, 64, pal, [](int, int) { return 1; });
    write_text(pack / "menus.json",
               R"({"pages": {"main_menu": {"background": "title", "choices": []}}})");
    auto other = pal;
    other.colors[5] = {9, 9, 9};
    write_palette_picture(pack / "pictures/odd.png", 64, 64, other,
                          [](int x, int) { return x % 7; });
    write_rgba_picture(pack / "pictures/full.png", 64, 64,
                       [](int, int) { return std::array{1, 2, 3, 255}; });
    for (const auto& [picture, words] : std::vector<std::pair<std::string, std::string>>{
             {"full", "is a full-colour picture, and this map is imported with a palette picture"},
             {"odd", "whose palette differs from the game's"}}) {
        json m = map_of(json::array({{{"type", "imagelayer"},
                                      {"name", "backdrop"},
                                      {"image", "../pictures/" + picture + ".png"},
                                      {"opacity", 1},
                                      {"visible", true},
                                      {"x", 0},
                                      {"y", 0}}}));
        m["width"] = 8;
        m["height"] = 8;
        write_text(pack / "rooms" / (picture + ".tmj"), m.dump());
        std::string out, err;
        EXPECT_EQ(run_tool({"room", "preview", (pack / "rooms" / (picture + ".tmj")).string(),
                            "--paletted", "--out", (pack / (picture + ".png")).string()},
                           &out, &err),
                  1)
            << picture;
        EXPECT_NE(err.find(words), std::string::npos) << err;
        EXPECT_FALSE(fs::exists(pack / (picture + ".png")));
    }
    // (Not said to be paletted, the one in full colour is drawn.)
    {
        std::string out, err;
        EXPECT_EQ(run_tool({"room", "preview", (pack / "rooms/full.tmj").string(), "--out",
                            (pack / "full.png").string()},
                           &out, &err),
                  0)
            << err;
    }
    // (A good backdrop is drawn.)
    write_palette_picture(pack / "pictures/good.png", 64, 64, pal,
                          [](int x, int) { return x % 7; });
    json m = map_of(json::array({{{"type", "imagelayer"},
                                  {"name", "backdrop"},
                                  {"image", "../pictures/good.png"},
                                  {"opacity", 1},
                                  {"visible", true},
                                  {"x", 0},
                                  {"y", 0}}}));
    m["width"] = 8;
    m["height"] = 8;
    write_text(pack / "rooms/good.tmj", m.dump());
    std::string out, err;
    EXPECT_EQ(run_tool({"room", "preview", (pack / "rooms/good.tmj").string(), "--out",
                        (pack / "good.png").string()},
                       &out, &err),
              0)
        << err;
}

TEST(room_preview, a_map_is_drawn_with_the_states_the_import_would_keep) {
    const fs::path dir = temp_root() / "tiled_preview_kept/rooms";
    fs::remove_all(dir.parent_path());
    // (The map starts the wheel in the state spin, which only the set file beside it has.)
    write_text(dir / "w.tmj",
               map_of(json::array({layer(
                          "objects",
                          json::array({point("wheel", 20, 20,
                                             json::array({prop("sprite", "string", "w"),
                                                          prop("state", "string", "spin")}))}))}))
                   .dump());
    write_text(dir / "w.json", R"({"format": 1, "objects": [{"id": "wheel", "sprite": "w",
        "states": {"idle": {"tag": "idle"}, "spin": {"tag": "spin"}}, "state": "idle"}]})");
    std::string out, err;
    EXPECT_EQ(
        run_tool({"room", "preview", (dir / "w.tmj").string(), "--out", (dir / "w.png").string()},
                 &out, &err),
        0)
        << err;
    // (Without them it is refused, in words that write nothing: a preview writes no set file.)
    fs::remove(dir / "w.json");
    EXPECT_EQ(
        run_tool({"room", "preview", (dir / "w.tmj").string(), "--out", (dir / "w.png").string()},
                 &out, &err),
        1);
    EXPECT_NE(err.find("the room it makes is refused"), std::string::npos) << err;
    EXPECT_EQ(err.find("nothing is written"), std::string::npos) << err;
    // (A set file beside it that cannot be read is told.)
    write_text(dir / "w.json", "{");
    EXPECT_EQ(
        run_tool({"room", "preview", (dir / "w.tmj").string(), "--out", (dir / "w.png").string()},
                 &out, &err),
        1);
    EXPECT_NE(err.find("cannot be read (it is not JSON"), std::string::npos) << err;
}

TEST(room_import_check, a_map_that_cannot_be_read_is_told) {
    const fs::path pack = temp_root() / "tiled_check_unreadable";
    fs::remove_all(pack);
    fs::copy(example, pack, fs::copy_options::recursive);
    fs::permissions(pack / "rooms/store_room.tmj", fs::perms::none);
    if (std::ifstream(pack / "rooms/store_room.tmj")) {
        fs::permissions(pack / "rooms/store_room.tmj", fs::perms::owner_all);
        GTEST_SKIP() << "the file can be read without permission (run as root)";
    }
    bool told = false;
    for (const auto& p : check_pack(pack))
        told = told ||
               (p.file == "rooms/store_room.tmj" && p.warning &&
                p.what.find("cannot be read, so it cannot be imported again") != std::string::npos);
    fs::permissions(pack / "rooms/store_room.tmj", fs::perms::owner_all);
    EXPECT_TRUE(told);
}

// ------------------------------------------------------------------ tile layers

namespace {

/// A folder of a game with a palette behind its menus and a tileset's picture of `columns` by 2
/// tiles of 8 pixels, each tile `n` (from 0) of the entry 10 + n, its top left pixel of the
/// entry 1.
fs::path tiles_pack(const std::string& name, int columns = 4) {
    const fs::path pack = temp_root() / name;
    fs::remove_all(pack);
    const auto pal = spread_palette();
    write_palette_picture(pack / "pictures/title.png", 16, 16, pal, [](int, int) { return 3; });
    write_text(pack / "game.toml", "id = \"x\"\nname = \"X\"\napi = 1\nformat = 6\n");
    write_text(pack / "menus.json", R"({"first": "m", "pages": {"m": {"background": "title"}}})");
    write_palette_picture(pack / "rooms/tiles/a.png", columns * 8, 16, pal, [&](int x, int y) {
        return x % 8 == 0 && y % 8 == 0 ? 1 : 10 + x / 8 + y / 8 * columns;
    });
    return pack;
}

const json sheet_a = {{"firstgid", 1}, {"name", "a"},    {"image", "tiles/a.png"},
                      {"columns", 4},  {"tilewidth", 8}, {"tileheight", 8},
                      {"margin", 0},   {"spacing", 0},   {"tilecount", 8}};

/// A tile layer of a map of 4 by 3 cells.
json tiles_of(const std::string& name, const std::vector<std::uint32_t>& cells) {
    return {{"type", "tilelayer"}, {"name", name},    {"width", 4}, {"height", 3}, {"data", cells},
            {"opacity", 1},        {"visible", true}, {"x", 0},     {"y", 0}};
}

/// A map of 32 by 24, 4 by 3 cells of 8.
json small_map(json layers, json tilesets = json::array({sheet_a}), json props = json::array()) {
    auto m = map_of(std::move(layers), std::move(props));
    m["width"] = 4, m["height"] = 3;
    m["tilesets"] = std::move(tilesets);
    return m;
}

/// (On the palette, but where `paletted` is false: the tests of the tiles read their entries.)
core::result<tiled_room> import_in(const fs::path& pack, const json& map, bool paletted = true) {
    auto c = context_in(pack / "rooms/test.tmj");
    c.paletted = paletted;
    c.pack = pack;
    c.palette = spread_palette();
    c.palette_from = "the test's";
    return room_from_tiled(map.dump(), c);
}

int at(const tiled_room& room, int x, int y) {
    return room.drawn->pixels[static_cast<std::size_t>(y * room.drawn->width + x)];
}

/// That the map is refused with words that hold each of `words`.
void refused_in(const fs::path& pack, const json& map, const std::vector<std::string>& words,
                bool paletted = true) {
    const auto made = import_in(pack, map, paletted);
    ASSERT_FALSE(made) << map.dump();
    for (const auto& w : words)
        EXPECT_NE(made.error().message.find(w), std::string::npos)
            << "'" << w << "' not in: " << made.error().message;
}

constexpr std::uint32_t across = 0x80000000u, down = 0x40000000u, corner = 0x20000000u;

} // namespace

TEST(room_import_tiles, tile_layers_are_drawn_lowest_first_into_the_backdrop_named_as_the_room) {
    const auto pack = tiles_pack("tiles_drawn");
    const auto ground = tiles_of("ground", {1, 2, 3, 4, 5, 6, 7, 8, 1, 1, 1, 0});
    const auto over = tiles_of("over", {0, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    const auto made = import_in(pack, small_map(json::array({ground, over})));
    ASSERT_TRUE(made) << made.error().message;
    ASSERT_TRUE(made->drawn);
    EXPECT_EQ(json::parse(made->text)["backdrop"], "test");
    EXPECT_EQ(made->drawn_name, "test");
    EXPECT_EQ(made->drawn->width, 32);
    EXPECT_EQ(made->drawn->height, 24);
    EXPECT_EQ(at(*made, 4, 4), 10);
    EXPECT_EQ(at(*made, 12, 4), 17) << "the upper layer's tile";
    EXPECT_EQ(at(*made, 28, 12), 17);
    EXPECT_EQ(at(*made, 0, 0), 1);
    EXPECT_EQ(at(*made, 28, 20), 0) << "a cell of no tile is clear";
    // (The property names the picture.)
    const auto named =
        import_in(pack, small_map(json::array({ground}), json::array({sheet_a}),
                                  json::array({prop("backdrop", "string", "shop_drawn")})));
    ASSERT_TRUE(named) << named.error().message;
    EXPECT_EQ(json::parse(named->text)["backdrop"], "shop_drawn");
    refused_in(pack,
               small_map(json::array({ground}), json::array({sheet_a}),
                         json::array({prop("backdrop", "string", "../title")})),
               {"its property 'backdrop', '../title', is the name of the picture its tiles are "
                "drawn into, and is not one the game takes"});
    // (Drawn over an image layer's picture, in the order of the layers.)
    write_palette_picture(pack / "pictures/wall.png", 32, 24, spread_palette(),
                          [](int, int) { return 99; });
    const json wall = {{"type", "imagelayer"}, {"name", "wall"}, {"image", "../pictures/wall.png"}};
    const auto both = import_in(pack, small_map(json::array({wall, over})));
    ASSERT_TRUE(both) << both.error().message;
    EXPECT_EQ(at(*both, 4, 4), 99);
    EXPECT_EQ(at(*both, 12, 4), 17);
    EXPECT_EQ(both->drawn_from.size(), 2u);
    refused_in(pack,
               small_map(json::array({wall, over}), json::array({sheet_a}),
                         json::array({prop("backdrop", "string", "wall")})),
               {"its picture is pictures/wall.png, which the map's tiles are drawn into"});
}

TEST(room_import_tiles, a_map_saved_by_tiled_is_drawn_as_tiled_draws_it) {
    // (Its sheet has a margin, a spacing and full colour; others are larger than the grid, moved,
    // or single pictures; its tiles are flipped and turned in every way:
    // tests/fixtures/tiled_tiles/make.py.)
    const fs::path pack = source / "tests/fixtures/tiled_tiles";
    const auto title = text_of(pack / "pictures/title.png");
    const auto palette = formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(title.data()), title.size()));
    ASSERT_TRUE(palette);
    tiled_context c;
    c.file = pack / "rooms/hall.tmj";
    c.shown = "rooms/hall.tmj";
    c.pack = pack;
    c.palette = palette->pal;
    c.paletted = true;
    const auto made = room_from_tiled(text_of(c.file), c);
    ASSERT_TRUE(made) << made.error().message;
    ASSERT_TRUE(made->drawn);
    const auto bytes = text_of(pack / "hall_by_tiled.png");
    const auto tiled = formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
    ASSERT_TRUE(tiled);
    ASSERT_EQ(tiled->format, content::pixel_format::rgba8);
    ASSERT_EQ(made->drawn->width, tiled->width);
    ASSERT_EQ(made->drawn->height, tiled->height);
    int differ = 0;
    for (std::size_t i = 0; i < made->drawn->pixels.size(); ++i) {
        const auto entry = made->drawn->pixels[i];
        const auto& mine = palette->pal->colors[entry];
        const auto* theirs = &tiled->pixels[i * 4];
        const bool same = entry == 0 ? theirs[3] == 0
                                     : theirs[3] == 255 && mine.r == theirs[0] &&
                                           mine.g == theirs[1] && mine.b == theirs[2];
        differ += same ? 0 : 1;
    }
    EXPECT_EQ(differ, 0);
    std::string notes;
    for (const auto& n : made->notes)
        notes += n + "\n";
    EXPECT_NE(notes.find("layer 'sketch' is hidden in Tiled"), std::string::npos) << notes;
    EXPECT_NE(
        notes.find("its picture sheet.png is a full-colour picture with alpha: each colour of it "
                   "is drawn in the nearest one of the game's palette"),
        std::string::npos)
        << notes;
}

TEST(room_import_tiles, tilesets_are_read_from_the_map_a_tsj_or_a_tsx_the_same) {
    const auto pack = tiles_pack("tiles_sets");
    const auto layers = json::array({tiles_of("ground", {1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3, 4})});
    const auto embedded = import_in(pack, small_map(layers));
    ASSERT_TRUE(embedded) << embedded.error().message;
    json tsj = sheet_a;
    tsj.erase("firstgid");
    tsj["type"] = "tileset", tsj["image"] = "a.png";
    write_text(pack / "rooms/tiles/a.tsj", tsj.dump());
    write_text(
        pack / "rooms/tiles/a.tsx",
        "\xEF\xBB\xBF<?xml version='1.0' encoding='UTF-8'?>\r\n<!-- <x> -->\n<tileset name='a "
        "&lt;b&gt; "
        "&#x41;&#233;' tilewidth='8' tileheight=\"8\" tilecount=\"8\" columns=\"4\">\n <properties>"
        "<property name=\"x\"><![CDATA[</tileset>]]></property></properties><image "
        "source=\"&#97;.png\" width=\"32\" height=\"16\"/>\n</tileset>\n");
    for (const std::string file : {"tiles/a.tsj", "tiles/a.tsx"}) {
        const auto made =
            import_in(pack, small_map(layers, json::array({{{"firstgid", 1}, {"source", file}}})));
        ASSERT_TRUE(made) << made.error().message;
        EXPECT_EQ(made->drawn->pixels, embedded->drawn->pixels) << file;
        ASSERT_EQ(made->drawn_from.size(), 2u);
        EXPECT_EQ(made->drawn_from[0], pack / "rooms" / file);
        EXPECT_EQ(made->drawn_from[1], pack / "rooms/tiles/a.png");
    }
    // (Two tilesets; the second is not read where no tile is of it.)
    const json gone = {{"firstgid", 9}, {"source", "tiles/gone.tsx"}};
    EXPECT_TRUE(import_in(pack, small_map(layers, json::array({gone, sheet_a}))));
    refused_in(pack,
               small_map(json::array({tiles_of("ground", {1, 9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})}),
                         json::array({gone, sheet_a})),
               {"rooms/test.tmj: tileset tiles/gone.tsx: cannot be read"});
}

TEST(room_import_tiles, tiles_are_flipped_and_turned_and_a_turned_tile_must_be_square) {
    const auto pack = tiles_pack("tiles_flips");
    const auto made = import_in(
        pack, small_map(json::array(
                  {tiles_of("ground", {1, 1 | across, 1 | down, 1 | across | down, 1 | corner,
                                       1 | corner | across, 0, 0, 0, 0, 0, 0})})));
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(at(*made, 0, 0), 1);
    EXPECT_EQ(at(*made, 15, 0), 1);
    EXPECT_EQ(at(*made, 16, 7), 1);
    EXPECT_EQ(at(*made, 31, 7), 1);
    EXPECT_EQ(at(*made, 0, 8), 1);
    EXPECT_EQ(at(*made, 15, 8), 1);
    json wide = sheet_a;
    wide["tilewidth"] = 16, wide["columns"] = 2;
    refused_in(
        pack,
        small_map(json::array({tiles_of("ground", {0, 0, 0, 0, 0, 1 | corner, 0, 0, 0, 0, 0, 0})}),
                  json::array({wide})),
        {"layer 'ground', the tile at column 1, row 1: is turned, and is 16 by 8 pixels: the "
         "import turns only square tiles"});
    refused_in(pack,
               small_map(json::array(
                   {tiles_of("ground", {1 | 0x10000000u, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})})),
               {"is turned as a tile of a hexagonal map is"});
}

namespace {

const json on_the_palette = json::array({prop("paletted", "bool", true)});

/// The pixel at (x, y) of the backdrop drawn in full colour.
std::array<int, 4> colour_at(const content::image& p, int x, int y) {
    EXPECT_EQ(p.format, content::pixel_format::rgba8);
    const auto* at = &p.pixels[static_cast<std::size_t>(y * p.width + x) * 4];
    return {at[0], at[1], at[2], at[3]};
}

content::image picture_of(const fs::path& file) {
    const auto bytes = text_of(file);
    auto read = formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
    EXPECT_TRUE(read) << file;
    return read ? std::move(*read) : content::image{};
}

/// A pack with a sheet of full-colour tiles: opaque, half clear, a quarter clear, clear.
fs::path colour_pack(const std::string& name) {
    const auto pack = tiles_pack(name);
    write_rgba_picture(pack / "rooms/tiles/a.png", 32, 16, [](int x, int y) {
        const std::array<std::array<int, 4>, 4> tiles{
            {{201, 103, 7, 255}, {0, 0, 0, 128}, {10, 20, 250, 191}, {9, 9, 9, 0}}};
        auto c = tiles[static_cast<std::size_t>(x / 8)];
        c[1] += y; // (so that each row of a tile is its own colour)
        return c;
    });
    return pack;
}

} // namespace

TEST(room_import_full_colour, tiles_keep_their_colours_and_half_clear_ones_are_blended) {
    const auto pack = colour_pack("tiles_full");
    const auto ground = tiles_of("ground", {1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0});
    const auto shade = tiles_of("shade", {0, 2, 2, 4, 0, 0, 0, 0, 0, 0, 0, 0});
    const auto map = small_map(json::array({ground, shade}), json::array({sheet_a}));
    const auto made = import_in(pack, map, false);
    ASSERT_TRUE(made) << made.error().message;
    ASSERT_TRUE(made->drawn);
    EXPECT_FALSE(made->asks_paletted);
    EXPECT_FALSE(made->drawn->pal);
    EXPECT_TRUE(made->notes.empty()) << made->notes.front();
    const auto& p = *made->drawn;
    EXPECT_EQ(colour_at(p, 0, 0), (std::array{201, 103, 7, 255}));
    EXPECT_EQ(colour_at(p, 0, 3), (std::array{201, 106, 7, 255}));
    EXPECT_EQ(colour_at(p, 8, 0), (std::array{100, 51, 3, 255})) << "a shadow over the floor";
    EXPECT_EQ(colour_at(p, 16, 0), (std::array{0, 0, 0, 128})) << "a shadow over nothing";
    EXPECT_EQ(colour_at(p, 24, 0), (std::array{201, 103, 7, 255})) << "a clear tile over it";
    EXPECT_EQ(colour_at(p, 0, 20)[3], 0);
    // (With no palette known, the same.)
    auto c = context_in(pack / "rooms/test.tmj");
    c.pack = pack;

    const auto asked = room_from_tiled(small_map(json::array({ground, shade})).dump(), c);
    ASSERT_TRUE(asked) << asked.error().message;

    EXPECT_EQ(asked->drawn->pixels, p.pixels);
    EXPECT_EQ(asked->text, made->text) << "the set file does not differ";
    // (On the palette by the option, and by the map's property; the property false is as none.)
    const auto of = [&](const json& props, bool paletted) {
        const auto plain = import_in(
            pack, small_map(json::array({ground, shade}), json::array({sheet_a}), props), paletted);
        EXPECT_TRUE(plain) << plain.error().message;
        return plain ? plain->drawn->format : content::pixel_format{};
    };
    EXPECT_EQ(of(json::array(), true), content::pixel_format::indexed8);
    EXPECT_EQ(of(on_the_palette, false), content::pixel_format::indexed8);
    EXPECT_EQ(of(json::array({prop("paletted", "bool", false)}), false),
              content::pixel_format::rgba8);
    refused_in(pack,
               small_map(json::array({ground}), json::array({sheet_a}),
                         json::array({prop("paletted", "string", "yes")})),
               {"paletted", "bool"});
}

TEST(room_import_full_colour, a_layers_opacity_is_kept_and_what_is_not_drawn_is_refused_in_words) {
    const auto pack = colour_pack("tiles_full_layers");
    const auto ground = tiles_of("ground", {1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    auto over = tiles_of("over", {0, 3, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    over["opacity"] = 0.5;
    const auto with = [&](const json& layer, const json& props) {
        return small_map(json::array({ground, layer}), json::array({sheet_a}), props);
    };
    const auto made = import_in(pack, with(over, json::array()), false);
    ASSERT_TRUE(made) << made.error().message;
    // (191 of 255 at 128 of 255 is 96.)
    EXPECT_EQ(colour_at(*made->drawn, 16, 0), (std::array{10, 20, 250, 96}));
    EXPECT_EQ(colour_at(*made->drawn, 8, 0), (std::array{129, 72, 98, 255}));
    refused_in(pack, with(over, on_the_palette), {"its Opacity is not 1", "leave out --paletted"},
               false);
    auto tinted = ground;
    tinted["tintcolor"] = "#ff0000";
    refused_in(pack, with(tinted, json::array()),
               {"it has a Tint Color", "which the import does not draw", "for example 50"}, false);
    auto mixed = ground;
    mixed["mode"] = "multiply";
    refused_in(pack, with(mixed, json::array()), {"its Blend Mode is not Normal"}, false);
    // (A picture on the game's palette has its entry 0 clear, as the game draws it.)
    write_palette_picture(pack / "rooms/tiles/a.png", 32, 16, spread_palette(),
                          [](int x, int) { return x % 8 == 0 ? 0 : 9; });
    const auto entries =
        import_in(pack, small_map(json::array({ground}), json::array({sheet_a})), false);
    ASSERT_TRUE(entries) << entries.error().message;
    EXPECT_EQ(colour_at(*entries->drawn, 0, 0)[3], 0);
    EXPECT_EQ(colour_at(*entries->drawn, 1, 0), (std::array{9, 246, 63, 255}));
}

TEST(room_import_full_colour, an_image_layer_is_the_backdrop_itself_or_is_drawn_among_the_tiles) {
    const auto pack = colour_pack("tiles_full_image");
    write_rgba_picture(pack / "pictures/wall.png", 32, 24,
                       [](int x, int y) { return std::array{x * 7, y * 9, 77, 255}; });
    const json wall = {{"type", "imagelayer"}, {"name", "wall"}, {"image", "../pictures/wall.png"}};
    const auto alone = import_in(pack, small_map(json::array({wall}), json::array()), false);
    ASSERT_TRUE(alone) << alone.error().message;
    EXPECT_FALSE(alone->drawn) << "nothing is drawn: the picture is shown as it is";
    EXPECT_EQ(json::parse(alone->text)["backdrop"], "wall");
    const auto shade = tiles_of("shade", {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    const auto both =
        import_in(pack, small_map(json::array({wall, shade}), json::array({sheet_a})), false);
    ASSERT_TRUE(both) << both.error().message;
    EXPECT_EQ(colour_at(*both->drawn, 20, 10), (std::array{140, 90, 77, 255}));
    EXPECT_EQ(colour_at(*both->drawn, 7, 0), (std::array{24, 0, 38, 255}));
    refused_in(pack, small_map(json::array({wall}), json::array(), on_the_palette),
               {"is a full-colour picture", "leave out --paletted"}, false);
    // (A palette picture as the backdrop is still one on the game's palette.)
    auto other = spread_palette();
    other.colors[5] = {9, 9, 9};
    write_palette_picture(pack / "pictures/wall.png", 32, 24, other, [](int, int) { return 5; });
    refused_in(pack, small_map(json::array({wall}), json::array()),
               {"whose palette differs from the game's", "or save it in full colour, as RGB"},
               false);
}

TEST(room_import_full_colour, the_tool_writes_it_draws_over_it_and_the_check_and_preview_know_it) {
    const auto pack = colour_pack("tiles_full_tool");
    const auto ground = tiles_of("ground", {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1});
    const auto shade = tiles_of("shade", {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    const auto file = pack / "rooms/test.tmj";
    write_text(file, small_map(json::array({ground, shade})).dump());
    const auto drawn = pack / "pictures/test.png";
    std::string out, err;
    ASSERT_EQ(
        run_tool({"room", "import", file.string(), "--ledger", "--licence", "CC0-1.0"}, &out, &err),
        0)
        << err;
    EXPECT_NE(out.find("drawn from the map's tiles in full colour"), std::string::npos) << out;
    EXPECT_NE(out.find("room import rooms/test.tmj\""), std::string::npos) << out;
    const auto picture = picture_of(drawn);
    EXPECT_EQ(colour_at(picture, 1, 0), (std::array{100, 51, 3, 255}));
    EXPECT_EQ(colour_at(picture, 9, 0), (std::array{201, 103, 7, 255}));
    const auto first = text_of(drawn);
    // (Imported again: over its own picture, the same bytes; and back to the palette.)
    ASSERT_EQ(run_tool({"room", "import", file.string()}, &out, &err), 0) << err;
    EXPECT_EQ(text_of(drawn), first);
    const auto of_check = [&] {
        std::string found;
        for (const auto& p : check_pack(pack))
            if (p.file == "pictures/test.png" || p.file.starts_with("rooms/test"))
                found += format(p) + "\n";
        return found;
    };
    EXPECT_EQ(of_check().find("is not what the tiles"), std::string::npos) << of_check();
    EXPECT_EQ(of_check().find("256 colours"), std::string::npos)
        << "a game that says nothing of truecolour shows it all the same: " << of_check();
    // (The map painted on and not imported again: told, with the command that made the picture.)
    write_text(file, small_map(json::array({ground})).dump());
    EXPECT_NE(of_check().find("they differ first at 0, 0"), std::string::npos) << of_check();
    EXPECT_NE(of_check().find("room import rooms/test.tmj)"), std::string::npos) << of_check();
    write_text(file, small_map(json::array({ground, shade})).dump());
    // (On the palette, and the check takes the picture there for what was meant.)
    ASSERT_EQ(run_tool({"room", "import", file.string(), "--paletted", "--ledger", "--licence",
                        "CC0-1.0"},
                       &out, &err),
              0)
        << err;
    EXPECT_NE(out.find("room import rooms/test.tmj --paletted\""), std::string::npos) << out;
    EXPECT_EQ(picture_of(drawn).format, content::pixel_format::indexed8);
    EXPECT_EQ(of_check().find("is not what the tiles"), std::string::npos) << of_check();
    write_text(file, small_map(json::array({ground})).dump());
    EXPECT_NE(of_check().find("room import rooms/test.tmj --paletted)"), std::string::npos)
        << of_check();
    // (A layer half clear, which no palette picture has: the picture there is not the map's.)
    auto faint = shade;
    faint["opacity"] = 0.5;
    write_text(file, small_map(json::array({ground, faint})).dump());
    EXPECT_NE(of_check().find("it is a palette picture, and the map is drawn in full colour"),
              std::string::npos)
        << of_check();
    // (A palette picture that comes to be in full colour is told of, once.)
    write_text(file, small_map(json::array({ground, shade})).dump());
    ASSERT_EQ(run_tool({"room", "import", file.string()}, &out, &err), 0) << err;
    EXPECT_NE(out.find("note: pictures/test.png was a palette picture before"), std::string::npos)
        << out;
    EXPECT_EQ(text_of(drawn), first);
    ASSERT_EQ(run_tool({"room", "import", file.string()}, &out, &err), 0) << err;
    EXPECT_EQ(out.find("was a palette picture before"), std::string::npos) << out;
    // (A map that says it is paletted, over a picture in full colour.)
    write_text(
        file,
        small_map(json::array({ground, shade}), json::array({sheet_a}), on_the_palette).dump());
    EXPECT_NE(of_check().find("it is a full-colour picture, and the map is drawn on the palette"),
              std::string::npos)
        << of_check();
    write_text(file, small_map(json::array({ground, shade})).dump());
    // (The preview, of the set file and of the map, is the picture where nothing is over it.)
    for (const auto* name : {"rooms/test.json", "rooms/test.tmj"}) {
        ASSERT_EQ(run_tool({"room", "preview", (pack / name).string(), "--scale", "1", "--out",
                            (pack / "seen.png").string()},
                           &out, &err),
                  0)
            << err;
        const auto seen = picture_of(pack / "seen.png");
        ASSERT_EQ(seen.pixels.size(), picture.pixels.size());
        EXPECT_EQ(seen.pixels, picture.pixels) << name;
    }
}

TEST(room_import_full_colour, an_image_layer_alone_is_not_faded_tinted_or_mixed) {
    // (Nothing is drawn of such a map: the game shows the picture as the file has it.)
    const auto pack = colour_pack("tiles_full_look");
    write_rgba_picture(pack / "pictures/wall.png", 32, 24,
                       [](int x, int y) { return std::array{x * 7, y * 9, 77, 255}; });
    const json wall = {{"type", "imagelayer"}, {"name", "wall"}, {"image", "../pictures/wall.png"}};
    for (const auto& [key, value, words] : std::vector<std::tuple<std::string, json, std::string>>{
             {"opacity", 0.5, "its Opacity is not 1"},
             {"tintcolor", "#ff0000", "it has a Tint Color"},
             {"mode", "multiply", "its Blend Mode is not Normal"}}) {
        auto faded = wall;
        faded[key] = value;
        refused_in(pack, small_map(json::array({faded}), json::array()),
                   {"layer 'wall'", words, "with no tiles in the map", "set the layer's Opacity"},
                   false);
    }
    auto plain = wall;
    plain["opacity"] = 1;
    EXPECT_TRUE(import_in(pack, small_map(json::array({plain}), json::array()), false));
    // (With tiles it is drawn, and its Opacity kept.)
    auto half = wall;
    half["opacity"] = 0.5;
    const auto shade = tiles_of("shade", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4});
    const auto both = import_in(pack, small_map(json::array({half, shade})), false);
    ASSERT_TRUE(both) << both.error().message;
    EXPECT_EQ(colour_at(*both->drawn, 20, 10), (std::array{140, 90, 77, 128}));
}

TEST(room_import_full_colour, a_picture_past_the_ceiling_is_refused_and_told_rounded_up) {
    // (A tile of 600 by 600 pixels of noise, which no file makes smaller: a little over 1 MiB.)
    const auto pack = colour_pack("tiles_full_large");
    std::uint32_t seed = 1;
    write_rgba_picture(pack / "rooms/tiles/a.png", 600, 600, [&](int, int) {
        const auto any = [&] {
            return static_cast<int>((seed = seed * 1664525 + 1013904223) >> 24);
        };
        const int r = any(), g = any(), b = any();
        return std::array{r, g, b, 255};
    });
    auto sheet = sheet_a;
    sheet["tilewidth"] = sheet["tileheight"] = sheet["imagewidth"] = sheet["imageheight"] = 600;
    sheet["columns"] = sheet["tilecount"] = 1;
    auto m = small_map(json::array({tiles_of("g", {1})}), json::array({sheet}));
    m["width"] = m["height"] = 1, m["tilewidth"] = m["tileheight"] = 600;
    m["layers"][0]["width"] = m["layers"][0]["height"] = 1;
    const auto file = pack / "rooms/large.tmj";
    write_text(file, m.dump());
    room_import_options options;
    options.most_drawn_bytes = 1u << 20;
    const auto refused = import_room(file, options);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("would be 2 MiB, and at most 1 MiB are accepted"),
              std::string::npos)
        << refused.error().message;
    EXPECT_FALSE(fs::exists(pack / "pictures/large.png"));
    EXPECT_FALSE(fs::exists(pack / "rooms/large.json"));
    const auto made = import_room(file, {});
    ASSERT_TRUE(made) << made.error().message;
    const auto size = fs::file_size(pack / "pictures/large.png");
    EXPECT_GT(size, 1u << 20);
    EXPECT_LT(size, 2u << 20);
}

TEST(room_import_full_colour, few_colours_or_greys_stay_a_full_colour_picture) {
    const auto pack = tiles_pack("tiles_full_grey");
    write_rgba_picture(pack / "rooms/tiles/a.png", 32, 16, [](int x, int) {
        return std::array{x / 8 * 50, x / 8 * 50, x / 8 * 50, 255};
    });
    write_text(pack / "rooms/test.tmj",
               small_map(json::array({tiles_of("g", {1, 2, 3, 4, 1, 2, 3, 4, 1, 2, 3, 4})}),
                         json::array({sheet_a}))
                   .dump());
    std::string out, err;
    ASSERT_EQ(run_tool({"room", "import", (pack / "rooms/test.tmj").string()}, &out, &err), 0)
        << err;
    EXPECT_EQ(colour_at(picture_of(pack / "pictures/test.png"), 9, 0),
              (std::array{50, 50, 50, 255}));
}

TEST(room_import_tiles, what_it_cannot_draw_is_refused_in_words) {
    const auto pack = tiles_pack("tiles_refused");
    const auto ground = tiles_of("ground", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    const auto with_layer = [&](const char* key, json value) {
        auto l = ground;
        l[key] = std::move(value);
        return small_map(json::array({l}));
    };
    const auto with_set = [&](const char* key, json value) {
        auto t = sheet_a;
        t[key] = std::move(value);
        return small_map(json::array({ground}), json::array({t}));
    };
    refused_in(pack, with_layer("data", "AQAAAA=="),
               {"has its tiles packed as base64", "set Tile Layer Format to CSV"});
    refused_in(pack, with_layer("opacity", 0.5), {"its Opacity is not 1"});
    refused_in(pack, with_layer("tintcolor", "#ff0000"), {"it has a Tint Color"});
    refused_in(pack, with_layer("mode", "multiply"), {"its Blend Mode is not Normal"});
    refused_in(pack, with_layer("data", json::array({1, 2})),
               {"has 2 cells and is not of the map's size, which is 4 by 3 cells"});
    refused_in(pack, with_layer("data", json::array({1, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})),
               {"its cell 1 is not the number of a tile"});
    refused_in(
        pack, with_layer("data", json::array({9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})),
        {"the tile at column 0, row 0: is tile 8 of the tileset 'a', whose picture has 8 tiles"});
    refused_in(pack, small_map(json::array({ground}), json::array()),
               {"is of no tileset of the map"});
    refused_in(pack, with_set("columns", 5), {"says it has 5 columns", "has 4"});
    auto fitted = sheet_a;
    fitted["tilerendersize"] = "grid", fitted["tileheight"] = 16;
    refused_in(pack, small_map(json::array({ground}), json::array({fitted})),
               {"has its Tile Render Size set to Map Grid Size"});
    refused_in(pack, with_set("transparentcolor", "#ff00ff"), {"'Use transparent color'"});
    refused_in(pack, with_set("tilewidth", 0),
               {"'tilewidth' must be a whole number from 1 to 4096"});
    refused_in(pack, with_set("image", "/etc/passwd"), {"by its whole path"});
    refused_in(pack, with_set("image", "../../elsewhere.png"), {"lies outside the pack"});
    refused_in(pack, with_set("image", "tiles/a.bmp"), {"is not a PNG file"});
    refused_in(pack, with_set("image", "tiles/none.png"), {"tiles/none.png: cannot be read"});
    refused_in(pack, with_set("source", "tiles/a.txt"), {"a tileset is a .tsx or a .tsj file"});
    refused_in(pack, with_set("firstgid", 0), {"has no 'firstgid'"});
    refused_in(pack, small_map(json::array({ground}), json::array({sheet_a, sheet_a})),
               {"starts at the same number as another tileset"});
    write_text(pack / "rooms/tiles/bad.png", "not a picture");
    refused_in(pack, with_set("image", "tiles/bad.png"), {"is not a PNG picture"});
}

TEST(room_import_tiles, hostile_tilesets_are_refused_with_a_ceiling_and_never_crash) {
    const auto pack = tiles_pack("tiles_hostile");
    const auto ground = tiles_of("ground", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    const auto with_file = [&](const std::string& name, const std::string& text) {
        write_text(pack / "rooms/tiles" / name, text);
        return small_map(json::array({ground}),
                         json::array({{{"firstgid", 1}, {"source", "tiles/" + name}}}));
    };
    std::string deep;
    for (int i = 0; i < 100; ++i)
        deep += "<a>";
    for (const auto& [text, words] : std::vector<std::pair<std::string, std::string>>{
             {"<!DOCTYPE t [<!ENTITY a \"aaaa\"><!ENTITY b \"&a;&a;\">]><tileset name=\"&b;\"/>",
              "declares a document type"},
             {"<tileset name=\"&b;\"/>", "has an '&' that starts none of"},
             {"<tileset name=\"&#0;\"/>", "has an '&' that starts none of"},
             {"<tileset>" + deep, "more than 64 deep"},
             {"<tileset><image source=\"a.png\"/>", "ends inside its part 'tileset'"},
             {"<tileset", "is not whole XML"},
             {"<tileset name", "is not whole XML"},
             {"<tileset name=\"x", "is not between quotes"},
             {"<tileset></map>", "does not end the part it stands in"},
             {"<tileset name=\"a\" name=\"b\"/>", "gives 'name' twice"},
             {"<tileset tilewidth=\"99999999999999999999\"/>", "is not a whole number"},
             {"<tileset/><tileset/>", "must be one 'tileset'"},
             {"<map/>", "its outer part is 'map'"},
             {"<!-- ", "a '-->' is missing"},
             {"", "holds no tileset"},
             {"<tileset name=\"\xFF\"/>", "is not text of UTF-8"}})
        refused_in(pack, with_file("x.tsx", text), {"tileset tiles/x.tsx: ", words});
    refused_in(pack, with_file("x.tsj", std::string(200, '[')), {"deep inside each other"});
    refused_in(pack, with_file("x.tsj", "{"), {"is not JSON"});
    refused_in(pack, with_file("x.tsj", R"({"type": "map"})"), {"is not a tileset of Tiled's"});
    // (A picture that says it is huge is refused by its first bytes.)
    auto png = text_of(pack / "rooms/tiles/a.png");
    png[17] = 0x01;
    write_text(pack / "rooms/tiles/huge.png", png);
    auto huge = sheet_a;
    huge["image"] = "tiles/huge.png";
    EXPECT_FALSE(import_in(pack, small_map(json::array({ground}), json::array({huge}))));
    write_palette_picture(pack / "rooms/tiles/large.png", 4096, 4097, spread_palette(),
                          [](int, int) { return 1; });
    huge["image"] = "tiles/large.png";
    refused_in(pack, small_map(json::array({ground}), json::array({huge})),
               {"more than 16777216 pixels together"});
    // (Many layers of large tiles are stopped by the pixels drawn.)
    write_palette_picture(pack / "rooms/tiles/slab.png", 2048, 2048, spread_palette(),
                          [](int, int) { return 1; });
    auto slab = sheet_a;
    slab["image"] = "tiles/slab.png", slab["columns"] = 1;
    slab["tilewidth"] = 2048, slab["tileheight"] = 2048;
    auto vast = map_of(json::array(), json::array());
    vast["width"] = 256, vast["height"] = 256;
    vast["tilesets"] = json::array({slab});
    auto full = tiles_of("full", std::vector<std::uint32_t>(65536, 1));
    full["width"] = 256, full["height"] = 256;
    vast["layers"] = json::array({full});
    refused_in(pack, vast, {"brings the pixels drawn for the map's layers to more than"});
    // Mutated tileset files and maps.
    const std::string tsx =
        text_of(source / "tests/fixtures/tiled_tiles/rooms/tiles/furniture.tsx");
    std::mt19937 random(20261227);
    for (int round = 0; round < 3000; ++round) {
        std::string text = tsx;
        for (int k = 0; k < 3 && !text.empty(); ++k) {
            const auto where = random() % text.size();
            if (random() % 3 == 0)
                text[where] = static_cast<char>(random() % 256);
            else if (random() % 2 == 0)
                text.erase(where, 1 + random() % 20);
            else
                text.insert(where, text.substr(random() % text.size(), random() % 60));
        }
        const auto read = tileset_of_xml(text);
        if (!read) {
            EXPECT_FALSE(read.error().message.empty());
        }
    }
    const json base = small_map(json::array({ground}));
    const std::vector<json> values = {json(),    json(true),    json(-1),
                                      json(0),   json(1e300),   json(18446744073709551615u),
                                      json("x"), json::array(), json::object(),
                                      json(0.5), json(65537)};
    for (int round = 0; round < 1500; ++round) {
        json doc = base;
        std::vector<json*> places;
        const std::function<void(json&)> walk = [&](json& v) {
            places.push_back(&v);
            if (v.is_structured())
                for (auto& child : v)
                    walk(child);
        };
        walk(doc);
        *places[random() % places.size()] = values[random() % values.size()];
        const auto result = import_in(pack, doc);
        if (!result) {
            EXPECT_TRUE(result.error().message.starts_with("rooms/test.tmj: "))
                << result.error().message;
        }
    }
}

TEST(room_import_tiles,
     the_command_writes_both_files_their_ledger_entries_and_never_over_a_drawing) {
    const auto pack = tiles_pack("tiles_written");
    const auto map = small_map(json::array({tiles_of("g", {1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0})}));
    const auto file = (pack / "rooms/shop.tmj").string();
    write_text(file, map.dump());
    std::string out, err;
    ASSERT_EQ(run_tool({"room", "import", file, "--ledger", "--licence", "CC0-1.0"}, &out, &err), 0)
        << err;
    EXPECT_NE(
        out.find("wrote pictures/shop.png: 32 by 24 pixels, the backdrop, drawn from the map's "
                 "tiles in full colour"),
        std::string::npos)
        << out;
    EXPECT_NE(out.find("path = \"pictures/shop.png\"\ngenerator = \"starspeed-pack room import\"\n"
                       "command = \"starspeed-pack room import rooms/shop.tmj\"\n"
                       "inputs = [\"rooms/shop.tmj\", \"rooms/tiles/a.png\"]\nsha256 = "),
              std::string::npos)
        << out;
    const auto first = text_of(pack / "pictures/shop.png");
    // (The same map draws the same bytes; a changed one is drawn over the import's own picture.)
    ASSERT_EQ(run_tool({"room", "import", file}, &out, &err), 0) << err;
    EXPECT_EQ(text_of(pack / "pictures/shop.png"), first);
    auto changed = map;
    changed["layers"][0]["data"][0] = 5;
    write_text(file, changed.dump());
    const auto warned = [&](const std::string& words) {
        for (const auto& p : check_pack(pack))
            if (p.warning && p.file == "pictures/shop.png" &&
                p.what.find(words) != std::string::npos)
                return true;
        return false;
    };
    EXPECT_TRUE(
        warned("is not what the tiles of rooms/shop.tmj are drawn as (they differ first at 1, 0)"));
    ASSERT_EQ(run_tool({"room", "import", file}, &out, &err), 0) << err;
    EXPECT_NE(text_of(pack / "pictures/shop.png"), first);
    EXPECT_FALSE(warned("shop.tmj"));
    // (The preview draws the tiles, writing neither file.)
    const auto preview = (pack / "p.png").string();
    fs::remove(pack / "pictures/shop.png");
    EXPECT_TRUE(warned("is not there"));
    ASSERT_EQ(run_tool({"room", "preview", file, "--out", preview, "--scale", "1"}, &out, &err), 0)
        << err;
    EXPECT_NE(out.find("over its backdrop"), std::string::npos) << out;
    EXPECT_FALSE(fs::exists(pack / "pictures/shop.png"));
    // A picture a person drew there is left alone, and nothing else is written.
    write_palette_picture(pack / "pictures/shop.png", 32, 24, spread_palette(),
                          [](int, int) { return 50; });
    const auto drawing = text_of(pack / "pictures/shop.png");
    const auto set_before = text_of(pack / "rooms/shop.json");
    write_text(file, map.dump());
    EXPECT_EQ(run_tool({"room", "import", file}, &out, &err), 1);
    EXPECT_NE(err.find("the picture there is not one the import drew, or was changed since"),
              std::string::npos)
        << err;
    EXPECT_EQ(text_of(pack / "pictures/shop.png"), drawing);
    EXPECT_EQ(text_of(pack / "rooms/shop.json"), set_before);
    // With --out both files go there; without it a map outside a folder rooms is refused.
    ASSERT_EQ(run_tool({"room", "import", file, "--out", (pack / "made").string()}, &out, &err), 0)
        << err;
    EXPECT_EQ(text_of(pack / "made/shop.png"), first);
    EXPECT_TRUE(fs::exists(pack / "made/shop.json"));
    for (const auto& entry : fs::directory_iterator(pack / "made"))
        EXPECT_FALSE(entry.path().filename().string().starts_with(".")) << entry.path();
}

TEST(room_import_tiles, files_planted_beside_the_ones_written_are_not_followed) {
    const auto pack = tiles_pack("tiles_planted");
    const auto map = small_map(json::array({tiles_of("g", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})}));
    const auto file = (pack / "rooms/shop.tmj").string();
    write_text(file, map.dump());
    const auto outside = temp_root() / "tiles_planted_outside.txt";
    write_text(outside, "mine");
    ASSERT_EQ(run_tool({"room", "import", file}), 0);
    std::error_code error;
    for (const char* name : {"rooms/.shop.json.importing", "rooms/.shop.json.importing.old",
                             "pictures/.shop.png.importing", "pictures/.shop.png.importing.old"}) {
        fs::create_symlink(outside, pack / name, error);
        if (error)
            GTEST_SKIP() << "no links can be made here";
    }
    std::string err;
    ASSERT_EQ(run_tool({"room", "import", file}, nullptr, &err), 0) << err;
    EXPECT_EQ(text_of(outside), "mine");
    // (Nothing of the import's own is left beside them.)
    int hidden = 0;
    for (const char* folder : {"rooms", "pictures"})
        for (const auto& entry : fs::directory_iterator(pack / folder))
            hidden += entry.path().filename().string().starts_with(".") ? 1 : 0;
    EXPECT_EQ(hidden, 4);
}

TEST(room_import_tiles, files_written_together_are_put_back_and_a_copy_that_cannot_be_is_kept) {
    const fs::path dir = temp_root() / "written_together";
    fs::remove_all(dir);
    const auto left = [&] {
        int n = 0;
        for (const auto& entry : fs::directory_iterator(dir))
            n += entry.path().filename().string().starts_with(".") ? 1 : 0;
        return n;
    };
    // (The moves fail from the one numbered here on, or that one alone.)
    int moves = 0, from = 0, until = 0;
    const auto move = [&](const fs::path& a, const fs::path& b, std::error_code& error) {
        ++moves;
        if (moves >= from && moves <= until)
            error = std::make_error_code(std::errc::permission_denied);
        else
            fs::rename(a, b, error);
    };
    const auto write = [&] {
        moves = 0;
        written_together files(move);
        EXPECT_TRUE(files.add(dir / "a", "new a"));
        EXPECT_TRUE(files.add(dir / "b", "new b"));
        return files.put();
    };
    write_text(dir / "a", "old a");
    write_text(dir / "b", "old b");
    from = until = 2;
    auto done = write();
    ASSERT_FALSE(done);
    EXPECT_NE(done.error().message.find("nothing is written"), std::string::npos);
    EXPECT_EQ(text_of(dir / "a"), "old a");
    EXPECT_EQ(text_of(dir / "b"), "old b");
    EXPECT_EQ(left(), 0);
    until = 3;
    done = write();
    ASSERT_FALSE(done);
    EXPECT_EQ(done.error().message.find("nothing is written"), std::string::npos);
    EXPECT_EQ(text_of(dir / "a"), "new a");
    ASSERT_EQ(left(), 1);
    for (const auto& entry : fs::directory_iterator(dir))
        if (const auto name = entry.path().filename().string(); name.starts_with(".")) {
            EXPECT_EQ(text_of(entry.path()), "old a");
            EXPECT_NE(done.error().message.find("could not be put back: it is kept as " +
                                                entry.path().generic_string()),
                      std::string::npos)
                << done.error().message;
            fs::remove(entry.path());
        }
    from = until = 0;
    EXPECT_TRUE(write());
    EXPECT_EQ(text_of(dir / "b"), "new b");
    EXPECT_EQ(left(), 0);
}

TEST(room_import_tiles, a_cell_of_nothing_but_marks_is_no_tile_and_the_check_goes_on) {
    const auto pack = tiles_pack("tiles_marks");
    const auto marks = tiles_of("g", {across, 0, down, 0, corner, 0, 0, 0, 0, 0, 0, 0x10000000u});
    const auto made = import_in(pack, small_map(json::array({marks})));
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_FALSE(made->drawn);
    // (Drawn with no palette known, nothing of it naming one, it is refused and not made without.)
    tile_grid grid;
    grid.across = 1, grid.down = 1, grid.tile_width = 8, grid.tile_height = 8;
    grid.folder = pack / "rooms";
    const auto none = draw_tiles(json::array(), {{"layer 'g'", {across}, {}}}, grid);
    ASSERT_FALSE(none);
    EXPECT_NE(none.error().message.find("no palette is known"), std::string::npos);
    // The check of a pack with no palette behind its menus, a picture there.
    fs::remove(pack / "menus.json");
    write_palette_picture(pack / "pictures/shop.png", 32, 24, spread_palette(),
                          [](int, int) { return 1; });
    write_text(pack / "rooms/shop.json", R"({"format": 1, "space": [32, 24], "backdrop": "shop"})");
    write_text(pack / "rooms/shop.tmj", small_map(json::array({marks})).dump());
    EXPECT_FALSE(check_pack(pack).empty());
}

TEST(room_import_tiles, a_tileset_file_is_read_once_and_a_collection_only_where_a_tile_is_drawn) {
    const auto pack = tiles_pack("tiles_collection");
    write_palette_picture(pack / "rooms/tiles/lamp.png", 8, 8, spread_palette(),
                          [](int, int) { return 44; });
    json set = {{"type", "tileset"},
                {"tilewidth", 8},
                {"tileheight", 8},
                {"tiles", json::array({{{"id", 0}, {"image", "lamp.png"}},
                                       {{"id", 1}, {"image", "missing.png"}}})}};
    write_text(pack / "rooms/tiles/set.tsj", set.dump());
    const json twice = json::array({{{"firstgid", 1}, {"source", "tiles/set.tsj"}},
                                    {{"firstgid", 3}, {"source", "tiles/set.tsj"}}});
    const auto made = import_in(
        pack, small_map(json::array({tiles_of("g", {1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})}), twice));
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(at(*made, 0, 0), 44);
    EXPECT_EQ(at(*made, 8, 0), 44);
    EXPECT_EQ(made->drawn_from.size(), 2u);
    refused_in(pack,
               small_map(json::array({tiles_of("g", {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})}), twice),
               {"tile 1, its picture missing.png: cannot be read"});
    // (The tiles listed are held to a ceiling over all the tilesets; a file named twice counts
    // once.)
    json many = json::array();
    for (int i = 0; i < 40000; ++i)
        many.push_back({{"id", i}, {"image", "lamp.png"}});
    set["tiles"] = many;
    write_text(pack / "rooms/tiles/set.tsj", set.dump());
    write_text(pack / "rooms/tiles/other.tsj", set.dump());
    auto wide = json::array({{{"firstgid", 1}, {"source", "tiles/set.tsj"}},
                             {{"firstgid", 50001}, {"source", "tiles/set.tsj"}}});
    const auto both = tiles_of("g", {1, 50001, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    EXPECT_TRUE(import_in(pack, small_map(json::array({both}), wide)));
    wide[1]["source"] = "tiles/other.tsj";
    refused_in(pack, small_map(json::array({both}), wide), {"to more than 65536"});
    std::string xml = "<tileset tilewidth='8' tileheight='8'>";
    for (int i = 0; i < 70000; ++i)
        xml += "<tile id='1'/>";
    const auto read = tileset_of_xml(xml + "</tileset>");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("lists more than 65536 tiles"), std::string::npos);
    // (Drawn at the size of the grid, a collection's tiles must each be of that size.)
    set["tiles"] =
        json::array({{{"id", 0}, {"image", "lamp.png"}}, {{"id", 1}, {"image", "a.png"}}});
    set["tilerendersize"] = "grid";
    write_text(pack / "rooms/tiles/set.tsj", set.dump());
    EXPECT_TRUE(import_in(
        pack,
        small_map(json::array({tiles_of("g", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})}), twice)));
    refused_in(pack,
               small_map(json::array({tiles_of("g", {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})}), twice),
               {"has its Tile Render Size set to Map Grid Size"});
}

TEST(room_import_tiles, names_of_any_letters_and_endings_in_capitals_are_read) {
    const auto pack = tiles_pack("tiles_names");
    const std::string name = "b\xC3\xB6"
                             "den \xE6\x9C\xA8";
    fs::copy_file(pack / "rooms/tiles/a.png", pack / "rooms/tiles" / path_of_utf8(name + ".PNG"));
    const auto text =
        "<tileset tilewidth='8' tileheight='8'><image source='" + name + ".PNG'/></tileset>";
    std::ofstream(pack / "rooms/tiles" / path_of_utf8(name + ".TSX"), std::ios::binary) << text;
    const auto ground = tiles_of("g", {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    const auto made = import_in(
        pack, small_map(json::array({ground}),
                        json::array({{{"firstgid", 1}, {"source", "tiles/" + name + ".TSX"}}})));
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(at(*made, 4, 4), 11);
    ASSERT_EQ(made->drawn_from.size(), 2u);
    EXPECT_TRUE(utf8_of_path(made->drawn_from[1]).ends_with("tiles/" + name + ".PNG"));
#ifndef _WIN32
    // (A place the system cannot give, as in a folder taken away, is told and does not stop the
    // tool.)
    const auto here = fs::current_path();
    const auto gone = temp_root() / "tiles_gone";
    fs::create_directories(gone);
    fs::current_path(gone);
    fs::remove(gone);
    std::string err;
    const int status = run_tool({"room", "import", "rooms/shop.tmj"}, nullptr, &err);
    fs::current_path(here);
    EXPECT_EQ(status, 1);
    EXPECT_NE(err.find("cannot be reached"), std::string::npos) << err;
#endif
}

TEST(room_import_tiles, two_maps_that_name_one_backdrop_do_not_draw_over_each_other) {
    const auto pack = tiles_pack("tiles_two_maps");
    const auto map =
        small_map(json::array({tiles_of("g", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})}),
                  json::array({sheet_a}), json::array({prop("backdrop", "string", "quay")}));
    write_text(pack / "rooms/shop.tmj", map.dump());
    auto other = map;
    write_text(pack / "rooms/attic.tmj", other.dump());
    std::string err;
    ASSERT_EQ(run_tool({"room", "import", (pack / "rooms/shop.tmj").string()}, nullptr, &err), 0)
        << err;
    const auto first = text_of(pack / "pictures/quay.png");
    // (Whether what it draws is the same or not.)
    for (const int tile : {1, 2}) {
        other["layers"][0]["data"][0] = tile;
        write_text(pack / "rooms/attic.tmj", other.dump());
        EXPECT_EQ(run_tool({"room", "import", (pack / "rooms/attic.tmj").string()}, nullptr, &err),
                  1);
        EXPECT_NE(err.find("which the import drew from another map, shop.tmj: give one of the two"),
                  std::string::npos)
            << err;
        EXPECT_FALSE(fs::exists(pack / "rooms/attic.json"));
    }
    EXPECT_EQ(text_of(pack / "pictures/quay.png"), first);
    EXPECT_EQ(run_tool({"room", "import", (pack / "rooms/shop.tmj").string()}, nullptr, &err), 0)
        << err;
}

TEST(room_import_tiles, a_picture_that_is_a_link_out_of_the_pack_is_refused) {
    const auto pack = tiles_pack("tiles_links");
    const auto outside = temp_root() / "tiles_links_outside.png";
    write_palette_picture(outside, 32, 24, spread_palette(), [](int, int) { return 5; });
    std::error_code error;
    fs::create_symlink(outside, pack / "pictures/wall.png", error);
    if (error)
        GTEST_SKIP() << "no links can be made here";
    fs::create_symlink(outside, pack / "rooms/tiles/out.png", error);
    const auto ground = tiles_of("g", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    const json wall = {{"type", "imagelayer"}, {"name", "wall"}, {"image", "../pictures/wall.png"}};
    refused_in(pack, small_map(json::array({wall, ground})),
               {"layer 'wall': lies outside the pack, or is a link to a file outside it"});
    auto sheet = sheet_a;
    sheet["image"] = "tiles/out.png";
    refused_in(pack, small_map(json::array({ground}), json::array({sheet})),
               {"its picture tiles/out.png: lies outside the pack"});
}

TEST(room_import_check, a_picture_of_rooms_that_no_tileset_names_is_told_as_unused) {
    const auto pack = tiles_pack("tiles_unused");
    write_palette_picture(pack / "rooms/tiles/lamp.png", 8, 8, spread_palette(),
                          [](int, int) { return 4; });
    write_palette_picture(pack / "rooms/tiles/stray.png", 8, 8, spread_palette(),
                          [](int, int) { return 4; });
    write_text(pack / "rooms/tiles/stray.tsx", "<tileset/>");
    write_text(
        pack / "rooms/tiles/set.tsx",
        "<tileset tilewidth='8' tileheight='8'><tile id='0'><image source='lamp.png'/></tile>"
        "</tileset>");
    // (No tile is drawn of the collection: it is the map's all the same.)
    write_text(pack / "rooms/shop.tmj",
               small_map(json::array({tiles_of("g", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})}),
                         json::array({sheet_a, {{"firstgid", 9}, {"source", "tiles/set.tsx"}}}))
                   .dump());
    write_text(temp_root() / "tiles_unused_trace.txt", "pack\tgame.toml\n");
    check_options options;
    options.unused = true;
    options.traces = {temp_root() / "tiles_unused_trace.txt"};
    std::vector<std::string> told;
    for (const auto& p : check_pack(pack, options))
        if (p.what.starts_with("no run read this file") && p.file.starts_with("rooms/"))
            told.push_back(p.file);
    std::ranges::sort(told);
    EXPECT_EQ(told, (std::vector<std::string>{"rooms/tiles/stray.png", "rooms/tiles/stray.tsx"}));
}
