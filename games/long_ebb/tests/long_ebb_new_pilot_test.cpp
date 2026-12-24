// The pilot of a new game: the page "New game" opens (pilot.json), by keys, pad and pointer; the
// choice kept with the game; the name in the words of a talk; and what the file may say.

#include "formats/modern/png.h"
#include "games/common/screens/pilot_screen.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/pack/pilot_json.h"

#include <cstdlib>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using games::screens::pilot_screen;

/// A run at the first menu; with `words`, the Warden's words replaced by them.
struct at_the_menu {
    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;

    explicit at_the_menu(const std::string& name) : run(fresh_dir(name.c_str())) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "no menu: " << walk->screen_name();
        return ::testing::AssertionSuccess();
    }
    pilot_screen* page() { return dynamic_cast<pilot_screen*>(run.session->screens().top()); }
    ::testing::AssertionResult open() {
        if (!press(*walk, "key:return") || !page())
            return ::testing::AssertionFailure() << "no pilot page: " << walk->screen_name();
        return ::testing::AssertionSuccess();
    }
    std::string held(const char* variable) {
        const auto& world = run.game->world();
        for (const auto e : world.view<games::variables, games::player_tag>()) {
            const auto& v = world.get<games::variables>(e);
            if (const auto* const text = games::text_of(v.values, v.texts, variable))
                return *text;
        }
        return {};
    }
    void click(const pilot_screen::box& box) {
        walk->feed({input::input_event::kind::pointer,
                    {},
                    false,
                    (box.x + box.w / 2) * 2,
                    (box.y + box.h / 2) * 2});
        walk->run_ticks(2);
        press(*walk, "mouse:left");
    }
    /// Writes the picture into the folder PILOT_SHOTS names, if it names one.
    void keep(const std::string& name) {
        if (const char* const folder = std::getenv("PILOT_SHOTS")) {
            ASSERT_TRUE(walk->run_ticks(1));
            const auto png = formats::encode_png(run.session->draw());
            ASSERT_TRUE(png.has_value());
            std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
            out.write(reinterpret_cast<const char*>(png->data()),
                      static_cast<std::streamsize>(png->size()));
        }
    }
};

TEST(long_ebb_new_pilot, new_game_asks_for_the_pilot_and_backing_out_begins_none) {
    SKIP_WITHOUT_LARGE_FILES();
    at_the_menu game("starspeed_pilot_back");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.open());
    EXPECT_EQ(game.walk->screen_name(), "pilot");
    EXPECT_EQ(game.page()->focus(), pilot_screen::part::begin);
    EXPECT_FALSE(game.page()->choice().name.empty());
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.walk->screen_name(), "main_menu");
    EXPECT_TRUE(game.run.game->world().view<games::player_tag>().empty());
}

TEST(long_ebb_new_pilot, the_same_run_is_offered_the_same_name) {
    SKIP_WITHOUT_LARGE_FILES();
    std::string first;
    for (const auto* const folder : {"starspeed_pilot_same_a", "starspeed_pilot_same_b"}) {
        at_the_menu game(folder);
        ASSERT_TRUE(game.begin());
        ASSERT_TRUE(game.open());
        if (first.empty())
            first = game.page()->choice().name;
        else
            EXPECT_EQ(game.page()->choice().name, first);
    }
}

TEST(long_ebb_new_pilot, keys_choose_the_suit_the_colours_and_the_name_and_the_game_keeps_them) {
    SKIP_WITHOUT_LARGE_FILES();
    at_the_menu game("starspeed_pilot_keys");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.open());
    game.keep("pilot_opened");
    for (int i = 0; i < 4; ++i)
        press(*game.walk, "key:up");
    ASSERT_EQ(game.page()->focus(), pilot_screen::part::suit);
    press(*game.walk, "key:right");
    EXPECT_EQ(game.page()->choice().suit, 1u);
    game.keep("pilot_work");
    press(*game.walk, "key:down");
    press(*game.walk, "key:left"); // (round to the last)
    EXPECT_EQ(game.page()->choice().scheme, 5u);
    press(*game.walk, "key:down");
    ASSERT_EQ(game.page()->focus(), pilot_screen::part::name);
    // The first key typed takes the suggestion's place; a word begins with a capital.
    for (const char* code : {"key:a", "key:d", "key:a", "key:space", "key:o", "key:_", "key:j"})
        press(*game.walk, code);
    EXPECT_EQ(game.page()->choice().name, "Ada O-J");
    press(*game.walk, "key:backspace");
    for (int i = 0; i < 30; ++i)
        press(*game.walk, "key:x");
    EXPECT_EQ(game.page()->choice().name.size(), 16u);
    game.keep("pilot_typed");
    press(*game.walk, "key:return");
    ASSERT_EQ(game.page()->focus(), pilot_screen::part::begin);
    press(*game.walk, "key:return");
    ASSERT_TRUE(skip_scenes(*game.walk));
    ASSERT_EQ(game.walk->screen_name(), "talk");
    EXPECT_EQ(game.held("pilot.suit"), "work");
    EXPECT_EQ(game.held("pilot.scheme"), "midnight");
    EXPECT_EQ(game.held("pilot.name"), "Ada O-Xxxxxxxxxx");

    // Saved and loaded, it is the same pilot; the dialog tells whose game each is.
    const auto file = game.run.game->save_file_named("kept");
    ASSERT_TRUE(game.run.game->save_to(file));
    EXPECT_EQ(game.run.game->saved_pilot("kept"), "Ada O-Xxxxxxxxxx");
    {
        auto dialog = game.run.game->make_file_dialog(false, nullptr);
        ASSERT_NE(dialog, nullptr);
        game.run.session->screens().push(std::move(dialog));
        game.keep("pilot_save_list");
        ASSERT_TRUE(press(*game.walk, "key:escape"));
    }
    const auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
    EXPECT_EQ(game.held("pilot.suit"), "work");
    EXPECT_EQ(game.held("pilot.name"), "Ada O-Xxxxxxxxxx");
}

TEST(long_ebb_new_pilot, a_pad_steps_through_the_names_and_begins) {
    SKIP_WITHOUT_LARGE_FILES();
    at_the_menu game("starspeed_pilot_pad");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.open());
    const auto offered = game.page()->choice().name;
    press(*game.walk, "pad:dpad_up");
    ASSERT_EQ(game.page()->focus(), pilot_screen::part::another);
    press(*game.walk, "pad:south");
    const auto next = game.page()->choice().name;
    EXPECT_NE(next, offered);
    press(*game.walk, "pad:dpad_down");
    press(*game.walk, "pad:south");
    ASSERT_TRUE(skip_scenes(*game.walk));
    EXPECT_EQ(game.walk->screen_name(), "talk");
    EXPECT_EQ(game.held("pilot.name"), next);
}

TEST(long_ebb_new_pilot, the_pointer_chooses_and_an_emptied_name_takes_the_suggestion) {
    SKIP_WITHOUT_LARGE_FILES();
    at_the_menu game("starspeed_pilot_pointer");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.open());
    const auto offered = game.page()->choice().name;
    game.click(game.page()->suit_box(2));
    EXPECT_EQ(game.page()->choice().suit, 2u);
    game.click(game.page()->colour_box(3));
    EXPECT_EQ(game.page()->choice().scheme, 3u);
    game.keep("pilot_patched");
    game.click(pilot_screen::another_box());
    EXPECT_NE(game.page()->choice().name, offered);
    const auto stepped = game.page()->choice().name;
    game.click(pilot_screen::name_box());
    for (int i = 0; i < 20; ++i)
        press(*game.walk, "key:backspace");
    EXPECT_TRUE(game.page()->choice().name.empty());
    game.click(pilot_screen::begin_box());
    ASSERT_TRUE(skip_scenes(*game.walk));
    EXPECT_EQ(game.held("pilot.name"), stepped);
    EXPECT_EQ(game.held("pilot.suit"), "patched");
    EXPECT_EQ(game.held("pilot.scheme"), "moss");
}

/// The words the talk on top says, as a listener is told them.
std::string first_words(at_the_menu& game) {
    const auto* const talk =
        dynamic_cast<games::screens::conversation_screen*>(game.run.session->screens().top());
    std::string all;
    if (talk)
        for (const auto& line : talk->offers())
            all += line + "\n";
    return all;
}

TEST(long_ebb_new_pilot, the_words_name_the_pilot_and_a_game_begun_without_the_page_has_the_first) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool chosen : {true, false}) {
        at_the_menu game(chosen ? "starspeed_pilot_words" : "starspeed_pilot_no_page");
        // (The Warden's words with a reply that names the pilot.)
        {
            auto source = vfs::directory_source::open(game_dir);
            ASSERT_TRUE(source.has_value());
            const auto bytes = (*source)->read("words/warden.json");
            ASSERT_TRUE(bytes.has_value());
            auto words = nlohmann::json::parse(bytes->begin(), bytes->end());
            words["labels"][10] = "{pilot} out.";
            auto changed = std::make_unique<vfs::memory_source>();
            changed->add("words/warden.json", words.dump());
            game.run.files.mount("named", std::move(changed));
        }
        ASSERT_TRUE(game.begin());
        if (chosen) {
            ASSERT_TRUE(game.open());
            const auto name = game.page()->choice().name;
            press(*game.walk, "key:return");
            ASSERT_TRUE(skip_scenes(*game.walk));
            EXPECT_NE(first_words(game).find(name + " out."), std::string::npos)
                << first_words(game);
        } else {
            auto first = game.run.game->begin_new_game(1);
            ASSERT_NE(first, nullptr);
            EXPECT_EQ(game.held("pilot.name"), "");
            game.run.session->screens().push(std::move(first));
            game.walk->run_ticks(2);
            ASSERT_TRUE(skip_scenes(*game.walk));
            EXPECT_NE(first_words(game).find("Brawne Lasko out."), std::string::npos)
                << first_words(game);
        }
    }
}

TEST(long_ebb_new_pilot, a_scheme_repaints_its_ramps_and_nothing_else) {
    auto base = std::make_shared<content::image>();
    base->width = 4;
    base->height = 1;
    base->pixels = {0, 1, 16, 17};
    base->pal.emplace();
    base->pal->colors[1] = {9, 8, 7};
    base->pal->colors[16] = {50, 50, 50};
    base->pal->colors[17] = {150, 150, 150};
    games::screens::pilot_suit suit;
    suit.picture = base;
    suit.ramps = {{"cloth", 16, 2}};
    suit.schemes = {{"red", "Red", {{"cloth", {200, 0, 0}}}}};
    const auto painted = games::screens::pilot_picture(suit, 0);
    ASSERT_EQ(painted.pixels.size(), 16u);
    EXPECT_EQ(painted.pixels[3], 0);    // (entry 0 is clear)
    EXPECT_EQ(painted.pixels[4], 9);    // (an entry of no ramp keeps its colour)
    EXPECT_EQ(painted.pixels[8], 100);  // (half as light as the ramp's mean)
    EXPECT_EQ(painted.pixels[12], 255); // (half as light again, held at full)
    EXPECT_EQ(painted.pixels[13], 0);
}

TEST(long_ebb_new_pilot, a_file_that_says_wrong_is_refused_with_where) {
    SKIP_WITHOUT_LARGE_FILES();
    vfs::vfs files;
    auto source = vfs::directory_source::open(game_dir);
    ASSERT_TRUE(source.has_value());
    files.mount("pack", std::move(*source));
    const auto bytes = files.read("pilot.json");
    ASSERT_TRUE(bytes.has_value());
    const auto good = nlohmann::json::parse(bytes->begin(), bytes->end());
    const auto read = [&](const nlohmann::json& file) {
        return games::pack::read_pilot_page(file.dump(), "pilot.json", files);
    };
    ASSERT_TRUE(read(good).has_value()) << read(good).error().message;
    EXPECT_EQ(read(good)->names.size(), 20u);
    const std::vector<std::function<void(nlohmann::json&)>> spoils{
        [](auto& f) { f["name_length"] = 12; },
        [](auto& f) { f["names"].push_back("A name far too long to hold"); },
        [](auto& f) { f["names"] = nlohmann::json::array(); },
        [](auto& f) { f["suits"][0]["picture"] = "no_such"; },
        [](auto& f) { f["suits"][0]["ramps"]["cloth"] = {250, 16}; },
        [](auto& f) { f["suits"][0]["schemes"][0]["colours"]["cloak"] = "#000000"; },
        [](auto& f) { f["suits"][0]["schemes"][0]["colours"]["cloth"] = "red"; },
        [](auto& f) { f["suits"][1]["id"] = "flight"; },
        [](auto& f) { f["words"].erase("begin"); },
        [](auto& f) { f["colour"] = 1; },
    };
    for (std::size_t i = 0; i < spoils.size(); ++i) {
        auto spoilt = good;
        spoils[i](spoilt);
        const auto result = read(spoilt);
        ASSERT_FALSE(result.has_value()) << i;
        EXPECT_NE(result.error().message.find("pilot.json: "), std::string::npos) << i;
    }
}

} // namespace
