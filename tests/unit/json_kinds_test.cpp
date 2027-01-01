// The folder classifier's table of the pack's JSON files: held to the schemas, each kind told by a
// small file of its own, and every JSON file of the repo's packs and mods judged as of the kind
// read where it lies (the 2D scenes still in the old `scenes/` folder going to `scenes/2d/`).
#include "games/wide/pack/json_kinds.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace gp = starspeed::games::pack;
using json = nlohmann::json;
using rule = gp::json_verdict::rule;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// The part of a schema a `$ref` names (only `#/$defs/<name>`), or the part itself.
const json& resolved(const json& root, const json& part) {
    if (part.contains("$ref")) {
        const auto ref = part.at("$ref").get<std::string>();
        return root.at("$defs").at(ref.substr(ref.rfind('/') + 1));
    }
    return part;
}

std::set<std::string> set_of(const std::vector<std::string>& v) { return {v.begin(), v.end()}; }

TEST(JsonKinds, EverySchemaHasAKindWhoseKeysAreItsOwn) {
    int compared = 0;
    for (const auto& e : fs::directory_iterator(source / "docs/modding/schemas")) {
        const auto name = e.path().filename().string();
        const auto& others = gp::schemas_of_other_files();
        if (std::ranges::find(others, name) != others.end())
            continue;
        const auto kind = std::ranges::find_if(gp::json_kinds(),
                                               [&](const gp::json_kind& k) { return k.schema == name; });
        ASSERT_NE(kind, gp::json_kinds().end()) << name << " has no kind in json_kinds.cpp";
        const json root = json::parse(text_of(e.path()));
        EXPECT_EQ(kind->list, root.at("type") == "array") << name;
        const json& object = kind->list ? resolved(root, root.at("items")) : root;
        std::vector<std::string> required;
        if (object.contains("required"))
            required = object.at("required").get<std::vector<std::string>>();
        EXPECT_EQ(set_of(kind->required), set_of(required)) << name;
        std::set<std::string> keys, theirs;
        for (const auto& k : kind->keys)
            keys.insert(k.name);
        if (object.contains("properties"))
            for (const auto& [key, part] : object.at("properties").items())
                theirs.insert(key);
        EXPECT_EQ(keys, theirs) << name;
        EXPECT_EQ(kind->open, !object.contains("properties")) << name;
        EXPECT_EQ(kind->notes, object.contains("patternProperties") &&
                                   object.at("patternProperties").contains("^_"))
            << name;
        // (Where the table says what a key holds, the schema says the same.)
        for (const auto& k : kind->keys) {
            if (k.value == gp::json_value::any || !object.at("properties").contains(k.name))
                continue;
            const json& part = resolved(root, object.at("properties").at(k.name));
            const std::string type = part.value("type", "");
            switch (k.value) {
            case gp::json_value::constant:
                EXPECT_EQ(part.value("const", ""), k.constant) << name << " " << k.name;
                break;
            case gp::json_value::objects:
            case gp::json_value::arrays: {
                EXPECT_EQ(type, "array") << name << " " << k.name;
                const json& items = resolved(root, part.at("items"));
                EXPECT_EQ(items.value("type", ""),
                          k.value == gp::json_value::objects ? "object" : "array")
                    << name << " " << k.name;
                break;
            }
            default: {
                static const std::pair<gp::json_value, const char*> names[] = {
                    {gp::json_value::object, "object"},   {gp::json_value::array, "array"},
                    {gp::json_value::string, "string"},   {gp::json_value::integer, "integer"},
                    {gp::json_value::number, "number"},   {gp::json_value::boolean, "boolean"}};
                for (const auto& [v, word] : names) {
                    if (v == k.value) {
                        EXPECT_EQ(type, word) << name << " " << k.name;
                    }
                }
            }
            }
        }
        ++compared;
    }
    EXPECT_GE(compared, 35);
    // (And every kind that names a schema names one that is there.)
    for (const auto& k : gp::json_kinds()) {
        if (!k.schema.empty()) {
            EXPECT_TRUE(fs::exists(source / "docs/modding/schemas" / k.schema)) << k.name;
        }
    }
}

/// The smallest file of a kind that has something telling it: the keys it needs, one of its
/// `one_of`, and a telling key if none of those is one.
json smallest(const gp::json_kind& kind) {
    const auto value_for = [&](const gp::json_kind_key& key) -> json {
        switch (key.value) {
        case gp::json_value::object: return json::object();
        case gp::json_value::array: return json::array();
        case gp::json_value::objects: return json::array({json::object()});
        case gp::json_value::arrays: return json::array({json::array()});
        case gp::json_value::string: return "x";
        case gp::json_value::constant: return key.constant;
        case gp::json_value::boolean: return true;
        default: return 1;
        }
    };
    const auto key_named = [&](const std::string& name) {
        return *std::ranges::find_if(kind.keys,
                                     [&](const gp::json_kind_key& k) { return k.name == name; });
    };
    json o = json::object();
    for (const auto& r : kind.required)
        o[r] = value_for(key_named(r));
    if (!kind.one_of.empty() && std::ranges::none_of(kind.one_of, [&](const std::string& k) {
            return o.contains(k);
        }))
        o[kind.one_of.front()] = value_for(key_named(kind.one_of.front()));
    const bool told = std::ranges::any_of(o.items(), [&](const auto& item) {
        return gp::telling_key(kind, item.key());
    });
    if (!told)
        for (const auto& k : kind.keys)
            if (gp::telling_key(kind, k.name)) {
                o[k.name] = value_for(k);
                break;
            }
    return kind.list ? json::array({o}) : o;
}

TEST(JsonKinds, EachKindIsToldByASmallFileOfItsOwn) {
    for (const auto& kind : gp::json_kinds()) {
        if (kind.open)
            continue;
        const bool by_name_only = kind.name == "sound driver data" || kind.name == "mt32 driver data";
        const auto file = smallest(kind).dump();
        const auto found = gp::kinds_of_content(file);
        std::vector<std::string> strong;
        for (const auto& f : found)
            if (f.strong)
                strong.push_back(f.kind->name);
        if (by_name_only) {
            // (The two sound drivers' files have the same keys: neither is told from the other.)
            EXPECT_TRUE(strong.empty()) << kind.name << ": " << file;
            continue;
        }
        EXPECT_EQ(strong, std::vector<std::string>{kind.name}) << file;
        EXPECT_TRUE(std::ranges::any_of(kind.keys, [&](const gp::json_kind_key& k) {
            return gp::telling_key(kind, k.name);
        }) || !kind.required.empty())
            << kind.name;
    }
}

TEST(JsonKinds, PlacesAreTheReadersPaths) {
    const auto names = [](std::string_view path) {
        std::vector<std::string> out;
        for (const auto* k : gp::kinds_of_place(path))
            out.push_back(k->name);
        return out;
    };
    using v = std::vector<std::string>;
    EXPECT_EQ(names("menus.json"), v{"menus"});
    EXPECT_EQ(names("rules/saving.json"), v{"saving"});
    EXPECT_EQ(names("rules/new_game.json"), v{"new game"});
    EXPECT_EQ(names("layouts/cockpit.json"), v{"cockpit layout"});
    EXPECT_EQ(names("layouts/cockpits/seat.json"), v{"cockpit layout"});
    EXPECT_EQ(names("layouts/controls_test.json"), v{"controls page"});
    EXPECT_EQ(names("layouts/controls/stores.json"), v{"form look"});
    EXPECT_EQ(names("layouts/control_skins/pictures.json"), v{"control skin"});
    EXPECT_EQ(names("sequences/title.json"), v{"sequence"});
    EXPECT_EQ(names("clusters/1.json"), v{"cluster"});
    EXPECT_EQ(names("clusters/12.json"), v{"cluster"});
    EXPECT_TRUE(names("clusters/01.json").empty());
    EXPECT_TRUE(names("clusters/one.json").empty());
    EXPECT_EQ(names("pictures/gauge.cuts.json"), v{"picture cuts"});
    EXPECT_EQ(names("pictures/hud/gauge.cuts.json"), v{"picture cuts"});
    EXPECT_TRUE(names("pictures/gauge.json").empty());
    EXPECT_EQ(names("scenes/2d/orrow.json"),
              (v{"2d scene (flip-book)", "2d scene (terrain)", "2d scene (sprite speaker)"}));
    EXPECT_EQ(names("sprites/warden.json"), v{"sprite"});
    EXPECT_TRUE(names("sprites/more/warden.json").empty());
    EXPECT_EQ(names("scenes/3d/drive_out.json"), v{"3d scene"});
    EXPECT_TRUE(names("scenes/orrow.json").empty());
    EXPECT_TRUE(names("scenes/3d/more/drive_out.json").empty());
    EXPECT_EQ(names("dialog/orrow.json"),
              (v{"conversations", "conversation", "conversation graph"}));
    EXPECT_TRUE(names("layouts/extra.json").empty());
    EXPECT_TRUE(names("rules/scene3d_triggers.json").empty()); // (the triggers are the scripts')

    EXPECT_TRUE(gp::judged_place("game.json"));
    EXPECT_TRUE(gp::judged_place("scenes/orrow.json"));
    EXPECT_TRUE(gp::judged_place("layouts/cockpits/seat.json"));
    EXPECT_TRUE(gp::judged_place("sprites/warden.json"));
    EXPECT_FALSE(gp::judged_place("tools/x.json"));
    EXPECT_FALSE(gp::judged_place("lua/x.json"));
    EXPECT_FALSE(gp::judged_place("layouts/.old/x.json"));
    EXPECT_TRUE(gp::in_old_scenes_folder("scenes/orrow.json"));
    EXPECT_FALSE(gp::in_old_scenes_folder("scenes/2d/orrow.json"));
}

/// The verdict of `text` at `path`, as a rule and the names of its kinds.
gp::json_verdict judged(std::string_view path, const json& doc) {
    return gp::judge_json_file(path, doc.dump());
}

TEST(JsonKinds, TheThreeDSceneIsItsSetFile) {
    // (A format and a body, camera or cockpit: the set file. The first plan's timeline is the
    // script's now, and a file with it is no 3D scene.)
    const json set = {{"format", 1}, {"bodies", json::array({{{"id", "tug"}}})}};
    auto v = judged("scenes/3d/drive_out.json", set);
    EXPECT_EQ(v.found, rule::right);
    v = judged("sequences/drive_out.json", set);
    ASSERT_EQ(v.found, rule::misplaced);
    EXPECT_EQ(v.kinds.front()->name, "3d scene");
    EXPECT_EQ(v.target, "scenes/3d/drive_out.json");
    EXPECT_EQ(gp::verdict_words("sequences/drive_out.json", v),
              "sequences/drive_out.json looks like a 3D scene: move to scenes/3d/drive_out.json");
    for (const char* key : {"cameras", "cockpits"})
        EXPECT_EQ(judged("x/a.json", {{"format", 1}, {key, json::object()}}).found,
                  rule::misplaced)
            << key;
    EXPECT_EQ(judged("scenes/3d/a.json", {{"format", 1}}).found, rule::unlike_place);
    EXPECT_EQ(judged("scenes/3d/a.json", {{"format", 1}, {"timeline", json::array()}}).found,
              rule::unlike_place);
    EXPECT_EQ(judged("scenes/3d/a.json",
                     {{"format", 1}, {"bodies", json::array()}, {"steps", json::array()}})
                  .found,
              rule::unlike_place);
}

TEST(JsonKinds, WhatTellsKindsThatShareAKey) {
    // (species.json and prices.json both hold `species`: a list of entries, or a table.)
    const json species = {{"species", json::array({{{"number", 2}, {"name", "Orrow"}}})}};
    auto v = judged("prices.json", species);
    ASSERT_EQ(v.found, rule::misplaced);
    EXPECT_EQ(v.target, "species.json");
    EXPECT_EQ(gp::verdict_words("prices.json", v),
              "prices.json looks like the species: move to species.json");
    v = judged("rules/prices.json", {{"species", {{"Orrow", json::object()}}}});
    ASSERT_EQ(v.found, rule::misplaced);
    EXPECT_EQ(v.target, "prices.json");
    // (clusters.json and encounters.json, the same way.)
    EXPECT_EQ(judged("encounters.json", {{"clusters", json::array({json::object()})}}).target,
              "clusters.json");
    EXPECT_EQ(judged("clusters.json", {{"clusters", {{"1", json::object()}}}}).target,
              "encounters.json");
    // (A sequence's steps are a list, the chart's an object.)
    EXPECT_EQ(judged("layouts/chart.json", {{"steps", json::array()}}).target,
              "sequences/chart.json");
    EXPECT_EQ(judged("sequences/x.json", {{"steps", json::object()}}).target,
              "layouts/chart.json");
    // (The fights' world in a layout's folder goes to its one place.)
    const json world = json::parse(text_of(source / "games/long_ebb/rules/fight_world.json"));
    v = judged("layouts/world.json", world);
    ASSERT_EQ(v.found, rule::misplaced);
    EXPECT_EQ(v.target, "rules/fight_world.json");
    // (A cockpit layout goes to layouts/cockpits/ under its own name, or to layouts/cockpit.json.
    // `windows` does not tell it: a room has windows too.)
    EXPECT_EQ(judged("rules/seat.json", {{"indicators", json::array()}}).target,
              "layouts/cockpits/seat.json");
    EXPECT_EQ(judged("rules/cockpit.json", {{"indicators", json::array()}}).target,
              "layouts/cockpit.json");
    // (The trading page's buttons alone are the buttons' file: the layout needs much more.)
    EXPECT_EQ(judged("content/buttons.json", {{"extra_buttons", json::array()}}).target,
              "layouts/trade_buttons.json");
}

TEST(JsonKinds, TwoDScenes) {
    const json speaker = {{"kind", "speaker"},   {"picture", "orrow.png"}, {"at", {0, 0}},
                          {"frames", json::array({{0, 0, 1, 1}})}, {"loop", json::array({0})},
                          {"ticks_a_frame", 7}};
    auto v = judged("scenes/orrow.json", speaker);
    ASSERT_EQ(v.found, rule::misplaced);
    EXPECT_TRUE(v.error);
    EXPECT_EQ(v.target, "scenes/2d/orrow.json");
    EXPECT_EQ(gp::verdict_words("scenes/orrow.json", v, "orrow.png"),
              "scenes/orrow.json looks like a 2D scene (flip-book): move to scenes/2d/orrow.json "
              "(with orrow.png)");
    EXPECT_EQ(gp::scene_picture(speaker.dump()), "orrow.png");
    EXPECT_EQ(judged("scenes/2d/orrow.json", speaker).found, rule::right);
    const json terrain = {{"kind", "terrain"}, {"picture", "anvil.png"}, {"at", {0, 0}}};
    v = judged("layouts/anvil.json", terrain);
    ASSERT_EQ(v.found, rule::misplaced);
    EXPECT_EQ(v.kinds.front()->name, "2d scene (terrain)");
    EXPECT_EQ(v.target, "scenes/2d/anvil.json");
    // (A speaker that is a sprite is a 2D scene; a sprite goes to sprites/.)
    const json sprite_speaker = {{"kind", "sprite"}, {"sprite", "warden"}, {"at", {48, 87}}};
    EXPECT_EQ(judged("scenes/2d/warden.json", sprite_speaker).found, rule::right);
    const json sprite = {{"format", 1},
                         {"sheet", "warden.png"},
                         {"frames", json::array({{{"cut", {0, 0, 1, 1}}, {"ticks", 1}}})},
                         {"tags", {{"idle", {{"from", 0}, {"to", 0}}}}}};
    EXPECT_EQ(judged("sprites/warden.json", sprite).found, rule::right);
    v = judged("pictures/warden.json", sprite);
    ASSERT_EQ(v.found, rule::misplaced);
    EXPECT_EQ(v.target, "sprites/warden.json");
    // (A sequence where the 3D scenes are goes to the sequences.)
    v = judged("scenes/3d/title.json", {{"steps", json::array()}});
    EXPECT_EQ(v.target, "sequences/title.json");
    EXPECT_EQ(gp::old_scene_words("scenes/orrow.json", "orrow.png"),
              "scenes/orrow.json: picture scenes are in scenes/2d/ now: move it (and orrow.png) to "
              "scenes/2d/orrow.json; 'starspeed-pack folders --fix <pack>' does it");
}

TEST(JsonKinds, UnclearUnlikeAndUnknown) {
    auto v = judged("layouts/extra.json", {{"space", {320, 200}}});
    ASSERT_EQ(v.found, rule::unclear);
    EXPECT_GE(v.kinds.size(), 2u);
    EXPECT_FALSE(v.error);
    EXPECT_NE(gp::verdict_words("layouts/extra.json", v).find(": not moved; rename it by hand"),
              std::string::npos);
    v = judged("layouts/talk.json", {{"stations", 3}});
    EXPECT_EQ(v.found, rule::unlike_place);
    EXPECT_EQ(gp::verdict_words("layouts/talk.json", v),
              "layouts/talk.json does not look like the talk page's layout; its reader will say why");
    v = judged("content/stations.json", {{"forge", json::object()}});
    EXPECT_EQ(v.found, rule::unknown);
    EXPECT_FALSE(v.error);
    EXPECT_EQ(gp::verdict_words("content/stations.json", v),
              "content/stations.json: no run reads it, and it looks like no file the program knows");
    // (Anything in the old scenes/ folder is an error.)
    EXPECT_TRUE(judged("scenes/stations.json", {{"forge", json::object()}}).error);
    EXPECT_EQ(gp::judge_json_file("menus.json", "{not json").found, rule::not_json);
    // (A cluster in the wrong place whose name is no number cannot be named a place.)
    v = judged("layouts/home.json", {{"systems", json::array()}});
    ASSERT_EQ(v.found, rule::misplaced);
    EXPECT_FALSE(v.target);
    EXPECT_EQ(gp::verdict_words("layouts/home.json", v),
              "layouts/home.json looks like a cluster's systems: move it to clusters/<number>.json "
              "by hand (its name cannot be one there)");
}

TEST(JsonKinds, EveryFileOfTheReposPacksAndModsIsWhereItIsRead) {
    // (Long Ebb's words/screens.json and content/{ships,stations}.json are its tools' and its
    // tests', read by no reader of the program.)
    const std::set<std::string> own = {"games/long_ebb/words/screens.json",
                                       "games/long_ebb/content/ships.json",
                                       "games/long_ebb/content/stations.json"};
    std::vector<fs::path> trees = {"games/long_ebb",
                                   "packs/examples/small-trade",
                                   "packs/examples/small-flight",
                                   "packs/examples/small-rooms",
                                   "packs/examples/small-outpost",
                                   "tests/fixtures/own_data_pack",
                                   "tests/fixtures/pack"};
    for (const auto& e : fs::directory_iterator(source / "mods/examples"))
        if (e.is_directory())
            trees.push_back(fs::relative(e.path(), source));
    int judged_files = 0;
    for (const auto& tree : trees) {
        for (const auto& e : fs::recursive_directory_iterator(source / tree)) {
            if (!e.is_regular_file() || e.path().extension() != ".json")
                continue;
            const auto path = fs::relative(e.path(), source / tree).generic_string();
            if (!gp::judged_place(path))
                continue;
            const auto full = (tree / path).generic_string();
            const auto v = gp::judge_json_file(path, text_of(e.path()));
            ++judged_files;
            if (own.contains(full)) {
                EXPECT_FALSE(v.error) << full;
                EXPECT_TRUE(v.found == rule::unknown || v.found == rule::unlike_place) << full;
            } else {
                EXPECT_EQ(v.found, rule::right) << full << ": " << gp::verdict_words(path, v);
            }
        }
    }
    EXPECT_GT(judged_files, 150);
}

} // namespace
