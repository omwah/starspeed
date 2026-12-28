// starspeed-studio's commands for how fights feel: every number of the two files is told in a
// group, a change is one step that gives every byte back when it is undone, what would make a fight
// broken is refused whichever command makes it, and a set that is kept brings the same fights back.
#include "core/sha256.h"
#include "studio/core/commands.h"
#include "studio/core/data_fields.h"
#include "studio/core/feel_facts.h"
#include "studio/core/held_game.h"
#include "studio/core/kept_sets.h"
#include "studio/core/pack_lists.h"
#include "studio/core/project.h"
#include "studio/core/value_units.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

constexpr const char* long_ebb = "games/long_ebb";
constexpr const char* small_flight = "packs/examples/small-flight";
constexpr const char* numbers = "rules/fight.json";
constexpr const char* world = "rules/fight_world.json";

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void spill(const fs::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

studio::studio_session opened(const std::string& name, const std::string& pack = long_ebb) {
    const fs::path work = starspeed::test_files::temp_root() / name;
    fs::remove_all(work);
    fs::create_directories(work);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / pack, work / "pack", fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), STARSPEED_LAUNCHER, "test"};
}

json run(studio::studio_session& on, const std::string& command,
         const json& args = json::object()) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_TRUE(done) << command << ": " << done.error().message;
    return done ? *done : json();
}

std::string refused(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_FALSE(done) << command << " was not refused: " << args.dump();
    return done ? std::string() : done.error().message;
}

testing::AssertionResult has(const std::string& text, const std::string& words) {
    if (text.find(words) != std::string::npos)
        return testing::AssertionSuccess();
    return testing::AssertionFailure() << "not in it: " << words << "\n" << text;
}

testing::AssertionResult says(const json& answer, const std::string& words) {
    return has(answer.value("says", json::array()).dump(1), words);
}

/// Every file of the pack as it is on the disk.
std::map<std::string, std::string> bytes_of(const studio::project& pack) {
    std::map<std::string, std::string> out;
    for (const auto& file : pack.files())
        out[file] = slurp(pack.dir() / file);
    return out;
}

/// Expects the checksums the pack's ledgers have of the two files to be those of the files.
void expect_true_ledgers(const studio::project& pack) {
    for (const auto& ledger : pack.files())
        if (studio::is_ledger(ledger))
            for (const char* const file : {numbers, world})
                if (const auto listed = studio::checksum_in(slurp(pack.dir() / ledger), file)) {
                    const auto text = slurp(pack.dir() / file);
                    EXPECT_EQ(*listed,
                              starspeed::core::sha256_hex(std::span(
                                  reinterpret_cast<const std::uint8_t*>(text.data()), text.size())))
                        << file;
                }
}

json set_values(const json& values) {
    return {{"values", values}};
}

} // namespace

TEST(StudioFeel, EveryNumberOfTheTwoFilesIsInOneGroupWithItsMeaning) {
    std::set<std::pair<std::string, std::string>> listed;
    std::set<std::string> names;
    for (const auto& [group, value] : studio::feel_values()) {
        EXPECT_TRUE(listed.emplace(value.file, value.at).second) << value.at << " is there twice";
        EXPECT_TRUE(names.insert(value.name).second) << value.name << " is the name of two";
        EXPECT_FALSE(group.empty());
    }
    for (const auto& field : starspeed::games::combat::fight_number_fields())
        EXPECT_TRUE(listed.contains({numbers, std::string(field.key)})) << field.key;
    for (const auto& field : starspeed::games::combat::fight_world_fields())
        EXPECT_TRUE(listed.contains({world, std::string(field.key)})) << field.key;
    EXPECT_EQ(listed.size(), starspeed::games::combat::fight_number_fields().size() +
                                 starspeed::games::combat::fight_world_fields().size());

    for (const char* const pack : {long_ebb, small_flight}) {
        auto on = opened("starspeed_studio_feel_groups", pack);
        const json all = run(on, "fight.show");
        EXPECT_TRUE(all["take_care"].empty()) << all["take_care"].dump(1);
        std::size_t count = 0;
        for (const auto& [group, values] : all["groups"].items()) {
            count += values.size();
            const json told = run(on, "fight.show", {{"group", group}});
            for (const auto& [name, value] : told["values"].items()) {
                EXPECT_FALSE(value.value("meaning", "").empty()) << name;
                EXPECT_FALSE(value.value("may_be", "").empty()) << name;
                EXPECT_TRUE(value["value"].is_number_integer()) << name;
                EXPECT_EQ(value.contains("note"), group == "not read") << name;
            }
        }
        EXPECT_EQ(count, listed.size()) << pack;
        EXPECT_FALSE(on.pack.unsaved());
    }
}

TEST(StudioFeel, AGroupIsToldInUnitsAPersonKnows) {
    auto on = opened("starspeed_studio_feel_units");
    const json gun = run(on, "fight.show", {{"group", "Gun"}})["values"];
    EXPECT_EQ(gun["gun_speed"]["value"], 800);
    EXPECT_EQ(gun["gun_speed"]["as_flown"], 1600);
    EXPECT_EQ(gun["gun_speed"]["comes_to"], "125 metres a second");
    EXPECT_EQ(gun["gun_speed"]["unit"], "In speed units, 12.8 to a metre a second");
    const json comes_to = run(on, "fight.show")["comes_to"];
    // (100 units ahead of the middle, and 24 frames of 200 units.)
    EXPECT_EQ(comes_to["gun_reach"], "204.2 metres");
    EXPECT_EQ(comes_to["top_speed"], "14.1 metres a second");
    EXPECT_TRUE(has(refused(on, "fight.show", {{"group", "guns"}}), "The groups are: pace, body"));
}

TEST(StudioFeel, APackWithoutSuchFightsIsToldSo) {
    auto on = opened("starspeed_studio_feel_none", "packs/examples/small-trade");
    for (const char* const command : {"fight.show", "fight.kept"})
        EXPECT_TRUE(has(refused(on, command, json::object()), "flies no fights")) << command;
    EXPECT_TRUE(has(refused(on, "fight.set", set_values({{"gun_speed", 1}})), "flies no fights"));
    EXPECT_TRUE(has(refused(on, "fight.keep", {{"name", "a"}}), "flies no fights"));
}

TEST(StudioFeel, AChangeSavedAndUndoneGivesEveryByteBack) {
    for (const char* const pack : {long_ebb, small_flight}) {
        auto on = opened("starspeed_studio_feel_bytes", pack);
        const auto before = bytes_of(on.pack);
        // (Values of both files, one of which the smaller pack does not give.)
        const json made =
            run(on, "fight.set",
                set_values({{"player_radius", 300}, {"scenery_bodies", 3}, {"restitution", 500}}));
        EXPECT_EQ(made["changes"].size(), 3u);
        run(on, "save");
        expect_true_ledgers(on.pack);
        EXPECT_NE(bytes_of(on.pack), before);
        run(on, "undo");
        EXPECT_EQ(bytes_of(on.pack), before) << pack << " after one undo";
    }
}

TEST(StudioFeel, WhatAChangeComesToIsSaid) {
    auto on = opened("starspeed_studio_feel_says");
    const json quick = run(on, "fight.set", set_values({{"gun_speed", 400}}));
    EXPECT_TRUE(says(quick, "The speed of a shot of the main gun is now 62.5 metres a second. It "
                            "was 125 metres a second."));
    EXPECT_TRUE(says(quick, "The reach of the main gun is now 104.2 metres."));
    EXPECT_TRUE(says(quick, "Games already begun take the change too."));
    const json slow = run(on, "fight.set", set_values({{"player_speed_percent", 250}}));
    EXPECT_TRUE(says(slow, "The top speed as flown of a new game's ship is now"));
    const json same = run(on, "fight.set", set_values({{"gun_speed", 400}}));
    EXPECT_TRUE(says(same, "Nothing changed"));
}

TEST(StudioFeel, WhatIsWrongIsRefusedInPlainWords) {
    auto on = opened("starspeed_studio_feel_refused");
    const auto set = [&](const json& values) {
        return refused(on, "fight.set", set_values(values));
    };
    EXPECT_TRUE(has(set(json::object()), "values={\"gun_speed\": 900}"));
    EXPECT_TRUE(has(set({{"gun_sped", 1}}), "Those with a name like it are: gun_ahead, gun_speed"));
    EXPECT_TRUE(has(set({{"gun_speed", 99999}}), "a whole number from 0 to 32767"));
    EXPECT_TRUE(has(set({{"player_top_speed", 50}}), "Change player_speed_percent"));
    EXPECT_TRUE(has(set({{"world", "narrow"}}), "no value named world"));
    // (The game's own reader has the last word on what goes together.)
    EXPECT_TRUE(has(set({{"shake_least", 200}}), "the game would not read it"));
    EXPECT_FALSE(on.pack.unsaved());
}

// A fight nobody could play is refused by every command that changes such a value.
TEST(StudioFeel, ABrokenFightIsRefusedWhicheverCommandMakesIt) {
    auto on = opened("starspeed_studio_feel_broken");
    const std::map<std::string, std::pair<json, std::string>> broken{
        {"gun", {{{"gun_speed", 0}}, "the shots of the main gun would stand still"}},
        {"short", {{{"gun_speed", 3}, {"gun_life_ticks", 1}}, "before it is clear of the ship"}},
        {"bolt", {{{"bolt_speed", 0}}, "shots of the turret and of a flown fighter"}},
        {"turn", {{{"player_turn_rate", 0}}, "the player's ship could not turn"}},
        {"thrust", {{{"thrust_accel", 1}, {"thrust_power_ref", 32767}}, "too weak to move it"}},
        {"blasters", {{{"blaster_full", 64}}, "would never fire"}}};
    for (const auto& [what, one] : broken) {
        SCOPED_TRACE(what);
        EXPECT_TRUE(has(refused(on, "fight.set", set_values(one.first)), one.second));
        EXPECT_TRUE(has(refused(on, "ship.set", set_values(one.first)), one.second));
    }
    EXPECT_TRUE(has(refused(on, "data.set", {{"file", numbers}, {"at", "gun_speed"}, {"value", 0}}),
                    "Give gun_speed a value above 0"));
    EXPECT_FALSE(on.pack.unsaved());
    // A pack that is so already can still be changed, and mended.
    auto text = slurp(on.pack.dir() / numbers);
    const std::string was = "\"gun_speed\": 800";
    ASSERT_NE(text.find(was), std::string::npos);
    text.replace(text.find(was), was.size(), "\"gun_speed\": 0");
    spill(on.pack.dir() / numbers, text);
    EXPECT_EQ(run(on, "fight.show")["take_care"].size(), 1u);
    run(on, "fight.set", set_values({{"restitution", 400}}));
    run(on, "fight.set", set_values({{"gun_speed", 700}}));
    EXPECT_TRUE(run(on, "fight.show")["take_care"].empty());
}

TEST(StudioFeel, AStrangeFightIsMadeAndWarnedOf) {
    auto on = opened("starspeed_studio_feel_strange");
    const std::vector<std::pair<json, std::string>> strange{
        {{{"thrust_accel", 2}}, "to reach its top speed, which is longer than many fights last"},
        {{{"player_speed_percent", 5}}, "so it hardly moves"},
        {{{"gun_speed", 200}, {"gun_life_ticks", 60}}, "so it can outrun the shots"},
        {{{"cannon_damage", 0}}, "do no damage, because cannon_damage is 0"},
        {{{"blaster_rise", 0}}, "never charged again"},
        {{{"damage_per_hull", 100}}, "ship is gone only after damage of 100 times its hull"},
        {{{"flee_distance", 32767}}, "so the end of a fight takes long"},
        {{{"bolt_radius", 32767}}, "are larger than the player's ship"},
        {{{"unguided_limit", 0}}, "No craft without guidance can be launched"},
        {{{"come_home_distance", 500}}, "A launched craft turns back 41.7 metres from the ship"},
        {{{"wingman_clear", 3000}}, "breaks off before it is near enough to fire"},
        {{{"hold_torque", 0}, {"spin_decay_frames", 0}}, "never stops by itself"},
        {{{"substeps_most", 2}, {"pair_steps_most", 2}}, "pass through each other"},
        {{{"player_radius", 5200}, {"gun_life_ticks", 40}},
         "starts a fight touching the player's ship"}};
    for (const auto& [values, words] : strange) {
        SCOPED_TRACE(values.dump());
        const json made = run(on, "fight.set", set_values(values));
        EXPECT_TRUE(says(made, words));
        EXPECT_TRUE(says(made, "Take care: "));
        // (Once it is so, another change does not say it again.)
        EXPECT_FALSE(says(run(on, "fight.set", set_values({{"friction", 150}})), words));
        run(on, "undo");
        run(on, "undo");
    }
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioFeel, ANumberNoFightOfThePackReadsIsToldToDoNothing) {
    auto on = opened("starspeed_studio_feel_idle");
    const json halt = run(on, "fight.set", set_values({{"halt_damage", 70}}));
    EXPECT_TRUE(says(halt, "halt_damage of rules/fight.json does nothing in this pack's fights"));
    EXPECT_TRUE(says(run(on, "fight.set", set_values({{"sight_range", 0}})),
                     "sight_range of rules/fight.json does nothing in this pack's fights"));
    const json rest =
        run(on, "data.set", {{"file", numbers}, {"at", "bump_rest_frames"}, {"value", 31}});
    EXPECT_TRUE(says(rest, "The one these fights read is bump_rest_frames of "
                           "rules/fight_world.json"));
    // The two of that name are changed each by its own.
    run(on, "fight.set", set_values({{"bump_rest_frames", 12}, {"narrow.bump_rest_frames", 13}}));
    EXPECT_EQ(run(on, "data.get", {{"file", world}, {"at", "bump_rest_frames"}})["value"], 12);
    EXPECT_EQ(run(on, "data.get", {{"file", numbers}, {"at", "bump_rest_frames"}})["value"], 13);
}

TEST(StudioFeel, ASetIsKeptComparedAndUsedAgain) {
    for (const char* const pack : {long_ebb, small_flight}) {
        SCOPED_TRACE(pack);
        auto on = opened("starspeed_studio_feel_kept", pack);
        const auto before = bytes_of(on.pack);
        EXPECT_TRUE(run(on, "fight.kept")["sets"].empty());
        run(on, "fight.keep", {{"name", "as it was"}});
        EXPECT_FALSE(on.pack.unsaved()) << "a set is no part of the pack";
        run(on, "fight.set", set_values({{"player_radius", 300}, {"scenery_bodies", 3}}));
        run(on, "fight.keep", {{"name", "Heavy"}});
        run(on, "save");
        run(on, "fight.set", set_values({{"player_radius", 280}}));
        const json kept = run(on, "fight.kept")["sets"];
        ASSERT_EQ(kept.size(), 2u);
        EXPECT_EQ(kept[0], (json{{"name", "as it was"}, {"differs_in", 2}}));
        EXPECT_EQ(kept[1], (json{{"name", "Heavy"}, {"differs_in", 1}}));

        const json two = run(on, "fight.compare", {{"a", "as it was"}, {"b", "heavy"}});
        ASSERT_EQ(two["differ"].size(), 2u) << two.dump(1);
        EXPECT_EQ(two["differ"][0]["value"], "player_radius");
        EXPECT_EQ(two["differ"][0]["b"], 300);
        EXPECT_EQ(two["differ"][0]["b_comes_to"], "12.5 metres");
        EXPECT_EQ(two["differ"][1]["value"], "scenery_bodies");
        const json one = run(on, "fight.compare", {{"a", "Heavy"}});
        ASSERT_EQ(one["differ"].size(), 1u);
        EXPECT_EQ(one["differ"][0]["b"], 280);
        EXPECT_TRUE(says(one, "b is the pack as it is now"));

        // It is one change, and with it every byte is as before.
        const json used = run(on, "fight.use", {{"name", "as it was"}});
        EXPECT_EQ(used["changes"].size(), 2u);
        run(on, "save");
        EXPECT_EQ(bytes_of(on.pack), before);
        run(on, "undo");
        run(on, "undo");
        EXPECT_EQ(run(on, "fight.compare", {{"a", "heavy"}})["differ"].size(), 0u);
        run(on, "undo");
        EXPECT_EQ(bytes_of(on.pack), before);

        EXPECT_TRUE(has(refused(on, "fight.keep", {{"name", "heavy"}}), "replace=true"));
        run(on, "fight.keep", {{"name", "heavy"}, {"replace", true}});
        EXPECT_EQ(run(on, "fight.compare", {{"a", "heavy"}, {"b", "as it was"}})["differ"].size(),
                  0u);
        run(on, "fight.forget", {{"name", "HEAVY"}});
        EXPECT_TRUE(
            has(refused(on, "fight.use", {{"name", "heavy"}}), "The sets kept are: as it was."));
        for (const char* const name : {"", " a", "two\nlines", "\xff"})
            EXPECT_TRUE(has(refused(on, "fight.keep", {{"name", name}}), "1 to 60 letters"));
    }
}

TEST(StudioFeel, TheNameOfASetIsCountedInLetters) {
    auto on = opened("starspeed_studio_feel_letters");
    std::string name;
    for (int i = 0; i < 60; ++i)
        name += "\xC3\xA9";
    run(on, "fight.keep", {{"name", name}});
    EXPECT_TRUE(has(refused(on, "fight.keep", {{"name", name + "e"}}), "1 to 60"));
}

TEST(StudioFeel, ASetOfAnotherVersionIsUsedAsFarAsItGoes) {
    auto on = opened("starspeed_studio_feel_versions");
    const auto game = studio::read_game(on.pack);
    ASSERT_TRUE(game);
    auto set = studio::numbers_of(*game, "older");
    // (Kept before the game had the one, and when it had another.)
    set.files[numbers].erase("spin_rate");
    set.files[world]["bounce_of_old"] = 3;
    set.files[world]["restitution"] = 700;
    ASSERT_TRUE(studio::keep_set(on.pack, set));
    const json used = run(on, "fight.use", {{"name", "older"}});
    ASSERT_EQ(used["changes"].size(), 1u) << used.dump(1);
    EXPECT_EQ(used["changes"][0]["now"], 700);
    EXPECT_TRUE(says(used, "The set does not have spin_rate, so it stays as the pack has it."));
    EXPECT_TRUE(says(used, "bounce_of_old of rules/fight_world.json, which this version of the "
                           "game does not have"));
    // One that would make the fights broken is not taken, and a file nobody can read is told of.
    set.files[numbers]["gun_speed"] = 0;
    ASSERT_TRUE(studio::keep_set(on.pack, set));
    EXPECT_TRUE(has(refused(on, "fight.use", {{"name", "older"}}), "would stand still"));
    spill(on.pack.state_dir() / "fight-sets" / "torn.json", "{");
    const json kept = run(on, "fight.kept");
    EXPECT_EQ(kept["sets"].size(), 1u);
    EXPECT_TRUE(says(kept, "The studio cannot read a kept set of values, the file torn.json"));
}

TEST(StudioFeel, TheUnitsAreCalledTheSameInTheWindow) {
    const json words =
        json::parse(slurp(fs::path(STARSPEED_SOURCE_DIR) / "app/studio/lang/en.json"));
    for (const auto& [group, value] : studio::feel_values()) {
        const auto unit = studio::unit_of(value.name, value.file);
        if (!unit.empty()) {
            EXPECT_EQ(words.value("ships.unit." + unit, ""), studio::unit_words(unit))
                << value.name;
        }
    }
}

#ifndef _WIN32
TEST(StudioFeel, AFightIsTriedWithASetWithoutThePackTakingIt) {
    auto on = opened("starspeed_studio_feel_tried");
    const fs::path work = on.pack.dir().parent_path();
    spill(work / "game",
          "#!/bin/sh\ncp \"$2/rules/fight.json\" '" + work.string() + "/seen.json'\nexit 0\n");
    fs::permissions(work / "game", fs::perms::owner_all);
    on.game = work / "game";
    run(on, "fight.set", set_values({{"gun_speed", 500}}));
    run(on, "fight.keep", {{"name", "slow shots"}});
    run(on, "undo");
    const json tried = run(on, "ship.try", {{"against", "orrow"}, {"set", "slow shots"}});
    EXPECT_EQ(tried["fight"]["set"], "slow shots");
    EXPECT_EQ(json::parse(slurp(work / "seen.json"))["gun_speed"], 500);
    EXPECT_FALSE(on.pack.unsaved());
    run(on, "ship.try", {{"against", "orrow"}});
    EXPECT_EQ(slurp(work / "seen.json"), slurp(on.pack.dir() / numbers));
    EXPECT_TRUE(has(refused(on, "ship.try", {{"against", "orrow"}, {"set", "fast"}}),
                    "The sets kept are: slow shots."));
}

// A fight of each pack is flown by the game, and its pictures compared: as the pack is shipped, as
// it is after a set was kept, other numbers tried and saved and the set used again, and with one
// number changed.
TEST(StudioFeel, TheFightsAreTheSameUntilANumberIsChanged) {
    for (const char* const pack : {long_ebb, small_flight}) {
        SCOPED_TRACE(pack);
        auto on = opened("starspeed_studio_feel_flown", pack);
        const fs::path work = on.pack.dir().parent_path();
        const json peoples = run(on, "fleet.list")["peoples"];
        int people = 0;
        for (const auto& one : peoples)
            if (one["editable"] == true && people == 0)
                people =
                    studio::read_game(on.pack)->data().species_of(one["people"].get<std::string>());
        ASSERT_GT(people, 0);
        std::string keys = "starspeed-input 1\nseed 3\nintro 0\n30 down key:left\n";
        for (int at = 60; at < 900; at += 40) {
            const auto line = [&](int tick, const std::string& what) {
                keys += std::to_string(tick) + " " + what + "\n";
            };
            line(at, "down key:return");
            line(at + 8, "up key:return");
            line(at + 20, "mark at" + std::to_string(at));
            if (at == 220)
                line(at + 25, "up key:left");
        }
        spill(work / "keys.input", keys + "1200 end\n");
        const auto flown = [&](const fs::path& of) {
            const auto hashes = work / "hashes.txt";
            fs::remove(hashes);
            const std::string command =
                std::string("SDL_VIDEODRIVER=dummy \"") + STARSPEED_LAUNCHER + "\" --data \"" +
                of.string() + "\" --fight " + std::to_string(people) +
                ":0 --no-sound --save-dir \"" + (work / "saves").string() + "\" --mods \"" +
                (work / "mods").string() + "\" --replay \"" + (work / "keys.input").string() +
                "\" --software --picture-hashes \"" + hashes.string() + "\" > \"" +
                (work / "said.txt").string() + "\" 2>&1";
            EXPECT_EQ(std::system(command.c_str()), 0) << slurp(work / "said.txt");
            return slurp(hashes);
        };
        const auto shipped = flown(fs::path(STARSPEED_SOURCE_DIR) / pack);
        EXPECT_GT(shipped.size(), 100u) << slurp(work / "said.txt");
        run(on, "fight.keep", {{"name", "shipped"}});
        run(on, "fight.set", set_values({{"player_turn_rate", 3000}}));
        run(on, "save");
        EXPECT_NE(flown(on.pack.dir()), shipped);
        run(on, "fight.use", {{"name", "shipped"}});
        run(on, "save");
        EXPECT_EQ(flown(on.pack.dir()), shipped);
    }
}
#endif
