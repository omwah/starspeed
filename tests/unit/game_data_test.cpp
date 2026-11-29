#include <gtest/gtest.h>

#include "games/common/campaign/game_data_files.h"

#include <string>

using namespace starspeed::games;
using common::add_game_data;
using common::check_game_data;

TEST(game_data, the_shipped_files_are_read_and_name_only_what_there_is) {
    for (const auto& [module, last, clusters] : {std::tuple{"starspeed.lightspeed", 18, 2u},
                                                 std::tuple{"starspeed.hyperspeed", 30, 4u}}) {
        const auto data = common::shipped_game_data(module);
        ASSERT_TRUE(data) << data.error().message;
        EXPECT_EQ(data->species_list.size(), static_cast<std::size_t>(last - 1)) << module;
        EXPECT_EQ(data->last_species(), last);
        EXPECT_EQ(data->clusters.size(), clusters);
        const auto checked = check_game_data(*data, combat::species_makers::shipped(), combat::stats_book::shipped());
        EXPECT_TRUE(checked) << checked.error().message;
        for (int number = 2; number <= last; ++number) {
            const auto* traits = data->traits(number);
            ASSERT_NE(traits, nullptr) << number;
            EXPECT_EQ(traits->fight, combat::original_fight(number));
            EXPECT_EQ(data->species_of(traits->name), number);
        }
        EXPECT_EQ(data->traits(hooks::player_species), nullptr);
        EXPECT_EQ(data->species_of("nobody"), hooks::no_species);
    }
}

TEST(game_data, a_later_file_replaces_the_entries_it_names) {
    hooks::game_data data;
    ASSERT_TRUE(add_game_data(data, "species.json",
                              R"({"species": [{"number": 5, "name": "fel"}, {"number": 3, "name": "other"}]})"));
    ASSERT_TRUE(add_game_data(data, "species.json", R"({"species": [{"number": 5, "name": "new_fel"}]})"));
    ASSERT_EQ(data.species_list.size(), 2u);
    EXPECT_EQ(data.species_list[0].name, "other");
    EXPECT_EQ(data.species_of("new_fel"), 5);
}

TEST(game_data, what_it_cannot_read_is_refused_and_changes_nothing) {
    hooks::game_data data;
    for (const char* bad : {"[]", "{", R"({"species": {}})", R"({"species": [{"name": "x"}]})",
                            R"({"species": [{"number": 1, "name": "x"}]})",
                            R"({"species": [{"number": 31, "name": "x"}]})", R"({"species": [{"number": 2}]})",
                            R"({"species": [{"number": 2, "name": "A B"}]})",
                            R"({"species": [{"number": 2, "name": "x", "colour": 1}]})",
                            R"({"species": [{"number": 2, "name": "x"}, {"number": "3", "name": "y"}]})"})
        EXPECT_FALSE(add_game_data(data, "species.json", bad)) << bad;
    EXPECT_FALSE(add_game_data(data, "other.json", "{}"));
    EXPECT_TRUE(data.species_list.empty());
}

TEST(game_data, a_name_nothing_is_registered_under_is_refused) {
    for (const char* field : {"fight", "stats", "aftermath", "stock"}) {
        hooks::game_data data;
        ASSERT_TRUE(add_game_data(data, "species.json",
                                  std::string(R"({"species": [{"number": 2, "name": "x", ")") + field +
                                      R"(": "nothing"}]})"));
        const auto checked = check_game_data(data, combat::species_makers::shipped(), combat::stats_book::shipped());
        ASSERT_FALSE(checked) << field;
        EXPECT_NE(checked.error().message.find("nothing"), std::string::npos);
    }
}

TEST(game_data, a_clusters_encounters_are_replaced_whole_and_checked) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    const std::string table = R"({"meet_one_in": 2, "pick_modulus": 10, "near_from": 10, "near_radius": 0,
                                  "ranges": [{"low": 0, "high": 10, "species": 4}]})";
    ASSERT_TRUE(add_game_data(data, "encounters.json", R"({"clusters": {"2": )" + table + "}}"));
    ASSERT_NE(data.encounters_of(2), nullptr);
    EXPECT_EQ(data.encounters_of(2)->ranges.size(), 1u);
    EXPECT_EQ(data.encounters_of(1)->ranges.size(), 6u);
    EXPECT_EQ(data.encounters_of(3), nullptr);
    for (const char* bad :
         {R"({"clusters": []})", R"({})", R"({"clusters": {"01": {}}})", R"({"clusters": {"1": {}}})",
          R"({"clusters": {"1": {"meet_one_in": 0, "pick_modulus": 1, "near_from": 0, "near_radius": 0, "ranges": []}}})",
          R"({"clusters": {"1": {"meet_one_in": 1, "pick_modulus": 0, "near_from": 0, "near_radius": 0, "ranges": []}}})",
          R"({"clusters": {"1": {"meet_one_in": 1, "pick_modulus": 1, "near_from": 0, "near_radius": 0,
              "ranges": [{"low": 0, "high": 1, "species": 31}]}}})",
          R"({"clusters": {"1": {"meet_one_in": 1, "pick_modulus": 1, "near_from": 0, "near_radius": 0,
              "ranges": [], "colour": 1}}})"})
        EXPECT_FALSE(add_game_data(data, "encounters.json", bad)) << bad;
    // A species the game does not have is found when everything is loaded.
    auto other = data;
    ASSERT_TRUE(add_game_data(other, "encounters.json",
                              R"({"clusters": {"1": {"meet_one_in": 1, "pick_modulus": 1, "near_from": 1,
                                  "near_radius": 0, "ranges": [{"low": 0, "high": 1, "species": 25}]}}})"));
    const auto checked = check_game_data(other, combat::species_makers::shipped(), combat::stats_book::shipped());
    ASSERT_FALSE(checked);
    EXPECT_NE(checked.error().message.find("25"), std::string::npos);
}

TEST(game_data, attack_rules_are_read_and_checked) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    // The cluster's rule is for the species without one of their own.
    ASSERT_TRUE(add_game_data(data, "clusters.json",
                              R"({"clusters": [{"number": 1, "unlisted_attacks": {"what": "never"}}]})"));
    EXPECT_EQ(data.attack_rule_of(1, 4).what, common::attack_rule::kind::never);
    EXPECT_EQ(data.attack_rule_of(1, 5).what, common::attack_rule::kind::never);
    EXPECT_EQ(data.attack_rule_of(1, 2).what, common::attack_rule::kind::standing);
    const auto cluster = [](const std::string& rule) {
        return R"({"clusters": [{"number": 1, "unlisted_attacks": )" + rule + "}]}";
    };
    for (const char* bad :
         {R"("always")", R"({})", R"({"what": "perhaps"})", R"({"what": "always", "value": 1})",
          R"({"what": "chance"})", R"({"what": "standing"})", R"({"what": "standing", "value": 128})",
          R"({"what": "standing", "value": 1, "offset": 29})", R"({"what": "standing", "value": 1, "test": "below"})",
          R"({"what": "chance", "chance": {"mask": 1, "accept": [2]}})",
          R"({"what": "chance", "chance": {"mask": 32768, "accept": []}})",
          R"({"what": "chance", "chance": {"mask": 1}})"})
        EXPECT_FALSE(add_game_data(data, "clusters.json", cluster(bad))) << bad;
}

TEST(game_data, a_later_entry_changes_only_the_fields_it_gives) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    const auto before = *data.traits(4);
    ASSERT_TRUE(add_game_data(data, "species.json", R"({"species": [{"number": 4, "never_met_on_journeys": true}]})"));
    EXPECT_TRUE(data.traits(4)->never_met_on_journeys);
    EXPECT_EQ(data.traits(4)->name, before.name);
    EXPECT_EQ(data.traits(4)->fight, before.fight);
    ASSERT_TRUE(add_game_data(data, "species.json",
                              R"({"species": [{"number": 2, "attacks": {"2": {"what": "never"}}}]})"));
    EXPECT_EQ(data.attack_rule_of(2, 2).what, common::attack_rule::kind::never);
    EXPECT_TRUE(data.traits(2)->attacks.size() == 1u); // (the table of attacks is one field)
}

TEST(game_data, a_mods_file_changes_only_what_the_game_reads_from_it) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    ASSERT_TRUE(common::add_mod_data(data, "species.json",
                                     R"({"species": [{"number": 4, "attacks": {"1": {"what": "never"}}}]})"));
    ASSERT_TRUE(common::add_mod_data(data, "clusters.json",
                                     R"({"clusters": [{"number": 2, "unlisted_attacks": {"what": "always"}}]})"));
    const auto refused = [&](const char* file, const char* text, const char* said) {
        const auto added = common::add_mod_data(data, file, text);
        ASSERT_FALSE(added) << text;
        EXPECT_NE(added.error().message.find(said), std::string::npos) << added.error().message;
    };
    refused("species.json", R"({"species": [{"number": 4, "fight": "fel"}]})", "fight");
    refused("species.json", R"({"species": [{"number": 25, "name": "new"}]})", "25");
    refused("clusters.json", R"({"clusters": [{"number": 3}]})", "3");
    refused("encounters.json",
            R"({"clusters": {"3": {"meet_one_in": 1, "pick_modulus": 1, "near_from": 0, "near_radius": 0,
                "ranges": []}}})",
            "3");
    refused("species.json", "not json", "species.json");
    refused("prices.json", R"({"species": {"nobody": {}}})", "nobody");
    refused("species.json", R"({"species": [4]})", "object");
}

TEST(game_data, prices_are_read_by_the_species_name) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    EXPECT_TRUE(data.prices.empty()); // (the program ships none)
    const auto file = [](const std::string& sells, const std::string& name = "didin") {
        std::string buys = "[0";
        for (int i = 1; i < 23; ++i)
            buys += ", " + std::to_string(i);
        return R"({"species": {")" + name + R"(": {"sells": )" + sells + R"(, "buys": )" + buys + "]}}}";
    };
    std::string sells = "[255";
    for (int i = 1; i < 23; ++i)
        sells += ", 0";
    ASSERT_TRUE(add_game_data(data, "prices.json", file(sells + "]")));
    EXPECT_EQ(data.prices.at("didin").sells[0], 255);
    EXPECT_EQ(data.prices.at("didin").buys[22], 22);
    EXPECT_FALSE(add_game_data(data, "prices.json", file(sells + ", 0]")));
    EXPECT_FALSE(add_game_data(data, "prices.json", file("[256" + sells.substr(4) + "]")));
    EXPECT_FALSE(add_game_data(data, "prices.json", file("[]")));
    ASSERT_TRUE(add_game_data(data, "prices.json", file(sells + "]", "nobody")));
    const auto checked = check_game_data(data, combat::species_makers::shipped(), combat::stats_book::shipped());
    ASSERT_FALSE(checked);
    EXPECT_NE(checked.error().message.find("nobody"), std::string::npos);
}
