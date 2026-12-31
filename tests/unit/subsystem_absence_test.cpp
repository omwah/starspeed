// Games that leave subsystems out: the manifest says which a game has, the registry leaves the
// others out (their screens are withheld, their dependencies checked, their parts of the saved game
// left out), and each of the four small shapes, and every combination the dependencies allow,
// starts, makes its screens, saves and loads.
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/save_description.h"
#include "games/common/campaign/subsystem.h"
#include "games/dos16/present/original_presentation.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_manifest.h"
#include "games/wide/pack/withheld_screens.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace starspeed;
using nlohmann::json;
namespace sn = starspeed::games::common::subsystem_names;
using games::common::campaign;

const std::vector<std::string> every = {"chart", "travel", "ship",  "fights",
                                        "trade", "mining", "talks", "ending"};

/// A pack made of the tests' fixture pack with the `game.toml` given, mounted in a directory of the
/// test's own.
struct shape_game {
    vfs::vfs files;
    std::filesystem::path dir;
    core::result<games::pack::loaded_pack> loaded = core::fail(core::errc::not_found, "not loaded");
    shape_game(const char* name, const std::string& manifest,
               const std::map<std::string, std::string>& more = {}) {
        namespace fs = std::filesystem;
        dir = starspeed::test_files::temp_root() / name;
        fs::remove_all(dir);
        fs::create_directories(dir / "saves");
        fs::copy(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack", dir / "pack",
                 fs::copy_options::recursive);
        std::ofstream(dir / "pack" / "game.toml", std::ios::trunc) << manifest;
        for (const auto& [path, text] : more) {
            fs::create_directories((dir / "pack" / path).parent_path());
            std::ofstream(dir / "pack" / path, std::ios::trunc) << text;
        }
        auto source = vfs::directory_source::open((dir / "pack").string());
        EXPECT_TRUE(source);
        if (source)
            files.mount("pack", std::move(*source));
        loaded = games::pack::load_pack(files, dir / "saves");
        // (With no modules the campaign's rules are the default ones; its screens are drawn with
        // the original games' presentation, and made by what both sides make, as the program's
        // common module gives them.)
        if (loaded)
            loaded->campaign->use_own_services(games::common::default_rules(
                {}, {}, {}, false, games::present::make_original_presentation(),
                games::make_side_makers()));
    }
    campaign* game() { return loaded ? loaded->campaign.get() : nullptr; }
};

/// A `game.toml` that lists these subsystems.
std::string manifest_with(const std::vector<std::string>& names, const char* id = "shape") {
    std::string list;
    for (const auto& name : names)
        list += (list.empty() ? "\"" : ", \"") + name + "\"";
    return std::string("id = \"") + id + "\"\nname = \"Shape\"\napi = 1\nsubsystems = [" + list +
           "]\n";
}

/// The text of a fixture shape's `game.toml`.
std::string shape_manifest(const char* shape) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/shapes/" + shape +
                     "/game.toml");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// Whether a list of subsystems may be a game's: what needs another has it.
bool allowed(const std::vector<std::string>& names) {
    const auto has = [&](const char* name) {
        return std::ranges::find(names, std::string(name)) != names.end();
    };
    return (!has("fights") || has("ship")) && (!has("mining") || has("trade"));
}

/// What a game does through its shape: starts a game, makes every screen its subsystems own (the
/// others are not made), saves and reads the game back. Returns the saved document.
json walk(shape_game& g, const std::vector<std::string>& names) {
    auto* const game = g.game();
    EXPECT_NE(game, nullptr) << (g.loaded ? "" : g.loaded.error().message);
    if (!game)
        return {};
    // The game has the subsystems it listed, in the program's order, and no others.
    std::vector<std::string> present;
    for (const auto name : game->subsystems().names())
        present.emplace_back(name);
    std::vector<std::string> wanted;
    for (const auto& name : every)
        if (std::ranges::find(names, name) != names.end())
            wanted.push_back(name);
    EXPECT_EQ(present, wanted);
    // Its screens: those of a subsystem it has are listed, the others are not and are not made.
    const auto available = game->available_screen_names();
    for (const auto& screen : campaign::screen_names()) {
        const auto owner = std::string(games::common::owner_of_screen(screen));
        const bool there = owner == "core" || std::ranges::find(names, owner) != names.end();
        EXPECT_EQ(std::ranges::find(available, screen) != available.end(), there) << screen;
        if (!there) {
            EXPECT_NE(game->screen_left_out_by(screen), "") << screen;
            EXPECT_EQ(game->make_named(screen, {}), nullptr) << screen;
        }
    }
    // A new game: with a chart it opens on it; without one the game's flow must say where.
    const bool chart = std::ranges::find(names, std::string("chart")) != names.end();
    auto first = game->begin_new_game(1);
    EXPECT_EQ(first != nullptr, chart);
    if (chart && first) {
        EXPECT_EQ(first->name(), "chart");
    }
    EXPECT_FALSE(game->world().view<games::player_tag>().empty()) << "no game was begun";
    const auto file = g.dir / "saves" / "walk.json";
    const auto saved = game->save_to(file);
    EXPECT_TRUE(saved) << (saved ? "" : saved.error().message);
    std::ifstream in(file);
    const auto doc = json::parse(in);
    const auto hash = game->state_hash();
    const auto again = game->load_from(file);
    EXPECT_TRUE(again) << (again ? "" : again.error().message);
    EXPECT_EQ(game->state_hash(), hash);
    return doc;
}

/// The component names a saved game's entities carry.
std::vector<std::string> components_of(const json& doc) {
    std::vector<std::string> out;
    for (const auto& entity : doc.at("entities"))
        for (const auto& [name, value] : entity.items())
            if (std::ranges::find(out, name) == out.end())
                out.push_back(name);
    return out;
}

} // namespace

TEST(subsystem_absence, a_manifest_lists_the_subsystems_a_game_has) {
    const auto none = games::pack::read_pack_manifest("id = \"x\"\nname = \"x\"\napi = 1\n");
    ASSERT_TRUE(none) << none.error().message;
    EXPECT_FALSE(none->subsystems.has_value()); // (all eight)
    const auto some = games::pack::read_pack_manifest(manifest_with({"chart", "talks"}, "x"));
    ASSERT_TRUE(some) << some.error().message;
    ASSERT_TRUE(some->subsystems.has_value());
    EXPECT_EQ(*some->subsystems, (std::vector<std::string>{"chart", "talks"}));
    const auto empty = games::pack::read_pack_manifest(manifest_with({}, "x"));
    ASSERT_TRUE(empty) << empty.error().message;
    EXPECT_TRUE(empty->subsystems && empty->subsystems->empty());
    // (It is not one of the game's options.)
    EXPECT_EQ(some->options.find("subsystems"), std::string::npos);
}

TEST(subsystem_absence, a_manifest_refuses_what_is_not_a_subsystem_and_what_misses_one_it_needs) {
    const auto refusal = [](const std::string& list) {
        const auto m = games::pack::read_pack_manifest(
            "id = \"x\"\nname = \"x\"\napi = 1\nsubsystems = " + list + "\n");
        return m ? std::string() : m.error().message;
    };
    EXPECT_NE(refusal("\"chart\"").find("list"), std::string::npos);
    EXPECT_NE(refusal("[\"chart\", 3]").find("subsystem"), std::string::npos);
    EXPECT_NE(refusal("[\"harbour\"]").find("'harbour'"),
              std::string::npos); // (the entry is named)
    EXPECT_NE(refusal("[\"chart\", \"chart\"]").find("twice"), std::string::npos);
    const auto fights = refusal("[\"fights\"]");
    EXPECT_NE(fights.find("'fights' needs 'ship'"), std::string::npos) << fights;
    const auto mining = refusal("[\"mining\", \"talks\"]");
    EXPECT_NE(mining.find("'mining' needs 'trade'"), std::string::npos) << mining;
    EXPECT_EQ(refusal("[\"fights\", \"ship\", \"mining\", \"trade\"]"), "");
}

TEST(subsystem_absence, the_registry_leaves_out_what_it_is_told_and_keeps_it_as_an_inert_record) {
    shape_game g("starspeed_absence_registry", manifest_with({"chart", "talks"}));
    ASSERT_NE(g.game(), nullptr) << g.loaded.error().message;
    const auto& parts = g.game()->subsystems();
    EXPECT_EQ(parts.size(), 2u);
    EXPECT_NE(parts.find("chart"), nullptr);
    EXPECT_EQ(parts.find("trade"), nullptr);
    EXPECT_TRUE(parts.is_left_out("trade"));
    EXPECT_FALSE(parts.is_left_out("chart"));
    EXPECT_EQ(parts.left_out_names().size(), 6u);
    EXPECT_EQ(g.game()->subsystem("ship"), nullptr);
    EXPECT_TRUE(g.game()->has_subsystem("talks"));
    EXPECT_FALSE(g.game()->has_subsystem("ship"));
    // What a left out subsystem answers is the neutral answer of its record: no prices, no ship's
    // cockpit shown, no journey.
    EXPECT_TRUE(g.game()->subsystems().get<games::common::trade_subsystem>().prices().empty());
    EXPECT_FALSE(g.game()->subsystems().get<games::common::travel_subsystem>().journey().active);
    EXPECT_TRUE(g.game()
                    ->subsystems()
                    .get<games::common::fights_subsystem>()
                    .cockpit_pages_show()
                    .expired());
    // The needs of the ones that are there are met.
    EXPECT_TRUE(parts.unmet_needs().empty());
}

TEST(subsystem_absence, a_game_that_misses_what_a_subsystem_needs_does_not_start_naming_both) {
    // (The manifest's reader refuses it too; the campaign checks for any game that is started from
    // parts.)
    games::common::subsystem_registry registry;
    games::common::campaign::start from;
    from.build_id = "x";
    from.subsystems = std::vector<std::string>{"fights"};
    vfs::vfs files;
    auto loaded = campaign::load_with(
        files, starspeed::test_files::temp_root() / "starspeed_absence_needs", std::move(from));
    ASSERT_FALSE(loaded);
    EXPECT_NE(loaded.error().message.find("fights"), std::string::npos) << loaded.error().message;
    EXPECT_NE(loaded.error().message.find("ship"), std::string::npos) << loaded.error().message;
}

TEST(subsystem_absence, the_four_shapes_start_make_their_screens_save_and_load) {
    struct shape {
        const char* directory;
        std::vector<std::string> names;
    };
    const std::vector<shape> shapes = {
        {"talks_only", {"talks"}},
        {"chart_travel_talks", {"chart", "travel", "talks"}},
        {"trade_talks_no_ship", {"trade", "talks"}},
        {"ship_fights_no_world", {"ship", "fights"}},
    };
    for (const auto& s : shapes) {
        shape_game g((std::string("starspeed_absence_shape_") + s.directory).c_str(),
                     shape_manifest(s.directory));
        ASSERT_NE(g.game(), nullptr) << s.directory << ": " << g.loaded.error().message;
        const auto doc = walk(g, s.names);
        // What it saves is what it has: a description that lists its subsystems, and no part of one
        // it lacks.
        ASSERT_TRUE(doc.contains("description")) << s.directory;
        EXPECT_EQ(games::common::subsystems_in(doc.at("description")), s.names) << s.directory;
        const auto has = [&](const char* name) {
            return std::ranges::find(s.names, std::string(name)) != s.names.end();
        };
        EXPECT_EQ(doc.contains("prices") && has("trade"), doc.contains("prices")) << s.directory;
        const auto comps = components_of(doc);
        EXPECT_EQ(std::ranges::find(comps, std::string("ship_cargo")) != comps.end(), has("trade"))
            << s.directory;
        EXPECT_EQ(doc.contains("ship"), has("ship") || has("travel")) << s.directory;
        if (doc.contains("ship")) {
            EXPECT_EQ(doc.at("ship").contains("space"), has("travel")) << s.directory;
            EXPECT_EQ(doc.at("ship").contains("raw") || doc.at("ship").contains("declared"),
                      has("ship"))
                << s.directory;
        }
    }
}

TEST(subsystem_absence, every_combination_the_dependencies_allow_starts_plays_saves_and_loads) {
    int tried = 0;
    for (int mask = 0; mask < 256; ++mask) {
        std::vector<std::string> names;
        for (int bit = 0; bit < 8; ++bit)
            if (mask & (1 << bit))
                names.push_back(every[static_cast<std::size_t>(bit)]);
        if (!allowed(names)) {
            // (The ones the dependencies forbid do not start, whatever the manifest's reader says.)
            const auto m = games::pack::read_pack_manifest(manifest_with(names, "x"));
            EXPECT_FALSE(m) << mask;
            continue;
        }
        shape_game g("starspeed_absence_matrix", manifest_with(names));
        ASSERT_NE(g.game(), nullptr) << mask << ": " << g.loaded.error().message;
        const auto doc = walk(g, names);
        if (::testing::Test::HasFailure())
            FAIL() << "the combination " << mask << " failed";
        ++tried;
        (void)doc;
    }
    // (256 lists, less those with fights and no ship, or mining and no trade.)
    EXPECT_EQ(tried, 144);
}

TEST(subsystem_absence,
     a_screen_of_a_part_the_game_leaves_out_is_not_in_the_catalogue_a_front_end_lists) {
    shape_game g("starspeed_absence_catalogue", manifest_with({"chart", "talks"}));
    ASSERT_NE(g.game(), nullptr);
    const auto names = g.game()->available_screen_names();
    EXPECT_NE(std::ranges::find(names, std::string("chart")), names.end());
    EXPECT_EQ(std::ranges::find(names, std::string("trade")), names.end());
    EXPECT_EQ(std::ranges::find(names, std::string("ship_view")), names.end());
    EXPECT_EQ(std::ranges::find(names, std::string("cockpit")), names.end());
    // The reason for a screen not made is told apart from missing content.
    EXPECT_EQ(g.game()->screen_left_out_by("trade"), "trade");
    EXPECT_EQ(g.game()->screen_left_out_by("chart"), "");
    EXPECT_EQ(g.game()->screen_left_out_by("no_such_screen"), "");
}

TEST(subsystem_absence, a_saved_game_of_another_set_of_subsystems_drops_or_begins_what_differs) {
    shape_game g("starspeed_absence_other", manifest_with({"chart", "talks", "trade"}));
    ASSERT_NE(g.game(), nullptr);
    g.game()->begin_new_game(1);
    const auto file = g.dir / "saves" / "with_trade.json";
    ASSERT_TRUE(g.game()->save_to(file));
    {
        std::ifstream in(file);
        const auto doc = json::parse(in);
        const auto comps = components_of(doc);
        EXPECT_NE(std::ranges::find(comps, std::string("ship_cargo")), comps.end());
    }
    // A game with the same files and no trade reads it: the hold is dropped, and saving it again
    // leaves the hold out.
    shape_game other("starspeed_absence_other2", manifest_with({"chart", "talks"}, "shape"));
    ASSERT_NE(other.game(), nullptr);
    const auto copied = other.dir / "saves" / "with_trade.json";
    std::filesystem::copy_file(file, copied);
    const auto loaded = other.game()->load_from(copied);
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto again = other.dir / "saves" / "again.json";
    ASSERT_TRUE(other.game()->save_to(again));
    std::ifstream in(again);
    const auto doc = json::parse(in);
    const auto comps = components_of(doc);
    EXPECT_EQ(std::ranges::find(comps, std::string("ship_cargo")), comps.end());
    EXPECT_EQ(games::common::subsystems_in(doc.at("description")),
              (std::vector<std::string>{"chart", "talks"}));
    // A saved game of a game with all the subsystems (and no other description) is read as well.
    shape_game full("starspeed_absence_full", "id = \"shape\"\nname = \"Shape\"\napi = 1\n");
    ASSERT_NE(full.game(), nullptr);
    full.game()->begin_new_game(1);
    const auto all = full.dir / "saves" / "all.json";
    ASSERT_TRUE(full.game()->save_to(all));
    const auto into = other.dir / "saves" / "all.json";
    std::filesystem::copy_file(all, into);
    EXPECT_TRUE(other.game()->load_from(into));
}

/// How much a hold carries in all.
int carried(const games::trade::holdings& goods) {
    int sum = 0;
    for (const auto n : goods.components)
        sum += n;
    for (const auto n : goods.resources)
        sum += n;
    return sum;
}

TEST(subsystem_absence, a_game_without_trade_has_no_starting_goods_though_its_files_give_some) {
    const std::map<std::string, std::string> files{
        {"rules/items.json",
         R"({"items": [{"id": "coil", "family": "parts", "kind": "fitted"},
                       {"id": "fuel", "family": "parts", "kind": "tank"},
                       {"id": "ice", "family": "goods", "kind": "carried"}]})"},
        {"content/starting_goods.json", R"({"ice": 3})"}};
    shape_game with("starspeed_absence_goods_with", manifest_with({"chart", "trade", "talks"}),
                    files);
    ASSERT_NE(with.game(), nullptr) << with.loaded.error().message;
    EXPECT_GT(
        carried(with.game()->subsystems().get<games::common::trade_subsystem>().starting_goods()),
        0);
    shape_game without("starspeed_absence_goods_without", manifest_with({"chart", "talks"}), files);
    ASSERT_NE(without.game(), nullptr) << without.loaded.error().message;
    auto& trade = without.game()->subsystems().get<games::common::trade_subsystem>();
    EXPECT_EQ(carried(trade.starting_goods()), 0);
    EXPECT_TRUE(trade.prices().empty());
    // A conversation that hands over to the trade page of a game with no trade is refused, as a
    // flow that names the screen is, and says so once.
    games::hooks::talk_result hand;
    hand.handled = true;
    for (const char* name : {"trade", "trade_special:cheap", "ending"}) {
        hand.follow_up = name;
        testing::internal::CaptureStderr();
        EXPECT_EQ(without.game()->follow_up_screen(2, hand), nullptr) << name;
        const auto told = testing::internal::GetCapturedStderr();
        EXPECT_NE(told.find("the game has no "), std::string::npos) << name << ": " << told;
    }
}

namespace {

/// The example flight pack (a ship, a cockpit picture in a palette, the wide world), given the
/// models of a docking movie (`models/title.json`: its ships'), with the subsystems given.
struct flight_game {
    vfs::vfs files;
    core::result<games::pack::loaded_pack> loaded = core::fail(core::errc::not_found, "not loaded");
    flight_game(const char* name, const std::string& subsystems) {
        namespace fs = std::filesystem;
        const auto dir = starspeed::test_files::temp_root() / name;
        fs::remove_all(dir);
        fs::create_directories(dir / "saves");
        fs::copy(std::string(STARSPEED_SOURCE_DIR) + "/packs/examples/small-flight", dir / "pack",
                 fs::copy_options::recursive);
        fs::copy_file(dir / "pack/models/ships.json", dir / "pack/models/title.json");
        std::ifstream in(dir / "pack/game.toml");
        std::string manifest{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        in.close();
        const auto at = manifest.find("\nsubsystems = ");
        EXPECT_NE(at, std::string::npos);
        if (at != std::string::npos)
            manifest.replace(at + 1, manifest.find('\n', at + 1) - at - 1,
                             "subsystems = " + subsystems);
        std::ofstream(dir / "pack/game.toml", std::ios::trunc) << manifest;
        auto source = vfs::directory_source::open((dir / "pack").string());
        EXPECT_TRUE(source);
        if (source)
            files.mount("pack", std::move(*source));
        loaded = games::pack::load_pack(files, dir / "saves");
        // (With no modules the campaign's rules are the default ones; its screens are drawn with
        // the original games' presentation, and made by what both sides make, as the program's
        // common module gives them.)
        if (loaded)
            loaded->campaign->use_own_services(games::common::default_rules(
                {}, {}, {}, false, games::present::make_original_presentation(),
                games::make_side_makers()));
    }
    campaign* game() { return loaded ? loaded->campaign.get() : nullptr; }
};

} // namespace

TEST(subsystem_absence, the_ships_spares_are_counted_without_trade_and_other_items_say_why_not) {
    flight_game g("starspeed_absence_spares", R"(["chart", "travel", "ship", "fights", "talks"])");
    ASSERT_NE(g.game(), nullptr) << g.loaded.error().message;
    std::string why;
    EXPECT_FALSE(g.game()->hold_count_of("cell", &why));
    EXPECT_NE(why.find("no game is being played"), std::string::npos) << why;
    ASSERT_NE(g.game()->begin_new_game(1), nullptr);
    EXPECT_EQ(g.game()->hold_count_of("cell"), std::optional<long long>(1));
    EXPECT_EQ(g.game()->hold_count_of("coil"), std::optional<long long>(0));
    EXPECT_FALSE(g.game()->hold_count_of("no_such_item", &why));
    EXPECT_NE(why.find("no item of that id"), std::string::npos) << why;
    const auto& items = *g.game()->data().items;
    int others = 0;
    for (int i = 0; items.valid(i); ++i)
        if (items.at(i).kind != games::trade::item_kind::fitted) {
            ++others;
            EXPECT_FALSE(g.game()->hold_count_of(items.at(i).id, &why));
            EXPECT_NE(why.find("leaves out \"trade\""), std::string::npos) << why;
        }
    EXPECT_GT(others, 0);
    // They are the ship's still in a saved game.
    const auto file = g.game()->save_path().parent_path() / "spares.json";
    ASSERT_TRUE(g.game()->save_to(file));
    ASSERT_NE(g.game()->begin_new_game(1), nullptr);
    ASSERT_TRUE(g.game()->load_from(file));
    EXPECT_EQ(g.game()->hold_count_of("cell"), std::optional<long long>(1));
}

TEST(subsystem_absence, a_game_without_fights_has_no_docking_whatever_it_gives_for_one) {
    // With the fights, what the pack gives makes the docking movie and the arrival at home by it.
    flight_game with("starspeed_absence_docking_with",
                     R"(["chart", "travel", "ship", "fights", "trade", "talks"])");
    ASSERT_NE(with.game(), nullptr) << with.loaded.error().message;
    ASSERT_NE(with.game()->begin_new_game(1), nullptr);
    EXPECT_NE(with.game()->make_docking(), nullptr);
    EXPECT_NE(with.game()->make_arrival(entt::null), nullptr);
    // Without them (the screen is theirs), the same files make neither: the arrival at home is
    // what an arrival elsewhere is.
    flight_game without("starspeed_absence_docking_without",
                        R"(["chart", "travel", "ship", "trade", "talks"])");
    ASSERT_NE(without.game(), nullptr) << without.loaded.error().message;
    ASSERT_NE(without.game()->begin_new_game(1), nullptr);
    EXPECT_EQ(without.game()->make_docking(), nullptr);
    EXPECT_EQ(without.game()->make_arrival(entt::null), nullptr);
    EXPECT_EQ(without.game()->make_named("docking", {}), nullptr);
}
