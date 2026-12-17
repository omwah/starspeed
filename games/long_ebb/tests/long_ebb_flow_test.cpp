// The play flow of The Long Ebb around the cockpit, each stage with the keys and the pointer a
// player uses: the chart's free pointer, the journey in the cockpit, the arrival, the probe and
// the page it brings, the scan, talking as the only trading, and leaving a talk for the cockpit.
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "audio/sound_driver.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/encounters.h"
#include "games/common/hooks/game_data.h"
#include "games/common/pack/pack_game.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// Writes the picture as `name`.png into the folder LONG_EBB_SHOTS names, if the environment names
/// one: the tests keep no picture otherwise.
void keep(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("LONG_EBB_SHOTS");
    if (!folder)
        return;
    const auto png = formats::encode_png(image);
    if (!png)
        return;
    std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
    out.write(reinterpret_cast<const char*>(png->data()),
              static_cast<std::streamsize>(png->size()));
}

/// Moves the pointer to a place of the screen and lets the screen see it.
void point_at(play& game, int x, int y) {
    game.walk->feed({input::input_event::kind::pointer, {}, false, x, y});
    game.walk->run_ticks(2);
}

/// Presses and lets go of the left button of the mouse where the pointer is.
void click(play& game) {
    game.walk->feed(key("mouse:left", true));
    game.walk->run_ticks(1);
    game.walk->feed(key("mouse:left", false));
    game.walk->run_ticks(2);
}

/// The chart on top of the screens, if it is.
games::screens::starmap_screen* chart_of(play& game) {
    return dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
}

/// Moves the pointer onto the system at `index` (a little off its middle).
void over_system(play& game, int index) {
    const auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    const auto at = map->shown_at(game.system(index));
    ASSERT_TRUE(at);
    point_at(game, map->places().view.x + at->x + 9, map->places().view.y + at->y + 7);
}

} // namespace

TEST(long_ebb_flow, the_chart_has_a_free_pointer_that_chooses_the_system_under_it_at_once) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_pointer");
    ASSERT_TRUE(game.begin());
    auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    EXPECT_TRUE(map->roams()) << "the pointer roams the whole of the map";
    EXPECT_FALSE(map->captures_mouse()) << "the pointer is free, not steering the view";
    // Nowhere near a system, nothing is marked.
    point_at(game, 1700, 1000);
    EXPECT_FALSE(map->hovered());
    // Over each system in turn it is marked and chosen, without a click, and the bar gives its
    // name and how far it is.
    for (int index = 1; index < 7; ++index) {
        over_system(game, index);
        ASSERT_TRUE(map->hovered()) << index;
        EXPECT_EQ(map->hovered().value(), static_cast<std::size_t>(index));
        EXPECT_EQ(map->selected(), game.system(index)) << "the pointer chose it";
        EXPECT_EQ(game.walk->screen_name(), "chart") << "and did not go";
        const auto line = map->chosen_line();
        EXPECT_NE(line.find(game.info(index).name), std::string::npos) << line;
        EXPECT_NE(line.find("Distance: "), std::string::npos) << line;
    }
    // The pointer over no system leaves the choice as it was, and no tip is drawn beside it.
    const auto last = map->selected();
    point_at(game, 1700, 1000);
    EXPECT_FALSE(map->hovered());
    EXPECT_EQ(map->selected(), last);
    over_system(game, 3);
    keep(game.walk->picture(), "chart_pointer_hover");
}

TEST(long_ebb_flow, a_click_on_the_chosen_system_goes_and_a_click_away_from_every_system_does_not) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_click");
    ASSERT_TRUE(game.begin());
    auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    const auto before = map->selected();
    over_system(game, 2);
    ASSERT_NE(before, game.system(2));
    EXPECT_EQ(map->selected(), game.system(2)) << "the pointer alone chooses it";
    EXPECT_EQ(game.walk->screen_name(), "chart");
    keep(game.walk->picture(), "chart_pointer_chosen");
    // A click away from every system changes nothing.
    point_at(game, 1700, 1000);
    EXPECT_FALSE(map->hovered());
    click(game);
    EXPECT_EQ(map->selected(), game.system(2));
    EXPECT_EQ(game.walk->screen_name(), "chart");
    // The pointer, moved onto the chosen system again, rests on it, and a click goes.
    over_system(game, 2);
    click(game);
    EXPECT_NE(game.walk->screen_name(), "chart") << "a click on the chosen system goes";
    EXPECT_EQ(game.walk->screen_name(), "scene3d.first_departure")
        << "the first departure from Harbour is shown";
    ASSERT_TRUE(skip_scenes(*game.walk));
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "the journey is shown from the cockpit";
}

TEST(long_ebb_flow, a_click_on_a_system_a_key_chose_away_from_chooses_it_and_does_not_go) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_click_other");
    ASSERT_TRUE(game.begin());
    auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    over_system(game, 2);
    ASSERT_EQ(map->selected(), game.system(2));
    // (A key moves the choice on; the pointer has not moved.)
    ASSERT_TRUE(press(*game.walk, "key:right"));
    ASSERT_NE(map->selected(), game.system(2));
    click(game);
    EXPECT_EQ(map->selected(), game.system(2)) << "the click chooses the system under the pointer";
    EXPECT_EQ(game.walk->screen_name(), "chart") << "and does not go";
}

TEST(long_ebb_flow,
     a_pointer_resting_over_a_system_as_the_chart_opens_chooses_nothing_and_goes_nowhere) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_resting");
    ASSERT_TRUE(game.begin());
    ASSERT_NE(chart_of(game), nullptr);
    // The pointer rests on system 2 and a key has moved the choice off it; a second chart (which
    // begins with the choice the first has) then opens, and a click comes in its first update.
    over_system(game, 2);
    ASSERT_TRUE(press(*game.walk, "key:right"));
    const auto first = chart_of(game)->selected();
    ASSERT_NE(first, game.system(2));
    for (const bool with_click : {false, true}) {
        auto chart = game.run.game->make_named("chart", {});
        auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
        ASSERT_NE(map, nullptr);
        game.run.session->screens().push(std::move(chart));
        if (with_click)
            game.walk->feed(key("mouse:left", true));
        game.walk->run_ticks(1);
        if (with_click)
            game.walk->feed(key("mouse:left", false));
        game.walk->run_ticks(2);
        EXPECT_EQ(game.walk->screen_name(), "chart") << "the click did not set out";
        EXPECT_EQ(map->selected(), first) << "a resting pointer chooses nothing";
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_flow, the_keys_choose_and_go_as_before_the_pointer_was_free) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_keys");
    ASSERT_TRUE(game.begin());
    auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    const auto first = map->selected();
    ASSERT_TRUE(press(*game.walk, "key:right"));
    EXPECT_NE(map->selected(), first) << "an arrow chooses the next system";
    ASSERT_TRUE(press(*game.walk, "key:left"));
    EXPECT_EQ(map->selected(), first);
    ASSERT_TRUE(press(*game.walk, "key:right"));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    EXPECT_NE(game.walk->screen_name(), "chart") << "Enter goes";
}

namespace {

/// The cockpit on top of the screens, if it is.
games::screens::combat_screen* cockpit_of(play& game) {
    return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
}

/// Chooses a system on the chart with the pointer and sets out with a click.
void set_out_by_clicks(play& game, int index) {
    over_system(game, index);
    click(game);
    // (The scene of the first departure from Harbour, which comes before the drive, is skipped.)
    skip_scenes(*game.walk);
}

} // namespace

TEST(long_ebb_flow, the_stars_streak_only_at_drive_speed_between_the_systems) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_streaks");
    ASSERT_TRUE(game.begin());
    // In a system, at the ship's own speed, the stars are all but points.
    auto still = game.run.game->make_named("cockpit", {});
    auto* const idle = dynamic_cast<games::screens::combat_screen*>(still.get());
    ASSERT_NE(idle, nullptr);
    EXPECT_LE(idle->streak_percent(), 10);
    // Between the systems the drive spins up: the streaks lengthen with the ship's speed to the
    // whole push.
    set_out_by_clicks(game, 2);
    auto* const drive = cockpit_of(game);
    ASSERT_NE(drive, nullptr);
    ASSERT_TRUE(drive->driving());
    const int first = drive->streak_percent();
    EXPECT_LE(first, 40) << "the drive begins slowly";
    int most = first, last = first;
    for (int tick = 0; tick < 400 && cockpit_of(game) == drive && drive->driving(); tick += 2) {
        game.walk->run_ticks(2);
        if (cockpit_of(game) != drive || !drive->driving())
            break;
        EXPECT_GE(drive->streak_percent(), last)
            << "the streaks only lengthen as the drive spins up";
        last = drive->streak_percent();
        most = std::max(most, last);
        if (tick == 56)
            keep(game.walk->picture(), "cockpit_drive_spinning_up");
    }
    EXPECT_EQ(most, 100) << "at light speed the whole push is drawn";
}

namespace {

/// The page of a system on top of the screens, if one is.
games::screens::system_screen* page_of(play& game) {
    return dynamic_cast<games::screens::system_screen*>(game.run.session->screens().top());
}

/// The index of the system called `name` (-1: none).
int index_named(play& game, const std::string& name) {
    for (int i = 0; i < 7; ++i)
        if (game.info(i).name == name)
            return i;
    return -1;
}

/// Flies from the chart to the system at `index` by its keys and waits for the cockpit at rest
/// there. `coming` says whether the cockpit was seen coming out of the drive. False if it never
/// rests there.
bool arrive_at(play& game, int index, bool& coming) {
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    if (!map)
        return false;
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    if (!map->select(game.system(index)) || !press(*game.walk, "key:return"))
        return false;
    coming = false;
    for (int tick = 0; tick < 8000; tick += 5) {
        if (!game.walk->run_ticks(5))
            return false;
        const auto here = game.run.game->world().get<games::location>(game.player()).system;
        if (here != game.system(index))
            continue;
        if (auto* const cockpit = cockpit_of(game); cockpit && cockpit->coming_in() && !coming) {
            coming = true;
            keep(game.walk->picture(), "arrival_coming_out_of_the_drive");
        }
        if (game.at_rest())
            return true;
    }
    return false;
}

} // namespace

TEST(long_ebb_flow, the_drive_hums_from_the_stars_streaking_to_the_arrival_and_falls_there) {
    SKIP_WITHOUT_LARGE_FILES();
    // Twice: with the drive's cues alone, whose voices are counted throughout, and with all the game's cues, in
    // which the way out of the drive (effect.cockpit.drive_slowing) sounds once beside the fall.
    for (const bool all_cues : {false, true}) {
        SCOPED_TRACE(all_cues ? "all the game's cues" : "the drive's cues alone");
        play game(all_cues ? "starspeed_long_ebb_flow_drive_sound_all" : "starspeed_long_ebb_flow_drive_sound");
        ASSERT_TRUE(game.begin());
        // (No fleet is met on the way: the drive's sound alone is counted.)
        const_cast<games::common::encounter_table*>(game.run.game->data().encounters_of(1))->meet_one_in =
            0x7fff;
        // The game's own cues over its own recordings, played into a mixer the session sounds in.
        games::hooks::game_data data;
        std::vector<std::string> warnings;
        ASSERT_TRUE(games::pack::read_pack_cues(game.run.files, data, warnings));
        ASSERT_TRUE(data.cues.find("effect.drive.run"));
        ASSERT_TRUE(data.cues.find("effect.cockpit.drive_slowing"));
        const auto text = game.run.files.read("cues.json");
        ASSERT_TRUE(text);
        auto every = nlohmann::json::parse(std::string(text->begin(), text->end()));
        nlohmann::json drive_only = {{"cues", nlohmann::json::object()}};
        for (const auto& [name, cue] : every["cues"].items())
            if (name.starts_with("effect.drive."))
                drive_only["cues"][name] = cue;
        auto drive_cues = audio::cue_map::parse(drive_only.dump());
        ASSERT_TRUE(drive_cues);
        struct no_driver final : audio::sound_driver {
            void play(int, int) override {}
            void stop() override {}
            void tick() override {}
        } driver;
        audio::mixer mixed;
        audio::cue_player player(all_cues ? data.cues : *drive_cues, driver);
        player.set_stop("control.stop");
        player.play_recordings(mixed, [&](std::string_view path) { return game.run.files.read(path); });
        game.run.session->set_sound(&player);
        // Setting out: the stars begin to streak and the hum begins, one voice, the whole spin-up (with all the
        // cues the engines' start sounds with it).
        EXPECT_EQ(mixed.effects_playing(), 0);
        set_out_by_clicks(game, 2);
        auto* const drive = cockpit_of(game);
        ASSERT_NE(drive, nullptr);
        ASSERT_TRUE(drive->driving());
        game.walk->run_ticks(4);
        if (!all_cues) {
            EXPECT_EQ(mixed.effects_playing(), 1);
        }
        std::vector<std::int16_t> out(2 * 2205);
        mixed.render(out, 22050);
        EXPECT_TRUE(std::ranges::any_of(out, [](std::int16_t s) { return s != 0; })) << "it is heard";
        // The rush runs to its end and the cockpit goes on to the way in: the hum is faded out and the
        // fall, which is a voice of its own, plays; the way in does not play it again.
        bool coming = false;
        for (int tick = 0; tick < 8000 && !coming; tick += 2) {
            game.walk->run_ticks(2);
            const auto* const now = cockpit_of(game);
            coming = now && now->coming_in();
            if (!all_cues) {
                EXPECT_LE(mixed.effects_playing(), 2) << "tick " << tick;
            }
        }
        ASSERT_TRUE(coming);
        game.walk->run_ticks(2);
        mixed.render(out, 22050); // (a tenth of a second: the hum's fade is done)
        if (all_cues)
            EXPECT_EQ(mixed.effects_playing(), 2) << "the fall and the way out of the drive, once each";
        else
            EXPECT_EQ(mixed.effects_playing(), 1) << "only the fall";
        // A fall lasts 1.8 seconds, and then nothing of the drive sounds.
        std::vector<std::int16_t> rest(2 * 22050 * 3);
        mixed.render(rest, 22050);
        EXPECT_EQ(mixed.effects_playing(), 0);
    }
}

TEST(long_ebb_flow, an_arrival_is_the_cockpit_at_the_system_and_the_page_comes_only_with_a_probe) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_arrival");
    ASSERT_TRUE(game.begin());
    const int margin = index_named(game, "Margin");
    ASSERT_GE(margin, 0);
    bool coming = false;
    ASSERT_TRUE(arrive_at(game, margin, coming)) << game.walk->screen_name();
    EXPECT_TRUE(coming) << "the ship comes out of the drive in the cockpit, no page opens";
    keep(game.walk->picture(), "arrival_at_rest");
    // Nothing of the system is reachable from the cockpit but by the probe.
    EXPECT_EQ(page_of(game), nullptr);
    ASSERT_TRUE(game.probe());
    ASSERT_NE(page_of(game), nullptr);
    EXPECT_EQ(page_of(game)->chosen_line(), 0) << "the page opens on the talk line";
    EXPECT_NE(game.info(margin).trailer[2], 0)
        << "one probe reads the deposits as well as who is there";
    keep(game.walk->picture(), "probe_page_after_scan");
    // Leaving the page is back to the cockpit.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
    // A second probe brings the page again and changes nothing.
    ASSERT_TRUE(game.probe());
    EXPECT_NE(game.info(margin).trailer[2], 0);
}

TEST(long_ebb_flow, a_people_in_feud_keep_the_scan_of_their_home_and_the_scan_is_saved) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_scan");
    ASSERT_TRUE(game.begin());
    // The Orrow quarrel with the tug from the first day (a grievance of 16): Anvil is their home.
    const int anvil = index_named(game, "Anvil");
    ASSERT_GE(anvil, 0);
    ASSERT_GE(game.var("species.3.standing"), 14);
    ASSERT_TRUE(game.fly_to(anvil));
    ASSERT_TRUE(game.probe());
    EXPECT_EQ(game.info(anvil).trailer[2], 0) << "the first probe is refused the scan";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_TRUE(game.probe()) << "the page is brought up again";
    EXPECT_EQ(game.info(anvil).trailer[2], 0) << "the Orrow do not have their home scanned";
    keep(game.walk->picture(), "scan_refused_in_feud");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    // Once the quarrel is mended the same probe scans, and the scan is kept by a save and a load.
    game.vars()["species.3.standing"] = 0;
    ASSERT_TRUE(game.probe());
    EXPECT_NE(game.info(anvil).trailer[2], 0);
    ASSERT_TRUE(game.run.game->save_to(game.run.game->save_file_named("scanned")));
    game.run.game->world().get<games::star_system_info>(game.system(anvil)).trailer[2] = 0;
    auto loaded = game.run.game->load_from(game.run.game->save_file_named("scanned"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_NE(game.info(anvil).trailer[2], 0) << "the scan is saved";
}

TEST(long_ebb_flow, a_people_in_feud_still_keep_the_scan_of_their_home_after_a_save_and_a_load) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_scan_loaded");
    ASSERT_TRUE(game.begin());
    const int anvil = index_named(game, "Anvil");
    ASSERT_GE(anvil, 0);
    ASSERT_GE(game.var("species.3.standing"), 14);
    ASSERT_TRUE(game.fly_to(anvil));
    ASSERT_TRUE(game.run.game->save_to(game.run.game->save_file_named("feud")));
    auto loaded = game.run.game->load_from(game.run.game->save_file_named("feud"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(game.info(anvil).trailer[5], 2) << "the home is read back from the saved kind";
    while (!game.run.session->screens().empty())
        game.run.session->screens().pop();
    game.run.session->screens().push(std::move(*loaded));
    game.walk->run_ticks(10);
    ASSERT_TRUE(game.probe());
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_TRUE(game.probe());
    EXPECT_EQ(game.info(anvil).trailer[2], 0) << "the Orrow still do not have their home scanned";
}

namespace {

/// Takes the marks of what the ship has done at each system out of a saved game's text, as a save
/// from before they were kept has it.
void strip_marks(nlohmann::json& j) {
    if (j.is_object()) {
        for (const char* key : {"visited", "scanned", "taken"})
            j.erase(key);
        for (auto& [key, value] : j.items())
            strip_marks(value);
    } else if (j.is_array()) {
        for (auto& value : j)
            strip_marks(value);
    }
}

} // namespace

TEST(long_ebb_flow, a_save_from_before_the_marks_were_kept_knows_the_place_the_ship_is_at) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_old_marks");
    ASSERT_TRUE(game.begin());
    const auto file = game.run.game->save_file_named("old_marks");
    ASSERT_TRUE(game.run.game->save_to(file));
    std::ifstream in(file);
    auto doc = nlohmann::json::parse(in);
    in.close();
    strip_marks(doc);
    std::ofstream(file) << doc.dump();
    ASSERT_EQ(game.info(1).trailer[1], 0) << "Margin is not known";
    for (const auto e : game.run.game->world().view<games::star_system_info>())
        game.run.game->world().get<games::star_system_info>(e).trailer[1] = 0;
    auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_NE(game.info(0).trailer[1], 0) << "the place the ship starts at is known";
    EXPECT_EQ(game.info(1).trailer[1], 0) << "another is not";
    // (The ship is at Harbour, which is its own people's.)
    const auto here = game.run.game->world().get<games::location>(game.player()).system;
    EXPECT_NE(game.run.game->world().get<games::star_system_info>(here).trailer[1], 0);
}

TEST(long_ebb_flow, leaving_a_talk_goes_back_to_the_cockpit_and_nothing_is_traded_from_the_page) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_talk");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(game.probe());
    // (The page has no trade line: its lines are talk, mine and leave.)
    EXPECT_NE(page_of(game)->chosen_action(), 1);
    ASSERT_TRUE(press(*game.walk, "key:return")) << "the talk line";
    ASSERT_NE(game.talk(), nullptr);
    game.speaker = 2;
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    for (int tick = 0; tick < 400 && game.walk->screen_name() != "cockpit"; tick += 5)
        ASSERT_TRUE(game.walk->run_ticks(5));
    EXPECT_EQ(game.walk->screen_name(), "cockpit") << "the end of the talk is the cockpit";
    keep(game.walk->picture(), "cockpit_after_the_talk");
}

namespace {

/// The ships of a people's fleet the cockpit on top holds (-1: no cockpit is on top).
int fleet_ships(play& game) {
    const auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    if (!cockpit)
        return -1;
    int found = 0;
    for (int i = 2; i < cockpit->sim().count(); ++i)
        found += is_enemy_ship(cockpit->sim().at(i)) && cockpit->sim().at(i).state() != 0;
    return found;
}

/// Waits for the cockpit to be on top and at rest after a talk or a drive.
void wait_for_rest(play& game) {
    for (int tick = 0; tick < 600 && !(game.walk->screen_name() == "cockpit" && game.at_rest());
         tick += 5)
        ASSERT_TRUE(game.walk->run_ticks(5));
}

/// Destroys the ships of the fleet the cockpit on top holds, and lets the win be seen.
void destroy_the_fleet(play& game) {
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    auto& world = wide_world_of(*cockpit);
    for (int i = 2; i < world.count; ++i) {
        const auto& o = world.bodies[static_cast<std::size_t>(i)];
        if (o.category == 5 && o.owner >= 2 && o.owner < 0x80 && o.state() != 0)
            world.remove(i);
    }
    game.walk->run_ticks(240);
    ASSERT_TRUE(cockpit->won());
}

/// Probes the page of the system, talks with its people and leaves the talk for the cockpit.
void talk_planet_side(play& game) {
    ASSERT_TRUE(game.probe());
    ASSERT_TRUE(press(*game.walk, "key:return")) << "the talk line";
    ASSERT_NE(game.talk(), nullptr);
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    wait_for_rest(game);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
}

} // namespace

TEST(long_ebb_flow, a_fleet_beaten_stays_gone_through_a_talk_planet_side_until_the_tug_jumps_away) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_flow_cleared");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    wait_for_rest(game);
    ASSERT_GT(fleet_ships(game), 0) << "the people's ships meet the tug";
    destroy_the_fleet(game);
    EXPECT_EQ(fleet_ships(game), 0);
    // (Talking with the people and leaving the planet: the ships are not back.)
    talk_planet_side(game);
    EXPECT_EQ(fleet_ships(game), 0) << "the beaten fleet stays gone for the visit";
    // (A jump away and back is a new arrival: the fleet may return.)
    ASSERT_TRUE(game.fly_to(2));
    wait_for_rest(game);
    ASSERT_TRUE(game.fly_to(1));
    wait_for_rest(game);
    EXPECT_GT(fleet_ships(game), 0) << "a new arrival meets the fleet again";
}
