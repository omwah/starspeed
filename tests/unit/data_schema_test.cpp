// The schemas a pack gives its own data files: which features are taken, and what a file is told.
#include "games/wide/pack/data_schema.h"

#include <gtest/gtest.h>
#include <string>

namespace {

namespace gp = starspeed::games::pack;
using json = nlohmann::ordered_json;

std::string told(const std::vector<gp::data_fault>& faults) {
    std::string out;
    for (const auto& one : faults)
        out += one.at + ": " + one.what + "\n";
    return out;
}

/// What is wrong with a schema, and, where nothing is, with a file by it.
std::string schema(const char* text) {
    return told(gp::schema_faults(json::parse(text)));
}
std::string file(const char* schema_text, const char* text) {
    const auto by = json::parse(schema_text);
    EXPECT_EQ(told(gp::schema_faults(by)), "") << schema_text;
    return told(gp::data_faults(by, json::parse(text)));
}

bool has(const std::string& text, std::string_view words) {
    return text.find(words) != std::string::npos;
}

TEST(data_schema, what_the_studio_would_pass_over_is_refused) {
    for (const char* const feature :
         {R"("pattern": "a")", R"("minItems": 1)", R"("maxLength": 3)", R"("allOf": [{}])",
          R"("not": {})", R"("exclusiveMinimum": 0)", R"("if": {})", R"("prefixItems": [])"})
        EXPECT_TRUE(has(schema((std::string("{") + feature + "}").c_str()), "is not one that"))
            << feature;
    EXPECT_TRUE(has(schema(R"({"items": {"properties": {"a/b": {"pattern": "x"}}}})"),
                    "items/properties/a~1b/pattern: "));
    EXPECT_TRUE(has(schema(R"({"patternProperties": {"^x": {}}})"), "only for notes"));
    EXPECT_EQ(schema(R"({"patternProperties": {"^_": {}}})"), "");
    EXPECT_TRUE(has(schema(R"({"oneOf": [{}], "minimum": 1})"), "'minimum' does nothing beside"));
    EXPECT_TRUE(has(schema(R"({"properties": {}, "oneOf": [{"type": "object"}]})"),
                    "only says which keys"));
    EXPECT_TRUE(has(schema(R"({"items": {"$defs": {}}})"), "only at the top"));
}

TEST(data_schema, values_of_the_wrong_kind_are_faults_and_no_crash) {
    for (const char* const text : {"[]",
                                   "1",
                                   R"({"type": "whole"})",
                                   R"({"type": []})",
                                   R"({"type": [1]})",
                                   R"({"enum": []})",
                                   R"({"enum": 1})",
                                   R"({"required": "a"})",
                                   R"({"required": [1]})",
                                   R"({"properties": []})",
                                   R"({"properties": {"a": 1}})",
                                   R"({"items": []})",
                                   R"({"minimum": "1"})",
                                   R"({"oneOf": {}})",
                                   R"({"anyOf": [1]})",
                                   R"({"$defs": 1})",
                                   R"({"additionalProperties": 1})",
                                   R"({"description": 1})",
                                   R"({"$ref": 1})",
                                   R"({"$ref": "#/$defs/none"})",
                                   R"({"$ref": "#/$defs/none", "$defs": []})",
                                   R"({"$ref": "other.json", "$defs": {}})"})
        EXPECT_NE(schema(text), "") << text;
}

TEST(data_schema, a_part_defined_as_itself_is_refused_and_one_that_holds_itself_is_not) {
    EXPECT_TRUE(
        has(schema(R"({"$defs": {"a": {"$ref": "#/$defs/b"}, "b": {"$ref": "#/$defs/a"}}})"),
            "defined as itself"));
    EXPECT_TRUE(has(schema(R"({"$defs": {"a": {"anyOf": [{"$ref": "#/$defs/a"}, {}]}}})"),
                    "defined as itself"));
    const char* const tree = R"({"$ref": "#/$defs/node", "$defs": {"node": {"type": "object",
        "properties": {"next": {"$ref": "#/$defs/node"}, "n": {"type": "integer"}}}}})";
    EXPECT_EQ(file(tree, R"({"next": {"next": {"n": 1}}})"), "");
    EXPECT_TRUE(has(file(tree, R"({"next": {"next": {"n": "1"}}})"), "next/next/n: "));
}

TEST(data_schema, a_value_is_told_with_its_place_what_it_must_be_and_an_example) {
    EXPECT_EQ(
        file(R"({"properties": {"fee": {"type": "integer", "minimum": 5}}})", R"({"fee": 2})"),
        "fee: The value must be 5 or more, and it is 2. For example: 5.\n");
    EXPECT_TRUE(has(file(R"({"items": {"enum": ["low", "high"]}})", R"(["low", "mid"])"),
                    R"(1: The value must be one of these: "low", "high", and it is "mid")"));
    EXPECT_TRUE(has(file(R"({"type": ["integer", "null"]})", "1.5"), "a whole number or null"));
    EXPECT_EQ(file(R"({"type": ["integer", "null"]})", "null"), "");
    EXPECT_TRUE(has(file(R"({"type": "integer"})", "12.0"), "a whole number"));
    EXPECT_TRUE(has(file(R"({"const": 3})", "4"), "must be 3"));
}

TEST(data_schema, keys_that_are_missing_or_unknown_are_told_and_notes_are_not) {
    const char* const by = R"({"required": ["fee"], "additionalProperties": false,
        "properties": {"fee": {"type": "integer", "default": 12}}})";
    EXPECT_EQ(file(by, R"({"fee": 1, "_why": "a note"})"), "");
    EXPECT_TRUE(
        has(file(by, "{}"),
            R"('fee' is missing, which the schema requires. Add it, for example "fee": 12.)"));
    EXPECT_TRUE(has(file(by, R"({"fee": 1, "fees": 2})"), "fees: The schema knows no key 'fees'"));
    EXPECT_TRUE(
        has(file(R"({"additionalProperties": {"type": "integer"}})", R"({"any": "x"})"), "any: "));
}

TEST(data_schema, of_several_forms_the_one_that_comes_furthest_tells_what_is_wrong) {
    const char* const by = R"({"oneOf": [{"type": "integer"},
        {"type": "object", "properties": {"pays": {"type": "integer"}}}]})";
    EXPECT_EQ(file(by, "1"), "");
    EXPECT_TRUE(has(file(by, R"({"pays": "x"})"), "pays: The value must be a whole number"));
    const auto neither = file(by, "true");
    EXPECT_TRUE(has(neither, "a whole number") && has(neither, "an object")) << neither;
    EXPECT_TRUE(has(file(R"({"oneOf": [{"type": "integer"}, {"type": "number"}]})", "1"),
                    "fits 2 of the schemas"));
    EXPECT_EQ(file(R"({"anyOf": [{"type": "integer"}, {"type": "number"}]})", "1"), "");
    EXPECT_NE(
        file(
            R"({"properties": {"a": {}, "b": {}}, "anyOf": [{"required": ["a"]}, {"required": ["b"]}]})",
            "{}"),
        "");
}

TEST(data_schema, forms_that_lead_back_to_the_same_part_are_read_once_for_each_value) {
    // (Read anew for each form, this would be two to the power of fifty readings.)
    const auto by = json::parse(R"({"$ref": "#/$defs/step", "$defs": {"step": {"oneOf": [
        {"type": "object", "required": ["say"], "properties": {"next": {"$ref": "#/$defs/step"}}},
        {"type": "object", "required": ["go"], "properties": {"next": {"$ref": "#/$defs/step"}}}]}}})");
    ASSERT_EQ(told(gp::schema_faults(by)), "");
    json doc = json::parse(R"({"say": "Here."})");
    for (int i = 0; i < 50; ++i) {
        json around = {{i % 2 ? "say" : "go", "On."}};
        around["next"] = std::move(doc);
        doc = std::move(around);
    }
    EXPECT_EQ(told(gp::data_faults(by, doc)), "");
}

} // namespace
