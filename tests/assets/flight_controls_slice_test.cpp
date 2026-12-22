// A control layer other than the original's, driven by the test itself: it sets how fast the ship may turn; what else
// it asks, the fight's rules still decide.
#include "game_data.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/dos_fight.h"
#include "games/common/controls/catalog.h"
#include "games/common/preferences.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "original_campaign.h"
#include "settings/settings_file.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <string>

namespace fs = std::filesystem;
namespace games = starspeed::games;
namespace controls = starspeed::games::controls;
namespace vfs = starspeed::vfs;

namespace {

/// What the test wants of the fight: set `now` for one tick's orders; `turn` is asked at every frame.
struct script {
    controls::flight_orders now;
    bool fire = false;
    starspeed::games::flight::asked_turn turn;
    int quicker = 1; ///< how many times as fast as the original's the ship may turn
};

class scripted_controls final : public controls::flight_controls {
public:
    explicit scripted_controls(std::shared_ptr<script> s) : script_(std::move(s)) {}
    controls::flight_orders orders(const starspeed::input::input_state&, const controls::flight_situation&) override {
        auto o = std::exchange(script_->now, {});
        o.fire = script_->fire;
        return o;
    }
    controls::throttle_orders fly(const starspeed::input::input_state&, const controls::flight_situation&) override {
        return {};
    }
    starspeed::games::flight::asked_turn take_turn(const controls::flight_situation&) override { return script_->turn; }
    int turn_limit(int craft, const controls::flight_situation&) const override { return craft * script_->quicker; }

private:
    std::shared_ptr<script> script_;
};

fs::path lightspeed_dir() { return starspeed::test::find_game_dir("lightspd.exe"); }

} // namespace

TEST(lightspeed_slice, another_control_layer_may_turn_faster_and_is_bound_by_the_fights_rules) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test_support::load_original(files, starspeed::test_files::temp_root() /
                                                                  "starspeed_layer_slice_test");
    ASSERT_TRUE(game);
    auto wanted = std::make_shared<script>();
    game.value()->set_flight_controls([wanted] { return std::make_unique<scripted_controls>(wanted); });
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    while (fight->coming_in())
        ASSERT_TRUE(session.tick());
    const auto next_frame = [&] {
        for (const int at = fight->frames(); fight->frames() == at;)
            ASSERT_TRUE(session.tick());
    };

    // It asks for far more turn than the ship has. While it keeps to the ship's own limit, each frame turns the ship
    // no further than the original would.
    const int most = fight->sim().dos()->world_ref().objects[0].turn_rate;
    wanted->turn.yaw = 1 << 20;
    next_frame();
    for (int i = 0; i < 5; ++i) {
        const auto before = fight->sim().dos()->world_ref().objects[0].heading;
        next_frame();
        const int turned = std::abs(
            static_cast<std::int16_t>(fight->sim().dos()->world_ref().objects[0].heading - before));
        EXPECT_GT(turned, 0);
        EXPECT_LE(turned, most / 15 + 8);
    }
    // Allowed three times as much, the ship turns faster than the original's can.
    wanted->quicker = 3;
    next_frame();
    for (int i = 0; i < 5; ++i) {
        const auto before = fight->sim().dos()->world_ref().objects[0].heading;
        next_frame();
        const int turned = std::abs(
            static_cast<std::int16_t>(fight->sim().dos()->world_ref().objects[0].heading - before));
        EXPECT_GT(turned, 2 * (most / 15));
        EXPECT_LE(turned, 3 * most / 15 + 8);
    }
    wanted->quicker = 1;
    wanted->turn = {};

    // A fire held since before the view changed does nothing from the new view until it is let go.
    const auto own_shots = [&] {
        const auto& w = fight->sim().dos()->world_ref();
        return std::count_if(w.objects.begin(), w.objects.begin() + w.count,
                             [](const auto& o) { return o.owner == 1 && o.category != 0 && o.model == 4; });  // (the main gun's shots)
    };
    for (int i = 0; i < 60; ++i)
        ASSERT_TRUE(session.tick());
    wanted->now.next_view = true; // to the turret
    ASSERT_TRUE(session.tick());
    ASSERT_EQ(fight->sim().dos()->world_ref().viewpoint, 1);
    wanted->fire = true;
    wanted->now.next_view = true; // and back to the ship, with the fire held
    ASSERT_TRUE(session.tick());
    ASSERT_EQ(fight->sim().dos()->world_ref().viewpoint, 0);
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(session.tick());
        ASSERT_EQ(own_shots(), 0);
    }
    wanted->fire = false;
    ASSERT_TRUE(session.tick());
    wanted->fire = true;
    long fired = 0;
    for (int i = 0; i < 40; ++i) {
        ASSERT_TRUE(session.tick());
        fired = std::max<long>(fired, own_shots());
    }
    EXPECT_GT(fired, 0);
    wanted->fire = false;

    // Asking for the spindrive in a battle is refused as the key would be.
    wanted->now.spindrive = true;
    ASSERT_TRUE(session.tick());
    EXPECT_EQ(session.screens().top(), fight);
    EXPECT_FALSE(fight->banner().empty());
}

TEST(lightspeed_slice, the_quick_layer_turns_the_ship_faster_and_leaves_it_alone_from_the_turret) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test_support::load_original(files, starspeed::test_files::temp_root() /
                                                                  "starspeed_quick_slice_test");
    ASSERT_TRUE(game);
    game.value()->set_flight_controls(games::controls::find_flight_layer("quick"));
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    while (fight->coming_in())
        ASSERT_TRUE(session.tick());
    const auto next_frame = [&] {
        for (const int at = fight->frames(); fight->frames() == at;)
            ASSERT_TRUE(session.tick());
    };
    const auto turned_since = [&](std::uint16_t before) {
        return std::abs(
            static_cast<std::int16_t>(fight->sim().dos()->world_ref().objects[0].heading - before));
    };

    // A held key turns the ship a quarter of its turn of a second in each frame, 3.75 times the original's.
    const int most = fight->sim().dos()->world_ref().objects[0].turn_rate / 4;
    session.feed({starspeed::input::input_event::kind::button, "key:right", true, 0, 0});
    next_frame();
    for (int i = 0; i < 5; ++i) {
        const auto before = fight->sim().dos()->world_ref().objects[0].heading;
        next_frame();
        EXPECT_NEAR(turned_since(before), most, 8);
    }
    session.feed({starspeed::input::input_event::kind::button, "key:right", false, 0, 0});
    next_frame();
    next_frame();

    // From the turret neither the mouse nor the keys turn the ship.
    session.tap("key:space");
    ASSERT_EQ(fight->sim().dos()->world_ref().viewpoint, 1);
    next_frame();
    const auto course = fight->sim().dos()->world_ref().objects[0].heading;
    session.feed({starspeed::input::input_event::kind::button, "key:right", true, 0, 0});
    for (int i = 0; i < 8; ++i) {
        session.feed({starspeed::input::input_event::kind::pointer, {}, false, 40 * i, 10 * i});
        next_frame();
    }
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].heading, course);
    session.feed({starspeed::input::input_event::kind::button, "key:right", false, 0, 0});
    next_frame();
    next_frame();

    // The turret is left aiming as it is: mouse movement not yet turned into a turn does not go to the ship, and
    // the turret is found aiming the same way however the ship has turned meanwhile.
    const auto aim = [&] {
        const auto& turret = fight->sim().dos()->world_ref().objects[1];
        return std::array{turret.heading, turret.pitch, turret.roll};
    };
    const auto left_at = aim();
    ASSERT_NE(left_at[0], course);
    session.feed({starspeed::input::input_event::kind::pointer, {}, false, 300, 100});
    session.tap("key:space"); // (no craft is out: back to the ship)
    ASSERT_EQ(fight->sim().dos()->world_ref().viewpoint, 0);
    next_frame();
    next_frame();
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].heading, course);
    session.feed({starspeed::input::input_event::kind::button, "key:right", true, 0, 0});
    for (int i = 0; i < 4; ++i)
        next_frame();
    session.feed({starspeed::input::input_event::kind::button, "key:right", false, 0, 0});
    next_frame();
    next_frame();
    const auto new_course = fight->sim().dos()->world_ref().objects[0].heading;
    ASSERT_NE(new_course, course);
    session.tap("key:space");
    ASSERT_EQ(fight->sim().dos()->world_ref().viewpoint, 1);
    EXPECT_EQ(aim(), left_at);
    next_frame();
    next_frame();
    EXPECT_EQ(aim(), left_at);
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].heading, new_course);
}

TEST(lightspeed_slice, what_the_toggle_keys_change_is_there_at_the_next_start) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const auto file =
        starspeed::test_files::temp_root() / "starspeed_toggle_slice_test" / "settings.toml";
    fs::remove_all(file.parent_path());
    const auto run = [&](const auto& play) {
        vfs::vfs files;
        auto src = vfs::directory_source::open(dir);
        ASSERT_TRUE(src);
        files.mount("game", std::move(*src));
        auto game = starspeed::test_support::load_original(files, file.parent_path());
        ASSERT_TRUE(game);
        std::ifstream in(file);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const auto values = starspeed::settings::parse_settings(text);
        ASSERT_TRUE(values);
        const auto kept = std::make_shared<games::preferences>(*values, file);
        game.value()->set_preferences(kept);
        games::session session(game.value()->font(), games::ui::default_bindings());
        session.set_preferences(kept);
        session.screens().push(game.value()->make_title_screen());
        session.tap("key:return");
        session.screens().push(game.value()->make_combat(2, 2));
        auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        ASSERT_NE(fight, nullptr);
        while (fight->coming_in())
            ASSERT_TRUE(session.tick());
        play(session, *kept);
    };
    const auto alt = [](games::session& session, const std::string& key) {
        session.feed({starspeed::input::input_event::kind::button, "key:left_alt", true, 0, 0});
        session.tap(key);
        session.feed({starspeed::input::input_event::kind::button, "key:left_alt", false, 0, 0});
        for (int i = 0; i < 10; ++i)
            ASSERT_TRUE(session.tick());
    };
    run([&](games::session& session, games::preferences&) {
        EXPECT_TRUE(session.sound_on());
        alt(session, "key:a");
        alt(session, "key:d");
        alt(session, "key:v");
    });
    run([&](games::session& session, games::preferences& kept) {
        EXPECT_TRUE(kept.values().controls.airplane);
        EXPECT_EQ(kept.values().video.detail, 2);
        EXPECT_FALSE(session.sound_on());
        alt(session, "key:d"); // (from the detail remembered)
        EXPECT_EQ(kept.values().video.detail, 1);
    });
    fs::remove_all(file.parent_path());
}

TEST(lightspeed_slice, settings_follows_the_first_menus_own_lines_and_its_changes_apply) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test_support::load_original(files, starspeed::test_files::temp_root() /
                                                                  "starspeed_settings_slice_test");
    ASSERT_TRUE(game);
    const auto kept = std::make_shared<games::preferences>(starspeed::settings::settings{});
    game.value()->set_preferences(kept);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.set_preferences(kept);
    session.screens().push(game.value()->make_title_screen()); // (which is the first menu)
    const auto settle = [&] {
        for (int i = 0; i < 3; ++i)
            ASSERT_TRUE(session.tick());
    };
    settle();
    auto* first = dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top());
    ASSERT_NE(first, nullptr);
    const auto choose = [&](int down) {
        for (int i = 0; i < down; ++i) {
            session.tap("key:down");
            settle();
        }
        session.tap("key:return");
        settle();
    };
    choose(5); // the line below the original's five
    auto* top = session.screens().top();
    ASSERT_NE(top, first);
    choose(0); // Controls
    EXPECT_FALSE(session.captures_mouse());
    choose(0); // Flight controls
    EXPECT_EQ(kept->values().controls.flight, "quick");
    choose(1); // Mouse speed
    EXPECT_EQ(kept->values().controls.mouse_speed, 1.25);
    session.tap("key:left");
    settle();
    EXPECT_EQ(kept->values().controls.mouse_speed, 1.0);
    session.tap("key:escape");
    settle();
    EXPECT_EQ(session.screens().top(), top);
    choose(2); // Sound
    choose(0);
    EXPECT_FALSE(session.sound_on());
    EXPECT_EQ(kept->values().audio.device, "adlib");
    choose(4); // Device
    EXPECT_EQ(kept->values().audio.device, "mt32");
    kept->set_mt32_missing("no MT-32 ROMs");
    session.tap("key:return");
    settle();
    EXPECT_EQ(kept->values().audio.device, "mt32") << "an MT-32 that cannot be had leaves the choice alone";
    kept->set_mt32_missing({});
    kept->change([](starspeed::settings::settings& s) { s.audio.mt32_roms = "/roms"; });
    session.tap("key:escape");
    settle();
    session.tap("key:up");
    settle();
    choose(0); // Keys
    auto* groups = session.screens().top();
    choose(3); // Fight
    auto* keys = dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top());
    ASSERT_NE(keys, nullptr);
    ASSERT_NE(keys, groups);
    // (The attitude hold's key does nothing in the original's fights, and is not offered.)
    for (const auto& item : keys->items())
        EXPECT_EQ(item.label.find("spin hold"), std::string::npos) << item.label;
    const auto fire = [] {
        const auto& table = games::ui::binding_table();
        int at = 0;
        for (const auto& e : table)
            // (The Ctrl, which no key of the original's shares, is not offered either.)
            if (e.action.starts_with("flight.") && e.action != "flight.ctrl") {
                if (e.action == "flight.fire")
                    break;
                ++at;
            }
        return at;
    }();
    choose(fire);
    ASSERT_TRUE(keys->capturing());
    session.tap("key:escape"); // (which gives it up, and is not backing out)
    settle();
    EXPECT_EQ(session.screens().top(), keys);
    EXPECT_FALSE(keys->capturing());
    session.tap("key:return");
    settle();
    session.tap("key:p");
    settle();
    EXPECT_EQ(session.bindings().codes("flight.fire"),
              (std::vector<std::string>{"key:p", "pad:south", "mouse:left"}));
    EXPECT_EQ(games::ui::actions_sharing(session.bindings(), "flight.fire"),
              (std::vector<std::string>{"flight.probe"}));
    session.tap("key:escape");
    settle();
    session.tap("key:escape");
    settle();
    ASSERT_EQ(session.screens().top(), top);
    choose(4); // Restore all defaults (the choice moves on from Keys)
    EXPECT_EQ(kept->values().audio.device, "adlib");
    EXPECT_EQ(kept->values().audio.mt32_roms, "/roms") << "where the ROMs are is kept";
    EXPECT_EQ(session.bindings().codes("flight.fire"), games::ui::default_bindings().codes("flight.fire"));
    EXPECT_EQ(kept->values().controls.flight, "original");
    EXPECT_TRUE(session.sound_on());
    session.tap("key:escape");
    settle();
    EXPECT_EQ(session.screens().top(), first);

    // The pointer chooses the line it is over, and a click takes it; one beside the lines does nothing.
    const auto point = [&](int x, int y) {
        session.feed({starspeed::input::input_event::kind::pointer, {}, false, x, y});
        settle();
    };
    const auto click = [&] {
        session.tap("mouse:left");
        settle();
    };
    auto* menu = dynamic_cast<games::screens::cockpit_menu_screen*>(first);
    point(100, 35); // (seven lines: they stand a little higher)
    point(160, 35);
    EXPECT_EQ(menu->selected(), 0u);
    point(160, 48);
    EXPECT_EQ(menu->selected(), 1u);
    point(160, 150);
    click();
    EXPECT_EQ(session.screens().top(), first);
    point(160, 31 + 10 * 5 + 5);
    EXPECT_EQ(menu->selected(), 5u);
    click();
    EXPECT_NE(session.screens().top(), first) << "the sixth line is Settings";
}
