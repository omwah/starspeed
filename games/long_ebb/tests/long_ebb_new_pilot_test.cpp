// The pilot of a new game: the page "New game" opens (pilot.json), by keys, pad and pointer; the
// choice kept with the game; the name in the words of a talk; and what the file may say.

#include "formats/modern/png.h"
#include "games/common/screens/pilot_screen.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/pack/pilot_json.h"
#include "games/wide/room/room_screen.h"

#include <cstdlib>
#include <set>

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
    ASSERT_EQ(game.walk->screen_name(), "room.bridge");
    EXPECT_EQ(game.held("pilot.suit"), "work");
    EXPECT_EQ(game.held("pilot.scheme"), "deep_blue");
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

TEST(long_ebb_new_pilot, random_name_never_repeats_the_one_shown_and_runs_alike) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<std::string> first;
    for (const auto* const folder : {"starspeed_pilot_random_a", "starspeed_pilot_random_b"}) {
        at_the_menu game(folder);
        ASSERT_TRUE(game.begin());
        ASSERT_TRUE(game.open());
        std::vector<std::string> names{game.page()->choice().name};
        for (int i = 0; i < 40; ++i) {
            game.click(pilot_screen::another_box());
            names.push_back(game.page()->choice().name);
            EXPECT_NE(names.back(), names[names.size() - 2]);
        }
        EXPECT_GT(std::set<std::string>(names.begin(), names.end()).size(), 8U);
        if (first.empty())
            first = names;
        else
            EXPECT_EQ(names, first);
    }
}

TEST(long_ebb_new_pilot, a_pad_takes_random_names_and_begins) {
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
    EXPECT_EQ(game.walk->screen_name(), "room.bridge");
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
    EXPECT_EQ(game.held("pilot.scheme"), "tide_green");
}

/// The words the talk on top says, as a listener is told them.
std::string first_words(at_the_menu& game) {
    const auto* const talk = talk_in_progress(*game.run.session);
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
            words["labels"].push_back("{pilot} out.");
            words["nodes"][0]["right"] = {"{pilot} out."};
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
            ASSERT_TRUE(to_the_brief(*game.walk, *game.run.session));
            EXPECT_NE(first_words(game).find(name + " out."), std::string::npos)
                << first_words(game);
        } else {
            auto first = game.run.game->begin_new_game(1);
            ASSERT_NE(first, nullptr);
            EXPECT_EQ(game.held("pilot.name"), "");
            game.run.session->screens().push(std::move(first));
            game.walk->run_ticks(2);
            ASSERT_TRUE(skip_scenes(*game.walk));
            ASSERT_TRUE(to_the_brief(*game.walk, *game.run.session));
            EXPECT_NE(first_words(game).find("Brawne Lasko out."), std::string::npos)
                << first_words(game);
        }
    }
}

TEST(long_ebb_new_pilot, a_scheme_repaints_its_ramps_and_nothing_else) {
    auto sheet = std::make_shared<games::animation::sprite_sheet>();
    sheet->palette.emplace();
    sheet->palette->colors[1] = {9, 8, 7};
    sheet->palette->colors[16] = {50, 50, 50};
    sheet->palette->colors[40] = {200, 0, 0};
    games::animation::sprite_frame frame;
    frame.picture.width = 4;
    frame.picture.height = 3;
    frame.picture.pixels = {0, 0, 0, 0, 0, 1, 16, 0, 0, 0, 0, 0};
    sheet->frames.push_back(frame);
    sheet->tags.emplace_back();
    sheet->tags.back().name = "stand_s";
    games::screens::pilot_suit suit;
    suit.sheet = sheet;
    suit.ramps = {{"first", 16, 1}};
    suit.schemes = {{"red", "Red", {{"first", {40}}}}};
    const auto table = games::screens::pilot_table(suit, 0);
    EXPECT_EQ(table[16], 40);
    EXPECT_EQ(table[1], 1);
    EXPECT_EQ(table[17], 17);
    // (Cut to the two pixels drawn.)
    const auto painted = games::screens::pilot_picture(suit, 0);
    ASSERT_EQ(painted.width, 2);
    ASSERT_EQ(painted.height, 1);
    EXPECT_EQ(painted.pixels, (std::vector<std::uint8_t>{9, 8, 7, 255, 200, 0, 0, 255}));
}

/// A room of the pilot alone, on a plain floor.
constexpr const char* pilot_room = R"({"format": 2, "space": [1920, 1080],
  "walkable": [{"outline": [[0, 500], [1919, 500], [1919, 1079], [0, 1079]]}],
  "actors": [{"id": "me", "costume": "bridge_pilot_1", "at": [960, 900], "player": true,
              "pilot": true}]})";

TEST(long_ebb_new_pilot, a_rooms_pilot_wears_the_chosen_suit_in_the_chosen_colours) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<std::uint64_t> pictures;
    for (const int scheme : {0, 1}) {
        at_the_menu game(scheme ? "starspeed_pilot_room_b" : "starspeed_pilot_room_a");
        auto source = std::make_unique<vfs::memory_source>();
        source->add("rooms/dressing.json", pilot_room);
        game.run.files.mount("dressing", std::move(source));
        game.run.more_mods.push_back(script_mod(fresh_dir("starspeed_pilot_room_mod"),
                                                "starspeed.room('dressing', {}, function(r) end)"));
        ASSERT_TRUE(game.begin());
        ASSERT_TRUE(game.open());
        press(*game.walk, "key:up"); // (to "Random name")
        press(*game.walk, "key:up"); // (the name)
        press(*game.walk, "key:up"); // (the colours)
        for (int i = 0; i < scheme; ++i)
            press(*game.walk, "key:right");
        press(*game.walk, "key:up"); // (the suit)
        press(*game.walk, "key:right");
        game.click(pilot_screen::begin_box());
        ASSERT_TRUE(skip_scenes(*game.walk));
        std::string why;
        auto room = game.run.game->make_room("dressing", "", why);
        ASSERT_NE(room, nullptr) << why;
        auto* const made = dynamic_cast<games::room::screen*>(room.get());
        ASSERT_NE(made, nullptr);
        const auto& d = made->room();
        const int me = d.find("me");
        ASSERT_GE(me, 0);
        EXPECT_EQ(d.at(me).record.sprite, "bridge_pilot_2");
        ASSERT_TRUE(d.setup().dyes.contains("bridge_pilot_2"));
        game.run.session->screens().push(std::move(room));
        game.walk->run_ticks(4);
        game.keep(scheme ? "pilot_room_second" : "pilot_room_first");
        pictures.push_back(game.walk->picture_hash());
    }
    EXPECT_NE(pictures[0], pictures[1]);
}

TEST(long_ebb_new_pilot, a_file_that_says_wrong_is_refused_with_where) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_pilot_file"));
    ASSERT_TRUE(run.start());
    const auto& files = run.files;
    const auto bytes = files.read("pilot.json");
    ASSERT_TRUE(bytes.has_value());
    const auto good = nlohmann::json::parse(bytes->begin(), bytes->end());
    const auto read = [&](const nlohmann::json& file) {
        return games::pack::read_pilot_page(
            file.dump(), "pilot.json", files,
            [&](const std::string& name) { return run.game->content_of_game().sprite(name); });
    };
    ASSERT_TRUE(read(good).has_value()) << read(good).error().message;
    EXPECT_EQ(read(good)->names.size(), 20u);
    const std::vector<std::function<void(nlohmann::json&)>> spoils{
        [](auto& f) { f["name_length"] = 12; },
        [](auto& f) { f["names"].push_back("A name far too long to hold"); },
        [](auto& f) { f["names"] = nlohmann::json::array(); },
        [](auto& f) { f["suits"][0]["costume"] = "no_such"; },
        [](auto& f) { f["suits"][0]["ramps"]["first"] = {250, 16}; },
        [](auto& f) { f["suits"][0]["schemes"][0]["colours"]["cloak"] = {1}; },
        [](auto& f) { f["suits"][0]["schemes"][0]["colours"]["first"] = {1, 2}; },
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
