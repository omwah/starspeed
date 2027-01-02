// starspeed-studio's commands for star systems, prices, peoples, journeys and single values of a
// pack's data files: only the value changes in a hand-written file, an undo gives the file back
// byte for byte, the game's readers judge each change, and what it does to saved games is said.
#include "core/sha256.h"
#include "games/common/campaign/game_data_files.h"
#include "studio/core/commands.h"
#include "studio/core/data_edit.h"
#include "studio/core/data_fields.h"
#include "studio/core/held_game.h"
#include "studio/core/hold_slots.h"
#include "studio/core/json_edit.h"
#include "studio/core/pack_lists.h"
#include "studio/core/project.h"
#include "studio/core/trade_page.h"
#include "studio/core/value_units.h"
#include "temp_root.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

std::string slurp(const fs::path& path) {
    return starspeed::test_files::read_whole(path);
}

void spill(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

studio::studio_session opened(const std::string& name, const std::string& pack = "games/long_ebb") {
    const fs::path work = starspeed::test_files::temp_root() / name;
    fs::remove_all(work);
    fs::create_directories(work);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / pack, work / "pack", fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), STARSPEED_LAUNCHER, "test"};
}

constexpr const char* small_flight = "packs/examples/small-flight";

json run(studio::studio_session& on, const std::string& command,
         const json& args = json::object()) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_TRUE(done) << command << ": " << done.error().message;
    return done ? *done : json();
}

std::string refused(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_FALSE(done) << command << " was not refused";
    return done ? std::string() : done.error().message;
}

bool has(const std::string& text, const std::string& words) {
    return text.find(words) != std::string::npos;
}

/// Whether the answer says a sentence with these words.
testing::AssertionResult says(const json& answer, const std::string& words) {
    if (answer.contains("says"))
        for (const auto& one : answer["says"])
            if (has(one.get<std::string>(), words))
                return testing::AssertionSuccess();
    return testing::AssertionFailure() << "not said: " << words << "\n" << answer.dump(1);
}

/// The lines of `now` that `was` does not have at the same place, counted.
int lines_changed(const std::string& was, const std::string& now) {
    const auto lines = [](const std::string& text) {
        std::vector<std::string> out(1);
        for (const char c : text)
            if (c == '\n')
                out.emplace_back();
            else
                out.back() += c;
        return out;
    };
    const auto a = lines(was), b = lines(now);
    int count = static_cast<int>(a.size() > b.size() ? a.size() - b.size() : b.size() - a.size());
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        count += a[i] != b[i] ? 1 : 0;
    return count;
}

std::string checksum_of(const std::string& text) {
    return starspeed::core::sha256_hex(
        std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

/// The files that an answer changed, but for the pack's ledgers.
json changed_data(const json& answer) {
    json out = json::array();
    for (const auto& file : answer["changed"])
        if (!studio::is_ledger(file.get<std::string>()))
            out.push_back(file);
    return out;
}

/// The pack's ledgers, by their paths.
std::map<std::string, std::string> ledgers_of(const studio::project& pack) {
    std::map<std::string, std::string> out;
    for (const auto& file : pack.files())
        if (studio::is_ledger(file))
            out[file] = slurp(pack.dir() / file);
    return out;
}

/// Expects the checksum that any ledger has of one of `files` to be that of the file.
void expect_true_ledgers(const studio::project& pack, const std::vector<std::string>& files) {
    for (const auto& [ledger, text] : ledgers_of(pack))
        for (const auto& file : files)
            if (const auto listed = studio::checksum_in(text, file)) {
                EXPECT_EQ(*listed, checksum_of(slurp(pack.dir() / file))) << ledger << ": " << file;
            }
}

/// Runs a change, saves it, says how many lines of `files` it changed in all, undoes it and expects
/// every byte of the files back.
int there_and_back(studio::studio_session& on, const std::string& command, const json& args,
                   const std::vector<std::string>& files) {
    std::map<std::string, std::string> before;
    for (const auto& file : files)
        before[file] = slurp(on.pack.dir() / file);
    const auto ledgers = ledgers_of(on.pack);
    const json answer = run(on, command, args);
    EXPECT_EQ(changed_data(answer).size(), files.size()) << answer.dump();
    run(on, "save");
    expect_true_ledgers(on.pack, files);
    int changed = 0;
    for (const auto& [file, text] : before) {
        const auto now = slurp(on.pack.dir() / file);
        EXPECT_NE(now, text) << file;
        changed += lines_changed(text, now);
    }
    run(on, "undo");
    for (const auto& [file, text] : before)
        EXPECT_EQ(slurp(on.pack.dir() / file), text) << file << " after the undo";
    EXPECT_EQ(ledgers_of(on.pack), ledgers);
    return changed;
}

json entry_of(const json& list, const char* key, const std::string& name) {
    for (const auto& one : list)
        if (one.at(key) == name)
            return one;
    ADD_FAILURE() << "no " << name << " in " << list.dump();
    return {};
}

} // namespace

TEST(StudioData, AChangeSavedAndUndoneGivesEveryByteBack) {
    auto on = opened("starspeed_studio_data_bytes");
    const std::string cluster = "clusters/1.json";
    EXPECT_EQ(there_and_back(on, "system.set",
                             {{"system", "Margin"}, {"values", {{"position", {90, 70, 10}}}}},
                             {cluster}),
              1);
    EXPECT_EQ(there_and_back(on, "system.set",
                             {{"system", "margin"},
                              {"values",
                               {{"holder", "sesh"},
                                {"kind", "home"},
                                {"drowns_on", 28},
                                {"surveyed", true},
                                {"taken", true}}}},
                             {cluster}),
              1);
    EXPECT_EQ(there_and_back(on, "system.set_deposits",
                             {{"system", "Harbour"}, {"deposits", {"ice", "ice"}}}, {cluster}),
              1);
    EXPECT_EQ(there_and_back(on, "system.set_words",
                             {{"system", "Slag"}, {"text", "Orrow ore ground."}},
                             {"content/screen_words.json", "words/screens.json"}),
              2);
    EXPECT_EQ(there_and_back(on, "price.set",
                             {{"people", "vellid"}, {"item", "fuel"}, {"sells", 2}},
                             {"prices.json"}),
              1);
    there_and_back(on, "price.set",
                   {{"people", "orrow"}, {"item", "fuel"}, {"sells", nullptr}, {"buys", 1}},
                   {"prices.json"});
    there_and_back(on, "price.set", {{"table", "orrow_weld"}, {"item", "keel_weld"}, {"sells", 8}},
                   {"talk_prices.json"});
    there_and_back(on, "price.adjust",
                   {{"system", "margin"}, {"item", "ballast_ice"}, {"buys", 1}, {"sells", nullptr}},
                   {"prices.json"});
    EXPECT_EQ(there_and_back(on, "people.set",
                             {{"people", "orrow"}, {"values", {{"standing", 12}}}},
                             {"species.json"}),
              1);
    there_and_back(on, "people.set", {{"people", "sesh"}, {"values", {{"attacks", "always"}}}},
                   {"species.json"});
    EXPECT_EQ(
        there_and_back(on, "journey.set", {{"values", {{"meet_one_in", 5}}}}, {"encounters.json"}),
        1);
    EXPECT_EQ(there_and_back(on, "data.set",
                             {{"file", "rules/fight.json"}, {"at", "gun_speed"}, {"value", 900}},
                             {"rules/fight.json"}),
              1);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioData, AnExamplePackOfTheOldFormIsChangedTheSameWay) {
    auto on = opened("starspeed_studio_data_small", small_flight);
    const json list = run(on, "system.list")["systems"];
    ASSERT_EQ(list.size(), 4u);
    EXPECT_EQ(list[2]["system"], "Ashgate");
    EXPECT_EQ(there_and_back(on, "system.set",
                             {{"system", "Gaunt"}, {"values", {{"position", {150, 60, 10}}}}},
                             {"clusters/1.json"}),
              1);
    there_and_back(on, "system.set_deposits", {{"system", "Skerry"}, {"deposits", {0, nullptr, 3}}},
                   {"clusters/1.json"});
    there_and_back(on, "system.set_words", {{"system", "Gaunt"}, {"text", "Cold and empty."}},
                   {"content/screen_words.json"});
    there_and_back(on, "price.set", {{"people", "raiders"}, {"item", "scrap"}, {"buys", 2}},
                   {"prices.json"});
    there_and_back(on, "price.adjust", {{"system", "Ashgate"}, {"item", "scrap"}, {"buys", "+2"}},
                   {"prices.json"});
    there_and_back(on, "people.set", {{"people", "raiders"}, {"values", {{"attacks", "never"}}}},
                   {"species.json"});
    there_and_back(on, "journey.set", {{"values", {{"meet_percent", 50}}}}, {"encounters.json"});
    EXPECT_TRUE(
        says(run(on, "price.set",
                 {{"people", "wardens"}, {"item", "fuel"}, {"sells", 3}, {"preview", true}}),
             "The checksum of prices.json in ASSETS.toml was brought up to date."));
    // A checksum that is wrong already is told of, and left.
    spill(on.pack.dir() / "prices.json", slurp(on.pack.dir() / "prices.json") + "\n");
    const json left = run(on, "price.set", {{"people", "wardens"}, {"item", "fuel"}, {"sells", 3}});
    EXPECT_TRUE(says(left, "ASSETS.toml has a checksum of prices.json that was wrong before"));
    EXPECT_EQ(left["changed"], json::array({"prices.json"}));
    run(on, "undo");
    const auto why =
        refused(on, "system.set_deposits", {{"system", "Skerry"}, {"deposits", {"ice"}}});
    EXPECT_TRUE(has(why, "a kind is a number from 0 to 4")) << why;
}

TEST(StudioData, ASystemIsShownWholeAndItsJourneysAreTold) {
    auto on = opened("starspeed_studio_data_show");
    const json shown = run(on, "system.show", {{"system", "MARGIN"}});
    EXPECT_EQ(shown["system"], "Margin");
    const auto& values = shown["values"];
    EXPECT_EQ(values["position"]["value"], json({95, 70, 51}));
    EXPECT_EQ(values["position"]["file"], "clusters/1.json");
    EXPECT_EQ(values["position"]["change_with"], "system.set");
    EXPECT_EQ(values["holder"]["value"], "vellid");
    EXPECT_EQ(values["drowns_on"]["value"], 30);
    EXPECT_EQ(values["drowns_on"]["most"], 60);
    EXPECT_EQ(values["deposits"]["kinds"], json({"ice"}));
    EXPECT_EQ(values["words"]["also_in"], "words/screens.json");
    EXPECT_EQ(values["name"]["change_with"], "system.rename");
    EXPECT_EQ(entry_of(shown["journeys"], "to", "Harbour")["legs"], 1);
    EXPECT_EQ(entry_of(shown["journeys"], "to", "Shepherd")["legs"], 3);
    // (Moved away from Harbour, the way there is longer, and a preview changes nothing.)
    const json far{
        {"system", "Margin"}, {"values", {{"position", {60, 70, 51}}}}, {"preview", true}};
    const json told = run(on, "system.set", far);
    EXPECT_TRUE(says(told, "Harbour to Margin: 1 leg, now 2."));
    EXPECT_TRUE(says(told, "Games already begun keep Margin as it was."));
    ASSERT_EQ(told["changes"].size(), 1u);
    EXPECT_EQ(told["changes"][0]["was"], 95);
    EXPECT_EQ(told["changes"][0]["now"], 60);
    EXPECT_FALSE(on.pack.unsaved());
    // The tools that read the file are named, and a number the words still have.
    const json day = run(on, "system.set", {{"system", "Margin"}, {"values", {{"drowns_on", 28}}}});
    EXPECT_TRUE(says(day, "still has the number 30"));
    const auto& again = day["run_again"];
    EXPECT_NE(std::ranges::find(again, json("python3 tools/log_words.py")), again.end())
        << again.dump();
}

TEST(StudioData, WhatASystemCannotHaveIsRefusedInPlainWords) {
    auto on = opened("starspeed_studio_data_refused");
    const auto set = [&](const json& values) {
        return refused(on, "system.set", {{"system", "Margin"}, {"values", values}});
    };
    EXPECT_TRUE(
        has(refused(on, "system.show", {{"system", "Nowhere"}}), "Its systems are: Harbour"));
    EXPECT_TRUE(has(set({{"position", {1, 2}}}), "three whole numbers"));
    EXPECT_TRUE(has(set({{"holder", "gulls"}}), "Its peoples are: vellid"));
    EXPECT_TRUE(has(set({{"kind", "city"}}), "home, colony or empty"));
    EXPECT_TRUE(has(set({{"drowns_on", 61}}), "from 0 to 60"));
    EXPECT_TRUE(has(set({{"name", "Rim"}}), "system.rename system=Margin"));
    EXPECT_TRUE(has(set({{"mood", 1}}), "no value named mood"));
    EXPECT_TRUE(
        has(refused(on, "system.set_deposits", {{"system", "Margin"}, {"deposits", {"gold"}}}),
            "This pack's kinds are: ice"));
    EXPECT_TRUE(has(
        refused(on, "system.set_deposits",
                {{"system", "Margin"}, {"deposits", {"ice", "ice", "ice", "ice", "ice", "ice"}}}),
        "at most 5 deposits"));
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioData, PricesOfAPeopleAndOfASystem) {
    auto on = opened("starspeed_studio_data_prices");
    const json set =
        run(on, "price.set", {{"people", "Vellid"}, {"item", "ballast_ice"}, {"buys", 6}});
    EXPECT_TRUE(says(set, "These prices hold at every system of the Vellid: Margin, Lectern."));
    EXPECT_TRUE(says(set, "except a game in which a conversation has changed the prices of the "
                          "Vellid"));
    const json adjusted =
        run(on, "price.adjust", {{"system", "margin"}, {"item", "ballast_ice"}, {"buys", 1}});
    EXPECT_TRUE(says(adjusted, "At Margin the Vellid now pay 7 for ballast_ice. Elsewhere they pay "
                               "6."));
    const json here = run(on, "price.show", {{"system", "Margin"}});
    const json ice = entry_of(here["prices"], "item", "ballast_ice")["buys"];
    EXPECT_EQ(ice["people"], 6);
    EXPECT_EQ(ice["change"], 1);
    EXPECT_EQ(ice["here"], 7);
    const json there = run(on, "price.show", {{"system", "Lectern"}});
    EXPECT_EQ(entry_of(there["prices"], "item", "ballast_ice")["buys"]["here"], 6);
    // A price of the system's own takes the place of the change.
    run(on, "price.adjust",
        {{"system", "Margin"}, {"item", "ballast_ice"}, {"buys", 0}, {"outright", true}});
    const json none = run(on, "price.show", {{"system", "Margin"}});
    EXPECT_TRUE(entry_of(none["prices"], "item", "ballast_ice")["buys"]["here"].is_null());
    // A change that does nothing, one that is held to a price, and a gain by trade are told.
    EXPECT_TRUE(
        says(run(on, "price.adjust", {{"system", "Margin"}, {"item", "maul"}, {"sells", 1}}),
             "The change does nothing, because the Vellid do not sell maul."));
    EXPECT_TRUE(
        says(run(on, "price.adjust", {{"system", "Margin"}, {"item", "fuel"}, {"sells", -5}}),
             "The price is held to 1"));
    EXPECT_TRUE(
        says(run(on, "price.set", {{"people", "sesh"}, {"item", "keel_weld"}, {"buys", 20}}),
             "One keel_weld bought at Anvil for 16 now sells at Shepherd for 20, a gain of "
             "4."));
    EXPECT_TRUE(has(refused(on, "price.set", {{"people", "sesh"}, {"item", "gold"}, {"buys", 2}}),
                    "Its items are: "));
    EXPECT_TRUE(has(refused(on, "price.set", {{"people", "sesh"}, {"item", "fuel"}, {"buys", 128}}),
                    "from 0 to 127"));
    // Taken away, nothing of the changes stays in the file.
    for (const char* item : {"ballast_ice", "maul", "fuel"})
        run(on, "price.adjust",
            {{"system", "Margin"}, {"item", item}, {"buys", nullptr}, {"sells", nullptr}});
    run(on, "price.adjust",
        {{"system", "Margin"}, {"item", "ballast_ice"}, {"buys", nullptr}, {"outright", true}});
    EXPECT_FALSE(json::parse(*on.pack.read("prices.json")->operator->()).contains("systems"));
}

TEST(StudioData, APeoplesPriceIsWhatTheGameReads) {
    auto on = opened("starspeed_studio_data_game");
    run(on, "price.set", {{"people", "vellid"}, {"item", "fuel"}, {"sells", 9}});
    run(on, "save");
    const auto game = studio::read_held_game(on.pack);
    ASSERT_TRUE(game) << game.error().message;
    const auto fuel = static_cast<std::size_t>(game->data().items->find("fuel"));
    EXPECT_EQ(game->data().prices.at("vellid").sells.at(fuel), 9);
}

TEST(StudioData, PeoplesAndJourneys) {
    auto on = opened("starspeed_studio_data_people");
    const json orrow = run(on, "people.show", {{"people", "orrow"}});
    EXPECT_EQ(orrow["attacks"]["1"], "where standing is at least 14");
    EXPECT_EQ(orrow["starting"]["standing"]["value"], 16);
    EXPECT_EQ(orrow["holds"], json({"Anvil", "Slag"}));
    EXPECT_EQ(run(on, "people.show", {{"people", "sesh"}})["attacks"]["1"],
              "where standing is at least 6, 1 times in 2");
    EXPECT_TRUE(says(run(on, "people.set", {{"people", "orrow"}, {"values", {{"standing", 10}}}}),
                     "The change reaches new games only."));
    EXPECT_TRUE(
        says(run(on, "people.set",
                 {{"people", "orrow"},
                  {"values", {{"attacks", {{"what", "chance"}, {"chance", {{"percent", 30}}}}}}}}),
             "The Orrow attack 30 times in a hundred."));
    EXPECT_TRUE(
        has(refused(on, "people.set", {{"people", "orrow"}, {"values", {{"standing", 25}}}}),
            "from 0 to 24"));
    EXPECT_TRUE(has(refused(on, "people.set",
                            {{"people", "orrow"}, {"values", {{"attacks", {{"what", "maybe"}}}}}}),
                    "the game would not read it"));
    const json journeys = run(on, "journey.show")["clusters"][0];
    EXPECT_EQ(journeys["meet_one_in"], 3);
    EXPECT_EQ(journeys["met_in_picks"]["sesh"], 4);
    EXPECT_EQ(journeys["journeys"].size(), 21u);
    const json longer = run(on, "journey.set", {{"values", {{"leg_length", 90}}}});
    EXPECT_TRUE(says(longer, "The longest journey was 3 legs and is now 2"));
    const json met = run(on, "journey.set", {{"values", {{"meet_percent", 20}}}});
    EXPECT_TRUE(says(met, "scripts/main.lua"));
    EXPECT_FALSE(
        json::parse(*on.pack.read("encounters.json")->operator->())["clusters"]["1"].contains(
            "meet_one_in"));
}

TEST(StudioData, AnyValueIsFoundWithItsMeaningAndRange) {
    auto on = opened("starspeed_studio_data_fields");
    const json files = run(on, "data.fields")["files"];
    EXPECT_TRUE(entry_of(files, "file", "rules/fight_world.json")["editable"].get<bool>());
    EXPECT_FALSE(entry_of(files, "file", "content/hit_boxes.json")["editable"].get<bool>());
    const json fight = run(on, "data.fields", {{"file", "rules/fight_world.json"}})["fields"];
    EXPECT_GT(fight.size(), 100u);
    for (const auto& one : fight)
        EXPECT_FALSE(one.value("meaning", "").empty()) << one.dump();
    const json day =
        run(on, "data.get", {{"file", "clusters/1.json"}, {"at", "systems/1/fields/drowns_on"}});
    EXPECT_EQ(day["value"], 30);
    EXPECT_EQ(day["most"], 60);
    // One that the file leaves out is told with what it is then, and can be given.
    const json rule =
        run(on, "data.get", {{"file", "game.json"}, {"at", "rules/one_probe_at_a_time"}});
    EXPECT_FALSE(rule["there"].get<bool>());
    EXPECT_EQ(rule["usual"], false);
    run(on, "data.set",
        {{"file", "game.json"}, {"at", "rules/one_probe_at_a_time"}, {"value", true}});
    run(on, "data.set",
        {{"file", "game.json"}, {"at", "rules/one_probe_at_a_time"}, {"value", nullptr}});
    const auto set = [&](const char* file, const char* at, const json& value) {
        return refused(on, "data.set", {{"file", file}, {"at", at}, {"value", value}});
    };
    EXPECT_TRUE(has(set("rules/fight.json", "gun_speed", -1), "a whole number from 0 to 32767"));
    EXPECT_TRUE(has(set("rules/fight.json", "gun_sped", 1), "no single value"));
    EXPECT_TRUE(has(set("clusters/1.json", "systems/0/name", "Rim"), "system.rename"));
    EXPECT_TRUE(has(set("content/hit_boxes.json", "player/0", 1), "content/hit_boxes.json"));
    EXPECT_TRUE(has(set("cues.json", "numbers", 1), "sound.set"));
    EXPECT_TRUE(
        has(refused(on, "set.set",
                    {{"file", "prices.json"}, {"at", "species/sesh/sells/fuel"}, {"value", 3}}),
            "Use data.set"));
}

TEST(StudioData, AChangeThatStopsSavedGamesIsRefusedUntilItIsAskedFor) {
    auto on = opened("starspeed_studio_data_saves");
    const json change{
        {"file", "rules/systems.json"}, {"at", "fields/drowns_on/max"}, {"value", 70}};
    const auto why = refused(on, "data.set", change);
    EXPECT_TRUE(has(why, "games saved before it will no longer load")) << why;
    EXPECT_TRUE(has(why, "breaks_saves=true")) << why;
    EXPECT_FALSE(on.pack.unsaved());
    json asked = change;
    asked["breaks_saves"] = true;
    EXPECT_TRUE(says(run(on, "data.set", asked), "Games saved before this change no longer load."));
}

// Each of these would stop games saved before it from loading: it is refused with why, and made
// when that is asked for.
TEST(StudioData, WhatLetsSavedGamesBeReadIsNotTakenAwayUnasked) {
    auto on = opened("starspeed_studio_data_saves_kept");
    const json items = json::parse(slurp(on.pack.dir() / "rules/items.json"))["items"];
    std::string later, renamed;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const std::string at = "items/" + std::to_string(i) + "/";
        if (items[i].value("added_later", false))
            later = at + "added_later";
        if (items[i].contains("formerly"))
            renamed = at + "formerly";
    }
    ASSERT_FALSE(later.empty() || renamed.empty());
    struct one {
        std::string file, at;
        json value;
        const char* why;
    };
    const json fewer{"cockpit", "chart", "system_view", "talk", "engine_room"};
    for (const auto& [file, at, value, why] :
         {one{"rules/saving.json", "checkpoints", fewer, "a game saved at 'trade' goes on there"},
          one{"rules/saving.json", "inside/room", "chart",
              "a game saved in a room goes on in it over 'cockpit'"},
          one{"rules/saving.json", "inside/room", nullptr,
              "a game saved in a room goes on in it over 'cockpit'"},
          one{"rules/items.json", later, false, "added_later is not true any more"},
          one{"rules/items.json", later, nullptr, "added_later is not true any more"},
          one{"rules/items.json", renamed, nullptr, "formerly does not give it any more"},
          one{"rules/ship.json", "refit_saved_ships", false,
              "refit_saved_ships is not true any more"}}) {
        json args{{"file", file}, {"at", at}, {"value", value}};
        const auto refusal = refused(on, "data.set", args);
        EXPECT_TRUE(has(refusal, why)) << at << ": " << refusal;
        EXPECT_TRUE(has(refusal, "breaks_saves=true")) << at << ": " << refusal;
        args["breaks_saves"] = true;
        EXPECT_TRUE(
            says(run(on, "data.set", args), "Games saved before this change no longer load."));
        on.pack.discard();
    }
    // One more checkpoint, or a former name more, stops nobody.
    run(on, "data.set",
        {{"file", "rules/saving.json"},
         {"at", "checkpoints"},
         {"value", {"cockpit", "chart", "system_view", "talk", "trade", "engine_room", "ending"}}});
}

TEST(StudioData, AChangeSomethingElseMakesMeanwhileIsNotWrittenOver) {
    auto on = opened("starspeed_studio_data_meanwhile");
    const fs::path file = on.pack.dir() / "prices.json";
    const std::string was = slurp(file), other = was + "\n";
    const auto game = studio::read_game(on.pack);
    ASSERT_TRUE(game) << game.error().message;
    const auto change = [&](const studio::data_edit::told& more, bool before_edit) {
        spill(file, was);
        studio::data_edit edit(on);
        if (before_edit)
            spill(file, other);
        EXPECT_TRUE(edit.set("prices.json", "species/vellid/sells/fuel", 9));
        if (!more)
            spill(file, other);
        const auto done = edit.finish("price.set", json::object(), *game, more);
        EXPECT_FALSE(done);
        EXPECT_TRUE(has(done ? "" : done.error().message,
                        "was changed by something else while the command ran"))
            << (done ? "" : done.error().message);
        EXPECT_EQ(slurp(file), other);
        EXPECT_FALSE(on.pack.unsaved());
    };
    // After the game was read, after the file was, and once the change was judged.
    change({}, true);
    change({}, false);
    change([&](studio::data_edit&, const studio::held_game&) { spill(file, other); }, false);
}

TEST(StudioData, ValuesOfTheProgramsOwnCopyAreToldAndNotChanged) {
    auto on = opened("starspeed_studio_data_program");
    for (const char* file : {"prices.json", "species.json", "encounters.json"})
        fs::remove(on.pack.dir() / file);
    const json files = run(on, "data.fields")["files"];
    EXPECT_FALSE(entry_of(files, "file", "prices.json")["editable"].get<bool>());
    for (const json& told :
         {run(on, "price.show", {{"people", "vellid"}}),
          run(on, "price.show", {{"system", "Margin"}}),
          run(on, "people.show", {{"people", "vellid"}}), run(on, "journey.show")["clusters"][0],
          run(on, "system.show", {{"system", "Margin"}})["trade"]}) {
        EXPECT_TRUE(told.value("from_program", false)) << told.dump();
        EXPECT_TRUE(has(told.value("note", ""), "the program's own copy")) << told.dump();
    }
    for (const auto& [command, args] :
         {std::pair<const char*, json>{"price.set",
                                       {{"people", "vellid"}, {"item", "fuel"}, {"sells", 2}}},
          {"price.adjust", {{"system", "Margin"}, {"item", "fuel"}, {"sells", 1}}},
          {"people.set", {{"people", "vellid"}, {"values", {{"attacks", "never"}}}}},
          {"journey.set", {{"values", {{"meet_one_in", 5}}}}},
          {"data.set",
           {{"file", "prices.json"}, {"at", "species/vellid/sells/fuel"}, {"value", 2}}}}) {
        const auto why = refused(on, command, args);
        EXPECT_TRUE(has(why, "Copy ")) << command << ": " << why;
        EXPECT_FALSE(has(why, "Make the file")) << command << ": " << why;
    }
    // A change of another file passes on what the program says of them.
    const json moved =
        run(on, "system.set",
            {{"system", "Margin"}, {"values", {{"drowns_on", 29}}}, {"preview", true}});
    EXPECT_TRUE(has(moved["notices"].dump(), "the pack has no prices.json")) << moved.dump();
}

#ifndef _WIN32
TEST(StudioData, APackWithALinkedDataFileIsNotJudged) {
    auto on = opened("starspeed_studio_data_link");
    const fs::path pack = on.pack.dir();
    fs::rename(pack / "prices.json", pack.parent_path() / "prices.json");
    fs::create_symlink(pack.parent_path() / "prices.json", pack / "prices.json");
    for (const auto& why :
         {refused(on, "price.show", {{"people", "vellid"}}),
          refused(on, "system.set", {{"system", "Margin"}, {"values", {{"drowns_on", 29}}}})}) {
        EXPECT_TRUE(has(why, "prices.json is a link")) << why;
        EXPECT_FALSE(has(why, "The game cannot read")) << why;
    }
}
#endif

TEST(StudioData, AClusterMustBeOneOfThePacks) {
    auto on = opened("starspeed_studio_data_cluster");
    for (const json& cluster :
         {json(2), json(0), json(-1), json(4294967297LL), json(18446744073709551615ULL)}) {
        for (const auto& why :
             {refused(
                  on, "people.set",
                  {{"people", "sesh"}, {"values", {{"attacks", "never"}}}, {"cluster", cluster}}),
              refused(on, "journey.set", {{"values", {{"meet_one_in", 5}}}, {"cluster", cluster}})})
            EXPECT_TRUE(has(why, "Its clusters are: 1.")) << cluster << why;
    }
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioData, AValueOfSeveralKindsIsReadAndSet) {
    auto on = opened("starspeed_studio_data_kinds");
    const auto of = [](const char* at) { return json{{"file", "rules/ship.json"}, {"at", at}}; };
    const json full = run(on, "data.get", of("new_ship/fitted/drive/0"));
    EXPECT_EQ(full["value"], "spin_coil");
    EXPECT_EQ(full["kind"], "text or null");
    const json empty = run(on, "data.get", of("new_ship/fitted/drive/6"));
    EXPECT_TRUE(empty["value"].is_null());
    EXPECT_EQ(empty["kind"], "text or null");
    json args = of("new_ship/fitted/drive/6");
    args["value"] = "spin_coil";
    run(on, "data.set", args);
    args["value"] = nullptr;
    run(on, "data.set", args);
    EXPECT_EQ(json::parse(**on.pack.read("rules/ship.json")),
              json::parse(slurp(on.pack.dir() / "rules/ship.json")));
    args["value"] = 4;
    EXPECT_TRUE(has(refused(on, "data.set", args), "must be a text, or null."));
}

TEST(StudioData, ASystemWithASlashInItsNameHasPlacesThatCanBeUsed) {
    auto on = opened("starspeed_studio_data_slash", small_flight);
    auto cluster = slurp(on.pack.dir() / "clusters/1.json");
    cluster.replace(cluster.find("Skerry"), 6, "Sker/ry");
    spill(on.pack.dir() / "clusters/1.json", cluster);
    run(on, "price.adjust", {{"system", "Sker/ry"}, {"item", "scrap"}, {"buys", 1}});
    const json listed =
        run(on, "data.fields", {{"file", "prices.json"}, {"at", "systems"}})["fields"];
    ASSERT_EQ(listed.size(), 1u) << listed.dump();
    EXPECT_EQ(listed[0]["at"], "systems/Sker~1ry/change/buys/scrap");
    run(on, "data.set", {{"file", "prices.json"}, {"at", listed[0]["at"]}, {"value", 2}});
    EXPECT_EQ(run(on, "data.get", {{"file", "prices.json"}, {"at", listed[0]["at"]}})["value"], 2);
    run(on, "price.adjust", {{"system", "Sker/ry"}, {"item", "scrap"}, {"buys", nullptr}});
    EXPECT_FALSE(json::parse(**on.pack.read("prices.json")).contains("systems"));
}

TEST(StudioData, ALineTwoSystemsShareIsToldAsSuch) {
    auto on = opened("starspeed_studio_data_shared_line", small_flight);
    spill(on.pack.dir() / "clusters/2.json",
          R"({"systems": [{"name": "Holm", "position": [60, 120, 20], "species": 1, "kind": "home"},
              {"name": "Strand", "position": [90, 20, 20], "kind": "empty"}]})");
    EXPECT_TRUE(
        says(run(on, "system.set_words", {{"system", "Gaunt"}, {"text", "Cold and empty."}}),
             "The same line is on the page of Strand too"));
    const json alone =
        run(on, "system.set_words", {{"system", "Skerry"}, {"text", "Rock and wind."}});
    EXPECT_FALSE(says(alone, "The same line is on the page"));
}

TEST(StudioData, APriceThatIsNoneAndOnesTooLarge) {
    auto on = opened("starspeed_studio_data_no_price", small_flight);
    const json none =
        run(on, "price.set",
            {{"people", "raiders"}, {"item", "scrap"}, {"buys", nullptr}, {"sells", 0}});
    EXPECT_TRUE(none["changed"].empty()) << none.dump();
    EXPECT_TRUE(says(none, "Nothing changed"));
    EXPECT_FALSE(on.pack.unsaved());
    for (const json& huge : {json(18446744073709551615ULL), json(9223372036854775808ULL),
                             json("+18446744073709551615")}) {
        EXPECT_TRUE(has(
            refused(on, "price.adjust", {{"system", "Ashgate"}, {"item", "scrap"}, {"buys", huge}}),
            "from -127 to 127"));
        EXPECT_TRUE(has(
            refused(on, "price.set", {{"people", "wardens"}, {"item", "scrap"}, {"buys", huge}}),
            "from 0 to 127"));
    }
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioData, AFileAToolWritesIsOnlyRead) {
    auto on = opened("starspeed_studio_data_tools");
    const auto lights =
        run(on, "data.fields", {{"file", "content/cockpit.json"}, {"at", "lights"}});
    ASSERT_FALSE(lights["fields"].empty());
    const auto& first = lights["fields"][0];
    const auto why = refused(on, "data.set",
                             {{"file", "content/cockpit.json"},
                              {"at", first["at"]},
                              {"value", first["kind"] == "list" ? json({1, 2, 3, 4}) : json(1)}});
    EXPECT_TRUE(has(why, "tools/layouts.py")) << why;
    // A list that cannot be read stops the changes and says how it is written.
    spill(on.pack.dir() / "tools/made_files.json", R"({"tools": [{"run": 1}]})");
    const auto wrong =
        refused(on, "price.set", {{"people", "vellid"}, {"item", "fuel"}, {"sells", 2}});
    EXPECT_TRUE(has(wrong, "tools/made_files.json")) << wrong;
    EXPECT_TRUE(has(wrong, "It is written as")) << wrong;
}

// The Long Ebb's own list of what its tools write names tools and files that are there.
TEST(StudioData, TheListOfWrittenFilesNamesWhatIsThere) {
    const fs::path pack = fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb";
    const json list = json::parse(slurp(pack / "tools/made_files.json"));
    for (const auto& tool : list["tools"]) {
        const auto run = tool["run"].get<std::string>();
        const auto from = run.find("tools/");
        ASSERT_NE(from, std::string::npos) << run;
        EXPECT_TRUE(fs::exists(pack / run.substr(from, run.find(".py", from) + 3 - from))) << run;
        for (const char* const key : {"writes", "reads"})
            for (const auto& one : tool[key]) {
                const auto name = one.get<std::string>();
                const auto star = name.find('*');
                if (star == std::string::npos) {
                    EXPECT_TRUE(fs::exists(pack / name.substr(0, name.find('#')))) << name;
                    continue;
                }
                int found = 0;
                for (const auto& at : fs::directory_iterator((pack / name).parent_path()))
                    found += ("models/" + at.path().filename().string())
                                 .starts_with(name.substr(0, star));
                EXPECT_GT(found, 0) << name;
            }
    }
}

TEST(StudioData, EveryDataFileOfTheGameAndTheExampleHasItsValuesTold) {
    // (Files of the pack's own tools, which the game does not read; and the sounds, whose values
    // are told by sound.show.)
    const std::vector<std::string> not_read{"content/ships.json", "content/stations.json",
                                            "cues.json"};
    for (const char* const pack : {"games/long_ebb", small_flight}) {
        const fs::path dir = fs::path(STARSPEED_SOURCE_DIR) / pack;
        for (const auto& at : fs::recursive_directory_iterator(dir)) {
            const auto file = fs::relative(at.path(), dir).generic_string();
            if (!at.is_regular_file() || !studio::is_data_file(file) ||
                std::ranges::find(not_read, file) != not_read.end())
                continue;
            EXPECT_NE(studio::data_schema(file), nullptr) << pack << " " << file;
            EXPECT_FALSE(studio::data_fields(file, json::parse(slurp(at.path()))).empty())
                << pack << " " << file;
        }
    }
}

TEST(StudioData, AKindOfParticlesHasAllItsValuesTold) {
    // (Its schema says beside its keys that one of two of them must be given.)
    const auto fields =
        studio::data_fields("content/particles.json",
                            json::parse(slurp(fs::path(STARSPEED_SOURCE_DIR) / small_flight /
                                              "content/particles.json")),
                            "wake");
    for (const char* const key :
         {"wake/shape", "wake/size", "wake/life", "wake/rate", "wake/burst"})
        EXPECT_TRUE(std::ranges::any_of(fields, [&](const auto& one) { return one.at == key; }))
            << key;
}

TEST(StudioData, AFileTheGameCannotReadIsLeftAlone) {
    auto on = opened("starspeed_studio_data_bad");
    spill(on.pack.dir() / "encounters.json", R"({"clusters": {"1": {"meet": 1}}})");
    const auto why =
        refused(on, "price.set", {{"people", "vellid"}, {"item", "fuel"}, {"sells", 2}});
    EXPECT_TRUE(has(why, "The game cannot read the pack as it is")) << why;
    EXPECT_TRUE(has(why, "encounters.json")) << why;
}

// The ranges and the kinds the studio tells are those of the game's own readers: for each value of
// these files, the least and the most are taken and one past each is refused.
TEST(StudioData, TheRangesToldAreThoseOfTheReaders) {
    using starspeed::games::hooks::game_data;
    const fs::path source = STARSPEED_SOURCE_DIR;
    int tried = 0;
    for (const char* const file :
         {"rules/fight.json", "rules/fight_world.json", "game.json", "encounters.json",
          "rules/numbers.json", "rules/fleet_ships.json"}) {
        const json doc = json::parse(slurp(source / "games/long_ebb" / file));
        const auto reads = [&](const json& changed) {
            game_data data;
            // (The species' own layout, whose numbers the encounters name.)
            return starspeed::games::common::add_game_data(data, file, changed.dump()).has_value();
        };
        ASSERT_TRUE(reads(doc)) << file;
        for (const auto& field : studio::data_fields(file, doc)) {
            const json::json_pointer at("/" + field.at);
            json changed = doc;
            if (field.kind == "true or false") {
                changed[at] = !field.value.is_boolean() || !field.value.get<bool>();
                EXPECT_TRUE(reads(changed)) << file << " " << field.at;
                changed[at] = 2;
                EXPECT_FALSE(reads(changed)) << file << " " << field.at;
                ++tried;
            } else if (field.kind == "whole number" && field.least && field.most) {
                for (const auto& [value, past] :
                     {std::pair{*field.least, -1.0}, {*field.most, 1.0}}) {
                    changed[at] = static_cast<long long>(value + past);
                    EXPECT_FALSE(reads(changed)) << file << " " << field.at << " " << value + past;
                }
                ++tried;
            }
        }
    }
    EXPECT_GT(tried, 200);
}

constexpr const char* small_outpost = "packs/examples/small-outpost";

TEST(StudioOwnData, AValueIsToldByThePacksSchemaSetAndUndoneByteForByte) {
    auto on = opened("own_data", small_outpost);
    const auto all = run(on, "data.fields");
    const auto one = std::ranges::find_if(
        all["files"], [](const json& file) { return file["file"] == "data/watch.json"; });
    ASSERT_NE(one, all["files"].end()) << all.dump(1);
    EXPECT_TRUE(has((*one)["holds"], "watch officer"));
    EXPECT_EQ((*one)["editable"], true);
    const json at = {{"file", "data/watch.json"}, {"at", "ticks"}};
    EXPECT_TRUE(has(run(on, "data.get", at).dump(), "How long a line stays"));
    EXPECT_EQ(there_and_back(on, "data.set",
                             {{"file", "data/watch.json"}, {"at", "ticks"}, {"value", 500}},
                             {"data/watch.json"}),
              1);
    for (const json& value : {json(0), json("long"), json(1.5), json()})
        refused(on, "data.set", {{"file", "data/watch.json"}, {"at", "ticks"}, {"value", value}});
    refused(on, "data.set", {{"file", "data/watch.json"}, {"at", "tick"}, {"value", 1}});
    EXPECT_EQ(run(on, "data.get", at)["value"], 420);
}

TEST(StudioOwnData, AFileWithoutASchemaKeepsTheKindOfEachValue) {
    auto on = opened("own_data_plain", small_outpost);
    spill(on.pack.dir() / "data/fees/harbour.json",
          "{\"fee\": 12, \"errands\": [\n  {\"to\": \"ash\", \"pays\": 40}\n]}\n");
    const auto fields = run(on, "data.fields", {{"file", "data/fees/harbour.json"}});
    EXPECT_TRUE(has(fields.dump(), "errands/0/pays")) << fields.dump(1);
    EXPECT_EQ(there_and_back(
                  on, "data.set",
                  {{"file", "data/fees/harbour.json"}, {"at", "errands/0/pays"}, {"value", 45}},
                  {"data/fees/harbour.json"}),
              1);
    for (const auto& [at, value] : std::vector<std::pair<std::string, json>>{
             {"fee", "much"}, {"fee", nullptr}, {"errands", 1}, {"errands/1/pays", 3}, {"new", 1}})
        refused(on, "data.set", {{"file", "data/fees/harbour.json"}, {"at", at}, {"value", value}});
}

TEST(StudioOwnData, AListOrAnythingElseMayBeTheWholeFileAndNeedNotBeAsTheSchemaSays) {
    const json schema = json::parse(
        R"({"type": "array", "items": {"properties": {"pays": {}, "to": {"type": "array"}}}})");
    const auto fields =
        studio::data_fields(&schema, json::parse(R"([{"pays": 3, "to": {"a": {}}}, 1])"));
    ASSERT_GE(fields.size(), 2u);
    EXPECT_EQ(fields[0].at, "0/pays");
    EXPECT_EQ(fields[0].kind, "whole number");
    EXPECT_TRUE(studio::data_field_at(&schema, json::parse(R"([{"pays": 3}])"), "0/pays"));
    EXPECT_FALSE(studio::data_field_at(&schema, json::parse(R"({"a": 1})"), "0/pays"));
    studio::data_fields(&schema, json::parse(R"({"a": {"b": 1}})"));
}

TEST(StudioOwnData, ASchemaWithoutTypesStillTellsWhatHoldsOtherValues) {
    const json schema = json::parse(
        R"({"properties": {"inn": {"properties": {"fee": {}}}, "odds": {"items": {"properties": {"pays": {}}}}}})");
    const json doc = json::parse(R"({"inn": {"fee": 3}, "odds": [{"pays": 4}]})");
    const auto fields = studio::data_fields(&schema, doc);
    ASSERT_EQ(fields.size(), 2u);
    EXPECT_EQ(fields[0].at, "inn/fee");
    EXPECT_EQ(fields[1].at, "odds/0/pays");
    EXPECT_TRUE(studio::data_field_at(&schema, doc, "odds/0/pays"));
    // (One text in the place of all that lies in it would lose the rest.)
    EXPECT_FALSE(studio::data_field_at(&schema, doc, "inn"));
    EXPECT_FALSE(studio::data_field_at(&schema, json::parse("{}"), "inn"));
}

#ifndef _WIN32
TEST(StudioOwnData, ALinkedFileDoesNotKeepTheRestOfThePackFromBeingChanged) {
    auto on = opened("own_data_linked", small_outpost);
    spill(on.pack.dir().parent_path() / "own_data_linked.json", "{\"fee\": 12}\n");
    fs::create_symlink(on.pack.dir().parent_path() / "own_data_linked.json",
                       on.pack.dir() / "data/linked.json");
    run(on, "data.set", {{"file", "data/watch.json"}, {"at", "ticks"}, {"value", 500}});
}
#endif

TEST(StudioOwnData, AFaultySchemaIsToldAndTheFileLeftAlone) {
    auto on = opened("own_data_faulty", small_outpost);
    spill(on.pack.dir() / "data/watch.schema.json", "{\"type\": \"object\", \"minItems\": 2}");
    const auto why =
        refused(on, "data.set", {{"file", "data/watch.json"}, {"at", "ticks"}, {"value", 500}});
    EXPECT_TRUE(has(why, "data/watch.schema.json") && has(why, "minItems")) << why;
    const auto listed = run(on, "data.fields");
    for (const auto& file : listed["files"])
        if (file["file"] == "data/watch.json") {
            EXPECT_EQ(file["editable"], false);
            EXPECT_TRUE(has(file["why"], "minItems"));
        }
}

TEST(StudioSystems, OneIsAddedAtTheEndWithTheLookOfAnother) {
    auto on = opened("starspeed_studio_systems_add");
    const std::string cluster = "clusters/1.json", cockpit = "content/cockpit.json",
                      ports = "rules/ports.json", words = "content/screen_words.json",
                      second = "words/screens.json", map = "content/star_map.json";
    const json list = run(on, "system.list")["systems"];
    const json args{{"name", "Far Reach"}, {"position", {60, 90, 5}}, {"like", "lectern"}};
    there_and_back(on, "system.add", args, {cluster, cockpit, ports, words, second, map});
    const json bare{{"name", "Far Reach"}, {"position", {60, 90, 5}}};
    const json plain = run(on, "system.add",
                           {{"name", "Far Reach"}, {"position", {60, 90, 5}}, {"preview", true}});
    EXPECT_EQ(plain["changed"], json({cluster}));
    EXPECT_TRUE(says(plain, "Games already begun do not get Far Reach."));
    EXPECT_FALSE(on.pack.unsaved());

    const json answer = run(on, "system.add", args);
    EXPECT_TRUE(says(answer, "far_reach.dock"));
    EXPECT_TRUE(says(answer, "Games already begun do not get Far Reach."));
    EXPECT_FALSE(says(answer, "Games already begun take the change too."));
    const json now = run(on, "system.list")["systems"];
    ASSERT_EQ(now.size(), list.size() + 1);
    for (std::size_t i = 0; i < list.size(); ++i)
        EXPECT_EQ(now[i], list[i]);
    EXPECT_EQ(now.back()["system"], "Far Reach");
    EXPECT_EQ(now.back()["id"], "far_reach");
    EXPECT_EQ(now.back()["holder"], "nobody");
    run(on, "save");
    const auto scenery = json::parse(slurp(on.pack.dir() / cockpit))["scenery"];
    for (const char* part : {"models", "second", "sky"})
        EXPECT_EQ(scenery[part]["places"]["far_reach"], scenery[part]["places"]["lectern"]) << part;
    const auto terms = json::parse(slurp(on.pack.dir() / ports))["ports"];
    EXPECT_EQ(terms["far_reach.dock"], terms["lectern.dock"]);
    const auto lines = json::parse(slurp(on.pack.dir() / words))["system_page"]["descriptions"];
    EXPECT_EQ(lines[list.size()], lines[2]);
    // (What was added is found, changed and priced as the others are.)
    run(on, "system.set", {{"system", "far reach"}, {"values", {{"holder", "vellid"}}}});
    run(on, "price.adjust", {{"system", "Far Reach"}, {"item", "ballast_ice"}, {"buys", 1}});

    EXPECT_TRUE(has(refused(on, "system.add", bare), "The pack has a system called Far Reach"));
    EXPECT_TRUE(has(refused(on, "system.add", {{"name", " x"}, {"position", {1, 2, 3}}}),
                    "without spaces at its ends"));
    EXPECT_TRUE(has(refused(on, "system.add", {{"name", "X"}, {"position", {1, 2}}}),
                    "three whole numbers"));
    EXPECT_TRUE(
        has(refused(on, "system.add", {{"name", "X"}, {"position", {1, 2, 3}}, {"cluster", 7}}),
            "Its clusters are: 1."));
}

TEST(StudioSystems, ARenamedOneIsStillFoundByWhatItWasCalled) {
    auto on = opened("starspeed_studio_systems_rename");
    // (The pack keeps the systems' names a second time, which changes along.)
    const std::string cluster = "clusters/1.json", copy = "words/screens.json";
    EXPECT_EQ(there_and_back(on, "system.rename", {{"system", "Harbour"}, {"name", "Haven"}},
                             {cluster, copy}),
              2);
    const json answer = run(on, "system.rename", {{"system", "harbour"}, {"name", "Haven"}});
    EXPECT_EQ(changed_data(answer), json({cluster, copy}));
    EXPECT_TRUE(says(answer, "Games already begun keep the name Harbour."));
    EXPECT_FALSE(answer["still_say"].empty());
    // (The words that say the old name still count as saying the system.)
    EXPECT_EQ(run(on, "system.mentions", {{"system", "Haven"}})["said_in_words"].size(),
              answer["still_say"].size());
    const json first = run(on, "system.list")["systems"][0];
    EXPECT_EQ(first["system"], "Haven");
    EXPECT_EQ(first["id"], "Harbour");
    // By either name it is the same, with its look, its docking places and its prices.
    for (const char* name : {"Haven", "harbour"}) {
        const json shown = run(on, "system.show", {{"system", name}});
        EXPECT_EQ(shown["system"], "Haven") << name;
        EXPECT_EQ(shown["values"]["id"]["value"], "Harbour");
        EXPECT_TRUE(std::ranges::any_of(shown["elsewhere"], [](const json& one) {
            return one["what"] == "Its docking places";
        }));
    }
    run(on, "price.adjust", {{"system", "Haven"}, {"item", "ballast_ice"}, {"buys", 1}});
    run(on, "save");
    EXPECT_TRUE(json::parse(slurp(on.pack.dir() / "prices.json"))["systems"].contains("Harbour"));
    run(on, "undo");
    // A second name keeps the first id, and the first name again needs none. The names between are
    // kept for a game that knows the system by one of them alone.
    run(on, "system.rename", {{"system", "Haven"}, {"name", "Mooring"}});
    EXPECT_EQ(run(on, "system.list")["systems"][0]["id"], "Harbour");
    run(on, "system.rename", {{"system", "Mooring"}, {"name", "Harbour"}});
    const json now = json::parse(**on.pack.read(cluster))["systems"][0];
    EXPECT_FALSE(now.contains("id"));
    EXPECT_EQ(now["formerly"], json({"Haven", "Mooring"}));

    EXPECT_TRUE(has(refused(on, "system.rename", {{"system", "Harbour"}, {"name", "slag"}}),
                    "The pack has a system called Slag"));
    EXPECT_TRUE(
        has(refused(on, "data.set", {{"file", cluster}, {"at", "systems/0/name"}, {"value", "X"}}),
            "system.rename"));
    EXPECT_TRUE(has(refused(on, "system.set", {{"system", "Harbour"}, {"values", {{"name", "X"}}}}),
                    "system.rename"));
}

TEST(StudioSystems, OneIsRemovedOnlyWhenNothingMentionsIt) {
    auto on = opened("starspeed_studio_systems_remove", small_flight);
    const std::string cluster = "clusters/1.json";
    const auto original = slurp(on.pack.dir() / cluster);
    // Haven is where a game begins; a script and a conversation know Ashgate, a sentence Gaunt.
    EXPECT_TRUE(has(refused(on, "system.remove", {{"system", "Haven"}}), "A game begins at Haven"));
    const auto ashgate = refused(on, "system.remove", {{"system", "Ashgate"}});
    EXPECT_TRUE(has(ashgate, "scripts/ashgate.lua line 14 (ashgate)")) << ashgate;
    const json gaunt = run(on, "system.mentions", {{"system", "Gaunt"}});
    EXPECT_TRUE(gaunt["found_by"].empty()) << gaunt.dump(1);
    EXPECT_FALSE(gaunt["its_own"].empty()) << gaunt.dump(1);

    const json skerry = run(on, "system.mentions", {{"system", "Skerry"}});
    EXPECT_EQ(skerry["can_be_removed"], true) << skerry.dump(1);
    EXPECT_EQ(skerry["needs_numbers_checked"], false);
    EXPECT_TRUE(says(skerry, "The studio cannot find every mention."));
    EXPECT_TRUE(skerry["numbers"].empty()) << skerry.dump(1);
    EXPECT_EQ(there_and_back(on, "system.remove", {{"system", "Skerry"}}, {cluster}), 1);
    const json answer = run(on, "system.remove", {{"system", "Skerry"}});
    EXPECT_TRUE(says(answer, "New games leave out Skerry."));
    EXPECT_TRUE(says(answer, "Games already begun keep Skerry"));
    const json list = run(on, "system.list")["systems"];
    ASSERT_EQ(list.size(), 4u);
    EXPECT_EQ(list[3]["retired"], true);
    EXPECT_TRUE(has(refused(on, "system.remove", {{"system", "Skerry"}}), "removed already"));
    EXPECT_TRUE(has(refused(on, "system.add", {{"name", "skerry"}, {"position", {1, 2, 3}}}),
                    "still in begun ones"));
    for (auto whole = run(on, "journey.show"); const auto& way : whole["clusters"][0]["journeys"])
        EXPECT_TRUE(way["from"] != "Skerry" && way["to"] != "Skerry") << way.dump();
    run(on, "system.restore", {{"system", "Skerry"}});
    EXPECT_TRUE(
        has(refused(on, "system.restore", {{"system", "Skerry"}}), "nothing to bring back"));
    EXPECT_EQ(**on.pack.read(cluster), original) << "the file is as it was, byte for byte";
}

// The star map's look and its lines go by what files call a system, so a rename leaves them; they
// stay for the games already begun, so they do not hinder a removal; and no other word of the file
// names a system.
TEST(StudioSystems, TheStarMapsLookIsASystemsOwn) {
    const fs::path pack =
        starspeed::test_files::temp_root() / "starspeed_studio_systems_star_map" / "pack";
    auto on = opened("starspeed_studio_systems_star_map", small_flight);
    const std::string cluster = "clusters/1.json", look = "content/star_map.json";
    spill(pack / look, "{\"lines\": {\"list\": [\n"
                       "{\"from\": \"haven\", \"to\": \"Skerry\"}]},\n"
                       "\"systems\": {\n"
                       "\"skerry\": {\"shape\": \"star\"},\n"
                       "\"gaunt\": {\"picture\": \"suns/skerry\"}}}\n");
    const auto own = [&](const std::string& system) {
        std::string out;
        for (auto whole = run(on, "system.mentions", {{"system", system}});
             const auto& one : whole["its_own"])
            if (one["file"] == look)
                out += std::to_string(one["line"].get<int>()) + " ";
        return out;
    };
    const json told = run(on, "system.mentions", {{"system", "Skerry"}});
    EXPECT_TRUE(told["found_by"].empty()) << told.dump(1);
    EXPECT_TRUE(told["said_in_words"].empty()) << told.dump(1);
    EXPECT_EQ(told["can_be_removed"], true);
    EXPECT_EQ(own("Skerry"), "2 4 ");

    const json renamed = run(on, "system.rename", {{"system", "Skerry"}, {"name", "Star"}});
    EXPECT_EQ(changed_data(renamed), json({cluster}));
    EXPECT_EQ(own("Star"), "2 4 ") << "found by its id; the shape \"star\" is no system";

    const json added =
        run(on, "system.add", {{"name", "Far Reach"}, {"position", {60, 90, 5}}, {"like", "Star"}});
    EXPECT_TRUE(says(added, "On the star map it looks as Star does.")) << added.dump(1);
    EXPECT_EQ(json::parse(**on.pack.read(look))["systems"]["far_reach"], json({{"shape", "star"}}));

    // One the file has for the new name, however it is spelled, is kept.
    run(on, "data.set", {{"file", look}, {"at", "systems/Deep/shape"}, {"value", "ring"}});
    const json kept =
        run(on, "system.add", {{"name", "deep"}, {"position", {70, 90, 5}}, {"like", "Star"}});
    EXPECT_TRUE(says(kept, "content/star_map.json has a look for Deep already. It is kept, and "
                           "that of Star is not copied."))
        << kept.dump(1);
    const json looks = json::parse(**on.pack.read(look))["systems"];
    EXPECT_EQ(looks["Deep"], json({{"shape", "ring"}}));
    EXPECT_FALSE(looks.contains("deep"));

    const auto before = **on.pack.read(look);
    const json gone = run(on, "system.remove", {{"system", "Star"}});
    EXPECT_EQ(changed_data(gone), json({cluster}));
    EXPECT_EQ(**on.pack.read(look), before);
}

TEST(StudioSystems, EachWayAPackMentionsOneIsFoundWithItsLine) {
    const fs::path pack =
        starspeed::test_files::temp_root() / "starspeed_studio_systems_mentions" / "pack";
    auto on = opened("starspeed_studio_systems_mentions", small_flight);
    const auto of = [&](const std::string& list) {
        std::string out;
        for (auto whole = run(on, "system.mentions", {{"system", "Skerry"}});
             const auto& one : whole[list])
            out +=
                one["file"].get<std::string>() + ":" + std::to_string(one["line"].get<int>()) + " ";
        return out;
    };
    EXPECT_EQ(of("found_by"), "");
    // A script: texts between quotes and long ones count, comments do not.
    spill(pack / "scripts/more.lua", "-- skerry\n"
                                     "--[[ \"skerry\"\n]]\n"
                                     "local a = 'skerry.dock'\n"
                                     "local b = [[\nThe rock of Skerry.]]\n"
                                     "local c = \"the skerrys\"\n");
    EXPECT_EQ(of("found_by"), "scripts/more.lua:4 ");
    EXPECT_EQ(of("said_in_words"), "scripts/more.lua:5 ");
    // An encounter and a stand-in; its own prices, a member spelled alike and a kind are none.
    spill(pack / "encounters/rock.json", "{\n  \"at\": [\"Haven\",\n    \"Skerry\"],\n"
                                         "  \"ships\": []\n}\n");
    spill(
        pack / "content/stand_ins.json",
        "{\"pictures\": {\n\"systems/skerry\": {\"var\": \"story.look\", \"of\": [\"haven\"]}}}\n");
    spill(pack / "layouts/more.json", "{\"skerry\": 4, \"kind\": \"skerry\"}\n");
    EXPECT_EQ(of("found_by"),
              "content/stand_ins.json:2 encounters/rock.json:3 scripts/more.lua:4 ");
    fs::remove(pack / "encounters/rock.json");
    fs::remove(pack / "content/stand_ins.json");
    // Bare numbers: a script's comparisons, by a name it gives the number too, and a
    // conversation's.
    spill(pack / "scripts/more.lua", "local HOME = 0\n"
                                     "ss.on('arrived', function(e)\n"
                                     "  if e.system == 3 then x() end -- e.system == 1\n"
                                     "  if e.system ~= HOME then x() end\n"
                                     "  if 2 == e.system then x() end\n"
                                     "  if ss.system_visited(1) then x() end\n"
                                     "  if e.system == there then x() end\n"
                                     "  if e.systems or e.system < 0 then count = 3 end\n"
                                     "end)\n");
    spill(pack / "dialog/more.json",
          "{\"states\": [\n{\"when\": [{\"var\": \"story.place\", \"op\": \"==\", "
          "\"value\": 4}]}]}\n");
    EXPECT_EQ(of("numbers"), "dialog/more.json:2 scripts/more.lua:3 scripts/more.lua:4 "
                             "scripts/more.lua:5 scripts/more.lua:6 ");
    fs::remove(pack / "dialog/more.json");
    fs::remove(pack / "layouts/more.json");
    const auto why = refused(on, "system.remove", {{"system", "Skerry"}});
    EXPECT_TRUE(has(why, "scripts/more.lua line 3 (if e.system == 3 then x() end)")) << why;
    EXPECT_TRUE(has(why, "numbers_checked=true")) << why;
    run(on, "system.remove", {{"system", "Skerry"}, {"numbers_checked", true}});
}

TEST(StudioSystems, WhatSaysOneAsTheGameItselfDoesIsFound) {
    const fs::path pack =
        starspeed::test_files::temp_root() / "starspeed_studio_systems_forms" / "pack";
    auto on = opened("starspeed_studio_systems_forms", small_flight);
    const auto of = [&](const std::string& list) {
        std::string out;
        for (auto whole = run(on, "system.mentions", {{"system", "Skerry"}});
             const auto& one : whole[list])
            out +=
                one["file"].get<std::string>() + ":" + std::to_string(one["line"].get<int>()) + " ";
        return out;
    };
    // Skerry is system 3 of cluster 1.
    spill(pack / "dialog/more.json", "{\"states\": [\n"
                                     "{\"var\": \"system.is_named:SKERRY\"},\n"
                                     "{\"var\": \"system.is_named:HAVEN\"},\n"
                                     "{\"actions\": [\"rename_system:3:rescued\"]},\n"
                                     "{\"actions\": [\"rename_system:2:rescued\"]},\n"
                                     "{\"var\": \"system.3.kind\"},\n"
                                     "{\"var\": \"system.13.kind\"}]}\n");
    spill(pack / "layouts/more.json", "{\"system\": {\"at\": {\"cluster\": 1,\n\"index\": 3}},\n"
                                      "\"other\": {\"at\": {\"cluster\": 2, \"index\": 3}},\n"
                                      "\"third\": {\"at\": {\"cluster\": 1, \"index\": 2}}}\n");
    spill(pack / "scripts/more.lua", "vars['system.3.taken'] = 1\n"
                                     "vars['system.2.taken'] = 1\n"
                                     "talk.act('rename_system:3:rescued')\n"
                                     "ask('system.is_named:Skerry')\n");
    EXPECT_EQ(of("found_by"), "dialog/more.json:2 dialog/more.json:4 dialog/more.json:6 "
                              "layouts/more.json:2 scripts/more.lua:1 scripts/more.lua:3 "
                              "scripts/more.lua:4 ");
    EXPECT_EQ(of("numbers"), "");
    EXPECT_TRUE(has(refused(on, "system.remove", {{"system", "Skerry"}, {"numbers_checked", true}}),
                    "layouts/more.json line 2"));
    fs::remove(pack / "dialog/more.json");
    fs::remove(pack / "layouts/more.json");
    // Numbers held under other names, or put into a text as the script runs.
    spill(pack / "scripts/more.lua", "local places = { rock = 3 }\n"
                                     "local A, B = 2, 3\n"
                                     "local here = e.system\n"
                                     "if e.system == places.rock then x() end\n"
                                     "if ss.ship_system() == B then x() end\n"
                                     "if here == 3 then x() end\n"
                                     "pay(tolls[e.system])\n"
                                     "vars['story.place'] = 4\n"
                                     "vars['system.' .. n .. '.taken'] = 1\n"
                                     "if ss.system_visited(B) then x() end\n"
                                     "if here == there or count == 3 then x() end\n");
    EXPECT_EQ(of("found_by"), "");
    EXPECT_EQ(of("numbers"), "scripts/more.lua:4 scripts/more.lua:5 scripts/more.lua:6 "
                             "scripts/more.lua:7 scripts/more.lua:8 scripts/more.lua:10 "
                             "scripts/more.lua:9 ");
    const json told = run(on, "system.mentions", {{"system", "Skerry"}});
    EXPECT_EQ(told["can_be_removed"], false);
    EXPECT_EQ(told["needs_numbers_checked"], true);
    EXPECT_TRUE(has(refused(on, "system.remove", {{"system", "Skerry"}}), "numbers_checked=true"));
    run(on, "system.remove", {{"system", "Skerry"}, {"numbers_checked", true}});
}

// What a pack's tools write follows when they are run again, so it does not keep a system in.
TEST(StudioSystems, AMentionThatAToolWritesDoesNotHinderARemoval) {
    auto on = opened("starspeed_studio_systems_tools");
    const auto dir = on.pack.dir();
    const auto replace_all = [&](const std::string& file, const std::string& was,
                                 const std::string& now) {
        auto text = slurp(dir / file);
        for (auto at = text.find(was); at != std::string::npos; at = text.find(was, at))
            text.replace(at, was.size(), now);
        spill(dir / file, text);
    };
    const json before = run(on, "system.mentions", {{"system", "Margin"}});
    EXPECT_FALSE(before["found_by"].empty());
    ASSERT_FALSE(before["written_by_tools"].empty());
    for (const auto& one : before["written_by_tools"])
        EXPECT_EQ(one["written_by"], "python3 tools/log_words.py") << one.dump();
    EXPECT_TRUE(has(refused(on, "system.remove", {{"system", "Margin"}, {"numbers_checked", true}}),
                    "encounters/last_copies.json line 2"));
    // A person takes it out of what people write, and leaves the list of all systems' names.
    replace_all("encounters/last_copies.json", "\"Margin\"", "\"Lectern\"");
    replace_all("words/vellid.json", "Margin", "the colony");
    replace_all("words/screens.json", "Margin's", "the colony's");
    const json after = run(on, "system.mentions", {{"system", "Margin"}});
    EXPECT_TRUE(after["found_by"].empty()) << after["found_by"].dump(1);
    EXPECT_TRUE(after["said_in_words"].empty()) << after["said_in_words"].dump(1);
    EXPECT_TRUE(std::ranges::any_of(after["its_own"], [](const json& one) {
        return one["file"] == "words/screens.json" && one["text"] == "Margin";
    })) << after["its_own"].dump(1);
    EXPECT_EQ(after["needs_numbers_checked"], true);
    const json gone = run(on, "system.remove", {{"system", "Margin"}, {"numbers_checked", true}});
    EXPECT_TRUE(says(gone, "Run the tools again: python3 tools/log_words.py."));
    EXPECT_TRUE(says(gone, "New games leave out Margin."));
}

TEST(StudioSystems, TwoClustersMayHaveOneOfTheSameName) {
    const fs::path pack =
        starspeed::test_files::temp_root() / "starspeed_studio_systems_twins" / "pack";
    auto on = opened("starspeed_studio_systems_twins", small_flight);
    spill(pack / "clusters/2.json",
          "{\"systems\": [\n{\"name\": \"Port\", \"position\": [1, 2, 3]},\n"
          "{\"name\": \"Skerry\", \"position\": [9, 2, 3]}]}\n");
    const auto why = refused(on, "system.show", {{"system", "Skerry"}});
    EXPECT_TRUE(has(why, "Say which is meant with cluster, for example cluster=2.")) << why;
    EXPECT_TRUE(has(refused(on, "system.remove", {{"system", "Skerry"}}), "cluster=2"));
    for (const int cluster : {1, 2})
        EXPECT_EQ(run(on, "system.show", {{"system", "Skerry"}, {"cluster", cluster}})["cluster"],
                  cluster);
    const json second = run(on, "system.mentions", {{"system", "Skerry"}, {"cluster", 2}});
    EXPECT_TRUE(second["found_by"].empty()) << second.dump(1);
    EXPECT_TRUE(says(second, "Cluster 1 has a system called Skerry too"));
    EXPECT_TRUE(has(refused(on, "system.show", {{"system", "Haven"}, {"cluster", 2}}),
                    "Its systems are: Port and Skerry.") ||
                has(refused(on, "system.show", {{"system", "Haven"}, {"cluster", 2}}),
                    "Its systems are: Port, Skerry."));
    run(on, "system.remove", {{"system", "Skerry"}, {"cluster", 2}, {"numbers_checked", true}});
    const json list = run(on, "system.list")["systems"];
    EXPECT_FALSE(list[3].contains("retired"));
    EXPECT_EQ(list[5]["retired"], true);
}

TEST(StudioSystems, ThePictureIsLookedForInTheFolderThePageNames) {
    auto on = opened("starspeed_studio_systems_picture_folder");
    const auto layout = on.pack.dir() / "layouts/system_view.json";
    auto page = json::parse(slurp(layout));
    page["picture"]["folder"] = "places";
    spill(layout, page.dump(2));
    const auto picture_of = [&](const char* system) {
        for (auto whole = run(on, "system.show", {{"system", system}});
             const auto& one : whole["elsewhere"])
            if (one["what"] == "Its picture")
                return one["file"].get<std::string>();
        return std::string();
    };
    EXPECT_EQ(picture_of("Margin"), "");
    fs::create_directories(on.pack.dir() / "pictures/places");
    fs::copy_file(on.pack.dir() / "pictures/systems/margin.png",
                  on.pack.dir() / "pictures/places/margin.png");
    EXPECT_EQ(picture_of("Margin"), "pictures/places/margin.png");
}

TEST(StudioSystems, AddingOneSaysWhereThePackIsAtFaultWithoutItsPicture) {
    const json args{{"name", "Far Reach"}, {"position", {60, 90, 5}}, {"preview", true}};
    auto plain = opened("starspeed_studio_systems_no_picture", small_flight);
    EXPECT_FALSE(says(run(plain, "system.add", args), "the pack check"));
    auto on = opened("starspeed_studio_systems_picture");
    EXPECT_TRUE(says(run(on, "system.add", args),
                     "Until it is saved as pictures/systems/far_reach.png, the pack "
                     "check says that the pack is at fault."));
}

TEST(StudioShips, AChangeSavedAndUndoneGivesEveryByteBack) {
    auto on = opened("starspeed_studio_ships_bytes");
    const std::string fleets = "rules/fleet_ships.json", ship = "rules/ship.json",
                      world = "rules/fight_world.json", fight = "rules/fight.json",
                      craft = "rules/fight_shape.json", stores = "rules/numbers.json";
    EXPECT_EQ(there_and_back(
                  on, "fleet.set",
                  {{"people", "orrow"}, {"kind", "hammer"}, {"values", {{"heavy.damage", 90}}}},
                  {fleets}),
              1);
    EXPECT_EQ(there_and_back(on, "fleet.set",
                             {{"people", "Sesh"},
                              {"kind", "skiff"},
                              {"values", {{"hull", 1300}, {"dart.cooldown", 8}}}},
                             {fleets}),
              2);
    // (One ship moved leaves the lines of the others.)
    const json two = json::parse(R"([{"kind": "kite", "place": [-2250, 5400, 600]},
                                     {"kind": "kite", "place": [2250, 7000, -500]}])");
    there_and_back(on, "fleet.set_ships", {{"people", "vellid"}, {"size", "small"}, {"ships", two}},
                   {fleets});
    json three = two;
    three.push_back({{"kind", "kite"}, {"place", {0, 9000, 0}}, {"heading", 0}});
    there_and_back(on, "fleet.set_ships", {{"people", "vellid"}, {"size", 2}, {"ships", three}},
                   {fleets});
    there_and_back(
        on, "ship.set",
        {{"values",
          {{"player_mass", 600}, {"gun_speed", 900}, {"tank", 400}, {"power_per_cell", 40}}}},
        {world, fight, stores, ship});
    there_and_back(on, "ship.fit",
                   {{"bay", "power"}, {"parts", {"cell_stack", "cell_stack", "cell_stack"}}},
                   {ship});
    EXPECT_EQ(there_and_back(on, "craft.set",
                             {{"craft", "gnat"}, {"values", {{"damage", 250}, {"accel", 50}}}},
                             {craft}),
              1);
    auto flight = opened("starspeed_studio_ships_bytes_sf", small_flight);
    there_and_back(flight, "fleet.set",
                   {{"people", "raiders"}, {"kind", "raider"}, {"values", {{"mass", 200}}}},
                   {fleets});
    there_and_back(flight, "craft.set", {{"craft", 1}, {"values", {{"damage", 300}}}}, {craft});
}

TEST(StudioShips, TheShipIsShownWithWhatItsPartsComeTo) {
    auto on = opened("starspeed_studio_ships_show");
    const json ship = run(on, "ship.show");
    // (Two cell stacks at the pace of the fights: 180, as the README of the pack says.)
    EXPECT_EQ(ship["comes_to"]["top_speed"], 180);
    EXPECT_EQ(ship["comes_to"]["thrust"], 128);
    EXPECT_EQ(ship["comes_to"]["power"], 72);
    EXPECT_EQ(ship["comes_to"]["gun_damage"], 150);
    EXPECT_EQ(ship["pace"]["pace_percent"], 200);
    EXPECT_EQ(ship["values"]["flight"]["thrust_accel"]["value"], 64);
    EXPECT_EQ(ship["values"]["flight"]["thrust_accel"]["file"], "rules/fight_world.json");
    EXPECT_EQ(ship["values"]["parts"]["power_per_cell"]["value"], 36);
    EXPECT_EQ(ship["values"]["hull"]["hull_low"]["value"], 30);
    const json power = entry_of(ship["bays"], "bay", "power");
    EXPECT_EQ(power["sockets"].size(), 4u);
    EXPECT_EQ(power["sockets"][1]["new_ship"], "cell_stack");
    EXPECT_TRUE(power["sockets"][2]["new_ship"].is_null());

    const json fitted = run(
        on, "ship.fit",
        {{"bay", "power"}, {"parts", {"cell_stack", "cell_stack", "cell_stack", "cell_stack"}}});
    EXPECT_TRUE(says(fitted, "top speed as flown of a new game's ship is now 360. It was 180."));
    EXPECT_TRUE(says(fitted, "The change reaches new games only."));
    EXPECT_EQ(run(on, "ship.show")["comes_to"]["top_speed"], 360);
    const json faster = run(on, "ship.set", {{"values", {{"player_speed_percent", 150}}}});
    EXPECT_TRUE(says(faster, "Games already begun take the change too."));
    EXPECT_TRUE(says(faster, "It was 360."));

    // A pack with no program of its own: the plain rules, and values its files leave out.
    auto flight = opened("starspeed_studio_ships_show_sf", small_flight);
    const json courier = run(flight, "ship.show");
    EXPECT_EQ(courier["comes_to"]["gun_damage"], 350);
    EXPECT_EQ(courier["values"]["body"]["player_radius"]["value"], 256);
    EXPECT_FALSE(courier["values"]["body"]["player_mass"]["there"].get<bool>());
    EXPECT_EQ(courier["values"]["body"]["player_mass"]["value"], 512);
}

TEST(StudioShips, AllShipsAreComparedAsTheyFly) {
    auto on = opened("starspeed_studio_ships_compare");
    const json before = run(on, "ship.compare");
    const json player = entry_of(before["ships"], "ship", "player");
    // (24 units a metre, 8 speed units a unit a frame, 15 frames a second.)
    EXPECT_EQ(player["top_speed"], 180);
    EXPECT_EQ(player["metres_a_second"], 14.1);
    EXPECT_EQ(player["seconds_to_top_speed"], 3);
    const json hammer = entry_of(before["ships"], "ship", "hammer");
    EXPECT_EQ(hammer["of"], "people");
    EXPECT_EQ(hammer["people"], "orrow");
    EXPECT_EQ(hammer["top_speed"], 240);
    EXPECT_EQ(hammer["metres_a_second"], 18.8);
    EXPECT_EQ(hammer["degrees_a_second"], 11.3);
    // (The gun waits in ticks of the fight's clock, sixty a second.)
    EXPECT_EQ(player["weapons"][0]["seconds_between_shots"], 0.4);
    // A craft that hits has a hull of its own (`armed_missile_hull`), another that of its size.
    const json gnat = entry_of(before["ships"], "ship", "gnat");
    EXPECT_EQ(gnat["of"], "craft");
    EXPECT_EQ(gnat["gone_after_damage"], 2);
    EXPECT_EQ(entry_of(before["ships"], "ship", "maul")["gone_after_damage"], 2);
    EXPECT_EQ(entry_of(before["ships"], "ship", "hornet")["gone_after_damage"], 50);
    // A change held is in it, and the comparison changes nothing.
    run(on, "fleet.set",
        {{"people", "orrow"}, {"kind", "hammer"}, {"values", {{"top_speed", 60}}}});
    EXPECT_EQ(entry_of(run(on, "ship.compare")["ships"], "ship", "hammer")["metres_a_second"], 9.4);
    run(on, "undo");
    EXPECT_EQ(run(on, "ship.compare"), before);
}

TEST(StudioShips, AFightThatCannotBeTriedIsRefusedInWords) {
    auto on = opened("starspeed_studio_ships_try");
    EXPECT_TRUE(has(refused(on, "ship.try", json::object()), "against=orrow size=full"));
    EXPECT_TRUE(has(refused(on, "ship.try", {{"against", "nobody"}}), "nobody"));
    EXPECT_TRUE(has(refused(on, "ship.try", {{"against", "warden"}}), "no ships that fight"));
    EXPECT_TRUE(has(refused(on, "ship.try", {{"against", "orrow"}, {"size", 5}}), "from 1 to 4"));
    EXPECT_TRUE(has(refused(on, "ship.try", {{"encounter", "nowhere"}}), "nowhere"));
    EXPECT_FALSE(refused(on, "ship.try", {{"against", "orrow"}, {"encounter", "nowhere"}}).empty());
}

#ifndef _WIN32
TEST(StudioShips, AFightIsTriedOnACopyThatGoesWhenTheGameEnds) {
    auto on = opened("starspeed_studio_ships_tried");
    const fs::path work = on.pack.dir().parent_path();
    const auto game = [&](const std::string& ending) {
        spill(work / "game", "#!/bin/sh\ncp \"$2/rules/fleet_ships.json\" '" + work.string() +
                                 "/seen.json'\nprintf '%s\\n' \"$@\" > '" + work.string() +
                                 "/told'\n" + ending + "\n");
        fs::permissions(work / "game", fs::perms::owner_all);
    };
    on.game = work / "game";
    const auto told = [&] {
        std::vector<std::string> out;
        std::ifstream in(work / "told");
        for (std::string line; std::getline(in, line);)
            out.push_back(line);
        return out;
    };
    game("exit 0");
    run(on, "fleet.set", {{"people", "orrow"}, {"kind", "hammer"}, {"values", {{"hull", 1234}}}});
    run(on, "ship.try", {{"against", "orrow"}, {"size", "full"}});
    auto args = told();
    ASSERT_GE(args.size(), 4u);
    EXPECT_EQ(args[2], "--fight");
    EXPECT_TRUE(args[3].ends_with(":1")) << args[3];
    EXPECT_FALSE(fs::exists(args[1])) << "the copy is left behind";
    EXPECT_EQ(json::parse(slurp(work / "seen.json"))["peoples"]["orrow"]["ships"]["hammer"]["hull"],
              1234);
    EXPECT_NE(slurp(on.pack.dir() / "rules/fleet_ships.json"), slurp(work / "seen.json"));

    run(on, "ship.try", {{"encounter", "last_copies"}});
    args = told();
    ASSERT_GE(args.size(), 4u);
    EXPECT_EQ(args[2], "--encounter");
    EXPECT_EQ(args[3], "last_copies");

    // What a game that fails says is told.
    game("echo 'no such thing'; exit 3");
    const auto why = refused(on, "ship.try", {{"against", "orrow"}});
    EXPECT_TRUE(has(why, "stopped because of an error")) << why;
    EXPECT_TRUE(has(why, "no such thing")) << why;
}
TEST(StudioShips, AskedToEndWhileAFightIsTriedTheGameEndsAndTheCopyGoes) {
    auto on = opened("starspeed_studio_ships_ended");
    const fs::path work = on.pack.dir().parent_path();
    // (A game that stays until it is told to end.)
    spill(work / "game", "#!/bin/sh\nprintf '%s' \"$2\" > '" + work.string() + "/part'\nmv '" +
                             work.string() + "/part' '" + work.string() +
                             "/told'\nexec sleep 60\n");
    fs::permissions(work / "game", fs::perms::owner_all);
    on.game = work / "game";
    std::thread asks([&] {
        for (int i = 0; i < 1500 && !fs::exists(work / "told"); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::raise(SIGTERM);
    });
    const auto began = std::chrono::steady_clock::now();
    const auto why = refused(on, "ship.try", {{"against", "orrow"}});
    asks.join();
    EXPECT_LT(std::chrono::steady_clock::now() - began, std::chrono::seconds(30));
    EXPECT_TRUE(has(why, "was stopped before the game was closed")) << why;
    const auto copy = slurp(work / "told");
    EXPECT_FALSE(copy.empty());
    EXPECT_FALSE(fs::exists(copy)) << "the copy is left behind";
}

TEST(StudioShips, ATemporaryFolderThatIsNotThereOrInThePackIsRefused) {
    auto on = opened("starspeed_studio_ships_tmpdir");
    const char* const held = std::getenv("TMPDIR");
    const auto was = held ? std::optional<std::string>(held) : std::nullopt;
    const auto files = on.pack.files();
    const auto why_with = [&](const fs::path& named) {
        ::setenv("TMPDIR", named.c_str(), 1);
        return refused(on, "ship.try", {{"against", "orrow"}});
    };
    const auto none = why_with(on.pack.dir() / "nowhere");
    const auto inside = why_with(on.pack.dir());
    const auto deeper = why_with(on.pack.dir() / "rules");
    // (Checking a pack with changes held makes a copy too.)
    EXPECT_TRUE(run(on, "ship.set", {{"values", {{"player_speed_percent", 150}}}}).is_object());
    const auto checked = refused(on, "check", json::object());
    if (was)
        ::setenv("TMPDIR", was->c_str(), 1);
    else
        ::unsetenv("TMPDIR");
    EXPECT_TRUE(has(none, "is not there, or is not a folder")) << none;
    EXPECT_TRUE(has(none, "TMPDIR=/tmp")) << none;
    EXPECT_TRUE(has(inside, "is inside the pack")) << inside;
    EXPECT_TRUE(has(deeper, "is inside the pack")) << deeper;
    EXPECT_TRUE(has(checked, "is inside the pack")) << checked;
    EXPECT_EQ(on.pack.files(), files);
}
#endif

TEST(StudioShips, FleetsAreShownAsWrittenAndAsFlown) {
    auto on = opened("starspeed_studio_ships_fleets");
    const json list = run(on, "fleet.list")["peoples"];
    const json orrow = entry_of(list, "people", "orrow");
    EXPECT_EQ(orrow["fleets"][1]["ships"], json({{"hammer", 1}, {"spark", 2}}));
    EXPECT_FALSE(entry_of(list, "people", "warden")["editable"].get<bool>());
    const json shown = run(on, "fleet.show", {{"people", "orrow"}});
    const json hammer = shown["ships"]["hammer"];
    EXPECT_EQ(hammer["top_speed"], 120);
    EXPECT_EQ(hammer["as_flown"]["top_speed"], 240);
    EXPECT_EQ(hammer["as_flown"]["frames_to_top_speed"], 120);
    EXPECT_EQ(hammer["weapons"]["heavy"]["as_flown"]["reach"], 8000);
    EXPECT_EQ(shown["most_in_a_fleet"], json({{"hammer", 1}}));
    EXPECT_EQ(shown["fleets"][1]["ships"][0]["place_as_flown"], json({0, 18000, 0}));
    // (The kites' numbers are flown as they are written.)
    const json kites = run(on, "fleet.show", {{"people", "vellid"}});
    EXPECT_EQ(kites["fleets"][0]["ships"][0]["place_as_flown"], json({-2250, 5400, 600}));
    EXPECT_TRUE(has(refused(on, "fleet.show", {{"people", "warden"}}),
                    "are not in rules/fleet_ships.json"));
}

TEST(StudioShips, AChangeOfAShipSaysWhatItDoes) {
    auto on = opened("starspeed_studio_ships_says");
    const json turns = run(on, "fleet.set",
                           {{"people", "orrow"},
                            {"kind", "hammer"},
                            {"values", {{"turn_rate", 14000}, {"top_speed", 300}}}});
    EXPECT_TRUE(says(turns, "A hammer now turns faster than a skiff."));
    EXPECT_TRUE(says(turns, "A hammer now flies faster than a spark."));
    EXPECT_TRUE(says(turns, "The top speed of the hammer is 300, which is 600 at the pace"));
    EXPECT_TRUE(says(turns, "Games already begun take the change too."));
    EXPECT_TRUE(says(run(on, "fleet.set",
                         {{"people", "orrow"}, {"kind", "hammer"}, {"values", {{"hold_mass", 9}}}}),
                     "The file did not give hold_mass for the hammer before."));
    const json inside = json::parse(R"([{"kind": "skiff", "place": [0, 4000, 0]},
                                        {"kind": "skiff", "place": [100, 4000, 0]}])");
    const json moved =
        run(on, "fleet.set_ships", {{"people", "sesh"}, {"size", "full"}, {"ships", inside}});
    EXPECT_TRUE(says(moved, "ship 2 (skiff) starts inside ship 1 (skiff)"));
    EXPECT_TRUE(says(moved, "of size 2 or larger"));
}

TEST(StudioShips, WhatTheGameWouldNotTakeIsRefusedInWords) {
    auto on = opened("starspeed_studio_ships_refused");
    const auto fleet = [&](const char* people, const json& size, const json& ships) {
        return refused(on, "fleet.set_ships",
                       {{"people", people}, {"size", size}, {"ships", ships}});
    };
    const json hammer{{"kind", "hammer"}, {"place", {0, 9000, 0}}};
    EXPECT_TRUE(has(fleet("orrow", "full", {hammer, hammer}),
                    "Fleet 2 has 2 ships of the kind hammer, and the script of this people takes "
                    "at most 1 of it."));
    EXPECT_TRUE(has(fleet("sesh", 1, json::array({hammer})), "have no ship of the kind hammer"));
    EXPECT_TRUE(has(fleet("sesh", 4, json::array({hammer})), "a whole number from 1 to 3"));
    EXPECT_TRUE(has(fleet("orrow", 1, json::array()), "A fleet has 1 to 16 ships."));
    EXPECT_TRUE(has(fleet("orrow", 1, json::array({{{"kind", "spark"}}})),
                    "Each ship needs kind and place"));
    const auto set = [&](const char* kind, const json& values) {
        return refused(on, "fleet.set", {{"people", "orrow"}, {"kind", kind}, {"values", values}});
    };
    EXPECT_TRUE(has(set("skiff", {{"hull", 9}}), "Their kinds are: hammer, spark."));
    EXPECT_TRUE(has(set("spark", {{"hull", 0}}), "a whole number from 1 to 32767"));
    EXPECT_TRUE(has(set("spark", {{"colour", 1}}), "Its values are: hull, radius,"));
    EXPECT_TRUE(has(set("spark", json::object()), "Give at least one value"));
    // (The script aims by the speed of the shot, and says so.)
    EXPECT_TRUE(has(set("spark", {{"light.speed", 0}}), "needs a speed of its own"));
    const auto ship = [&](const json& values) {
        return refused(on, "ship.set", {{"values", values}});
    };
    EXPECT_TRUE(has(ship({{"player_top_speed", 90}}), "player_speed_percent, which is 125 now"));
    EXPECT_TRUE(has(ship({{"colour", 1}}), "The ship has no value named colour."));
    EXPECT_TRUE(has(ship({{"player_mass", 0}}), "must be a whole number from 1 to 65535"));
    EXPECT_TRUE(has(refused(on, "ship.fit", {{"bay", "power"}, {"parts", {"spin_coil"}}}),
                    "Socket 1 of the bay power takes cell_stack"));
    EXPECT_TRUE(has(refused(on, "ship.fit", {{"bay", "cellar"}, {"parts", json::array()}}),
                    "Its bays are: drive, lance, screens, power, eyes."));
    EXPECT_TRUE(has(refused(on, "craft.set", {{"craft", "bee"}, {"values", {{"damage", 1}}}}),
                    "Its craft are: maul, gnat, hornet"));
    EXPECT_FALSE(on.pack.unsaved());
    // A preview changes nothing.
    const json preview = run(
        on, "fleet.set",
        {{"people", "orrow"}, {"kind", "spark"}, {"values", {{"hull", 1000}}}, {"preview", true}});
    EXPECT_EQ(preview["changes"][0]["was"], 1100);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioShips, AFullFleetIsTheSecondAndJourneysMeetNoLargerOne) {
    auto on = opened("starspeed_studio_ships_sizes");
    const auto fleet = [](int ships) {
        json out = json::array();
        for (int i = 0; i < ships; ++i)
            out.push_back({{"kind", "skiff"}, {"place", {3000 * i, 9000, 0}}});
        return out;
    };
    const auto set = [&](const json& size, int ships) {
        return run(on, "fleet.set_ships",
                   {{"people", "sesh"}, {"size", size}, {"ships", fleet(ships)}});
    };
    const auto journeys = "Journeys meet only the first two fleets, small and full.";
    EXPECT_FALSE(says(set("full", 4), journeys));
    EXPECT_FALSE(says(run(on, "fleet.show", {{"people", "sesh"}}), journeys));
    EXPECT_TRUE(says(set(3, 5), std::string(journeys) + " Fleet 3 comes only in a fight"));
    EXPECT_TRUE(says(set(3, 6), journeys));
    // (Full is still the second, now that there is a third.)
    EXPECT_EQ(set("full", 2)["changes"][0]["at"], "peoples/sesh/fleets/1");
    const json shown = run(on, "fleet.show", {{"people", "sesh"}});
    EXPECT_TRUE(says(shown, journeys));
    EXPECT_EQ(shown["fleets"][1]["ships"].size(), 2u);
    EXPECT_EQ(shown["fleets"][2]["ships"].size(), 6u);
}

TEST(StudioShips, AModelTheListDoesNotHaveIsRefused) {
    auto on = opened("starspeed_studio_ships_models");
    const auto set = [&](const json& values) {
        return refused(on, "fleet.set",
                       {{"people", "orrow"}, {"kind", "spark"}, {"values", values}});
    };
    EXPECT_TRUE(has(set({{"model", 258}}),
                    "The model of the ship spark is 258, and models/fleet.hammers.json has no such "
                    "model. It has 2 models, so the number must be from 256 to 257."));
    EXPECT_TRUE(
        has(set({{"light.model", 26}}),
            "The model of the weapon light of the ship spark is 26, and models/ships.json"));
    EXPECT_FALSE(on.pack.unsaved());
    run(on, "fleet.set",
        {{"people", "orrow"}, {"kind", "spark"}, {"values", {{"model", 256}, {"hull", 900}}}});
}

TEST(StudioShips, WhatAFileLeavesOutIsShownAsTheGameHasIt) {
    auto on = opened("starspeed_studio_ships_left_out", small_flight);
    const json values = run(on, "ship.show")["values"];
    for (const auto& [group, all] : values.items())
        for (const auto& [name, value] : all.items())
            EXPECT_FALSE(value["value"].is_null()) << group << " " << name;
    EXPECT_EQ(values["gun"]["gun_speed"]["value"], 300);
    EXPECT_FALSE(values["gun"]["gun_speed"]["there"].get<bool>());
    EXPECT_EQ(values["stores"]["craft_store"]["value"], 10);
    auto ebb = opened("starspeed_studio_ships_left_out_ebb");
    for (auto* const pack : {&on, &ebb})
        for (auto whole = run(*pack, "craft.show"); const auto& craft : whole["craft"])
            for (const auto& [name, value] : craft["values"].items())
                if (name != "launch_at") { // (a place under the ship that depends on the craft)
                    EXPECT_FALSE(value["value"].is_null()) << craft["craft"] << " " << name;
                }
    const json dart = run(on, "craft.show")["craft"][0]["values"];
    EXPECT_EQ(dart["turn_rate"]["value"], 12288) << "missile_turn_rate";
    EXPECT_EQ(dart["top_speed"]["value"], dart["speed"]["value"]);
    EXPECT_EQ(dart["model"]["value"], 2);
}

TEST(StudioShips, EnginesAtTheirLimitsAreShownAsFlown) {
    auto on = opened("starspeed_studio_ships_engines");
    const json fast = run(on, "fleet.set",
                          {{"people", "orrow"},
                           {"kind", "spark"},
                           {"values", {{"top_speed", 20000}, {"accel", 1000}}}});
    EXPECT_TRUE(says(fast, "The acceleration of the spark is 1000, which is 1638 at the pace"));
    const json flown = run(on, "fleet.show", {{"people", "orrow"}})["ships"]["spark"]["as_flown"];
    EXPECT_EQ(flown["top_speed"], 32767);
    EXPECT_EQ(flown["accel"], 1638);
    EXPECT_EQ(flown["frames_to_top_speed"], 21);
    const auto thrust = [&](int accel) {
        return run(on, "fleet.set",
                   {{"people", "orrow"}, {"kind", "spark"}, {"values", {{"accel", accel}}}});
    };
    // (What its behaviour needs it keeps, so it is given one first that needs nothing.)
    EXPECT_TRUE(
        has(refused(on, "fleet.set",
                    {{"people", "orrow"}, {"kind", "spark"}, {"values", {{"accel", 0}}}}),
            "The behaviour \"Escort another ship\" (ebb.escort) needs engines, and the ship "
            "\"spark\" of \"orrow\" has none: its accel is 0."));
    run(on, "fleet.set_behaviour",
        {{"people", "orrow"}, {"kind", "spark"}, {"behaviour", "ebb.hold_station"}});
    EXPECT_TRUE(says(thrust(0), "The spark no longer flies by thrust, because its accel is 0."));
    EXPECT_TRUE(says(thrust(4), "The spark now flies by thrust."));
    EXPECT_TRUE(says(run(on, "ship.set", {{"values", {{"thrust_accel", 0}}}}),
                     "A new game's ship no longer flies by thrust, because thrust_accel is 0."));
    EXPECT_TRUE(says(run(on, "ship.set", {{"values", {{"thrust_accel", 64}}}}),
                     "A new game's ship now flies by thrust. Its thrust as flown is 128."));
}

// ---- how the ships behave
// ------------------------------------------------------------------------

const std::string ships_file = "rules/fleet_ships.json";

TEST(StudioBehaviours, TheListTellsEachWithItsNeedsAndWhoHasIt) {
    auto on = opened("starspeed_studio_behaviours_list");
    const json all = run(on, "behaviour.list")["behaviours"];
    EXPECT_EQ(all.size(), 4u);
    const json dart = entry_of(all, "name", "ebb.circle_and_dart");
    EXPECT_EQ(dart["title"], "Circle, then dart in");
    EXPECT_EQ(dart["ships"], json::array({"sesh/skiff"}));
    EXPECT_EQ(dart["needs"].size(), 3u);
    const json shown = run(on, "behaviour.show", {{"behaviour", "ebb.circle_and_dart"}});
    const json gap = entry_of(shown["values"], "name", "circle_gap");
    EXPECT_EQ(gap["default"], 2600);
    EXPECT_EQ(gap["unit"], "distance");
    EXPECT_TRUE(has(shown["ships_that_cannot"]["vellid/kite"].get<std::string>(),
                    "needs engines, and the ship \"kite\" of \"vellid\" has none"));
    EXPECT_TRUE(has(refused(on, "behaviour.show", {{"behaviour", "ebb.dance"}}),
                    "The pack has no behaviour named ebb.dance. It has: ebb.charge_and_pass"));
    // (Every value a script gives has words, and its unit is one the studio knows.)
    for (const char* const pack : {"games/long_ebb", small_flight}) {
        auto own = opened("starspeed_studio_behaviours_all", pack);
        for (auto whole = run(own, "behaviour.list"); const auto& one : whole["behaviours"]) {
            EXPECT_FALSE(one["title"].empty());
            EXPECT_FALSE(one["ships"].empty()) << one["name"];
        }
    }
}

TEST(StudioBehaviours, AValueIsSetAndUndoneByteForByteAndSaidAsFlown) {
    auto on = opened("starspeed_studio_behaviours_value");
    const auto skiff = [](const json& values) {
        return json{{"people", "sesh"}, {"kind", "skiff"}, {"values", values}};
    };
    EXPECT_EQ(
        there_and_back(on, "fleet.set_behaviour", skiff({{"circle_gap", 3000}}), {ships_file}), 1);
    const json wide = run(on, "fleet.set_behaviour", skiff({{"circle_gap", 3000}}));
    EXPECT_TRUE(says(wide, "The value \"Circles at\" (circle_gap) of the skiff is 3000, which is "
                           "6000 at the pace of the fights."));
    json shown = run(on, "fleet.show", {{"people", "sesh"}})["ships"]["skiff"]["behaviour"];
    EXPECT_EQ(shown["values"]["circle_gap"], 3000);
    EXPECT_EQ(shown["values"]["break_gap"], 1400);
    EXPECT_EQ(shown["as_flown"]["circle_gap"], 6000);
    EXPECT_FALSE(shown.contains("notes"));

    // What does not go together is said, once, whatever brings it about.
    const json odd = run(on, "fleet.set_behaviour", skiff({{"break_gap", 3200}}));
    EXPECT_TRUE(says(odd, "It breaks off at 3200 and circles at 3000"));
    EXPECT_FALSE(says(run(on, "fleet.set_behaviour", skiff({{"dart_speed", 60}})), "breaks off"));
    EXPECT_TRUE(
        says(run(on, "fleet.set",
                 {{"people", "sesh"}, {"kind", "skiff"}, {"values", {{"dart.reach", 500}}}}),
             "About the skiff: Its weapon reaches 500"));

    // The usual value need not be in the file: null or the value itself takes it out again.
    run(on, "fleet.set_behaviour", skiff({{"break_gap", nullptr}, {"dart_speed", 75}}));
    run(on, "fleet.set_behaviour", skiff({{"circle_gap", nullptr}}));
    run(on, "save");
    const json file = json::parse(slurp(on.pack.dir() / ships_file));
    EXPECT_EQ(file["peoples"]["sesh"]["ships"]["skiff"]["behaviour"],
              (json{{"name", "ebb.circle_and_dart"}, {"version", 1}}));

    EXPECT_TRUE(has(refused(on, "fleet.set_behaviour", skiff({{"circle_gap", 20001}})),
                    "and it must be a whole number from 0 to 20000, for example 2600."));
    EXPECT_TRUE(has(refused(on, "fleet.set_behaviour", skiff({{"gap", 1}})),
                    "has no value named gap. Its values are: weapon, fire_within, circle_gap"));
    EXPECT_TRUE(has(refused(on, "fleet.set_behaviour", {{"people", "sesh"}, {"kind", "skiff"}}),
                    "Say what to change"));
}

TEST(StudioBehaviours, AShipIsGivenAnotherBehaviourOnlyWhereItHasWhatThatNeeds) {
    auto on = opened("starspeed_studio_behaviours_swap");
    const auto give = [](const char* people, const char* kind, const char* behaviour) {
        return json{{"people", people}, {"kind", kind}, {"behaviour", behaviour}};
    };
    const auto before = slurp(on.pack.dir() / ships_file);
    EXPECT_TRUE(
        has(refused(on, "fleet.set_behaviour", give("vellid", "kite", "ebb.circle_and_dart")),
            "needs engines, and the ship \"kite\" of \"vellid\" has none: its top_speed is "
            "0. Give it a top_speed above 0, or choose another behaviour for it. Nothing was "
            "written."));
    EXPECT_TRUE(has(refused(on, "fleet.set_behaviour", give("sesh", "skiff", "ebb.escort")),
                    "needs another kind of ship to go with, and \"sesh\" has no other"));
    EXPECT_TRUE(has(refused(on, "fleet.set_behaviour", give("orrow", "hammer", "ebb.escort")),
                    "the ships follow each other in a ring"));
    EXPECT_TRUE(has(refused(on, "fleet.set_behaviour", give("orrow", "hammer", "ebb.dance")),
                    "The pack has no behaviour named ebb.dance."));
    run(on, "save");
    EXPECT_EQ(slurp(on.pack.dir() / ships_file), before);

    there_and_back(on, "fleet.set_behaviour", give("sesh", "skiff", "ebb.charge_and_pass"),
                   {ships_file});
    // Its values are the new behaviour's own usual ones: none of the old goes over.
    run(on, "fleet.set_behaviour",
        {{"people", "sesh"}, {"kind", "skiff"}, {"values", {{"run_after", 2}}}});
    const json swapped =
        run(on, "fleet.set_behaviour", give("sesh", "skiff", "ebb.charge_and_pass"));
    EXPECT_TRUE(says(swapped, "The skiff now has the behaviour \"Charge, then pass\" "
                              "(ebb.charge_and_pass, version 1). It had \"Circle, then dart in\""));
    EXPECT_EQ(run(on, "fleet.show",
                  {{"people", "sesh"}})["ships"]["skiff"]["behaviour"]["values"]["run_after"],
              0);
}

TEST(StudioBehaviours, AKindThatAnotherFollowsMayNotBeMoreThanOnceInAFleet) {
    auto on = opened("starspeed_studio_behaviours_leader");
    // The hammer is let go of its escort, which then could be followed itself.
    run(on, "fleet.set_behaviour",
        {{"people", "orrow"}, {"kind", "spark"}, {"behaviour", "ebb.circle_and_dart"}});
    const auto why =
        refused(on, "fleet.set_behaviour",
                {{"people", "orrow"}, {"kind", "hammer"}, {"behaviour", "ebb.escort"}});
    EXPECT_TRUE(has(why, "Fleet 1 has 2 ships of the kind spark, and the script of this people "
                         "takes at most 1 of it."))
        << why;
    EXPECT_TRUE(has(why, "Nothing was written."));
}

TEST(StudioBehaviours, WhereThereAreSeveralWeaponsOneIsNamed) {
    auto on = opened("starspeed_studio_behaviours_weapons");
    const auto path = on.pack.dir() / ships_file;
    json file = json::parse(slurp(path));
    auto& weapons = file["peoples"]["sesh"]["ships"]["skiff"]["weapons"];
    weapons["lamp"] = weapons["dart"];
    file["peoples"]["sesh"]["ships"]["skiff"]["behaviour"]["values"] = {{"weapon", "lamp"}};
    spill(path, file.dump(2));
    const json swapped =
        run(on, "fleet.set_behaviour",
            {{"people", "sesh"}, {"kind", "skiff"}, {"behaviour", "ebb.charge_and_pass"}});
    EXPECT_TRUE(says(swapped, "There are several to choose from for \"Fires\" (weapon), and it was "
                              "set to dart."));
    run(on, "fleet.set_behaviour",
        {{"people", "sesh"}, {"kind", "skiff"}, {"values", {{"weapon", "lamp"}}}});
    EXPECT_TRUE(
        has(refused(on, "fleet.set_behaviour",
                    {{"people", "sesh"}, {"kind", "skiff"}, {"values", {{"weapon", nullptr}}}}),
            "has several to choose from: dart, lamp. Say which with the value"));
}

TEST(StudioBehaviours, ANewerVersionIsTakenOnlyWhereItIsAskedFor) {
    auto on = opened("starspeed_studio_behaviours_version", small_flight);
    const auto file = on.pack.dir() / "scripts/behaviours/close_and_hold.lua";
    auto text = slurp(file);
    const auto replace = [&](const std::string& was, const std::string& now) {
        const auto at = text.find(was);
        ASSERT_NE(at, std::string::npos) << was;
        text.replace(at, was.size(), now);
    };
    const auto first = text;
    replace("version = 1", "version = 2");
    replace("default = 250", "default = 900");
    text = first + text;
    spill(file, text);
    const auto now = [&] {
        return run(on, "fleet.show", {{"people", "raiders"}})["ships"]["raider"]["behaviour"];
    };
    EXPECT_EQ(now()["values"]["stand_off"], 250);
    const json raider{{"people", "raiders"}, {"kind", "raider"}};
    json tuned = raider;
    tuned["values"] = {{"fire_within", 900}};
    run(on, "fleet.set_behaviour", tuned);
    EXPECT_EQ(now()["version"], 1);
    json newer = raider;
    newer["version"] = 2;
    run(on, "fleet.set_behaviour", newer);
    EXPECT_EQ(now()["version"], 2);
    EXPECT_EQ(now()["values"]["stand_off"], 900);
}

// ---- behaviours made of phases
// ------------------------------------------------------------------------

/// One made for the skiff.
json jab_for_the_skiff(studio::studio_session& on) {
    return run(on, "behaviour.new",
               {{"title", "Jab & run"}, {"people", "sesh"}, {"kind", "skiff"}});
}
json built_shown(studio::studio_session& on, const std::string& name = "built.jab_run") {
    return run(on, "behaviour.show", {{"behaviour", name}});
}

TEST(StudioBuiltBehaviours, OneIsMadeGivenToAShipAndUndoneByteForByte) {
    auto on = opened("starspeed_studio_built_new");
    there_and_back(on, "behaviour.new", {{"title", "Jab"}}, {ships_file});
    const json made = jab_for_the_skiff(on);
    EXPECT_TRUE(says(made, "The behaviour \"Jab & run\" (built.jab_run) was made."));
    EXPECT_TRUE(says(made, "The skiff has it now, in every fight."));
    EXPECT_FALSE(says(made, "About the skiff")) << "the usual one has nothing odd about it";
    const json shown = built_shown(on);
    ASSERT_EQ(shown["phases"].size(), 3u);
    EXPECT_EQ(shown["phases"][0]["do"], "approach");
    EXPECT_EQ(shown["ships"], json::array({"sesh/skiff"}));
    EXPECT_TRUE(shown["notes"].empty());
    EXPECT_TRUE(has(shown["in_words"][0].get<std::string>(), "When the gap to the player's ship"));
    // The values the skiff had were the other behaviour's.
    EXPECT_EQ(run(on, "fleet.show", {{"people", "sesh"}})["ships"]["skiff"]["behaviour"]["name"],
              "built.jab_run");
    // Another of the same title has a name of its own.
    EXPECT_TRUE(says(run(on, "behaviour.new", {{"title", "Jab & run"}, {"copy", "jab_run"}}),
                     "(built.jab_run_2)"));
    EXPECT_EQ(built_shown(on, "built.jab_run_2")["phases"], built_shown(on)["phases"]);
    // The ships' own form takes and leaves it as any other.
    run(on, "fleet.set_behaviour",
        {{"people", "sesh"}, {"kind", "skiff"}, {"behaviour", "ebb.circle_and_dart"}});
    run(on, "fleet.set_behaviour",
        {{"people", "sesh"}, {"kind", "skiff"}, {"behaviour", "built.jab_run"}});
}

TEST(StudioBuiltBehaviours, ItsPhasesAreChangedAddedMovedAndTakenOut) {
    auto on = opened("starspeed_studio_built_phases");
    jab_for_the_skiff(on);
    run(on, "save");
    const json it{{"behaviour", "built.jab_run"}};
    const auto with = [&](json args) {
        args.update(it);
        return args;
    };
    const auto names = [&] {
        std::vector<std::string> out;
        for (auto whole = built_shown(on); const auto& one : whole["phases"])
            out.push_back(one["name"]);
        return out;
    };
    using list = std::vector<std::string>;
    there_and_back(on, "behaviour.set_phase",
                   with({{"phase", "close_in"}, {"values", {{"speed", 60}}}}), {ships_file});
    there_and_back(on, "behaviour.add_phase", with({{"do", "dart"}}), {ships_file});
    there_and_back(on, "behaviour.move_phase", with({{"phase", 3}, {"to", 1}}), {ships_file});
    there_and_back(on, "behaviour.remove_phase", with({{"phase", "hold_off"}}), {ships_file});
    there_and_back(
        on, "behaviour.set_ends",
        with({{"ends", json::parse(R"([{"when":"hull_under","value":30,"go":"break_away"}])")}}),
        {ships_file});
    there_and_back(on, "behaviour.set", with({{"title", "Peck"}, {"about", "It pecks."}}),
                   {ships_file});

    run(on, "behaviour.set_phase", with({{"phase", 1}, {"values", {{"speed", 60}}}}));
    EXPECT_EQ(built_shown(on)["phases"][0]["values"], json({{"speed", 60}}));
    // The usual value need not be in the file.
    run(on, "behaviour.set_phase", with({{"phase", 1}, {"values", {{"speed", 100}}}}));
    EXPECT_FALSE(built_shown(on)["phases"][0].contains("values"));

    EXPECT_TRUE(says(run(on, "behaviour.add_phase", with({{"do", "run"}, {"name", "flee"}})),
                     "What led from the last phase to the first still does."));
    EXPECT_EQ(built_shown(on)["phases"][2]["ends"][0]["go"], "close_in");
    run(on, "behaviour.set_ends",
        with({{"ends", json::parse(R"([{"when":"hull_under","value":30,"go":"flee"}])")}}));
    // A name goes with whatever leads to it, and what led to a phase taken out leads on.
    run(on, "behaviour.set_phase", with({{"phase", "flee"}, {"name", "leave"}}));
    EXPECT_EQ(built_shown(on)["always"][0]["go"], "leave");
    EXPECT_EQ(names(), (list{"close_in", "hold_off", "break_away", "leave"}));
    run(on, "behaviour.move_phase", with({{"phase", "leave"}, {"to", 2}}));
    EXPECT_EQ(names(), (list{"close_in", "leave", "hold_off", "break_away"}));
    EXPECT_TRUE(says(run(on, "behaviour.remove_phase", with({{"phase", "leave"}})),
                     "What led to leave leads to hold_off now"));
    EXPECT_EQ(built_shown(on)["always"][0]["go"], "hold_off");
    // Another kind has its own values, and its name goes with it.
    run(on, "behaviour.set_phase", with({{"phase", "hold_off"}, {"do", "circle"}}));
    EXPECT_EQ(names(), (list{"close_in", "circle", "break_away"}));
    EXPECT_EQ(built_shown(on)["always"][0]["go"], "circle");

    const auto refuses = [&](const std::string& command, const json& args, const char* words) {
        const auto before = built_shown(on);
        EXPECT_TRUE(has(refused(on, command, with(args)), words)) << words;
        EXPECT_EQ(built_shown(on), before);
    };
    refuses("behaviour.set_phase", {{"phase", 1}, {"values", {{"speed", 0}}}},
            "must be a whole number from 1 to 100, for example 100. Nothing was written.");
    refuses("behaviour.set_phase", {{"phase", 9}, {"name", "x"}}, "has no phase 9. Its phases are");
    refuses("behaviour.set_phase", {{"phase", 1}, {"name", "circle"}}, "are named \"circle\"");
    refuses("behaviour.set_phase", {{"phase", 1}}, "Say what to change of the phase");
    refuses("behaviour.add_phase", {{"do", "wait"}}, "A phase must do one of: approach, circle");
    refuses("behaviour.move_phase", {{"phase", 1}, {"to", 4}}, "a whole number from 1 to 3");
    refuses("behaviour.set_ends",
            {{"phase", 1}, {"ends", json::parse(R"([{"when":"rammed","go":"x"}])")}},
            "there is no phase of that name");
    refuses("behaviour.remove", json::object(), "because ships have it: sesh/skiff");
    EXPECT_TRUE(has(refused(on, "behaviour.set_phase",
                            {{"behaviour", "ebb.escort"}, {"phase", 1}, {"name", "x"}}),
                    "is written in a script"));

    run(on, "fleet.set_behaviour",
        {{"people", "sesh"}, {"kind", "skiff"}, {"behaviour", "ebb.circle_and_dart"}});
    run(on, "save");
    there_and_back(on, "behaviour.remove", it, {ships_file});
    run(on, "behaviour.remove", it);
    run(on, "save");
    EXPECT_FALSE(json::parse(slurp(on.pack.dir() / ships_file)).contains("behaviours"));
}

TEST(StudioBuiltBehaviours, WhatNeverFiresOrNeverEndsIsWarnedOfOnce) {
    auto on = opened("starspeed_studio_built_odd");
    jab_for_the_skiff(on);
    const auto phase = [&](const char* name, const json& values) {
        return run(on, "behaviour.set_phase",
                   {{"behaviour", "built.jab_run"}, {"phase", name}, {"values", values}});
    };
    const auto ends = [&](const char* name, const char* text) {
        return run(on, "behaviour.set_ends",
                   {{"behaviour", "built.jab_run"}, {"phase", name}, {"ends", json::parse(text)}});
    };
    EXPECT_TRUE(
        says(ends("hold_off", "[]"), "About the skiff: Nothing ends the phase \"hold off\""));
    EXPECT_TRUE(says(ends("hold_off", R"([{"when": "nearer_than", "value": 300}])"),
                     "that comes true only if the player's ship comes to it."));
    ends("hold_off", R"([{"when": "after", "value": 120}])");
    phase("close_in", {{"fires", false}});
    EXPECT_TRUE(
        says(phase("hold_off", {{"fires", false}}),
             "The ship never fires, because no phase has it fire. The fight may never end."));
    EXPECT_FALSE(says(phase("break_away", {{"speed", 90}}), "never fires")) << "it was said";
    phase("hold_off", {{"fires", true}});
    EXPECT_TRUE(says(phase("hold_off", {{"gap", 9000}}), "so it never fires there."));
    phase("hold_off", {{"gap", nullptr}});
    EXPECT_TRUE(
        says(ends("close_in", R"([{"when": "nearer_than", "value": 1500, "go": "break_away"}])"),
             "Nothing leads to the phase \"hold off\", so the ship never does it."));
    EXPECT_FALSE(built_shown(on)["notes"].empty());
}

TEST(StudioBuiltBehaviours, AFightWithoutShotsOrEndIsWarnedOfHoweverItsPhasesAreEnded) {
    auto on = opened("starspeed_studio_built_endless");
    const auto made = [&](const char* phases, const char* always = "[]") {
        const json done = run(on, "behaviour.new",
                              {{"title", "Odd"},
                               {"people", "sesh"},
                               {"kind", "skiff"},
                               {"phases", json::parse(phases)},
                               {"always", json::parse(always)}});
        const auto told = done["says"].dump();
        run(on, "undo");
        return told;
    };
    const auto off = made(R"([
        {"name": "near", "do": "approach", "ends": [{"when": "after", "value": 1}]},
        {"name": "off", "do": "break_away", "ends": [{"when": "farther_than", "value": 40000}]}])");
    EXPECT_TRUE(has(off, "ends after 1 frame, ")) << off;
    EXPECT_TRUE(has(off, "The ship has no other phase to fire in. The fight may never end."))
        << off;
    EXPECT_TRUE(has(off, "it flies off until it is farther than 40000 units away, so it is seldom "
                         "near. The fight may never end."))
        << off;
    const char* const last = R"([
        {"name": "near", "do": "approach", "ends": [{"when": "nearer_than", "value": 900}]},
        {"name": "off", "do": "break_away"}])";
    const auto gone = made(last);
    EXPECT_TRUE(has(gone, "for the rest of the fight. The fight may never end.")) << gone;
    // (What ends any phase ends that one too.)
    const auto back = made(last, R"([{"when": "farther_than", "value": 5000, "go": "near"}])");
    EXPECT_FALSE(has(back, "rest of the fight")) << back;
    const auto runs = made(R"([
        {"name": "near", "do": "approach", "ends": [{"when": "nearer_than", "value": 900}]},
        {"name": "off", "do": "break_away", "ends": [{"when": "after", "value": 40}]},
        {"name": "flee", "do": "run"}])",
                           R"([{"when": "after", "value": 1, "go": "flee"}])");
    EXPECT_TRUE(has(runs, "From any phase the ship runs after 1 frame, so the fight is over almost "
                          "as it begins."))
        << runs;
}

TEST(StudioBuiltBehaviours, AShipKeepsOnlyTheValuesItsPhasesStillTake) {
    auto on = opened("starspeed_studio_built_follow");
    run(on, "behaviour.new",
        {{"title", "Beside"},
         {"people", "orrow"},
         {"kind", "spark"},
         {"phases",
          json::parse(
              R"([{"name":"beside","do":"keep_formation"},{"name":"alone","do":"hold_off"}])")}});
    const auto spark = [&] {
        return run(on, "fleet.show", {{"people", "orrow"}})["ships"]["spark"]["behaviour"];
    };
    EXPECT_EQ(spark()["values"]["follow"], "hammer");
    run(on, "behaviour.remove_phase", {{"behaviour", "built.beside"}, {"phase", "beside"}});
    EXPECT_FALSE(spark()["values"].contains("follow"));
    // A people with one kind of ship has nobody to go with.
    EXPECT_TRUE(
        has(refused(on, "behaviour.new",
                    {{"title", "Beside"},
                     {"people", "sesh"},
                     {"kind", "skiff"},
                     {"phases", json::parse(R"([{"name":"beside","do":"keep_formation"}])")}}),
            "Nothing was written."));
    // A ship without engines can have only one that holds off.
    run(on, "behaviour.new", {{"title", "Watch"}, {"people", "vellid"}, {"kind", "kite"}});
    EXPECT_EQ(built_shown(on, "built.watch")["phases"].size(), 1u);
    EXPECT_TRUE(has(refused(on, "behaviour.add_phase", {{"behaviour", "watch"}, {"do", "circle"}}),
                    "needs engines"));
}

TEST(StudioBuiltBehaviours, WhatThereIsIsToldAndEachOfItCanBeAdded) {
    auto on = opened("starspeed_studio_built_told");
    const json all = run(on, "behaviour.phases");
    EXPECT_EQ(all["phases"].size(), 7u);
    EXPECT_EQ(all["ends"].size(), 8u);
    run(on, "behaviour.new", {{"title", "All"}});
    for (const auto& one : all["phases"])
        run(on, "behaviour.add_phase", {{"behaviour", "all"}, {"do", one["do"]}});
    EXPECT_EQ(built_shown(on, "built.all")["phases"].size(), 10u);
    // Where nothing flies by behaviours there is nothing to give one to.
    auto small = opened("starspeed_studio_built_small", small_flight);
    run(small, "behaviour.new", {{"title", "Jab"}, {"people", "raiders"}, {"kind", "raider"}});
}

TEST(StudioBehaviours, AShipAScriptFliesItselfIsToldAndLeftAlone) {
    auto on = opened("starspeed_studio_behaviours_scripted", small_flight);
    const auto path = on.pack.dir() / ships_file;
    json file = json::parse(slurp(path));
    file["peoples"]["raiders"]["ships"]["raider"].erase("behaviour");
    spill(path, file.dump(2));
    spill(on.pack.dir() / "scripts/raiders.lua",
          slurp(fs::path(STARSPEED_SOURCE_DIR) /
                "tests/fixtures/fleet_scripts/small_flight_raiders.lua"));
    fs::remove_all(on.pack.dir() / "scripts/behaviours");
    EXPECT_EQ(run(on, "fleet.show", {{"people", "raiders"}})["ships"]["raider"]["behaviour"],
              "written in the pack's script");
    EXPECT_TRUE(says(run(on, "behaviour.list"), "written in its script"));
    EXPECT_TRUE(
        has(refused(on, "fleet.set_behaviour",
                    {{"people", "raiders"}, {"kind", "raider"}, {"values", {{"stand_off", 100}}}}),
            "What the raider does is written in the pack's script"));
    run(on, "fleet.set", {{"people", "raiders"}, {"kind", "raider"}, {"values", {{"hull", 90}}}});
}

TEST(StudioBehaviours, AFileThatCannotBeReadIsNamedAndStopsNothingElse) {
    for (const std::string text : {"fight.object(0).speed = 3\n", "this is not lua\n"}) {
        auto on = opened("starspeed_studio_behaviours_wrong", small_flight);
        spill(on.pack.dir() / "scripts/behaviours/other.lua", text);
        const std::string named = "The studio cannot read the behaviours of "
                                  "scripts/behaviours/other.lua. A file there may only register";
        const json all = run(on, "behaviour.list");
        EXPECT_TRUE(says(all, named)) << all;
        EXPECT_EQ(all["behaviours"].size(), 1u);
        const json raider{{"people", "raiders"}, {"kind", "raider"}};
        const json shown = run(on, "fleet.show", {{"people", "raiders"}});
        EXPECT_TRUE(says(shown, named));
        EXPECT_EQ(shown["ships"]["raider"]["behaviour"]["values"]["stand_off"], 250);
        json hull = raider;
        hull["values"] = {{"hull", 90}};
        run(on, "fleet.set", hull);
        json nearer = raider;
        nearer["values"] = {{"stand_off", 200}};
        run(on, "fleet.set_behaviour", nearer);
        // (What a ship's behaviour needs is still kept.)
        json still = raider;
        still["values"] = {{"top_speed", 0}};
        EXPECT_TRUE(has(refused(on, "fleet.set", still), "needs engines"));
    }
}

/// Gives the pack a script that flies its ships itself, whatever behaviours the files have. (One
/// that flies them by behaviours does not start where they are wrong, and no command goes then.)
void with_old_script(const studio::studio_session& on, const char* script, const char* old) {
    spill(on.pack.dir() / script,
          slurp(fs::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/fleet_scripts" / old));
}

TEST(StudioBehaviours, WhereTheShipsOwnFileCannotBeReadItsNumbersCanStillBeChanged) {
    auto on = opened("starspeed_studio_behaviours_own_wrong", small_flight);
    with_old_script(on, "scripts/raiders.lua", "small_flight_raiders.lua");
    spill(on.pack.dir() / "scripts/behaviours/close_and_hold.lua", "this is not lua\n");
    const json own = run(on, "fleet.show", {{"people", "raiders"}})["ships"]["raider"]["behaviour"];
    EXPECT_FALSE(own.contains("values"));
    EXPECT_TRUE(has(own["wrong"].get<std::string>(), "which the pack's scripts do not register"));
    EXPECT_TRUE(has(own["wrong"].get<std::string>(), "The studio cannot read the behaviours of"));
    run(on, "fleet.set", {{"people", "raiders"}, {"kind", "raider"}, {"values", {{"hull", 90}}}});
}

TEST(StudioBehaviours, AFolderOfThatNameIsNothingToAPackWhoseShipsHaveNone) {
    auto on = opened("starspeed_studio_behaviours_unused", small_flight);
    with_old_script(on, "scripts/raiders.lua", "small_flight_raiders.lua");
    const auto path = on.pack.dir() / ships_file;
    json file = json::parse(slurp(path));
    file["peoples"]["raiders"]["ships"]["raider"].erase("behaviour");
    spill(path, file.dump(2));
    spill(on.pack.dir() / "scripts/behaviours/close_and_hold.lua", "fight.object(0).speed = 3\n");
    const json shown = run(on, "fleet.show", {{"people", "raiders"}});
    EXPECT_EQ(shown["ships"]["raider"]["behaviour"], "written in the pack's script");
    EXPECT_FALSE(says(shown, "cannot read"));
    EXPECT_FALSE(says(run(on, "fleet.set",
                          {{"people", "raiders"}, {"kind", "raider"}, {"values", {{"hull", 90}}}}),
                      "cannot read"));
}

TEST(StudioBehaviours, AShipThatCannotBehaveAsItSaysIsPutRightWhateverElseIsWrong) {
    auto on = opened("starspeed_studio_behaviours_put_right");
    with_old_script(on, "scripts/fights.lua", "long_ebb_fights.lua");
    const auto path = on.pack.dir() / ships_file;
    json file = json::parse(slurp(path));
    for (const char* const kind : {"hammer", "spark"})
        file["peoples"]["orrow"]["ships"][kind]["behaviour"] = {{"name", "ebb.dance"}};
    spill(path, file.dump(2));
    for (const auto& [kind, name] : std::vector<std::pair<const char*, const char*>>{
             {"spark", "ebb.escort"}, {"hammer", "ebb.charge_and_pass"}}) {
        run(on, "fleet.set_behaviour", {{"people", "orrow"}, {"kind", kind}, {"behaviour", name}});
        const json own = run(on, "fleet.show", {{"people", "orrow"}})["ships"][kind]["behaviour"];
        EXPECT_EQ(own["name"], name);
        EXPECT_FALSE(own.contains("wrong"));
    }
}

TEST(StudioBehaviours, ValuesThatMakeAFightWithoutShotsOrWithoutAnEndAreTold) {
    auto on = opened("starspeed_studio_behaviours_notes");
    struct one {
        const char *people, *kind;
        json values;
        const char* says;
    };
    const auto notes = [&](const char* people, const char* kind) {
        const json own = run(on, "fleet.show", {{"people", people}})["ships"][kind]["behaviour"];
        return own.value("notes", json::array());
    };
    // (Nothing is said of the ships as they are.)
    for (const auto& [people, kind] : std::vector<std::pair<const char*, const char*>>{
             {"vellid", "kite"}, {"orrow", "hammer"}, {"orrow", "spark"}, {"sesh", "skiff"}})
        EXPECT_EQ(notes(people, kind), json::array()) << kind;
    const std::vector<one> all{
        {"orrow",
         "spark",
         {{"clear_gap", 5000}, {"stand_off", 5000}},
         "It turns away at 5000 and its weapon reaches 3200, so it never fires at the player's "
         "ship. The fight may never end."},
        {"orrow", "spark", {{"clear_gap", 3200}}, "so it never fires at the player's ship"},
        {"orrow",
         "spark",
         {{"stand_off", 3200}},
         "Alone it holds off at 3200 and its weapon reaches 3200, so it never fires. The fight may "
         "never end."},
        {"orrow", "spark", {{"clear_gap", 1500}}, "so alone it flies to and fro"},
        {"orrow", "spark", {{"fire_within", 1}}, "so it seldom or never fires"},
        {"orrow",
         "hammer",
         {{"pass_gap", 4000}},
         "It stops charging at 4000 and its weapon reaches 4000, so it never fires."},
        {"orrow", "hammer", {{"come_about_gap", 20000}}, "so a fight may take many minutes"},
        {"orrow",
         "hammer",
         {{"first_pass", 50}},
         "Its first pass goes by at the least distance, three times the player's ship's radius: on "
         "this ship a percent under 85 changes nothing."},
        {"sesh",
         "skiff",
         {{"dart_frames", 20}},
         "It gives up a dart after 20 frames and needs about 23 to turn and come within reach, so "
         "it seldom or never fires. The fight may never end."},
        {"sesh", "skiff", {{"dart_speed", 0}}, "its dart has no speed"},
        {"sesh",
         "skiff",
         {{"break_frames", 400}},
         "so it is seldom near. The fight may never end."},
        {"sesh", "skiff", {{"break_close", 2600}}, "so every dart is over as it begins"}};
    for (const auto& each : all) {
        SCOPED_TRACE(each.values.dump());
        json args{{"people", each.people}, {"kind", each.kind}, {"values", each.values}};
        EXPECT_TRUE(says(run(on, "fleet.set_behaviour", args), each.says))
            << notes(each.people, each.kind);
        for (auto& [name, value] : args["values"].items())
            value = nullptr;
        run(on, "fleet.set_behaviour", args);
    }
    // One that is caught by nobody, though its weapon reaches.
    run(on, "fleet.set",
        {{"people", "orrow"}, {"kind", "spark"}, {"values", {{"light.reach", 6000}}}});
    EXPECT_TRUE(
        says(run(on, "fleet.set_behaviour",
                 {{"people", "orrow"}, {"kind", "spark"}, {"values", {{"clear_gap", 5000}}}}),
             "so it cannot be caught. The fight may never end."));
    // A small ship passes at the least distance by the usual values.
    EXPECT_TRUE(
        says(run(on, "fleet.set_behaviour",
                 {{"people", "sesh"}, {"kind", "skiff"}, {"behaviour", "ebb.charge_and_pass"}}),
             "on this ship a percent under 375 changes nothing"));
    EXPECT_TRUE(
        has(refused(on, "fleet.set_behaviour",
                    {{"people", "sesh"}, {"kind", "skiff"}, {"values", {{"fire_within", 0}}}}),
            "from 1 to 16384"));
}

TEST(StudioBehaviours, OneThatIsRegisteredWrongIsRefusedInASentence) {
    auto on = opened("starspeed_studio_behaviours_register", small_flight);
    const auto with = [&](const std::string& more) {
        spill(
            on.pack.dir() / "scripts/behaviours/other.lua",
            "starspeed.register_behaviour{ name = \"a.b\", version = 1, title = \"Other\", think = "
            "function() end, " +
                more + " }\n");
        return run(on, "behaviour.list");
    };
    const std::string near = "params = { { name = \"near\", type = \"number\", title = \"Near\", "
                             "default = 5, min = 0, max = 9, unit = \"distance\", ";
    EXPECT_TRUE(says(with(near + "around = 1 } }"), "needs an 'around' of true or false"));
    EXPECT_TRUE(says(with("params = { { name = \"near\", type = \"number\", title = \"Near\", "
                          "default = 5, min = 0, max = 9000000000 } }"),
                     "may go from -1000000000 to 1000000000"));
    const std::string side = "params = { { name = \"side\", type = \"choice\", title = \"Side\", "
                             "default = \"left\", choices = ";
    for (const char* const choices :
         {"{ \"left\", 3 }", "{ \"left\", {} }", "{ \"left\", far = \"right\" }", "\"left\""})
        EXPECT_TRUE(says(with(side + choices + " } }"), "needs 'choices', a list of words"))
            << choices;
    EXPECT_TRUE(says(with("about = \"\\xff\""), "'about' must be a sentence"));

    // What `notes` gives is told only where it is a list of sentences.
    const auto file = on.pack.dir() / "scripts/behaviours/close_and_hold.lua";
    const auto text = slurp(file);
    const auto at = text.find("  notes = function(v)");
    ASSERT_NE(at, std::string::npos);
    fs::remove(on.pack.dir() / "scripts/behaviours/other.lua");
    for (const auto& [gives, words] : std::vector<std::pair<std::string, std::string>>{
             {"return 3", "must give a list of sentences"},
             {"return { 3 }", "must give a list of sentences"},
             {"return { { \"a\" } }", "must give a list of sentences"},
             {"return { a = \"b\" }", "must give a list of sentences"},
             {"error({})", "stopped with an error"},
             {"return v.none.none", "stopped with an error"}}) {
        spill(file, text.substr(0, at) + "  notes = function(v) " + gives + " end,\n}\n");
        const json own =
            run(on, "fleet.show", {{"people", "raiders"}})["ships"]["raider"]["behaviour"];
        ASSERT_EQ(own["notes"].size(), 1u) << gives;
        EXPECT_TRUE(has(own["notes"][0].get<std::string>(), words)) << own["notes"];
    }
}

TEST(StudioBehaviours, AnotherShipToFollowMayNotBeMoreThanOnceInAFleetEither) {
    auto on = opened("starspeed_studio_behaviours_follow");
    const auto path = on.pack.dir() / ships_file;
    json file = json::parse(slurp(path));
    auto& orrow = file["peoples"]["orrow"];
    orrow["ships"]["lamp"] = orrow["ships"]["hammer"];
    orrow["ships"]["spark"]["behaviour"]["values"] = {{"follow", "hammer"}};
    for (const int across : {-9000, 9000})
        orrow["fleets"][1].push_back({{"kind", "lamp"}, {"place", {across, 9000, 0}}});
    spill(path, file.dump(2));
    const auto why =
        refused(on, "fleet.set_behaviour",
                {{"people", "orrow"}, {"kind", "spark"}, {"values", {{"follow", "lamp"}}}});
    EXPECT_TRUE(has(why, "Fleet 2 has 2 ships of the kind lamp")) << why;
}

// ---- the parts of the ship ----------------------------------------------------------------------

/// What `part.show` says the ship gives with `count` of the part fitted.
json gives(studio::studio_session& on, const std::string& part, std::size_t count) {
    const json shown = run(on, "part.show", {{"part", part}});
    const json& rows = shown["with_so_many_fitted"];
    if (count >= rows.size()) {
        ADD_FAILURE() << part << " has no row for " << count;
        return {};
    }
    EXPECT_EQ(rows[count]["fitted"], count);
    return rows[count]["gives"];
}

TEST(StudioParts, WhatAPartDoesIsMeasuredByTheGamesOwnRules) {
    auto on = opened("starspeed_studio_parts_show");
    const json parts = run(on, "part.list")["parts"];
    EXPECT_EQ(parts.size(), 18u);
    const json bell = entry_of(parts, "part", "thrust_bell");
    EXPECT_EQ(bell["bays"], json::array({"drive"}));
    EXPECT_EQ(bell["sockets"], 4);
    EXPECT_EQ(bell["in_new_ship"], 3);

    // 60 ticks of a wait are a second: a fight runs 15 frames a second, and a frame every 4 ticks.
    EXPECT_EQ(gives(on, "lance_emitter", 0)["seconds_between_shots"], 1);
    EXPECT_EQ(gives(on, "lance_emitter", 2)["seconds_between_shots"], 0.4);
    EXPECT_EQ(gives(on, "lance_lens", 3)["gun_damage"], 280);
    EXPECT_EQ(gives(on, "fore_screen", 2), (json{{"percent_turned_aside_ahead", 50}}));
    EXPECT_EQ(gives(on, "fore_screen", 3)["percent_turned_aside_ahead"], 90);
    EXPECT_EQ(gives(on, "spin_coil", 0)["fuel_for_a_whole_leg"], nullptr); // (it cannot go)
    EXPECT_EQ(gives(on, "spin_coil", 3)["fuel_for_a_whole_leg"], 40);
    EXPECT_EQ(gives(on, "range_eye", 1)["radar_percent"], 150);
    EXPECT_EQ(gives(on, "gun_mind", 1)["turret_fires_by_itself"], true);

    // Its values are those its results are worked out from, by the pack's own names.
    const auto names = [&](const char* part, const char* group) {
        std::vector<std::string> out;
        const json shown = run(on, "part.show", {{"part", part}});
        const json values = shown["values"].value(group, json::object());
        for (const auto& [name, value] : values.items())
            out.push_back(name);
        return out;
    };
    using list = std::vector<std::string>;
    EXPECT_EQ(names("cell_stack", "parts"), list{"power_per_cell"});
    EXPECT_EQ(names("lance_lens", "parts"), (list{"full_lens_damage", "full_lenses"}));
    EXPECT_EQ(names("lance_emitter", "parts"),
              (list{"delay_per_emitter", "gun_delay", "most_emitters"}));
    EXPECT_EQ(names("star_compass", "parts"), list{});
    EXPECT_EQ(names("thrust_bell", "extra parts"),
              (list{"extra_drive_above", "extra_drive_percent"}));
    const json mind = run(on, "part.show", {{"part", "Gunner"}});
    EXPECT_EQ(mind["part"], "gun_mind");
    EXPECT_EQ(mind["values"]["gunner"]["gunner_reach"]["comes_to"], "250 metres");
    EXPECT_EQ(mind["values"]["gunner"]["gunner_settle_frames"]["comes_to"], "1 second");
    const json buoy = run(on, "part.show", {{"part", "hail_buoy"}});
    EXPECT_EQ(buoy["jobs"], json::array({"is_the_probe"}));
    EXPECT_TRUE(buoy["with_so_many_fitted"].empty());
}

TEST(StudioParts, ThePartsWhoseSocketsItTakesInTheTableAreNamed) {
    auto on = opened("starspeed_studio_parts_shared");
    run(on, "part.sockets", {{"part", "cell_stack"}, {"bay", "eyes"}, {"sockets", {1, 2}}});
    const json shown = run(on, "part.show", {{"part", "cell_stack"}});
    const json& rows = shown["with_so_many_fitted"];
    ASSERT_EQ(rows.size(), 7u); // (none to six)
    // (Two it has in a new game's ship, and three are empty.)
    for (int n = 0; n <= 5; ++n)
        EXPECT_FALSE(rows[n].contains("in_place_of")) << rows[n];
    EXPECT_EQ(rows[6]["in_place_of"], json::array({"range_eye"}));
    EXPECT_EQ(rows[5]["gives"]["radar_percent"], 150);
    EXPECT_EQ(rows[6]["gives"]["radar_percent"], 100);
    // What the eye gave is no result of the cells: its number is not one of theirs.
    EXPECT_EQ(shown["values"]["parts"].size(), 1u) << shown["values"].dump(1);
    EXPECT_TRUE(shown["values"]["parts"].contains("power_per_cell"));
    EXPECT_FALSE(shown.contains("table_stops_at"));

    // A ship with more such sockets than the table has rows for says so.
    auto many = opened("starspeed_studio_parts_many", small_flight);
    const auto file = many.pack.dir() / "rules/ship.json";
    json ship = json::parse(slurp(file));
    ship["bays"][0]["sockets"][0]["repeat"] = 18;
    spill(file, ship.dump(2));
    const json cells = run(many, "part.show", {{"part", "cell"}});
    EXPECT_EQ(cells["with_so_many_fitted"].size(), 17u);
    EXPECT_EQ(cells["table_stops_at"], 16);
    EXPECT_TRUE(says(cells, "stops at 16 fitted, and 18 sockets of the ship take the part."));
}

TEST(StudioParts, APartFiresByItselfOnlyWhereThePacksFightsLetIt) {
    auto on = opened("starspeed_studio_parts_reach");
    EXPECT_EQ(gives(on, "wing_mind", 1)["craft_fly_by_themselves"], true);
    run(on, "ship.set", {{"values", {{"gunner_reach", 0}, {"wingman_range", 0}}}});
    for (const char* const part : {"gun_mind", "wing_mind"}) {
        const json shown = run(on, "part.show", {{"part", part}});
        EXPECT_EQ(shown["with_so_many_fitted"], json::array()) << part;
        EXPECT_TRUE(shown["jobs"][0].get<std::string>().starts_with("could_")) << shown["jobs"];
    }
}

TEST(StudioParts, ANewPartNeverGetsAnIdThatAnItemOnceHad) {
    auto on = opened("starspeed_studio_parts_formerly", small_flight);
    const auto file = on.pack.dir() / "rules/items.json";
    json items = json::parse(slurp(file));
    items["items"][2]["formerly"] = {"deep_eye"};
    spill(file, items.dump(2));
    run(on, "part.add", {{"name", "Deep eye"}, {"breaks_saves", true}});
    EXPECT_EQ(run(on, "part.show", {{"part", "Deep eye"}})["part"], "deep_eye_2");
    EXPECT_TRUE(
        has(refused(on, "part.add", {{"name", std::string(65, 'i')}}), "at most 64 letters"));
}

TEST(StudioParts, ATimeIsToldAsLongAsTheFightsMakeIt) {
    const auto seconds = [](const char* name, double value) {
        const auto known =
            studio::in_known_units(studio::unit_of(name, "rules/fight_shape.json"), value);
        return known && known->unit == "seconds" ? known->amount : -1;
    };
    // (Each of these is so many times a frame's 4 ticks, of which every frame takes one off.)
    for (const char* const name : {"probe_ticks", "gun_life_ticks", "gun_alarm_ticks", "pod_ticks"})
        EXPECT_EQ(seconds(name, 15), 4) << name;
    // (These are added to it as they are.)
    for (const char* const name : {"cannon_life_extra", "blaster_life_extra"})
        EXPECT_EQ(seconds(name, 15), 1) << name;
    EXPECT_EQ(seconds("gunner_settle_frames", 15), 1);
    EXPECT_EQ(seconds("gun_delay", 60), 1);
}

TEST(StudioParts, AChangedValueIsOneValueOfTheFileAndSaysWhatItDoes) {
    auto on = opened("starspeed_studio_parts_set");
    EXPECT_EQ(there_and_back(on, "part.set",
                             {{"part", "cell_stack"}, {"values", {{"power_per_cell", 40}}}},
                             {"rules/ship.json"}),
              1);
    const json faster =
        run(on, "part.set", {{"part", "cell_stack"}, {"values", {{"power_per_cell", 40}}}});
    EXPECT_TRUE(
        says(faster, "is now 200. It was 180. That is 15.6 metres a second, and was 14.1."));
    EXPECT_TRUE(says(faster, "Games already begun take the change too."));
    EXPECT_TRUE(says(faster, "The words the player reads of Cell stack are not changed with it."));
    const json hold = run(on, "part.set", {{"part", "maul"}, {"values", {{"loose", 3}}}});
    EXPECT_EQ(hold["changes"][0]["file"], "content/starting_goods.json");
    EXPECT_TRUE(says(hold, "The change reaches new games only."));
    // A stock that may be left out goes with a null.
    run(on, "part.set", {{"part", "cell_stack"}, {"values", {{"spares", 2}}}});
    const json none =
        run(on, "part.set", {{"part", "cell_stack"}, {"values", {{"spares", nullptr}}}});
    EXPECT_EQ(none["changes"][0]["now"], nullptr);
}

TEST(StudioParts, WhichSocketsTakeAPartIsChangedAndABayOfEqualSocketsIsSplit) {
    auto on = opened("starspeed_studio_parts_sockets");
    run(on, "part.sockets", {{"part", "range_eye"}, {"bay", "eyes"}, {"sockets", {1, 3}}});
    run(on, "ship.fit", {{"bay", "eyes"}, {"parts", {"range_eye", nullptr, "range_eye", nullptr}}});
    EXPECT_EQ(run(on, "part.show", {{"part", "range_eye"}})["in_new_ship"], 2);
    const json away =
        run(on, "part.sockets", {{"part", "range_eye"}, {"bay", "eyes"}, {"sockets", {1}}});
    EXPECT_TRUE(says(away, "Socket 3 of the bay eyes is now empty in a new game's ship"));
    EXPECT_EQ(run(on, "part.show", {{"part", "range_eye"}})["in_new_ship"], 1);
    EXPECT_TRUE(has(
        refused(on, "part.sockets", {{"part", "cell_stack"}, {"bay", "power"}, {"sockets", {1}}}),
        "Socket 2 of the bay power takes only cell_stack"));
    EXPECT_TRUE(has(
        refused(on, "part.sockets", {{"part", "cell_stack"}, {"bay", "power"}, {"sockets", {9}}}),
        "The bay power has the sockets 1 to 4, and not 9."));

    // Four sockets written as one become two and two; its saved games are asked about.
    auto small = opened("starspeed_studio_parts_split", small_flight);
    json args{{"part", "eye"}, {"bay", "cells"}, {"sockets", {1, 2}}};
    EXPECT_TRUE(has(refused(small, "part.sockets", args), "will no longer load"));
    args["breaks_saves"] = true;
    const json split = run(small, "part.sockets", args);
    EXPECT_FALSE(says(split, "Games already begun take the change too."));
    const json now =
        run(small, "data.get", {{"file", "rules/ship.json"}, {"at", "bays/0/sockets"}})["value"];
    EXPECT_EQ(now, (json::array({{{"takes", {"cell", "eye"}}, {"repeat", 2}},
                                 {{"takes", {"cell"}}, {"repeat", 2}}})));
    EXPECT_EQ(run(small, "part.show", {{"part", "eye"}})["fits_sockets"], 4);
}

TEST(StudioParts, ASocketThatAnEncounterFitsThePartInKeepsIt) {
    auto on = opened("starspeed_studio_parts_encounter");
    run(on, "encounter.new", {{"name", "eyeless"}, {"at", "Margin"}});
    run(on, "save");
    const auto file = on.pack.dir() / "encounters/eyeless.json";
    json doc = json::parse(slurp(file));
    doc["player"]["fitted"] = {{"eyes", {nullptr, nullptr, "range_eye"}}};
    spill(file, doc.dump(2));
    auto again = studio::project::open(on.pack.dir(),
                                       starspeed::test_files::temp_root() / "parts_fits_state");
    ASSERT_TRUE(again);
    studio::studio_session now{std::move(*again), STARSPEED_LAUNCHER, "test"};
    const auto sockets = [&](const json& list) {
        return json{{"part", "range_eye"}, {"bay", "eyes"}, {"sockets", list}};
    };
    run(now, "part.sockets", sockets({1, 3}));
    const auto why = refused(now, "part.sockets", sockets({1, 2}));
    EXPECT_TRUE(has(why, "fit the player's ship with range_eye in a socket of the bay eyes that is "
                         "not to take it any more: eyeless (socket 3)."))
        << why;
    run(now, "part.sockets", sockets({1, 2, 3}));
    // A socket that never took the part takes nothing away.
    doc["player"]["fitted"] = {{"eyes", {nullptr, nullptr, nullptr, "range_eye"}}};
    spill(file, doc.dump(2));
    auto wrong = studio::project::open(on.pack.dir(),
                                       starspeed::test_files::temp_root() / "parts_fits_state_2");
    ASSERT_TRUE(wrong);
    studio::studio_session then{std::move(*wrong), STARSPEED_LAUNCHER, "test"};
    run(then, "part.sockets", sockets({1, 2, 3}));
}

TEST(StudioParts, WhatMoreOfAPartAddsIsGivenToAnotherAndTakenAway) {
    auto on = opened("starspeed_studio_parts_bonus");
    const json turned =
        run(on, "part.bonus", {{"adds_to", "turn"}, {"part", "thrust_bell"}, {"above", 2}});
    EXPECT_TRUE(
        says(turned, "spin_coil no longer adds to the turn rate, because only one part can."));
    EXPECT_EQ(gives(on, "thrust_bell", 3)["degrees_a_second"], 51.7);
    EXPECT_FALSE(gives(on, "spin_coil", 3).contains("degrees_a_second"));
    run(on, "part.bonus", {{"adds_to", "turn"}});
    EXPECT_FALSE(gives(on, "thrust_bell", 3).contains("degrees_a_second"));
    EXPECT_TRUE(has(refused(on, "part.bonus", {{"adds_to", "turn"}}), "nothing to take away"));
    EXPECT_TRUE(has(refused(on, "part.bonus", {{"adds_to", "speed"}, {"part", "spin_coil"}}),
                    "They can add to: gun_rate"));
    EXPECT_TRUE(has(refused(on, "part.bonus", {{"adds_to", "turn"}, {"part", "maul"}}),
                    "No socket of the ship takes maul"));
}

/// A file of the pack as the session has it, saved or not.
json held_file(const studio::studio_session& of, const char* file) {
    return json::parse(*of.pack.read(file).value());
}
json held_ship(const studio::studio_session& of) {
    return held_file(of, "rules/ship.json");
}

/// Runs the script that writes The Long Ebb's layouts in the pack: whether it is well with them.
bool layouts_script(const studio::project& pack, const std::string& arguments) {
    const auto script = (pack.dir() / "tools" / "layouts.py").string();
    return std::system(("python3 -I \"" + script + "\"" + arguments).c_str()) == 0;
}

TEST(StudioParts, ARenamedPartKeepsItsIdAndTheWordsLeftAreListed) {
    auto on = opened("starspeed_studio_parts_rename");
    const json renamed = run(on, "part.rename", {{"part", "lance_lens"}, {"name", "Lance glass"}});
    EXPECT_EQ(changed_data(renamed), json::array({"layouts/engine_room.json", "layouts/trade.json",
                                                  "rules/items.json", "words/screens.json"}));
    EXPECT_TRUE(says(renamed, "still find the item as lance_lens"));
    EXPECT_TRUE(says(renamed, "The word for several of them is still Lance lenses."));
    bool about = false;
    for (const auto& one : renamed["still_say"])
        about = about || has(one["text"].get<std::string>(), "makes the lance hit harder.");
    EXPECT_FALSE(about) << renamed["still_say"].dump(1);
    // The trade page has the new name, in the line about the part too.
    const auto page = json::parse(*on.pack.read("layouts/trade.json").value());
    EXPECT_EQ(page["words"]["items"][3], "Lance glass");
    EXPECT_EQ(page["words"]["about"][3], "Lance glass: makes the lance hit harder.");
    run(on, "save");
    expect_true_ledgers(on.pack, {"words/screens.json"});
    // (The engine room says the name of the empty sockets too, so no tool is left to be run.)
    const auto room = json::parse(*on.pack.read("layouts/engine_room.json").value());
    EXPECT_EQ(room["board"][11]["empty_about"],
              "This socket takes a lance glass. Click to fit a spare.");
    EXPECT_FALSE(renamed.contains("run_again")) << renamed["run_again"].dump();
    for (const auto& one : renamed["still_say"])
        EXPECT_NE(one["file"], "layouts/engine_room.json") << one.dump();
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
    EXPECT_TRUE(
        has(refused(on, "part.rename", {{"part", "lance_lens"}, {"name", std::string(60, 'W')}}),
            "The name is too long for the trade page"));
    // A line that has no room for the longer name keeps the old one, and is told of.
    const std::string longer(30, 'W');
    const json kept = run(on, "part.rename", {{"part", "lance_lens"}, {"name", longer}});
    int lines = 0;
    for (const auto& one : kept["still_say"])
        lines += one["text"] == "Lance glass: makes the lance hit harder." ? 1 : 0;
    EXPECT_EQ(lines, 2) << kept["still_say"].dump(1);
    run(on, "undo");
    EXPECT_EQ(run(on, "part.show", {{"part", "Lance glass"}})["part"], "lance_lens");
    EXPECT_TRUE(has(refused(on, "part.rename", {{"part", "lance_lens"}, {"name", "range eye"}}),
                    "The pack has an item called Range eye already."));
}

TEST(StudioParts, EveryItemRenamedLeavesNoToolToRun) {
    auto on = opened("starspeed_studio_items_rename_all");
    const auto items = json::parse(slurp(on.pack.dir() / "rules/items.json"))["items"];
    // (First letters that ask for the other article, and small ones.)
    int number = 0;
    for (const auto& item : items) {
        const auto id = item["id"].get<std::string>();
        const std::string first =
            std::array{"Un", "ob", "Mi"}[static_cast<std::size_t>(number % 3)];
        const json done =
            run(on, "item.set",
                {{"item", id}, {"values", {{"name", first + "it " + std::to_string(++number)}}}});
        EXPECT_FALSE(done.contains("run_again")) << id << ": " << done.dump();
    }
    run(on, "save");
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
}

TEST(StudioParts, AnEmptySocketSaysTheNewNameWithTheArticleItNeeds) {
    const auto named = [](const std::string& old_name, const std::string& name,
                          const std::string& was) {
        return studio::with_part_name("It takes " + was + ".", old_name, name);
    };
    EXPECT_EQ(named("Spin coil", "Eddy coil", "a spin coil"), "It takes an eddy coil.");
    EXPECT_EQ(named("Aft screen", "Back screen", "an aft screen"), "It takes a back screen.");
    EXPECT_EQ(named("Ebb clock", "Tide clock", "an Ebb clock"), "It takes a Tide clock.");
    EXPECT_EQ(named("Gunner", "Aimer", "the Gunner"), "It takes the Aimer.");
    EXPECT_EQ(named("Coil", "Bell", "a recoil or coils"), "It takes a recoil or coils.");
}

TEST(StudioParts, APartIsAddedLikeAnotherAndRemovedWithAllItHas) {
    auto on = opened("starspeed_studio_parts_add", small_flight);
    const auto was = slurp(on.pack.dir() / "rules/ship.json");
    const json added =
        run(on, "part.add", {{"name", "Deep eye"}, {"like", "cell"}, {"breaks_saves", true}});
    EXPECT_TRUE(says(added, "Deep eye can be fitted in these sockets: "));
    const auto with = *on.pack.read("rules/items.json").value();
    run(on, "undo");
    EXPECT_TRUE(has(refused(on, "part.show", {{"part", "deep_eye"}}), "no part called deep_eye"));
    EXPECT_EQ(*on.pack.read("rules/ship.json").value(), was);
    run(on, "redo");
    EXPECT_EQ(*on.pack.read("rules/items.json").value(), with);
    const json deep = run(on, "part.show", {{"part", "deep_eye"}});
    EXPECT_EQ(deep["fits_sockets"], 4);
    EXPECT_EQ(deep["prices"][0]["sells"], 6);
    run(on, "ship.fit", {{"bay", "cells"}, {"parts", {"deep_eye", "cell", "cell", nullptr}}});
    run(on, "part.set", {{"part", "deep_eye"}, {"values", {{"spares", 2}, {"loose", 1}}}});
    run(on, "part.bonus", {{"adds_to", "drive"}, {"part", "deep_eye"}, {"above", 0}});
    const json found = run(on, "part.mentions", {{"part", "deep_eye"}});
    EXPECT_EQ(found["can_be_removed"], true) << found.dump(1);
    run(on, "part.remove", {{"part", "deep_eye"}, {"breaks_saves", true}});
    for (const char* const file :
         {"rules/items.json", "rules/ship.json", "prices.json", "content/starting_goods.json"})
        EXPECT_FALSE(has(run(on, "data.get", {{"file", file}, {"at", ""}}).dump(), "deep_eye"))
            << file;
    run(on, "ship.fit", {{"bay", "cells"}, {"parts", {"cell", "cell", "cell", nullptr}}});
    run(on, "save");
    EXPECT_EQ(slurp(on.pack.dir() / "rules/ship.json"), was);
}

/// Every file of the pack, by its path.
std::map<std::string, std::string> files_of(const studio::project& pack) {
    std::map<std::string, std::string> out;
    for (const auto& file : pack.files())
        out[file] = slurp(pack.dir() / file);
    return out;
}

TEST(StudioParts, ALedgerAndAListOfIdsChangeOnlyInWhatIsTheirs) {
    const std::string a(64, 'a'), b(64, 'b'), c(64, 'c');
    const std::string ledger = "[ledger]\nversion = 1\n\n[[file]]\nsha256 = \"" + a +
                               "\"\npath = \"x.json\"\n\n[[file]]\npath = \"y.json\"\nsha256 = \"" +
                               b + "\"\n";
    EXPECT_EQ(studio::checksum_in(ledger, "x.json"), a);
    EXPECT_EQ(studio::checksum_in(ledger, "y.json"), b);
    EXPECT_EQ(studio::checksum_in(ledger, "z.json"), std::nullopt);
    const auto now = studio::with_checksum(ledger, "x.json", c);
    EXPECT_EQ(studio::checksum_in(now, "x.json"), c);
    EXPECT_EQ(studio::checksum_in(now, "y.json"), b);
    EXPECT_TRUE(studio::only_checksums_differ(ledger, now));
    EXPECT_FALSE(studio::only_checksums_differ(ledger, now + "x"));
    EXPECT_TRUE(studio::is_ledger("ledger/words.toml"));
    EXPECT_FALSE(studio::is_ledger("tools/words.toml"));

    const std::string list = "-- \"no\" id\nreturn {\n  \"one\",\n  \"two\"\n}\n";
    EXPECT_EQ(studio::ids_listed(list), (std::vector<std::string>{"one", "two"}));
    const auto more = studio::with_id(list, "three");
    EXPECT_EQ(more, "-- \"no\" id\nreturn {\n  \"one\",\n  \"two\",\n  \"three\"\n}\n");
    EXPECT_TRUE(studio::only_ids_differ(list, more));
    EXPECT_FALSE(studio::only_ids_differ(list, more + "x()\n"));
    EXPECT_EQ(studio::without_id(more, "one"),
              "-- \"no\" id\nreturn {\n  \"two\",\n  \"three\"\n}\n");
}

/// Gives the pack a script that lists the ids of its items, which a pack may keep.
void give_a_list_of_ids(studio::studio_session& on) {
    std::string list = "-- The items by their place.\nreturn {\n";
    for (auto whole = json::parse(slurp(on.pack.dir() / "rules/items.json"));
         const auto& item : whole["items"])
        list += "  " + item["id"].dump() + ",\n";
    spill(on.pack.dir() / "items.lua", list + "}\n");
    auto made = json::parse(slurp(on.pack.dir() / "tools/made_files.json"));
    made["item_list"] = "items.lua";
    spill(on.pack.dir() / "tools/made_files.json", made.dump(2));
}

TEST(StudioParts, APartIsPutOnTheTradePageAndTheToolThatWritesThePageKeepsIt) {
    auto on = opened("starspeed_studio_parts_trade");
    give_a_list_of_ids(on);
    const auto was = files_of(on.pack);
    const std::string line = "Deep eye: sees ships from farther off.";
    const json added =
        run(on, "part.add", {{"name", "Deep eye"}, {"like", "range_eye"}, {"words", line}});
    EXPECT_TRUE(says(added, "The trade page shows Deep eye with the plain picture"));
    EXPECT_TRUE(says(added, "The engine room shows Deep eye with the plain picture, among the "
                            "spares and in a socket."));
    EXPECT_TRUE(says(added, "so they stay when it is run again"));
    // A second one has the picture of another, and no socket.
    const json spare =
        run(on, "part.add",
            {{"name", "Far \"eye\""}, {"words", "Far eye: a spare."}, {"picture", "range_eye"}});
    EXPECT_TRUE(says(spare, "so it cannot be fitted. The ship can only carry it as a spare."));
    EXPECT_TRUE(says(spare, "with the plain picture, among the spares."));
    run(on, "save");

    const auto now = files_of(on.pack);
    const json before = json::parse(was.at("layouts/trade.json")),
               page = json::parse(now.at("layouts/trade.json"));
    ASSERT_EQ(page["items"]["pictures"].size(), 25u);
    EXPECT_EQ(page["items"]["pictures"][23], page["items"]["unpictured"]);
    EXPECT_EQ(page["items"]["pictures"][24], 8);
    // The engine room has a column for each, the last ones.
    const json room = json::parse(now.at("layouts/engine_room.json")),
               room_was = json::parse(was.at("layouts/engine_room.json"));
    const auto columns = room_was["columns"].size();
    ASSERT_EQ(room["columns"].size(), columns + 2);
    EXPECT_EQ(room["columns"][columns],
              (json{{"tiers", {{{"one", "Deep eye"}, {"many", "Deep eyes"}}}},
                    {"about", "Sees ships from farther off."}}));
    EXPECT_TRUE(studio::only_room_items_differ(was.at("layouts/engine_room.json"),
                                               now.at("layouts/engine_room.json"), false, true,
                                               false));
    EXPECT_FALSE(studio::only_room_items_differ(
        was.at("layouts/engine_room.json"), now.at("layouts/engine_room.json"), true, false, true));
    EXPECT_EQ(page["words"]["items"][23], "Deep eye");
    EXPECT_EQ(page["words"]["about"][23], line);
    // Nothing else of the page is another.
    EXPECT_TRUE(studio::only_items_differ(before.dump(), page.dump()));
    for (std::size_t i = 0; i < 23; ++i)
        for (const auto& [group, list] : {std::pair{"items", "pictures"},
                                          std::pair{"words", "items"}, std::pair{"words", "about"}})
            EXPECT_EQ(page[group][list][i], before[group][list][i]) << list << " " << i;
    EXPECT_EQ(json::parse(now.at("tools/trade_pictures.json")), (json{{"far_eye", "range_eye"}}));

#ifndef _WIN32
    // The script writes every layout to the byte as they are now.
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
    EXPECT_TRUE(layouts_script(on.pack, ""));
    EXPECT_EQ(files_of(on.pack), now);
#endif

    const json found = run(on, "part.mentions", {{"part", "deep_eye"}});
    EXPECT_EQ(found["can_be_removed"], true) << found.dump(1);
    // The pack's own lists have the parts too.
    const auto ids = studio::ids_listed(now.at("items.lua"));
    const std::vector<std::string> last(ids.end() - 2, ids.end());
    EXPECT_EQ(last, (std::vector<std::string>{"deep_eye", "far_eye"}));
    EXPECT_TRUE(now.at("items.lua").starts_with("-- The items by their place"));
    expect_true_ledgers(on.pack, {"words/screens.json"});
    // The other keeps the picture it has.
    run(on, "part.remove", {{"part", "deep_eye"}, {"breaks_saves", true}});
    run(on, "save");
    const json left = json::parse(slurp(on.pack.dir() / "layouts/trade.json"));
    EXPECT_EQ(left["words"]["about"][23], "Far eye: a spare.");
    EXPECT_EQ(left["items"]["pictures"][23], 8);
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
    run(on, "part.remove", {{"part", "far_eye"}, {"breaks_saves", true}});
    run(on, "save");
    for (const auto& [file, text] : files_of(on.pack))
        EXPECT_EQ(text, was.at(file)) << file;
}

TEST(StudioParts, ANewPartGoesInTheSocketsChosenForIt) {
    auto on = opened("starspeed_studio_parts_choice");
    const auto was = files_of(on.pack);
    const auto fits = [&](const char* id) {
        json out = json::object();
        for (auto whole = held_ship(on); const auto& bay : whole["bays"]) {
            int socket = 0;
            for (const auto& entry : bay["sockets"])
                for (int i = 0; i < entry.value("repeat", 1); ++i) {
                    ++socket;
                    if (std::ranges::find(entry["takes"], id) != entry["takes"].end())
                        out[bay["name"].get<std::string>()].push_back(socket);
                }
        }
        return out;
    };
    json args{{"name", "Tide coil"},
              {"like", "spin_coil"},
              {"words", "Tide coil: turns the tide."},
              {"sockets", {{"drive", {1, 4}}, {"power", {2}}}}};
    const json added = run(on, "part.add", args);
    EXPECT_TRUE(says(added, "Tide coil can be fitted in these sockets: DRIVE 1, 4"));
    EXPECT_EQ(fits("tide_coil"), args["sockets"]);
    // The part it is like chooses where nothing else is said.
    args["name"] = "Ebb coil";
    args["words"] = "Ebb coil: turns the ebb.";
    args.erase("sockets");
    run(on, "part.add", args);
    EXPECT_EQ(fits("ebb_coil"), fits("spin_coil"));
    // No socket at all is allowed, and said.
    args["name"] = "Slack coil";
    args["words"] = "Slack coil: waits.";
    args["sockets"] = json::object();
    EXPECT_TRUE(says(run(on, "part.add", args),
                     "No socket takes Slack coil, so it cannot be fitted. The ship can only carry "
                     "it as a spare."));
    EXPECT_EQ(fits("slack_coil"), json::object());
    // The item's command has the same choice, by the names the player reads too.
    run(on, "item.add",
        {{"name", "Neap coil"},
         {"kind", "fitted"},
         {"words", "Neap coil: turns less."},
         {"sockets", {{"DRIVE", {2}}}}});
    EXPECT_EQ(fits("neap_coil"), (json{{"drive", {2}}}));
    args["name"] = "Odd coil";
    args["sockets"] = {{"cellar", {1}}};
    EXPECT_TRUE(has(refused(on, "part.add", args), "The ship has no bay named cellar"));
    args["sockets"] = {{"power", {5}}};
    EXPECT_TRUE(has(refused(on, "part.add", args), "The bay power has the sockets 1 to 4"));
    EXPECT_TRUE(has(refused(on, "item.add",
                            {{"name", "Salt"},
                             {"like", "ballast_ice"},
                             {"words", "Salt: salt."},
                             {"sockets", {{"drive", {1}}}}}),
                    "Only a part of the ship goes in sockets"));
    // Another name and other words reach the column of spares, and the tool agrees throughout.
    run(on, "part.rename", {{"part", "tide_coil"}, {"name", "Tide box"}});
    run(on, "words.set",
        {{"place", "words/screens.json#trade/about/tide_coil"}, {"text", "Tide box: hums."}});
    run(on, "save");
    const json room = held_file(on, "layouts/engine_room.json");
    const auto at = room["columns"].size() - 4;
    EXPECT_EQ(room["columns"][at], (json{{"tiers", {{{"one", "Tide box"}, {"many", "Tide boxes"}}}},
                                         {"about", "Hums."}}));
#ifndef _WIN32
    const auto now = files_of(on.pack);
    EXPECT_TRUE(layouts_script(on.pack, ""));
    EXPECT_EQ(files_of(on.pack), now);
#endif
    expect_true_ledgers(on.pack, {"words/screens.json"});
    // Taken out in another order than they came, they leave nothing behind.
    for (const char* const id : {"ebb_coil", "neap_coil", "tide_coil", "slack_coil"})
        run(on, "part.remove", {{"part", id}, {"breaks_saves", true}});
    run(on, "save");
    for (const auto& [file, text] : files_of(on.pack))
        EXPECT_EQ(text, was.at(file)) << file;

    // An entry that stands for several sockets is split for one of them, and put together again.
    auto small = opened("starspeed_studio_parts_choice_small", small_flight);
    const auto before = files_of(small.pack);
    run(small, "part.add",
        {{"name", "Odd cell"}, {"sockets", {{"cells", {2}}}}, {"breaks_saves", true}});
    EXPECT_EQ(run(small, "part.show", {{"part", "odd_cell"}})["fits_sockets"], 1);
    run(small, "part.remove", {{"part", "odd_cell"}, {"breaks_saves", true}});
    run(small, "save");
    for (const auto& [file, text] : files_of(small.pack))
        EXPECT_EQ(text, before.at(file)) << file;
}

TEST(StudioParts, ANewPartHasAnOutlineOfThePlainPicture) {
    auto on = opened("starspeed_studio_parts_outline");
    const auto was = files_of(on.pack);
    const auto outline_of_last = [&] {
        return held_file(on, "rules/items.json")["items"].back().value("outline", std::string());
    };
    const auto add = [&](const char* name, json sockets, json more = json::object()) {
        json args{{"name", name}, {"words", std::string(name) + ": new."}, {"sockets", sockets}};
        args.update(more);
        return run(on, "part.add", args);
    };
    // Without a choice it has the shape of the most of its sockets; the square one is the usual.
    EXPECT_TRUE(says(add("Tide coil", {{"drive", {1}}}), "outline of its plain picture is round"));
    EXPECT_EQ(outline_of_last(), "round");
    add("Tide veil", {{"screens", {1, 2}}, {"eyes", {1}}});
    EXPECT_EQ(outline_of_last(), "hexagon");
    add("Tide cell", {{"power", {1}}});
    EXPECT_EQ(outline_of_last(), "");
    add("Tide lens", {{"lance", {1}}}, {{"outline", "octagon"}});
    EXPECT_EQ(outline_of_last(), "octagon");
    // One that has the picture of a plain one has it in the same outline.
    add("Tide eye", {{"eyes", {1}}}, {{"picture", "tide_lens"}});
    EXPECT_EQ(outline_of_last(), "octagon");
    run(on, "item.add",
        {{"name", "Lamp salt"},
         {"kind", "carried"},
         {"words", "Lamp salt: burns."},
         {"outline", "Round"}});
    EXPECT_EQ(outline_of_last(), "round");
    json shown = run(on, "item.show", {{"item", "lamp_salt"}});
    EXPECT_EQ(shown["outline"], "round");
    EXPECT_EQ(shown["outlines"], (json{"round", "square", "octagon", "hexagon"}));
    EXPECT_FALSE(run(on, "item.show", {{"item", "spin_coil"}}).contains("outline"));
    // It is changed afterwards, and the usual one is not written.
    const auto set = [&](json outline) {
        return json{{"item", "lamp_salt"}, {"values", {{"outline", std::move(outline)}}}};
    };
    run(on, "item.set", set("hexagon"));
    EXPECT_EQ(outline_of_last(), "hexagon");
    run(on, "item.set", set(nullptr));
    EXPECT_EQ(outline_of_last(), "");
    EXPECT_TRUE(has(refused(on, "item.set", set("star")),
                    "Its outlines are: round, square, octagon, hexagon"));
    EXPECT_TRUE(
        has(refused(on, "item.set", {{"item", "spin_coil"}, {"values", {{"outline", "round"}}}}),
            "has pictures of its own"));
    run(on, "save");
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
    for (const char* const id :
         {"tide_veil", "tide_coil", "tide_eye", "tide_cell", "tide_lens", "lamp_salt"})
        run(on, "item.remove", {{"item", id}, {"breaks_saves", true}});
    run(on, "save");
    for (const auto& [file, text] : files_of(on.pack))
        EXPECT_EQ(text, was.at(file)) << file;
    auto small = opened("starspeed_studio_parts_outline_small", small_flight);
    EXPECT_TRUE(has(refused(small, "part.add", {{"name", "Odd"}, {"outline", "round"}}),
                    "has no outlines to choose from"));
}

TEST(StudioParts, ASocketThatTakesOnlyTheNewPartNeedsNoToolRun) {
    auto on = opened("starspeed_studio_parts_alone");
    run(on, "part.add",
        {{"name", "Tide coil"}, {"words", "Tide coil: new."}, {"sockets", {{"drive", {7}}}}});
    run(on, "part.sockets", {{"part", "spin_coil"}, {"bay", "drive"}, {"sockets", {1, 3, 5}}});
    run(on, "save");
    // (The place says whose its pictures are, so the new part is not drawn as the old one.)
    for (auto whole = held_file(on, "layouts/engine_room.json"); const auto& place : whole["board"])
        if (place["group"] == 0 && place["slot"] == 6) {
            EXPECT_EQ(place["parts"], json{"spin_coil"});
        }
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
}

TEST(StudioParts, APackWrittenByHandIsAsItWasOnceANewPartIsGone) {
    const std::string cells = R"({"name": "cells", "sockets": [{"takes": ["cell"], "repeat": 4}]})";
    for (const std::string sockets :
         {R"([{"takes": ["cell"], "repeat": 2}, {"takes": ["cell"], "repeat": 2}])",
          R"([{"takes":["cell"],"repeat":4}])",
          "[\n      {\n        \"takes\": [\"cell\"],\n        \"repeat\": 4\n      }\n    ]"}) {
        auto on = opened("starspeed_studio_parts_by_hand", small_flight);
        const auto file = on.pack.dir() / "rules/ship.json";
        auto text = slurp(file);
        text.replace(text.find(cells), cells.size(),
                     R"({"name": "cells", "sockets": )" + sockets + "}");
        spill(file, text);
        run(on, "part.add",
            {{"name", "Odd cell"}, {"sockets", {{"cells", {3}}}}, {"breaks_saves", true}});
        run(on, "save");
        EXPECT_NE(slurp(file), text);
        run(on, "part.remove", {{"part", "odd_cell"}, {"breaks_saves", true}});
        run(on, "save");
        EXPECT_EQ(slurp(file), text);
    }
    // An empty column at the end is the person's own.
    auto on = opened("starspeed_studio_parts_by_hand_column");
    const auto add = [&](const char* name) {
        run(on, "part.add",
            {{"name", name}, {"words", std::string(name) + ": new."}, {"sockets", json::object()}});
    };
    auto list = json::parse(slurp(on.pack.dir() / "tools/made_files.json"));
    list["tools"].erase(0);
    spill(on.pack.dir() / "tools/made_files.json", list.dump());
    add("Tide coil");
    run(on, "save");
    const auto file = on.pack.dir() / "layouts/engine_room.json";
    auto room = json::parse(slurp(file));
    room["columns"].back() = json::object();
    const auto text = room.dump(1);
    spill(file, text);
    add("Neap coil");
    run(on, "part.remove", {{"part", "neap_coil"}, {"breaks_saves", true}});
    run(on, "save");
    EXPECT_EQ(slurp(file), text);
    // The part whose column stands empty, as it was added before the room had a plain picture, can
    // be taken out too.
    add("Neap coil");
    run(on, "part.remove", {{"part", "tide_coil"}, {"breaks_saves", true}});
    EXPECT_EQ(held_file(on, "layouts/engine_room.json")["columns"].back()["tiers"][0]["one"],
              "Neap coil");
    // The words of a socket that takes such parts alone are changed as others are, with their {}.
    const char* const tip = "layouts/engine_room.json#tip/takes";
    run(on, "words.set", {{"place", tip}, {"text", "Made for: {}."}});
    EXPECT_NE(refused(on, "words.set", {{"place", tip}, {"text", "Made for."}}), "");
}

TEST(StudioParts, ARenameReachesTheSocketsThatANewPartSharesWithAnother) {
    auto on = opened("starspeed_studio_parts_shared_rename");
    const auto was = files_of(on.pack);
    run(on, "part.add",
        {{"name", "Tide coil"}, {"words", "Tide coil: new."}, {"sockets", {{"drive", {1, 7}}}}});
    const auto socket_words = [&] {
        for (auto whole = held_file(on, "layouts/engine_room.json");
             const auto& place : whole["board"])
            if (place["group"] == 0 && place["slot"] == 6)
                return place["empty_about"].get<std::string>();
        return std::string();
    };
    // The part that the socket's words are of, and the new one, each with no tool left to be run.
    json renamed = run(on, "part.rename", {{"part", "spin_coil"}, {"name", "Eddy coil"}});
    EXPECT_FALSE(renamed.contains("run_again")) << renamed.dump();
    EXPECT_EQ(socket_words(), "This socket takes an eddy coil. Click to fit a spare.");
    renamed = run(on, "part.rename", {{"part", "tide_coil"}, {"name", "Neap coil"}});
    EXPECT_FALSE(renamed.contains("run_again")) << renamed.dump();
    EXPECT_EQ(held_file(on, "layouts/engine_room.json")["columns"].back()["tiers"][0]["one"],
              "Neap coil");
    // A name has only letters that the game shows, whichever command gives it.
    json odd{{"name", "Caf\xC3\xA9 coil"}, {"words", "A coil: new."}, {"outline", "round"}};
    EXPECT_TRUE(has(refused(on, "part.add", odd), "Only plain English letters"));
    odd["kind"] = "fitted";
    EXPECT_TRUE(has(refused(on, "item.add", odd), "Only plain English letters"));
    run(on, "save");
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
    run(on, "part.rename", {{"part", "spin_coil"}, {"name", "Spin coil"}});
    run(on, "part.remove", {{"part", "tide_coil"}, {"breaks_saves", true}});
    run(on, "save");
    for (const auto& [file, text] : files_of(on.pack))
        EXPECT_EQ(text, was.at(file)) << file;
    // A tool that makes the columns and the sockets' words, and says nothing of words it copies.
    auto list = json::parse(slurp(on.pack.dir() / "tools/made_files.json"));
    list["tools"][0].erase("words");
    spill(on.pack.dir() / "tools/made_files.json", list.dump());
    auto room = held_file(on, "layouts/engine_room.json");
    const auto before = room.dump();
    room["columns"].push_back({{"tiers", {{{"one", "Tide coil"}, {"many", "Tide coils"}}}}});
    room["board"][0]["empty_about"] = "This socket takes a tide coil.";
    EXPECT_TRUE(studio::only_room_items_differ(before, room.dump(), false, true, true));
    EXPECT_FALSE(studio::only_room_items_differ(before, room.dump(), false, true, false));
    // A file of lists in lists without end stops neither.
    spill(on.pack.dir() / "content/deep.json", std::string(100000, '[') + std::string(100000, ']'));
    run(on, "part.add",
        {{"name", "Tide coil"}, {"words", "Tide coil: new."}, {"sockets", {{"drive", {1}}}}});
    run(on, "part.remove", {{"part", "tide_coil"}, {"breaks_saves", true}});
}

TEST(StudioParts, ThePicksNameTheColumnsThatAreLeft) {
    auto on = opened("starspeed_studio_parts_picks", small_flight);
    // What it says of a room with one picture for whatever is in a socket.
    const json added =
        run(on, "part.add", {{"name", "Odd cell"}, {"like", "cell"}, {"breaks_saves", true}});
    EXPECT_TRUE(says(added, "in a socket it looks like the part that the socket was made for"));
    run(on, "part.add", {{"name", "Odd lens"}, {"like", "emitter"}, {"breaks_saves", true}});
    run(on, "save");
    const auto file = on.pack.dir() / "layouts/engine_room.json";
    auto room = json::parse(slurp(file));
    const auto first = room["columns"].size();
    room["columns"].push_back({{"tiers", {{{"one", "Odd cell"}, {"many", "Odd cells"}}}}});
    room["columns"].push_back(room["columns"][4]);
    room["picks"][4][4]["column"] = first + 1;
    room["picks"][0][3]["column"] = first;
    spill(file, room.dump(1));
    run(on, "part.remove", {{"part", "odd_cell"}, {"breaks_saves", true}});
    const json left = held_file(on, "layouts/engine_room.json");
    EXPECT_EQ(left["picks"][4][4]["column"], first);
    EXPECT_EQ(left["picks"][0][3]["column"], -1);
    EXPECT_EQ(left["picks"][4][3]["column"], 4);
}

TEST(StudioParts, WhatATradePageNeedsOfANewPartIsAskedFor) {
    auto on = opened("starspeed_studio_parts_trade_asks");
    give_a_list_of_ids(on);
    json args{{"name", "Deep eye"}, {"like", "range_eye"}};
    EXPECT_TRUE(has(refused(on, "part.add", args), "so give the words for this one too"));
    args["words"] = std::string(200, 'w');
    EXPECT_TRUE(has(refused(on, "part.add", args), "too long for the trade page"));
    args["words"] = "Deep eye: caf\xc3\xa9.";
    EXPECT_TRUE(has(refused(on, "part.add", args), "one line of English letters"));
    args["words"] = "Deep eye: sees far.";
    args["picture"] = "warp";
    EXPECT_TRUE(has(refused(on, "part.add", args), "no item named warp. Its items are: spin_coil"));
    args.erase("picture");
    args.erase("like");
    EXPECT_FALSE(on.pack.unsaved());
    // One undo takes all of it back.
    args["picture"] = "Fuel";
    there_and_back(on, "part.add", args,
                   {"items.lua", "rules/items.json", "layouts/trade.json",
                    "layouts/engine_room.json", "tools/trade_pictures.json", "words/screens.json"});

    // Only the items' entries of the page are ever written, and only what the tool reads.
    const auto page = slurp(on.pack.dir() / "layouts/trade.json");
    auto other = json::parse(page);
    other["table_tile"] = 80;
    const auto kept =
        on.pack.stage({"test", "test", {{"layouts/trade.json", std::nullopt, other.dump()}}});
    ASSERT_FALSE(kept);
    EXPECT_TRUE(has(kept.error().message, "only what the trading page has for each item"));
    const auto words = slurp(on.pack.dir() / "words/screens.json");
    auto said = json::parse(words);
    said["trade"]["about"]["fuel"] = "Fuel.";
    said["trade"]["title"] = "Shop";
    EXPECT_FALSE(
        on.pack.stage({"test", "test", {{"words/screens.json", std::nullopt, said.dump()}}}));

    // A tool that does not say where it reads the entries would write over them.
    auto list = json::parse(slurp(on.pack.dir() / "tools/made_files.json"));
    list["tools"][0].erase("trade_page");
    spill(on.pack.dir() / "tools/made_files.json", list.dump());
    EXPECT_TRUE(has(refused(on, "part.add", args), "does not know where the tool reads"));
    list["tools"][0]["trade_page"] = {{"words", "words/screens.json"}, {"pictures", "game.toml"}};
    spill(on.pack.dir() / "tools/made_files.json", list.dump());
    EXPECT_TRUE(has(refused(on, "part.add", args), "\"trade_page\" must say where"));
    // (Nor would a tool that does not say it makes the columns keep one.)
    list["tools"][0]["trade_page"] = {{"words", "words/screens.json#trade/about"},
                                      {"pictures", "tools/trade_pictures.json"}};
    list["tools"][0].erase("part_columns");
    spill(on.pack.dir() / "tools/made_files.json", list.dump());
    const json without = run(on, "part.add", args);
    EXPECT_TRUE(says(without, "\"part_columns\": true"));
    EXPECT_FALSE(has(without["changed"].dump(), "engine_room"));
    run(on, "undo");
    // A page that no tool writes is changed by itself.
    list["tools"].erase(0);
    spill(on.pack.dir() / "tools/made_files.json", list.dump());
    EXPECT_EQ(run(on, "part.add", args)["changed"],
              json::array({"items.lua", "layouts/engine_room.json", "layouts/trade.json",
                           "rules/items.json"}));

    auto small = opened("starspeed_studio_parts_no_trade", small_flight);
    EXPECT_TRUE(has(refused(small, "part.add", {{"name", "Odd"}, {"words", "Odd: it is."}}),
                    "Leave words= out"));
    EXPECT_TRUE(has(refused(small, "part.add", {{"name", "Odd"}, {"picture", "eye"}}),
                    "Leave picture= out"));
}

TEST(StudioParts, APartCalledAsABayOrAKeyOfTheShipsFileTakesOnlyItsOwnAway) {
    auto on = opened("starspeed_studio_parts_names", small_flight);
    json ship = json::parse(slurp(on.pack.dir() / "rules/ship.json"));
    // (Every place of the file that can name a part, and a bay and a number called as one.)
    ship["numbers"] = {{"cells", 3}, {"part", 4}, {"mind", 5}};
    ship["above_count"] = {{"drive", {{"part", "coil"}, {"above", 3}, {"percent", 15}}}};
    ship["practice"] = {{"stores", {{"cell", 2}}}, {"without", {"eye"}}};
    ship["roles"] = {{"gauges", {"drive", "lance"}},
                     {"turret", {{"bay", "lance"}, {"heavy", {"emitter"}}}},
                     {"refit", {{"bays", {"drive"}}, {"spares", {"coil"}}}}};
    spill(on.pack.dir() / "rules/ship.json", ship.dump(2));
    const auto held = [](const studio::studio_session& of, const char* file) {
        return json::parse(*of.pack.read(file).value());
    };
    // The studio never makes an id that a file has as another word.
    for (const auto& [name, id] : std::map<std::string, std::string>{{"Drive", "drive_2"},
                                                                     {"Hull", "hull_2"},
                                                                     {"Part", "part_2"},
                                                                     {"Bays", "bays_2"},
                                                                     {"Trade", "trade_2"},
                                                                     {"Words", "words_2"}}) {
        run(on, "part.add", {{"name", name}, {"like", "coil"}, {"breaks_saves", true}});
        EXPECT_EQ(held(on, "rules/items.json")["items"].back()["id"], id) << name;
        run(on, "part.remove", {{"part", id}, {"breaks_saves", true}});
        EXPECT_EQ(held(on, "rules/ship.json"), ship) << name;
    }
    // One the pack has by hand, at every place: only what names the part goes.
    for (const std::string id : {"drive", "part", "sells", "new_ship"}) {
        auto by_hand = opened("starspeed_studio_parts_names_" + id, small_flight);
        json with = ship, items = held(by_hand, "rules/items.json"),
             prices = held(by_hand, "prices.json");
        const json items_were = items, prices_were = prices;
        items["items"].push_back({{"id", id},
                                  {"family", "ship"},
                                  {"kind", "fitted"},
                                  {"name", "Odd one"},
                                  {"added_later", true}});
        with["bays"][3]["sockets"][0]["takes"].push_back(id);
        with["bays"][4]["sockets"][0]["takes"].push_back(id);
        with["new_ship"]["fitted"]["drive"][4] = id;
        with["new_ship"]["spares"][id] = 1;
        with["above_count"]["turn"] = {{"part", id}, {"above", 3}, {"percent", 15}};
        with["practice"]["stores"][id] = 1;
        with["practice"]["without"].push_back(id);
        with["roles"]["turret"]["heavy"].push_back(id);
        with["roles"]["turret"]["mind"] = id;
        with["roles"]["fighter"] = {{"mind", id}};
        with["roles"]["weapon_jam"] = {{"bay", "drive"}, {"socket", 0}, {"part", id}};
        with["roles"]["refit"]["spares"].push_back(id);
        prices["species"]["wardens"]["sells"][id] = 3;
        spill(by_hand.pack.dir() / "rules/ship.json", with.dump(2));
        spill(by_hand.pack.dir() / "rules/items.json", items.dump(2));
        spill(by_hand.pack.dir() / "prices.json", prices.dump(2));
        const json found = run(by_hand, "part.mentions", {{"part", id}});
        for (const auto& one : found["found_by"])
            EXPECT_FALSE(one["file"] == "rules/ship.json" || one["file"] == "prices.json")
                << found.dump(1);
        run(by_hand, "part.remove",
            {{"part", id}, {"breaks_saves", true}, {"mentions_checked", true}});
        EXPECT_EQ(held(by_hand, "rules/ship.json"), ship) << id;
        EXPECT_EQ(held(by_hand, "rules/items.json"), items_were) << id;
        EXPECT_EQ(held(by_hand, "prices.json"), prices_were) << id;
        run(by_hand, "undo");
        EXPECT_EQ(held(by_hand, "rules/ship.json"), with) << id;
        run(by_hand, "redo");
        EXPECT_EQ(held(by_hand, "rules/ship.json"), ship) << id;
    }
}

TEST(StudioParts, WhatHoldsAPartInThePackIsSaid) {
    auto small = opened("starspeed_studio_parts_held", small_flight);
    EXPECT_TRUE(has(refused(small, "part.remove", {{"part", "eye"}}),
                    "layouts/engine_room.json has pictures made for it"));
    // A script that asks for it is a mention, and a person may say that it is none.
    run(small, "part.add", {{"name", "Odd thing"}});
    const auto script = small.pack.dir() / "scripts/odd.lua";
    run(small, "save");
    spill(script, "-- odd_thing in a comment\nreturn { count = 'have.odd_thing' }\n");
    auto again = studio::project::open(small.pack.dir(),
                                       starspeed::test_files::temp_root() / "parts_held_state");
    ASSERT_TRUE(again);
    studio::studio_session on{std::move(*again), STARSPEED_LAUNCHER, "test"};
    const json found = run(on, "part.mentions", {{"part", "odd_thing"}});
    ASSERT_EQ(found["found_by"].size(), 1u) << found.dump(1);
    EXPECT_EQ(found["found_by"][0]["line"], 2);
    EXPECT_EQ(found["needs_mentions_checked"], true);
    EXPECT_TRUE(has(refused(on, "part.remove", {{"part", "odd_thing"}, {"breaks_saves", true}}),
                    "scripts/odd.lua line 2"));
    run(on, "part.remove",
        {{"part", "odd_thing"}, {"mentions_checked", true}, {"breaks_saves", true}});

    auto ebb = opened("starspeed_studio_parts_ebb");
    // (Its engine room has a column of spares for each part it was drawn with.)
    EXPECT_TRUE(has(refused(ebb, "part.remove", {{"part", "scoop_pod"}}),
                    "layouts/engine_room.json has an empty column of spares in its place"));
    EXPECT_TRUE(has(refused(ebb, "part.show", {{"part", "warp"}}), "Its parts are: spin_coil"));
    auto trade = opened("starspeed_studio_parts_none", "packs/examples/small-trade");
    EXPECT_TRUE(has(refused(trade, "part.list", json::object()),
                    "the original games', which the program holds"));
}

// ---- everything the game trades in --------------------------------------------------------------

constexpr const char* small_trade = "packs/examples/small-trade";
constexpr const char* small_rooms = "packs/examples/small-rooms";

TEST(StudioItems, GoodsAreAddedInEveryPlaceAtOnceAndTheToolThatWritesThePagesKeepsThem) {
    auto on = opened("starspeed_studio_items_ebb");
    const auto was = files_of(on.pack);
    const std::string line = "Lamp salt: keeps a lamp burning in thin air.";
    const json args{{"name", "Lamp salt"},
                    {"like", "ballast_ice"},
                    {"words", line},
                    {"prices", {{"vellid", {{"sells", 3}, {"buys", nullptr}}}}},
                    {"in_new_game", 2}};
    const json added = run(on, "item.add", args);
    EXPECT_EQ(added["item"], "lamp_salt");
    EXPECT_TRUE(says(added, "The trade page shows Lamp salt with the plain picture"));
    EXPECT_TRUE(says(added, "The engine room shows Lamp salt while the ship holds any."));
    EXPECT_TRUE(says(added, "Games already begun know the new item too"));
    ASSERT_EQ(added["left"].size(), 2u) << added["left"].dump(1);
    EXPECT_TRUE(has(added["left"][0].get<std::string>(), "It has no picture of its own."));
    EXPECT_TRUE(has(added["left"][0].get<std::string>(), "python3 tools/layouts.py"));
    EXPECT_TRUE(has(added["left"][1].get<std::string>(), "with the plain picture"));

    const json shown = run(on, "item.show", {{"item", "lamp salt"}});
    EXPECT_EQ(shown["kind"], "carried");
    EXPECT_EQ(shown["family"], "cargo");
    EXPECT_EQ(shown["in_new_game"], 2);
    EXPECT_EQ(shown["trade_page"]["words"], line);
    EXPECT_TRUE(shown["trade_page"]["picture_of"].is_null());
    EXPECT_EQ(shown["trade_page"]["has_plain_picture"], true);
    const auto vellid = entry_of(shown["prices"], "people", "vellid");
    EXPECT_EQ(vellid["sells"], 3);
    EXPECT_TRUE(vellid["buys"].is_null());
    const json ice = run(on, "item.show", {{"item", "ballast_ice"}});
    EXPECT_EQ(entry_of(shown["prices"], "people", "orrow"),
              entry_of(ice["prices"], "people", "orrow"));
    EXPECT_EQ(ice["left"], json::array()) << ice["left"].dump(1);

    run(on, "save");
    const json room = json::parse(slurp(on.pack.dir() / "layouts/engine_room.json"));
    const json& entry = room["keepsakes"]["slots"].back();
    EXPECT_EQ(entry["item"], "lamp_salt");
    EXPECT_EQ(entry["about"], "Keeps a lamp burning in thin air.");
#ifndef _WIN32
    // The script writes every layout to the byte as they are now.
    const auto now = files_of(on.pack);
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
    EXPECT_TRUE(layouts_script(on.pack, ""));
    EXPECT_EQ(files_of(on.pack), now);
#endif
    // Another name and other words reach every place, and the tool still agrees.
    const json set = run(on, "item.set",
                         {{"item", "lamp_salt"},
                          {"values",
                           {{"words", "Grey salt: burns blue."},
                            {"name", "Grey salt"},
                            {"picture", "fuel"},
                            {"in_new_game", 0},
                            {"prices", {{"vellid", {{"sells", nullptr}}}}}}}});
    EXPECT_EQ(set["still_say"], json::array()) << set["still_say"].dump(1);
    run(on, "save");
    const json page = json::parse(slurp(on.pack.dir() / "layouts/trade.json"));
    EXPECT_EQ(page["words"]["items"].back(), "Grey salt");
    EXPECT_EQ(page["words"]["about"].back(), "Grey salt: burns blue.");
    EXPECT_EQ(page["items"]["pictures"].back(), page["items"]["pictures"][16]);
    EXPECT_EQ(held_file(on, "layouts/engine_room.json")["keepsakes"]["slots"].back()["about"],
              "Burns blue.");
    EXPECT_FALSE(held_file(on, "content/starting_goods.json").contains("lamp_salt"));
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
    // The commands of words reach the same places.
    run(on, "words.set",
        {{"place", "words/screens.json#trade/about/lamp_salt"},
         {"text", "Grey salt: burns green."}});
    const json named =
        run(on, "words.set",
            {{"place", "rules/items.json#items/lamp_salt/name"}, {"text", "Green salt"}});
    EXPECT_EQ(named["done_by"], "item.set");
    run(on, "save");
    const json hold = held_file(on, "layouts/engine_room.json")["keepsakes"]["slots"].back();
    EXPECT_EQ(hold["name"], "Green salt");
    EXPECT_EQ(hold["about"], "Burns green.");
    EXPECT_EQ(held_file(on, "layouts/trade.json")["words"]["about"].back(),
              "Green salt: burns green.");
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
    expect_true_ledgers(on.pack, {"words/screens.json"});
    // The plain picture comes back for an added item, and for no other.
    const json no_picture{{"picture", nullptr}};
    run(on, "item.set", {{"item", "lamp_salt"}, {"values", no_picture}});
    run(on, "save");
    const json plain = held_file(on, "layouts/trade.json")["items"];
    EXPECT_EQ(plain["pictures"].back(), plain["unpictured"]);
    EXPECT_FALSE(held_file(on, "tools/trade_pictures.json").contains("lamp_salt"));
#ifndef _WIN32
    EXPECT_TRUE(layouts_script(on.pack, " --check"));
#endif
    EXPECT_TRUE(has(refused(on, "item.set", {{"item", "ballast_ice"}, {"values", no_picture}}),
                    "has a picture of its own"));

    const json found = run(on, "item.mentions", {{"item", "lamp_salt"}});
    EXPECT_EQ(found["can_be_removed"], true) << found.dump(1);
    EXPECT_TRUE(has(refused(on, "item.remove", {{"item", "lamp_salt"}}), "breaks_saves=true"));
    run(on, "item.remove", {{"item", "lamp_salt"}, {"breaks_saves", true}});
    run(on, "save");
    for (const auto& [file, text] : files_of(on.pack))
        EXPECT_EQ(text, was.at(file)) << file;
}

TEST(StudioItems, AnItemOfAPackWithoutAToolIsAddedAndTakenBack) {
    auto trade = opened("starspeed_studio_items_trade", small_trade);
    there_and_back(trade, "item.add",
                   {{"name", "Salt"},
                    {"like", "oil"},
                    {"family", "spice"},
                    {"words", "Salt: for the winter's fish."}},
                   {"rules/items.json", "layouts/trade.json", "prices.json", "talk_prices.json"});
    // (A pack may have no page and no ship of its own.)
    auto rooms = opened("starspeed_studio_items_rooms", small_rooms);
    const json added = run(rooms, "item.add", {{"name", "Nails"}, {"kind", "carried"}});
    ASSERT_EQ(added["left"].size(), 1u) << added.dump(1);
    EXPECT_TRUE(has(added["left"][0].get<std::string>(), "Nobody sells Nails"));
    EXPECT_EQ(run(rooms, "item.set", {{"item", "nails"}, {"values", {{"in_new_game", 3}}}})["left"],
              json::array());
    for (const char* const pack : {"games/long_ebb", small_flight, small_trade, small_rooms}) {
        auto on = opened("starspeed_studio_items_left", pack);
        for (auto whole = run(on, "item.list"); const auto& one : whole["items"])
            EXPECT_EQ(one["things_left"], 0)
                << pack << run(on, "item.show", {{"item", one["item"]}}).dump(1);
    }
}

TEST(StudioItems, WhatAnItemCannotBeIsRefusedInWords) {
    auto on = opened("starspeed_studio_items_refused", small_trade);
    const auto add = [&](json args) {
        args["words"] = "Salt: for fish.";
        args["name"] = "Salt";
        return refused(on, "item.add", args);
    };
    EXPECT_TRUE(has(add({}), "Say of what kind the item is, for example kind=carried"));
    EXPECT_TRUE(
        has(add({{"kind", "goods"}}), "The kinds are fitted (a part of the ship), carried"));
    EXPECT_TRUE(has(add({{"kind", "tank"}, {"picture", "oil"}}),
                    "The pack has fuel in the fuel tank already"));
    EXPECT_TRUE(has(add({{"kind", "carried"}, {"like", "fuel"}}), "whose kind is tank"));
    EXPECT_TRUE(has(add({{"like", "oil"}, {"family", "Fine goods"}}), "must be a plain name"));
    EXPECT_TRUE(has(add({{"like", "oil"}, {"prices", {{"nobody", {{"sells", 2}}}}}}),
                    "Prices belong to a people"));
    EXPECT_TRUE(has(add({{"like", "oil"}, {"prices", {{"wickers", {{"asks", 2}}}}}}),
                    "A price is sells or buys, and not asks. For example: prices="));
    EXPECT_TRUE(has(add({{"like", "oil"}, {"in_new_game", -1}}), "from 0 to 100000"));
    const auto set = [&](const char* item, const json& values) {
        return refused(on, "item.set", {{"item", item}, {"values", values}});
    };
    EXPECT_TRUE(has(set("oil", json::object()), "The values of an item are: name, words"));
    EXPECT_TRUE(has(set("oil", {{"kind", "fitted"}}), "The kind of an item cannot be changed"));
    EXPECT_TRUE(has(set("oil", {{"weight", 2}}), "An item has no value named weight"));
    EXPECT_TRUE(has(set("oil", {{"name", 2}}), "The value name must be a text"));
    EXPECT_TRUE(has(set("oil", {{"picture", "oil"}}), "the id or name of another item"));
    EXPECT_TRUE(has(set("oil", {{"words", std::string(300, 'w')}}), "too long for the trade page"));
    EXPECT_TRUE(has(set("fuel", {{"in_new_game", 2}}), "A new game begins with a full tank"));
    EXPECT_TRUE(has(set("fuel", {{"currency", true}}), "cannot be the money"));
    EXPECT_FALSE(on.pack.unsaved());
    // One money at a time.
    const auto money = [](bool is) {
        return json{{"item", "tea"}, {"values", {{"currency", is}}}, {"breaks_saves", true}};
    };
    EXPECT_TRUE(has(set("tea", {{"currency", true}}), "give breaks_saves=true"));
    run(on, "item.set", money(true));
    EXPECT_TRUE(has(set("oil", {{"currency", true}}), "The pack's money is tea"));
    run(on, "item.set", money(false));
    EXPECT_EQ(held_file(on, "rules/items.json"),
              json::parse(slurp(on.pack.dir() / "rules/items.json")));
}

TEST(StudioItems, AnItemThatThePackNeedsIsNotRemovedUnasked) {
    auto ebb = opened("starspeed_studio_items_needed");
    // (Mining gives it, conversations ask for it, and its price stands in tables.)
    const auto why = refused(ebb, "item.remove", {{"item", "ballast_ice"}, {"breaks_saves", true}});
    EXPECT_TRUE(has(why, "because the pack still mentions it")) << why;
    EXPECT_TRUE(has(why, "The command item.mentions item=ballast_ice lists them all")) << why;
    EXPECT_TRUE(has(refused(ebb, "item.remove", {{"item", "scoop_pod"}, {"breaks_saves", true}}),
                    "The studio cannot remove this item, because layouts/engine_room.json"));
    // A tool that does not say it makes the engine room's entries would write over one.
    auto list = json::parse(slurp(ebb.pack.dir() / "tools/made_files.json"));
    list["tools"][0].erase("hold_slots");
    spill(ebb.pack.dir() / "tools/made_files.json", list.dump());
    const json added = run(
        ebb, "item.add", {{"name", "Lamp salt"}, {"like", "ballast_ice"}, {"words", "Lamp salt."}});
    EXPECT_FALSE(has(added["changed"].dump(), "engine_room"));
    EXPECT_TRUE(has(added["left"].dump(), "does not show it among what is in the hold"));
    EXPECT_TRUE(
        has(refused(ebb, "item.remove", {{"item", "ballast_ice"}}), "\"hold_slots\": true"));
    list["tools"][0]["hold_slots"] = 1;
    spill(ebb.pack.dir() / "tools/made_files.json", list.dump());
    EXPECT_TRUE(has(refused(ebb, "item.add", {{"name", "Odd"}, {"like", "ballast_ice"}}),
                    "\"hold_slots\" must be true or false."));
}

TEST(StudioItems, OnlyTheEntriesOfTheHoldChangeInTheEngineRoom) {
    auto on = opened("starspeed_studio_items_room");
    auto room = json::parse(slurp(on.pack.dir() / "layouts/engine_room.json"));
    room["key_step"] = 16;
    const auto kept =
        on.pack.stage({"test", "test", {{"layouts/engine_room.json", std::nullopt, room.dump()}}});
    ASSERT_FALSE(kept);
    EXPECT_TRUE(has(kept.error().message, "only what the engine room has for the items in the "
                                          "hold"));
    const std::string flat = "{\"a\": [{\"b\": 1}]}",
                      tall = "{\n \"a\": [\n  {\n   \"b\": 1\n  }\n ]\n}";
    EXPECT_EQ(*studio::json_append_alike(flat, "a", {{"b", 2}, {"c", 3}}),
              "{\"a\": [{\"b\": 1}, {\"b\": 2, \"c\": 3}]}");
    EXPECT_EQ(*studio::json_append_alike(tall, "a", {{"b", 2}, {"c", 3}}),
              "{\n \"a\": [\n  {\n   \"b\": 1\n  },\n  {\n   \"b\": 2,\n   \"c\": 3\n  }\n ]\n}");
}
