#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/species_ratings.h"
#include "games/common/campaign/travel.h"
#include "games/common/campaign/view_label.h"
#include "games/dos16/campaign/original_ending.h"
#include "games/hyperspeed/hyperspeed_rules.h"
#include "games/originals/combat/original_species.h"
#include "games/originals/standing.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <numeric>
#include <optional>
#include <string>
#include <vector>

using namespace starspeed::games;
using common::add_game_data;
using common::check_game_data;

namespace {
// What both games register by name, for checks of either game's data.
hooks::species_handlers all_handlers() {
    auto handlers = hyperspeed::shipped_species_handlers();
    starspeed::games::originals::add_first_game_stock_rules(handlers);
    return handlers;
}
} // namespace

TEST(game_data, the_shipped_files_are_read_and_name_only_what_there_is) {
    for (const auto& [module, last, clusters] : {std::tuple{"starspeed.lightspeed", 18, 2u},
                                                 std::tuple{"starspeed.hyperspeed", 30, 4u}}) {
        const auto data = common::shipped_game_data(module);
        ASSERT_TRUE(data) << data.error().message;
        EXPECT_EQ(data->species_list.size(), static_cast<std::size_t>(last - 1)) << module;
        EXPECT_EQ(data->last_species(), last);
        EXPECT_EQ(data->clusters.size(), clusters);
        const auto checked = check_game_data(*data, combat::original_species_makers(),
                                             combat::original_stats_book(), all_handlers());
        EXPECT_TRUE(checked) << checked.error().message;
        for (int number = 2; number <= last; ++number) {
            const auto* traits = data->traits(number);
            ASSERT_NE(traits, nullptr) << number;
            EXPECT_FALSE(traits->fight.empty()) << number;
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
    for (const char* field : {"fight", "stats", "aftermath", "spared_base", "stock"}) {
        hooks::game_data data;
        ASSERT_TRUE(add_game_data(data, "species.json",
                                  std::string(R"({"species": [{"number": 2, "name": "x", ")") + field +
                                      R"(": "nothing"}]})"));
        const auto checked = check_game_data(data, combat::original_species_makers(),
                                             combat::original_stats_book(), all_handlers());
        ASSERT_FALSE(checked) << field;
        EXPECT_NE(checked.error().message.find("nothing"), std::string::npos);
    }
}

TEST(game_data, each_cluster_names_the_story_events_it_runs) {
    auto data = common::shipped_game_data("starspeed.hyperspeed").value();
    const auto handlers = all_handlers();
    ASSERT_EQ(data.clusters.size(), 4u);
    for (const auto& cluster : data.clusters) {
        ASSERT_EQ(cluster.events.size(), 1u) << cluster.number;
        EXPECT_NE(handlers.find_story_event(cluster.events[0]), nullptr);
    }
    ASSERT_TRUE(common::add_mod_data(
        data, "clusters.json",
        R"({"clusters": [{"number": 2, "events": ["fourth_cluster", "nothing"]}]})"));
    EXPECT_EQ(data.clusters[1].events.size(), 2u);
    const auto checked = check_game_data(data, combat::original_species_makers(),
                                         combat::original_stats_book(), handlers);
    ASSERT_FALSE(checked);
    EXPECT_NE(checked.error().message.find("nothing"), std::string::npos);
}

TEST(game_data, three_species_of_each_game_name_how_they_take_stock) {
    hooks::species_handlers first;
    starspeed::games::originals::add_first_game_stock_rules(first);
    auto second = hyperspeed::shipped_species_handlers();
    for (const auto& [module, handlers] :
         {std::pair{"starspeed.lightspeed", &first}, std::pair{"starspeed.hyperspeed", &second}}) {
        const auto data = common::shipped_game_data(module).value();
        std::vector<int> taking;
        for (const auto& s : data.species_list)
            if (!s.stock.empty()) {
                taking.push_back(s.number);
                EXPECT_NE(handlers->find_stock_rule(s.stock), nullptr) << module << " " << s.stock;
            }
        EXPECT_EQ(taking, (std::vector<int>{2, 3, 5})) << module;
    }
    // Each game has its own rules only.
    EXPECT_EQ(second.find_stock_rule("brood"), nullptr);
    EXPECT_EQ(first.find_stock_rule("event_brood"), nullptr);
}

TEST(game_data, a_stock_rule_serves_one_species_and_an_empty_name_takes_a_behaviour_away) {
    auto data = common::shipped_game_data("starspeed.hyperspeed").value();
    const auto handlers = hyperspeed::shipped_species_handlers();
    const auto check = [&] {
        return check_game_data(data, combat::original_species_makers(),
                               combat::original_stats_book(), handlers);
    };
    ASSERT_TRUE(common::add_mod_data(data, "species.json",
                                     R"({"species": [{"number": 4, "stock": "event_brood"}]})"));
    const auto twice = check();
    ASSERT_FALSE(twice);
    EXPECT_NE(twice.error().message.find("event_brood"), std::string::npos);
    ASSERT_TRUE(common::add_mod_data(data, "species.json", R"({"species": [
        {"number": 4, "stock": ""},
        {"number": 29, "spared_base": "", "aftermath": ""}]})"));
    EXPECT_TRUE(data.traits(4)->stock.empty());
    EXPECT_TRUE(data.traits(29)->spared_base.empty());
    EXPECT_TRUE(data.traits(29)->aftermath.empty());
    const auto cleared = check();
    EXPECT_TRUE(cleared) << cleared.error().message;
}

TEST(game_data, a_species_weights_in_the_rating_are_data_and_a_mod_may_change_them) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    common::ending_state state;
    state.destroyed[2] = true; // (species 4)
    state.weights = common::rating_weights_of<17>(data.species_list, 1);
    const int shipped = common::expedition_rating(state);
    EXPECT_EQ(shipped, 20);
    ASSERT_TRUE(
        common::add_mod_data(data, "species.json",
                             R"({"species": [{"number": 4, "rating": {"1": {"destroyed": 7}}}]})"));
    state.weights = common::rating_weights_of<17>(data.species_list, 1);
    EXPECT_EQ(common::expedition_rating(state), 7);
    for (const char* bad : {R"({"species": [{"number": 4, "rating": {"1": {"destroyed": 201}}}]})",
                            R"({"species": [{"number": 4, "rating": {"1": {"seen": 1}}}]})",
                            R"({"species": [{"number": 4, "rating": {"3": {"treaty": 1}}}]})"})
        EXPECT_FALSE(common::add_mod_data(data, "species.json", bad)) << bad;
}

TEST(game_data, each_game_says_how_its_ending_and_world_names_go) {
    const auto first = common::shipped_game_data("starspeed.lightspeed").value().rules;
    EXPECT_TRUE(first.new_name_for_taken_worlds);
    EXPECT_FALSE(first.status_words_rotated);
    EXPECT_FALSE(first.resource_goals_by_cluster);
    EXPECT_FALSE(first.signed_ending_colours);
    const auto second = common::shipped_game_data("starspeed.hyperspeed").value().rules;
    EXPECT_FALSE(second.new_name_for_taken_worlds);
    EXPECT_TRUE(second.status_words_rotated);
    EXPECT_TRUE(second.resource_goals_by_cluster);
    EXPECT_TRUE(second.signed_ending_colours);
}

TEST(game_data, the_fights_a_game_sets_up_name_its_species) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    EXPECT_EQ(data.species_of(data.fights.cockpit), 2);
    EXPECT_EQ(data.species_of(data.fights.opening.species), 16);
    EXPECT_EQ(data.fights.opening.level, 3);
    ASSERT_EQ(data.fights.development.size(), 2u);
    ASSERT_TRUE(common::add_mod_data(data, "game.json",
                                     R"({"fights": {"opening": {"species": "fel", "level": 1}}})"));
    EXPECT_EQ(data.fights.opening.species, "fel");
    EXPECT_EQ(data.fights.cockpit, "brood"); // (what is not given stays)
    for (const char* bad :
         {R"({"fights": {"opening": {"species": "fel", "level": 4}}})",
          R"({"fights": {"opening": {"species": "fel"}}})", R"({"fights": {"last": "fel"}})",
          R"({"fights": {"development": "fel"}})"})
        EXPECT_FALSE(common::add_mod_data(data, "game.json", bad)) << bad;
    ASSERT_TRUE(common::add_mod_data(data, "game.json", R"({"fights": {"cockpit": "nobody"}})"));
    const auto checked = check_game_data(data, combat::original_species_makers(),
                                         combat::original_stats_book(), all_handlers());
    ASSERT_FALSE(checked);
    EXPECT_NE(checked.error().message.find("nobody"), std::string::npos);
}

TEST(game_data, a_mod_gives_only_the_fields_of_a_clusters_encounters_it_changes) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    const auto shipped = *data.encounters_of(1);
    ASSERT_TRUE(common::add_mod_data(data, "encounters.json",
                                     R"({"clusters": {"1": {"meet_one_in": 2}}})"));
    const auto* now = data.encounters_of(1);
    EXPECT_EQ(now->meet_one_in, 2);
    EXPECT_EQ(now->pick_modulus, shipped.pick_modulus);
    EXPECT_EQ(now->near_from, shipped.near_from);
    EXPECT_EQ(now->near_radius, shipped.near_radius);
    EXPECT_EQ(now->ranges.size(), shipped.ranges.size());
    // A list given replaces the one beneath.
    ASSERT_TRUE(common::add_mod_data(
        data, "encounters.json",
        R"({"clusters": {"1": {"ranges": [{"low": 0, "high": 9, "species": 4}]}}})"));
    EXPECT_EQ(data.encounters_of(1)->ranges.size(), 1u);
    EXPECT_EQ(data.encounters_of(1)->meet_one_in, 2);
}

TEST(game_data, a_clusters_encounters_are_checked) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    const std::string table = R"({"meet_one_in": 2, "pick_modulus": 10, "near_from": 10, "near_radius": 0,
                                  "ranges": [{"low": 0, "high": 10, "species": 4}]})";
    ASSERT_TRUE(add_game_data(data, "encounters.json", R"({"clusters": {"2": )" + table + "}}"));
    ASSERT_NE(data.encounters_of(2), nullptr);
    EXPECT_EQ(data.encounters_of(2)->ranges.size(), 1u);
    EXPECT_EQ(data.encounters_of(1)->ranges.size(), 6u);
    EXPECT_EQ(data.encounters_of(3), nullptr);
    for (
        const char* bad :
        {R"({"clusters": []})", R"({})", R"({"clusters": {"01": {}}})",
         R"({"clusters": {"1": {}}})",
         R"({"clusters": {"3": {"meet_one_in": 2}}})", // (a cluster with no table must be given all
                                                       // of one)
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
    const auto checked = check_game_data(other, combat::original_species_makers(),
                                         combat::original_stats_book(), all_handlers());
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
    std::string sells = "[127";
    for (int i = 1; i < 23; ++i)
        sells += ", 0";
    ASSERT_TRUE(add_game_data(data, "prices.json", file(sells + "]")));
    EXPECT_EQ(data.prices.at("didin").sells[0], 127);
    EXPECT_EQ(data.prices.at("didin").buys[22], 22);
    EXPECT_FALSE(add_game_data(data, "prices.json", file(sells + ", 0]")));
    EXPECT_FALSE(add_game_data(data, "prices.json", file("[128" + sells.substr(4) + "]")));
    EXPECT_FALSE(add_game_data(data, "prices.json", file("[]")));
    ASSERT_TRUE(add_game_data(data, "prices.json", file(sells + "]", "nobody")));
    const auto checked = check_game_data(data, combat::original_species_makers(),
                                         combat::original_stats_book(), all_handlers());
    ASSERT_FALSE(checked);
    EXPECT_NE(checked.error().message.find("nobody"), std::string::npos);
}

TEST(game_data, a_talks_offers_are_whole_rows_read_by_the_offers_name) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    EXPECT_TRUE(data.talk_prices.empty()); // (the program ships none)
    std::string zeros = "[0";
    for (int i = 1; i < 23; ++i)
        zeros += ", 0";
    const std::string sells = "[5" + zeros.substr(2);
    const auto file = [&](const std::string& list, const std::string& more = "") {
        return R"({"tables": {"cheap": {"sells": )" + list + R"(, "buys": )" + zeros + "]" + more +
               "}}}";
    };
    ASSERT_TRUE(add_game_data(data, "talk_prices.json", file(sells + "]")));
    ASSERT_EQ(data.talk_prices.count("cheap"), 1u);
    EXPECT_EQ(data.talk_prices.at("cheap").sells[0], 5);
    EXPECT_EQ(data.talk_prices.at("cheap").buys.size(), 23u);
    // A row of the wrong length, a price past 127 and a key the file does not read are refused.
    EXPECT_FALSE(add_game_data(data, "talk_prices.json", file("[1]")));
    EXPECT_FALSE(add_game_data(data, "talk_prices.json", file("[128" + sells.substr(2) + "]")));
    EXPECT_FALSE(add_game_data(data, "talk_prices.json", R"({"offers": {}})"));
    EXPECT_FALSE(add_game_data(data, "talk_prices.json", file(sells + "]", R"(, "extra": 1)")));
    // A mod gives them the way it gives prices.
    EXPECT_TRUE(common::add_mod_data(data, "talk_prices.json", file(sells + "]")));
}

TEST(game_data, a_talks_tables_have_plain_names_and_their_errors_say_a_talk_tables_prices) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    std::string zeros = "[0";
    for (int i = 1; i < 23; ++i)
        zeros += ", 0";
    const std::string good = R"({"sells": )" + zeros + R"(], "buys": )" + zeros + "]}";
    const auto read = [&](const std::string& name, const std::string& row) {
        return add_game_data(data, "talk_prices.json",
                             R"({"tables": {")" + name + R"(": )" + row + "}}");
    };
    EXPECT_TRUE(read("plain_name_9", good));
    EXPECT_TRUE(read(std::string(32, 'a'), good));
    for (const std::string& bad : {std::string(), std::string(33, 'a'), std::string("Upper"),
                                   std::string("with space"), std::string("dash-ed")}) {
        const auto refused = read(bad, good);
        ASSERT_FALSE(refused) << bad;
        EXPECT_NE(refused.error().message.find("1 to 32 characters"), std::string::npos) << bad;
    }
    const auto wrong = read("t", R"({"sells": [], "buys": [], "extra": 1})");
    ASSERT_FALSE(wrong);
    EXPECT_NE(wrong.error().message.find("a talk table's prices"), std::string::npos)
        << wrong.error().message;
    EXPECT_EQ(wrong.error().message.find("a species' prices"), std::string::npos);
}

TEST(game_data, an_offer_may_ask_that_its_trade_page_be_one_deal) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    std::string zeros = "[0";
    for (int i = 1; i < 23; ++i)
        zeros += ", 0";
    const auto file = [&](const std::string& flag) {
        return R"({"tables": {"plain": {"sells": )" + zeros + R"(], "buys": )" + zeros +
               R"(]}, "joined": {"sells": )" + zeros + R"(], "buys": )" + zeros + "]" + flag +
               "}}}";
    };
    ASSERT_TRUE(add_game_data(data, "talk_prices.json", file(R"(, "one_table": true)")));
    EXPECT_EQ(data.one_table_offers, std::set<std::string>({"joined"}));
    // Given again without it, the offer is a plain one.
    ASSERT_TRUE(add_game_data(data, "talk_prices.json", file("")));
    EXPECT_TRUE(data.one_table_offers.empty());
    EXPECT_FALSE(add_game_data(data, "talk_prices.json", file(R"(, "one_table": 1)")));
}

TEST(game_data, what_a_mods_file_names_must_be_in_the_game) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    const auto refused = [&](const char* file, const std::string& text, const char* said) {
        const auto added = common::add_mod_data(data, file, text);
        ASSERT_FALSE(added) << text;
        EXPECT_NE(added.error().message.find(said), std::string::npos) << added.error().message;
    };
    const auto table = [](const std::string& ranges, const std::string& more = "") {
        return R"({"clusters": {"1": {"meet_one_in": 4, "pick_modulus": 63, "near_from": 32, "near_radius": 60, )" +
               more + R"("ranges": [)" + ranges + "]}}}";
    };
    refused("encounters.json", table(R"({"low": 0, "high": 5, "species": 25})"), "species 25");
    refused("encounters.json", table("", R"("default_species": {"from": 1, "species": 26}, )"), "species 26");
    refused("encounters.json", table(R"({"low": 5, "high": 5, "species": 2})"), "high");
    refused("species.json", R"({"species": [{"number": 5, "attacks": {"9": {"what": "always"}}}]})", "cluster 9");
    refused("species.json", R"({"species": [{"number": 5, "never_met_on_journeys": 1}]})", "never_met_on_journeys");
    refused("species.json",
            R"({"species": [{"number": 5, "attacks": {"1": {"what": "chance",
                "chance": {"mask": 2, "accept": [1]}}}}]})",
            "accept");
}

// The shipped tables and rules, at chosen points.
TEST(game_data, the_shipped_journeys_meet_and_attack_as_expected) {
    const auto first = common::shipped_game_data("starspeed.lightspeed").value();
    const auto second = common::shipped_game_data("starspeed.hyperspeed").value();
    const auto met = [](const hooks::game_data& data, int cluster, int pick) {
        common::encounter_world w;
        w.cluster = cluster;
        w.table = data.encounters_of(cluster);
        w.never_met = [&](int species) { return data.traits(species) && data.traits(species)->never_met_on_journeys; };
        w.lives = [](int) { return true; };
        w.signed_treaty = [](int) { return false; };
        int draws = 0;
        w.random = [&] { return draws++ == 0 ? 0 : pick; };
        return common::roll_encounter(w).species;
    };
    struct point { int cluster, pick, species; };
    for (const point p : {point{1, 0, 2}, {1, 31, 7}, {2, 0, 8}, {2, 20, -1}, {2, 31, 18}})
        EXPECT_EQ(met(first, p.cluster, p.pick), p.species) << p.cluster << " " << p.pick;
    for (const point p : {point{2, 33, 14}, {3, 0, 9}, {3, 33, 14}, {4, 0, 8}, {4, 12, 27}, {4, 31, 29}})
        EXPECT_EQ(met(second, p.cluster, p.pick), p.species) << p.cluster << " " << p.pick;

    // A species' standing, the number drawn, whether it attacks and how many numbers it took to say.
    struct attack { int cluster, species, standing, drawn; bool attacks; int draws; };
    const auto check = [](const hooks::game_data& data, const attack& a) {
        int draws = 0;
        const bool says = common::species_attacks(
            data.attack_rule_of(a.cluster, a.species), a.species, [&](int, unsigned) { return a.standing; },
            [&] { ++draws; return a.drawn; });
        EXPECT_EQ(says, a.attacks) << a.cluster << " " << a.species << " " << a.standing << " " << a.drawn;
        EXPECT_EQ(draws, a.draws) << a.cluster << " " << a.species << " " << a.standing << " " << a.drawn;
    };
    for (const attack& a : {attack{1, 2, 12, 1, false, 0}, {1, 2, 13, 1, true, 1}, {1, 2, 13, 0, false, 1},
                            {1, 3, 19, 0, true, 0}, {1, 5, 25, 0, false, 0}, {1, 4, 0, 0, true, 0},
                            {2, 4, 0, 0, true, 1}, {2, 4, 0, 1, false, 1}, {2, 11, 0, 0, true, 0}})
        check(first, a);
    for (const attack& a : {attack{3, 24, 0, 1, false, 0}, {3, 24, 255, 1, true, 1}, {4, 6, 0, 0, false, 1},
                            {4, 6, 0, 2, true, 1}, {4, 29, 18, 0, false, 0}, {4, 29, 19, 0, true, 0}})
        check(second, a);
}

TEST(game_data, the_shipped_rules_are_on_in_the_second_game_alone) {
    for (const auto& [module, on] : {std::pair{"starspeed.lightspeed", false}, std::pair{"starspeed.hyperspeed", true}}) {
        const auto fight = common::shipped_game_data(module).value().rules.fight;
        EXPECT_EQ(fight.parts_score_nothing, on) << module;
        EXPECT_EQ(fight.one_probe_at_a_time, on) << module;
        EXPECT_EQ(fight.turned_cannon_bolts, on) << module;
        EXPECT_EQ(fight.heavy_cannon_from_fitting, on) << module;
        EXPECT_EQ(fight.later_rounding, on) << module;
        const auto rules = common::shipped_game_data(module).value().rules;
        EXPECT_EQ(rules.contact_makes_colony, !on) << module;
        EXPECT_EQ(rules.warning_first_refusals, on) << module;
        EXPECT_EQ(rules.refusal_halts_throttle, !on) << module;
    }
}

TEST(game_data, each_game_says_how_its_screens_and_files_differ) {
    const auto first = common::shipped_game_data("starspeed.lightspeed");
    auto second = common::shipped_game_data("starspeed.hyperspeed");
    ASSERT_TRUE(first && second);
    EXPECT_FALSE(first->front.own_door_colours || first->front.silent_viewer_end);
    EXPECT_TRUE(first->front.menu_star_rush);
    EXPECT_TRUE(second->front.own_door_colours && second->front.silent_viewer_end);
    EXPECT_FALSE(second->front.menu_star_rush);
    EXPECT_FALSE(first->program.talks_carry_ship_stores || first->program.stock_taken_everywhere ||
                 first->program.fight_counts_in_rows);
    EXPECT_TRUE(second->program.talks_carry_ship_stores && second->program.stock_taken_everywhere &&
                second->program.fight_counts_in_rows);
    // What is read from the game's own files is not a mod's to change.
    EXPECT_EQ(first->program.conversations, "species");
    EXPECT_EQ(first->program.hit_box_table, 0x888);
    EXPECT_EQ(first->program.save_layout, 1);
    EXPECT_EQ(second->program.conversations, "hs_species");
    EXPECT_EQ(second->program.hit_box_table, 0xB62);
    EXPECT_EQ(second->program.save_layout, 3);
    EXPECT_FALSE(common::add_mod_data(*second, "game.json", R"({"program": {"save_layout": 1}})"));
    EXPECT_FALSE(common::add_game_data(*second, "game.json", R"({"program": {"save_layout": 2}})"));
    // (A game of its own may have no saved game of an original.)
    EXPECT_TRUE(common::add_game_data(*second, "game.json", R"({"program": {"save_layout": 0}})"));
    EXPECT_EQ(second->program.save_layout, 0);
    // (How the saved game keeps the world is one of those.)
    EXPECT_FALSE(common::add_mod_data(*second, "game.json",
                                      R"({"program": {"fight_counts_in_rows": false}})"));
    EXPECT_FALSE(common::add_mod_data(*second, "game.json",
                                      R"({"rules": {"fight_counts_in_rows": false}})"));
    EXPECT_TRUE(second->program.fight_counts_in_rows);
    // A file changes the ones it names, and nothing when it names one there is not.
    ASSERT_TRUE(
        common::add_mod_data(*second, "game.json", R"({"front": {"menu_star_rush": true}})"));
    EXPECT_TRUE(second->front.menu_star_rush);
    for (const char* bad : {R"({"cues": {"bay": 1}})", R"({"front": {"menu_star_rush": 1}})",
                            R"({"front": {"stars": true}})"})
        EXPECT_FALSE(common::add_mod_data(*second, "game.json", bad)) << bad;
}

TEST(game_data, a_mod_cannot_say_what_a_games_sounds_are_yet) {
    auto data = common::shipped_game_data("starspeed.hyperspeed").value();
    const auto before = data.cues.names();
    const std::string one =
        R"({"cues": {"effect.ui.confirm": {"sources": [{"driver": "any", "effect": 1}]}}})";
    const auto refused = common::add_mod_data(data, "cues.json", one);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("cannot replace"), std::string::npos)
        << refused.error().message;
    EXPECT_EQ(data.cues.names(), before);
    // (A game's own file is the whole list.)
    ASSERT_TRUE(common::add_game_data(data, "cues.json", one));
    EXPECT_EQ(data.cues.names(), std::vector<std::string>{"effect.ui.confirm"});
    EXPECT_FALSE(common::add_game_data(data, "cues.json", "{}"));
    EXPECT_EQ(data.cues.names().size(), 1u);
}

TEST(game_data, a_mod_layers_its_sounds_over_a_game_whose_cues_take_layers) {
    starspeed::games::hooks::game_data data; // (a pack's: its cues take layers)
    data.cues = starspeed::audio::cue_map::parse(
                    R"({"cues": {"effect.ui.confirm": {"sources": [{"recording": "a.wav"}]}}})")
                    .value();
    data.cues.allow_layers();
    std::vector<std::string> warnings;
    ASSERT_TRUE(common::add_mod_data(data, "cues.json", R"({"cues": {
        "effect.ui.confirm": {"sources": [{"recording": "b.ogg"}]},
        "effect.ui.confrim": {"sources": [{"recording": "c.ogg"}]}}})",
                                     &warnings));
    EXPECT_EQ(data.cues.find("effect.ui.confirm")->sources.size(), 2u);
    EXPECT_FALSE(data.cues.find("effect.ui.confrim"));
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("effect.ui.confrim"), std::string::npos) << warnings[0];
    EXPECT_NE(warnings[0].find("effect.ui.confirm"), std::string::npos) << warnings[0];
    EXPECT_FALSE(common::add_mod_data(data, "cues.json", R"({"cues": {"effect.x": 1}})"));
}

TEST(game_data, a_later_game_file_changes_only_the_rules_it_names) {
    auto data = common::shipped_game_data("starspeed.hyperspeed").value();
    ASSERT_TRUE(common::add_mod_data(data, "game.json", R"({"rules": {"one_probe_at_a_time": false}})"));
    EXPECT_FALSE(data.rules.fight.one_probe_at_a_time);
    EXPECT_TRUE(data.rules.fight.turned_cannon_bolts);
    for (const char* bad : {"{}", R"({"rules": []})", R"({"rules": {"no_such_rule": true}})",
                            R"({"rules": {"one_probe_at_a_time": 1}})", R"({"rules": {}, "other": 1})"})
        EXPECT_FALSE(common::add_mod_data(data, "game.json", bad)) << bad;
    EXPECT_FALSE(data.rules.fight.one_probe_at_a_time);
}

TEST(game_data, the_revised_ai_is_asked_for_species_by_species) {
    for (const bool later : {false, true}) {
        const auto data =
            common::shipped_game_data(later ? "starspeed.hyperspeed" : "starspeed.lightspeed")
                .value();
        for (int species = 2; species <= 30; ++species) {
            const auto* traits = data.traits(species);
            const bool two_forms = species == 2 || species == 5 || species == 9 || species == 10 ||
                                   species == 12 || species == 13;
            EXPECT_EQ(traits && traits->revised_ai, later && two_forms) << species;
        }
    }
}

TEST(game_data, the_data_names_the_fleets_that_do_not_go_by_a_short_name) {
    const auto data = common::shipped_game_data("starspeed.hyperspeed").value();
    ASSERT_NE(data.traits(2), nullptr);
    EXPECT_EQ(data.traits(2)->presentation.fleet_files,
              (std::vector<std::string>{"brood13d", "brood13d", "brood23d", "brood23d"}));
    EXPECT_EQ(data.traits(29)->presentation.cloak_palette, "zevclk");
    EXPECT_EQ(data.traits(30)->presentation.models_file, "zev3d");
}

TEST(game_data, every_species_starts_with_a_standing_and_a_file_may_change_it) {
    for (const auto* module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto data = common::shipped_game_data(module).value();
        for (const auto& s : data.species_list)
            EXPECT_TRUE(s.starting_record.contains(1)) << module << " " << s.name;
    }
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    ASSERT_TRUE(
        add_game_data(data, "species.json",
                      R"({"species": [{"number": 5, "starting_record": {"1": 20, "2": 1}}]})"));
    EXPECT_EQ(data.traits(5)->starting_record, (std::map<int, int>{{1, 20}, {2, 1}}));
    EXPECT_FALSE(add_game_data(data, "species.json",
                               R"({"species": [{"number": 5, "starting_record": {"29": 1}}]})"));
    ASSERT_TRUE(
        common::add_mod_data(data, "game.json", R"({"talk": {"panels_mended_var": "mended"}})"));
    EXPECT_EQ(data.talk.panels_mended_var, "mended");
}

TEST(game_data, a_mod_may_change_how_a_species_starts_and_talks) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    const auto changed = common::add_mod_data(
        data, "species.json",
        R"({"species": [{"number": 6, "starting_record": {"1": 20}, "flagless_in_clusters": [1],
                         "contact_count": "by_score", "talk_insert": "named_species"}]})");
    ASSERT_TRUE(changed) << changed.error().message;
    EXPECT_EQ(data.traits(6)->starting_record, (std::map<int, int>{{1, 20}}));
    EXPECT_TRUE(data.traits(6)->flagless_in_clusters.contains(1));
    EXPECT_EQ(data.traits(6)->contact_count, "by_score");
    EXPECT_EQ(data.traits(6)->talk_insert, "named_species");
}

TEST(game_data, a_species_declares_what_its_fights_leave_and_the_originals_declare_none) {
    hooks::game_data data;
    ASSERT_TRUE(
        add_game_data(data, "species.json", R"({"species": [{"number": 5, "name": "fel"}]})"));
    EXPECT_TRUE(data.traits(5)->outcomes.won.empty());
    ASSERT_TRUE(add_game_data(
        data, "species.json",
        R"({"species": [{"number": 5, "outcomes": {"won": {"standing": -3, "add": {"score": 10}},
            "paid": {"set": {"debt": 2}}}}]})"));
    const auto& o = data.traits(5)->outcomes;
    EXPECT_EQ(o.won.standing, -3);
    EXPECT_EQ(o.won.add.at("score"), 10);
    EXPECT_EQ(o.paid.set.at("debt"), 2);
    EXPECT_TRUE(o.lost.empty());
    EXPECT_EQ(&o.of(starspeed::games::combat::fight_end::paid), &o.paid);
}

TEST(game_data, outcomes_with_unknown_keys_or_bad_values_are_refused_and_change_nothing) {
    hooks::game_data data;
    ASSERT_TRUE(
        add_game_data(data, "species.json", R"({"species": [{"number": 5, "name": "fel"}]})"));
    for (const char* bad :
         {R"({"won": {"standing": 25}})", R"({"won": {"standing": "up"}})", R"({"fled": {}})",
          R"({"won": {"mood": 1}})", R"({"won": {"add": {"Bad Name": 1}}})",
          R"({"won": {"add": {"x": 70000}}})", R"({"won": {"set": [1]}})"}) {
        const auto text = std::string(R"({"species": [{"number": 5, "outcomes": )") + bad + "}]}";
        EXPECT_FALSE(add_game_data(data, "species.json", text)) << bad;
        EXPECT_TRUE(data.traits(5)->outcomes.won.empty()) << bad;
    }
}

TEST(game_data, applying_an_outcome_moves_the_standing_within_bounds_and_the_variables) {
    std::map<std::string, std::int64_t> vars;
    common::species_bytes bytes(vars);
    bytes.set(common::species_field(5, 1), 22);
    combat::outcome_effect effect;
    effect.standing = 5;
    effect.add = {{"score", 4}};
    effect.set = {{"flag", 1}};
    vars["score"] = 3;
    common::apply_outcome(bytes, vars, 5, effect);
    EXPECT_EQ(bytes.get(common::species_field(5, 1)), 24);
    EXPECT_EQ(vars["score"], 7);
    EXPECT_EQ(vars["flag"], 1);
    effect.standing = -40;
    common::apply_outcome(bytes, vars, 5, effect);
    EXPECT_EQ(bytes.get(common::species_field(5, 1)), 1);
}

TEST(game_data, a_cluster_may_meet_by_percent_and_a_range_may_carry_a_rule_of_its_own) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    ASSERT_TRUE(add_game_data(
        data, "encounters.json",
        R"({"clusters": {"2": {"meet_percent": 40, "pick_modulus": 10, "near_from": 10, "near_radius": 0,
              "leg_length": 30, "meeting_seconds": 7,
              "ranges": [{"low": 0, "high": 10, "species": 4,
                          "when": {"what": "standing", "test": "at_least", "value": 5,
                                   "chance": {"percent": 50}}}]}}})"));
    const auto* const table = data.encounters_of(2);
    ASSERT_NE(table, nullptr);
    EXPECT_EQ(table->meet_percent, 40);
    EXPECT_EQ(table->leg_length, 30);
    EXPECT_EQ(table->meeting_seconds, 7);
    // A table that says nothing of them has the defaults: legs of 60, ten seconds, one in so many.
    EXPECT_EQ(data.encounters_of(1)->leg_length, 60);
    EXPECT_EQ(data.encounters_of(1)->meeting_seconds, 10);
    EXPECT_EQ(data.encounters_of(1)->meet_percent, 0);

    const auto meet = [&](std::vector<int> draws, int standing, int& drawn) {
        common::encounter_world w;
        w.cluster = 2;
        w.table = table;
        w.lives = [](int) { return true; };
        w.signed_treaty = [](int) { return false; };
        w.standing = [standing](int, unsigned) { return standing; };
        drawn = 0;
        w.random = [&drawn, draws] {
            return drawn < static_cast<int>(draws.size()) ? draws[static_cast<std::size_t>(drawn++)] : 0;
        };
        return common::roll_encounter(w).species;
    };
    int drawn = 0;
    EXPECT_EQ(meet({40}, 9, drawn), -1) << "40 is not under 40 in a hundred";
    EXPECT_EQ(drawn, 1);
    EXPECT_EQ(meet({39, 3, 10}, 9, drawn), 4);
    EXPECT_EQ(drawn, 3) << "the leg, the pick and the range's chance";
    EXPECT_EQ(meet({39, 3, 60}, 9, drawn), -1) << "the chance fails";
    EXPECT_EQ(meet({39, 3, 10}, 4, drawn), -1) << "the standing is too low";
    EXPECT_EQ(drawn, 2) << "a failed standing draws no chance";

    for (const char* bad :
         {R"({"clusters": {"2": {"meet_one_in": 2, "meet_percent": 50}}})",
          R"({"clusters": {"2": {"meet_percent": 101}}})", R"({"clusters": {"2": {"leg_length": 0}}})",
          R"({"clusters": {"2": {"meeting_seconds": 0}}})",
          R"({"clusters": {"2": {"meet_percent": 5, "pick_modulus": 1, "near_from": 0, "near_radius": 0,
               "ranges": [{"low": 0, "high": 1, "species": 4, "when": {"what": "chance",
               "chance": {"percent": 0}}}]}}})"})
        EXPECT_FALSE(add_game_data(data, "encounters.json", bad)) << bad;
}

TEST(game_data, a_species_may_attack_a_number_of_times_in_a_hundred) {
    common::attack_rule rule;
    rule.what = common::attack_rule::kind::chance;
    rule.chance.percent = 30;
    for (const auto& [drawn, attacks] : {std::pair{29, true}, {30, false}, {129, true}, {130, false}}) {
        int draws = 0;
        EXPECT_EQ(common::species_attacks(
                      rule, 4, [](int, unsigned) { return 0; },
                      [&] {
                          ++draws;
                          return drawn;
                      }),
                  attacks)
            << drawn;
        EXPECT_EQ(draws, 1);
    }
}

TEST(game_data, a_journey_of_a_game_with_meetings_is_cut_into_equal_legs) {
    for (const int length : {1, 59, 60, 61, 119, 120, 121, 200}) {
        const auto legs = common::even_journey_legs(length, 60);
        EXPECT_EQ(static_cast<int>(legs.size()), std::max(1, (length + 59) / 60)) << length;
        EXPECT_EQ(std::accumulate(legs.begin(), legs.end(), 0), length) << length;
        for (const int leg : legs)
            EXPECT_LE(leg, 60) << length;
    }
    EXPECT_EQ(common::even_journey_legs(121, 60), (std::vector<int>{40, 40, 41}));
    EXPECT_EQ(common::even_journey_legs(0, 60), (std::vector<int>{0}));
}

TEST(game_data, the_original_games_do_not_meet_by_the_flow_of_a_journey) {
    for (const char* module : {"starspeed.lightspeed", "starspeed.hyperspeed"})
        EXPECT_FALSE(common::shipped_game_data(module).value().rules.journey_meetings) << module;
}

TEST(game_data, the_original_games_do_not_name_the_views_of_their_fights) {
    for (const char* module : {"starspeed.lightspeed", "starspeed.hyperspeed"})
        EXPECT_FALSE(common::shipped_game_data(module).value().rules.view_label) << module;
    EXPECT_FALSE(hooks::rule_options{}.view_label) << "a game must ask for it";
}

TEST(game_data, the_settings_offer_the_view_label_only_where_the_rule_and_a_window_or_turret_are) {
    hooks::game_data data;
    screens::cockpit_layout layout;
    EXPECT_FALSE(common::view_label_offered(data, layout)) << "no rule";
    data.rules.view_label = true;
    EXPECT_FALSE(common::view_label_offered(data, layout)) << "nothing to look out of but the eye";
    layout.window_count = 2;
    EXPECT_TRUE(common::view_label_offered(data, layout)) << "windows";
    layout.window_count = 0;
    data.ship.role.turret = combat::ship_shape::roles::turret_roles{};
    EXPECT_TRUE(common::view_label_offered(data, layout)) << "a turret";
    data.rules.view_label = false;
    EXPECT_FALSE(common::view_label_offered(data, layout)) << "the rule turned off";
    layout.window_count = 4;
    EXPECT_FALSE(common::view_label_offered(data, layout));
    for (const char* module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto original = common::shipped_game_data(module).value();
        EXPECT_FALSE(common::view_label_offered(original, layout)) << module;
        EXPECT_FALSE(common::view_label_offered(original, screens::original_cockpit_layout()))
            << module;
    }
}

TEST(game_data, a_games_json_may_give_the_view_label_rule_and_nothing_else_is_taken_for_it) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    ASSERT_TRUE(add_game_data(data, "game.json", R"({"rules": {"view_label": true}})"));
    EXPECT_TRUE(data.rules.view_label);
    ASSERT_TRUE(add_game_data(data, "game.json", R"({"rules": {"view_label": false}})"));
    EXPECT_FALSE(data.rules.view_label);
    EXPECT_FALSE(add_game_data(data, "game.json", R"({"rules": {"view_label": 1}})"));
}

TEST(game_data, a_meetings_time_is_one_to_six_hundred_seconds_like_the_rules_answer) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    const auto table = [](int seconds) {
        return R"({"clusters": {"2": {"meet_one_in": 2, "pick_modulus": 4, "near_from": 4, "near_radius": 0,
                 "meeting_seconds": )" +
               std::to_string(seconds) + R"(, "ranges": [{"low": 0, "high": 4, "species": 4}]}}})";
    };
    for (const int ok : {1, 600})
        EXPECT_TRUE(add_game_data(data, "encounters.json", table(ok))) << ok;
    EXPECT_EQ(data.encounters_of(2)->meeting_seconds, 600);
    for (const int bad : {0, 601, 32767}) {
        const auto refused = add_game_data(data, "encounters.json", table(bad));
        ASSERT_FALSE(refused) << bad;
        EXPECT_NE(refused.error().message.find("\"meeting_seconds\" must be a whole number from 1 to 600"),
                  std::string::npos)
            << refused.error().message;
    }
}

TEST(game_data, the_chance_of_a_leg_may_be_rolled_before_the_rule_and_the_roll_then_draws_no_number_for_it) {
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    ASSERT_TRUE(add_game_data(data, "encounters.json",
                              R"({"clusters": {"2": {"meet_one_in": 3, "pick_modulus": 4, "near_from": 4, "near_radius": 0,
                  "ranges": [{"low": 0, "high": 4, "species": 4}]}}})"));
    int drawn = 0;
    int forced = 0;
    const auto roll = [&](std::optional<bool> met, int number) {
        common::encounter_world w;
        w.cluster = 2;
        w.table = data.encounters_of(2);
        w.lives = [](int) { return true; };
        w.signed_treaty = [](int) { return false; };
        w.met = met;
        w.forced = &forced;
        drawn = 0;
        w.random = [&drawn, number] {
            ++drawn;
            return number;
        };
        return common::roll_encounter(w);
    };
    // (Not told: the roll draws the chance itself, as the original games' does; a number that leaves a remainder is no meeting.)
    EXPECT_EQ(roll(std::nullopt, 1).species, -1);
    EXPECT_EQ(drawn, 1);
    EXPECT_EQ(roll(std::nullopt, 3).species, 4);
    EXPECT_EQ(drawn, 2) << "the chance and the pick";
    // (Told: it draws only the pick, or nothing when the chance failed, whatever the number says.)
    EXPECT_EQ(roll(true, 1).species, 4);
    EXPECT_EQ(drawn, 1);
    EXPECT_EQ(roll(false, 3).species, -1);
    EXPECT_EQ(drawn, 0);
    // (A people sent after the ship is met by the table's roll only where the chance passed.)
    forced = 2;
    EXPECT_EQ(roll(false, 0).species, -1);
    EXPECT_EQ(forced, 2);
    EXPECT_EQ(roll(true, 0).species, 2);
    EXPECT_EQ(forced, 0);
}

TEST(game_data, a_species_with_no_rule_attacks_one_time_in_four_in_a_game_with_meetings_and_always_in_the_originals) {
    // The original games: a species with no rule of its own always attacks.
    {
        const auto original = common::shipped_game_data("starspeed.lightspeed").value();
        EXPECT_EQ(original.attack_rule_of(99, 4).what, common::attack_rule::kind::always);
    }
    auto data = common::shipped_game_data("starspeed.lightspeed").value();
    data.rules.journey_meetings = true;
    data.clusters.clear();
    data.species_list.clear();
    const auto quarter = [](const common::attack_rule& rule) {
        EXPECT_EQ(rule.what, common::attack_rule::kind::chance);
        EXPECT_EQ(rule.chance.percent, 25);
        EXPECT_EQ(rule.chance.mask, 0);
        // (A quarter of the draws: 15-bit numbers, modulo 100.)
        int attacks = 0;
        for (int n = 0; n < 100; ++n)
            attacks += common::species_attacks(
                           rule, 9, [](int, unsigned) { return 0; }, [n] { return n; })
                           ? 1
                           : 0;
        EXPECT_EQ(attacks, 25);
    };
    // A cluster the data has no entry for, and one that has an entry with no `unlisted_attacks`: a chance of 25 percent.
    quarter(data.attack_rule_of(5, 9));
    data.clusters.emplace_back();
    data.clusters.back().number = 5;
    quarter(data.attack_rule_of(5, 9));
    // A rule the data gives, in either place, is used as it is.
    ASSERT_TRUE(add_game_data(data, "clusters.json",
                              R"({"clusters": [{"number": 5, "unlisted_attacks": {"what": "never"}}]})"));
    EXPECT_EQ(data.attack_rule_of(5, 9).what, common::attack_rule::kind::never);
    ASSERT_TRUE(add_game_data(data, "clusters.json",
                              R"({"clusters": [{"number": 5, "unlisted_attacks": {"what": "always"}}]})"));
    EXPECT_EQ(data.attack_rule_of(5, 9).what, common::attack_rule::kind::always);
}
