// The scripts' pages of controls (`ss.controls`), through small-trade copied: a page described by
// its file, by its script and by both; every call of `p`; what is refused, in words; the order book
// played, kept in the saved game and replayed the same.
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/control_pages.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/screens/control_page_screen.h"
#include "games/wide/supply/control_page_json.h"
#include "input/recording.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;

const fs::path example = fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// small-trade copied, `script` after its own.
fs::path pack_with(const std::string& name, const std::string& script) {
    const auto dir = test_files::temp_root() / ("lua_controls_" + name);
    fs::remove_all(dir);
    fs::copy(example, dir, fs::copy_options::recursive);
    std::ofstream(dir / "scripts/wheel.lua", std::ios::app) << "\n" << script << "\n";
    return dir;
}

/// The keys of a recording: each pressed for a tick, 4 apart from tick 40, after New game.
std::string keys(const std::vector<std::string>& codes) {
    std::string out = "starspeed-input 1\nseed 3\nintro 0\n10 down key:return\n11 up key:return\n";
    int tick = 40;
    for (const auto& code : codes) {
        out += std::to_string(tick) + " down " + code + "\n" + std::to_string(tick + 1) + " up " +
               code + "\n";
        tick += 4;
    }
    return out + std::to_string(tick + 10) + " end\n";
}

struct played {
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    played(const fs::path& pack, const std::string& name, const std::string& recording)
        : run(test_files::temp_root() / ("lua_controls_saves_" + name), pack.string()) {
        const auto input = input::parse_recording(recording, name);
        EXPECT_TRUE(input) << input.error().message;
        if (!input)
            return;
        run.request.intro = input->intro;
        EXPECT_TRUE(run.start());
        if (!run.session)
            return;
        run.game->set_mod_states(run.host->mod_states()); // (as the launcher does)
        run.host->random().seed(input->seed);
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        EXPECT_TRUE(walk->play(*input));
    }
    screens::control_page_screen* page() {
        return dynamic_cast<screens::control_page_screen*>(run.session->screens().top());
    }
    std::int64_t var(const std::string& name) {
        const auto& vars = *run.game->mod_variables();
        const auto at = vars.find("mod.small-trade." + name);
        return at == vars.end() ? 0 : at->second;
    }
};

const std::string open_with_u =
    "ss.register_action('mod.small-trade.t', {'key:u'}, 'chart', 'controls.t')\n";

/// Runs `body` as the function of a page of one control of each kind, opened by U and worked by
/// `codes`.
played page_run(const std::string& name, const std::string& body,
                const std::vector<std::string>& codes = {}) {
    const auto pack = pack_with(name, R"(ss.controls("t", {layout = false, palette = "frame", controls = {
  {kind = "button", id = "go", text = "Go"},
  {kind = "toggle", id = "lamp", text = "Lamp"},
  {kind = "slider", id = "sail", text = "Sail", low = 0, high = 10, step = 2, value = 4},
  {kind = "choice", id = "to", text = "To", choices = {"Quay", "Ember", "Wick"}},
  {kind = "text_field", id = "note", text = "Note", letters = 8},
  {kind = "words", id = "said", text = "Nothing."},
  {kind = "list", id = "rows", lines = 3, columns = {{text = "A"}, {text = "B"}}},
  {kind = "panel", id = "box", text = "Box", controls = {{kind = "button", id = "inner", text = "In"}}},
}}, function(p, args)
  local set = function(n, v) ss.vars.set(n, v) end
)" + body + "\nend)\n" + open_with_u);
    std::vector<std::string> all{"key:u"};
    all.insert(all.end(), codes.begin(), codes.end());
    return played(pack, name, keys(all));
}

supply::page_control& control(played& p, std::string_view id) {
    static supply::page_control none;
    auto* const screen = p.page();
    auto* const found = screen ? screen->page().find(id) : nullptr;
    EXPECT_NE(found, nullptr) << id;
    return found ? *found : none;
}

core::result<supply::control_page_setup> read(const std::string& controls,
                                              const std::string& more = "") {
    const auto files = [](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
        const auto text = text_of(example / path);
        if (text.empty())
            return std::nullopt;
        return std::vector<std::uint8_t>(text.begin(), text.end());
    };
    static const auto frame = [] {
        auto image = std::make_shared<content::image>();
        image->width = image->height = 8;
        image->pixels.assign(64, 1);
        image->pal.emplace();
        for (std::size_t i = 0; i < 256; ++i) {
            const auto v = static_cast<std::uint8_t>(i);
            image->pal->colors[i] = {v, v, v};
        }
        return image;
    }();
    const auto page = nlohmann::json::parse(R"({"palette": "frame", )" + more + R"("controls": [)" +
                                            controls + "]}");
    return supply::read_control_page(page, "the page", files, [](std::string_view name) {
        return name == "frame" ? frame : nullptr;
    });
}

} // namespace

TEST(lua_controls, values_are_read_set_and_told_as_the_player_works_them) {
    auto p = page_run("values", R"(
  p.set("lamp", true); p.set("sail", 6); p.set("to", 3); p.set("note", "hi"); p.set("said", "Set.")
  set("got", (p.get("lamp") and 1 or 0) + p.get("sail") * 10 + p.get("to") * 1000 + #p.get("note") * 10000)
  p.on("go", function(...) set("went", 1 + select("#", ...)) end)
  p.on("lamp", function(on) set("lamp", on and 2 or 1) end)
  p.on("sail", function(n) set("sail", n); p.set("said", "Sail " .. n) end)
  p.on("to", function(n) set("to", n) end))",
                      {"key:return", "key:down", "key:return", "key:down", "key:right", "key:down",
                       "key:right"});
    ASSERT_TRUE(p.page());
    EXPECT_EQ(p.page()->name(), "controls.t");
    EXPECT_EQ(p.var("got"), 1 + 60 + 3000 + 20000);
    EXPECT_EQ(p.var("went"), 1);
    EXPECT_EQ(p.var("lamp"), 1);
    EXPECT_EQ(p.var("sail"), 8);
    EXPECT_EQ(control(p, "said").text, "Sail 8");
    EXPECT_EQ(p.var("to"), 1); // (round from the last to the first)
}

TEST(lua_controls, text_is_typed_a_letter_at_a_time_and_the_opening_key_does_not_close_the_page) {
    auto p = page_run("typing", R"(
  p.on("note", function(text) set("letters", #text); p.set("said", text) end))",
                      {"key:down", "key:down", "key:down", "key:down", "key:return", "key:u",
                       "key:p", "key:return", "key:u"});
    ASSERT_TRUE(p.page());
    EXPECT_EQ(p.var("letters"), 2);
    EXPECT_EQ(control(p, "said").text, "up");
}

TEST(lua_controls, lists_are_filled_and_a_row_is_told_by_its_number) {
    auto p = page_run("lists", R"(
  p.fill("rows", {"one", {"two", 2}, {cells = {"three"}, enabled = false, why = "No."}, {"four"}})
  p.fill("to", {"Only"})
  p.on("rows", function(row) set("row", row); p.fill("rows", {}) end)
  p.show("go", false); p.show("lamp", false); p.show("note", false)
  p.enable("sail", false, "Stuck."); p.enable("to", false))",
                      {"key:down", "key:return"});
    ASSERT_TRUE(p.page());
    EXPECT_EQ(p.var("row"), 2);
    EXPECT_TRUE(control(p, "rows").rows.empty());
    EXPECT_EQ(control(p, "sail").options.why, "Stuck.");
    EXPECT_EQ(p.page()->controls().find("go"), nullptr);
    EXPECT_NE(p.page()->controls().find("box/inner"), nullptr);
}

TEST(lua_controls, a_greyed_row_is_passed_over) {
    auto p = page_run("greyed_row", R"(
  for _, id in ipairs{"go", "lamp", "sail", "to", "note"} do p.show(id, false) end
  p.fill("rows", {"one", {cells = "two", enabled = false}, "three"})
  p.on("rows", function(row) set("row", row) end))",
                      {"key:down", "key:return"});
    EXPECT_EQ(p.var("row"), 3);
}

TEST(lua_controls, the_page_closes_when_asked_and_at_escape) {
    auto closed = page_run("close", "p.on('go', p.close)", {"key:return"});
    EXPECT_EQ(closed.walk->screen_name(), "chart");
    auto left = page_run("escape", "set('ran', 1)", {"key:escape"});
    EXPECT_EQ(left.walk->screen_name(), "chart");
    EXPECT_EQ(left.var("ran"), 1);
}

TEST(lua_controls, a_scheme_is_named_and_changes_the_look) {
    auto p = page_run("scheme", R"(
  assert(p.scheme() == "midnight"); assert(p.scheme("paper") == "paper")
  local ok, why = pcall(p.scheme, "mauve")
  assert(not ok and why:find("no colour scheme called 'mauve'", 1, true), why))");
    ASSERT_TRUE(p.page());
    EXPECT_EQ(p.page()->page().scheme(), "paper");
}

TEST(lua_controls, what_is_asked_wrongly_is_refused_in_words) {
    auto p = page_run("refused", R"(
  local function no(words, f, ...)
    local ok, why = pcall(f, ...)
    assert(not ok, words); assert(why:find(words, 1, true), why)
  end
  no("no control of the page has the id 'nobody'", p.get, "nobody")
  no("'said' is a words, which has no value", p.get, "said")
  no("whole number from 0 to 10", p.set, "sail", 11)
  no("whole number from 0 to 10", p.set, "sail", 1.5)
  no("whole number from 1 to 3", p.set, "to", 0)
  no("true or false", p.set, "lamp", 1)
  no("at most 8 letters", p.set, "note", "123456789")
  no("only a list and a choice are", p.fill, "go", {})
  no("more cells than the list has columns", p.fill, "rows", {{1, 2, 3}})
  no("the choices must be a list of 1 to 100 names", p.fill, "to", {})
  no("the player does not work", p.on, "said", function() end)
  no("never greyed", p.enable, "box", false)
  no("function expected", p.on, "go", 3)
  p.set("said", "caf\u{e9}\xff")
  set("done", 1))");
    ASSERT_TRUE(p.page());
    EXPECT_EQ(p.var("done"), 1);
    EXPECT_EQ(control(p, "said").text, "caf??");
}

TEST(lua_controls, an_error_closes_the_page_and_leaves_the_mod_on) {
    auto p = page_run("error", R"(
  set("opened", ss.vars.get("mod.small-trade.opened") + 1)
  p.on("go", function() error("oh") end))",
                      {"key:return", "key:u"});
    ASSERT_TRUE(p.page());
    EXPECT_EQ(p.var("opened"), 2);
    auto first = page_run("error_first", "set('ran', 1); error('at once')");
    EXPECT_EQ(first.walk->screen_name(), "chart");
    EXPECT_EQ(first.var("ran"), 1);
}

TEST(lua_controls, the_calls_work_only_in_the_pages_functions) {
    const auto pack = pack_with("outside_event", R"(
local kept
ss.controls("t", {layout = false, palette = "frame", controls = {}}, function(p) kept = p end)
ss.on("screen_closed", function(e)
  if e.name ~= "controls.t" then return end
  local ok, why = pcall(kept.close)
  ss.vars.set("refused", (not ok and why:find("works only while a function of the page runs", 1, true)) and 1 or 2)
end)
)" + open_with_u);
    played after(pack, "outside_event", keys({"key:u", "key:escape"}));
    EXPECT_EQ(after.var("refused"), 1);
}

TEST(lua_controls, a_request_opens_it_with_what_it_is_given) {
    const auto pack = pack_with("request", R"(
ss.controls("t", {layout = false, palette = "frame", controls = {{kind = "words", id = "w", text = ""}}},
  function(p, args) p.set("w", args.from .. " " .. args.count .. " " .. args.system) end)
ss.on("chart_opened", function() ss.screen.open("controls.t", {from = "quay", count = 3, system = 1}) end)
)");
    played p(pack, "request", keys({}));
    ASSERT_TRUE(p.page());
    EXPECT_EQ(control(p, "w").text, "quay 3 1");
}

TEST(lua_controls, the_scripts_keys_go_over_the_files) {
    const auto pack = pack_with("over", R"(
ss.controls("t", {layout = "order_book", scheme = "ember"}, function(p)
  assert(p.scheme() == "ember"); p.set("note", "x") end)
)" + open_with_u);
    played p(pack, "over", keys({"key:u"}));
    ASSERT_TRUE(p.page());
    EXPECT_EQ(control(p, "note").typed, "x");
}

TEST(lua_controls, a_mistake_in_registering_is_told_and_nothing_of_the_script_runs) {
    for (const auto& [script, words] : std::vector<std::pair<std::string, std::string>>{
             {"ss.controls('Bad', function() end)", "1 to 24 lower case letters"},
             {"ss.controls('order_book', function() end)", "already"},
             {"ss.controls('t', {colour = 1}, function() end)", "nothing called 'colour'"},
             {"ss.controls('t', {layout = 3}, function() end)", "'layout' must be the name"},
             {"ss.menu_line('pause_menu', {label = 'T', opens = 'controls.t'})", "never registered"}}) {
        const auto pack = pack_with("mistake", "local ok, why = pcall(function() " + script +
                                                   " end)\nerror('said: ' .. tostring(why))");
        if (words == "never registered")
            std::ofstream(pack / "scripts/wheel.lua") << "local ss = starspeed\n" << script << "\n";
        long_ebb_tests::long_ebb_run run(test_files::temp_root() / "lua_controls_saves_mistake",
                                         pack.string());
        testing::internal::CaptureStderr();
        static_cast<void>(run.start());
        const auto said = testing::internal::GetCapturedStderr();
        EXPECT_NE(said.find(words), std::string::npos) << script << "\n" << said;
    }
}

TEST(lua_controls, the_reader_says_what_is_wrong_and_where) {
    const auto wrong = [](const std::string& controls, const std::string& words,
                          const std::string& more = "") {
        const auto got = read(controls, more);
        ASSERT_FALSE(got) << controls;
        EXPECT_NE(got.error().message.find(words), std::string::npos) << got.error().message;
        EXPECT_NE(got.error().message.find("the page"), std::string::npos) << got.error().message;
    };
    wrong(R"({"kind": "knob"})", "which is one of words, button");
    wrong(R"({"kind": "button", "text": "Go"})", "'id' is needed");
    wrong(R"({"kind": "button", "id": "Go", "text": "Go"})", "1 to 24 lower case");
    wrong(R"({"kind": "button", "id": "go"})", "'text' is needed");
    wrong(R"({"kind": "words", "id": "a", "text": "x"}, {"kind": "words", "id": "a", "text": "y"})",
          "two controls of the page have the id 'a'");
    wrong(R"({"kind": "button", "id": "go", "text": "Go", "low": 1})", "nothing called 'low'");
    wrong(R"({"kind": "words", "text": "x", "tip": "y"})", "shows no tip");
    wrong(R"({"kind": "slider", "id": "s", "text": "S", "low": 5, "high": 5})", "more than 'low'");
    wrong(R"({"kind": "slider", "id": "s", "text": "S", "value": 101})", "from 0 to 100");
    wrong(R"({"kind": "choice", "id": "c", "text": "C", "choices": []})", "list of 1 to 100");
    wrong(R"({"kind": "text_field", "id": "t", "text": "T", "letters": 2, "value": "abc"})",
          "longer than the 2 letters");
    wrong(R"({"kind": "picture", "picture": "none"})", "none");
    wrong(R"({"kind": "picture", "picture": "frame", "cut": [4, 4, 8, 8]})", "does not fit");
    wrong(R"({"kind": "grid", "controls": [{"kind": "panel", "controls": []}]})",
          "holds controls of one line");
    wrong(R"({"kind": "list", "id": "l", "rows": [["a", "b"]]})", "more cells");
    wrong(R"({"kind": "tabs", "id": "t", "tabs": []})", "1 to 12 tabs");
    wrong(R"({"kind": "words", "text": "x", "at": [0, 0, 0, 5]})", "'at' must be");
    wrong("", "no colour scheme", R"("scheme": "mauve", )");
    wrong("", "'area' must be", R"("area": [600, 0, 100, 100], )");
    wrong("", "no skin file layouts/control_skins/none.json", R"("skin": "none", )");
    wrong("", "a skin file's name", R"("skin": "../x", )");
    std::string deep, close;
    for (int i = 0; i < 20; ++i)
        deep += R"({"kind": "column", "controls": [)", close += "]}";
    wrong(deep + close, "16 deep");
    std::string many;
    for (int i = 0; i < 501; ++i)
        many += std::string(i ? "," : "") + R"({"kind": "words", "text": "x"})";
    wrong(many, "more than 500 controls");
    EXPECT_TRUE(read(R"({"kind": "column", "controls": {}}, {"kind": "list", "id": "l"})"));
}

TEST(lua_controls, the_order_book_is_kept_in_the_saved_game_and_replays_the_same) {
    // (Glassware chosen, eight wanted; then left, and opened again.)
    const auto keyed = keys({"key:w", "key:down", "key:down", "key:return", "key:down", "key:down",
                             "key:down", "key:down", "key:right", "key:right", "key:right",
                             "key:right", "key:right", "key:right", "key:right", "key:right",
                             "key:escape", "key:w"});
    std::vector<std::uint64_t> states;
    for (int i = 0; i < 2; ++i) {
        played p(example, "book_" + std::to_string(i), keyed);
        ASSERT_TRUE(p.page());
        EXPECT_EQ(control(p, "goods").rows.at(1).cells, (std::vector<std::string>{"Glassware", "4", "8"}));
        EXPECT_EQ(control(p, "short").text, "Still to buy: 4");
        states.push_back(p.run.game->state_hash());
        const auto file = test_files::temp_root() / "lua_controls_book.json";
        ASSERT_TRUE(p.run.game->save_to(file));
        EXPECT_NE(text_of(file).find("\"wanted\""), std::string::npos);
        played other(example, "book_loaded", keys({}));
        const auto loaded = other.run.game->load_from(file);
        ASSERT_TRUE(loaded) << loaded.error().message;
        std::string why;
        auto page = other.run.game->make_control_page("order_book", {}, why);
        ASSERT_NE(page, nullptr) << why;
        auto& read = dynamic_cast<screens::control_page_screen&>(*page).page();
        EXPECT_EQ(read.find("goods")->rows.at(1).cells.at(2), "8");
    }
    EXPECT_EQ(states[0], states[1]);
}
