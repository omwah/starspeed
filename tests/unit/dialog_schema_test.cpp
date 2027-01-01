// The schemas of a game's conversations (docs/modding/schemas/dialog.schema.json for a graph, conversations.schema.json
// for the index) against the files the game reads: every graph and index the repository ships is valid, the one fixture
// that gives every key is valid and read by the game's reader, the schema names exactly the keys that fixture uses, and
// the page that documents the graph names each of them.
#include "games/common/dialog/dialog.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <regex>
#include <set>
#include <string>
#include <utility>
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

/// A checker for the part of JSON Schema these schemas use: `$ref` to `#/$defs/<name>` (of this file or another),
/// `type`, `const`, `enum`, `oneOf`, `anyOf`, `minimum`, `maximum`, `minLength`, `maxLength` (in code points),
/// `pattern`, `required`, `properties`, `patternProperties`, `additionalProperties`, `propertyNames`, `minProperties`,
/// `maxProperties`, `prefixItems`, `items`, `minItems`, `maxItems` and `uniqueItems`. A keyword it does not judge
/// (`allOf`, `not`, `if`, `exclusiveMinimum`...) is reported as a problem, not passed over. It also notes, for each key of an object it meets, the place in the schema that
/// names it, so a test can say which keys of a schema nothing uses.
class checker {
public:
    /// `dir`: the folder a `$ref` to another file (`sequence.schema.json#/$defs/space`) is read from.
    explicit checker(const json& schema, fs::path dir = {}) : root_(schema), dir_(std::move(dir)) {}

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
    fs::path dir_;
    std::map<std::string, json> others_;
    const json* in_ = nullptr; // (the file the `$ref`s being followed are in; null: the schema's own)
    std::vector<std::string> problems_;
    std::set<std::string> used_;

    void fail(const std::string& where, const std::string& what) { problems_.push_back(where + ": " + what); }

    /// Whether `value` passes `schema` alone, leaving what is noted as it was (for `oneOf`).
    bool passes(const json& value, const json& schema, const std::string& at, const std::string& where) {
        auto problems = std::move(problems_);
        auto used = used_;
        problems_.clear();
        visit(value, schema, at, where);
        const bool ok = problems_.empty();
        problems_ = std::move(problems);
        used_ = std::move(used);
        return ok;
    }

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
        if (type == "integer") // (2.0 is an integer, as JSON Schema counts them)
            return value.is_number_integer() ||
                   (value.is_number_float() && value.get<double>() == static_cast<double>(static_cast<long long>(value.get<double>())));
        if (type == "number")
            return value.is_number();
        if (type == "boolean")
            return value.is_boolean();
        if (type == "array")
            return value.is_array();
        if (type == "object")
            return value.is_object();
        return false;
    }

    void visit(const json& value, const json& schema, const std::string& at, const std::string& where) {
        static const std::set<std::string> judged{
            "$ref", "type", "const", "enum", "oneOf", "anyOf", "minimum", "maximum", "minLength", "maxLength",
            "pattern", "required", "properties", "patternProperties", "additionalProperties", "propertyNames",
            "minProperties", "maxProperties", "prefixItems", "items", "minItems", "maxItems", "uniqueItems",
            // (annotations, which judge nothing)
            "$schema", "$id", "$defs", "$comment", "title", "description", "default", "examples"};
        if (schema.is_object())
            for (const auto& [keyword, rule] : schema.items())
                if (!judged.contains(keyword))
                    fail(where, "its schema (" + at + ") says '" + keyword + "', which this checker does not judge");
        if (schema.contains("$ref")) {
            const auto ref = schema.at("$ref").get<std::string>();
            const auto hash = ref.find('#');
            ASSERT_NE(hash, std::string::npos) << ref;
            ASSERT_EQ(ref.compare(hash, 8, "#/$defs/"), 0) << ref;
            const json* file = in_ ? in_ : &root_;
            if (hash > 0) {
                const auto name = ref.substr(0, hash);
                ASSERT_FALSE(dir_.empty()) << ref;
                if (!others_.contains(name))
                    others_[name] = read_json(dir_ / name);
                file = &others_.at(name);
            }
            const json* before = std::exchange(in_, file);
            visit(value, file->at("$defs").at(ref.substr(hash + 8)), ref, where);
            in_ = before;
            return;
        }
        if (schema.contains("type")) {
            const auto& type = schema.at("type");
            bool any = false;
            for (const auto& one : type.is_array() ? type : json::array({type}))
                any = any || is_type(value, one.get<std::string>());
            if (!any) {
                fail(where, "is not " + (type.is_string() ? type.get<std::string>() : type.dump()));
                return;
            }
        }
        if (schema.contains("const") && value != schema.at("const"))
            fail(where, "is not " + schema.at("const").dump());
        if (schema.contains("oneOf")) {
            int passed = 0;
            for (const auto& option : schema.at("oneOf"))
                if (passes(value, option, at + "/oneOf", where))
                    ++passed;
            if (passed != 1)
                fail(where, "passes " + std::to_string(passed) + " of its oneOf, not one");
        }
        if (schema.contains("maximum") && value.is_number() && value.get<double>() > schema.at("maximum").get<double>())
            fail(where, "is above " + schema.at("maximum").dump());
        if (value.is_string()) {
            const auto& text = value.get_ref<const std::string&>();
            const auto letters = static_cast<std::size_t>(
                std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
            if (schema.contains("maxLength") && letters > schema.at("maxLength").get<std::size_t>())
                fail(where, "is too long");
            if (schema.contains("minLength") && letters < schema.at("minLength").get<std::size_t>())
                fail(where, "is too short");
            if (schema.contains("pattern") && !std::regex_search(text, std::regex(schema.at("pattern").get<std::string>())))
                fail(where, "does not match " + schema.at("pattern").dump());
        }
        if (schema.contains("enum") &&
            std::find(schema.at("enum").begin(), schema.at("enum").end(), value) == schema.at("enum").end())
            fail(where, "is not one of " + schema.at("enum").dump());
        if (schema.contains("minimum") && value.is_number() && value.get<double>() < schema.at("minimum").get<double>())
            fail(where, "is below " + schema.at("minimum").dump());
        if (schema.contains("anyOf")) {
            bool any = false;
            for (const auto& option : schema.at("anyOf"))
                any = any || passes(value, option, at + "/anyOf", where);
            if (!any)
                fail(where, "has none of the keys or shapes of its anyOf " + schema.at("anyOf").dump());
        }
        if (value.is_array()) {
            if (schema.contains("minItems") && value.size() < schema.at("minItems").get<std::size_t>())
                fail(where, "has too few items");
            if (schema.contains("maxItems") && value.size() > schema.at("maxItems").get<std::size_t>())
                fail(where, "has too many items");
            std::size_t first = 0;
            if (schema.contains("prefixItems"))
                for (; first < value.size() && first < schema.at("prefixItems").size(); ++first)
                    visit(value[first], schema.at("prefixItems")[first], at + "/prefixItems",
                          where + "[" + std::to_string(first) + "]");
            if (schema.contains("items") && schema.at("items").is_boolean() && !schema.at("items").get<bool>() &&
                first < value.size())
                fail(where, "has more items than its prefixItems");
            else if (schema.contains("items"))
                for (std::size_t i = first; i < value.size(); ++i)
                    visit(value[i], schema.at("items"), at + "/items", where + "[" + std::to_string(i) + "]");
            if (schema.value("uniqueItems", false))
                for (std::size_t i = 0; i < value.size(); ++i)
                    for (std::size_t j = i + 1; j < value.size(); ++j)
                        if (value[i] == value[j])
                            fail(where, "has an item twice");
        }
        if (value.is_object()) {
            if (schema.contains("minProperties") && value.size() < schema.at("minProperties").get<std::size_t>())
                fail(where, "has too few keys");
            if (schema.contains("maxProperties") && value.size() > schema.at("maxProperties").get<std::size_t>())
                fail(where, "has too many keys");
            if (schema.contains("propertyNames"))
                for (const auto& [key, inner] : value.items())
                    visit(json(key), schema.at("propertyNames"), at + "/propertyNames", where + " (the key '" + key + "')");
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
    // (A conversation of a name, which no shipped game has.)
    const auto named = json::parse(
        R"([{"name": "ferrykeeper", "graph": "ferrykeeper", "bin": "words/ferrykeeper.json"}])");
    EXPECT_EQ(joined(indexes.check(named)), "");
    EXPECT_NE(joined(indexes.check(json::parse(R"([{"graph": "a", "bin": "words/a.json"}])"))), "");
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
    // (A set is a whole number or a text: "1" is the text 1; a fraction is refused, and so is a
    // text too long. A condition's value likewise.)
    const auto set_to = [&](const json& value) {
        return problem([&](json& in) { in["states"]["first"]["on_enter"][0]["set"] = value; });
    };
    const auto compared_with = [&](const json& value) {
        return problem([&](json& in) { in["start"][0]["when"][0]["value"] = value; });
    };
    const std::string none = "has none of the keys or shapes";
    EXPECT_EQ(set_to("1"), "");
    EXPECT_NE(set_to(1.5).find(none), std::string::npos);
    EXPECT_NE(set_to(std::string(4001, 'a')).find(none), std::string::npos);
    EXPECT_EQ(compared_with("Corvane"), "");
    EXPECT_NE(compared_with(true).find(none), std::string::npos);
    EXPECT_NE(problem([](json& in) {
                  in["states"]["menu"]["list"][0].erase("text");
              }).find("of its oneOf, not one"),
              std::string::npos);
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

// The schemas of the sprite and room layer and of the game's places to save against the example packs' files of
// those kinds (their rooms' set files, sprites, sprite speakers, rules/saving.json and the window pages' layout),
// with the keywords those schemas use besides (oneOf, const, pattern, prefixItems, propertyNames and the upper
// bounds): each file is what its schema says, and each schema is a file some example gives.
TEST(dialog_schema, the_example_packs_rooms_sprites_speakers_and_saving_are_as_their_schemas_say) {
    const auto schema_dir = source / "docs/modding/schemas";
    struct kind {
        const char* schema;
        std::function<bool(const fs::path&, const json&)> takes;
        int checked = 0;
    };
    const auto in = [](const char* folder) {
        return [folder](const fs::path& rel, const json&) {
            return rel.parent_path() == folder && rel.extension() == ".json";
        };
    };
    std::vector<kind> kinds{
        {"room.schema.json", in("rooms")},
        {"sprite.schema.json", in("sprites")},
        {"sprite_speaker.schema.json",
         [](const fs::path& rel, const json& doc) {
             return rel.parent_path() == "scenes/2d" && doc.is_object() && doc.value("kind", "") == "sprite";
         }},
        {"terrain_scene.schema.json",
         [](const fs::path& rel, const json& doc) {
             return rel.parent_path() == "scenes/2d" && doc.is_object() &&
                    doc.value("kind", "") == "terrain";
         }},
        {"saving.schema.json",
         [](const fs::path& rel, const json&) { return rel == "rules/saving.json"; }},
        {"new_game.schema.json",
         [](const fs::path& rel, const json&) { return rel == "rules/new_game.json"; }},
        {"star_map.schema.json",
         [](const fs::path& rel, const json&) { return rel == "content/star_map.json"; }},
        {"window_pages.schema.json",
         [](const fs::path& rel, const json&) { return rel == "layouts/window_pages.json"; }},
    };
    for (const auto& pack : fs::directory_iterator(source / "packs/examples"))
        for (const auto& e : fs::recursive_directory_iterator(pack.path())) {
            if (!e.is_regular_file() || e.path().extension() != ".json")
                continue;
            const auto rel = fs::relative(e.path(), pack.path());
            const auto doc = read_json(e.path());
            for (auto& k : kinds) {
                if (!k.takes(rel, doc))
                    continue;
                const auto schema = read_json(schema_dir / k.schema);
                checker c(schema, schema_dir);
                const auto problems = c.check(doc);
                EXPECT_TRUE(problems.empty()) << e.path() << " against " << k.schema << ":\n" << joined(problems);
                ++k.checked;
            }
        }
    for (const auto& k : kinds)
        EXPECT_GT(k.checked, 0) << "no example gives a file of " << k.schema;
}

// (No example pack asks for a pilot: the game's own file is what is judged.)
TEST(dialog_schema, a_pilot_file_is_as_its_schema_says) {
    const auto schema_dir = source / "docs/modding/schemas";
    const auto schema = read_json(schema_dir / "pilot.schema.json");
    checker c(schema, schema_dir);
    const auto problems = c.check(read_json(source / "games/long_ebb/pilot.json"));
    EXPECT_TRUE(problems.empty()) << joined(problems);
}

TEST(dialog_schema, the_standard_sets_sequences_are_as_their_schema_says) {
    const auto schema_dir = source / "docs/modding/schemas";
    const auto schema = read_json(schema_dir / "benchmark.schema.json");
    int checked = 0;
    for (const auto& e : fs::directory_iterator(source / "packs/benchmark/standard-1/benchmarks")) {
        checker c(schema, schema_dir);
        const auto problems = c.check(read_json(e.path()));
        EXPECT_TRUE(problems.empty()) << e.path() << ":\n" << joined(problems);
        ++checked;
    }
    EXPECT_GE(checked, 16);
}

TEST(dialog_schema, the_room_and_sprite_schemas_refuse_what_their_readers_refuse) {
    // (So that the test above means something: the keywords it adds are applied.)
    const auto schema_dir = source / "docs/modding/schemas";
    const auto room_schema = read_json(schema_dir / "room.schema.json");
    const auto room = read_json(source / "packs/examples/small-rooms/rooms/chandlery.json");
    const auto refused = [&](const json& schema, json doc, const std::function<void(json&)>& spoil) {
        spoil(doc);
        checker c(schema, schema_dir);
        return !c.check(doc).empty();
    };
    EXPECT_TRUE(refused(room_schema, room, [](json& d) { d["objects"][0]["id"] = "Front door"; }));  // pattern
    EXPECT_TRUE(refused(room_schema, room, [](json& d) { d["format"] = 9; }));                          // range
    EXPECT_TRUE(refused(room_schema, room, [](json& d) { d["objects"][0]["area"] = {{"box", {1, 2}}}; }));
    EXPECT_TRUE(refused(room_schema, room, [](json& d) { d["space"] = {640, 360, 1}; }));                // prefixItems
    EXPECT_TRUE(refused(room_schema, room, [](json& d) { d["objects"][0]["facing"] = "up"; }));          // enum
    const auto sprite_schema = read_json(schema_dir / "sprite.schema.json");
    const auto sprite = read_json(source / "packs/examples/small-rooms/sprites/tide_clock.json");
    EXPECT_TRUE(refused(sprite_schema, sprite, [](json& d) { d["tags"]["bad name"] = {{"from", 0}, {"to", 0}}; }));
    EXPECT_TRUE(refused(sprite_schema, sprite, [](json& d) { d["frames"][0]["ticks"] = 7001; }));        // maximum
    EXPECT_TRUE(refused(sprite_schema, sprite, [](json& d) { d["hit"] = "corners"; }));
    const auto saving_schema = read_json(schema_dir / "saving.schema.json");
    EXPECT_TRUE(refused(saving_schema,
                        read_json(source / "packs/examples/small-rooms/rules/saving.json"),
                        [](json& d) { d["checkpoints"].push_back("room"); })); // uniqueItems
}

TEST(dialog_schema, the_checker_reports_a_keyword_it_does_not_judge_and_counts_as_json_schema_does) {
    const auto problems_of = [](const json& schema, const json& value) {
        checker c(schema);
        return c.check(value);
    };
    // (A keyword it does not judge is a problem, not passed over.)
    for (const auto& [keyword, rule] : std::vector<std::pair<std::string, json>>{
             {"exclusiveMinimum", 0},
             {"exclusiveMaximum", 9},
             {"allOf", json::array({json::object()})},
             {"not", json::object()},
             {"if", json::object()},
             {"then", json::object()},
             {"contains", json::object()},
             {"dependentRequired", json::object()}}) {
        const auto problems = problems_of({{"type", "integer"}, {keyword, rule}}, 3);
        ASSERT_EQ(problems.size(), 1u) << keyword;
        EXPECT_NE(problems[0].find("'" + keyword + "', which this checker does not judge"), std::string::npos)
            << problems[0];
    }
    // (anyOf of any options, not only of required keys.)
    const json either = {{"anyOf", json::array({{{"type", "string"}}, {{"type", "integer"}, {"minimum", 5}}})}};
    EXPECT_TRUE(problems_of(either, "a").empty());
    EXPECT_TRUE(problems_of(either, 7).empty());
    EXPECT_FALSE(problems_of(either, 3).empty());
    // (Lengths are counted in code points, both ways; 2.0 is an integer.)
    EXPECT_FALSE(problems_of({{"type", "string"}, {"minLength", 2}}, "\xc3\xa9").empty());
    EXPECT_TRUE(problems_of({{"type", "string"}, {"maxLength", 1}}, "\xc3\xa9").empty());
    EXPECT_TRUE(problems_of({{"type", "integer"}}, 2.0).empty());
    EXPECT_FALSE(problems_of({{"type", "integer"}}, 2.5).empty());
}
