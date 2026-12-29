// The Long Ebb's talks as calls with captions: every word of every speech in two lines at a time,
// the pages and the choices by the keys, a gamepad and the pointer, and the list of what was said.
#include "formats/modern/png.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/supply/talk_layout_json.h"

#include <array>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using games::screens::conversation_screen;

/// Ticks in which a choice taken has taken effect.
constexpr int settle = 20;

/// A new game at the Warden's talk, and any of the four talks after it.
struct caption_game {
    explicit caption_game(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !new_game(*walk) ||
            !warden_page(*walk, *run.session, *run.game) || !walk->run_ticks(6))
            return ::testing::AssertionFailure() << "a new game does not start";
        return talk() ? ::testing::AssertionSuccess() : ::testing::AssertionFailure() << "no talk";
    }
    conversation_screen* talk() {
        return dynamic_cast<conversation_screen*>(run.session->screens().top());
    }
    bool open(int species) {
        if (!leave_the_talk(*walk, *run.session))
            return false;
        games::hooks::screen_args args;
        args.numbers["species"] = species;
        auto screen = run.game->make_named("talk", args);
        if (!screen)
            return false;
        run.session->screens().push(std::move(screen));
        return walk->run_ticks(6) && talk();
    }
    /// Moves the pointer to (x, y), from beside it (the first the pointer is heard of is no move).
    bool point(int x, int y) {
        walk->feed({input::input_event::kind::pointer, {}, false, x + 1, y});
        walk->run_ticks(1);
        walk->feed({input::input_event::kind::pointer, {}, false, x, y});
        return walk->run_ticks(1);
    }
    bool click(const render::rect& at) {
        return point(at.x + at.w / 2, at.y + at.h / 2) && press(*walk, "mouse:left") &&
               walk->run_ticks(settle);
    }
    bool key_and_wait(const char* code) { return press(*walk, code) && walk->run_ticks(settle); }
    void shot(const std::string& name) {
        const char* folder = std::getenv("EBB_CAPTION_SHOTS");
        if (!folder || !*folder)
            return;
        if (const auto png = formats::encode_png(walk->picture()))
            std::ofstream(std::string(folder) + "/" + name + ".png", std::ios::binary)
                .write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size()));
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

games::screens::talk_layout layout_of_the_game() {
    std::ifstream in(game_dir + "/layouts/talk.json", std::ios::binary);
    const auto read = games::supply::talk_layout_from_json(nlohmann::json::parse(in), "talk.json");
    return read ? *read : games::screens::talk_layout{};
}

std::string joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& line : lines)
        out += (out.empty() ? "" : " ") + line;
    return out;
}

std::string without_spaces(std::string s) {
    std::erase(s, ' ');
    return s;
}

struct people {
    int species;
    const char* name;
};
constexpr std::array<people, 4> peoples{{{5, "warden"}, {2, "vellid"}, {3, "orrow"}, {4, "sesh"}}};

} // namespace

TEST(long_ebb_captions, every_word_of_every_speech_is_shown_once_two_lines_to_a_page) {
    SKIP_WITHOUT_LARGE_FILES();
    caption_game game("starspeed_long_ebb_captions_words");
    ASSERT_TRUE(game.begin());
    for (const auto& who : peoples) {
        if (who.species != 5) {
            ASSERT_TRUE(game.open(who.species)) << who.name;
        }
        std::ifstream in(game_dir + "/words/" + who.name + ".json", std::ios::binary);
        const auto nodes = nlohmann::json::parse(in).at("nodes").size();
        std::vector<int> seen;
        std::vector<std::string> states;
        for (const auto& [id, state] : game.talk()->script().states)
            states.push_back(id);
        for (const auto& id : states) {
            // (A state that only leads on ends the talk: it is opened again.)
            if (!game.talk()) {
                ASSERT_TRUE(game.open(who.species)) << who.name;
            }
            auto* const talk = game.talk();
            ASSERT_NE(talk, nullptr) << who.name << ' ' << id;
            talk->jump(id);
            ASSERT_TRUE(game.walk->run_ticks(2));
            if (talk->runner().node() < 0 || talk->caption_lines().empty())
                continue;
            ASSERT_FALSE(talk->transcript().empty());
            EXPECT_EQ(without_spaces(joined(talk->caption_lines())),
                      without_spaces(talk->transcript().back().text))
                << who.name << ' ' << id;
            const int pages = talk->caption_pages();
            EXPECT_EQ(pages, (static_cast<int>(talk->caption_lines().size()) + 1) / 2);
            for (int page = 0; page < pages; ++page) {
                EXPECT_EQ(talk->caption_page(), page) << who.name << ' ' << id;
                if (page + 1 < pages) {
                    ASSERT_TRUE(press(*game.walk, "key:right"));
                }
            }
        }
        EXPECT_GT(nodes, 0u);
    }
}

TEST(long_ebb_captions, the_keys_a_gamepad_and_the_pointer_turn_the_pages_and_reach_the_choices) {
    SKIP_WITHOUT_LARGE_FILES();
    caption_game game("starspeed_long_ebb_captions_keys");
    ASSERT_TRUE(game.begin());
    auto* talk = game.talk();
    ASSERT_GT(talk->caption_pages(), 1) << "the Warden's briefing is long enough to page";
    const auto at_first = talk->runner().current()->id;
    const int count = static_cast<int>(talk->offers().size());
    ASSERT_GT(count, 1);
    game.shot("warden_page_1");

    // Before the last page nothing is chosen: the choosing key turns the page.
    for (const char* code : {"key:return", "key:left", "pad:south", "key:pageup"}) {
        ASSERT_TRUE(game.key_and_wait(code));
        EXPECT_EQ(talk->runner().current()->id, at_first) << code;
    }
    EXPECT_EQ(talk->caption_page(), 0);
    // Down goes the way the arrow beside the count points, by the keys and by the pad.
    for (const char* down : {"key:down", "pad:dpad_down"}) {
        ASSERT_TRUE(game.key_and_wait(down));
        EXPECT_EQ(talk->caption_page(), 1) << down;
        ASSERT_TRUE(game.key_and_wait("key:left"));
        EXPECT_EQ(talk->caption_page(), 0);
    }
    while (talk->caption_page() + 1 < talk->caption_pages())
        ASSERT_TRUE(game.key_and_wait("key:return"));
    EXPECT_EQ(talk->runner().current()->id, at_first);
    game.shot("warden_choices");

    // Every choice is reached by the keys, by the pad and by the pointer.
    for (const auto& [down, up] :
         {std::pair{"key:down", "key:up"}, std::pair{"pad:dpad_down", "pad:dpad_up"}}) {
        std::vector<bool> reached(static_cast<std::size_t>(count));
        for (int k = 0; k < count; ++k) {
            reached[static_cast<std::size_t>(talk->chosen_reply())] = true;
            ASSERT_TRUE(press(*game.walk, down));
        }
        EXPECT_EQ(std::ranges::count(reached, true), count) << down;
        ASSERT_TRUE(press(*game.walk, up));
    }
    for (int k = 0; k < count; ++k) {
        const auto box = talk->choice_box(k);
        ASSERT_TRUE(game.point(box.x + box.w / 2, box.y + box.h / 2));
        EXPECT_EQ(talk->chosen_reply(), k);
    }
    // A click beside the choices takes none.
    ASSERT_TRUE(game.click({20, 900, 2, 2}));
    EXPECT_EQ(talk->runner().current()->id, at_first);

    const auto said = talk->offers()[0];
    ASSERT_TRUE(game.click(talk->choice_box(0)));
    EXPECT_NE(talk->runner().current()->id, at_first);
    ASSERT_GE(talk->transcript().size(), 3u);
    EXPECT_EQ(talk->transcript()[1], (conversation_screen::heard{true, said}));
    EXPECT_FALSE(talk->transcript()[0].reply);
    EXPECT_FALSE(talk->transcript()[2].reply);

    // A click turns a page, and the pad chooses.
    if (talk->caption_pages() > 1) {
        ASSERT_TRUE(game.click({600, 300, 2, 2}));
        EXPECT_EQ(talk->caption_page(), 1);
    }
    while (talk->caption_page() + 1 < talk->caption_pages())
        ASSERT_TRUE(game.key_and_wait("pad:south"));
    const auto state = talk->runner().current()->id;
    ASSERT_TRUE(game.key_and_wait("pad:south"));
    EXPECT_NE(game.talk() ? game.talk()->runner().current()->id : std::string(), state);
}

TEST(long_ebb_captions, the_list_of_what_was_said_opens_over_the_talk_and_closes) {
    SKIP_WITHOUT_LARGE_FILES();
    caption_game game("starspeed_long_ebb_captions_review");
    ASSERT_TRUE(game.begin());
    auto* const talk = game.talk();
    const auto layout = layout_of_the_game();
    ASSERT_TRUE(layout.captions);
    const auto state = talk->runner().current()->id;
    const int page = talk->caption_page();

    ASSERT_TRUE(press(*game.walk, "key:r"));
    EXPECT_TRUE(talk->review_open());
    // Nothing under the list takes a key.
    ASSERT_TRUE(game.key_and_wait("key:return"));
    EXPECT_EQ(talk->caption_page(), page);
    EXPECT_EQ(talk->runner().current()->id, state);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_FALSE(talk->review_open());
    EXPECT_EQ(game.walk->screen_name(), "talk");

    ASSERT_TRUE(press(*game.walk, "pad:west"));
    EXPECT_TRUE(talk->review_open());
    ASSERT_TRUE(press(*game.walk, "pad:west"));
    EXPECT_FALSE(talk->review_open());

    // Some way into the talk, the button opens it and closes it again.
    for (int step = 0; step < 3; ++step) {
        talk->pick(0);
        ASSERT_TRUE(game.walk->run_ticks(settle));
    }
    ASSERT_TRUE(game.click(layout.captions->review_button));
    EXPECT_TRUE(talk->review_open());
    game.shot("warden_review");
    ASSERT_TRUE(press(*game.walk, "key:up"));
    ASSERT_TRUE(game.click(layout.captions->review_button));
    EXPECT_FALSE(talk->review_open());
    EXPECT_EQ(talk->transcript().size(), 7u) << "four speeches and three replies";
}

TEST(long_ebb_captions, pictures_of_each_people_where_asked) {
    if (!std::getenv("EBB_CAPTION_SHOTS"))
        GTEST_SKIP() << "EBB_CAPTION_SHOTS names no folder";
    SKIP_WITHOUT_LARGE_FILES();
    caption_game game("starspeed_long_ebb_captions_shots");
    ASSERT_TRUE(game.begin());
    for (const auto& who : peoples) {
        if (who.species != 5) {
            ASSERT_TRUE(game.open(who.species));
        }
        ASSERT_TRUE(game.walk->run_ticks(30));
        game.shot(std::string(who.name) + "_talk");
        auto* const talk = game.talk();
        while (talk->caption_page() + 1 < talk->caption_pages())
            ASSERT_TRUE(game.key_and_wait("key:right"));
        game.shot(std::string(who.name) + "_last_page");
    }
}
