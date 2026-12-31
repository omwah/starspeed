// Sequences and menus a game's files describe: their readers, and the screens that play and show
// them.
#include "games/common/sequence/menu_screen.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "games/common/sequence/sequence_screen.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using games::sequence::align;
using games::sequence::step;

/// A font of one-pixel-wide glyphs for every printable character.
content::font small_font() {
    content::font font;
    font.first_char = 32;
    font.glyph_count = 95;
    font.height = 1;
    font.fixed_width = 1;
    font.glyphs.assign(95, std::vector<std::uint8_t>{0x80});
    return font;
}

/// A session with nothing on display, whose keys are the toolkit's.
games::session new_session() {
    return games::session(small_font(), games::ui::default_bindings());
}

/// A picture of 2x1 in colour 7, whose colours make 7 red.
std::shared_ptr<const content::image> red_picture() {
    auto image = std::make_shared<content::image>();
    image->width = 2;
    image->height = 1;
    image->pixels = {7, 7};
    content::palette pal;
    pal.colors[7] = {255, 0, 0};
    image->pal = pal;
    return image;
}

games::sequence::sequence read(const char* text) {
    auto made = games::sequence::read_sequence(text, "sequences/test.json");
    EXPECT_TRUE(made) << (made ? "" : made.error().message);
    return made ? *made : games::sequence::sequence{};
}

std::string read_text(const std::string& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

TEST(sequence, reads_every_kind_of_step_and_its_space) {
    const auto s = read(R"({"space": [640, 360], "shape": "square", "steps": [
        {"label": "top"}, {"clear": 3}, {"picture": "logo", "x": 10, "y": -2, "colours": false},
        {"text": "HELLO", "x": 320, "y": 20, "colour": 9, "align": "centre"},
        {"sound": "music.title"}, {"wait": 60}, {"input": 0, "then": "top"}, {"jump": "top"}]})");
    EXPECT_EQ(s.space.width, 640);
    EXPECT_EQ(s.space.height, 360);
    EXPECT_EQ(s.space.shape, core::layout_space::pixel_shape::square);
    ASSERT_EQ(s.steps.size(), 8u);
    EXPECT_EQ(s.steps[1].what, step::kind::clear);
    EXPECT_EQ(s.steps[1].number, 3);
    EXPECT_EQ(s.steps[2].name, "logo");
    EXPECT_EQ(s.steps[2].y, -2);
    EXPECT_FALSE(s.steps[2].colours);
    EXPECT_EQ(s.steps[3].place, align::centre);
    EXPECT_EQ(s.steps[3].number, 9);
    EXPECT_EQ(s.steps[4].name, "music.title");
    EXPECT_EQ(s.steps[5].number, 60);
    EXPECT_EQ(s.steps[6].then, "top");
    EXPECT_EQ(s.label_at("top"), 0u);
    EXPECT_EQ(s.pictures(), std::vector<std::string>{"logo"});
    // (Without a space, the original games' own.)
    EXPECT_EQ(read(R"({"steps": []})").space, core::layout_space{});
}

TEST(sequence, refuses_what_it_does_not_know_naming_the_file_and_the_step) {
    struct bad_case {
        const char* text;
        const char* said;
    };
    for (const auto& [text, said] : std::vector<bad_case>{
             {R"({"steps": [{"wait": 1, "colour": 2}]})",
              "step 1: there is nothing called 'colour'"},
             {R"({"steps": [{"wait": 1}, {"wait": 1, "text": "x"}]})",
              "step 2: a step must have one"},
             {R"({"steps": [{"jump": "nowhere"}]})", "step 1: there is no label 'nowhere'"},
             {R"({"steps": [{"input": 0, "then": "x"}]})", "there is no label 'x'"},
             {R"({"steps": [{"label": "a"}, {"label": "a"}]})", "there is already a label 'a'"},
             {R"({"steps": [{"wait": -1}]})", "'wait' must be a whole number"},
             {R"({"steps": [{"clear": 256}]})", "'clear' must be a colour"},
             {R"({"steps": [{"text": "x", "x": 18446744073709551615}]})",
              "'x' must be a whole number from -4096 to 4096"},
             {R"({"steps": [{"picture": "../x"}]})", "'picture' must be a plain name"},
             {R"({"steps": [{"text": "x", "align": "middle"}]})", "'align' must be"},
             {R"({"space": [8, 200], "steps": []})", "'space' must be two whole numbers"},
             {R"({"shape": "round", "steps": []})", "'shape' must be"},
             {R"({"steps": [], "music": 1})", "there is nothing called 'music'"},
             {R"({"steps": {}})", "'steps' must be a list"},
             {"not json", "is not JSON"}}) {
        const auto made = games::sequence::read_sequence(text, "sequences/test.json");
        ASSERT_FALSE(made) << text;
        EXPECT_NE(made.error().message.find("sequences/test.json: "), std::string::npos)
            << made.error().message;
        EXPECT_NE(made.error().message.find(said), std::string::npos) << made.error().message;
    }
}

TEST(sequence_screen, holds_a_wait_for_its_ticks_and_ends_after_its_last_step) {
    auto session = new_session();
    auto screen = std::make_unique<games::sequence::sequence_screen>(
        "sequence.test",
        read(R"({"steps": [{"text": "A", "x": 1, "y": 2}, {"wait": 3}, {"clear": 5}]})"), nullptr);
    auto* const playing = screen.get();
    session.screens().push(std::make_unique<games::sequence::sequence_screen>(
        "under", read(R"({"steps": [{"input": 0}]})"), nullptr));
    session.screens().push(std::move(screen));
    for (int tick = 0; tick < 3; ++tick) {
        session.tick();
        ASSERT_EQ(session.screens().top(), playing) << tick;
        ASSERT_EQ(playing->shown().size(), 1u);
        EXPECT_EQ(playing->shown()[0].words, "A");
    }
    session.tick(); // (the wait is over: the page is cleared, and the steps are over)
    ASSERT_EQ(session.screens().size(), 1u);
    EXPECT_EQ(session.screens().top()->name(), "under");
}

TEST(sequence_screen, a_key_goes_where_the_step_says_and_time_running_out_goes_on) {
    const char* steps = R"({"steps": [
        {"input": 2, "then": "pressed"}, {"text": "TIMED OUT"}, {"input": 0, "then": "end"},
        {"label": "pressed"}, {"text": "PRESSED"}, {"input": 0}, {"label": "end"}]})";
    {
        auto session = new_session();
        session.screens().push(
            std::make_unique<games::sequence::sequence_screen>("s", read(steps), nullptr));
        auto* const s = static_cast<games::sequence::sequence_screen*>(session.screens().top());
        session.tick();
        session.tap("key:x");
        ASSERT_EQ(s->shown().size(), 1u);
        EXPECT_EQ(s->shown()[0].words, "PRESSED");
    }
    {
        auto session = new_session();
        session.screens().push(
            std::make_unique<games::sequence::sequence_screen>("s", read(steps), nullptr));
        auto* const s = static_cast<games::sequence::sequence_screen*>(session.screens().top());
        for (int tick = 0; tick < 3; ++tick)
            session.tick();
        ASSERT_EQ(s->shown().size(), 1u);
        EXPECT_EQ(s->shown()[0].words, "TIMED OUT");
        session.tap("key:x"); // (a step that waits for a key with no time goes where it says)
        EXPECT_TRUE(session.screens().empty());
    }
}

TEST(sequence_screen, a_loop_with_no_wait_does_not_hold_the_program) {
    auto session = new_session();
    session.screens().push(std::make_unique<games::sequence::sequence_screen>(
        "s", read(R"({"steps": [{"label": "a"}, {"clear": 1}, {"jump": "a"}]})"), nullptr));
    EXPECT_TRUE(session.tick());
    EXPECT_FALSE(session.screens().empty());
}

/// A screen that stays a given number of ticks, then goes.
class ticks_then_gone final : public games::ui::screen {
public:
    ticks_then_gone(std::string name, int ticks) : name_(std::move(name)), left_(ticks) {}
    std::string_view name() const override { return name_; }
    games::ui::screen_action update(games::ui::screen_context&) override {
        return --left_ <= 0 ? games::ui::screen_action::pop() : games::ui::screen_action::none();
    }
    void draw(games::ui::screen_context&) override {}

private:
    std::string name_;
    int left_;
};

TEST(sequence_screen, a_3d_scenes_step_plays_the_scene_over_it_and_goes_on_as_it_ends) {
    const auto s = read(R"({"steps": [{"scene3d": "flyby"}, {"text": "AFTER"}, {"input": 0}]})");
    ASSERT_EQ(s.steps.size(), 3u);
    EXPECT_EQ(s.steps[0].what, step::kind::scene3d);
    EXPECT_EQ(s.steps[0].name, "flyby");
    auto session = new_session();
    std::vector<std::string> asked;
    session.screens().push(std::make_unique<games::sequence::sequence_screen>(
        "s", s, nullptr, [&asked](std::string_view name) {
            asked.emplace_back(name);
            return std::make_unique<ticks_then_gone>("scene3d." + std::string(name), 3);
        }));
    auto* const sequence = static_cast<games::sequence::sequence_screen*>(session.screens().top());
    session.tick();
    EXPECT_EQ(asked, std::vector<std::string>{"flyby"});
    ASSERT_EQ(session.screens().top()->name(), "scene3d.flyby");
    EXPECT_TRUE(sequence->shown().empty()) << "nothing after the step runs while the scene plays";
    for (int tick = 0; tick < 3; ++tick)
        session.tick();
    EXPECT_EQ(session.screens().top(), sequence);
    session.tick();
    ASSERT_EQ(sequence->shown().size(), 1u);
    EXPECT_EQ(sequence->shown()[0].words, "AFTER");
    // (A scene that cannot be played, or none to play it with, is passed over after its tick.)
    for (const bool with_maker : {false, true}) {
        auto other = new_session();
        other.screens().push(std::make_unique<games::sequence::sequence_screen>(
            "s", s, nullptr,
            with_maker ? games::sequence::scene3d_maker(
                             [](std::string_view) { return std::unique_ptr<games::ui::screen>(); })
                       : games::sequence::scene3d_maker()));
        auto* const plain = static_cast<games::sequence::sequence_screen*>(other.screens().top());
        other.tick();
        EXPECT_TRUE(plain->shown().empty());
        other.tick();
        ASSERT_EQ(plain->shown().size(), 1u);
        EXPECT_EQ(plain->shown()[0].words, "AFTER");
    }
    // (A loop through a scene's step takes a tick each time round, and draws nothing endlessly.)
    EXPECT_TRUE(games::sequence::read_sequence(
        R"({"steps": [{"label": "a"}, {"text": "x"}, {"scene3d": "flyby"}, {"jump": "a"}]})",
        "sequences/test.json"));
}

TEST(sequence, a_loop_that_shows_more_each_time_round_without_waiting_is_refused) {
    for (
        const char* text :
        {R"({"steps": [{"label": "a"}, {"text": "X"}, {"jump": "a"}]})",
         R"({"steps": [{"wait": 1}, {"label": "a"}, {"picture": "p"}, {"wait": 0}, {"jump": "a"}]})",
         R"({"steps": [{"jump": "b"}, {"label": "a"}, {"text": "X"}, {"label": "b"},
                        {"jump": "a"}]})"}) {
        const auto made = games::sequence::read_sequence(text, "sequences/test.json");
        ASSERT_FALSE(made) << text;
        EXPECT_NE(made.error().message.find("sequences/test.json: step "), std::string::npos);
        EXPECT_NE(made.error().message.find("a loop that shows more each time round"),
                  std::string::npos)
            << made.error().message;
    }
    // (A loop that clears what it shows, or waits, or a draw outside the loop, is fine.)
    for (const char* text :
         {R"({"steps": [{"label": "a"}, {"clear": 0}, {"text": "X"}, {"jump": "a"}]})",
          R"({"steps": [{"label": "a"}, {"text": "X"}, {"wait": 1}, {"jump": "a"}]})",
          R"({"steps": [{"text": "X"}, {"label": "a"}, {"input": 0, "then": "a"}]})"})
        EXPECT_TRUE(games::sequence::read_sequence(text, "sequences/test.json")) << text;
}

TEST(sequence_screen, shows_no_more_than_its_most_at_once_the_oldest_going_first) {
    auto session = new_session();
    session.screens().push(std::make_unique<games::sequence::sequence_screen>(
        "s",
        read(R"({"steps": [{"text": "FIRST"}, {"label": "a"}, {"text": "X", "x": 1}, {"wait": 1},
                           {"jump": "a"}]})"),
        nullptr));
    const auto* const s = static_cast<games::sequence::sequence_screen*>(session.screens().top());
    constexpr auto most = games::sequence::sequence_screen::most_shown;
    for (std::size_t tick = 0; tick < 2 * most + 10; ++tick)
        session.tick();
    ASSERT_EQ(s->shown().size(), most);
    EXPECT_EQ(s->shown().front().words, "X"); // (the first words have gone)
}

TEST(sequence_screen, backing_out_ends_it_whatever_step_it_is_at) {
    auto session = new_session();
    session.screens().push(std::make_unique<games::sequence::sequence_screen>(
        "under", read(R"({"steps": [{"input": 0}]})"), nullptr));
    session.screens().push(std::make_unique<games::sequence::sequence_screen>(
        "over", read(R"({"steps": [{"wait": 1000}, {"text": "AFTER"}, {"input": 0}]})"), nullptr));
    session.tick();
    session.tap("key:escape");
    ASSERT_EQ(session.screens().size(), 1u);
    EXPECT_EQ(session.screens().top()->name(), "under") << "and the key goes no further";
}

TEST(sequence_screen, draws_its_pictures_in_their_colours_and_its_words_in_its_space) {
    auto session = new_session();
    const auto red = red_picture();
    games::sequence::picture_source pictures = [&](std::string_view name) {
        return name == "red" ? red : nullptr;
    };
    session.screens().push(std::make_unique<games::sequence::sequence_screen>(
        "s",
        read(
            R"({"space": [640, 360], "steps": [{"clear": 4}, {"picture": "red", "x": 600, "y": 300},
              {"picture": "missing"}, {"text": "AB", "x": 320, "y": 10, "colour": 9, "align": "right"},
              {"input": 0}]})"),
        pictures));
    session.tick();
    EXPECT_EQ(session.screens().layout().width, 640);
    const auto& frame = session.draw();
    ASSERT_EQ(frame.width, 640);
    ASSERT_EQ(frame.height, 360);
    const auto at = [&](int x, int y) {
        return frame.pixels[static_cast<std::size_t>(y * frame.width + x)];
    };
    EXPECT_EQ(at(0, 0), 4);
    EXPECT_EQ(at(600, 300), 7);
    EXPECT_EQ(at(601, 300), 7);
    ASSERT_TRUE(frame.pal);
    EXPECT_EQ(frame.pal->colors[7].r, 255); // (the picture's colours are up)
    EXPECT_NE(frame.pal->colors[250], content::rgb{}) << "the toolkit's text stays visible";
    // (Two letters of one pixel and their spacing end at the x the words are put against.)
    EXPECT_EQ(at(318, 10), 9);
    EXPECT_EQ(at(319, 10), 9);
    EXPECT_EQ(at(320, 10), 4);
}

TEST(sequence_screen, a_picture_in_full_colour_is_seen_in_the_nearest_of_256_colours) {
    auto session = new_session();
    const auto red = red_picture();
    auto full = std::make_shared<content::image>();
    full->width = 2, full->height = 1, full->format = content::pixel_format::rgba8;
    full->pixels = {250, 4, 4, 255, 250, 4, 4, 0};
    session.screens().push(std::make_unique<games::sequence::sequence_screen>(
        "s",
        read(R"({"space": [320, 200], "steps": [{"clear": 4}, {"picture": "full", "x": 10, "y": 10},
              {"picture": "red", "x": 60, "y": 30}, {"input": 0}]})"),
        [&](std::string_view name) -> std::shared_ptr<const content::image> {
            return name == "red" ? red : full;
        }));
    session.tick();
    // (Red is the colour of a picture shown after it.)
    for (int i = 0; i < 2; ++i) {
        const auto& frame = session.draw();
        const auto at = [&](int x, int y) {
            return frame.pixels[static_cast<std::size_t>(y * frame.width + x)];
        };
        EXPECT_EQ(at(10, 10), 7);
        EXPECT_EQ(at(11, 10), 4); // (clear)
        EXPECT_EQ(at(60, 30), 7);
    }
}

namespace {

games::sequence::menus read_menus(const char* text) {
    auto made = games::sequence::read_menus(text, "menus.json");
    EXPECT_TRUE(made) << (made ? "" : made.error().message);
    return made ? *made : games::sequence::menus{};
}

} // namespace

TEST(menus, reads_pages_their_places_and_what_each_line_does) {
    const auto m = read_menus(R"({"first": "top", "pages": {
        "top": {"space": [1280, 720], "clear": 2, "background": "back",
                "words": [{"text": "TITLE", "x": 640, "y": 40, "align": "centre"}],
                "lines": {"x": 600, "y": 300, "width": 200, "step": 30},
                "colours": {"text": 1, "dim": 2, "highlight": 3, "highlight_text": 4},
                "choices": [{"label": "New", "action": "new_game", "cluster": 2},
                            {"label": "Load", "action": "load_game"},
                            {"label": "Settings", "action": "settings"},
                            {"label": "More", "action": "menu", "page": "more"},
                            {"label": "Story", "action": "sequence", "sequence": "story"},
                            {"label": "Chart", "action": "screen", "screen": "chart"},
                            {"label": "Quit", "action": "quit"}]},
        "more": {"choices": [{"label": "Back", "action": "back"}], "back": "none"}}})");
    ASSERT_EQ(m.pages.size(), 2u);
    const auto* const top = m.page("top");
    ASSERT_TRUE(top);
    EXPECT_EQ(top->space.width, 1280);
    EXPECT_EQ(top->background, "back");
    EXPECT_EQ(top->words.at(0).place, align::centre);
    EXPECT_EQ(top->step, 30);
    EXPECT_EQ(top->colours.highlight_text, 4);
    ASSERT_EQ(top->choices.size(), 7u);
    EXPECT_EQ(top->choices[0].cluster, 2);
    EXPECT_EQ(top->choices[3].target, "more");
    EXPECT_EQ(top->back, games::sequence::menu_page::backing::quit); // (the first page's way out)
    EXPECT_EQ(m.page("more")->back, games::sequence::menu_page::backing::none);
    using action = games::sequence::menu_choice::action;
    EXPECT_EQ(m.targets(action::sequence), std::vector<std::string>{"story"});
    EXPECT_EQ(m.targets(action::screen), std::vector<std::string>{"chart"});
    EXPECT_EQ(m.pictures(), std::vector<std::string>{"back"});
}

TEST(menus, a_screen_line_may_give_numbers_and_any_line_may_be_locked_until_a_flag) {
    const auto m = read_menus(R"({"pages": {"main_menu": {"choices": [
        {"label": "Fight", "action": "screen", "screen": "practice_fight",
         "with": {"species": 3, "level": 1}, "locked_until": "ebb.beaten",
         "locked_says": "Finish the game"},
        {"label": "Plain", "action": "quit"}]}}})");
    const auto& fight = m.page("main_menu")->choices.at(0);
    EXPECT_EQ(fight.with.at("species"), 3);
    EXPECT_EQ(fight.with.at("level"), 1);
    EXPECT_EQ(fight.locked_until, "ebb.beaten");
    EXPECT_EQ(fight.locked_says, "Finish the game");
    const auto& plain = m.page("main_menu")->choices.at(1);
    EXPECT_TRUE(plain.with.empty());
    EXPECT_TRUE(plain.locked_until.empty());
}

TEST(menus, a_3d_scenes_line_names_its_scene_and_only_it_takes_one) {
    const auto m = read_menus(R"({"pages": {"main_menu": {"choices": [
        {"label": "Watch", "action": "scene3d", "scene3d": "flyby"}]}}})");
    const auto& watch = m.page("main_menu")->choices.at(0);
    EXPECT_EQ(watch.what, games::sequence::menu_choice::action::scene3d);
    EXPECT_EQ(watch.target, "flyby");
    EXPECT_EQ(m.targets(games::sequence::menu_choice::action::scene3d),
              std::vector<std::string>{"flyby"});
    for (const auto& [text, said] : std::vector<std::pair<std::string, std::string>>{
             {R"({"pages": {"m": {"choices": [{"label": "x", "action": "scene3d"}]}}})",
              "'scene3d'"},
             {R"({"pages": {"m": {"choices": [{"label": "x", "action": "quit", "scene3d": "a"}]}}})",
              "the action 'quit' takes no 'scene3d'"},
             {R"({"pages": {"m": {"choices": [{"label": "x", "action": "scene3d", "scene3d": "../a"}]}}})",
              "'scene3d' must be a plain name"}}) {
        const auto made = games::sequence::read_menus(text, "menus.json");
        ASSERT_FALSE(made) << text;
        EXPECT_NE(made.error().message.find(said), std::string::npos) << made.error().message;
    }
}

TEST(menus, refuse_numbers_for_a_line_that_takes_none_and_a_bad_lock) {
    const auto page = [](const char* choice) {
        return std::string(R"({"pages": {"main_menu": {"choices": [)") + choice + "]}}}";
    };
    const std::vector<std::pair<std::string, std::string>> cases{
        {page(R"({"label": "x", "action": "quit", "with": {"a": 1}})"),
         "the action 'quit' takes no 'with'"},
        {page(R"({"label": "x", "action": "screen", "screen": "credits", "with": {"a": 1.5}})"),
         "'a' must be a whole number from -32768 to 32767"},
        {page(R"({"label": "x", "action": "screen", "screen": "credits", "with": {"a": 40000}})"),
         "'a' must be a whole number"},
        {page(R"({"label": "x", "action": "screen", "screen": "credits", "with": {}})"),
         "'with' must be an object of 1 to 8 numbers"},
        {page(R"({"label": "x", "action": "quit", "locked_until": "a b"})"),
         "'locked_until' must be a plain name"},
        {page(R"({"label": "x", "action": "quit", "locked_says": "Win"})"),
         "'locked_says' needs 'locked_until'"},
    };
    for (const auto& [text, said] : cases) {
        const auto made = games::sequence::read_menus(text, "menus.json");
        ASSERT_FALSE(made) << text;
        EXPECT_NE(made.error().message.find(said), std::string::npos) << made.error().message;
    }
}

TEST(menus, refuse_what_they_do_not_know_naming_the_file_and_the_page) {
    struct bad_case {
        const char* text;
        const char* said;
    };
    const auto page = [](const char* choices) {
        return std::string(R"({"pages": {"main_menu": {"choices": [)") + choices + "]}}}";
    };
    const std::vector<std::pair<std::string, std::string>> cases{
        {page(R"({"label": "x", "action": "fly"})"), "'action' must be one of"},
        {page(R"({"label": "x", "action": "quit", "page": "y"})"),
         "page 'main_menu', choice 1: the action 'quit' takes no 'page'"},
        {page(R"({"label": "x", "action": "menu", "page": "nowhere"})"),
         "there is no page 'nowhere'"},
        {page(R"({"label": "x", "action": "menu"})"), "'page' is needed"},
        {page(R"({"label": "x", "action": "quit", "colour": 1})"),
         "there is nothing called 'colour'"},
        {page(R"({"action": "quit"})"), "'label' is needed"},
        {page(""), "'choices' must be a list of 1 to"},
        {R"({"pages": {"other": {"choices": [{"label": "x", "action": "quit"}]}}})",
         "there is no page 'main_menu' to start at"},
        {R"({"pages": {"main_menu": {"choices": [{"label": "x", "action": "quit"}], "back": "x"}}})",
         "'back' must be"},
        {R"({"pages": {"main_menu": {"lines": {"x": 1, "gap": 2}, "choices": []}}})",
         "page 'main_menu', lines: there is nothing called 'gap'"},
        {R"({"pages": {}, "music": 1})", "there is nothing called 'music'"},
        {R"({"pages": {"a b": {}}})", "a page's name must be a plain name"},
    };
    for (const auto& [text, said] : cases) {
        const auto made = games::sequence::read_menus(text, "menus.json");
        ASSERT_FALSE(made) << text;
        EXPECT_EQ(made.error().message.rfind("menus.json: ", 0), 0u) << made.error().message;
        EXPECT_NE(made.error().message.find(said), std::string::npos) << made.error().message;
    }
}

namespace {

/// A page of three lines, the second of which cannot be chosen, at (100, 50), 12 apart.
games::sequence::menu_page three_lines(games::sequence::menu_page::backing back) {
    games::sequence::menu_page page;
    page.name = "test_menu";
    page.space = {640, 360, core::layout_space::pixel_shape::square};
    page.x = 100;
    page.y = 50;
    page.width = 80;
    page.step = 12;
    page.back = back;
    return page;
}

} // namespace

TEST(menu_screen, the_keys_pass_over_a_line_that_cannot_be_chosen_and_choose_another) {
    auto session = new_session();
    std::vector<int> chosen;
    int asked = 0;
    auto lines = [&] {
        ++asked;
        std::vector<games::sequence::live_line> out;
        for (int i = 0; i < 3; ++i)
            out.push_back({{"LINE", i != 1}, [&chosen, i] {
                               chosen.push_back(i);
                               return games::ui::screen_action::none();
                           }});
        return out;
    };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(
        three_lines(games::sequence::menu_page::backing::back), lines, nullptr));
    EXPECT_EQ(session.screens().top()->name(), "test_menu");
    EXPECT_EQ(session.screens().top()->layout().width, 640);
    session.tap("key:down");
    session.tap("key:return");
    EXPECT_EQ(chosen, std::vector<int>{2});
    EXPECT_EQ(asked, 1);
    session.tap("key:escape"); // (backing out of a page that goes back)
    EXPECT_TRUE(session.screens().empty());
}

TEST(menu_screen,
     a_page_that_lays_out_no_lines_has_them_as_buttons_with_their_words_in_the_middle) {
    const auto m = read_menus(R"({"pages": {"main_menu": {
        "space": [640, 360], "shape": "square", "words": [{"text": "TITLE", "x": 20, "y": 20}],
        "buttons": {"x": 40, "y": 60, "width": 200},
        "choices": [{"label": "A", "action": "quit"}, {"label": "B", "action": "quit"},
                    {"label": "C", "action": "quit"}]}}})");
    const auto* const read = m.page("main_menu");
    ASSERT_TRUE(read);
    ASSERT_TRUE(read->buttons);
    auto session = new_session();
    std::vector<int> chosen;
    auto lines = [&] {
        std::vector<games::sequence::live_line> out;
        for (int i = 0; i < 3; ++i)
            out.push_back({{"LINE", i != 1}, [&chosen, i] {
                               chosen.push_back(i);
                               return games::ui::screen_action::none();
                           }});
        return out;
    };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(*read, lines, nullptr));
    auto* const page = static_cast<games::sequence::menu_screen*>(session.screens().top());
    session.draw();
    // The three stand one under another from the panel's top, inside its width.
    std::array<std::pair<int, int>, 3> rows{};
    for (int line = 0; line < 3; ++line) {
        int top = 0, bottom = 0;
        for (int y = 0; y < 360; ++y)
            if (page->line_at(140, y) == line)
                bottom = y, top = top ? top : y;
        EXPECT_GT(top, line ? rows[static_cast<std::size_t>(line - 1)].second : 60) << line;
        EXPECT_GT(bottom, top) << line;
        rows[static_cast<std::size_t>(line)] = {top, bottom};
    }
    EXPECT_FALSE(page->line_at(39, rows[0].first));
    EXPECT_FALSE(page->line_at(241, rows[0].first));
    // The words of the last line, whose button is plain, are as far from its left as its right, and
    // from its top as its bottom.
    const auto shot = session.renderer().snapshot();
    const int scale = shot.width / 640;
    const auto at = [&](int x, int y) {
        return shot.pixels[static_cast<std::size_t>(y * shot.width + x)];
    };
    int button_left = 0, button_right = 0;
    for (int x = 0; x < 640; ++x)
        if (page->line_at(x, rows[2].first) == 2)
            button_right = x, button_left = button_left ? button_left : x;
    const int in = 3 * scale;
    const auto ground = at(button_left * scale + in, rows[2].first * scale + in);
    int left = shot.width, right = 0, top = shot.height, bottom = 0;
    for (int y = rows[2].first * scale + in; y < (rows[2].second + 1) * scale - in; ++y)
        for (int x = button_left * scale + in; x < (button_right + 1) * scale - in; ++x)
            if (at(x, y) != ground)
                left = std::min(left, x), right = std::max(right, x), top = std::min(top, y),
                bottom = std::max(bottom, y);
    ASSERT_LT(left, right);
    EXPECT_NEAR(left + right, (button_left + button_right + 1) * scale, 4 * scale);
    EXPECT_NEAR(top + bottom, (rows[2].first + rows[2].second + 1) * scale, 4 * scale);
    // The keys pass over the line that cannot be chosen, and a click takes only the line it is on.
    session.tap("key:down");
    EXPECT_EQ(page->selected(), 2);
    session.tap("key:return");
    const auto click = [&](int x, int y) {
        using starspeed::input::input_event;
        session.feed({input_event::kind::pointer, {}, false, x, y});
        session.tick();
        session.feed({input_event::kind::button, "mouse:left", true, 0, 0});
        session.tick();
        session.feed({input_event::kind::button, "mouse:left", false, 0, 0});
        session.tick();
    };
    click(140, rows[0].first + 2);
    click(140, rows[1].first + 2);
    click(400, rows[0].first + 2);
    EXPECT_EQ(chosen, (std::vector<int>{2, 0}));
    session.tap("key:escape");
    EXPECT_EQ(session.screens().top()->name(), "quit_prompt");
}

TEST(menu_screen, a_page_has_buttons_or_lines_of_words_and_not_both) {
    const auto told = [](const std::string& more) {
        const auto m =
            games::sequence::read_menus(R"({"pages": {"main_menu": {)" + more +
                                            R"("choices": [{"label": "A", "action": "quit"}]}}})",
                                        "menus.json");
        return m ? std::string() : m.error().message;
    };
    EXPECT_EQ(told(""), "");
    EXPECT_EQ(told(R"("lines": {"align": "centre"}, )"), "");
    EXPECT_NE(told(R"("lines": {"x": 10}, "buttons": {"x": 10}, )").find("one or the other"),
              std::string::npos);
    EXPECT_NE(told(R"("buttons": {"step": 10}, )").find("step"), std::string::npos);
    EXPECT_NE(told(R"("lines": {"align": "right"}, )").find("\"align\": \"centre\""),
              std::string::npos);
}

TEST(menu_screen, words_in_the_middle_of_their_bar_move_across_and_nothing_else_does) {
    auto page = three_lines(games::sequence::menu_page::backing::back);
    const auto lines = [] {
        return std::vector<games::sequence::live_line>{
            {{"LINE", true}, [] { return games::ui::screen_action::none(); }}};
    };
    const auto shown = [&] {
        auto session = new_session();
        session.screens().push(
            std::make_unique<games::sequence::menu_screen>(page, lines, nullptr));
        session.draw();
        return session.renderer().snapshot();
    };
    const auto left = shown();
    page.lines_place = games::sequence::align::centre;
    const auto middle = shown();
    EXPECT_NE(left.pixels, middle.pixels);
    EXPECT_EQ(std::ranges::count(left.pixels, page.colours.highlight_text),
              std::ranges::count(middle.pixels, page.colours.highlight_text));
}

TEST(menu_screen, a_picture_in_full_colour_is_drawn_over_the_page_where_there_is_full_colour) {
    auto under = std::make_shared<content::image>();
    under->width = 640, under->height = 360;
    under->pixels.assign(640 * 360, 7);
    under->pal = content::palette{};
    under->pal->colors[7] = {200, 0, 0};
    auto over = std::make_shared<content::image>();
    over->format = content::pixel_format::rgba8;
    over->width = 2, over->height = 2;
    over->pixels = {0, 90, 0, 255, 0, 90, 0, 255, 0, 90, 0, 255, 0, 90, 0, 255};
    const auto pictures = [&](std::string_view name) -> std::shared_ptr<const content::image> {
        return name == "under" ? under : over;
    };
    auto page = three_lines(games::sequence::menu_page::backing::back);
    page.background = "under";
    page.full_colour = "over";
    games::sequence::menu_screen screen(page, nullptr, pictures);
    const input::bindings bindings;
    const input::input_state input(bindings);
    const auto font = small_font();
    const games::ui::theme colours;
    // The red and green of a corner, at 2 pixels to a unit in full colour and in 256 colours.
    const auto corner = [&](render::renderer& r) {
        games::ui::screen_context ctx{r, input, font, colours};
        screen.draw(ctx);
        const auto& shown = r.screen_image();
        if (shown.format == content::pixel_format::indexed8)
            return std::pair{int{r.palette().colors[shown.pixels.front()].r}, 0};
        return std::pair{int{shown.pixels[0]}, int{shown.pixels[1]}};
    };
    render::two_plane_renderer full(2, page.space);
    EXPECT_EQ(corner(full), (std::pair{0, 90}));
    render::indexed_renderer indexed(page.space);
    EXPECT_EQ(corner(indexed), (std::pair{200, 0}));
}

TEST(menu_screen, a_page_asked_again_after_what_it_opened_has_gone) {
    auto session = new_session();
    int asked = 0;
    auto lines = [&] {
        ++asked;
        return std::vector<games::sequence::live_line>{
            {{"OPEN", true}, [] {
                 return games::ui::screen_action::push(
                     std::make_unique<games::sequence::sequence_screen>(
                         "over", games::sequence::sequence{}, nullptr));
             }}};
    };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(
        three_lines(games::sequence::menu_page::backing::none), lines, nullptr));
    session.tap("key:return");
    EXPECT_EQ(session.screens().top()->name(), "over");
    session.tick(); // (the sequence has no steps: it goes)
    EXPECT_EQ(session.screens().top()->name(), "test_menu");
    session.tick(); // (and the page asks for its lines again)
    EXPECT_EQ(asked, 2);
    session.tap("key:escape"); // (a page whose backing out does nothing)
    EXPECT_EQ(session.screens().size(), 1u);
}

TEST(menu_screen, the_cursor_leaves_a_line_that_can_no_longer_be_chosen) {
    auto session = new_session();
    bool second_open = true;
    auto lines = [&] {
        std::vector<games::sequence::live_line> out;
        out.push_back({{"FIRST", true}, nullptr});
        out.push_back({{"SECOND", second_open}, [&second_open] {
                           second_open = false; // (choosing it closes it, as a load might)
                           return games::ui::screen_action::push(
                               std::make_unique<games::sequence::sequence_screen>(
                                   "over", games::sequence::sequence{}, nullptr));
                       }});
        out.push_back({{"THIRD", true}, nullptr});
        return out;
    };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(
        three_lines(games::sequence::menu_page::backing::none), lines, nullptr));
    auto* const page = static_cast<games::sequence::menu_screen*>(session.screens().top());
    session.tap("key:down");
    session.tap("key:return");
    session.tick(); // (the sequence goes)
    session.tick(); // (and the page is told its lines again)
    ASSERT_EQ(session.screens().top(), page);
    EXPECT_FALSE(page->items()[1].enabled);
    EXPECT_NE(page->selected(), 1);
}

TEST(menu_screen, backing_out_of_the_first_page_asks_whether_to_quit) {
    auto session = new_session();
    auto lines = [] { return std::vector<games::sequence::live_line>{{{"X", true}, nullptr}}; };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(
        three_lines(games::sequence::menu_page::backing::quit), lines, nullptr));
    session.tap("key:escape");
    EXPECT_EQ(session.screens().top()->name(), "quit_prompt");
}

TEST(menu_screen, the_pointer_picks_the_line_it_is_on_in_the_pages_space) {
    auto session = new_session();
    std::vector<int> chosen;
    auto lines = [&] {
        std::vector<games::sequence::live_line> out;
        for (int i = 0; i < 3; ++i)
            out.push_back({{"LINE", i != 1}, [&chosen, i] {
                               chosen.push_back(i);
                               return games::ui::screen_action::none();
                           }});
        return out;
    };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(
        three_lines(games::sequence::menu_page::backing::back), lines, nullptr));
    auto* const page = static_cast<games::sequence::menu_screen*>(session.screens().top());
    EXPECT_EQ(page->line_at(100, 50), 0);
    EXPECT_EQ(page->line_at(100, 74), 2);
    EXPECT_FALSE(page->line_at(100, 90));
    EXPECT_FALSE(page->line_at(300, 50));
    session.draw(); // (the session takes the page's space)
    const auto click = [&](int x, int y) {
        using starspeed::input::input_event;
        session.feed({input_event::kind::pointer, {}, false, x, y});
        session.feed({input_event::kind::button, "mouse:left", true, 0, 0});
        session.feed({input_event::kind::button, "mouse:left", false, 0, 0});
        session.tick();
    };
    click(110, 75); // (the third line)
    click(110, 63); // (the second, which cannot be chosen)
    click(400, 75); // (no line)
    EXPECT_EQ(chosen, std::vector<int>{2});
}

TEST(menu_screen, more_lines_than_the_page_has_room_for_are_scrolled) {
    auto session = new_session();
    std::vector<int> chosen;
    auto lines = [&] {
        std::vector<games::sequence::live_line> out;
        for (int i = 0; i < 40; ++i)
            out.push_back({{"LINE", true}, [&chosen, i] {
                               chosen.push_back(i);
                               return games::ui::screen_action::none();
                           }});
        return out;
    };
    const auto place = three_lines(games::sequence::menu_page::backing::back);
    const int room = place.lines_room();
    ASSERT_GT(room, 5);
    ASSERT_LT(room, 40);
    EXPECT_LE(place.bar_of(room - 1).y, place.space.height);
    EXPECT_GT(place.bar_of(room).y + place.bar_of(room).h, place.space.height);
    session.screens().push(std::make_unique<games::sequence::menu_screen>(place, lines, nullptr));
    auto* const page = static_cast<games::sequence::menu_screen*>(session.screens().top());
    session.draw();
    EXPECT_EQ(page->line_at(100, 50), 0);
    EXPECT_EQ(page->line_at(100, 50 + (room - 1) * 12), room - 1);
    session.tap("mouse:wheel_down");
    EXPECT_EQ(page->line_at(100, 50), 3);
    session.tap("mouse:wheel_up");
    EXPECT_EQ(page->line_at(100, 50), 0);
    // The keys walk past the last line shown, and the line chosen is the one asked for.
    for (int i = page->selected(); i < 39; ++i)
        session.tap("key:down");
    session.tap("key:return");
    EXPECT_EQ(chosen.back(), 39);
    EXPECT_EQ(page->line_at(100, 50), 40 - room);
}

TEST(menu_screen, a_bar_lower_than_the_step_is_the_only_place_the_pointer_picks_its_line) {
    auto session = new_session();
    auto page = three_lines(games::sequence::menu_page::backing::back);
    page.bar_top = 3,
    page.bar_height = 6; // (bars of 6 rows from 3 below each line's top, 12 apart)
    const auto lines = [] {
        std::vector<games::sequence::live_line> out;
        for (int i = 0; i < 3; ++i)
            out.push_back({{"LINE", true}, [] { return games::ui::screen_action::none(); }});
        return out;
    };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(page, lines, nullptr));
    auto* const screen = static_cast<games::sequence::menu_screen*>(session.screens().top());
    for (int line = 0; line < 3; ++line) {
        const auto bar = page.bar_of(line);
        EXPECT_EQ(bar.y, 50 + 12 * line + 3);
        EXPECT_EQ(bar.h, 6);
        EXPECT_FALSE(screen->line_at(100, bar.y - 1)) << "above the bar of line " << line;
        EXPECT_EQ(screen->line_at(100, bar.y), line);
        EXPECT_EQ(screen->line_at(100, bar.y + bar.h - 1), line);
        EXPECT_FALSE(screen->line_at(100, bar.y + bar.h)) << "below the bar of line " << line;
        EXPECT_FALSE(screen->line_at(bar.x - 1, bar.y)) << "left of the bar";
        EXPECT_FALSE(screen->line_at(bar.x + bar.w, bar.y)) << "right of the bar";
    }
    // (Below the last bar, though inside the last line's step: no line.)
    EXPECT_FALSE(screen->line_at(100, 50 + 12 * 2 + 11));
}

TEST(menu_screen, with_no_bar_keys_the_bars_meet_and_the_pointer_picks_as_it_always_did) {
    const auto m = read_menus(R"({"pages": {"main_menu": {
        "lines": {"x": 100, "y": 50, "width": 80, "step": 12},
        "choices": [{"label": "A", "action": "quit"}, {"label": "B", "action": "quit"},
                    {"label": "C", "action": "quit"}]}}})");
    const auto* const read = m.page("main_menu");
    ASSERT_TRUE(read);
    EXPECT_EQ(read->bar_top, -1);
    EXPECT_EQ(read->bar_height, 0);
    for (int line = 0; line < 3; ++line) {
        const auto bar = read->bar_of(line);
        EXPECT_EQ(bar.x, 98);
        EXPECT_EQ(bar.y, 50 + 12 * line - 1);
        EXPECT_EQ(bar.w, 80);
        EXPECT_EQ(bar.h, 12);
    }
    auto session = new_session();
    const auto lines = [] {
        std::vector<games::sequence::live_line> out;
        for (int i = 0; i < 3; ++i)
            out.push_back({{"LINE", true}, [] { return games::ui::screen_action::none(); }});
        return out;
    };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(*read, lines, nullptr));
    auto* const screen = static_cast<games::sequence::menu_screen*>(session.screens().top());
    // Every row from the first bar to the last is some line's, and no other.
    EXPECT_FALSE(screen->line_at(100, 48));
    for (int y = 49; y < 49 + 36; ++y)
        EXPECT_EQ(screen->line_at(100, y), (y - 49) / 12) << y;
    EXPECT_FALSE(screen->line_at(100, 49 + 36));
}

// A page of the menus with a bar lower than the step is pinned by the hashes of its pictures: as it
// opens, with the keys moved down past a line that cannot be chosen, and with the pointer on a
// line. (Pinned before the lines were drawn by the menu box of talk_boxes.h; they must not change.)
TEST(menu_screen, a_page_with_a_bar_draws_the_pinned_pictures) {
    auto session = new_session();
    auto page = three_lines(games::sequence::menu_page::backing::back);
    page.bar_top = 3, page.bar_height = 6;
    page.words.push_back({"WORDS", 20, 20, 250, games::sequence::align::left});
    const auto lines = [] {
        std::vector<games::sequence::live_line> out;
        for (int i = 0; i < 4; ++i)
            out.push_back({{"LINE " + std::to_string(i), i != 1},
                           [] { return games::ui::screen_action::none(); }});
        return out;
    };
    session.screens().push(std::make_unique<games::sequence::menu_screen>(page, lines, nullptr));
    std::vector<std::uint64_t> hashes;
    const auto keep = [&] {
        session.draw();
        const auto f = session.renderer().snapshot();
        std::uint64_t h = 1469598103934665603ull;
        const auto add = [&](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
        add(static_cast<std::uint64_t>(f.width)), add(static_cast<std::uint64_t>(f.height));
        for (const auto p : f.pixels)
            add(p);
        hashes.push_back(h);
    };
    using starspeed::input::input_event;
    session.tick();
    keep();
    for (int i = 0; i < 3; ++i) {
        session.tap("key:down");
        session.tick();
        keep();
    }
    const auto bar = page.bar_of(2);
    for (const auto& to : {std::pair{1, 1}, std::pair{bar.x + 4, bar.y + 1}}) {
        session.feed({input_event::kind::pointer, {}, false, to.first, to.second});
        session.tick();
    }
    keep();
    std::uint64_t all = 1469598103934665603ull;
    std::string said;
    for (const auto h : hashes) {
        all = (all ^ h) * 1099511628211ull;
        said += std::to_string(h) + " ";
    }
    EXPECT_EQ(all, 2025279389022653748ull) << said;
}

TEST(menus, the_bar_keys_are_read_and_refused_when_they_would_be_wrong) {
    const auto with = [](const std::string& lines) {
        return R"({"pages": {"main_menu": {"lines": {"step": 30)" + lines +
               R"(}, "choices": [{"label": "x", "action": "quit"}]}}})";
    };
    const auto set = read_menus(with(R"(, "bar_top": 3, "bar_height": 20)").c_str());
    EXPECT_EQ(set.page("main_menu")->bar_top, 3);
    EXPECT_EQ(set.page("main_menu")->bar_height, 20);
    // A bar as high as the step is allowed (the bars meet), and so is a top above the line.
    EXPECT_TRUE(games::sequence::read_menus(with(R"(, "bar_height": 30)"), "menus.json"));
    EXPECT_TRUE(games::sequence::read_menus(with(R"(, "bar_top": -4)"), "menus.json"));
    const std::vector<std::pair<std::string, std::string>> cases{
        {with(R"(, "bar_height": 31)"), "'bar_height' must not be more than 'step'"},
        {with(R"(, "bar_height": -1)"), "bar_height"},
        {with(R"(, "bar_top": 4097)"), "bar_top"},
        {with(R"(, "bar_top": -4097)"), "bar_top"},
        {with(R"(, "bar_top": 1.5)"), "bar_top"},
        {with(R"(, "bar_height": 2.5)"), "bar_height"},
        {with(R"(, "bar_top": "3")"), "bar_top"},
        {with(R"(, "bar_height": "10")"), "bar_height"},
    };
    for (const auto& [text, said] : cases) {
        const auto made = games::sequence::read_menus(text, "menus.json");
        ASSERT_FALSE(made) << text;
        EXPECT_NE(made.error().message.find(said), std::string::npos) << made.error().message;
    }
}

TEST(menu_screen, centred_words_stand_in_the_middle_of_their_bar) {
    // The first and the last column that the words of the page's second line mark.
    const auto marked = [](bool centred, const std::string& label) {
        auto session = new_session();
        auto page = three_lines(games::sequence::menu_page::backing::back);
        page.lines_place = centred ? games::sequence::align::centre : games::sequence::align::left;
        const auto lines = [label] {
            std::vector<games::sequence::live_line> out;
            for (const auto& words : {std::string("X"), label})
                out.push_back({{words, true}, [] { return games::ui::screen_action::none(); }});
            return out;
        };
        session.screens().push(
            std::make_unique<games::sequence::menu_screen>(page, lines, nullptr));
        session.tick();
        session.draw();
        const auto f = session.renderer().snapshot();
        const auto bar = page.bar_of(1); // (not the chosen line: there is no bar behind its words)
        std::pair<int, int> out{f.width, -1};
        for (int y = bar.y; y < bar.y + bar.h; ++y)
            for (int x = 0; x < f.width; ++x)
                if (f.pixels[static_cast<std::size_t>(y * f.width + x)] != 0)
                    out = {std::min(out.first, x), std::max(out.second, x)};
        return out;
    };
    const auto bar = three_lines(games::sequence::menu_page::backing::back).bar_of(1);
    const auto left = marked(false, "HHH"), middle = marked(true, "HHH");
    ASSERT_GE(left.second, left.first);
    EXPECT_LT(left.first, bar.x + 6);
    EXPECT_EQ(middle.second - middle.first, left.second - left.first) << "the same words";
    EXPECT_NEAR(middle.first - bar.x, bar.x + bar.w - 1 - middle.second, 2);
    // Words with no room in the bar start where they did.
    const std::string longer(100, 'H'); // (a letter of the test font is a unit wide, the bar 80)
    EXPECT_EQ(marked(true, longer), marked(false, longer));
}

TEST(menus, the_words_of_the_lines_are_at_the_left_unless_the_page_centres_them) {
    const auto with = [](const std::string& lines) {
        return R"({"pages": {"main_menu": {"lines": {"step": 30)" + lines +
               R"(}, "choices": [{"label": "x", "action": "quit"}]}}})";
    };
    EXPECT_FALSE(read_menus(with("").c_str()).page("main_menu")->lines_look().centred);
    EXPECT_FALSE(
        read_menus(with(R"(, "align": "left")").c_str()).page("main_menu")->lines_look().centred);
    const auto set = read_menus(with(R"(, "align": "centre")").c_str());
    EXPECT_TRUE(set.page("main_menu")->lines_look().centred);
    for (const char* wrong : {R"("right")", R"("")", "1"}) {
        const auto made =
            games::sequence::read_menus(with(std::string(R"(, "align": )") + wrong), "menus.json");
        ASSERT_FALSE(made) << wrong;
        EXPECT_NE(made.error().message.find("align"), std::string::npos) << made.error().message;
    }
}

TEST(menus, the_schemas_name_every_key_the_readers_know) {
    const std::string root = std::string(STARSPEED_SOURCE_DIR) + "/docs/modding/schemas/";
    const auto seq = nlohmann::json::parse(read_text(root + "sequence.schema.json"));
    for (const char* key : {"space", "shape", "steps"})
        EXPECT_TRUE(seq.at("properties").contains(key)) << key;
    std::string all_steps = seq.at("$defs").dump();
    for (const char* key : {"label", "clear", "picture", "x", "y", "colours", "text", "colour",
                            "align", "sound", "wait", "input", "then", "jump", "scene3d", "room",
                            "entry"})
        EXPECT_NE(all_steps.find(std::string("\"") + key + "\""), std::string::npos) << key;
    const auto menus = nlohmann::json::parse(read_text(root + "menus.schema.json"));
    for (const char* key : {"first", "pages"})
        EXPECT_TRUE(menus.at("properties").contains(key)) << key;
    const auto page = menus.at("$defs").at("page").at("properties");
    for (const char* key :
         {"space", "shape", "clear", "background", "words", "lines", "colours", "choices", "back"})
        EXPECT_TRUE(page.contains(key)) << key;
    for (const char* key : {"x", "y", "width", "step", "bar_top", "bar_height", "align"})
        EXPECT_TRUE(page.at("lines").at("properties").contains(key)) << key;
    const auto choice = menus.at("$defs").at("choice").at("properties");
    for (const char* key :
         {"label", "action", "cluster", "page", "sequence", "screen", "scene3d", "room", "entry"})
        EXPECT_TRUE(choice.contains(key)) << key;
    // And the test pack's files are of the keys the schemas name.
    const auto pack = nlohmann::json::parse(
        read_text(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack/menus.json"));
    for (const auto& [name, each] : pack.at("pages").items())
        for (const auto& [key, value] : each.items())
            EXPECT_TRUE(page.contains(key)) << key;
}
