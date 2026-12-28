// The docking ports: `rules/ports.json` (reading, refusals, how it is matched against the bodies
// and joined with their records, and its schema), a body's list `ports`, and two ports on one body
// in the wide world.
#include "games/wide/combat/wide_world.h"
#include "games/wide/supply/cinematic_layout_json.h"
#include "games/wide/supply/cockpit_content_json.h"
#include "games/wide/supply/ports_json.h"

#include <cstdint>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

namespace supply = starspeed::games::supply;
namespace wide = starspeed::games::combat::wide;
using starspeed::games::combat::event;
using json = nlohmann::json;

/// A cockpit with one system, `harbour`, whose second body has `keys` besides what it needs.
auto cockpit_with(const std::string& keys) {
    return supply::read_cockpit_content_json(
        R"({"scenery": {"directions": [[0, 1000, 0]], "world": {"body_radius": 5000},
            "models": {"set": "b", "places": {"Harbour": {"model": "m"}}},
            "second": {"place_distance": 50000, "places": {"Harbour": {"model": "ark",
                       "body_radius": 1000, "place": [2600, -1600, 30000])" +
            keys + "}}}}}",
        "content/cockpit.json");
}

const char* const two_ports = R"(, "ports": [{"id": "airlock", "at": [0, -300, 40]},
    {"id": "cradle", "at": [0, 300, 0], "turn": [100, 0, -100], "out": [0, 1, 0]}])";

auto read(const std::string& text) {
    return supply::read_ports_json(text, "rules/ports.json");
}

std::string why_read(const std::string& text) {
    const auto got = read(text);
    return got ? std::string() : got.error().message;
}

std::string why_fit(const std::string& rules, const std::string& body_keys = two_ports) {
    const auto cockpit = cockpit_with(body_keys);
    EXPECT_TRUE(cockpit) << cockpit.error().message;
    const auto layout = supply::read_cinematic_layout(
        R"({"views": [{"id": "bow", "at": [720, 1104, 360]}]})", "layouts/cinematic.json");
    EXPECT_TRUE(layout);
    const auto got = read(rules);
    EXPECT_TRUE(got) << got.error().message;
    const auto fitted = supply::fit_ports(*got, *cockpit, &*layout, "rules/ports.json");
    return fitted ? std::string() : fitted.error().message;
}

} // namespace

TEST(ports, a_file_with_every_key_is_read_as_it_was_given) {
    const auto got = read(R"({"ports": {"harbour.airlock": {"tolerance": 72, "approach": 120,
        "speed": 13, "lined": 2731, "hold": 9, "guide": 2400, "docked": "Docked.", "camera": "bow",
        "capture": "clamp", "settle_frames": 4, "release_speed": 20, "release_frames": 12,
        "board": {"room": "lock", "entry": "hatch"}},
        "harbour.cradle": {}}})");
    ASSERT_TRUE(got) << got.error().message;
    ASSERT_EQ(got->ports.size(), 2u);
    const auto& a = got->ports.at("harbour.airlock");
    EXPECT_EQ(a.tolerance, 72);
    EXPECT_EQ(a.approach, 120);
    EXPECT_EQ(a.speed, 13);
    EXPECT_EQ(a.lined, 2731);
    EXPECT_EQ(a.hold, 9);
    EXPECT_EQ(a.guide, 2400);
    EXPECT_EQ(a.docked, "Docked.");
    EXPECT_EQ(a.camera, "bow");
    EXPECT_EQ(a.clamp, true);
    EXPECT_EQ(a.settle_frames, 4);
    EXPECT_EQ(a.release_speed, 20);
    EXPECT_EQ(a.release_frames, 12);
    EXPECT_EQ(a.board_room, "lock");
    EXPECT_EQ(a.board_entry, "hatch");
    EXPECT_FALSE(got->ports.at("harbour.cradle").tolerance);
    EXPECT_FALSE(got->ports.at("harbour.cradle").docked);
}

TEST(ports, what_is_wrong_with_a_file_is_told_with_its_place) {
    const auto told = [](const std::string& text, const std::string& what) {
        const auto why = why_read(text);
        EXPECT_NE(why.find("rules/ports.json: "), std::string::npos) << text << ": " << why;
        EXPECT_NE(why.find(what), std::string::npos) << text << ": " << why;
    };
    told("{", "not JSON");
    told("[]", "must hold an object");
    told("{}", "'ports' is missing");
    told(R"({"ports": {}, "bumps": 1})", "'bumps' is not known");
    told(R"({"ports": []})", "'ports': Give an object");
    told(R"({"ports": {"a.b": 3}})", "A port must be an object");
    told(R"({"ports": {"a.b": {"capture": "hold"}}})", "'capture': The value \"hold\"");
    told(R"({"ports": {"a.b": {"bump": 1}}})", "'bump' is not known");
    told(R"({"ports": {"a.b": {"speed": "fast"}}})", "Give a whole number from 0 to 255");
    told(R"({"ports": {"a.b": {"hold": 1.5}}})", "'hold': The value 1.5 is not accepted");
    told(R"({"ports": {"a.b": {"docked": 5}}})", "'docked': Give the console line");
    told(R"({"ports": {"a.b": {"docked": ")" + std::string(81, 'x') + R"("}}})", "at most 80");
    told(R"({"ports": {"a.b": {"camera": ""}}})", "'camera': Give the id of a view");
    for (const char* board : {"\"lock\"", "{}", R"({"room": "The lock"})",
                              R"({"room": "a", "at": 1})", R"({"room": "a", "entry": 3})"})
        told(R"({"ports": {"a.b": {"board": )" + std::string(board) + "}}}",
             "'board': Give the room that the board key opens");
}

TEST(ports, the_schema_and_the_reader_agree_on_the_keys_and_their_ranges) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/docs/modding/schemas/ports.schema.json");
    const auto schema = json::parse(std::string(std::istreambuf_iterator<char>(in), {}));
    const auto& keys = schema.at("$defs").at("port").at("properties");
    std::vector<std::string> names;
    for (const auto& [key, part] : keys.items()) {
        names.push_back(key);
        const auto file = [&](const json& value) {
            return json{{"ports", {{"a.b", {{key, value}}}}}}.dump();
        };
        if (part.value("type", "") == "integer") {
            const auto low = part.at("minimum").get<long long>();
            const auto high = part.at("maximum").get<long long>();
            EXPECT_TRUE(read(file(low))) << key;
            EXPECT_TRUE(read(file(high))) << key;
            EXPECT_FALSE(read(file(low - 1))) << key;
            EXPECT_FALSE(read(file(high + 1))) << key;
        } else if (part.contains("enum")) {
            for (const auto& value : part.at("enum"))
                EXPECT_TRUE(read(file(value))) << key;
            EXPECT_FALSE(read(file("other"))) << key;
        } else if (part.value("type", "") == "object") {
            EXPECT_TRUE(read(file({{"room", "a_1"}}))) << key;
            EXPECT_FALSE(read(file({{"room", "1a"}}))) << key;
            EXPECT_FALSE(read(file({{"room", std::string(25, 'a')}}))) << key;
        } else {
            const auto most = part.at("maxLength").get<std::size_t>();
            EXPECT_TRUE(read(file(std::string(most, 'a')))) << key;
            EXPECT_FALSE(read(file(std::string(most + 1, 'a')))) << key;
        }
    }
    EXPECT_EQ(names,
              (std::vector<std::string>{"approach", "board", "camera", "capture", "docked", "guide",
                                        "hold", "lined", "release_frames", "release_speed",
                                        "settle_frames", "speed", "tolerance"}));
}

TEST(ports, a_body_lists_its_ports_or_gives_one_by_dock) {
    const auto got = cockpit_with(two_ports);
    ASSERT_TRUE(got) << got.error().message;
    const auto& ports = got->scenery.second.places.at("harbour").ports;
    ASSERT_EQ(ports.size(), 2u);
    EXPECT_EQ(ports[0].id, "airlock");
    EXPECT_FALSE(ports[0].out);
    EXPECT_EQ(ports[0].tolerance, 20);
    EXPECT_EQ(ports[1].id, "cradle");
    EXPECT_EQ(ports[1].turn, (std::array<int, 3>{100, 0, -100}));
    EXPECT_EQ(ports[1].out, (std::array<int, 3>{0, 1, 0}));
    const auto one = cockpit_with(R"(, "dock": {"at": [1, 2, 3]})");
    ASSERT_TRUE(one) << one.error().message;
    ASSERT_EQ(one->scenery.second.places.at("harbour").ports.size(), 1u);
    EXPECT_EQ(one->scenery.second.places.at("harbour").ports[0].id, "dock");
}

TEST(ports, what_is_wrong_with_a_bodys_ports_is_refused) {
    const auto told = [](const std::string& keys, const std::string& what) {
        const auto got = cockpit_with(keys);
        ASSERT_FALSE(got) << keys;
        EXPECT_NE(got.error().message.find(what), std::string::npos) << got.error().message;
    };
    const std::string one = R"({"id": "a", "at": [0, 0, 0]})";
    told(R"(, "dock": {"at": [0, 0, 0]}, "ports": [)" + one + "]", "both 'dock' and 'ports'");
    told(R"(, "ports": [])", "list of 1 to 8 ports");
    told(R"(, "ports": {})", "list of 1 to 8 ports");
    std::string nine = one;
    for (int k = 1; k < 9; ++k)
        nine += R"(,{"id": "p)" + std::to_string(k) + R"(", "at": [0, 0, 0]})";
    told(R"(, "ports": [)" + nine + "]", "list of 1 to 8 ports");
    told(R"(, "ports": [)" + one + "," + one + "]", "are named \"a\"");
    told(R"(, "ports": [{"at": [0, 0, 0]}])", "has no 'id'");
    told(R"(, "ports": [{"id": "a b", "at": [0, 0, 0]}])", "plain name");
    told(R"(, "ports": [{"id": ")" + std::string(60, 'a') + R"(", "at": [0, 0, 0]}])",
         "longer than 64");
    told(R"(, "ports": [{"id": "a"}])", "has no 'at'");
    told(R"(, "ports": [{"id": "a", "at": [0, 0, 0], "tolerance": 3}])",
         "'tolerance' is not known");
    told(R"(, "ports": [{"id": "a", "at": [0, 0, 0], "out": [0, 0, 0]}])", "no direction");
    told(R"(, "dock": {"at": [0, 0, 0], "out": [0, 0, 0]})", "no direction");
}

TEST(ports, a_dock_too_may_say_which_way_a_ship_let_go_is_pushed) {
    const auto got = cockpit_with(R"(, "dock": {"at": [5, 0, -9], "out": [1, 0, 0]})");
    ASSERT_TRUE(got) << got.error().message;
    const auto& ports = got->scenery.second.places.begin()->second.ports;
    ASSERT_EQ(ports.size(), 1u);
    EXPECT_EQ(ports[0].out, (std::array<int, 3>{1, 0, 0}));
}

TEST(ports, the_names_are_matched_against_the_bodies) {
    EXPECT_EQ(why_fit(R"({"ports": {"Harbour.airlock": {}, "harbour.cradle": {"camera": "bow"}}})"),
              "");
    const auto unknown = why_fit(R"({"ports": {"harbour.dock": {}}})");
    EXPECT_NE(unknown.find("No body has this port"), std::string::npos) << unknown;
    EXPECT_NE(unknown.find("harbour.airlock, harbour.cradle"), std::string::npos) << unknown;
    EXPECT_NE(why_fit(R"({"ports": {"harbour.Airlock": {}}})").find("No body has this port"),
              std::string::npos)
        << "a port's id is as the body gives it";
    EXPECT_NE(why_fit(R"({"ports": {"Harbour.airlock": {}, "harbour.airlock": {}}})")
                  .find("names this port twice"),
              std::string::npos);
}

TEST(ports, approach_under_tolerance_and_a_camera_of_no_view_are_refused) {
    EXPECT_NE(why_fit(R"({"ports": {"harbour.airlock": {"tolerance": 81}}})")
                  .find("'approach', 80, is under its 'tolerance', 81"),
              std::string::npos)
        << "the record's (or the engine's) approach counts";
    EXPECT_NE(why_fit(R"({"ports": {"harbour.dock": {"approach": 30}}})",
                      R"(, "dock": {"at": [0, 0, 0], "tolerance": 31})")
                  .find("is under its"),
              std::string::npos);
    EXPECT_NE(why_fit(R"({"ports": {"harbour.airlock": {"camera": "stern"}}})")
                  .find("which layouts/cinematic.json does not have"),
              std::string::npos);
}

TEST(ports, the_file_goes_over_the_record_and_the_record_over_the_default) {
    const auto cockpit = cockpit_with(R"(, "dock": {"at": [0, 0, 0], "tolerance": 30,
        "approach": 90, "hold": 7, "docked": "Record."})");
    ASSERT_TRUE(cockpit) << cockpit.error().message;
    const auto& record = cockpit->scenery.second.places.at("harbour").ports.at(0);
    const auto rules = read(R"({"ports": {"harbour.dock": {"tolerance": 40, "docked": "File."}}})");
    ASSERT_TRUE(rules);
    const auto joined = supply::joined_port(record, "harbour", &*rules);
    EXPECT_EQ(joined.tolerance, 40);
    EXPECT_EQ(joined.docked, "File.");
    EXPECT_EQ(joined.approach, 90);
    EXPECT_EQ(joined.hold, 7);
    EXPECT_EQ(joined.speed, 2);
    EXPECT_EQ(supply::joined_port(record, "harbour", nullptr).tolerance, 30);
    EXPECT_EQ(supply::joined_port(record, "other", &*rules).tolerance, 30);
}

TEST(ports, two_ports_on_one_body_each_dock_and_are_told_apart) {
    namespace combat = starspeed::games::combat;
    const combat::weapon_stats weapons{std::vector<std::uint8_t>{0x90, 0x01, 100, 0, 0, 0, 0, 0, 2,
                                                                 0, 0, 1, 0, 0, 100, 100, 200, 0}};
    const combat::hit_boxes boxes{combat::hit_boxes::lists{}};
    starspeed::core::msc_lcg rng{1};
    combat::environment env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}};
    env.shape.objects = 64;
    combat::fight_world numbers;
    numbers.world = combat::fight_world::kind::wide;
    numbers.scenery_bodies = 4;
    wide::wide_world w(env, numbers);
    wide::spawn_player(w);
    w.bodies[0].radius = 20;
    wide::scenery_spec spec;
    spec.at = {0, 6000 * 256, 0};
    spec.radius = 100;
    wide::dock_spec port;
    port.tolerance = 20, port.approach = 60, port.hold = 3;
    port.at = {0, -300, 0};
    spec.ports.push_back(port);
    port.at = {0, 300, 0};
    spec.ports.push_back(port);
    const int ark = w.add_scenery(spec);
    ASSERT_GE(ark, 2);
    ASSERT_TRUE(w.dock_place_of(ark, 1));
    EXPECT_EQ(w.dock_place_of(ark, 1)->at.y, (6000 + 300) * 256);
    EXPECT_FALSE(w.dock_place_of(ark, 2));
    const auto at = [&](int y) {
        std::vector<int> docked;
        w.bodies[0].at = {0, y * 256, 0};
        for (int f = 0; f < 10; ++f) {
            w.events.clear();
            starspeed::games::combat::frame_input in;
            w.step(in, nullptr);
            for (const auto& e : w.events)
                if (e.what == event::kind::docked) {
                    EXPECT_EQ(e.value, ark);
                    docked.push_back(e.port);
                }
        }
        return docked;
    };
    EXPECT_EQ(at(6000 - 300), (std::vector<int>{0}));
    EXPECT_TRUE(w.is_docked(ark));
    EXPECT_TRUE(w.is_docked(ark, 0));
    EXPECT_FALSE(w.is_docked(ark, 1));
    EXPECT_EQ(at(6000 + 300), (std::vector<int>{1}));
    EXPECT_FALSE(w.is_docked(ark, 0));
    EXPECT_TRUE(w.is_docked(ark, 1));
    spec.ports.resize(9, port);
    EXPECT_EQ(w.add_scenery(spec), -1) << "at most eight";
}

TEST(ports, a_guide_under_the_tolerance_is_refused_and_one_left_out_is_not) {
    EXPECT_NE(why_fit(R"({"ports": {"harbour.airlock": {"tolerance": 72, "guide": 71}}})")
                  .find("The port's 'guide', 71, is under its 'tolerance', 72"),
              std::string::npos);
    EXPECT_EQ(why_fit(R"({"ports": {"harbour.airlock": {"guide": 2400}}})"), "");
}

TEST(ports, the_hull_blow_is_read_with_its_ranges_and_none_by_default) {
    const auto none = read(R"({"ports": {}})");
    ASSERT_TRUE(none) << none.error().message;
    EXPECT_EQ(none->bump_speed, 0);
    EXPECT_EQ(none->bump_percent, 100);
    const auto given = read(R"({"bump_speed": 26, "bump_percent": 300, "ports": {}})");
    ASSERT_TRUE(given) << given.error().message;
    EXPECT_EQ(given->bump_speed, 26);
    EXPECT_EQ(given->bump_percent, 300);
    EXPECT_NE(why_read(R"({"bump_speed": 256, "ports": {}})").find("from 0 to 255"),
              std::string::npos);
    EXPECT_NE(why_read(R"({"bump_percent": 1001, "ports": {}})").find("from 0 to 1000"),
              std::string::npos);
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/docs/modding/schemas/ports.schema.json");
    const auto schema = json::parse(std::string(std::istreambuf_iterator<char>(in), {}));
    EXPECT_EQ(schema.at("properties").at("bump_speed").at("maximum"), 255);
    EXPECT_EQ(schema.at("properties").at("bump_percent").at("maximum"), 1000);
}
