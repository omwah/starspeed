// What the shipped conversation graphs do to the game: each case here is one the graphs once got
// wrong. The graphs are read from the source tree, so no game data is needed.
#include "games/common/campaign/talk_events.h"
#include "games/common/dialog/dialog.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <string>
#include <vector>

using namespace starspeed::games::dialog;
using nlohmann::json;

namespace {

using variables = std::map<std::string, std::int64_t>;

struct talk_result {
    variables vars;
    std::vector<std::string> actions;
    std::string state; ///< the state the talk is waiting in ("" once it has ended)
};

/// Holds a talk: from the graph's own start, or from `from`, taking the given lines in turn.
talk_result talk(const std::string& graph, const std::string& from, variables vars,
                 const std::vector<std::size_t>& lines = {}) {
    const std::string game = graph.starts_with("hs_") ? "hyperspeed" : "lightspeed";
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/games/" + game + "/dialog/" + graph +
                     ".json");
    EXPECT_TRUE(in) << graph;
    json document = json::parse(in);
    if (!from.empty())
        document["start"] = json::array({{{"state", from}}});
    auto parsed = parse_conversation(document);
    EXPECT_TRUE(parsed) << graph << ": " << (parsed ? "" : parsed.error().message);
    talk_result result;
    if (!parsed)
        return result;
    conversation_runner runner(*parsed, vars, [&](const std::string& action, variables&) {
        result.actions.push_back(action);
    });
    for (const std::size_t line : lines)
        EXPECT_TRUE(runner.choose(line)) << graph << ", line " << line;
    result.state = runner.finished() ? "" : runner.current()->id;
    result.vars = vars;
    return result;
}

bool acted(const talk_result& r, const std::string& action) {
    return std::find(r.actions.begin(), r.actions.end(), action) != r.actions.end();
}

} // namespace

TEST(conversation_graphs, a_state_gives_and_takes_what_the_original_does) {
    struct expected {
        const char* graph;
        const char* state;
        variables before, after;
    };
    const std::vector<expected> cases = {
        // The Venge's fight takes their treaty away.
        {"venge2", "s97", {{"species.17.treaty", 1}}, {{"species.17.treaty", 0}}},
        {"hs_venge2", "s97", {{"species.17.treaty", 1}}, {{"species.17.treaty", 0}}},
        {"hs_venge4", "s97", {{"species.17.treaty", 1}}, {{"species.17.treaty", 0}}},
        {"hs_venge4", "s6", {}, {{"row.15.14", 1}}},
        {"jot2", "s5", {{"species.15.treaty", 1}}, {{"species.15.treaty", 0}}},
        {"hs_jot2",
         "s5",
         {{"species.15.treaty", 1}, {"venge_talk.a", 1}},
         {{"species.15.treaty", 0}, {"venge_talk.a", 0}}},
        {"hs_jot3", "s9", {}, {{"species.15.treaty", 1}}},
        {"hs_acari2", "s13", {{"species.8.standing", 10}}, {{"species.8.standing", 7}}},
        {"hs_acari4", "s13", {{"species.8.standing", 10}}, {{"species.8.standing", 7}}},
        {"hs_acari2", "s18", {}, {{"species.8.treaty", 1}}},
        {"hs_acari4", "s18", {}, {{"species.8.treaty", 1}}},
        {"hs_halicot4", "s13", {}, {{"species.14.treaty", 1}}},
        {"hs_zor3", "s11", {}, {{"species.25.f0e", 1}}},
        {"hs_fel4", "s9", {}, {{"species.5.treaty", 1}}},
        {"hs_fel4", "s10", {{"species.5.standing", 5}}, {{"species.5.standing", 11}}},
        {"hs_bleph3", "s8", {}, {{"species.19.f0d", 1}}},
        {"hs_bleph3", "s9", {}, {{"species.19.f0d", 1}}},
        {"hs_vort2", "s7", {{"escape_cost", 2}}, {{"escape_cost", 8}}},
        {"hs_vort3", "s7", {{"escape_cost", 2}}, {{"escape_cost", 8}}},
        {"hs_brood4", "s11", {}, {{"species.2.treaty", 1}}},
        {"hs_thoth4",
         "s14",
         {{"species.22.scout_asked", 1}, {"species.22.f0f", 1}},
         {{"species.22.scout_asked", 0}, {"species.22.f0f", 0}}},
    };
    for (const auto& c : cases) {
        const auto r = talk(c.graph, c.state, c.before);
        for (const auto& [name, value] : c.after) {
            const auto it = r.vars.find(name);
            EXPECT_EQ(it == r.vars.end() ? 0 : it->second, value)
                << c.graph << " " << c.state << ": " << name;
        }
    }
}

TEST(conversation_graphs, the_venge_read_a_standing_below_nothing_as_low) {
    for (const auto& [graph, tally] :
         {std::pair{"venge2", "tally.17.14"}, std::pair{"hs_venge2", "row.15.14"}}) {
        EXPECT_EQ(talk(graph, "", {{"species.17.standing", 10}, {tally, 1}}).state, "s2") << graph;
        EXPECT_NE(talk(graph, "", {{"species.17.standing", 200}, {tally, 1}}).state, "s2") << graph;
    }
}

TEST(conversation_graphs, the_zor_think_a_little_less_of_every_caller) {
    EXPECT_EQ(talk("hs_zor4", "", {{"species.25.standing", 20}}).vars.at("species.25.standing"),
              19);
    EXPECT_EQ(talk("hs_zor4", "", {{"species.25.standing", 3}}).vars.at("species.25.standing"), 2);
}

TEST(conversation_graphs, a_balathide_tale_that_was_told_is_followed_by_the_next) {
    struct balathide {
        const char* graph;
        const char* tale; ///< a state that tells it
        int tales;
    };
    for (const auto& b : {balathide{"balath2", "s25", 5}, balathide{"hs_balath2", "s25", 5},
                          balathide{"hs_balath4", "s16", 4}}) {
        // Told, then the talk ended: the count moves on, and goes round after the last.
        auto ended = [&](int count) {
            variables vars{{"species.11.f0f", count}};
            const std::string game =
                std::string(b.graph).starts_with("hs_") ? "hyperspeed" : "lightspeed";
            std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/games/" + game + "/dialog/" +
                             b.graph + ".json");
            json document = json::parse(in);
            document["start"] = json::array({{{"state", b.tale}}});
            for (auto& line : document["states"][b.tale]["choices"])
                line["target"] = "$end";
            auto parsed = parse_conversation(document);
            EXPECT_TRUE(parsed);
            conversation_runner runner(*parsed, vars, [](const std::string&, variables&) {});
            EXPECT_TRUE(runner.choose(0));
            EXPECT_TRUE(runner.finished());
            return vars.at("species.11.f0f");
        };
        EXPECT_EQ(ended(0), 1) << b.graph;
        EXPECT_EQ(ended(b.tales - 1), 0) << b.graph;
    }
}

TEST(conversation_graphs, the_collectors_favour_for_hearing_the_list_counts_once) {
    const variables before{{"species.26.standing", 10}};
    // Both times round, the second answer leads on from the list.
    auto r = talk("hs_collect4", "s20", before, {1});
    EXPECT_EQ(r.vars.at("species.26.standing"), 11);
    EXPECT_EQ(r.vars.at("collect_talk.a"), 1);
    auto heard =
        talk("hs_collect4", "s20", {{"species.26.standing", 10}, {"collect_talk.a", 1}}, {1});
    EXPECT_EQ(heard.vars.at("species.26.standing"), 10);
}

TEST(conversation_graphs, what_the_collectors_greeting_adds_goes_with_the_answer) {
    for (const char* state : {"s13", "s19"}) {
        const auto waiting = talk("hs_collect4", state, {{"species.26.standing", 10}});
        EXPECT_GT(waiting.vars.at("species.26.standing"), 10) << state;
        const auto answered = talk("hs_collect4", state, {{"species.26.standing", 10}}, {1});
        EXPECT_EQ(answered.vars.at("species.26.standing"), 10) << state;
    }
}

TEST(conversation_graphs, standings_are_held_in_bounds_after_the_talks_that_move_them) {
    for (const char* graph : {"dignee2", "hs_dignee2"})
        EXPECT_TRUE(acted(talk(graph, "", {{"species.13.standing", 10}}), "clamp_standings"))
            << graph;
    EXPECT_TRUE(acted(talk("hs_fel4", "", {{"species.5.contacts", 1}, {"species.5.standing", 10}}),
                      "clamp_standings"));
    EXPECT_FALSE(acted(talk("hs_fel4", "", {{"species.5.standing", 10}}), "clamp_standings"));
}

TEST(conversation_graphs, the_cicisbeo_question_asked_again_answers_the_password_again) {
    for (const auto& [graph, word] :
         {std::pair{"cicis2", "talk.word"}, std::pair{"hs_cicis2", "cicis_talk.a"}}) {
        // The question with the word already typed, then a long answer, then back to the question.
        const auto first = talk(graph, "s14", {{word, 2}, {"species.3.standing", 20}});
        ASSERT_EQ(first.vars.at("species.3.standing"), 16) << graph;
        const auto again = talk(graph, "s14", {{word, 2}, {"species.3.standing", 20}}, {1, 0, 7});
        EXPECT_EQ(again.vars.at("species.3.standing"), 12) << graph;
    }
}

TEST(conversation_graphs, systems_given_or_told_of_are_written_for_the_chart) {
    const auto fel = talk("fel", "s7", {{"species_color.0", 14}});
    EXPECT_EQ(fel.vars.at("system.18.color"), 14);
    EXPECT_EQ(fel.vars.at("system.18.visited"), 1);
    EXPECT_EQ(fel.vars.at("system.18.surveyed"), 1);
    const auto collect = talk("hs_collect4", "s19", {{"hs_species_color.26", 7}});
    EXPECT_EQ(collect.vars.at("hs_system.0.species"), 26);
    EXPECT_EQ(collect.vars.at("hs_system.0.color"), 7);
    EXPECT_EQ(collect.vars.at("hs_system.0.kind"), 1);
    EXPECT_TRUE(acted(collect, "rename_system:0:collectors"));
    const auto trajan = talk("hs_trajan4", "s9", {{"hs_species_color.0", 14}});
    EXPECT_EQ(trajan.vars.at("hs_system.21.species"), 0);
    EXPECT_EQ(trajan.vars.at("hs_system.21.kind"), 255);
    EXPECT_EQ(trajan.vars.at("hs_system.21.color"), 14);
    EXPECT_TRUE(acted(trajan, "rename_system:21:trajan"));
    for (const auto& [graph, pre] :
         {std::pair{"dignee2", std::string()}, std::pair{"hs_dignee2", std::string("hs_")}}) {
        const auto r = talk(graph, "s14_c18", {{pre + "species_color.0", 14}});
        EXPECT_EQ(r.vars.at(pre + "system.47.color"), 14) << graph;
        EXPECT_EQ(r.vars.at(pre + "system.47.visited"), 1) << graph;
    }
}

namespace {

/// A cluster of three systems, spawned out of file order.
entt::entity spawn_three_systems(entt::registry& world) {
    entt::entity second = entt::null;
    for (const std::uint16_t index : {2, 0, 1}) {
        const auto e = world.create();
        auto& system = world.emplace<starspeed::games::star_system_info>(e);
        system.name = "system " + std::to_string(index);
        system.index = index;
        if (index == 1)
            second = e;
    }
    return second;
}

} // namespace

TEST(conversation_system_changes, what_a_talk_writes_of_a_system_changes_the_cluster) {
    entt::registry world;
    const auto second = spawn_three_systems(world);
    for (const std::string pre : {"", "hs_"}) {
        variables vars{{pre + "system.1.species", 26}, {pre + "system.1.color", 7},
                       {pre + "system.1.visited", 1},  {pre + "system.1.surveyed", 1},
                       {pre + "system.1.taken", 1},    {pre + "system.1.kind", 255},
                       {pre + "system.31.f17", 4},     {pre + "system.9.visited", 1},
                       {pre + "species_color.0", 14}};
        starspeed::games::common::apply_system_changes(world, vars);
        const auto& system = world.get<starspeed::games::star_system_info>(second);
        EXPECT_EQ(system.species, 26);
        EXPECT_EQ(system.header_fields[2], 7);
        EXPECT_EQ(system.trailer[1], 1);
        EXPECT_EQ(system.trailer[2], 1);
        EXPECT_EQ(system.trailer[3], 1);
        EXPECT_EQ(system.trailer[5], 255);
        EXPECT_EQ(system.kind, 255);
        // What was carried out is gone, and what was written of a system the cluster lacks; other
        // names are left.
        EXPECT_EQ(vars, (variables{{pre + "system.31.f17", 4}, {pre + "species_color.0", 14}}));
        world.get<starspeed::games::star_system_info>(second) = {
            .name = "system 1", .id = {}, .index = 1};
    }
}

TEST(conversation_system_changes, a_system_handed_over_takes_its_new_name) {
    entt::registry world;
    const auto second = spawn_three_systems(world);
    const std::map<std::string, std::string> names{{"trajan", "New Name"}};
    using starspeed::games::common::rename_system;
    EXPECT_FALSE(rename_system(world, "event:1", names));
    EXPECT_TRUE(rename_system(world, "rename_system:7:trajan", names));
    EXPECT_TRUE(rename_system(world, "rename_system:1:nobody", names));
    EXPECT_EQ(world.get<starspeed::games::star_system_info>(second).name, "system 1");
    EXPECT_TRUE(rename_system(world, "rename_system:1:trajan", names));
    EXPECT_EQ(world.get<starspeed::games::star_system_info>(second).name, "New Name");
}

TEST(conversation_system_changes, an_earlier_versions_leftovers_are_dropped_unapplied) {
    variables vars{{"hs_system.0.species", 26},
                   {"system.3.visited", 1},
                   {"system.31.f17", 4},
                   {"species.23.standing", 7}};
    starspeed::games::common::drop_system_changes(vars);
    EXPECT_EQ(vars, (variables{{"system.31.f17", 4}, {"species.23.standing", 7}}));
}

// A line of a state's own list is taken only if its conditions still hold when it is chosen. The
// variables a talk's screen mirrors from the game (`hs_*`) are brought up to date only as a choice
// is made, so no shipped line may depend on one: it would be refused on stale figures.
TEST(conversation_graphs, no_list_line_of_a_shipped_graph_reads_a_mirrored_variable) {
    namespace fs = std::filesystem;
    int lines = 0;
    for (const char* game : {"lightspeed", "hyperspeed"}) {
        const fs::path dir = fs::path(STARSPEED_SOURCE_DIR) / "games" / game / "dialog";
        ASSERT_TRUE(fs::exists(dir)) << dir;
        for (const auto& entry : fs::directory_iterator(dir)) {
            if (entry.path().extension() != ".json")
                continue;
            std::ifstream in(entry.path());
            const json document = json::parse(in, nullptr, false);
            if (!document.is_object() || !document.contains("states"))
                continue; // (an index, not a graph)
            const auto parsed = parse_conversation(document);
            ASSERT_TRUE(parsed) << entry.path() << ": " << parsed.error().message;
            for (const auto& [id, state] : parsed->states)
                for (const auto& line : state.list) {
                    ++lines;
                    for (const auto& when : line.when) {
                        EXPECT_FALSE(when.variable.starts_with("hs_"))
                            << entry.path().filename() << " " << id << ": " << when.variable;
                        EXPECT_FALSE(when.other.starts_with("hs_"))
                            << entry.path().filename() << " " << id << ": " << when.other;
                    }
                }
        }
    }
    EXPECT_GT(lines, 0);
}
