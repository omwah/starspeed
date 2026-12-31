// The pack tool's word on which chart a pack's layout draws (layouts/chart.json's `mode`, or without one the first the
// game allows): what is said of a mode that can never draw, and of a chart that draws when the layout suggests another.
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using namespace starspeed;

namespace {

const std::string source_dir = STARSPEED_SOURCE_DIR;

std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

namespace {

/// The problems that `starspeed-pack check` finds in a copy of the flying example whose chart
/// layout has been changed by `edit` (its `mode` left out first) and whose chart labels are cut to
/// `labels` (0: as they are), as the lines it prints.
std::vector<std::string> chart_problems(const std::function<void(nlohmann::json&)>& edit,
                                        std::size_t labels = 0, const std::string& star_map = {}) {
    namespace fs = std::filesystem;
    const fs::path to = starspeed::test_files::temp_root() / "starspeed_chart_mode_check";
    fs::remove_all(to);
    fs::copy(source_dir + "/packs/examples/small-flight", to, fs::copy_options::recursive);
    auto layout = nlohmann::json::parse(read_text((to / "layouts/chart.json").string()));
    layout.erase("mode");
    edit(layout);
    std::ofstream(to / "layouts/chart.json") << layout.dump(1);
    // (How the star map looks is said for that map only; `star_map` stands in its file's place.)
    if (layout.value("mode", "") != "space")
        fs::remove(to / "content/star_map.json");
    else if (!star_map.empty())
        std::ofstream(to / "content/star_map.json") << star_map;
    if (labels != 0) {
        auto words = nlohmann::json::parse(read_text((to / "content/screen_words.json").string()));
        auto& list = words["chart"]["labels"];
        list.erase(list.begin() + static_cast<long>(labels), list.end());
        std::ofstream(to / "content/screen_words.json") << words.dump(1);
    }
    std::vector<std::string> lines;
    for (const auto& p : tools::pack::check_pack(to))
        lines.push_back(tools::pack::format(p));
    return lines;
}

bool says(const std::vector<std::string>& lines, const std::string& part) {
    return std::ranges::any_of(lines, [&](const std::string& l) {
        return l.find("layouts/chart.json") != std::string::npos && l.find(part) != std::string::npos;
    });
}

std::string joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& l : lines)
        out += l + "\n";
    return out;
}

} // namespace

TEST(chart_mode_check, the_example_and_each_mode_that_can_draw_have_nothing_said) {
    for (const char* mode : {"", "map", "space", "plain", "cockpit"}) {
        const auto lines = chart_problems([&](nlohmann::json& layout) {
            if (*mode)
                layout["mode"] = mode;
        });
        EXPECT_TRUE(lines.empty()) << "mode '" << mode << "'\n" << joined(lines);
    }
}

TEST(chart_mode_check, a_cockpit_mode_without_four_labels_can_never_draw) {
    const auto lines = chart_problems([](nlohmann::json& layout) { layout["mode"] = "cockpit"; }, 3);
    EXPECT_TRUE(says(lines, "mode: \"cockpit\" can never draw: chart.labels of content/screen_words.json "
                            "has 3 words, and the cockpit's chart needs four"))
        << joined(lines);
}

TEST(chart_mode_check, a_map_mode_whose_picture_is_missing_can_never_draw) {
    const auto lines = chart_problems([](nlohmann::json& layout) {
        layout["mode"] = "map";
        layout["map"]["picture"] = "nowhere";
    });
    EXPECT_TRUE(says(lines, "mode: \"map\" can never draw: there is no picture 'nowhere'"))
        << joined(lines);
}

TEST(chart_mode_check, the_star_map_needs_its_picture_and_does_not_read_the_flat_maps_view) {
    const auto lines = chart_problems([](nlohmann::json& layout) {
        layout["mode"] = "space";
        layout["map"]["picture"] = "nowhere";
        layout["steps"] = {{"spin", 0}};
    });
    EXPECT_TRUE(says(lines, "mode: \"space\" can never draw: there is no picture 'nowhere'"))
        << joined(lines);
    EXPECT_TRUE(says(lines, "steps: ")) << joined(lines);
    EXPECT_TRUE(says(lines, "does not read this key")) << joined(lines);
}

TEST(chart_mode_check, a_plain_mode_for_a_big_space_without_a_plain_key_is_said_to_take_the_originals_places) {
    const auto lines = chart_problems([](nlohmann::json& layout) {
        layout["mode"] = "plain";
        layout.erase("plain");
    });
    EXPECT_TRUE(says(lines, "mode: \"plain\" draws the list, and the layout has no 'plain'"))
        << joined(lines);
}

TEST(chart_mode_check, without_a_mode_a_plain_key_the_cockpits_chart_never_draws_is_said) {
    const auto without_map = [](nlohmann::json& layout) { layout.erase("map"); };
    const auto lines = chart_problems(without_map);
    EXPECT_TRUE(says(lines, "plain: is never drawn: the cockpit's chart draws (the game has a cockpit and 5 "
                            "chart.labels); give \"mode\": \"plain\" for the list"))
        << joined(lines);
    // Said no more with the mode given, or where the list draws, or where a map draws (it writes the list's
    // title and help).
    const auto given = chart_problems([](nlohmann::json& layout) {
        layout.erase("map");
        layout["mode"] = "plain";
    });
    EXPECT_FALSE(says(given, "is never drawn")) << joined(given);
    const auto short_of_labels = chart_problems(without_map, 3);
    EXPECT_FALSE(says(short_of_labels, "is never drawn")) << joined(short_of_labels);
    const auto map = chart_problems([](nlohmann::json&) {});
    EXPECT_FALSE(says(map, "is never drawn")) << joined(map);
}

TEST(chart_mode_check, without_a_mode_a_map_whose_picture_is_missing_is_said_to_fall_back) {
    const auto lines = chart_problems(
        [](nlohmann::json& layout) { layout["map"]["picture"] = "nowhere"; });
    EXPECT_TRUE(says(lines, "map: cannot be drawn: there is no picture 'nowhere' (pictures/nowhere.png); "
                            "the cockpit's chart draws instead"))
        << joined(lines);
}

TEST(chart_mode_check, without_a_mode_a_cockpit_place_the_list_ignores_is_said) {
    const auto lines = chart_problems(
        [](nlohmann::json& layout) {
            layout.erase("map");
            layout["cockpit"] = nlohmann::json::parse(R"({"x": 0, "y": 0})");
        },
        3);
    EXPECT_TRUE(says(lines, "cockpit: places the cockpit's picture, and the cockpit's chart cannot draw"))
        << joined(lines);
}

TEST(chart_mode_check, what_the_star_maps_look_names_is_the_packs) {
    const auto lines = chart_problems([](nlohmann::json& layout) { layout["mode"] = "space"; }, 0,
                                      R"({"lines": {"list": [{"from": "Haven", "to": "gaunt"},
        {"from": "gaunt", "to": "haven"}, {"from": "haven", "to": "slag"}]},
        "names": {"colour": [255, 0, 255]}, "course": {"colour": [255, 0, 255]},
        "systems": {"margin": {"size": 9}, "Skerry": {"picture": "suns/none"}}})");
    const auto told = [&](const std::string& part) {
        return std::ranges::any_of(lines, [&](const std::string& l) {
            return l.find("content/star_map.json") != std::string::npos &&
                   l.find(part) != std::string::npos;
        });
    };
    EXPECT_TRUE(told("systems.margin: The pack has no system called 'margin'. Its systems are: "
                     "ashgate, gaunt, haven, skerry."))
        << joined(lines);
    EXPECT_TRUE(told("lines.list[2].to: The pack has no system called 'slag'."));
    EXPECT_TRUE(told("lines.list[1]: The line between 'gaunt' and 'haven' is given already, by "
                     "lines.list[0]."));
    EXPECT_TRUE(told("systems.skerry.picture: The pack has no picture pictures/suns/none.png."));
    EXPECT_FALSE(told("names.colour")) << "a pack in true colour draws it as it is";
    EXPECT_FALSE(told("course.colour"));
    EXPECT_EQ(lines.size(), 4u) << joined(lines);
}

TEST(chart_mode_check, a_room_that_leaves_no_map_and_a_colour_of_the_lights_are_said) {
    const auto lines =
        chart_problems([](nlohmann::json& layout) { layout["mode"] = "space"; }, 0,
                       R"({"turn": {"room": {"sides": 900, "above": 36, "below": 20}}})");
    ASSERT_EQ(lines.size(), 1u) << joined(lines);
    EXPECT_NE(lines[0].find("turn.room: The room left free at the edges leaves too little of the "
                            "view for the map: 0 units across and "),
              std::string::npos)
        << lines[0];
    EXPECT_NE(lines[0].find("Leave at least a quarter of the view each way"), std::string::npos);

    // (A pack that is not in true colour draws the lights in palette entries.)
    namespace fs = std::filesystem;
    const fs::path to = starspeed::test_files::temp_root() / "starspeed_star_map_dust_check";
    fs::remove_all(to);
    fs::copy(source_dir + "/packs/examples/small-flight", to, fs::copy_options::recursive);
    auto manifest = read_text((to / "game.toml").string());
    const std::string true_colour = "truecolour = true";
    ASSERT_NE(manifest.find(true_colour), std::string::npos);
    manifest.replace(manifest.find(true_colour), true_colour.size(), "truecolour = false");
    std::ofstream(to / "game.toml") << manifest;
    std::ofstream(to / "content/star_map.json")
        << R"({"dust": {"colour": [255, 0, 255]}, "names": {"colour": [255, 0, 255]}})";
    std::vector<std::string> flat;
    for (const auto& p : tools::pack::check_pack(to))
        flat.push_back(tools::pack::format(p));
    EXPECT_NE(joined(flat).find("dust.colour: The colour [255, 0, 255] is drawn as ["),
              std::string::npos)
        << joined(flat);
    EXPECT_NE(joined(flat).find("names.colour: The colour [255, 0, 255] is drawn as ["),
              std::string::npos)
        << joined(flat);
}

TEST(chart_mode_check, a_look_without_the_map_it_is_for_is_said) {
    namespace fs = std::filesystem;
    const fs::path to = starspeed::test_files::temp_root() / "starspeed_star_map_look_check";
    fs::remove_all(to);
    fs::copy(source_dir + "/packs/examples/small-flight", to, fs::copy_options::recursive);
    auto layout = nlohmann::json::parse(read_text((to / "layouts/chart.json").string()));
    layout["mode"] = "map";
    std::ofstream(to / "layouts/chart.json") << layout.dump(1);
    std::vector<std::string> lines;
    for (const auto& p : tools::pack::check_pack(to))
        lines.push_back(tools::pack::format(p));
    EXPECT_EQ(lines.size(), 1u) << joined(lines);
    EXPECT_NE(joined(lines).find("The file is not used"), std::string::npos) << joined(lines);
}

TEST(chart_mode_check, a_colour_a_picture_leaves_unused_and_a_net_of_near_lines_are_said) {
    const auto mode = [](nlohmann::json& layout) { layout["mode"] = "space"; };
    const auto lines = chart_problems(mode, 0,
                                      R"({"dots": {"picture": "suns/ashgate"}, "systems": {
        "haven": {"colour": [200, 100, 50]}, "gaunt": {"colour": [200, 100, 50], "shape": "ball"}},
        "lines": {"which": "near"}})");
    EXPECT_EQ(lines.size(), 1u) << joined(lines);
    EXPECT_NE(joined(lines).find("systems.haven.colour: The colour is not used, because the system "
                                 "is drawn as the picture 'suns/ashgate' that 'dots' gives all "
                                 "systems."),
              std::string::npos)
        << joined(lines);

    namespace fs = std::filesystem;
    const fs::path to = starspeed::test_files::temp_root() / "starspeed_star_map_near_check";
    fs::remove_all(to);
    fs::copy(source_dir + "/packs/examples/small-flight", to, fs::copy_options::recursive);
    auto cluster = nlohmann::json::parse(read_text((to / "clusters/1.json").string()));
    for (int i = 0; i < 30; ++i)
        cluster["systems"].push_back(
            {{"name", "Rock " + std::to_string(i)}, {"position", {60 + i % 6, 120 + i / 6, 20}}});
    std::ofstream(to / "clusters/1.json") << cluster.dump(1);
    std::ofstream(to / "content/star_map.json") << R"({"lines": {"which": "near"}})";
    std::vector<std::string> net;
    for (const auto& p : tools::pack::check_pack(to))
        net.push_back(tools::pack::format(p));
    EXPECT_NE(joined(net).find("lines.which: \"near\" draws "), std::string::npos) << joined(net);
    EXPECT_NE(joined(net).find(" lines in clusters/1.json, which hide the systems"),
              std::string::npos);
}
