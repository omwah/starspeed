// What `starspeed-pack check` says of a pack that starts and plays but whose words and pages are
// wrong in ways the game does not stop for: a line of talk that is wider than its window (the
// translator does not wrap), the kinds of deposit the system page cannot name, a status line over the
// deposit list, and (with `--unused`) files no run read; and where a file that is not JSON goes wrong.
// Each is tried on a copy of the example pack, which is clean, with one thing changed.
#include "core/json_fault.h"
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path example = source / "packs/examples/small-trade";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

/// A copy of the example pack in a folder of this test's, to change.
fs::path copy_of_example(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "pack_check_text" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(example, to, fs::copy_options::recursive);
    return to;
}

/// Replaces the first `from` in the file with `to`.
void edit(const fs::path& file, const std::string& from, const std::string& to) {
    auto text = text_of(file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from << " in " << file;
    text.replace(at, from.size(), to);
    write(file, text);
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// The problems that name `file`, with `place` in their place and `what` in what they say.
std::vector<problem> told(const std::vector<problem>& found, std::string_view file,
                          std::string_view place, std::string_view what) {
    std::vector<problem> out;
    for (const auto& p : found)
        if (p.file == file && p.place.find(place) != std::string::npos &&
            p.what.find(what) != std::string::npos)
            out.push_back(p);
    return out;
}

bool only_warnings(const std::vector<problem>& found) {
    return std::ranges::all_of(found, [](const problem& p) { return p.warning; });
}

// ---------------------------------------------------------------- words that do not fit

constexpr const char* long_line =
    "Mind the crates, hauler, and mind the lamps too, for the quay is short of everything and "
    "long on lamps and on talk";

TEST(pack_check_text, the_example_pack_has_nothing_to_warn_of) {
    const auto found = check_pack(example);
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_check_text, a_prose_line_wider_than_the_window_is_a_warning_naming_the_file_the_node_and_the_overflow) {
    const auto pack = copy_of_example("wide_line");
    edit(pack / "words/quayfolk.json", "\"Mind the crates. You are the new hauler\"",
         std::string("\"") + long_line + "\"");
    const auto found = check_pack(pack);
    const auto wide = told(found, "words/quayfolk.json", "nodes[0] ('first') prose line 1",
                           "units wide in the 'talk' font");
    ASSERT_EQ(wide.size(), 1u) << all_of(found);
    EXPECT_TRUE(wide[0].warning);
    EXPECT_NE(wide[0].what.find(long_line), std::string::npos) << wide[0].what;
    EXPECT_NE(wide[0].what.find("past the window's right edge, 632, by "), std::string::npos)
        << wide[0].what;
    EXPECT_NE(wide[0].what.find("break it into shorter lines"), std::string::npos);
    // (Nothing but that: the line is the only fault, and a warning is not a fault.)
    EXPECT_TRUE(only_warnings(found)) << all_of(found);
    EXPECT_FALSE(has_errors(found));
}

TEST(pack_check_text, a_line_that_ends_just_inside_the_window_is_not_told) {
    // (The first line of the example is as long as the pack's own lines go; it is the longest of its
    // file, and the example is clean, so a line a few letters shorter than the limit is too.)
    const auto pack = copy_of_example("fitting_line");
    edit(pack / "words/quayfolk.json", "\"Mind the crates. You are the new hauler\"",
         "\"Mind the crates. You are the new hauler, you\"");
    const auto found = check_pack(pack);
    EXPECT_TRUE(told(found, "words/quayfolk.json", "prose line 1", "wide").empty()) << all_of(found);
}

TEST(pack_check_text, a_prose_that_is_one_long_text_is_one_line_unless_it_has_carriage_returns) {
    const auto pack = copy_of_example("one_text");
    edit(pack / "words/quayfolk.json",
         "\"prose\": [\n        \"Mind the crates. You are the new hauler\",\n        \"from Lantern? "
         "Good. The quay is short of\",\n        \"everything, and long on lamps.\"\n      ]",
         std::string("\"prose\": \"") + long_line + "\\rA short second line.\"");
    const auto found = check_pack(pack);
    EXPECT_EQ(told(found, "words/quayfolk.json", "nodes[0] ('first') prose line 1", "wide").size(), 1u)
        << all_of(found);
    EXPECT_TRUE(told(found, "words/quayfolk.json", "prose line 2", "").empty()) << all_of(found);
}

TEST(pack_check_text, more_lines_than_the_window_shows_is_a_warning_that_the_rest_is_reached_by_scrolling) {
    const auto pack = copy_of_example("tall");
    std::string lines;
    for (int i = 0; i < 14; ++i)
        lines += std::string(i ? ", " : "") + "\"Line " + std::to_string(i) + ".\"";
    edit(pack / "words/quayfolk.json",
         "\"prose\": [\n        \"Mind the crates. You are the new hauler\",\n        \"from Lantern? "
         "Good. The quay is short of\",\n        \"everything, and long on lamps.\"\n      ]",
         "\"prose\": [" + lines + "]");
    const auto found = check_pack(pack);
    const auto tall = told(found, "words/quayfolk.json", "nodes[0] ('first') prose",
                           "can only be read by scrolling");
    ASSERT_EQ(tall.size(), 1u) << all_of(found);
    EXPECT_TRUE(tall[0].warning);
    EXPECT_NE(tall[0].what.find("14 lines"), std::string::npos) << tall[0].what;
    EXPECT_TRUE(only_warnings(found)) << all_of(found);
}

TEST(pack_check_text, a_choices_label_wider_than_its_button_is_a_warning) {
    const auto pack = copy_of_example("wide_label");
    const std::string label = "Go on, and tell me everything about the quay and its lamps";
    edit(pack / "words/quayfolk.json", "\"Go on\"\n  ]", "\"" + label + "\"\n  ]");
    edit(pack / "words/quayfolk.json", "\"right\": [\"Go on\"]", "\"right\": [\"" + label + "\"]");
    edit(pack / "words/quayfolk.json", "\"right\": [\"Go on\"]", "\"right\": [\"" + label + "\"]");
    const auto found = check_pack(pack);
    const auto wide = told(found, "words/quayfolk.json", "nodes[0] ('first') right 1",
                           "the label '" + label + "'");
    ASSERT_EQ(wide.size(), 1u) << all_of(found);
    EXPECT_TRUE(wide[0].warning);
    EXPECT_NE(wide[0].what.find("past its button's right edge"), std::string::npos) << wide[0].what;
    EXPECT_TRUE(only_warnings(found)) << all_of(found);
}

TEST(pack_check_text, a_warning_does_not_fail_the_tool_and_is_printed_with_its_word) {
    const auto pack = copy_of_example("exit_status");
    edit(pack / "words/quayfolk.json", "\"Mind the crates. You are the new hauler\"",
         std::string("\"") + long_line + "\"");
    std::ostringstream out, err;
    EXPECT_EQ(run({"check", pack.string()}, out, err), 0) << out.str() << err.str();
    EXPECT_NE(out.str().find("warning: words/quayfolk.json: nodes[0] ('first') prose line 1: "),
              std::string::npos)
        << out.str();
}

// -------------------------------------------------------------- the system page's deposits

/// Gives the copy the deposits of its own kinds: `rules/systems.json` with `kinds` kinds, and no
/// deposit in any system.
void give_kinds(const fs::path& pack, int kinds) {
    std::string list;
    const char* const names[] = {"ice", "sand", "ore", "gem"};
    for (int i = 0; i < kinds; ++i)
        list += std::string(i ? ", " : "") + R"({"name": ")" + names[i] + R"("})";
    write(pack / "rules/systems.json", R"({"places": 3, "kinds": [)" + list + "]}");
}

TEST(pack_check_text, a_kind_of_deposit_the_system_page_has_no_name_for_is_a_warning_and_a_named_one_is_not) {
    const auto pack = copy_of_example("deposit_kinds");
    give_kinds(pack, 3);
    const auto found = check_pack(pack);
    for (const std::string kind : {"0 ('ice')", "1 ('sand')", "2 ('ore')"}) {
        const auto said = told(found, "content/screen_words.json", "system_page.deposit_kinds",
                               "kind " + kind + " of rules/systems.json has no name here");
        ASSERT_EQ(said.size(), 1u) << kind << "\n" << all_of(found);
        EXPECT_TRUE(said[0].warning);
        EXPECT_NE(said[0].what.find("shows it as 'TYPE " + kind.substr(0, 1) + "'"),
                  std::string::npos);
    }
    EXPECT_TRUE(only_warnings(found)) << all_of(found);
    // (Named, the three are told nothing of; a fourth kind is.)
    auto words = text_of(pack / "content/screen_words.json");
    const auto at = words.find("\"system_page\"");
    ASSERT_NE(at, std::string::npos);
    const auto brace = words.find('{', at);
    words.insert(brace + 1, "\"deposit_kinds\": [\"ICE\", \"SAND\", \"ORE\"],");
    write(pack / "content/screen_words.json", words);
    EXPECT_TRUE(told(check_pack(pack), "content/screen_words.json", "deposit_kinds", "").empty());
    give_kinds(pack, 4);
    const auto more = check_pack(pack);
    EXPECT_EQ(told(more, "content/screen_words.json", "deposit_kinds", "kind 3 ('gem')").size(), 1u)
        << all_of(more);
    EXPECT_EQ(told(more, "content/screen_words.json", "deposit_kinds", "").size(), 1u)
        << all_of(more);
}

TEST(pack_check_text, a_game_without_kinds_of_its_own_is_told_nothing_of_deposit_names) {
    EXPECT_TRUE(told(check_pack(example), "content/screen_words.json", "deposit_kinds", "").empty());
}

TEST(pack_check_text, a_status_line_that_lies_over_the_deposit_list_is_a_warning_with_the_rectangles) {
    const auto pack = copy_of_example("status_over_deposits");
    // (The deposits start at 36, 182 and go down 14 a place; the status line is put on the second.)
    edit(pack / "layouts/system_view.json", "\"status\": {\"x\": 28, \"y\": 62}",
         "\"status\": {\"x\": 40, \"y\": 196}");
    const auto found = check_pack(pack);
    const auto over = told(found, "layouts/system_view.json", "status", "overlaps place 2");
    ASSERT_EQ(over.size(), 1u) << all_of(found);
    EXPECT_TRUE(over[0].warning);
    // (The two rectangles are told as x, y, width and height.)
    EXPECT_NE(over[0].what.find("the status line [40, 196, "), std::string::npos) << over[0].what;
    EXPECT_NE(over[0].what.find("of the deposit list, [36, 196, "), std::string::npos)
        << over[0].what;
    EXPECT_TRUE(only_warnings(found)) << all_of(found);
}

TEST(pack_check_text, a_status_line_clear_of_every_place_of_the_deposit_list_is_not_told) {
    const auto pack = copy_of_example("status_clear");
    give_kinds(pack, 1);
    // (Three places of 14 units from 182 end at 224: a line at 230 is under them.)
    edit(pack / "layouts/system_view.json", "\"status\": {\"x\": 28, \"y\": 62}",
         "\"status\": {\"x\": 28, \"y\": 230}");
    EXPECT_TRUE(told(check_pack(pack), "layouts/system_view.json", "status", "").empty());
}

// ------------------------------------------------------------------ where a file goes wrong

TEST(pack_check_text, the_note_of_a_text_that_is_not_json_has_its_line_and_column_and_the_words_there) {
    const std::string text = "{\n  \"a\": 1,\n  \"b\": [1, 2}\n}\n";
    const auto note = starspeed::core::json_fault_note(text);
    EXPECT_NE(note.find("(line 3, column 13, "), std::string::npos) << note;
    EXPECT_NE(note.find("near `  \"b\": [1, 2}`"), std::string::npos) << note;
    // (Not cut at a colon and a space, which the checker splits a message at.)
    EXPECT_EQ(starspeed::core::json_fault_note("{\"a\": 1}"), "");
}

TEST(pack_check_text, the_note_cuts_a_long_line_round_the_place_with_dots) {
    const std::string text = "[" + std::string(80, '1') + ",," + std::string(80, '2') + "]";
    const auto note = starspeed::core::json_fault_note(text);
    EXPECT_NE(note.find("near `..."), std::string::npos) << note;
    EXPECT_NE(note.find("...`)"), std::string::npos) << note;
    EXPECT_LT(note.size(), 260u) << note;
}

TEST(pack_check_text, a_conversation_that_is_not_json_is_told_with_its_line_and_column) {
    const auto pack = copy_of_example("broken_graph");
    auto text = text_of(pack / "dialog/quayfolk.json");
    const auto last = text.rfind('}');
    ASSERT_NE(last, std::string::npos);
    text[last] = ']';
    write(pack / "dialog/quayfolk.json", text);
    const auto found = check_pack(pack);
    const auto said = told(found, "dialog/quayfolk.json", "(file)", "is not JSON (line ");
    ASSERT_EQ(said.size(), 1u) << all_of(found);
    EXPECT_NE(said[0].what.find(", column 1, "), std::string::npos) << said[0].what;
    EXPECT_NE(said[0].what.find("near `]`"), std::string::npos) << said[0].what;
    EXPECT_FALSE(said[0].warning);
}

TEST(pack_check_text, a_layout_that_is_not_json_is_told_with_its_line_and_column_and_is_not_cut_at_its_words) {
    const auto pack = copy_of_example("broken_layout");
    edit(pack / "layouts/talk.json", "\"scene_colours\": 256,", "\"scene_colours\": 256\n  \"choices\": 3,");
    const auto found = check_pack(pack);
    const auto said = told(found, "layouts/talk.json", "(file)", "is not JSON (line 7, column 11, ");
    ASSERT_EQ(said.size(), 1u) << all_of(found);
    EXPECT_NE(said[0].what.find("near `  \"choices\": 3,`"), std::string::npos) << said[0].what;
}

TEST(pack_check_text, a_words_file_a_font_and_a_cluster_that_are_not_json_are_told_with_their_place) {
    const auto pack = copy_of_example("broken_files");
    auto words = text_of(pack / "words/wickers.json");
    words.insert(words.find("\"nodes\": [") + 10, ",");
    write(pack / "words/wickers.json", words);
    auto found = check_pack(pack);
    EXPECT_FALSE(told(found, "words/wickers.json", "", "is not JSON (line ").empty()) << all_of(found);

    const auto fonts = copy_of_example("broken_font");
    auto measures = text_of(fonts / "fonts/body.json");
    measures.erase(measures.rfind(']'));
    write(fonts / "fonts/body.json", measures);
    found = check_pack(fonts);
    EXPECT_FALSE(told(found, "fonts/body.json", "(file)", "is not JSON (line 4, column 1, ").empty())
        << all_of(found);

    const auto cluster = copy_of_example("broken_cluster");
    auto systems = text_of(cluster / "clusters/1.json");
    systems.insert(systems.find("\"systems\": [") + 12, ",");
    write(cluster / "clusters/1.json", systems);
    found = check_pack(cluster);
    EXPECT_FALSE(told(found, "clusters/1.json", "", "is not JSON (line 1, column ").empty())
        << all_of(found);
}

// ------------------------------------------------------------------------- files no run reads

/// A trace as `--trace-files` writes it: where a file came from, a tab and its path in lower case.
std::string trace_of(const std::vector<std::string>& paths) {
    std::string out;
    for (const auto& path : paths)
        out += "game\t" + path + "\n";
    return out;
}

/// Every file of the pack, in lower case as a trace has it.
std::vector<std::string> files_of(const fs::path& pack) {
    std::vector<std::string> out;
    for (const auto& e : fs::recursive_directory_iterator(pack))
        if (e.is_regular_file()) {
            std::string path = fs::relative(e.path(), pack).generic_string();
            std::ranges::transform(path, path.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            out.push_back(path);
        }
    return out;
}

TEST(pack_check_text, files_no_run_read_are_warnings_when_asked_for_and_never_otherwise) {
    const auto pack = copy_of_example("unused");
    write(pack / "scenes/2d/never_used.png", "not read");
    write(pack / "audio/forgotten.wav", "not read either");
    auto read = files_of(pack);
    std::erase(read, "scenes/2d/never_used.png");
    std::erase(read, "audio/forgotten.wav");
    const auto trace = starspeed::test_files::temp_root() / "pack_check_text" / "unused.trace";
    write(trace, trace_of(read));

    // (Without the option nothing is said of them.)
    EXPECT_TRUE(told(check_pack(pack), "scenes/2d/never_used.png", "", "").empty());

    check_options options;
    options.unused = true;
    options.traces = {trace};
    const auto found = check_pack(pack, options);
    for (const std::string file : {"scenes/2d/never_used.png", "audio/forgotten.wav"}) {
        const auto said = told(found, file, "(file)", "no run read this file");
        ASSERT_EQ(said.size(), 1u) << file << "\n" << all_of(found);
        EXPECT_TRUE(said[0].warning);
    }
    EXPECT_EQ(found.size(), 2u) << all_of(found);
    EXPECT_FALSE(has_errors(found));
}

TEST(pack_check_text, the_authors_own_files_are_not_said_to_be_unread_and_a_read_file_may_be_one_of_several_traces) {
    const auto pack = copy_of_example("unused_own");
    // (A README, a licence, the ledger and the tests' recordings are not the game's.)
    write(pack / "NOTES.txt", "x");
    write(pack / "fonts/LICENSE-Face.txt", "a licence beside a font");
    auto all = files_of(pack);
    const auto a = starspeed::test_files::temp_root() / "pack_check_text" / "a.trace";
    const auto b = starspeed::test_files::temp_root() / "pack_check_text" / "b.trace";
    // (The first run reads the first half of the files and the second the rest, but for NOTES.txt.)
    std::erase(all, "notes.txt");
    std::erase(all, "fonts/license-face.txt");
    const auto half = all.size() / 2;
    write(a, trace_of({all.begin(), all.begin() + static_cast<std::ptrdiff_t>(half)}));
    write(b, trace_of({all.begin() + static_cast<std::ptrdiff_t>(half), all.end()}));
    check_options options;
    options.unused = true;
    options.traces = {a, b};
    const auto found = check_pack(pack, options);
    ASSERT_EQ(found.size(), 1u) << all_of(found);
    EXPECT_EQ(found[0].file, "NOTES.txt");
    // (Not the recordings, the README, the ledger or the licence, though none was in a trace.)
    options.traces = {a};
    const auto fewer = check_pack(pack, options);
    EXPECT_TRUE(told(fewer, "README.md", "", "").empty()) << all_of(fewer);
    EXPECT_TRUE(told(fewer, "ASSETS.toml", "", "").empty()) << all_of(fewer);
    EXPECT_TRUE(told(fewer, "LICENSE", "", "").empty()) << all_of(fewer);
    EXPECT_TRUE(told(fewer, "fonts/LICENSE-Face.txt", "", "").empty()) << all_of(fewer);
    EXPECT_FALSE(told(fewer, all[all.size() - 1], "", "no run read").empty()) << all_of(fewer);
}

TEST(pack_check_text, the_option_is_read_from_the_command_line_and_needs_a_trace) {
    const auto pack = copy_of_example("unused_cli");
    write(pack / "scenes/2d/never_used.png", "x");
    const auto trace = starspeed::test_files::temp_root() / "pack_check_text" / "cli.trace";
    auto read = files_of(pack);
    std::erase(read, "scenes/2d/never_used.png");
    write(trace, trace_of(read));
    std::ostringstream out, err;
    EXPECT_EQ(run({"check", pack.string(), "--unused", trace.string()}, out, err), 0)
        << out.str() << err.str();
    EXPECT_NE(out.str().find("warning: scenes/2d/never_used.png: (file): no run read this file"),
              std::string::npos)
        << out.str();
    std::ostringstream none_out, none_err;
    EXPECT_EQ(run({"check", pack.string(), "--unused"}, none_out, none_err), 2);
    EXPECT_NE(none_err.str().find("--unused <trace>"), std::string::npos) << none_err.str();
    // (With the other option too, in either order.)
    std::ostringstream both_out, both_err;
    EXPECT_EQ(run({"check", pack.string(), "--unused", trace.string(), "--provenance",
                   (pack / "ASSETS.toml").string()},
                  both_out, both_err),
              1)
        << both_out.str(); // (the new scene is not in the ledger: a fault, which is not a warning)
}

// ---------------------------------------------------------------- scripts that never end

TEST(pack_check_text, a_script_that_never_ends_is_a_fault_by_the_tools_own_limit_or_the_packs) {
    const auto pack = copy_of_example("never_ends");
    const auto check = [&](std::vector<std::string> more, int status) {
        std::ostringstream out, err;
        more.insert(more.begin(), {"check", pack.string()});
        EXPECT_EQ(run(more, out, err), status) << out.str() << err.str();
        return out.str() + err.str();
    };
    // (An ordinary pack keeps far within a small limit.)
    EXPECT_EQ(check({"--script-limit", "2000000"}, 0), "");
    const auto script = pack / "scripts/wheel.lua";
    write(script, text_of(script) + "\nwhile true do end\n");
    EXPECT_NE(
        check({"--script-limit", "2000000"}, 1).find("past the 2000000 instructions this run"),
        std::string::npos);
    // The pack's own limit, whatever the tool's.
    const auto toml = text_of(pack / "game.toml");
    write(pack / "game.toml", "script_instructions = 3000000\n" + toml);
    EXPECT_NE(check({"--script-limit", "0"}, 1).find("past the 3000000 instructions the game lets"),
              std::string::npos);
    for (const char* const wrong : {"-1", "many", "1.5"})
        EXPECT_NE(check({"--script-limit", wrong}, 2).find("takes a whole number"),
                  std::string::npos);
}

TEST(pack_check_text, a_packs_limit_on_its_scripts_is_judged_and_needs_its_format) {
    const auto pack = copy_of_example("script_instructions");
    const auto toml = text_of(pack / "game.toml");
    write(pack / "game.toml", "script_instructions = 50000000\n" + toml);
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    write(pack / "game.toml", "script_instructions = 500\n" + toml);
    EXPECT_FALSE(told(check_pack(pack), "game.toml", "", "10000 or more").empty())
        << all_of(check_pack(pack));
    write(pack / "game.toml", "script_instructions = 50000000\n" + toml);
    edit(pack / "game.toml", "format = 11", "format = 10");
    EXPECT_FALSE(told(check_pack(pack), "game.toml", "format", "script_instructions").empty())
        << all_of(check_pack(pack));
}

// ---------------------------------------------------------------- data files of the pack's own

const fs::path outpost = source / "packs/examples/small-outpost";

fs::path copy_of_outpost(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "pack_check_text" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(outpost, to, fs::copy_options::recursive);
    return to;
}

TEST(pack_check_data, a_file_is_judged_by_the_schema_beside_it) {
    const auto pack = copy_of_outpost("data_values");
    write(
        pack / "data/watch.json",
        R"({"speaker": "", "letters_per_second": "fast", "ticks": 0, "lines": {"greeting": "Hi.", "hammering": "Oh.", "bye": "Bye."}})");
    const auto found = check_pack(pack);
    const auto data = told(found, "data/watch.json", "", "");
    EXPECT_EQ(data.size(), 4u) << all_of(found);
    EXPECT_EQ(told(found, "data/watch.json", "letters_per_second", "must be a whole number").size(),
              1u)
        << all_of(found);
    EXPECT_EQ(told(found, "data/watch.json", "ticks", "must be 1 or more, and it is 0").size(), 1u)
        << all_of(found);
    EXPECT_EQ(told(found, "data/watch.json", "lines", "'quiet' is missing").size(), 1u)
        << all_of(found);
    EXPECT_EQ(told(found, "data/watch.json", "lines/bye", "no key 'bye'").size(), 1u)
        << all_of(found);
}

TEST(pack_check_data, a_schema_feature_the_studio_does_not_know_is_refused_and_named) {
    const auto pack = copy_of_outpost("data_schema");
    edit(pack / "data/watch.schema.json", "\"type\": \"integer\", \"minimum\": 1,",
         "\"type\": \"integer\", \"multipleOf\": 2,");
    const auto found = check_pack(pack);
    EXPECT_EQ(told(found, "data/watch.schema.json", "properties/letters_per_second/multipleOf",
                   "'multipleOf' is not one that starspeed knows")
                  .size(),
              1u)
        << all_of(found);
    EXPECT_TRUE(has_errors(found));
}

TEST(pack_check_data, no_run_has_to_read_a_schema_of_the_packs_or_of_a_mods) {
    const auto pack = copy_of_outpost("data_unused");
    write(pack / "mods/fees/mod.toml", "id = \"fees\"\nname = \"Fees\"\nversion = \"1.0.0\"\n"
                                       "kind = \"lua\"\nexperimental = true\n");
    write(pack / "mods/fees/main.lua", "print(starspeed.data(\"fees/harbour\").fee)\n");
    write(pack / "mods/fees/data/fees/harbour.json", "{\"fee\": 1}");
    write(pack / "mods/fees/data/fees/harbour.schema.json", "{}");
    edit(pack / "game.toml", "format = 13", "format = 13\nmods = [\"mods/fees\"]");
    const auto trace = starspeed::test_files::temp_root() / "pack_check_text" / "data.trace";
    write(trace, trace_of({"game.toml"}));
    check_options options;
    options.unused = true;
    options.traces = {trace};
    const auto found = check_pack(pack, options);
    EXPECT_EQ(told(found, "mods/fees/data/fees/harbour.json", "", "no run read").size(), 1u)
        << all_of(found);
    for (const std::string file :
         {"data/watch.schema.json", "mods/fees/data/fees/harbour.schema.json"})
        EXPECT_TRUE(told(found, file, "", "").empty()) << all_of(found);
}

TEST(pack_check_data, the_call_needs_the_format_and_its_files) {
    const auto pack = copy_of_outpost("data_files");
    write(pack / "mods/fees/mod.toml", "id = \"fees\"\nname = \"Fees\"\nversion = \"1.0.0\"\n"
                                       "kind = \"lua\"\nexperimental = true\n");
    write(pack / "mods/fees/main.lua", "local game = starspeed\n-- starspeed.data(\"remark\")\n"
                                       "print(game.data(\"fees/harbour\").fee)\n");
    write(pack / "data/unread.json", "{}");
    write(pack / "data/alone.schema.json", "{}");
    edit(pack / "game.toml", "format = 13", "format = 13\nmods = [\"mods/fees\"]");
    auto found = check_pack(pack);
    EXPECT_EQ(told(found, "mods/fees/main.lua", "line 3", "no file data/fees/harbour.json").size(),
              1u)
        << all_of(found);
    EXPECT_TRUE(told(found, "mods/fees/main.lua", "", "remark").empty()) << all_of(found);
    EXPECT_EQ(told(found, "data/unread.json", "", "No script of the pack reads").size(), 1u)
        << all_of(found);
    EXPECT_EQ(
        told(found, "data/alone.schema.json", "", "data/alone.json, which is not there").size(), 1u)
        << all_of(found);
    // A mod's file in the place of the pack's is judged by the pack's schema.
    write(pack / "mods/fees/data/fees/harbour.json", "{\"fee\": 1}");
    write(pack / "mods/fees/data/watch.json", "[]");
    found = check_pack(pack);
    EXPECT_TRUE(told(found, "mods/fees/main.lua", "", "no file").empty()) << all_of(found);
    EXPECT_EQ(told(found, "mods/fees/data/watch.json", "", "must be an object").size(), 1u)
        << all_of(found);
    edit(pack / "game.toml", "format = 13", "format = 12");
    found = check_pack(pack);
    EXPECT_FALSE(told(found, "game.toml", "format", "reads data files with starspeed.data").empty())
        << all_of(found);
}

} // namespace
