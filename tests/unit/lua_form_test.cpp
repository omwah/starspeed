// The scripts' forms (`ss.page`, `kind = "form"`), through small-trade copied: the page made anew
// after each change, what the player worked told to the script, the focus kept, pages opened from
// one another; what is refused, in words; the order book played, kept in the saved game and
// replayed the same.
#include "games/common/campaign/campaign.h"
#include "games/common/screens/form_json.h"
#include "games/common/screens/form_view.h"
#include "games/common/screens/mod_page.h"
#include "games/long_ebb/tests/long_ebb_run.h"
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
    const auto dir = test_files::temp_root() / ("lua_form_" + name);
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
        : run(test_files::temp_root() / ("lua_form_saves_" + name), pack.string()) {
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
    const screens::form_view* form() {
        const auto* const page =
            run.session ? dynamic_cast<screens::mod_page_screen*>(run.session->screens().top())
                        : nullptr;
        return page ? page->form() : nullptr;
    }
    std::int64_t var(const std::string& name) {
        const auto& vars = *run.game->mod_variables();
        const auto at = vars.find("mod.small-trade." + name);
        return at == vars.end() ? 0 : at->second;
    }
};

/// The page "t", a form with `items`, which U opens over the chart. `before` is the script's own
/// part, and `more` the form's other keys.
std::string form_of(const std::string& items, const std::string& before = "",
                    const std::string& more = "") {
    return "local function set(n, v) ss.vars.set(n, v) end\n" + before +
           "\nss.page('t', function(arg) set('asked', ss.vars.get('mod.small-trade.asked') + 1)\n"
           "return {kind = 'form', palette = 'frame', " +
           more + " items = {" + items + "}} end)\n" +
           "ss.register_action('mod.small-trade.t', {'key:u'}, 'chart', 't')\n";
}

played run_form(const std::string& name, const std::string& script,
                const std::vector<std::string>& codes = {}) {
    std::vector<std::string> all{"key:u"};
    all.insert(all.end(), codes.begin(), codes.end());
    return played(pack_with(name, script), name, keys(all));
}

screens::form_item item(played& p, std::string_view id) {
    const auto* const form = p.form();
    const auto* const found = form ? form->find(id) : nullptr;
    EXPECT_NE(found, nullptr) << id;
    return found ? *found : screens::form_item{};
}

/// What the terminal is told as the form is opened (and `codes` pressed): it switches the script
/// off, and the page closes.
std::string refusal(const std::string& script, const std::vector<std::string>& codes = {}) {
    testing::internal::CaptureStderr();
    testing::internal::CaptureStdout();
    auto p = run_form("refused", script, codes);
    const auto said = testing::internal::GetCapturedStderr() + testing::internal::GetCapturedStdout();
    EXPECT_EQ(p.form(), nullptr) << said;
    EXPECT_NE(said.find("switched off"), std::string::npos) << said;
    return said;
}

} // namespace

TEST(lua_form, each_change_is_told_and_the_page_is_made_anew_from_the_scripts_own_state) {
    auto p = run_form("changes",
                      form_of(R"(
  {button = "Go", choose = function(...) set("went", 1 + select("#", ...)) end},
  {toggle = "Lamp", value = lamp, change = function(on) lamp = on; set("lamp", on and 2 or 1) end},
  {slider = "Sail", min = 0, max = 10, step = 2, value = sail, change = function(n) sail = n end},
  {choice = "To", choices = {"Quay", "Ember", "Wick"}, value = to, change = function(n) to = n end},
  {words = "Sail " .. sail})",
                              "local lamp, sail, to = true, 4, 3"),
                      {"key:return", "key:down", "key:return", "key:down", "key:right", "key:down",
                       "key:right"});
    ASSERT_TRUE(p.form());
    EXPECT_EQ(p.walk->screen_name(), "mod.small-trade.t");
    EXPECT_EQ(p.var("went"), 1);
    EXPECT_EQ(p.var("lamp"), 1);
    EXPECT_EQ(item(p, "toggle:Lamp").value, 0);
    EXPECT_EQ(item(p, "slider:Sail").value, 6);
    EXPECT_EQ(item(p, "choice:To").value, 0); // (round from the last to the first)
    EXPECT_EQ(p.form()->items().children.back().text, "Sail 6");
    // (Asked as it is shown and after each of the four, and not in between.)
    EXPECT_EQ(p.var("asked"), 5);
    EXPECT_EQ(p.form()->controls().focus(), "choice:To");
}

TEST(lua_form, what_the_script_gives_no_value_of_the_page_keeps_and_what_it_gives_it_decides) {
    auto p = run_form("kept",
                      form_of(R"(
  {toggle = "Kept"},
  {toggle = "Stubborn", value = false, change = function() set("tried", 1) end},
  {tabs = {{text = "One", items = {{words = "1"}}}, {text = "Two", items = {{button = "Deep"}}}}},
  {list = {"a", "b"}, choose = function(row) set("row", row) end})"),
                      {"key:return", "key:down", "key:return", "key:down", "key:right", "key:down",
                       "key:down", "key:down", "key:return", "key:up"});
    ASSERT_TRUE(p.form());
    EXPECT_EQ(item(p, "toggle:Kept").value, 1);
    EXPECT_EQ(p.var("tried"), 1);
    EXPECT_EQ(item(p, "toggle:Stubborn").value, 0);
    EXPECT_EQ(item(p, "tabs:").value, 1);
    EXPECT_NE(p.form()->controls().find("button:Deep"), nullptr);
    EXPECT_EQ(p.var("row"), 2);
    EXPECT_EQ(item(p, "list:").value, 2); // (the row stays marked)
}

TEST(lua_form, the_focus_stays_with_its_item_as_others_come_and_go) {
    auto p = run_form("focus",
                      form_of(R"(
  more and {button = "New"} or false,
  {panel = more and "After" or "Before", items = {
    {button = "Grow", choose = function() more = true end}, {button = "Other"}}})",
                              "local more = false"),
                      {"key:return"});
    ASSERT_TRUE(p.form());
    EXPECT_NE(p.form()->find("button:New"), nullptr);
    EXPECT_TRUE(p.form()->controls().focus().ends_with("/button:Grow"))
        << p.form()->controls().focus();
}

TEST(lua_form, text_is_typed_a_letter_at_a_time_and_the_opening_key_closes_only_when_none_is_typed) {
    const auto script = form_of(R"({text_field = "Note", letters = 8, value = note,
      change = function(text) note = text; set("letters", #text) end})",
                                "local note = ''");
    std::vector<std::string> codes{"key:return", "key:u", "key:_", "key:p", "key:return"};
    auto p = run_form("typing", script, codes);
    ASSERT_TRUE(p.form());
    EXPECT_EQ(p.var("letters"), 3);
    EXPECT_EQ(item(p, "text_field:Note").typed, "u-p");
    codes.emplace_back("key:u");
    auto closed = run_form("typed", script, codes);
    EXPECT_EQ(closed.walk->screen_name(), "chart");
}

TEST(lua_form, a_page_closes_and_opens_others_and_is_asked_again_when_they_are_left) {
    const std::string next = R"(
ss.page("next", function(arg) return {title = "Next", kind = "form", palette = "frame",
  items = {{button = "Add " .. arg, choose = function() total = total + arg; return "close" end}}} end)
)";
    const std::string items = R"({words = "Total " .. total},
  {button = "Open", choose = function() return {open = "next", arg = 4} end},
  {button = "Leave", choose = function() return "close" end})";
    auto over = run_form("over", form_of(items, "local total = 1" + next), {"key:return"});
    ASSERT_TRUE(over.form());
    EXPECT_EQ(over.walk->screen_name(), "mod.small-trade.next");
    EXPECT_EQ(over.form()->items().children.front().text, "Next"); // (the title heads the page)
    auto back = run_form("back", form_of(items, "local total = 1" + next),
                         {"key:down", "key:up", "key:return", "key:return"});
    ASSERT_TRUE(back.form());
    EXPECT_EQ(back.form()->items().children.front().text, "Total 5");
    EXPECT_EQ(back.form()->controls().focus(), "button:Open");
    auto left = run_form("left", form_of(items, "local total = 1" + next),
                         {"key:down", "key:return"});
    EXPECT_EQ(left.walk->screen_name(), "chart");
    auto escaped = run_form("escaped", form_of(items, "local total = 1" + next), {"key:escape"});
    EXPECT_EQ(escaped.walk->screen_name(), "chart");
}

TEST(lua_form, a_greyed_group_or_row_is_passed_over) {
    auto p = run_form("greyed", form_of(R"(
  {row = {{button = "A", choose = function() set("a", 1) end}}, enabled = false, why = "Not while docked."},
  {list = {"one", {cells = "two", enabled = false}, "three"}, choose = function(row) set("row", row) end})"),
                      {"key:down", "key:return"});
    ASSERT_TRUE(p.form());
    EXPECT_EQ(p.var("a"), 0);
    EXPECT_EQ(p.var("row"), 3);
    EXPECT_EQ(p.form()->controls().find("button:A")->why, "Not while docked.");
}

TEST(lua_form, the_look_is_a_files_with_the_pages_own_keys_over_it) {
    const auto scheme_of = [](played& p) {
        return p.form() ? p.form()->look().look.scheme : std::string("(no form)");
    };
    auto p = run_form("over_file", form_of("{words = 'x'}", "", "layout = 'order_book', scheme = 'ember',"));
    EXPECT_EQ(scheme_of(p), "ember");
    EXPECT_EQ(p.form()->look().area.x, 118);
    auto plain = run_form("no_file", form_of("{words = 'x'}"));
    EXPECT_EQ(scheme_of(plain), "midnight");
    auto changed = run_form("schemes", form_of(R"({button = "Next", choose = function() at = at + 1 end})",
                                               "local at = 1",
                                               "scheme = ss.control_schemes()[at].name,"),
                            {"key:return", "key:return"});
    EXPECT_EQ(scheme_of(changed), "lagoon");
    // (With no palette named, the page has the one of the game's own pages.)
    auto bare = run_form("bare", R"(
ss.page("t", function() return {kind = "form", items = {{button = "Go"}}} end)
ss.register_action("mod.small-trade.t", {"key:u"}, "chart", "t"))");
    EXPECT_NE(bare.form(), nullptr);
}

TEST(lua_form, a_mistake_names_the_page_and_the_item_and_switches_the_script_off) {
    for (const auto& [items, words] : std::vector<std::pair<std::string, std::string>>{
             {R"({button = "Go"}, {row = {{button = "Go"}}})",
              "item 2 (a row), its item 1 (a button \"Go\"): it is the same as item 1 (a button "
              "\"Go\")"},
             {R"({slider = "Sail", value = 3})",
              "item 1 (a slider \"Sail\"): a slider needs its range, 'min' and 'max', for example"},
             {R"({words = "x"}, nil, {words = "y"})", "'items': the list has a hole"},
             {R"({button = "Go", choose = 3})", "item 1 (a button \"Go\"): 'choose' must be a function, for example"}})
        EXPECT_NE(refusal(form_of(items)).find("page 'mod.small-trade.t': form: " + words),
                  std::string::npos)
            << words;
    EXPECT_NE(refusal(form_of("{words = 'x'}", "", "scheme = 'mauve',"))
                  .find("no colour scheme called 'mauve'"),
              std::string::npos);
    EXPECT_NE(refusal(form_of("{words = 'x'}", "", "layout = 'none',"))
                  .find("'layout' names the file layouts/controls/none.json, and there is none"),
              std::string::npos);
    EXPECT_NE(refusal(form_of("{button = 'Go', choose = function() error('oh') end}"), {"key:return"})
                  .find("oh"),
              std::string::npos);
    EXPECT_NE(refusal(form_of("{button = 'Go', choose = function() return 7 end}"), {"key:return"})
                  .find("returns nothing, \"close\" or"),
              std::string::npos);
}

TEST(lua_form, its_function_draws_no_random_number_and_its_items_functions_may) {
    EXPECT_NE(refusal(form_of("{words = ss.random(6)}")).find("drew a random number"),
              std::string::npos);
    auto p = run_form("random", form_of(R"({words = drawn},
      {button = "Draw", choose = function() drawn = ss.random(6) end})", "local drawn = 9"),
                      {"key:return"});
    ASSERT_TRUE(p.form());
    EXPECT_NE(p.form()->items().children.front().text, "9");
}

namespace {

/// The items `items` (as JSON) read, or what is wrong with them.
std::string wrong_with(const std::string& items) {
    const auto read = screens::read_form_items(
        nlohmann::json::parse(R"({"kind": "form", "items": [)" + items + "]}"), {640, 360},
        [](std::string_view name) {
            auto image = std::make_shared<content::image>();
            image->width = image->height = 8;
            image->pixels.assign(64, 1);
            image->pal.emplace();
            return name == "frame" ? image : nullptr;
        });
    return read ? std::string() : read.error().message;
}

} // namespace

TEST(lua_form, the_reader_says_what_is_wrong_and_where_in_whole_sentences) {
    for (const auto& [items, words] : std::vector<std::pair<std::string, std::string>>{
             {R"({"knob": "x"})", "an item is a table with one of these keys"},
             {R"("x")", "an item is a table with one of these keys"},
             {R"({"button": "x", "toggle": "y"})", "it is both a button and a toggle"},
             {R"({"button": "x", "id": "Go"})", "1 to 24 lower case"},
             {R"({"button": "x", "id": "a"}, {"button": "y", "id": "a"})",
              "it has the same id as item 1 (a button \"x\"): 'a'"},
             {R"({"button": "x", "min": 1})", "a button has nothing called 'min'. It takes choose"},
             {R"({"words": "x", "tip": "y"})", "shows none"},
             {R"({"words": "x", "enabled": false})", "cannot be greyed"},
             {R"({"button": "x", "look": "loud"})", "'look' can only be \"danger\""},
             {R"({"slider": "x", "min": 5, "max": 5})", "'max' must be more than 'min'"},
             {R"({"slider": "x", "min": 0, "max": 5, "value": 6})", "from 0 to 5"},
             {R"({"choice": "x", "choices": []})", "list of 1 to 100 names"},
             {R"({"choice": "x", "choices": {"#1": "a", "#3": "b"}})", "the list has a hole"},
             {R"({"text_field": "x", "letters": 2, "value": "abc"})", "longer than the 2 letters"},
             {R"({"picture": "none"})", "none"},
             {R"({"picture": "frame", "cut": [4, 4, 8, 8]})", "does not fit"},
             {R"({"grid": [{"panel": "p", "items": []}]})", "a grid holds items of one line each"},
             {R"({"list": [["a", "b"]]})", "more cells than the list has columns"},
             {R"({"list": [{"#1": "a", "#3": "b"}]})", "the list has a hole"},
             {R"({"list": ["a"], "value": 2})", "from 0 to 1"},
             {R"({"tabs": []})", "1 to 12 tabs"},
             {R"({"button": "x", "at": [0, 0, 0, 5]})", "'at' must be"},
             {R"({"button": "x", "at": [600, 0, 100, 20]})", "'at' reaches outside the page"},
             {R"({"button": "x", "width": 20})", "only for an item directly in a row"},
             {R"({"row": [{"slider": "x", "min": 0, "max": 1, "width": "fit"}]})",
              "only for words, a button and a picture"}}) {
        const auto said = wrong_with(items);
        EXPECT_NE(said.find(words), std::string::npos) << items << "\n" << said;
        EXPECT_TRUE(said.ends_with(".") || said.find("from 0 to") != std::string::npos) << said;
    }
    std::string deep = R"({"words": "x"})", many;
    for (int i = 0; i < 20; ++i)
        deep = R"({"column": [)" + deep + "]}";
    EXPECT_NE(wrong_with(deep).find("16 deep"), std::string::npos);
    for (int i = 0; i < 501; ++i)
        many += std::string(i ? "," : "") + R"({"words": "x"})";
    EXPECT_NE(wrong_with(many).find("more than 500 items"), std::string::npos);
    // (A break in a line's words is a space, and `false` stands for an item that is not there.)
    EXPECT_EQ(wrong_with(R"({"column": {}}, false, {"list": {}}, {"button": "a\nb/c"})"), "");
}

TEST(lua_form, what_does_not_fit_on_the_page_is_told) {
    const auto beyond = [](const std::string& name, const std::string& items) {
        auto p = run_form(name, form_of(items));
        std::string out;
        if (p.form())
            for (const auto& line : p.form()->beyond(p.run.session->renderer(), p.run.session->font()))
                out += line + "\n";
        return out;
    };
    EXPECT_EQ(beyond("fits", "{button = 'x'}"), "");
    EXPECT_NE(beyond("wide", "{row = {{button = 'x', width = 900}}}").find("'x' ends"),
              std::string::npos);
    EXPECT_NE(beyond("high", "{tabs = {{text = 'A', items = {}}, {text = 'B', items = {{list = {}, "
                             "lines = 60}, {button = 'low'}}}}}")
                  .find("below the part of the page"),
              std::string::npos);
}

TEST(lua_form, the_order_book_is_kept_in_the_saved_game_and_replays_the_same) {
    // (Glassware chosen, eight wanted; then left, and opened again.)
    const auto keyed = keys({"key:w", "key:down", "key:down", "key:return", "key:down", "key:down",
                             "key:down", "key:down", "key:right", "key:right", "key:right",
                             "key:right", "key:right", "key:right", "key:right", "key:right",
                             "key:escape", "key:w"});
    const auto wanted = [](played& p) { return item(p, "list:").rows.at(1).cells; };
    const std::vector<std::string> row{"Glassware", "4", "8"};
    std::vector<std::uint64_t> states;
    for (int i = 0; i < 2; ++i) {
        played p(example, "book_" + std::to_string(i), keyed);
        ASSERT_TRUE(p.form());
        EXPECT_EQ(wanted(p), row);
        EXPECT_EQ(p.form()->items().children.back().children.front().text, "Still to buy: 4");
        states.push_back(p.run.game->state_hash());
        const auto file = test_files::temp_root() / "lua_form_book.json";
        ASSERT_TRUE(p.run.game->save_to(file));
        EXPECT_NE(text_of(file).find("\"wanted\""), std::string::npos);
        played other(example, "book_loaded", keys({}));
        const auto loaded = other.run.game->load_from(file);
        ASSERT_TRUE(loaded) << loaded.error().message;
        auto pages = other.run.game->mod_pages();
        ASSERT_EQ(pages.size(), 1u);
        EXPECT_EQ(pages.front()->name(), "mod.small-trade.order_book");
        other.run.session->screens().push(std::move(pages.front()));
        EXPECT_TRUE(other.run.session->tick());
        ASSERT_TRUE(other.form());
        EXPECT_EQ(wanted(other), row);
    }
    EXPECT_EQ(states[0], states[1]);
}
