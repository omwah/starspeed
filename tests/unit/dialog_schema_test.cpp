// The schemas of a game's conversations (docs/modding/schemas/dialog.schema.json for a graph, conversations.schema.json
// for the index) against the files the game reads: every graph and index the repository ships is valid, the one fixture
// that gives every key is valid and read by the game's reader, the schema names exactly the keys that fixture uses, and
// the page that documents the graph names each of them.
#include "games/common/dialog/dialog.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;
using starspeed::games::dialog::parse_conversation;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

json read_json(const fs::path& file) {
    auto in = json::parse(text_of(file), nullptr, false);
    EXPECT_FALSE(in.is_discarded()) << file;
    return in;
}

/// A checker for the part of JSON Schema these schemas use: `$ref` to `#/$defs/<name>`, `type`, `enum`, `required`,
/// `properties`, `patternProperties`, `additionalProperties`, `items`, `minItems`, `maxItems`, `minProperties`,
/// `minimum`, `minLength` and `anyOf`. It also notes, for each key of an object it meets, the place in the schema that
/// names it, so a test can say which keys of a schema nothing uses.
class checker {
public:
    explicit checker(const json& schema) : root_(schema) {}

    /// The problems of `value` against the schema, each as `where: what`.
    std::vector<std::string> check(const json& value) {
        problems_.clear();
        visit(value, root_, "#", "");
        return problems_;
    }

    /// The places in the schema that named a key of a value checked so far.
    const std::set<std::string>& used() const { return used_; }

    /// Every place in the schema that names a key (a property), whether anything uses it or not.
    std::set<std::string> named() const {
        std::set<std::string> out;
        collect(root_, "#", out);
        if (root_.contains("$defs"))
            for (const auto& [name, def] : root_.at("$defs").items())
                collect(def, "#/$defs/" + name, out);
        return out;
    }

private:
    const json& root_;
    std::vector<std::string> problems_;
    std::set<std::string> used_;

    void fail(const std::string& where, const std::string& what) { problems_.push_back(where + ": " + what); }

    static void collect(const json& node, const std::string& at, std::set<std::string>& out) {
        if (!node.is_object())
            return;
        if (node.contains("properties"))
            for (const auto& [key, inner] : node.at("properties").items()) {
                out.insert(at + "/properties/" + key);
                collect(inner, at + "/properties/" + key, out);
            }
        if (node.contains("items"))
            collect(node.at("items"), at + "/items", out);
        if (node.contains("additionalProperties") && node.at("additionalProperties").is_object())
            collect(node.at("additionalProperties"), at + "/additionalProperties", out);
    }

    static bool is_type(const json& value, const std::string& type) {
        if (type == "string")
            return value.is_string();
        if (type == "integer")
            return value.is_number_integer();
        if (type == "boolean")
            return value.is_boolean();
        if (type == "array")
            return value.is_array();
        if (type == "object")
            return value.is_object();
        return false;
    }

    void visit(const json& value, const json& schema, const std::string& at, const std::string& where) {
        if (schema.contains("$ref")) {
            const auto ref = schema.at("$ref").get<std::string>();
            ASSERT_EQ(ref.rfind("#/$defs/", 0), 0u) << ref;
            visit(value, root_.at("$defs").at(ref.substr(8)), ref, where);
            return;
        }
        if (schema.contains("type") && !is_type(value, schema.at("type").get<std::string>())) {
            fail(where, "is not " + schema.at("type").get<std::string>());
            return;
        }
        if (schema.contains("enum") &&
            std::find(schema.at("enum").begin(), schema.at("enum").end(), value) == schema.at("enum").end())
            fail(where, "is not one of " + schema.at("enum").dump());
        if (schema.contains("minimum") && value.is_number() && value.get<double>() < schema.at("minimum").get<double>())
            fail(where, "is below " + schema.at("minimum").dump());
        if (schema.contains("minLength") && value.is_string() && value.get<std::string>().size() < schema.at("minLength").get<std::size_t>())
            fail(where, "is too short");
        if (schema.contains("anyOf")) {
            bool any = false;
            for (const auto& option : schema.at("anyOf"))
                if (option.contains("required")) {
                    bool all = value.is_object();
                    for (const auto& key : option.at("required"))
                        all = all && value.contains(key.get<std::string>());
                    any = any || all;
                }
            if (!any)
                fail(where, "has none of the keys " + schema.at("anyOf").dump());
        }
        if (value.is_array()) {
            if (schema.contains("minItems") && value.size() < schema.at("minItems").get<std::size_t>())
                fail(where, "has too few items");
            if (schema.contains("maxItems") && value.size() > schema.at("maxItems").get<std::size_t>())
                fail(where, "has too many items");
            if (schema.contains("items"))
                for (std::size_t i = 0; i < value.size(); ++i)
                    visit(value[i], schema.at("items"), at + "/items", where + "[" + std::to_string(i) + "]");
        }
        if (value.is_object()) {
            if (schema.contains("minProperties") && value.size() < schema.at("minProperties").get<std::size_t>())
                fail(where, "has too few keys");
            if (schema.contains("required"))
                for (const auto& key : schema.at("required"))
                    if (!value.contains(key.get<std::string>()))
                        fail(where, "needs '" + key.get<std::string>() + "'");
            for (const auto& [key, inner] : value.items()) {
                const std::string here = where + "." + key;
                if (schema.contains("properties") && schema.at("properties").contains(key)) {
                    used_.insert(at + "/properties/" + key);
                    visit(inner, schema.at("properties").at(key), at + "/properties/" + key, here);
                    continue;
                }
                bool by_pattern = false;
                if (schema.contains("patternProperties"))
                    for (const auto& [pattern, rule] : schema.at("patternProperties").items())
                        if (std::regex_search(key, std::regex(pattern))) {
                            by_pattern = true;
                            visit(inner, rule, at + "/patternProperties", here);
                        }
                if (by_pattern)
                    continue;
                const auto extra = schema.find("additionalProperties");
                if (extra != schema.end() && extra->is_object())
                    visit(inner, *extra, at + "/additionalProperties", here);
                else if (extra != schema.end() && extra->is_boolean() && !extra->get<bool>())
                    fail(here, "is not a key the schema knows");
            }
        }
    }
};

/// Every JSON file in `dialog/` of the games and the example packs.
std::vector<fs::path> shipped_dialog_files() {
    std::vector<fs::path> out;
    for (const char* top : {"games", "packs/examples"})
        for (const auto& game : fs::directory_iterator(source / top))
            if (fs::is_directory(game.path() / "dialog"))
                for (const auto& file : fs::directory_iterator(game.path() / "dialog"))
                    if (file.path().extension() == ".json")
                        out.push_back(file.path());
    std::ranges::sort(out);
    return out;
}

std::string joined(const std::vector<std::string>& problems) {
    std::string out;
    for (const auto& p : problems)
        out += p + "\n";
    return out;
}

const fs::path graph_schema = source / "docs/modding/schemas/dialog.schema.json";
const fs::path index_schema = source / "docs/modding/schemas/conversations.schema.json";
const fs::path fixture = source / "tests/fixtures/dialog/every_key.json";

} // namespace

TEST(dialog_schema, every_graph_and_index_the_repository_ships_is_valid) {
    const auto graph = read_json(graph_schema);
    const auto index = read_json(index_schema);
    checker graphs(graph), indexes(index);
    int graph_count = 0, index_count = 0;
    for (const auto& file : shipped_dialog_files()) {
        const auto in = read_json(file);
        const auto name = fs::relative(file, source).generic_string();
        if (in.is_array()) {
            ++index_count;
            EXPECT_EQ(joined(indexes.check(in)), "") << name;
        } else if (in.is_object() && in.contains("states")) {
            ++graph_count;
            EXPECT_EQ(joined(graphs.check(in)), "") << name;
            EXPECT_TRUE(parse_conversation(in)) << name;
        }
    }
    // (The originals' conversations, the example packs' and The Long Ebb's.)
    EXPECT_GT(graph_count, 70);
    EXPECT_GE(index_count, 5);
}

TEST(dialog_schema, the_fixture_that_gives_every_key_is_valid_and_read_by_the_game) {
    const auto graph = read_json(graph_schema);
    const auto in = read_json(fixture);
    checker graphs(graph);
    EXPECT_EQ(joined(graphs.check(in)), "");
    const auto parsed = parse_conversation(in);
    ASSERT_TRUE(parsed) << parsed.error().message;
    EXPECT_EQ(parsed->bin, "words/everything.json");
    EXPECT_EQ(parsed->states.size(), 4u);
    EXPECT_EQ(parsed->derived.size(), 2u);
    EXPECT_EQ(parsed->insert_species.size(), 1u);
}

TEST(dialog_schema, the_schemas_name_exactly_the_keys_the_fixture_and_the_shipped_files_use) {
    const auto graph = read_json(graph_schema);
    checker graphs(graph);
    // The fixture alone uses every key the schema names...
    graphs.check(read_json(fixture));
    for (const auto& place : graphs.named())
        EXPECT_TRUE(graphs.used().contains(place)) << "the fixture does not use " << place;
    // ...and each of those is a key the game's reader reads, as the shipped files show: none the schema names is one the
    // reader never reads, because the reader's keys that the shipped files use are all in the schema.
    checker shipped(graph);
    for (const auto& file : shipped_dialog_files()) {
        const auto in = read_json(file);
        if (in.is_object() && in.contains("states")) {
            EXPECT_EQ(joined(shipped.check(in)), "") << file;
        }
    }
    const auto index = read_json(index_schema);
    checker indexes(index);
    for (const auto& file : shipped_dialog_files())
        if (const auto in = read_json(file); in.is_array())
            indexes.check(in);
    for (const auto& place : indexes.named())
        EXPECT_TRUE(indexes.used().contains(place)) << "no shipped index uses " << place;
}

TEST(dialog_schema, a_misspelt_key_or_a_wrong_value_is_refused) {
    const auto graph = read_json(graph_schema);
    const auto good = read_json(fixture);
    checker graphs(graph);
    const auto problem = [&](auto edit) {
        auto in = good;
        edit(in);
        return joined(graphs.check(in));
    };
    EXPECT_NE(problem([](json& in) { in["states"]["menu"]["choice"] = json::array(); }).find(".states.menu.choice: is not a key"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in["states"]["first"]["continues"] = "menu"; }).find("continues"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in["start"][0]["when"][0]["op"] = "="; }).find("is not one of"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in["start"][0]["when"][0].erase("value"); }).find("has none of the keys"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in["states"]["first"]["on_enter"][0] = json{{"var", "a"}}; }).find("has none of the keys"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in["states"]["first"]["on_enter"][0]["set"] = "1"; }).find("is not integer"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in["states"]["menu"]["list"][0].erase("text"); }).find("needs 'text'"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in.erase("start"); }).find("needs 'start'"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in["states"]["route"]["switch"][1]["target"] = ""; }).find("is too short"), std::string::npos);
    EXPECT_NE(problem([](json& in) { in["states"]["first"]["on_enter"][3]["clamp"] = json::array({1}); }).find("too few items"), std::string::npos);
    // (And a comment is allowed where the schema says so, but only at the top.)
    EXPECT_EQ(problem([](json& in) { in["_note"] = "hello"; }), "");
    EXPECT_NE(problem([](json& in) { in["states"]["first"]["_note"] = "hello"; }), "");
    // (The index.)
    const auto index = read_json(index_schema);
    checker indexes(index);
    EXPECT_EQ(joined(indexes.check(json::parse(R"([{"cluster": 1, "species": 2, "graph": "a", "bin": "words/a.json", "pan": "a"}])"))), "");
    EXPECT_NE(joined(indexes.check(json::parse(R"([{"species": 2, "graph": "a", "bin": "b", "scene": "a"}])"))).find("scene"), std::string::npos);
    EXPECT_NE(joined(indexes.check(json::parse(R"([{"species": 2, "bin": "b"}])"))).find("needs 'graph'"), std::string::npos);
}

TEST(dialog_schema, the_page_names_every_key_of_a_graph_a_state_a_condition_an_effect_and_the_index) {
    const std::string page = text_of(source / "docs/modding/experimental/dialogue-graph.md");
    const auto graph = read_json(graph_schema);
    const auto index = read_json(index_schema);
    std::set<std::string> keys;
    const auto add_all = [&](const json& node) {
        for (const auto& [key, inner] : node.at("properties").items())
            keys.insert(key);
    };
    add_all(graph);
    for (const char* def : {"state", "condition", "effect", "line", "choice", "rule"})
        add_all(graph.at("$defs").at(def));
    add_all(index.at("items"));
    EXPECT_GT(keys.size(), 30u);
    for (const auto& key : keys)
        EXPECT_NE(page.find("`" + key + "`"), std::string::npos) << "the page does not name `" << key << "`";
    // The operators, and each of the variables the program sets.
    for (const auto& op : graph.at("$defs").at("condition").at("properties").at("op").at("enum"))
        EXPECT_NE(page.find("`" + op.get<std::string>() + "`"), std::string::npos) << op;
    for (const char* variable : {"trade.deals", "talk.on_journey", "panels_broken", "species.<N>.<field>"})
        EXPECT_NE(page.find(std::string("`") + variable + "`"), std::string::npos) << variable;
}

TEST(dialog_schema, the_pages_links_resolve_and_the_readmes_point_at_it) {
    const auto page_path = source / "docs/modding/experimental/dialogue-graph.md";
    const std::string page = text_of(page_path);
    int found = 0;
    for (std::size_t at = page.find("]("); at != std::string::npos; at = page.find("](", at + 2)) {
        std::string target = page.substr(at + 2, page.find(')', at) - at - 2);
        if (target.rfind("http", 0) == 0)
            continue;
        if (const auto hash = target.find('#'); hash != std::string::npos)
            target.erase(hash);
        if (target.empty())
            continue;
        ++found;
        EXPECT_TRUE(fs::exists(page_path.parent_path() / target)) << target;
    }
    EXPECT_GT(found, 5);
    for (const char* readme : {"docs/modding/README.md", "docs/modding/experimental/packs.md"})
        EXPECT_NE(text_of(source / readme).find("dialogue-graph.md"), std::string::npos) << readme;
}
