// Where a new game starts (rules/new_game.json): the file read and refused, then copies of
// small-trade that start in a room, on a screen, in a sequence, on a page of the menus and in
// several places one after another, through their real screens. A room with nothing under it keeps
// the player: the leave key opens the Pause menu, and a game saved there resumes in it where `room`
// is a checkpoint.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/hooks/new_game.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;
using json = nlohmann::json;
using place_kind = hooks::new_game_place::kind;

std::string refusal(const std::string& text, hooks::new_game_start* into = nullptr) {
    hooks::new_game_start scratch;
    try {
        hooks::read_new_game(json::parse(text), into ? *into : scratch);
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}

bool says(const std::string& text, const std::string& what) {
    return text.find(what) != std::string::npos;
}

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void replace_in(const fs::path& file, const std::string& from, const std::string& to) {
    auto text = text_of(file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    std::ofstream(file, std::ios::binary) << text;
}

/// A copy of small-trade whose new game starts as `start` says, saved where `saving` says (null:
/// as the example has it).
fs::path starting(const std::string& name, const std::string& start, const char* saving = nullptr) {
    const fs::path to = test_files::temp_root() / ("new_game_" + name) / "small-trade";
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade", to,
             fs::copy_options::recursive);
    replace_in(to / "game.toml", "format = 7", "format = 11");
    std::ofstream(to / "rules/new_game.json", std::ios::binary) << start;
    if (saving)
        std::ofstream(to / "rules/saving.json", std::ios::binary) << saving;
    return to;
}

/// The pack as the launcher plays it, its first menu line (New game) chosen.
struct started_game {
    fs::path saves;
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    started_game(const std::string& name, const fs::path& pack)
        : saves(test_files::temp_root() / ("new_game_" + name) / "saves"),
          run(saves, pack.string()) {
        run.request.intro = false;
        EXPECT_TRUE(run.start());
        if (!run.session)
            return;
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        walk->run_ticks(10);
        press("key:return");
        walk->run_ticks(5);
    }
    bool press(const char* code) { return long_ebb_tests::press(*walk, code); }
    room::screen* room() const { return dynamic_cast<room::screen*>(run.session->screens().top()); }
    std::string on_top() const { return std::string(walk->screen_name()); }
    std::string system() const {
        auto& world = run.game->world();
        for (const auto p : world.view<player_tag, location>())
            return world.get<star_system_info>(world.get<location>(p).system).name;
        return {};
    }
    void to_rest() {
        for (int t = 0; t < 2000 && !(room() && room()->waits_for_player()); ++t)
            ASSERT_TRUE(walk->run_ticks(1));
    }
};

} // namespace

TEST(new_game, a_file_names_one_place_or_several_of_every_kind) {
    hooks::new_game_start read;
    ASSERT_EQ(refusal(R"({"starts": {"room": "quay", "entry": "boat"}})", &read), "");
    ASSERT_EQ(read.places.size(), 1u);
    EXPECT_EQ(read.places[0].what, place_kind::room);
    EXPECT_EQ(read.places[0].name, "quay");
    EXPECT_EQ(read.places[0].entry, "boat");
    EXPECT_TRUE(read.system.empty());
    ASSERT_EQ(
        refusal(R"({"starts": [{"sequence": "arrival"}, {"scene3d": "sail", "arguments": {"n": 2}},
                          {"screen": "talk", "with": {"species": 3, "state": "hub"}}, {"page": "main"}],
                          "system": "Quay"})",
                &read),
        "");
    ASSERT_EQ(read.places.size(), 4u);
    EXPECT_EQ(read.places[0].what, place_kind::sequence);
    EXPECT_EQ(read.places[1].arguments, R"({"n":2})");
    EXPECT_EQ(read.places[2].numbers.at("species"), 3);
    EXPECT_EQ(read.places[2].texts.at("state"), "hub");
    EXPECT_EQ(read.places[3].what, place_kind::page);
    EXPECT_EQ(read.system, "Quay");
}

TEST(new_game, a_bad_file_is_refused_in_a_sentence_with_an_example_and_changes_nothing) {
    const std::vector<std::pair<std::string, std::string>> cases{
        {"[]", "must be an object with \"starts\""},
        {"{}", "does not say where a new game starts"},
        {R"({"start": {"room": "quay"}})", "has the key 'start', which it does not take"},
        {R"({"starts": "quay"})", "must be an object that names a place"},
        {R"({"starts": []})", "is a list of 0 places"},
        {R"({"starts": {}})", "it has none of them"},
        {R"({"starts": {"room": "a", "screen": "chart"}})", "it has several of them"},
        {R"({"starts": {"room": "a b"}})", "that is not a name"},
        {R"({"starts": [{"room": "a"}, {"room": 3}]})", "'starts', place 2,"},
        {R"({"starts": {"screen": "chart", "entry": "x"}})", "which a screen does not take"},
        {R"({"starts": {"room": "a", "with": {}}})", "which a room does not take"},
        {R"({"starts": {"room": "a", "arguments": 3}})", "'arguments' that are not an object"},
        {R"({"starts": {"screen": "talk", "with": {"species": 1.5}}})", "an entry 'species'"},
        {R"({"starts": {"room": "a"}, "system": 3})", "must be the name of a system"},
    };
    for (const auto& [text, want] : cases) {
        const auto said = refusal(text);
        EXPECT_TRUE(says(said, want)) << text << "\nsaid: " << said;
        EXPECT_TRUE(says(said, "for example") || says(said, "For example")) << said;
    }
    json many = {{"starts", json::array()}};
    for (std::size_t i = 0; i <= hooks::new_game_start::most_places; ++i)
        many["starts"].push_back({{"room", "a"}});
    EXPECT_TRUE(says(refusal(many.dump()), "is a list of 17 places"));
    hooks::new_game_start kept;
    ASSERT_EQ(refusal(R"({"starts": {"room": "quay"}})", &kept), "");
    const auto before = kept;
    EXPECT_NE(refusal(R"({"starts": [{"room": "b"}, 3]})", &kept), "");
    EXPECT_EQ(kept, before);
}

TEST(new_game, a_pack_without_the_file_starts_as_before) {
    const auto pack = starting("none", "{}");
    fs::remove(pack / "rules/new_game.json");
    started_game g("none", pack);
    ASSERT_TRUE(g.walk);
    EXPECT_EQ(g.on_top(), "chart");
}

TEST(new_game, a_game_that_starts_in_a_room_is_kept_in_it_and_escape_opens_the_pause_menu) {
    started_game g(
        "room",
        starting("room",
                 R"({"starts": {"room": "store_room", "entry": "hall"}, "system": "Quay"})"));
    ASSERT_TRUE(g.walk);
    ASSERT_EQ(g.on_top(), "room.store_room");
    EXPECT_EQ(g.room()->room().entry(), "hall");
    EXPECT_EQ(g.system(), "Quay");
    const auto under = g.run.session->screens().names().size();
    g.to_rest();
    ASSERT_TRUE(g.press("key:escape"));
    EXPECT_NE(g.on_top(), "room.store_room") << "the Pause menu";
    EXPECT_EQ(g.run.session->screens().names().size(), under + 1) << "over the room";
    ASSERT_TRUE(g.press("key:escape"));
    EXPECT_EQ(g.on_top(), "room.store_room") << "back in the room";
}

TEST(new_game, an_exit_that_leaves_opens_the_pause_menu_where_nothing_is_under_the_room) {
    const auto pack = starting("exit", R"({"starts": {"room": "store_room", "entry": "hall"}})");
    auto set = json::parse(text_of(pack / "rooms/store_room.json"));
    for (auto& o : set["objects"])
        if (o["id"] == "doorway")
            o["exit"] = "leave";
    std::ofstream(pack / "rooms/store_room.json", std::ios::binary) << set.dump();
    started_game g("exit", pack);
    ASSERT_TRUE(g.walk);
    g.to_rest();
    // (A click on the doorway, at its middle: two pixels to a unit of the room.)
    g.walk->feed({input::input_event::kind::pointer, {}, false, 174, 372});
    g.walk->run_ticks(1);
    g.walk->feed({input::input_event::kind::pointer, {}, false, 176, 374});
    g.walk->run_ticks(1);
    g.press("mouse:left");
    for (int t = 0; t < 600 && g.on_top() == "room.store_room"; ++t)
        ASSERT_TRUE(g.walk->run_ticks(1));
    const auto names = g.run.session->screens().names();
    EXPECT_NE(std::ranges::find(names, "room.store_room"), names.end())
        << "the room is still there";
    EXPECT_NE(g.on_top(), "room.store_room");
    ASSERT_TRUE(g.press("key:escape"));
    EXPECT_EQ(g.on_top(), "room.store_room");
}

TEST(new_game, a_game_starts_on_a_screen_in_a_sequence_and_on_a_page_of_its_menus) {
    {
        started_game g(
            "screen",
            starting("screen", R"({"starts": {"screen": "system_view"}, "system": "Quay"})"));
        ASSERT_TRUE(g.walk);
        EXPECT_EQ(g.on_top(), "system_view");
        EXPECT_EQ(g.system(), "Quay");
    }
    {
        started_game g(
            "talk", starting("talk", R"({"starts": {"screen": "talk", "with": {"species": 2}}})"));
        ASSERT_TRUE(g.walk);
        EXPECT_EQ(g.on_top(), "talk");
    }
    {
        started_game g("page", starting("page", R"({"starts": {"page": "main_menu"}})"));
        ASSERT_TRUE(g.walk);
        EXPECT_GE(g.run.session->screens().names().size(), 1u);
        EXPECT_NE(g.on_top(), "chart");
    }
}

TEST(new_game, places_open_one_after_another_and_a_room_at_the_end_is_the_last) {
    started_game g("list", starting("list", R"({"starts": [{"sequence": "credits"},
                                               {"room": "lamp_wheel"}]})"));
    ASSERT_TRUE(g.walk);
    EXPECT_TRUE(says(g.on_top(), "sequence.credits")) << g.on_top();
    for (int i = 0; i < 20 && says(g.on_top(), "sequence"); ++i) {
        ASSERT_TRUE(g.press("key:space"));
        ASSERT_TRUE(g.walk->run_ticks(30));
    }
    EXPECT_EQ(g.on_top(), "room.lamp_wheel");
}

TEST(new_game, a_game_saved_in_a_room_that_is_a_checkpoint_resumes_in_it_with_nothing_under_it) {
    const auto pack = starting("save", R"({"starts": {"room": "store_room", "entry": "hall"}})",
                               R"({"checkpoints": ["room"]})");
    started_game g("save", pack);
    ASSERT_TRUE(g.walk);
    ASSERT_EQ(g.on_top(), "room.store_room");
    g.to_rest();
    EXPECT_TRUE(g.run.game->may_save_on("room"));
    ASSERT_TRUE(long_ebb_tests::press_with(*g.walk, "key:left_alt", "key:g"));
    EXPECT_EQ(g.on_top(), "file_dialog");
    for (const char* k : {"key:a", "key:return"})
        ASSERT_TRUE(g.press(k));
    ASSERT_TRUE(g.walk->run_ticks(5));
    fs::path saved;
    for (const auto& e : fs::recursive_directory_iterator(g.saves))
        if (e.path().extension() == ".json" && says(text_of(e.path()), "\"resume\""))
            saved = e.path();
    ASSERT_FALSE(saved.empty());
    auto doc = json::parse(text_of(saved));
    EXPECT_EQ(doc["resume"]["screen"], "room");
    EXPECT_EQ(doc["resume"]["room"]["name"], "store_room");
    const auto loaded = g.run.game->load_saved_game(saved);
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_NE(*loaded, nullptr);
    EXPECT_EQ((*loaded)->name(), "room.store_room");
    EXPECT_TRUE(dynamic_cast<room::screen&>(**loaded).room().restored());
    // A room the game has no longer leaves it where a new game starts; a save with no room is
    // refused.
    doc["resume"]["room"]["name"] = "no_such_room";
    std::ofstream(saved, std::ios::binary) << doc.dump();
    const auto elsewhere = g.run.game->load_saved_game(saved);
    ASSERT_TRUE(elsewhere) << elsewhere.error().message;
    EXPECT_EQ((*elsewhere)->name(), "room.store_room");
    doc["resume"].erase("room");
    std::ofstream(saved, std::ios::binary) << doc.dump();
    const auto refused = g.run.game->load_saved_game(saved);
    ASSERT_FALSE(refused);
    EXPECT_TRUE(says(refused.error().message, "it resumes in a room, and has no \"room\""))
        << refused.error().message;
}

TEST(new_game, the_file_is_one_of_the_games_data_files_and_a_bad_one_is_refused_by_its_name) {
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::new_game_file, R"({"starts": {"room": "a"}})"));
    EXPECT_EQ(data.new_game.places.size(), 1u);
    const auto refused = common::add_game_data(data, common::new_game_file, "{}");
    ASSERT_FALSE(refused);
    EXPECT_TRUE(says(refused.error().message, "rules/new_game.json"));
    EXPECT_EQ(data.new_game.places.size(), 1u);
}
