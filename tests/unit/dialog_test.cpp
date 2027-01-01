#include "games/common/dialog/dialog.h"
#include "games/hyperspeed/colony.h"

#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace starspeed::games::dialog;
using nlohmann::json;

namespace {

const char* kGraph = R"({
  "start": "greeting",
  "nodes": {
    "greeting": {
      "text": "t.greeting",
      "on_enter": [ { "var": "met", "set": 1 } ],
      "choices": [
        { "text": "c.peace", "target": "peace", "effects": [ { "var": "standing", "add": 2 } ] },
        { "text": "c.extort", "target": "extort", "when": [ { "var": "standing", "op": ">=", "value": 3 } ] },
        { "text": "c.leave" }
      ]
    },
    "peace": { "text": "t.peace", "next": "greeting" },
    "extort": { "text": "t.extort", "effects": [] }
  }
})";

graph load() {
    auto g = parse_graph(json::parse(kGraph));
    EXPECT_TRUE(g) << (g ? "" : g.error().message);
    return *g;
}

} // namespace

TEST(dialog_graph, parses_nodes_choices_conditions_and_effects) {
    const auto g = load();
    EXPECT_EQ(g.start, "greeting");
    ASSERT_NE(g.find("greeting"), nullptr);
    const auto& n = *g.find("greeting");
    EXPECT_EQ(n.text, "t.greeting");
    ASSERT_EQ(n.on_enter.size(), 1u);
    ASSERT_EQ(n.choices.size(), 3u);
    EXPECT_EQ(n.choices[0].effects[0].what, effect::kind::add);
    EXPECT_EQ(n.choices[1].when[0].comparison, condition::op::ge);
    EXPECT_EQ(n.choices[2].target, "");
    EXPECT_EQ(g.find("peace")->next, "greeting");
    EXPECT_EQ(g.find("nothing"), nullptr);
}

TEST(dialog_graph, lists_every_string_it_can_show) {
    const auto ids = runner::string_ids(load());
    EXPECT_EQ(ids, (std::vector<std::string>{"c.extort", "c.leave", "c.peace", "t.extort",
                                             "t.greeting", "t.peace"}));
}

TEST(dialog_graph, rejects_broken_graphs) {
    EXPECT_FALSE(parse_graph(json::object()));
    EXPECT_FALSE(parse_graph(json::parse(R"({"start":"a","nodes":{}})")));     // missing start node
    EXPECT_FALSE(parse_graph(json::parse(R"({"nodes":{"a":{"text":"x"}}})"))); // no start
    EXPECT_FALSE(parse_graph(json::parse(R"({"start":"a","nodes":{"a":{}}})"))); // no text
    EXPECT_FALSE(parse_graph(
        json::parse(R"({"start":"a","nodes":{"a":{"text":"x","next":"zz"}}})"))); // dangling next
    EXPECT_FALSE(parse_graph(json::parse(
        R"({"start":"a","nodes":{"a":{"text":"x","choices":[{"text":"y","target":"zz"}]}}})")));
    EXPECT_FALSE(parse_graph(json::parse(
        R"({"start":"a","nodes":{"a":{"text":"x","choices":[{"text":"y","when":[{"var":"v","op":"~","value":1}]}]}}})")));
    EXPECT_FALSE(parse_graph(
        json::parse(R"({"start":"a","nodes":{"a":{"text":"x","on_enter":[{"var":"v"}]}}})")));
}

TEST(dialog_runner, walks_the_graph_and_changes_variables) {
    const auto g = load();
    std::map<std::string, std::int64_t> vars;
    runner r(g, vars);
    ASSERT_FALSE(r.finished());
    EXPECT_EQ(r.current()->id, "greeting");
    EXPECT_EQ(vars["met"], 1);                                // on_enter ran
    EXPECT_EQ(r.offered(), (std::vector<std::size_t>{0, 2})); // "extort" needs standing >= 3

    ASSERT_TRUE(r.choose(0)); // peace: standing += 2
    EXPECT_EQ(vars["standing"], 2);
    EXPECT_EQ(r.current()->id, "peace");
    EXPECT_TRUE(r.offered().empty());
    r.advance(); // continues to the greeting
    EXPECT_EQ(r.current()->id, "greeting");
    EXPECT_EQ(r.offered(), (std::vector<std::size_t>{0, 2}));
    ASSERT_TRUE(r.choose(0));
    r.advance();
    EXPECT_EQ(vars["standing"], 4);
    EXPECT_EQ(r.offered(), (std::vector<std::size_t>{0, 1, 2})); // now extort is offered
    ASSERT_TRUE(r.choose(1));
    EXPECT_EQ(r.current()->id, "extort");
    r.advance();
    EXPECT_TRUE(r.finished()); // a node with no next ends it
}

TEST(dialog_runner, a_choice_with_no_target_ends_the_conversation) {
    const auto g = load();
    std::map<std::string, std::int64_t> vars;
    runner r(g, vars);
    ASSERT_TRUE(r.choose(1)); // offered #1 is "leave" (index 2)
    EXPECT_TRUE(r.finished());
    EXPECT_EQ(r.current(), nullptr);
    EXPECT_FALSE(r.choose(0));
    r.advance(); // harmless
}

TEST(dialog_runner, rejects_choices_out_of_range) {
    const auto g = load();
    std::map<std::string, std::int64_t> vars;
    runner r(g, vars);
    EXPECT_FALSE(r.choose(2)); // only two are offered
    EXPECT_EQ(r.current()->id, "greeting");
}

TEST(dialog_conditions, compare_with_missing_variables_as_zero) {
    std::map<std::string, std::int64_t> v{{"a", 5}};
    EXPECT_TRUE(holds({"a", condition::op::eq, 5, {}}, v));
    EXPECT_TRUE(holds({"a", condition::op::ne, 4, {}}, v));
    EXPECT_TRUE(holds({"a", condition::op::gt, 4, {}}, v));
    EXPECT_TRUE(holds({"a", condition::op::le, 5, {}}, v));
    EXPECT_FALSE(holds({"a", condition::op::lt, 5, {}}, v));
    EXPECT_TRUE(holds({"missing", condition::op::eq, 0, {}}, v));
    EXPECT_TRUE(holds({"missing", condition::op::lt, 1, {}}, v));
    apply({"n", effect::kind::add, 3, ""}, v);
    apply({"n", effect::kind::add, -1, ""}, v);
    apply({"a", effect::kind::set, 9, ""}, v);
    EXPECT_EQ(v["n"], 2);
    EXPECT_EQ(v["a"], 9);
}

// ------------------------------------------------------------------------------ conversations

namespace {

const char* kConversation = R"({
  "bin": "x.bin",
  "on_start": [ "prepare" ],
  "start": [
    { "when": [ { "var": "friend", "op": ">=", "value": 5 } ], "state": "warm" },
    { "state": "cold" } ],
  "states": {
    "warm": { "node": 0, "entry": 1, "music": 2, "remember": true,
              "choices": [ { "target": "ask" }, { "target": "$end" } ] },
    "cold": { "node": 1, "remember": true, "on_enter": [ { "var": "met", "set": 1 } ],
              "choices": [ { "target": "ask", "effects": [ { "var": "asked", "add": 1 } ], "actions": [ "note" ] },
                           { "target": "$end" } ] },
    "ask":  { "switch": [ { "when": [ { "var": "met", "op": "==", "value": 1 } ], "target": "topics" },
                          { "target": "$previous" } ] },
    "topics": { "node": 2, "choices": [ { "target": "topics2" }, { "target": "$previous" } ] },
    "topics2": { "node": 3, "continue": "$previous", "on_enter": [ { "var": "copy_of_asked", "copy": "asked" } ] },
    "done": { "end": true } } })";

conversation load_conversation() {
    auto c = parse_conversation(json::parse(kConversation));
    EXPECT_TRUE(c) << (c ? "" : c.error().message);
    return *c;
}

} // namespace

TEST(conversation, parses_states_start_rules_and_metadata) {
    const auto c = load_conversation();
    EXPECT_EQ(c.bin, "x.bin");
    EXPECT_EQ(c.on_start_actions, std::vector<std::string>{"prepare"});
    ASSERT_EQ(c.start.size(), 2u);
    ASSERT_NE(c.find("warm"), nullptr);
    EXPECT_EQ(c.find("warm")->node, 0);
    EXPECT_EQ(c.find("warm")->entry, 1);
    EXPECT_EQ(c.find("warm")->music, 2);
    EXPECT_TRUE(c.find("warm")->remember);
    EXPECT_EQ(c.find("ask")->branches.size(), 2u);
    EXPECT_EQ(c.find("topics2")->continue_to, "$previous");
    EXPECT_TRUE(c.find("done")->ends);
    EXPECT_EQ(conversation_runner::nodes_used(c), (std::vector<int>{0, 1, 2, 3}));
}

TEST(conversation, rejects_broken_conversations) {
    auto bad = [](const char* text) { return !parse_conversation(json::parse(text)); };
    EXPECT_TRUE(bad("{}"));
    EXPECT_TRUE(bad(R"({"bin":"x","start":[{"state":"a"}],"states":{}})"));  // unknown start state
    EXPECT_TRUE(bad(R"({"bin":"x","start":[],"states":{"a":{"node":0}}})")); // no start rules
    EXPECT_TRUE(bad(R"({"states":{"a":{"node":0}},"start":[{"state":"a"}]})")); // no bin
    EXPECT_TRUE(
        bad(R"({"bin":"x","start":[{"state":"a"}],"states":{"a":{}}})")); // nothing in a state
    EXPECT_TRUE(bad(
        R"({"bin":"x","start":[{"state":"a"}],"states":{"a":{"node":0,"choices":[{"target":"zz"}]}}})"));
    EXPECT_TRUE(
        bad(R"({"bin":"x","start":[{"state":"a"}],"states":{"a":{"switch":[{"target":"zz"}]}}})"));
    EXPECT_TRUE(bad(
        R"({"bin":"x","start":[{"state":"a"}],"states":{"a":{"node":0,"switch":[{"target":"a"}]}}})"));
    EXPECT_TRUE(
        bad(R"({"bin":"x","start":[{"state":"a"}],"states":{"a":{"node":0,"continue":"zz"}}})"));
    EXPECT_FALSE(
        bad(R"({"bin":"x","start":[{"state":"a"}],"states":{"a":{"node":0,"continue":"$end"}}})"));
}

TEST(conversation_runner, picks_the_first_matching_start_rule_after_the_start_actions) {
    const auto c = load_conversation();
    std::map<std::string, std::int64_t> vars;
    std::vector<std::string> actions;
    auto record = [&](const std::string& a, std::map<std::string, std::int64_t>& v) {
        actions.push_back(a);
        if (a == "prepare")
            v["friend"] = 9; // the start action runs before the rules are tried
    };
    conversation_runner warm(c, vars, record);
    EXPECT_EQ(warm.current()->id, "warm");
    EXPECT_EQ(actions, std::vector<std::string>{"prepare"});

    std::map<std::string, std::int64_t> cool;
    conversation_runner cold(c, cool);
    EXPECT_EQ(cold.current()->id, "cold");
    EXPECT_EQ(cool["met"], 1); // on_enter ran
}

TEST(conversation_runner, follows_choices_switches_and_the_previous_menu) {
    const auto c = load_conversation();
    std::map<std::string, std::int64_t> vars;
    std::vector<std::string> actions;
    conversation_runner r(c, vars, [&](const std::string& a, auto&) { actions.push_back(a); });
    ASSERT_EQ(r.current()->id, "cold");
    EXPECT_EQ(r.previous(), "cold");
    ASSERT_TRUE(r.choose(0)); // ask: effects and action, then the switch -> topics (met == 1)
    EXPECT_EQ(vars["asked"], 1);
    EXPECT_EQ(actions.back(), "note");
    EXPECT_EQ(r.current()->id, "topics");
    ASSERT_TRUE(r.choose(0)); // topics2: its node is only read, any option continues
    EXPECT_EQ(r.current()->id, "topics2");
    EXPECT_EQ(vars["copy_of_asked"], 1);
    ASSERT_TRUE(r.choose(5)); // "continue" ignores which option: back to the remembered menu
    EXPECT_EQ(r.current()->id, "cold");
    EXPECT_FALSE(r.choose(9)); // no such option
    ASSERT_TRUE(r.choose(1));  // $end
    EXPECT_TRUE(r.finished());
    EXPECT_FALSE(r.choose(0));
}

TEST(conversation_runner, a_switch_with_no_match_ends_the_conversation_and_loops_are_bounded) {
    auto c = parse_conversation(json::parse(R"({"bin":"x","start":[{"state":"a"}],"states":{
        "a":{"switch":[{"when":[{"var":"v","op":"==","value":1}],"target":"b"}]},
        "b":{"node":0,"choices":[{"target":"$end"}]}}})"));
    ASSERT_TRUE(c);
    std::map<std::string, std::int64_t> vars;
    EXPECT_TRUE(conversation_runner(*c, vars).finished());
    vars["v"] = 1;
    EXPECT_EQ(conversation_runner(*c, vars).current()->id, "b");

    auto loop = parse_conversation(json::parse(R"({"bin":"x","start":[{"state":"a"}],"states":{
        "a":{"switch":[{"target":"b"}]},"b":{"switch":[{"target":"a"}]}}})"));
    ASSERT_TRUE(loop);
    std::map<std::string, std::int64_t> v2;
    EXPECT_TRUE(conversation_runner(*loop, v2).finished()); // gives up rather than spinning
}

TEST(conversation_runner, derived_variables_and_variable_comparisons_steer_the_start) {
    auto c = parse_conversation(json::parse(R"({"bin":"x",
      "derived": { "band": { "of": "level", "add": -1, "div": 6 } },
      "start": [ { "when": [ { "var": "band", "op": "==", "value": 2 } ], "state": "high" },
                 { "when": [ { "var": "a", "op": "<", "other": "b" } ], "state": "less" },
                 { "state": "low" } ],
      "states": { "high": {"node":0}, "less": {"node":1}, "low": {"node":2} } })"));
    ASSERT_TRUE(c) << c.error().message;
    std::map<std::string, std::int64_t> v{{"level", 14}}; // (14 - 1) / 6 == 2
    EXPECT_EQ(conversation_runner(*c, v).current()->id, "high");
    v = {{"level", 3}, {"a", 1}, {"b", 5}}; // (3 - 1) / 6 == 0; a < b
    EXPECT_EQ(conversation_runner(*c, v).current()->id, "less");
    v = {{"level", 0}, {"a", 7}, {"b", 5}};
    EXPECT_EQ(conversation_runner(*c, v).current()->id, "low"); // -1 / 6 truncates to 0
}

TEST(conversation_runner, a_derived_variable_can_be_a_table_of_a_sum_and_steer_the_tune) {
    auto c = parse_conversation(json::parse(R"({"bin":"x",
      "derived": { "tune": { "of": "a", "plus": ["b", "c"], "table": [0, 1, 1, 2], "tail": 2 } },
      "start": [ { "state": "s" } ],
      "states": { "s": {"node":0, "music":0, "music_var":"tune"} } })"));
    ASSERT_TRUE(c) << c.error().message;
    auto tune = [&](std::int64_t a, std::int64_t b, std::int64_t cc) {
        std::map<std::string, std::int64_t> v{{"a", a}, {"b", b}, {"c", cc}};
        return conversation_runner(*c, v).music();
    };
    EXPECT_EQ(tune(0, 0, 0), 0);
    EXPECT_EQ(tune(1, 1, 0), 1);
    EXPECT_EQ(tune(1, 1, 1), 2);
    EXPECT_EQ(tune(4, 3, 2), 7); // beyond the table: the sum less the tail
}

TEST(conversation_runner, init_rules_and_the_start_state_are_decided_from_the_values_as_given) {
    auto c = parse_conversation(json::parse(R"({"bin":"x",
      "init": [ { "when": [ { "var": "free", "op": "==", "value": 0 } ], "effects": [ { "var": "stage", "set": 2 } ] },
                { "when": [ { "var": "stage", "op": "==", "value": 0 } ], "effects": [ { "var": "level", "add": 5 } ] } ],
      "start": [ { "when": [ { "var": "stage", "op": "==", "value": 2 } ], "state": "late" }, { "state": "early" } ],
      "states": { "late": {"node":0}, "early": {"node":1} } })"));
    ASSERT_TRUE(c) << c.error().message;
    std::map<std::string, std::int64_t> v{{"free", 0}};
    // The start state is chosen before the assignments are applied, and every init rule is tested
    // before any of them changes a value: stage is still 0 for both decisions.
    EXPECT_EQ(conversation_runner(*c, v).current()->id, "early");
    EXPECT_EQ(v["stage"], 2);
    EXPECT_EQ(v["level"], 5);
}

TEST(conversation_runner, end_rules_run_once_when_the_conversation_ends_and_masks_test_bits) {
    auto c = parse_conversation(json::parse(R"({"bin":"x",
      "on_end": [ { "when": [ { "var": "flags", "mask": 2, "op": "!=", "value": 0 } ], "actions": ["bit2"],
                    "effects": [ { "var": "ended", "add": 1 } ] },
                  { "when": [ { "var": "flags", "mask": 4, "op": "!=", "value": 0 } ], "actions": ["bit4"] } ],
      "start": [ { "state": "a" } ],
      "states": { "a": { "node": 0, "choices": [ { "target": "$end", "effects": [ { "var": "flags", "set": 3 } ] } ] } } })"));
    ASSERT_TRUE(c) << c.error().message;
    std::map<std::string, std::int64_t> v;
    std::vector<std::string> seen;
    conversation_runner r(*c, v, [&](const std::string& a, auto&) { seen.push_back(a); });
    EXPECT_TRUE(seen.empty());
    ASSERT_TRUE(r.choose(0));
    EXPECT_EQ(seen, std::vector<std::string>{"bit2"});
    EXPECT_EQ(v["ended"], 1);
}

TEST(conversation_runner, a_choice_that_ends_the_talk_in_a_trade_is_hidden_where_trades_are) {
    // (As in a call between ships; a call in a fight closes the offers that ask for one.)
    auto c = parse_conversation(json::parse(R"({"bin":"x", "start": [ { "state": "menu" } ],
      "states": {
        "menu": { "node": 0, "list": [ { "text": 0, "target": "deal" }, { "text": 1, "target": "bye" },
                                       { "text": 2, "target": "$end", "actions": ["trade"] } ] },
        "deal": { "end": true, "actions": ["trade"] },
        "bye": { "end": true, "actions": ["wave"] } } })"));
    ASSERT_TRUE(c) << c.error().message;
    std::map<std::string, std::int64_t> v;
    conversation_runner r(*c, v);
    EXPECT_TRUE(r.asks_for(*r.choice_at(0), "trade"));
    EXPECT_FALSE(r.asks_for(*r.choice_at(1), "trade"));
    EXPECT_TRUE(r.asks_for(*r.choice_at(2), "trade"));
    r.hide_actions({"trade"});
    EXPECT_EQ(r.lines(), std::vector<std::size_t>{1});
}

TEST(conversation_runner,
     a_state_that_ends_the_talk_does_what_entering_it_does_once_before_the_end_rules) {
    // Each way a state is come to: a choice, a line, a `continue`, a switch, and the start rules.
    auto c = parse_conversation(json::parse(R"({"bin":"x",
      "derived": { "twice": { "of": "done", "plus": ["done"] } },
      "on_end": [ { "when": [ { "var": "twice", "op": "==", "value": 2 } ], "actions": ["after:2"] },
                  { "when": [ { "var": "twice", "op": "!=", "value": 2 } ], "actions": ["after"] } ],
      "start": [ { "when": [ { "var": "at", "op": "==", "value": 1 } ], "state": "over" },
                 { "when": [ { "var": "at", "op": "==", "value": 2 } ], "state": "read" },
                 { "when": [ { "var": "at", "op": "==", "value": 3 } ], "state": "way" },
                 { "state": "menu" } ],
      "states": {
        "menu": { "node": 0, "list": [ { "text": 0, "target": "over", "actions": ["line"] } ],
                  "choices": [ { "target": "over", "actions": ["choice"] }, { "target": "way" },
                               { "target": "bare" }, { "target": "$end" } ] },
        "read": { "node": 1, "continue": "over" },
        "way": { "actions": ["way"], "switch": [ { "target": "over" } ] },
        "over": { "end": true, "on_enter": [ { "var": "done", "add": 1 } ], "actions": ["one", "two"] },
        "bare": { "end": true } } })"));
    ASSERT_TRUE(c) << c.error().message;
    using list = std::vector<std::string>;
    const auto played = [&](std::int64_t at, std::optional<std::size_t> pick) {
        std::map<std::string, std::int64_t> v{{"at", at}};
        list seen;
        conversation_runner r(*c, v, [&](const std::string& a, auto& vars) {
            seen.push_back(a);
            if (a == "one") {
                EXPECT_EQ(vars["done"], 1) << "the effects come before the actions";
            }
        });
        EXPECT_EQ(r.finished(), !pick);
        if (pick) {
            EXPECT_TRUE(r.choose(*pick));
        }
        EXPECT_TRUE(r.finished());
        EXPECT_FALSE(r.choose(0)) << "nothing more is done in a talk that has ended";
        return seen;
    };
    EXPECT_EQ(played(0, 0), (list{"line", "one", "two", "after:2"}));
    EXPECT_EQ(played(0, 1), (list{"choice", "one", "two", "after:2"}));
    EXPECT_EQ(played(0, 2), (list{"way", "one", "two", "after:2"}));
    EXPECT_EQ(played(1, {}), (list{"one", "two", "after:2"}));
    EXPECT_EQ(played(2, 0), (list{"one", "two", "after:2"}));
    EXPECT_EQ(played(3, {}), (list{"way", "one", "two", "after:2"}));
    // One that does nothing ends the talk as `$end` does.
    EXPECT_EQ(played(0, 3), list{"after"});
    EXPECT_EQ(played(0, 4), list{"after"});
}

TEST(conversation_runner, a_talk_put_at_a_state_does_its_end_though_its_opening_had_ended) {
    auto c = parse_conversation(json::parse(R"({"bin":"x", "on_end": [ { "actions": ["after"] } ],
      "start": [ { "state": "over" } ],
      "states": { "menu": { "node": 0, "choices": [ { "target": "over" } ] },
                  "over": { "end": true, "actions": ["over"] } } })"));
    ASSERT_TRUE(c) << c.error().message;
    std::map<std::string, std::int64_t> v;
    std::vector<std::string> seen;
    conversation_runner r(*c, v, [&](const std::string& a, auto&) { seen.push_back(a); });
    ASSERT_TRUE(r.finished());
    const std::vector<std::string> end{"over", "after"};
    EXPECT_EQ(seen, end);
    seen.clear();
    EXPECT_FALSE(r.resume("over", {})) << "no saved game is at a state that ends the talk";
    EXPECT_TRUE(seen.empty());
    ASSERT_TRUE(r.resume("menu", {}));
    EXPECT_TRUE(seen.empty());
    ASSERT_TRUE(r.choose(0));
    EXPECT_EQ(seen, end);
    seen.clear();
    r.jump("over");
    EXPECT_EQ(seen, end);
}

TEST(conversation_runner, clamp_effects_keep_a_variable_in_range) {
    auto c = parse_conversation(json::parse(R"({"bin":"x",
      "init": [ { "effects": [ { "var": "standing", "clamp": [1, 24] } ] } ],
      "start": [ { "state": "a" } ], "states": { "a": {"node":0} } })"));
    ASSERT_TRUE(c) << c.error().message;
    std::map<std::string, std::int64_t> v;
    conversation_runner a(*c, v);
    EXPECT_EQ(v["standing"], 1);
    v["standing"] = 30;
    conversation_runner b(*c, v);
    EXPECT_EQ(v["standing"], 24);
}

TEST(dialog_conversation, insert_species_names_the_variable_that_holds_the_species_for_each_node) {
    const auto c = parse_conversation(json::parse(R"({
      "bin": "x.bin",
      "insert_species": { "13": "species.29.order_target", "7": "species.29.f16" },
      "start": [ { "state": "a" } ],
      "states": { "a": { "end": true } }
    })"));
    ASSERT_TRUE(c) << (c ? "" : c.error().message);
    EXPECT_EQ(c->insert_species.at(13), "species.29.order_target");
    EXPECT_EQ(c->insert_species.at(7), "species.29.f16");
    EXPECT_FALSE(parse_conversation(json::parse(R"({"bin":"x.bin","insert_species":{"1":3},"start":[{"state":"a"}],"states":{"a":{"end":true}}})")));
}

TEST(dialog_conversation, builds_a_list_from_the_lines_that_hold) {
    const auto parsed = parse_conversation(json::parse(R"({
      "bin": "x.bin",
      "start": [ { "state": "ask" } ],
      "states": {
        "ask": { "node": 0, "entry_var": "lit", "figures": ["count"],
                 "list": [ { "text": 2, "when": [ { "var": "a", "op": "==", "value": 0 } ], "target": "a" },
                           { "text": 3, "when": [ { "var": "b", "op": "==", "value": 0 } ], "target": "b" } ],
                 "choices": [ { "target": "$end" } ] },
        "a": { "node": 1, "choices": [ { "target": "$end" } ] },
        "b": { "node": 2, "choices": [ { "target": "$end" } ] }
      }
    })"));
    ASSERT_TRUE(parsed) << parsed.error().message;
    std::map<std::string, std::int64_t> vars{{"a", 1}, {"lit", 2}};
    conversation_runner r(*parsed, vars);
    EXPECT_EQ(r.lines(), (std::vector<std::size_t>{1})); // only the second line holds
    EXPECT_EQ(r.entry(), 2);
    vars["count"] = 4;
    EXPECT_EQ(r.filled("[@] OF THEM"), "[4] OF THEM");
    ASSERT_TRUE(r.choose(0)); // it is the first option shown
    EXPECT_EQ(r.current()->id, "b");

    std::map<std::string, std::int64_t> again;
    conversation_runner both(*parsed, again);
    EXPECT_EQ(both.lines().size(), 2u);
    ASSERT_TRUE(both.choose(2)); // the button follows the lines
    EXPECT_TRUE(both.finished());
}

TEST(dialog_conversation,
     a_line_whose_conditions_no_longer_hold_is_refused_and_its_effects_not_applied) {
    const auto parsed = parse_conversation(json::parse(R"({
      "bin": "x.bin",
      "start": [ { "state": "ask" } ],
      "states": {
        "ask": { "node": 0,
                 "list": [ { "text": 2, "when": [ { "var": "ok", "op": "==", "value": 1 } ],
                             "effects": [ { "var": "paid", "add": 1 } ], "target": "done" } ],
                 "choices": [ { "target": "$end" } ] },
        "done": { "node": 1, "choices": [ { "target": "$end" } ] }
      }
    })"));
    ASSERT_TRUE(parsed) << parsed.error().message;
    std::map<std::string, std::int64_t> vars{{"ok", 1}};
    conversation_runner r(*parsed, vars);
    ASSERT_EQ(r.lines().size(), 1u);
    vars["ok"] = 0; // (a script changed it after the line was shown)
    EXPECT_FALSE(r.choose(0));
    EXPECT_EQ(vars.count("paid"), 0u);
    EXPECT_TRUE(r.lines().empty());
    EXPECT_EQ(r.current()->id, "ask");
}

namespace {
/// A conversation of the states given, which begins at `a`, with `more` beside them.
starspeed::core::result<conversation> talk_of(const std::string& states,
                                              const std::string& more = {}) {
    return parse_conversation(json::parse(R"({"bin": "x.json", "start": [{"state": "a"}], )" +
                                          more + (more.empty() ? "" : ", ") + R"("states": )" +
                                          states + "}"));
}
} // namespace

TEST(dialog_conversation, inserts_show_a_variables_text_or_its_number) {
    const auto talk =
        talk_of(R"({"a": {"node": 0, "choices": [{"target": "$end"}]}})",
                R"("inserts": {"fee": {"var": "quay.fee", "thousands": true}, "plain": "quay.fee",
                       "spaced": {"var": "quay.fee", "thousands": " "}, "port": "port.name"})");
    ASSERT_TRUE(talk) << talk.error().message;
    std::map<std::string, std::int64_t> vars{{"quay.fee", -1234567}};
    starspeed::games::text_map texts;
    texts["port.name"] = "{fee}";
    conversation_runner r(*talk, vars, nullptr, &texts);
    const auto names = r.names_now();
    EXPECT_EQ(fill_names("{fee}|{plain}|{spaced}", names), "-1,234,567|-1234567|-1 234 567");
    // What is put in is not looked through again, and a name nobody gave stays as it is written.
    EXPECT_EQ(fill_names("{port} {none} {", names), "{fee} {none} {");
    EXPECT_EQ(number_words(999, ","), "999");
    EXPECT_EQ(number_words(1000, ","), "1,000");
    EXPECT_EQ(number_words(std::numeric_limits<std::int64_t>::min(), ","),
              "-9,223,372,036,854,775,808");
    EXPECT_FALSE(talk_of(R"({"a": {"node": 0, "choices": [{}]}})", R"("inserts": {"Fee": "x"})"));
    EXPECT_FALSE(talk_of(R"({"a": {"node": 0, "choices": [{}]}})", R"("inserts": {"fee": {}})"));
}

TEST(dialog_conversation, a_figure_loses_its_bracket_only_where_it_is_asked_to) {
    const auto talk =
        talk_of(R"({"a": {"node": 0, "figures": ["n", "m"], "choices": [{"target": "$end"}]}})");
    ASSERT_TRUE(talk) << talk.error().message;
    std::map<std::string, std::int64_t> vars{{"n", 4}, {"m", 12}};
    conversation_runner r(*talk, vars);
    EXPECT_EQ(r.filled("day [0 of [0", true), "day 4 of 12");
    EXPECT_EQ(r.filled("day [0.").substr(0, 6), "day [4") << "as the originals' words have it";
}

TEST(dialog_conversation, a_state_that_goes_on_by_itself_needs_where_it_goes_on_to) {
    const auto good = talk_of(R"({"a": {"node": 0, "goes_on": 140, "continue": "$end"}})");
    ASSERT_TRUE(good) << good.error().message;
    EXPECT_EQ(good->states.at("a").goes_on, 140);
    const auto timed = talk_of(R"({"a": {"node": 0, "goes_on": true, "continue": "$end"}})");
    ASSERT_TRUE(timed) << timed.error().message;
    EXPECT_EQ(timed->states.at("a").goes_on, 0);
    EXPECT_FALSE(talk_of(R"({"a": {"node": 0, "goes_on": true, "choices": [{}]}})"));
    EXPECT_FALSE(talk_of(R"({"a": {"node": 0, "goes_on": 0, "continue": "$end"}})"));
    EXPECT_FALSE(talk_of(R"({"a": {"node": 0, "goes_on": "soon", "continue": "$end"}})"));
}

TEST(dialog_conversation, a_script_gives_as_many_answers_as_it_likes_where_a_line_asks_for_them) {
    const auto talk = talk_of(R"({
        "a": {"node": 0, "remember": true,
              "list": [{"text": 0, "target": "b"},
                       {"from": "mod.p.things:lamps", "target": "b",
                        "when": [{"var": "shut", "op": "==", "value": 0}],
                        "effects": [{"var": "asked", "add": 1}]}],
              "choices": [{"target": "$end"}]},
        "b": {"node": 1, "continue": "$previous"}})");
    ASSERT_TRUE(talk) << talk.error().message;
    std::map<std::string, std::int64_t> vars;
    std::vector<std::string> asked;
    const auto answers = [&](const std::string& from, const std::string& state) {
        asked.push_back(from + " " + state);
        const auto list = json::parse(R"([
            {"text": "One"}, {"text": "Lost", "target": "nowhere"},
            {"text": "Two", "target": "$end", "effects": [{"var": "took", "set": 2}]},
            {"text": "Three"}, {"text": "Four"}, {"text": "Five"}, {"text": "Six"},
            {"text": "Seven"}, {"text": "Eight"}])");
        return read_answers(list, from).value();
    };
    conversation_runner r(*talk, vars, nullptr, nullptr, answers);
    EXPECT_EQ(asked, std::vector<std::string>{"mod.p.things:lamps a"});
    // (The graph's own line, and the script's but the one that leads nowhere.)
    ASSERT_EQ(r.lines().size(), 9u);
    EXPECT_EQ(r.given_text(0), nullptr);
    ASSERT_NE(r.given_text(1), nullptr);
    EXPECT_EQ(*r.given_text(1), "One");
    EXPECT_EQ(*r.given_text(2), "Two");
    ASSERT_TRUE(r.choose(1)); // the line's own target and effects
    EXPECT_EQ(r.current()->id, "b");
    EXPECT_EQ(vars["asked"], 1);
    ASSERT_TRUE(r.choose(0));
    EXPECT_EQ(asked.size(), 2u) << "asked anew as the state is entered again";
    ASSERT_TRUE(r.choose(2)); // its own target, after the line's effects
    EXPECT_TRUE(r.finished());
    EXPECT_EQ(vars["asked"], 2);
    EXPECT_EQ(vars["took"], 2);
    // A line whose conditions do not hold asks no script.
    std::map<std::string, std::int64_t> shut{{"shut", 1}};
    asked.clear();
    conversation_runner other(*talk, shut, nullptr, nullptr, answers);
    EXPECT_TRUE(asked.empty());
    EXPECT_EQ(other.lines().size(), 1u);
}

TEST(dialog_conversation, answers_a_script_gives_wrongly_are_refused) {
    for (const char* bad : {R"({"text": "One"})", R"([{"target": "a"}])", R"([{"text": 4}])",
                            R"(["One"])", R"([{"text": "One", "effects": 3}])"})
        EXPECT_FALSE(read_answers(json::parse(bad), "mod.p.things")) << bad;
    EXPECT_TRUE(read_answers(json::array(), "mod.p.things"));
    // (An empty table of a script's is read as an object: one of effects or actions is none.)
    const auto bare = read_answers(
        json::parse(R"([{"text": "One", "effects": {}, "actions": {}}])"), "mod.p.things");
    ASSERT_TRUE(bare) << bare.error().message;
    EXPECT_TRUE(bare->at(0).choice.effects.empty() && bare->at(0).choice.actions.empty());
    const auto bytes = read_answers(json::array({json{{"text", "\xff"}}}), "mod.p.things");
    ASSERT_FALSE(bytes);
    EXPECT_NE(bytes.error().message.find("UTF-8"), std::string::npos) << bytes.error().message;
    EXPECT_FALSE(talk_of(
        R"({"a": {"node": 0, "list": [{"from": "mod.p.x", "text": 1, "target": "$end"}]}})"));
}

// The Humans' variables are found by their name; here they are numbered as the game numbers them.
const starspeed::games::common::species_vars humans([](std::string_view) { return 20; });

using starspeed::games::hyperspeed::colony_action;

TEST(colony, takes_what_an_installation_lacks_and_gives_it_back) {
    std::map<std::string, std::int64_t> v{{"hs_metal", 1}, {"hs_water", 5}, {"hs_radioactives", 0}};
    ASSERT_TRUE(colony_action("offer:0", v, humans));
    EXPECT_EQ(v["colony.give_resources"], 1);
    EXPECT_EQ(v["colony.give_parts"], 0);
    ASSERT_TRUE(colony_action("resources:0", v, humans));
    EXPECT_EQ(v["hs_metal"], 0); // two were lacking; the ship had one
    EXPECT_EQ(v["hs_water"], 4);
    ASSERT_TRUE(colony_action("figures:0", v, humans));
    EXPECT_EQ(v["colony.figure.0"], 1);
    EXPECT_EQ(v["colony.figure.1"], 0);
    EXPECT_EQ(v["colony.figure.3"], 4);
    EXPECT_EQ(v["species.20.f0d"], 0);
    v["hs_metal"] = 9;
    v["hs_radioactives"] = 9;
    v["hs_spare.4.2"] = 6;
    colony_action("resources:0", v, humans);
    colony_action("parts:0", v, humans);
    EXPECT_EQ(v["hs_metal"], 8);
    EXPECT_EQ(v["hs_spare.4.2"], 2);
    EXPECT_EQ(v["species.20.f0d"], 1);
    colony_action("recover:metal", v, humans);
    EXPECT_EQ(v["hs_metal"], 10);
    EXPECT_EQ(v["species.20.f0d"], 0);
    EXPECT_FALSE(colony_action("offer:7", v, humans));
    EXPECT_FALSE(colony_action("nothing", v, humans));
}

TEST(colony, finished_installations_serve_the_ship_after_the_first_call) {
    std::map<std::string, std::int64_t> first{{"species.20.f0d", 1}};
    colony_action("visit", first, humans);
    EXPECT_EQ(first["species.20.contacts"], 1);
    EXPECT_EQ(first.count("hs_fuel"), 0u);

    std::map<std::string, std::int64_t> later{{"species.20.task_1", 1}, {"species.20.f0d", 1}, {"species.20.f0f", 1},
                                              {"species.20.task_0", 1}, {"time.since_home", 1000}};
    colony_action("visit", later, humans);
    EXPECT_EQ(later["hs_fuel"] + 256 * later["hs_fuel_high"], 500);
    EXPECT_EQ(later["hs_missile_chassis"], 10);
    EXPECT_EQ(later["hs_mining_colonies"], 3);
    EXPECT_EQ(later["hs_spare.1.9"], 15); // one for each fifty days away, fifteen at most
    EXPECT_EQ(later["time.since_home"], 0);
}

TEST(conversation_runner, runs_the_actions_of_the_start_up_rules_that_hold) {
    auto c = parse_conversation(nlohmann::json::parse(R"({"bin": "x.bin",
        "start": [{"state": "a"}],
        "init": [{"when": [{"var": "standing", "op": ">=", "value": 2}], "actions": ["mark"]}],
        "states": {"a": {"node": 0, "choices": [{"target": "$end"}]}}})"));
    ASSERT_TRUE(c) << c.error().message;
    for (const int standing : {1, 2}) {
        std::map<std::string, std::int64_t> vars{{"standing", standing}};
        std::vector<std::string> actions;
        conversation_runner r(*c, vars, [&](const std::string& a, auto&) { actions.push_back(a); });
        EXPECT_EQ(actions.size(), standing >= 2 ? 1u : 0u) << standing;
    }
}

TEST(next_target_system, goes_round_the_cluster_from_the_last_one_named) {
    using starspeed::games::dialog::next_target_system;
    const std::vector<starspeed::games::dialog::seen_system> systems{
        {29, true, 0}, {5, true, 0}, {30, false, 0}, {30, true, 0}};
    EXPECT_EQ(next_target_system(systems, 0, {29, 30}), 3); // (the third is taken)
    EXPECT_EQ(next_target_system(systems, 3, {29, 30}), 0);
    EXPECT_EQ(next_target_system(systems, -56, {29, 30}), 0);
    EXPECT_EQ(next_target_system(systems, 0, {29}), 0);     // round to itself
    EXPECT_EQ(next_target_system(systems, 0, {7}), -1);
    EXPECT_EQ(next_target_system({}, 0, {29}), -1);
}

// ------------------------------------------------------------------------------ text variables

namespace {

const char* kTextConversation = R"({
  "bin": "x.bin",
  "start": [
    { "when": [ { "var": "story.rival", "op": "==", "value": "Corvane" } ], "state": "known" },
    { "state": "ask" } ],
  "states": {
    "ask": { "node": 0,
             "list": [ { "text": 0, "target": "known",
                         "effects": [ { "var": "story.rival", "set": "Corvane" },
                                      { "var": "story.echo", "copy": "story.rival" },
                                      { "var": "story.count", "copy": "story.n" } ] },
                       { "text": 1, "target": "$end",
                         "when": [ { "var": "story.rival", "op": "!=", "value": "" } ] } ] },
    "known": { "node": 1, "continue": "$end",
               "on_enter": [ { "var": "story.met_rival", "set": 1 } ] } } })";

} // namespace

TEST(conversation_text, compares_and_sets_a_variables_text) {
    const auto c = parse_conversation(json::parse(kTextConversation));
    ASSERT_TRUE(c) << c.error().message;
    std::map<std::string, std::int64_t> vars{{"story.n", 7}};
    starspeed::games::text_map texts;
    {
        conversation_runner talk(c.value(), vars, nullptr, &texts);
        ASSERT_EQ(talk.current()->id, "ask");
        // (No text: the line that needs one is not shown, the empty text being what it has.)
        EXPECT_EQ(talk.lines(), std::vector<std::size_t>{0});
        ASSERT_TRUE(talk.choose(0));
        EXPECT_EQ(talk.current()->id, "known");
    }
    EXPECT_EQ(texts.at("story.rival"), "Corvane");
    EXPECT_EQ(texts.at("story.echo"), "Corvane"); // (a text copied is a text)
    EXPECT_EQ(vars.at("story.count"), 7);         // (a number copied is a number)
    EXPECT_FALSE(texts.contains("story.count"));
    EXPECT_FALSE(vars.contains("story.rival"));
    // Met again, the text decides the first state.
    conversation_runner again(c.value(), vars, nullptr, &texts);
    EXPECT_EQ(again.current()->id, "known");
    // A number set on the name takes its text away; the text tests then see the empty text.
    vars["story.rival"] = 3;
    conversation_runner numbered(c.value(), vars, nullptr, &texts);
    EXPECT_EQ(numbered.current()->id, "ask");
}

TEST(conversation_text, numbers_set_over_a_text_take_it_away_and_a_text_takes_the_number) {
    std::map<std::string, std::int64_t> vars{{"x", 4}};
    starspeed::games::text_map texts;
    effect words{"x", effect::kind::set_text, 0, {}, 0, "hello"};
    apply(words, vars, &texts);
    EXPECT_FALSE(vars.contains("x"));
    EXPECT_EQ(texts.at("x"), "hello");
    condition same{"x", condition::op::eq, 0, {}, -1, true, "hello"};
    condition other{"x", condition::op::ne, 0, {}, -1, true, "hello"};
    EXPECT_TRUE(holds(same, vars, &texts));
    EXPECT_FALSE(holds(other, vars, &texts));
    // (A number test of a text variable reads 0, as of a variable nobody set.)
    EXPECT_TRUE(holds({"x", condition::op::eq, 0, {}}, vars, &texts));
    apply({"x", effect::kind::add, 2, ""}, vars, &texts);
    EXPECT_EQ(vars.at("x"), 2);
    EXPECT_FALSE(texts.contains("x"));
    EXPECT_FALSE(holds(same, vars, &texts));
    // Without the texts (a caller that keeps none), a text test sees the empty text and an effect
    // of text does nothing.
    condition empty{"x", condition::op::eq, 0, {}, -1, true, ""};
    EXPECT_TRUE(holds(empty, vars));
    apply(words, vars);
    EXPECT_EQ(vars.at("x"), 2);
}

TEST(conversation_text, refuses_text_compared_by_order_masked_or_past_its_ceiling) {
    const auto refused = [](const std::string& condition_or_effect, bool effect) {
        const std::string text = R"({"bin":"x","start":[{"state":"a"}],"states":{"a":{"node":0,)" +
                                 (effect ? R"("on_enter":[)" + condition_or_effect + "]"
                                         : R"("switch":[{"when":[)" + condition_or_effect +
                                               R"(],"target":"$end"}],"node":-1)") +
                                 "}}}";
        const auto parsed = parse_conversation(json::parse(text));
        return parsed ? std::string() : parsed.error().message;
    };
    for (const char* op : {"<", "<=", ">", ">="}) {
        const auto why =
            refused(std::string(R"({"var":"v","op":")") + op + R"(","value":"a"})", false);
        EXPECT_NE(why.find("a text is compared only with == or !="), std::string::npos) << why;
    }
    EXPECT_NE(refused(R"({"var":"v","op":"==","value":"a","mask":1})", false)
                  .find("a mask is for a number"),
              std::string::npos);
    EXPECT_EQ(refused(R"({"var":"v","op":"!=","value":"a"})", false), "");
    const std::string long_text(4001, 'a');
    EXPECT_NE(refused(R"({"var":"v","set":")" + long_text + R"("})", true)
                  .find("at most 4000 letters and 16000 bytes"),
              std::string::npos);
    EXPECT_NE(refused(R"({"var":"v","op":"==","value":")" + long_text + R"("})", false)
                  .find("at most 4000 letters"),
              std::string::npos);
    EXPECT_EQ(refused(R"({"var":"v","set":")" + std::string(4000, 'a') + R"("})", true), "");
}

TEST(conversation_text, says_which_variables_it_uses_as_text_and_which_as_numbers) {
    const auto c = parse_conversation(json::parse(kTextConversation));
    ASSERT_TRUE(c) << c.error().message;
    std::vector<std::string> said;
    for (const auto& use : variable_uses(c.value()))
        said.push_back(use.variable +
                       (use.kind == variable_use::as::text     ? " text"
                        : use.kind == variable_use::as::number ? " number"
                                                               : " as " + use.other) +
                       " (" + use.where + ")");
    EXPECT_EQ(said, (std::vector<std::string>{
                        "story.rival text (a start rule)",
                        "story.rival text (state 'ask')",
                        "story.echo as story.rival (state 'ask')",
                        "story.count as story.n (state 'ask')",
                        "story.rival text (state 'ask')",
                        "story.met_rival number (state 'known')",
                    }));
}

TEST(conversation_text, refuses_a_text_for_a_variable_the_program_keeps_or_beside_other) {
    const auto why = [](const std::string& state) {
        const auto parsed = parse_conversation(
            json::parse(R"({"bin":"x","start":[{"state":"a"}],"states":{"a":)" + state + "}}"));
        return parsed ? std::string() : parsed.error().message;
    };
    for (const char* kept : {"species.2.met", "system.3.visited", "score.total", "chart.selected",
                             "status.congratulated", "room.wheel.pulls", "hostile"})
        EXPECT_NE(why(std::string(R"({"node":0,"on_enter":[{"var":")") + kept + R"(","set":"x"}]})")
                      .find("is a variable the program keeps as a whole number"),
                  std::string::npos)
            << kept;
    EXPECT_NE(
        why(R"({"switch":[{"when":[{"var":"a","op":"==","other":"b","value":"x"}],"target":"$end"}]})")
            .find("compared with 'other' and with a text 'value'"),
        std::string::npos);
}

TEST(conversation_text, a_computed_variable_and_a_number_written_beside_a_text_leave_no_text) {
    const auto c = parse_conversation(json::parse(R"({"bin":"x",
      "derived": {"story.sum": {"of": "story.n", "add": 1}},
      "start": [{"state": "a"}],
      "states": {"a": {"node": 0, "list": [{"text": 0, "target": "a"}]}}})"));
    ASSERT_TRUE(c) << c.error().message;
    std::map<std::string, std::int64_t> vars{{"story.n", 2}, {"story.raw", 5}};
    starspeed::games::text_map texts{{"story.sum", "words"}, {"story.raw", "hidden"}};
    conversation_runner talk(c.value(), vars, nullptr, &texts);
    EXPECT_EQ(vars.at("story.sum"), 3);
    EXPECT_FALSE(texts.contains("story.sum"));
    EXPECT_FALSE(texts.contains("story.raw")); // (hidden by its number: dropped as the talk opens)
    vars["story.raw"] = 6;
    texts["story.raw"] = "hidden again";
    ASSERT_TRUE(talk.choose(0));
    EXPECT_FALSE(texts.contains("story.raw"));
}
