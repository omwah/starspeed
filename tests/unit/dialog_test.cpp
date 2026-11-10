#include <gtest/gtest.h>

#include "games/common/dialog/dialog.h"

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

}  // namespace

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
    EXPECT_EQ(ids, (std::vector<std::string>{"c.extort", "c.leave", "c.peace", "t.extort", "t.greeting", "t.peace"}));
}

TEST(dialog_graph, rejects_broken_graphs) {
    EXPECT_FALSE(parse_graph(json::object()));
    EXPECT_FALSE(parse_graph(json::parse(R"({"start":"a","nodes":{}})")));                                // missing start node
    EXPECT_FALSE(parse_graph(json::parse(R"({"nodes":{"a":{"text":"x"}}})")));                           // no start
    EXPECT_FALSE(parse_graph(json::parse(R"({"start":"a","nodes":{"a":{}}})")));                         // no text
    EXPECT_FALSE(parse_graph(json::parse(R"({"start":"a","nodes":{"a":{"text":"x","next":"zz"}}})")));  // dangling next
    EXPECT_FALSE(parse_graph(json::parse(R"({"start":"a","nodes":{"a":{"text":"x","choices":[{"text":"y","target":"zz"}]}}})")));
    EXPECT_FALSE(parse_graph(json::parse(R"({"start":"a","nodes":{"a":{"text":"x","choices":[{"text":"y","when":[{"var":"v","op":"~","value":1}]}]}}})")));
    EXPECT_FALSE(parse_graph(json::parse(R"({"start":"a","nodes":{"a":{"text":"x","on_enter":[{"var":"v"}]}}})")));
}

TEST(dialog_runner, walks_the_graph_and_changes_variables) {
    const auto g = load();
    std::map<std::string, std::int64_t> vars;
    runner r(g, vars);
    ASSERT_FALSE(r.finished());
    EXPECT_EQ(r.current()->id, "greeting");
    EXPECT_EQ(vars["met"], 1);                                    // on_enter ran
    EXPECT_EQ(r.offered(), (std::vector<std::size_t>{0, 2}));     // "extort" needs standing >= 3

    ASSERT_TRUE(r.choose(0));                                      // peace: standing += 2
    EXPECT_EQ(vars["standing"], 2);
    EXPECT_EQ(r.current()->id, "peace");
    EXPECT_TRUE(r.offered().empty());
    r.advance();                                                   // continues to the greeting
    EXPECT_EQ(r.current()->id, "greeting");
    EXPECT_EQ(r.offered(), (std::vector<std::size_t>{0, 2}));
    ASSERT_TRUE(r.choose(0));
    r.advance();
    EXPECT_EQ(vars["standing"], 4);
    EXPECT_EQ(r.offered(), (std::vector<std::size_t>{0, 1, 2}));  // now extort is offered
    ASSERT_TRUE(r.choose(1));
    EXPECT_EQ(r.current()->id, "extort");
    r.advance();
    EXPECT_TRUE(r.finished());                                     // a node with no next ends it
}

TEST(dialog_runner, a_choice_with_no_target_ends_the_conversation) {
    const auto g = load();
    std::map<std::string, std::int64_t> vars;
    runner r(g, vars);
    ASSERT_TRUE(r.choose(1));                                      // offered #1 is "leave" (index 2)
    EXPECT_TRUE(r.finished());
    EXPECT_EQ(r.current(), nullptr);
    EXPECT_FALSE(r.choose(0));
    r.advance();                                                   // harmless
}

TEST(dialog_runner, rejects_choices_out_of_range) {
    const auto g = load();
    std::map<std::string, std::int64_t> vars;
    runner r(g, vars);
    EXPECT_FALSE(r.choose(2));                                     // only two are offered
    EXPECT_EQ(r.current()->id, "greeting");
}

TEST(dialog_conditions, compare_with_missing_variables_as_zero) {
    std::map<std::string, std::int64_t> v{{"a", 5}};
    EXPECT_TRUE(holds({"a", condition::op::eq, 5}, v));
    EXPECT_TRUE(holds({"a", condition::op::ne, 4}, v));
    EXPECT_TRUE(holds({"a", condition::op::gt, 4}, v));
    EXPECT_TRUE(holds({"a", condition::op::le, 5}, v));
    EXPECT_FALSE(holds({"a", condition::op::lt, 5}, v));
    EXPECT_TRUE(holds({"missing", condition::op::eq, 0}, v));
    EXPECT_TRUE(holds({"missing", condition::op::lt, 1}, v));
    apply({"n", effect::kind::add, 3}, v);
    apply({"n", effect::kind::add, -1}, v);
    apply({"a", effect::kind::set, 9}, v);
    EXPECT_EQ(v["n"], 2);
    EXPECT_EQ(v["a"], 9);
}
