// The game screens on synthetic data (no game files): a small cluster, a few strings and a
// conversation, driven through a session exactly as the launcher drives the real game.
#include <gtest/gtest.h>

#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/world/components.h"

using namespace starspeed;
using namespace starspeed::games;

namespace {

content::font make_font() {
    content::font f;
    f.first_char = 32;
    f.glyph_count = 95;
    f.height = 5;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = 4;
    f.row_bytes = 1;
    for (int c = 0; c < 95; ++c) f.glyphs.push_back(std::vector<std::uint8_t>(6, 0xF0));
    return f;
}

content::cluster make_cluster() {
    content::cluster c;
    auto add = [&](const char* name, int x, int y, int race, int kind) {
        content::star_system s;
        s.name = name;
        s.x = static_cast<std::int16_t>(x), s.y = static_cast<std::int16_t>(y), s.z = 10;
        s.race = static_cast<std::uint8_t>(race);
        s.trailer = {0, 0, 0, 0, 0, static_cast<std::uint8_t>(kind)};
        s.occupants.fill(0xFF);
        c.systems.push_back(s);
    };
    add("HOME BASE", 0, 0, 1, 2);
    add("EAST", 100, 0, 5, 2);
    add("NORTH", 0, 100, 0, 0xFF);
    add("FAR NORTHEAST", 100, 100, 3, 1);
    return c;
}

content::string_table make_strings() {
    content::string_table t;
    t.set("race.name.0", "BROODMASTER");
    t.set("race.name.1", "CICISBEO");
    t.set("race.name.2", "DIDINIUM");
    t.set("race.name.3", "FEL");
    t.set("hello", "Greetings, traveller. This is a rather long sentence meant to wrap onto several lines of the window.");
    t.set("opt.peace", "(a line of the game)");
    t.set("opt.bye", "GOODBYE");
    t.set("reply", "Then you are welcome.");
    return t;
}

std::shared_ptr<const dialog::graph> make_graph() {
    auto g = dialog::parse_graph(nlohmann::json::parse(R"({
      "start": "hello",
      "nodes": {
        "hello": { "text": "hello", "choices": [
          { "text": "opt.peace", "target": "reply", "effects": [ { "var": "friends", "add": 1 } ] },
          { "text": "opt.bye" } ] },
        "reply": { "text": "reply" } } })"));
    EXPECT_TRUE(g);
    return std::make_shared<const dialog::graph>(*g);
}

struct fixture {
    entt::registry world;
    content::string_table strings = make_strings();
    std::vector<entt::entity> systems;
    session s{make_font(), ui::default_bindings()};
    fixture() {
        systems = spawn_cluster(world, make_cluster());
        ensure_player(world, systems[0]);
    }
    screens::environment env() { return {world, strings}; }
    std::unique_ptr<ui::screen> chart(bool with_talk = true) {
        return std::make_unique<screens::starmap_screen>(
            env(), systems,
            [this, with_talk](entt::entity e) {
                return std::make_unique<screens::system_screen>(
                    env(), e, [this, with_talk](int race) -> std::unique_ptr<ui::screen> {
                        if (!with_talk || race != 5) return nullptr;
                        const auto player = *world.view<player_tag>().begin();
                        return std::make_unique<screens::dialog_screen>(make_graph(), world.get<variables>(player).values, strings, "FEL");
                    });
            },
            [this] { saved = true; });
    }
    bool saved = false;
};

}  // namespace

TEST(race_names, come_from_the_string_table) {
    const auto t = make_strings();
    EXPECT_EQ(screens::race_name(t, 0), "NONE");
    EXPECT_EQ(screens::race_name(t, 1), "HUMAN");
    EXPECT_EQ(screens::race_name(t, 2), "BROODMASTER");
    EXPECT_EQ(screens::race_name(t, 5), "FEL");
    EXPECT_EQ(screens::race_name(t, 17), "RACE 17");
}

TEST(title_screen, runs_the_chosen_entry_and_skips_disabled_ones) {
    fixture f;
    std::string log;
    std::vector<screens::title_screen::entry> entries;
    entries.push_back({"OFF", false, [&] { log += "off;"; return ui::screen_action::none(); }});
    entries.push_back({"FIRST", true, [&] { log += "first;"; return ui::screen_action::none(); }});
    entries.push_back({"SECOND", true, [&] { log += "second;"; return ui::screen_action::none(); }});
    f.s.screens().push(std::make_unique<screens::title_screen>("HEADING", std::move(entries)));
    f.s.tap("key:return");          // the cursor starts on the first enabled entry
    f.s.tap("key:down");
    f.s.tap("key:return");
    f.s.tap("key:down");            // wraps past the disabled entry back to FIRST
    f.s.tap("key:return");
    EXPECT_EQ(log, "first;second;first;");
    EXPECT_TRUE(f.s.tick());
    f.s.tap("key:escape");          // back on the title quits
    EXPECT_TRUE(f.s.screens().empty());
}

TEST(title_screen, draws_its_heading_and_menu) {
    fixture f;
    std::vector<screens::title_screen::entry> entries;
    entries.push_back({"ONE", true, nullptr});
    f.s.screens().push(std::make_unique<screens::title_screen>("HEADING", std::move(entries)));
    const auto& frame = f.s.draw();
    EXPECT_TRUE(frame.valid());
    int lit = 0;
    for (auto p : frame.pixels) lit += p != 241;   // anything drawn on the background
    EXPECT_GT(lit, 200);
}

TEST(starmap, the_cursor_starts_on_the_players_system_and_moves_between_neighbours) {
    fixture f;
    f.s.screens().push(f.chart());
    auto* map = dynamic_cast<screens::starmap_screen*>(f.s.screens().top());
    ASSERT_NE(map, nullptr);
    EXPECT_TRUE(map->selected() == f.systems[0]);          // HOME BASE
    f.s.tap("key:right");
    EXPECT_TRUE(map->selected() == f.systems[1]);          // EAST
    f.s.tap("key:up");                                      // up on the chart is larger y
    EXPECT_TRUE(map->selected() == f.systems[3]);          // FAR NORTHEAST
    f.s.tap("key:left");
    EXPECT_TRUE(map->selected() == f.systems[2]);          // NORTH
    f.s.tap("key:down");
    EXPECT_TRUE(map->selected() == f.systems[0]);
    f.s.tap("key:left");                                    // nothing further left: stays put
    EXPECT_TRUE(map->selected() == f.systems[0]);
}

TEST(starmap, the_save_key_calls_back_and_escape_leaves) {
    fixture f;
    f.s.screens().push(f.chart());
    f.s.tap("key:f5");
    EXPECT_TRUE(f.saved);
    f.s.tap("key:escape");
    EXPECT_TRUE(f.s.screens().empty());
}

TEST(starmap, draws_every_system) {
    fixture f;
    f.s.screens().push(f.chart());
    const auto& frame = f.s.draw();
    int markers = 0;
    for (auto p : frame.pixels) markers += p >= 242 && p != 250;
    EXPECT_GT(markers, 20);
}

TEST(system_screen, offers_a_conversation_only_with_a_race_that_has_one) {
    {
        fixture f;
        f.s.screens().push(f.chart());
        f.s.tap("key:right");               // EAST: owned by race 5, who can talk
        f.s.tap("key:return");
        ASSERT_EQ(f.s.screens().size(), 2u);
        f.s.tap("key:return");              // TALK
        EXPECT_EQ(f.s.screens().size(), 3u);
    }
    {
        fixture f;
        f.s.screens().push(f.chart());
        f.s.tap("key:right");
        f.s.tap("key:up");                  // FAR NORTHEAST: race 3, nobody to talk to yet
        f.s.tap("key:return");
        ASSERT_EQ(f.s.screens().size(), 2u);
        f.s.tap("key:return");              // the cursor is on LEAVE
        EXPECT_EQ(f.s.screens().size(), 1u);
    }
    {
        fixture f;
        f.s.screens().push(f.chart(false));
        f.s.tap("key:right");
        f.s.tap("key:return");
        f.s.tap("key:escape");              // back from the system page
        EXPECT_EQ(f.s.screens().size(), 1u);
    }
}

TEST(dialog_screen, plays_a_conversation_and_changes_the_players_variables) {
    fixture f;
    f.s.screens().push(f.chart());
    f.s.tap("key:right");
    f.s.tap("key:return");
    f.s.tap("key:return");
    ASSERT_EQ(f.s.screens().size(), 3u);
    const auto frame_before = f.s.draw().pixels;
    f.s.tap("key:return");                  // "(a line of the game)"
    const auto player = *f.world.view<player_tag>().begin();
    EXPECT_EQ(f.world.get<variables>(player).get("friends"), 1);
    EXPECT_NE(f.s.draw().pixels, frame_before);   // the reply is on screen now
    EXPECT_EQ(f.s.screens().size(), 3u);
    f.s.tap("key:return");                  // CONTINUE: the reply node has nothing after it
    EXPECT_EQ(f.s.screens().size(), 2u);    // the conversation ended: back on the system page
}

TEST(dialog_screen, the_other_choice_ends_without_effects) {
    fixture f;
    f.s.screens().push(f.chart());
    f.s.tap("key:right");
    f.s.tap("key:return");
    f.s.tap("key:return");
    f.s.tap("key:down");
    f.s.tap("key:return");                  // GOODBYE
    EXPECT_EQ(f.s.screens().size(), 2u);
    const auto player = *f.world.view<player_tag>().begin();
    EXPECT_EQ(f.world.get<variables>(player).get("friends"), 0);
}

TEST(session, tap_presses_for_exactly_one_tick) {
    fixture f;
    f.s.screens().push(f.chart());
    f.s.tap("key:right");
    f.s.tick();                              // no key held: nothing moves
    f.s.tick();
    auto* map = dynamic_cast<screens::starmap_screen*>(f.s.screens().top());
    EXPECT_TRUE(map->selected() == f.systems[1]);
}
