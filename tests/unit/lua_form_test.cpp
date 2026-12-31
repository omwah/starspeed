// The scripts' forms (`ss.page`, `kind = "form"`), through small-trade copied: the page made anew
// after each change, what the player worked told to the script, the focus kept, pages opened from
// one another; what is refused, in words; the order book played, kept in the saved game and
// replayed the same.
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/form_json.h"
#include "games/common/screens/form_view.h"
#include "games/common/screens/mod_page.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/control_skin.h"
#include "games/common/ui/controls.h"
#include "games/common/ui/ui.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "input/recording.h"
#include "render/indexed_renderer.h"
#include "temp_root.h"

#include <algorithm>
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

/// Writes a picture in full colour: opaque and red, but for its left column, which is clear.
void write_full_colour(const fs::path& file, int width, int height) {
    content::image image;
    image.width = width, image.height = height;
    image.format = content::pixel_format::rgba8;
    for (int i = 0; i < width * height; ++i)
        for (const int byte : {200, 40, 30, i % width == 0 ? 0 : 255})
            image.pixels.push_back(static_cast<std::uint8_t>(byte));
    const auto png = formats::encode_png(image);
    ASSERT_TRUE(png);
    std::ofstream(file, std::ios::binary)
        .write(reinterpret_cast<const char*>(png->data()),
               static_cast<std::streamsize>(png->size()));
}

/// The form of `script`, with pictures/full.png (12 by 8, in full colour) in the pack.
played run_with_full(const std::string& name, const std::string& script) {
    const auto dir = pack_with(name, script);
    write_full_colour(dir / "pictures/full.png", 12, 8);
    return played(dir, name, keys({"key:u"}));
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
    const auto said =
        testing::internal::GetCapturedStderr() + testing::internal::GetCapturedStdout();
    EXPECT_EQ(p.form(), nullptr) << said;
    EXPECT_NE(said.find("switched off"), std::string::npos) << said;
    return said;
}

} // namespace

TEST(lua_form, each_change_is_told_and_the_page_is_made_anew_from_the_scripts_own_state) {
    auto p = run_form(
        "changes",
        form_of(R"(
  {button = "Go", choose = function(...) set("went", 1 + select("#", ...)) end},
  {toggle = "Lamp", value = lamp, change = function(on) lamp = on; set("lamp", on and 2 or 1) end},
  {slider = "Sail", min = 0, max = 10, step = 2, value = sail, change = function(n) sail = n end},
  {choice = "To", choices = {"Quay", "Ember", "Wick"}, value = to, change = function(n) to = n end},
  {words = "Sail " .. sail})",
                "local lamp, sail, to = true, 4, 3"),
        {"key:return", "key:down", "key:return", "key:down", "key:right", "key:down", "key:right"});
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
    auto p = run_form("kept", form_of(R"(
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

TEST(lua_form, how_on_and_off_are_drawn_is_the_skins_the_pages_or_the_items) {
    const auto styles = [](const std::string& more) {
        auto p = run_form("styles", form_of(R"({toggle = "Plain"},
  {toggle = "Own", style = "switch"})",
                                            "", more));
        std::pair<ui::toggle_style, ui::toggle_style> got{};
        if (const auto* const form = p.form()) {
            got.first = form->controls().find("toggle:Plain")->style;
            got.second = form->controls().find("toggle:Own")->style;
        } else {
            ADD_FAILURE() << more;
        }
        return got;
    };
    using enum ui::toggle_style;
    EXPECT_EQ(styles(""), (std::pair{check, toggle_switch}));
    EXPECT_EQ(styles("skin = {toggles = 'pair'},"), (std::pair{pair, toggle_switch}));
    EXPECT_EQ(styles("skin = {toggles = 'pair'}, toggles = 'check',"),
              (std::pair{check, toggle_switch}));
    for (const auto& script : {form_of("{toggle = 'x', style = 'lever'}"),
                               form_of("{words = 'x'}", "", "toggles = 'lever',"),
                               form_of("{words = 'x'}", "", "skin = {toggles = 'lever'},")})
        EXPECT_NE(refusal(script).find("there is no style of on and off called 'lever'. The styles "
                                       "are check (a check box), switch"),
                  std::string::npos)
            << script;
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

TEST(lua_form,
     text_is_typed_a_letter_at_a_time_and_the_opening_key_closes_only_when_none_is_typed) {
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
    auto left =
        run_form("left", form_of(items, "local total = 1" + next), {"key:down", "key:return"});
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
    auto p = run_form("over_file",
                      form_of("{words = 'x'}", "", "layout = 'order_book', scheme = 'ember',"));
    EXPECT_EQ(scheme_of(p), "ember");
    EXPECT_EQ(p.form()->look().area.x, 118);
    auto plain = run_form("no_file", form_of("{words = 'x'}"));
    EXPECT_EQ(scheme_of(plain), "midnight");
    auto changed = run_form("schemes",
                            form_of(R"({button = "Next", choose = function() at = at + 1 end})",
                                    "local at = 1", "scheme = ss.control_schemes()[at].name,"),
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
             {R"({button = "Go", choose = 3})",
              "item 1 (a button \"Go\"): 'choose' must be a function, for example"}})
        EXPECT_NE(refusal(form_of(items)).find("page 'mod.small-trade.t': form: " + words),
                  std::string::npos)
            << words;
    EXPECT_NE(refusal(form_of("{words = 'x'}", "", "scheme = 'mauve',"))
                  .find("no colour scheme called 'mauve'"),
              std::string::npos);
    EXPECT_NE(refusal(form_of("{words = 'x'}", "", "layout = 'none',"))
                  .find("'layout' names the file layouts/controls/none.json, and there is none"),
              std::string::npos);
    EXPECT_NE(
        refusal(form_of("{button = 'Go', choose = function() error('oh') end}"), {"key:return"})
            .find("oh"),
        std::string::npos);
    EXPECT_NE(refusal(form_of("{button = 'Go', choose = function() return 7 end}"), {"key:return"})
                  .find("returns nothing, \"close\" or"),
              std::string::npos);
}

TEST(lua_form, a_picture_in_full_colour_is_shown_whole_or_by_its_cut) {
    auto p = run_with_full("full", form_of(R"({picture = "full", id = "all"},
  {picture = "full", cut = {2, 1, 6, 4}, id = "part"})"));
    ASSERT_TRUE(p.form());
    const auto all = item(p, "all"), part = item(p, "part");
    ASSERT_TRUE(all.image && part.image);
    EXPECT_EQ(part.image->format, content::pixel_format::rgba8);
    EXPECT_EQ(std::pair(all.cut.w, all.cut.h), (std::pair{12, 8}));
    EXPECT_EQ(std::pair(part.cut.w, part.cut.h), (std::pair{6, 4}));
    p.walk->picture(); // (drawn)
}

TEST(lua_form, a_backdrop_may_be_in_full_colour_with_no_palette_picture) {
    auto p =
        run_with_full("backdrop", form_of(R"({words = "x"})", "", "skin = {backdrop = 'full'},"));
    ASSERT_TRUE(p.form());
    p.walk->picture(); // (drawn)
}

TEST(lua_form, a_palette_that_names_a_picture_in_full_colour_is_the_games_own) {
    const auto palette_of = [](const std::string& named) {
        auto script = form_of(R"({words = "x"})", "", "scheme = 'ember',");
        const std::string was = "palette = 'frame', ";
        script.replace(script.find(was), was.size(), named);
        auto p = run_with_full("palette", script);
        const auto* const form = p.form();
        EXPECT_TRUE(form) << named;
        return form ? *form->look().palette->pal : content::palette{};
    };
    EXPECT_EQ(palette_of("palette = 'full', ").colors, palette_of("").colors);
}

TEST(lua_form, a_picture_that_cannot_be_shown_ends_the_page_and_not_the_script) {
    const std::vector<std::string> forms{
        form_of(R"({picture = "nowhere"})"),
        form_of(R"({words = "x"})", "", "skin = {backdrop = 'frame', full_colour = 'frame'},"),
        form_of(R"({words = "x"})", "", "skin = {backdrop = 'frame', full_colour = 'nowhere'},"),
    };
    for (const auto& script : forms) {
        testing::internal::CaptureStderr();
        testing::internal::CaptureStdout();
        auto p = run_with_full("ended", script);
        const auto said =
            testing::internal::GetCapturedStderr() + testing::internal::GetCapturedStdout();
        EXPECT_EQ(p.form(), nullptr) << script;
        EXPECT_EQ(p.walk->screen_name(), "mod.small-trade.t") << said;
        const auto* const page =
            dynamic_cast<screens::mod_page_screen*>(p.run.session->screens().top());
        ASSERT_TRUE(page);
        EXPECT_FALSE(page->not_shown().empty()) << script;
        EXPECT_NE(said.find(page->not_shown()), std::string::npos) << said;
        EXPECT_EQ(said.find("switched off"), std::string::npos) << said;
    }
}

TEST(lua_form, its_function_draws_no_random_number_and_its_items_functions_may) {
    EXPECT_NE(refusal(form_of("{words = ss.random(6)}")).find("drew a random number"),
              std::string::npos);
    auto p = run_form("random",
                      form_of(R"({words = drawn},
      {button = "Draw", choose = function() drawn = ss.random(6) end})",
                              "local drawn = 9"),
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
             {R"({"row": [], "colour": 5})", "'colour' is the colour of an item's words"},
             {R"({"button": "x", "value_colour": 5})", "'value_colour' is only for a toggle"},
             {R"({"words": "x", "colour": 300})", "'colour'"},
             {R"({"list": [[{"text": "a", "color": 5}]]})", "there is nothing called 'color'"},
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

TEST(lua_form, words_rows_cells_and_tabs_have_colours_of_their_own) {
    auto p = run_form("colours", form_of(R"(
  {words = "a", id = "a", colour = {1, 2, 3}},
  {slider = "s", min = 0, max = 3, colour = 40, value_colour = {4, 5, 6}},
  {tabs = {{text = "x", items = {}, colour = 41}, {text = "y", items = {}}}, id = "t", colour = 42},
  {list = {"plain", {cells = {"b", {text = "c", colour = {7, 8, 9}}}, colour = 43}, {"d", 5}},
   columns = {{text = "One"}, {text = "Two", colour = 44}}, id = "l", colour = 45})"));
    ASSERT_TRUE(p.form());
    EXPECT_EQ(item(p, "a").options.colour, ui::own_colour({1, 2, 3}));
    EXPECT_EQ(item(p, "slider:s").options.value_colour, ui::own_colour({4, 5, 6}));
    // The most particular colour given is the one laid out.
    const auto parts = [&](std::string_view id) {
        const auto* const c = p.form()->controls().find(id);
        EXPECT_NE(c, nullptr) << id;
        return c ? c->node->options.part_colours : std::vector<int>{};
    };
    EXPECT_EQ(parts("t"), (std::vector<int>{41, -1}));
    EXPECT_EQ(parts("l/1"), (std::vector<int>{-1, 44}));
    EXPECT_EQ(parts("l/2"), (std::vector<int>{43, ui::own_colour({7, 8, 9})}));
    EXPECT_EQ(parts("l/3"), (std::vector<int>{-1, 44}));
}

TEST(lua_form, tabs_with_a_place_and_nothing_under_them_take_a_click_on_the_whole_of_it) {
    auto p = run_form("tabs_place", form_of(R"(
  {tabs = {{text = "", items = {}}, {text = "", items = {}}, {text = "", items = {}}}, id = "t",
   at = {30, 20, 300, 60}, value = open, change = function(n) open = n end},
  {words = "page " .. open, id = "w", at = {30, 100, 300, 30}})",
                                            "local open = 1"));
    ASSERT_TRUE(p.form());
    auto& s = *p.run.session;
    const auto* const strip = p.form()->controls().find("t");
    ASSERT_NE(strip, nullptr);
    const auto at = strip->area;
    EXPECT_EQ(at.w, 300);
    EXPECT_EQ(at.h, 60);
    const auto click = [&](int x, int y) {
        // (From the strip's own corner. The pointer is in pixels, of which this space has two to a
        // unit.)
        x = 2 * (at.x + x);
        y = 2 * (at.y + y);
        s.feed({input::input_event::kind::pointer, {}, false, x, y});
        s.tick();
        s.tap("mouse:left");
        s.tick();
        return p.form() ? item(p, "w").text : std::string("(closed)");
    };
    EXPECT_EQ(click(250, 57), "page 3") << "near the foot of the last";
    EXPECT_EQ(click(150, 30), "page 2");
    EXPECT_EQ(click(50, 61), "page 2") << "below them";
}

TEST(lua_form, a_form_that_holds_keeps_escape_for_the_pause_menu) {
    const std::string line = "ss.menu_line('pause_menu', {label = 'Log', opens = 't'})\n";
    for (const bool holds : {true, false}) {
        SCOPED_TRACE(holds);
        auto p =
            run_form("hold", form_of("{button = 'Go'}", "", holds ? "hold = true," : "") + line);
        ASSERT_TRUE(p.form());
        auto& s = *p.run.session;
        const auto depth = s.screens().size();
        s.tap("key:escape");
        if (!holds) {
            EXPECT_EQ(s.screens().size(), depth - 1);
            continue;
        }
        ASSERT_EQ(s.screens().top()->name(), "pause_menu");
        EXPECT_EQ(s.screens().size(), depth + 1);
        EXPECT_FALSE(
            dynamic_cast<screens::cockpit_menu_screen&>(*s.screens().top()).items().at(2).dim)
            << "a game may be loaded";
        s.tap("key:escape");
        s.tick();
        ASSERT_TRUE(p.form()) << "the menu closed, the page is as it was";
        // Opened from the menu's own line it is left by Escape: no second menu over the first.
        s.tap("key:escape");
        auto* const menu = dynamic_cast<screens::cockpit_menu_screen*>(s.screens().top());
        ASSERT_TRUE(menu);
        s.tap("key:up"); // (round to the last line, which is the script's)
        ASSERT_EQ(menu->items().at(menu->selected()).label, "Log");
        s.tap("key:return");
        s.tick();
        ASSERT_EQ(s.screens().size(), depth + 2);
        s.tap("key:escape");
        EXPECT_EQ(s.screens().top(), menu);
        // The key that opened the page closes it.
        s.tap("key:escape");
        s.tick();
        ASSERT_TRUE(p.form());
        s.tap("key:u");
        EXPECT_EQ(s.screens().size(), depth - 1);
    }
}

TEST(lua_form, the_pause_menu_over_a_form_opened_in_a_fight_loads_no_game) {
    // (A page's key works in a fight too, where the cockpit's own menu refuses to load.)
    const auto dir = test_files::temp_root() / "lua_form_hold_in_a_fight";
    fs::remove_all(dir);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", dir,
             fs::copy_options::recursive);
    std::ofstream(dir / "scripts/raiders.lua", std::ios::app) << R"(
starspeed.page("t", function() return {kind = "form", hold = true, items = {{button = "Go"}}} end)
starspeed.register_action("mod.small-flight.t", {"key:u"}, "chart", "t")
)";
    auto recording = text_of(dir / "recordings/fight.input");
    recording.erase(recording.find("1200 down"));
    played p(dir, "hold_in_a_fight", recording + "1200 end\n");
    ASSERT_TRUE(p.walk);
    auto& s = *p.run.session;
    const auto* const cockpit = dynamic_cast<screens::combat_screen*>(s.screens().top());
    ASSERT_TRUE(cockpit) << p.walk->screen_name();
    ASSERT_TRUE(cockpit->holds_a_fight());
    s.tap("key:u");
    s.tick();
    ASSERT_TRUE(p.form());
    s.tap("key:escape");
    s.tick();
    const auto* const menu = dynamic_cast<screens::cockpit_menu_screen*>(s.screens().top());
    ASSERT_TRUE(menu);
    EXPECT_EQ(menu->items().at(2).label, "Load game");
    EXPECT_TRUE(menu->items().at(2).dim);
    s.tap("key:down");
    s.tap("key:down");
    s.tap("key:return");
    s.tick();
    EXPECT_EQ(s.screens().top(), menu) << "no dialog opens";
    EXPECT_FALSE(menu->note().empty());
}

namespace {

/// What the Pause menu says of its greyed "Save game", chosen all the same (it is on top).
std::string why_not_saved(games::session& s) {
    const auto* const menu = dynamic_cast<screens::cockpit_menu_screen*>(s.screens().top());
    if (!menu || menu->items().size() < 2 || menu->items()[1].label != "Save game" ||
        !menu->items()[1].dim)
        return "(no greyed line)";
    s.tap("key:down");
    s.tap("key:return");
    s.tick();
    return s.screens().top() == menu ? menu->note() : "(gone)";
}

} // namespace

TEST(lua_form, the_pause_menu_over_a_form_says_why_no_game_is_saved_there) {
    const std::string page = "No game is saved while this page is open.";
    // (small-trade is saved on the chart; the second is saved in rooms alone, which is its own
    // rule.)
    for (const bool chart : {true, false}) {
        SCOPED_TRACE(chart);
        const auto dir = pack_with(chart ? "why_page" : "why_rule",
                                   form_of("{button = 'Go'}", "", "hold = true,"));
        if (!chart)
            std::ofstream(dir / "rules/saving.json") << R"({"checkpoints": ["room"]})";
        played p(dir, chart ? "why_page" : "why_rule", keys({"key:u"}));
        ASSERT_TRUE(p.form());
        p.run.session->tap("key:escape");
        EXPECT_EQ(why_not_saved(*p.run.session), chart ? page : "Not while a fleet is closing.");
    }
    // Over a room that could itself be saved, and over one that could not.
    for (const bool saved : {true, false}) {
        SCOPED_TRACE(saved);
        const auto dir = pack_with(saved ? "why_room" : "why_no_room",
                                   form_of("{button = 'Go'}", "", "hold = true,") +
                                       "ss.room('plain', {set = false}, function(r) end)\n");
        std::ofstream(dir / "rules/saving.json")
            << (saved
                    ? R"({"checkpoints": ["chart"], "inside": {"room": "chart"}, "refusal": "NOT HERE"})"
                    : R"({"checkpoints": ["chart"], "refusal": "NOT HERE"})");
        played p(dir, saved ? "why_room" : "why_no_room", keys({}));
        ASSERT_TRUE(p.walk);
        std::string why;
        auto room = p.run.game->make_room("plain", "", why);
        ASSERT_TRUE(room) << why;
        auto& s = *p.run.session;
        s.screens().push(std::move(room));
        ASSERT_TRUE(p.walk->run_ticks(5));
        for (auto& made : p.run.game->mod_pages())
            if (made->name() == "mod.small-trade.t")
                s.screens().push(std::move(made));
        s.tick();
        ASSERT_TRUE(p.form()) << p.walk->screen_name();
        s.tap("key:escape");
        EXPECT_EQ(why_not_saved(s), saved ? page : "NOT HERE");
    }
}

TEST(lua_form, what_does_not_fit_on_the_page_is_told) {
    const auto beyond = [](const std::string& name, const std::string& items) {
        auto p = run_form(name, form_of(items));
        std::string out;
        if (p.form())
            for (const auto& line :
                 p.form()->beyond(p.run.session->renderer(), p.run.session->font()))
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
    const auto keyed =
        keys({"key:w", "key:down", "key:down", "key:return", "key:down", "key:down", "key:down",
              "key:down", "key:right", "key:right", "key:right", "key:right", "key:right",
              "key:right", "key:right", "key:right", "key:escape", "key:w"});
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

namespace {

/// The page "next", a form of one button, which does `does` and closes.
std::string next_page(const std::string& does) {
    return "\nss.page('next', function() return {kind = 'form', palette = 'frame', items = {\n"
           "{button = 'Add', choose = function() " +
           does + "; return 'close' end}}} end)\n";
}

/// The form "t" after a page opened over it has closed and `codes` are pressed, drawn after every
/// tick or never: the slider's value and the focus.
std::string after_a_page_closes(bool drawn, const std::string& items, const std::string& first,
                                const std::vector<std::string>& codes) {
    const std::string name = std::string(drawn ? "drawn_" : "undrawn_") + first.substr(4);
    auto p = run_form(name, form_of(items, "local total = 1" + next_page("total = 10")), {first});
    const auto tick = [&] {
        p.walk->tick();
        if (drawn)
            p.walk->picture();
    };
    const auto press = [&](const std::string& code) {
        p.walk->feed({input::input_event::kind::button, code, true, 0, 0});
        tick();
        p.walk->feed({input::input_event::kind::button, code, false, 0, 0});
    };
    EXPECT_EQ(p.walk->screen_name(), "mod.small-trade.next");
    press("key:return");
    EXPECT_EQ(p.walk->screen_name(), "mod.small-trade.t");
    tick(); // (the page is asked anew)
    for (const auto& code : codes)
        press(code);
    tick();
    return p.form() ? std::to_string(item(p, "slider:S").value) + " " + p.form()->controls().focus()
                    : "none";
}

} // namespace

TEST(lua_form, drawing_changes_nothing_after_a_page_opened_over_the_form_has_closed) {
    const std::string opener =
        R"({button = "Open", choose = function() total = 1; return {open = "next"} end},
           {slider = "S", min = 0, max = 20, value = total, change = function(v) total = v end})";
    const std::vector<std::string> moves{"key:down", "key:right"};
    EXPECT_EQ(after_a_page_closes(true, opener, "key:return", moves), "11 slider:S");
    EXPECT_EQ(after_a_page_closes(false, opener, "key:return", moves), "11 slider:S");
    const std::string slider = R"({slider = "S", min = 0, max = 20, value = total,
        change = function(v) total = v; if v == 2 then return {open = "next"} end end})";
    EXPECT_EQ(after_a_page_closes(true, slider, "key:right", {"key:right"}), "11 slider:S");
    EXPECT_EQ(after_a_page_closes(false, slider, "key:right", {"key:right"}), "11 slider:S");
}

TEST(lua_form, a_whole_number_a_script_holds_with_a_fraction_is_taken_as_whole) {
    auto p = run_form("floats", form_of(R"({slider = "S", min = 0.0, max = 200 / 2, value = 40 / 2},
      {words = 10 / 2})"));
    ASSERT_TRUE(p.form());
    EXPECT_EQ(item(p, "slider:S").value, 20);
    EXPECT_EQ(item(p, "slider:S").high, 100);
    EXPECT_EQ(p.form()->items().children.back().text, "5");
    EXPECT_NE(refusal(form_of("{slider = 'S', min = 0, max = 5, value = 5 / 2}"))
                  .find("'value' must be a whole number from 0 to 5"),
              std::string::npos);
}

TEST(lua_form, a_name_among_a_lists_entries_is_not_told_as_a_hole) {
    for (const auto& [items, words] : std::vector<std::pair<std::string, std::string>>{
             {R"({"row": {"#1": {"button": "x"}, "foo": 1}})", "an entry called 'foo'"},
             {R"({"choice": "x", "choices": {"#1": "a", "foo": "b"}})", "an entry called 'foo'"},
             {R"({"button": "x", "#1": "y"})", "takes no value without a name, as its entry 1 is"},
             {R"({"list": [{"#1": "a", "#2": "b", "tip": "t"}]})",
              "either a list of words or a table with 'cells'"},
             {R"({"list": ["a"]}, {"list": ["b"]})", "the second list with no 'id'"},
             {R"({"tabs": [{"text": "a", "items": []}]}, {"tabs": [{"text": "b", "items": []}]})",
              "the second strip of tabs with no 'id'"},
             {R"({"slider": "x", "min": 0, "max": 5, "step": 0})", ", for example 1."},
             {R"({"button": "x", "enabled": 1})", "true or false, for example true."}}) {
        const auto said = wrong_with(items);
        EXPECT_NE(said.find(words), std::string::npos) << items << "\n" << said;
        EXPECT_EQ(said.find("#1"), std::string::npos) << said;
        EXPECT_EQ(said.find("is nil"), std::string::npos) << said;
    }
}

namespace {

/// A set of controls worked by hand: a button "Go" over a text field "T".
struct worked_controls {
    render::indexed_renderer renderer;
    content::font font;
    input::bindings bound = ui::default_bindings();
    input::input_state in{bound};
    ui::control_set set;
    bool greyed = false;

    worked_controls() {
        font.first_char = 32, font.glyph_count = 95, font.height = 8, font.fixed_width = 6;
        font.glyphs.assign(95, std::vector<std::uint8_t>(8, 0xF8));
        renderer.begin_frame({640, 360, core::layout_space::pixel_shape::square});
        in.set_space({640, 360, 1});
        lay_out();
        const auto a = set.find("button:Go") ? set.find("button:Go")->area : set.find("Go")->area;
        in.handle({input::input_event::kind::pointer, {}, false, a.x + a.w / 2, a.y + a.h / 2});
        tick();
    }
    void lay_out() {
        ui::control_page page;
        page.button("Go");
        page.text_field("T", "", 8, {.enabled = !greyed});
        set.set(std::move(page), renderer, font, ui::control_skin{}, {0, 0, 640, 360});
    }
    void code(const char* name, bool down) {
        in.handle({input::input_event::kind::button, name, down, 0, 0});
    }
    /// One tick: how many times a button was taken.
    int tick() {
        int taken = 0;
        for (const auto& e : set.handle(in))
            taken += e.what == ui::control_event::kind::chosen;
        in.end_tick();
        lay_out();
        return taken;
    }
};

} // namespace

TEST(controls, a_button_let_go_and_pressed_again_in_one_tick_is_taken_each_time) {
    worked_controls c;
    c.code("mouse:left", true);
    EXPECT_EQ(c.tick(), 0);
    c.code("mouse:left", false);
    c.code("mouse:left", true);
    EXPECT_EQ(c.tick(), 1);
    c.code("mouse:left", false);
    EXPECT_EQ(c.tick(), 1);
}

TEST(controls, the_pointers_own_release_takes_a_button_whatever_else_is_held) {
    worked_controls c;
    c.code("mouse:left", true);
    EXPECT_EQ(c.tick(), 0);
    c.code("key:return", true);
    EXPECT_EQ(c.tick(), 0);
    c.code("mouse:left", false);
    EXPECT_EQ(c.tick(), 1);
    c.code("key:return", false);
    EXPECT_EQ(c.tick(), 0);
    // (A press the game takes from under the player's finger does nothing.)
    c.code("mouse:left", true);
    EXPECT_EQ(c.tick(), 0);
    c.in.ignore_held();
    EXPECT_EQ(c.tick(), 0);
    c.code("mouse:left", false);
    EXPECT_EQ(c.tick(), 0);
}

TEST(controls, a_text_field_greyed_while_typed_in_is_typed_in_no_longer) {
    worked_controls c;
    c.code("key:down", true);
    c.tick();
    c.code("key:down", false);
    c.code("key:return", true);
    c.tick();
    c.code("key:return", false);
    ASSERT_TRUE(c.set.typing());
    c.greyed = true;
    c.lay_out();
    EXPECT_FALSE(c.set.typing());
}

TEST(lua_colours, a_3d_scenes_script_gives_them_as_numbers_or_by_name) {
    const auto dir = test_files::temp_root() / "lua_colours";
    fs::remove_all(dir);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", dir,
             fs::copy_options::recursive);
    std::ofstream(dir / "colours.json")
        << R"({"named_colours": {"gold": [240, 201, 61], "rust": [151, 71, 41]}})";
    std::ofstream(dir / "scripts/raiders.lua", std::ios::app) << R"(
        starspeed.scene3d("tints", { set = false }, function(s)
            s.rect{x = 0, y = 0, w = 20, h = 20, colour = "gold"}
            s.rect{x = 40, y = 0, w = 20, h = 20, colour = {151, 71, 41}}
            s.wait(4)
            s.fade{to = "rust", ticks = 1}
            s.wait(50)
        end)
    )";
    long_ebb_tests::long_ebb_run run(test_files::temp_root() / "lua_colours_saves", dir.string());
    ASSERT_TRUE(run.start());
    std::string why;
    auto scene = run.game->make_scene3d("tints", "{}", why);
    ASSERT_NE(scene, nullptr) << why;
    auto& stack = run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(scene));
    const auto shown = [&run](int x, int y) {
        const auto& p = run.session->draw();
        const auto at = static_cast<std::size_t>(y * p.width + x);
        if (p.format == content::pixel_format::indexed8)
            return p.pal->colors[p.pixels[at]];
        return content::rgb{p.pixels[at * 4], p.pixels[at * 4 + 1], p.pixels[at * 4 + 2]};
    };
    ASSERT_TRUE(run.session->tick());
    ASSERT_TRUE(run.session->tick());
    const int unit = run.session->draw().width / 640;
    EXPECT_EQ(shown(5, 5), (content::rgb{240, 201, 61}));
    EXPECT_EQ(shown(50 * std::max(1, unit), 5), (content::rgb{151, 71, 41}));
    for (int i = 0; i < 20; ++i)
        ASSERT_TRUE(run.session->tick());
    const auto faded = shown(5, 300 * std::max(1, unit));
    EXPECT_NEAR(faded.r, 151, 2);
    EXPECT_NEAR(faded.g, 71, 2);
    EXPECT_NEAR(faded.b, 41, 2);
}
