// The Long Ebb, started from its own directory as the launcher starts a pack: it names its module,
// shows a 1920 by 1080 picture, plays its title with the tune, and goes from its menu to the map
// of the Shoal. Nothing here needs a file of an original game.
#include "audio/cue_map.h"
#include "audio/midi_render.h"
#include "audio/mixer.h"
#include "audio/mt32_music.h"
#include "audio/soundfont_check.h"
#include "formats/modern/audio_read.h"
#include "formats/modern/midi.h"
#include "formats/modern/midi_read.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/game_data.h"
#include "games/common/host/game_host.h"
#include "games/common/preferences.h"
#include "games/common/present/presentation.h"
#include "games/common/replay.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_module.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/pack/pack_game.h"
#include "render/raster.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The game's own cues over its own files, sounded into a mixer as the launcher sounds them (with
/// its music-off and stop cues), for as long as it is kept.
struct sounded {
    struct no_driver final : audio::sound_driver {
        void play(int, int) override {}
        void stop() override {}
        void tick() override {}
    } driver;
    audio::mixer mixed;
    audio::cue_player player;
    games::session& session;

    explicit sounded(long_ebb_run& run)
        : player(run.host->data().cues, driver), session(*run.session) {
        player.play_recordings(mixed, [&run](std::string_view path) { return run.files.read(path); });
        player.set_music_off("control.silence");
        player.set_stop("control.stop");
        session.set_sound(&player);
    }
    ~sounded() { session.set_sound(nullptr); }
    sounded(const sounded&) = delete;
    sounded& operator=(const sounded&) = delete;

    /// Lets `seconds` of the sound be heard.
    void hear(double seconds) {
        std::vector<std::int16_t> out(2 * static_cast<std::size_t>(seconds * 22050));
        mixed.render(out, 22050);
    }
};

} // namespace

TEST(long_ebb, names_its_module_and_the_picture_it_is_drawn_in) {
    SKIP_WITHOUT_LARGE_FILES();
    vfs::vfs files;
    auto source = vfs::directory_source::open(game_dir);
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    const auto manifest = games::pack::read_manifest(files, games::pack_module_names());
    ASSERT_TRUE(manifest) << manifest.error().message;
    EXPECT_EQ(manifest->id, "long-ebb");
    EXPECT_EQ(manifest->name, "The Long Ebb");
    EXPECT_EQ(manifest->runs_on, games::long_ebb::module_id);
    EXPECT_EQ(games::pack::module_of(*manifest), "starspeed.long_ebb");
    ASSERT_TRUE(manifest->display);
    EXPECT_EQ(manifest->display->width, 1920);
    EXPECT_EQ(manifest->display->height, 1080);
    EXPECT_TRUE(manifest->display->truecolour);
    // (All eight parts of the campaign are the game's.)
    ASSERT_TRUE(manifest->subsystems);
    EXPECT_EQ(manifest->subsystems->size(), 8u);
    // (The module is one a game made of files may run on, and it is one of the program's.)
    const auto names = games::pack_module_names();
    EXPECT_NE(std::ranges::find(names, games::long_ebb::module_id), names.end());
}

TEST(long_ebb, starts_to_its_title_then_its_menu_and_a_new_game_opens_the_chart_of_the_shoal) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_start"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    EXPECT_EQ(walk.screen_name(), "sequence.title");
    ASSERT_TRUE(walk.tick());
    const auto& title = run.session->draw();
    EXPECT_EQ(title.width, 1920);
    EXPECT_EQ(title.height, 1080);

    // A key ends the title; the menu is over the same picture.
    ASSERT_TRUE(through_the_title(walk));
    const auto menu_hash = walk.picture_hash();
    EXPECT_EQ(run.session->draw().width, 1920);

    // New game, its first line: the Warden on the ark's bridge, and when that is left the chart: a
    // map of the Shoal at the same size, its seven systems each a star where the chart's view puts
    // it.
    ASSERT_TRUE(new_game(walk));
    EXPECT_EQ(walk.screen_name(), "room.bridge");
    ASSERT_TRUE(leave_the_first_talk(walk, *run.session, *run.game));
    EXPECT_EQ(walk.screen_name(), "chart");
    EXPECT_NE(walk.picture_hash(), menu_hash);
    const auto& world = run.game->world();
    EXPECT_EQ(world.view<games::star_system_info>().size(), 7u);
    const auto* const map =
        dynamic_cast<games::screens::starmap_screen*>(run.session->screens().top());
    ASSERT_NE(map, nullptr);
    EXPECT_TRUE(map->is_map()) << "the chart is the game's map, not a list of names";
    EXPECT_EQ(map->layout().width, 1920);
    EXPECT_EQ(map->layout().height, 1080);
    const auto& chart = run.session->draw();
    ASSERT_EQ(chart.width, 1920);
    ASSERT_EQ(chart.height, 1080);
    ASSERT_EQ(chart.format, content::pixel_format::rgba8);
    const auto& view = map->places().view;
    for (const auto e : world.view<games::star_system_info>()) {
        const auto& info = world.get<games::star_system_info>(e);
        const auto at = map->shown_at(e);
        ASSERT_TRUE(at) << info.name;
        EXPECT_GE(at->x, 40) << info.name;
        EXPECT_LT(at->x, view.width - 40) << info.name;
        EXPECT_GE(at->y, 40) << info.name;
        EXPECT_LT(at->y, view.height - 40) << info.name;
    }
}

TEST(long_ebb, the_settings_page_is_drawn_in_the_games_own_frame_at_the_same_size) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_pages"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    const auto menu_hash = walk.picture_hash();
    // Settings is the third line, and the second (Load game, with no saved game) is passed over.
    ASSERT_TRUE(press(walk, "key:down"));
    ASSERT_TRUE(press(walk, "key:return"));
    for (int i = 0; i < 3 && walk.screen_name() != "settings"; ++i)
        ASSERT_TRUE(walk.run_ticks(1));
    ASSERT_EQ(walk.screen_name(), "settings");
    const auto& page = run.session->draw();
    EXPECT_EQ(page.width, 1920);
    EXPECT_EQ(page.height, 1080);
    // (The window is drawn over the menu: the picture is another.)
    EXPECT_NE(walk.picture_hash(), menu_hash);
}

TEST(long_ebb, every_settings_line_fits_the_frame_with_a_very_long_device_name) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_settings_fit"));
    ASSERT_TRUE(run.start());
    const std::string long_card =
        "vulkan, NVIDIA GeForce RTX 4090 Laptop GPU with a name no window holds, 555.42.06 "
        "(proprietary driver built for a kernel nobody has heard of)";
    run.preferences->set_graphics([&long_card] { return long_card; });
    run.preferences->set_mt32_missing(std::string(200, 'W'));
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    ASSERT_TRUE(press(walk, "key:down"));
    ASSERT_TRUE(press(walk, "key:return"));
    for (int i = 0; i < 3 && walk.screen_name() != "settings"; ++i)
        ASSERT_TRUE(walk.run_ticks(1));
    ASSERT_EQ(walk.screen_name(), "settings");
    // Every line of every page, as wide as the menu's text area at the most, in the menu's font.
    const auto lines_of_page = [&run] {
        const auto* const menu =
            dynamic_cast<const games::screens::cockpit_menu_screen*>(run.session->screens().top());
        std::vector<std::string> out;
        if (!menu) {
            ADD_FAILURE() << "not a menu";
            return out;
        }
        for (const auto& item : menu->items()) {
            out.push_back(item.label);
            EXPECT_LE(render::raster::text_width(menu->font(), item.label),
                      menu->page_layout().menu.text_w)
                << item.label;
        }
        return out;
    };
    EXPECT_GE(lines_of_page().size(), 5u);
    std::string graphics, device;
    for (int page = 0; page < 4; ++page) { // (Controls, Keys, Sound, Display)
        for (int i = 0; i < page; ++i)
            ASSERT_TRUE(press(walk, "key:down"));
        ASSERT_TRUE(press(walk, "key:return"));
        for (const auto& line : lines_of_page()) {
            if (line.starts_with("Graphics: "))
                graphics = line;
            if (line.starts_with("Device: "))
                device = line;
        }
        ASSERT_TRUE(press(walk, "key:escape"));
        ASSERT_EQ(walk.screen_name(), "settings");
        for (int i = 0; i < page; ++i)
            ASSERT_TRUE(press(walk, "key:up"));
    }
    EXPECT_TRUE(graphics.starts_with("Graphics: vulkan, NVIDIA")) << graphics;
    EXPECT_TRUE(graphics.ends_with("...")) << "the card's name is cut: " << graphics;
    EXPECT_TRUE(device.starts_with("Device: AdLib (WWW")) << device;
    EXPECT_TRUE(device.ends_with("...")) << device;
    // A name that fits is not touched.
    run.preferences->set_graphics([] { return std::string("vulkan, Card, 1.0"); });
    for (int i = 0; i < 3; ++i)
        ASSERT_TRUE(press(walk, "key:down"));
    ASSERT_TRUE(press(walk, "key:return"));
    bool seen = false;
    for (const auto& line : lines_of_page())
        if (line.starts_with("Graphics: ")) {
            EXPECT_EQ(line, "Graphics: vulkan, Card, 1.0");
            seen = true;
        }
    EXPECT_TRUE(seen);
}

TEST(long_ebb, plays_its_tune_at_the_title_from_its_own_files) {
    SKIP_WITHOUT_LARGE_FILES();
    vfs::vfs files;
    auto source = vfs::directory_source::open(game_dir);
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    games::hooks::game_data data;
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(files, data, warnings));
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(data.cues.soundfont(), "music/ebb.sf2");

    struct no_driver final : audio::sound_driver {
        void play(int, int) override { ++played; }
        void stop() override {}
        void tick() override {}
        int played = 0;
    } driver;
    audio::mixer mixed;
    audio::cue_player player(data.cues, driver);
    std::vector<std::string> trouble;
    player.on_trouble([&](std::string_view what) { trouble.emplace_back(what); });
    player.play_recordings(mixed, [&files](std::string_view path) { return files.read(path); });
    player.play("music.title");
    EXPECT_TRUE(mixed.music_playing());
    EXPECT_EQ(driver.played, 0) << "the tune is played from the game's files, not a driver";
    // (It is heard: the tune, played through the game's bank, is not silence.)
    std::vector<std::int16_t> out(2 * 22050);
    mixed.render(out, 22050);
    EXPECT_TRUE(std::ranges::any_of(out, [](std::int16_t sample) { return sample != 0; }));
    EXPECT_TRUE(trouble.empty()) << (trouble.empty() ? "" : trouble.front());
    // The effects the screens ask for by the program's own names are there, and so is the ending's
    // closing tune.
    for (const char* name :
         {"music.talk.vellid", "music.talk.orrow", "music.talk.sesh", "music.talk.warden",
          "music.ending.outcome_1", "music.ending.outcome_2", "music.ending.outcome_3",
          "effect.cockpit.main_gun", "effect.cockpit.explosion", "effect.cockpit.launch",
          "effect.cockpit.hit", "effect.cockpit.system_damaged", "effect.ui.confirm"})
        EXPECT_TRUE(data.cues.find(name)) << name;
    for (const int number : {3, 5, 6, 9, 10, 15})
        EXPECT_TRUE(data.cues.by_number(number)) << number;
    // Two hulls bumping (10 and 15: `bump_sound` and `heavy_sound` of rules/fight_world.json) have
    // sounds of their own, not the blow of a shot on the tug, and each is a recording that is among
    // the game's files.
    const auto recording_of = [&](int number) -> std::string {
        const auto* cue = data.cues.by_number(number);
        if (!cue || cue->sources.empty())
            return {};
        const auto* recording = std::get_if<audio::recording_source>(&cue->sources.front());
        return recording ? recording->file : std::string{};
    };
    EXPECT_EQ(recording_of(10), "audio/bump.wav");
    EXPECT_EQ(recording_of(15), "audio/bump_heavy.wav");
    // A craft's blasters (3) and the tug's gun (6) are two sounds.
    EXPECT_EQ(recording_of(3), "audio/blaster.wav");
    EXPECT_EQ(recording_of(6), "audio/lance.wav");
}

TEST(long_ebb, each_composed_piece_plays_on_the_mt32_then_from_its_recording_then_on_the_bank) {
    SKIP_WITHOUT_LARGE_FILES();
    vfs::vfs files;
    auto source = vfs::directory_source::open(game_dir);
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    games::hooks::game_data data;
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(files, data, warnings));
    // Each piece: its cue, its files' name, how long one pass lasts (tools/music_import.py --list) and
    // the ticks its sources give.
    struct piece {
        const char* cue;
        const char* name;
        double seconds;
        std::uint32_t ticks;
        bool loops = true; ///< (an ending plays once, and the ending waits for it)
    };
    constexpr piece pieces[] = {
        {"music.title", "title", 48.0, 3360},
        {"music.talk.vellid", "talk_vellid", 55.862069, 3911},
        {"music.talk.orrow", "talk_orrow", 54.545455, 3819},
        {"music.talk.sesh", "talk_sesh", 51.428571, 3601},
        {"music.talk.warden", "talk_warden", 68.571429, 4801},
        {"music.ending.outcome_1", "ending_wintering", 53.333333, 3734, false},
        {"music.ending.outcome_2", "ending_cast_off", 48.0, 3360, false},
        {"music.ending.outcome_3", "ending_fair_wind", 50.526316, 3537, false},
        {"music.flight.early", "flight_early", 137.142857, 9601},
        {"music.flight.middle", "flight_middle", 138.947368, 9727},
        {"music.flight.late", "flight_late", 137.142857, 9601},
        {"music.fight.early", "fight_early", 60.952381, 4267},
        {"music.fight.middle", "fight_middle", 58.181818, 4073},
        {"music.fight.late", "fight_late", 54.857143, 3840}};
    for (const auto& p : pieces) {
        SCOPED_TRACE(p.cue);
        const auto* cue = data.cues.find(p.cue);
        ASSERT_TRUE(cue);
        ASSERT_EQ(cue->sources.size(), 3u);
        const auto* mt32 = std::get_if<audio::mt32_source>(&cue->sources[0]);
        const auto* recording = std::get_if<audio::recording_source>(&cue->sources[1]);
        const auto* midi = std::get_if<audio::midi_source>(&cue->sources[2]);
        ASSERT_TRUE(mt32 && recording && midi) << "the MT-32, then the recording, then the bank";
        const std::string name = p.name;
        EXPECT_EQ(mt32->file, "music/" + name + "_mt32.mid");
        EXPECT_EQ(recording->file, "audio/" + name + "_gm.ogg");
        EXPECT_EQ(midi->file, "music/" + name + "_gm.mid");
        EXPECT_EQ(mt32->loop, p.loops);
        EXPECT_EQ(recording->loop, p.loops);
        EXPECT_EQ(midi->loop, p.loops);
        EXPECT_EQ(cue->closing, !p.loops);
        EXPECT_EQ(mt32->length_ticks, p.ticks);
        EXPECT_EQ(recording->length_ticks, p.ticks);
        EXPECT_EQ(midi->length_ticks, p.ticks);
        // The MT-32 file is read as the game reads it (no ROM is needed for that) and lasts one pass.
        const auto mt32_bytes = files.read(mt32->file);
        ASSERT_TRUE(mt32_bytes);
        const auto mt32_file = formats::decode_midi(*mt32_bytes);
        ASSERT_TRUE(mt32_file);
        const auto song = audio::mt32_song::make(*mt32_file);
        ASSERT_TRUE(song);
        EXPECT_NEAR(static_cast<double>(song->length()) / 1e9, p.seconds, 0.001);
        EXPECT_EQ(song->facts().foreign_system, 0u);
        // The recording is exactly one pass of the MT-32 file, so that it loops in time with the music:
        // 44,100 frames a second, in stereo.
        const auto ogg = files.read(recording->file);
        ASSERT_TRUE(ogg);
        const auto clip = formats::decode_audio(*ogg);
        ASSERT_TRUE(clip);
        EXPECT_EQ(clip->rate, 44100);
        EXPECT_EQ(clip->channels, 2);
        EXPECT_EQ(static_cast<double>(clip->frames()),
                  std::round(static_cast<double>(song->length()) * 44100 / 1e9));
        // The General MIDI file is as long, and plays on the game's bank.
        const auto gm_bytes = files.read(midi->file);
        ASSERT_TRUE(gm_bytes);
        const auto gm = formats::decode_midi(*gm_bytes);
        ASSERT_TRUE(gm);
        const auto gm_song = audio::mt32_song::make(*gm);
        ASSERT_TRUE(gm_song);
        EXPECT_EQ(gm_song->length(), song->length());
        const auto bank = files.read("music/ebb.sf2");
        ASSERT_TRUE(bank);
        const auto played = audio::render_midi(*gm, *bank, 22050);
        ASSERT_TRUE(played);
        EXPECT_TRUE(std::ranges::any_of(played->samples, [](std::int16_t s) { return s != 0; }));
        EXPECT_TRUE(std::ranges::none_of(played->samples, [](std::int16_t s) {
            return s == 32767;
        })) << "it is not too loud for the bank's player";
    }
    // A talk asks for its people's tune by the number in species.json, and for the silence by the
    // number of control.silence's source, which fades the tune out.
    const auto* silence = data.cues.find("control.silence");
    ASSERT_TRUE(silence);
    EXPECT_EQ(silence->when_recorded, audio::cue::follow::fade_out);
    ASSERT_NE(silence->effect, 0);
    EXPECT_EQ(data.cues.by_number(silence->effect), silence);
}

TEST(long_ebb, a_talk_plays_its_peoples_tune_and_fades_it_when_it_is_left) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_talk_tune"));
    ASSERT_TRUE(run.start());
    // (The game's cues in its data, as the launcher reads them.)
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(run.files, run.host->data_to_set(), warnings));
    EXPECT_TRUE(warnings.empty());
    // Each people's talk tune names its own cue.
    for (const auto& [species, name] : {std::pair{2, "vellid"}, std::pair{3, "orrow"}, std::pair{4, "sesh"},
                                        std::pair{5, "warden"}}) {
        const auto* traits = run.host->data().traits(species);
        ASSERT_TRUE(traits && traits->presentation.talk_tune) << name;
        const auto* cue = run.host->data().cues.by_number(*traits->presentation.talk_tune);
        ASSERT_TRUE(cue) << name;
        EXPECT_EQ(cue->name, std::string("music.talk.") + name);
    }
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    // The game's own cues over its own files, sounded from here on as the launcher sounds them (the
    // title's tune is not playing).
    sounded sound(run);
    EXPECT_FALSE(sound.mixed.music_playing());
    ASSERT_TRUE(new_game(walk));
    ASSERT_EQ(walk.screen_name(), "room.bridge") << "a new game begins on the ark's bridge";
    walk.run_ticks(2);
    EXPECT_TRUE(sound.mixed.music_playing()) << "the Warden's tune plays in the talk";
    ASSERT_TRUE(leave_the_talk(walk, *run.session));
    // Left, the tune fades over a second: still heard half a second on, gone after it.
    sound.hear(0.5);
    EXPECT_TRUE(sound.mixed.music_playing()) << "the tune fades, and is not cut";
    sound.hear(0.6);
    EXPECT_FALSE(sound.mixed.music_playing()) << "the tune is faded out when the talk is left";
}

TEST(long_ebb, the_cockpit_plays_the_music_of_its_stage_and_begins_it_again_after_a_cut) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_flight_music"));
    ASSERT_TRUE(run.start());
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(run.files, run.host->data_to_set(), warnings));
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    sounded sound(run);
    ASSERT_TRUE(new_game(walk));
    ASSERT_TRUE(leave_the_talk(walk, *run.session));
    ASSERT_EQ(walk.screen_name(), "cockpit");
    const auto set_day = [&](std::int64_t day) {
        auto& world = run.game->world();
        for (const auto e : world.view<games::player_tag, games::variables>())
            world.get<games::variables>(e).values["mod.long-ebb.day"] = day;
    };
    // What played before (the talk's tune) has a second to fade, and then the flight's begins.
    ASSERT_TRUE(walk.run_ticks(30));
    EXPECT_EQ(sound.player.tune(), "");
    ASSERT_TRUE(walk.run_ticks(60));
    EXPECT_EQ(sound.player.tune(), "music.flight.early");
    EXPECT_TRUE(sound.mixed.music_playing());
    // The days do not change a tune that plays.
    set_day(16);
    ASSERT_TRUE(walk.run_ticks(100));
    EXPECT_EQ(sound.player.tune(), "music.flight.early");
    // The pause cuts it, and the cockpit begins one again: the stage's, as the days now have it.
    press(walk, "key:escape");
    ASSERT_NE(walk.screen_name(), "cockpit");
    EXPECT_EQ(sound.player.tune(), "");
    EXPECT_FALSE(sound.mixed.music_playing());
    press(walk, "key:escape");
    ASSERT_EQ(walk.screen_name(), "cockpit");
    ASSERT_TRUE(walk.run_ticks(80));
    EXPECT_EQ(sound.player.tune(), "music.flight.middle");
    // Each stage begins on the day a system drowns (clusters/1.json), and a cut of any kind is
    // made good.
    for (const auto& [day, name] : {std::pair{0, "music.flight.early"},
                                    {15, "music.flight.early"},
                                    {16, "music.flight.middle"},
                                    {29, "music.flight.middle"},
                                    {30, "music.flight.late"},
                                    {39, "music.flight.late"}}) {
        set_day(day);
        sound.player.play("control.silence");
        ASSERT_TRUE(walk.run_ticks(80));
        EXPECT_EQ(sound.player.tune(), name) << "day " << day;
        EXPECT_TRUE(sound.mixed.music_playing()) << "day " << day;
    }
    // Ships near that keep the peace leave the flight's tune; the first shot brings the fight's.
    run.session->screens().push(run.game->make_combat(4, 1, false));
    ASSERT_TRUE(walk.run_ticks(3));
    auto* const fight = dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
    ASSERT_TRUE(fight);
    wide_world_of(*fight).phase = 2;
    ASSERT_TRUE(walk.run_ticks(80));
    ASSERT_TRUE(fight->holds_a_fight());
    EXPECT_EQ(sound.player.tune(), "music.fight.late");
    EXPECT_TRUE(sound.mixed.music_playing());
}

TEST(long_ebb, the_cockpit_goes_the_same_whether_its_music_is_decoded_beside_the_game_or_in_it) {
    SKIP_WITHOUT_LARGE_FILES();
    // What the game came to at each tick, and the tune it was told of.
    using course = std::vector<std::pair<std::uint64_t, std::string>>;
    const auto fly = [](bool background, const char* dir, course& out) {
        long_ebb_run run(fresh_dir(dir));
        ASSERT_TRUE(run.start());
        std::vector<std::string> warnings;
        ASSERT_TRUE(games::pack::read_pack_cues(run.files, run.host->data_to_set(), warnings));
        games::headless_run walk(*run.session);
        ASSERT_TRUE(through_the_title(walk));
        sounded sound(run);
        sound.player.decode_in_background(background);
        ASSERT_TRUE(new_game(walk));
        ASSERT_TRUE(leave_the_talk(walk, *run.session));
        const auto ticks = [&](int count) {
            for (int i = 0; i < count; ++i) {
                ASSERT_TRUE(walk.run_ticks(1));
                sound.player.tick();
                out.emplace_back(run.game->state_hash(), sound.player.tune());
            }
        };
        ticks(100);
        // (A fight at once, its tune not read ahead.)
        run.session->screens().push(run.game->make_combat(4, 1, false));
        ticks(1);
        auto* const fight =
            dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
        ASSERT_TRUE(fight);
        wide_world_of(*fight).phase = 2;
        ticks(100);
        // The fight's tune is heard, a moment late if need be.
        EXPECT_EQ(sound.player.tune(), "music.fight.early");
        for (int i = 0; i < 10000 && !sound.mixed.music_playing(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            sound.player.tick();
        }
        EXPECT_TRUE(sound.mixed.music_playing());
    };
    course in_it, beside;
    fly(false, "starspeed_long_ebb_music_in", in_it);
    fly(true, "starspeed_long_ebb_music_beside", beside);
    EXPECT_EQ(in_it.size(), 201u);
    EXPECT_TRUE(in_it == beside);
}

TEST(long_ebb, a_game_loaded_from_a_talk_fades_the_talks_tune) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_talk_tune_load"));
    ASSERT_TRUE(run.start());
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(run.files, run.host->data_to_set(), warnings));
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    sounded sound(run);
    ASSERT_TRUE(new_game(walk));
    ASSERT_EQ(walk.screen_name(), "room.bridge");
    ASSERT_TRUE(leave_the_talk(walk, *run.session));
    ASSERT_EQ(walk.screen_name(), "cockpit");
    sound.hear(1.2);
    ASSERT_FALSE(sound.mixed.music_playing());
    // A game saved at the cockpit, then the Warden's talk again, and that game loaded from it with
    // the load key: the talk is not left by its own way out.
    ASSERT_TRUE(run.game->save_to(run.game->save_file_named("cockpit")));
    run.session->screens().apply(games::ui::screen_action::push(run.game->meet(5, 1)));
    walk.run_ticks(30);
    ASSERT_EQ(walk.screen_name(), "talk");
    EXPECT_TRUE(sound.mixed.music_playing()) << "the Warden's tune plays in the talk";
    walk.feed(key("key:left_alt", true));
    walk.run_ticks(1);
    press(walk, "key:l");
    walk.feed(key("key:left_alt", false));
    walk.run_ticks(6);
    ASSERT_EQ(walk.screen_name(), "file_dialog");
    for (const char c : std::string("cockpit"))
        press(walk, ("key:" + std::string(1, c)).c_str());
    press(walk, "key:return");
    walk.run_ticks(8);
    ASSERT_EQ(walk.screen_name(), "cockpit") << "the game is loaded";
    // The talk's tune fades as the game is loaded, as when the talk is left.
    sound.hear(0.5);
    EXPECT_TRUE(sound.mixed.music_playing()) << "the tune fades, and is not cut";
    sound.hear(0.6);
    EXPECT_FALSE(sound.mixed.music_playing()) << "the talk's tune does not play on in the game loaded";
}

TEST(long_ebb, each_place_has_its_own_background_sound_and_the_rest_keep_what_is_under_them) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_places"));
    ASSERT_TRUE(run.start());
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(run.files, run.host->data_to_set(), warnings));
    EXPECT_TRUE(warnings.empty());
    const auto& cues = run.host->data().cues;
    // What the game says of its screens.
    for (const char* cabin : {"cockpit", "practice_fight", "room.tug_bridge", "room.tug_cockpit",
                              "room.tug_lock", "room.tug_below"})
        EXPECT_EQ(cues.bed_of(cabin), "ambience.cabin") << cabin;
    EXPECT_EQ(cues.bed_of("engine_room"), "ambience.engine_room");
    EXPECT_EQ(cues.bed_of("room.ark_lock"), "ambience.bay");
    for (const char* quiet : {"main_menu", "room.bridge", "sequence.title", "ending", "credits"})
        EXPECT_EQ(cues.bed_of(quiet), "") << quiet;
    for (const char* kept : {"chart", "system_view", "trade", "talk", "settings", "file_dialog"})
        EXPECT_FALSE(cues.bed_of(kept)) << kept;

    games::headless_run walk(*run.session);
    sounded sound(run);
    ASSERT_TRUE(walk.tick());
    EXPECT_EQ(sound.player.ambience(), "") << "the title";
    ASSERT_TRUE(through_the_title(walk));
    ASSERT_TRUE(new_game(walk));
    ASSERT_EQ(walk.screen_name(), "room.bridge");
    walk.run_ticks(2);
    EXPECT_EQ(sound.player.ambience(), "") << "no sound was made for the ark's bridge";
    ASSERT_TRUE(leave_the_talk(walk, *run.session));
    ASSERT_EQ(walk.screen_name(), "cockpit");
    walk.run_ticks(2);
    EXPECT_EQ(sound.player.ambience(), "ambience.cabin");
    sound.hear(2.0);
    EXPECT_TRUE(sound.mixed.ambience_playing()) << "the recording is read and loops";
    ASSERT_TRUE(run.game->save_to(run.game->save_file_named("cabin")));
    run.session->screens().apply(games::ui::screen_action::push(run.game->meet(5, 1)));
    walk.run_ticks(2);
    ASSERT_EQ(walk.screen_name(), "talk");
    EXPECT_EQ(sound.player.ambience(), "ambience.cabin") << "a talk over the cockpit keeps it";
    // A game loaded from the talk: the cockpit's sound goes on.
    walk.feed(key("key:left_alt", true));
    walk.run_ticks(1);
    press(walk, "key:l");
    walk.feed(key("key:left_alt", false));
    walk.run_ticks(6);
    ASSERT_EQ(walk.screen_name(), "file_dialog");
    for (const char c : std::string("cabin"))
        press(walk, ("key:" + std::string(1, c)).c_str());
    press(walk, "key:return");
    walk.run_ticks(8);
    ASSERT_EQ(walk.screen_name(), "cockpit");
    EXPECT_EQ(sound.player.ambience(), "ambience.cabin");
    EXPECT_TRUE(sound.mixed.ambience_playing());
    // The sound switched off (Alt-V) and on again.
    const auto switch_sound = [&walk] {
        walk.feed(key("key:left_alt", true));
        walk.run_ticks(1);
        press(walk, "key:v");
        walk.feed(key("key:left_alt", false));
        walk.run_ticks(2);
    };
    switch_sound();
    EXPECT_FALSE(sound.mixed.ambience_playing());
    switch_sound();
    EXPECT_TRUE(sound.mixed.ambience_playing());
}

TEST(long_ebb, its_general_midi_bank_plays_every_program_the_kit_and_the_ebb_instruments) {
    SKIP_WITHOUT_LARGE_FILES();
    vfs::vfs files;
    auto source = vfs::directory_source::open(game_dir);
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    const auto bank = files.read("music/ebb.sf2");
    ASSERT_TRUE(bank) << bank.error().message;
    EXPECT_LT(bank->size(), 25u * 1000u * 1000u) << "the bank is kept small";
    ASSERT_TRUE(audio::check_soundfont(*bank));

    // Each of the 128 programs strikes middle C, and each of the kit's 17 keys is struck on channel 10,
    // each on a player of its own, so no note's release reaches another's. A program the bank lacked
    // would play as the player's first preset, program 0, so every other program must sound unlike it.
    constexpr int kit[] = {35, 36, 38, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 57, 59};
    constexpr int rate = 22050;
    const auto struck = [&](int channel, int program, int key) {
        formats::midi_track part;
        part.channel(0, 0xC0, channel, program);
        part.channel(0, 0x90, channel, key, 80);
        part.channel(480, 0x80, channel, key, 0);
        const std::vector<formats::midi_track> one{part};
        const auto note = formats::decode_midi(formats::encode_midi(480, one, 960));
        if (!note)
            return std::vector<std::int16_t>{};
        const auto out = audio::render_midi(*note, *bank, rate);
        return out ? out->samples : std::vector<std::int16_t>{};
    };
    const auto loudest = [](const std::vector<std::int16_t>& samples) {
        int most = 0;
        for (const auto s : samples)
            most = std::max(most, std::abs(static_cast<int>(s)));
        return most;
    };
    const auto piano = struck(0, 0, 60);
    EXPECT_GT(loudest(piano), 300) << "program 0 is not heard";
    for (int program = 1; program < 128; ++program) {
        const auto note = struck(0, program, 60);
        EXPECT_GT(loudest(note), 300) << "program " << program << " is not heard";
        EXPECT_NE(note, piano) << "program " << program << " plays as program 0";
    }
    for (const int key : kit)
        EXPECT_GT(loudest(struck(9, 0, key)), 300) << "drum key " << key;
    // (And a key the kit does not have is silent: the check above can fail.)
    EXPECT_EQ(loudest(struck(9, 0, 39)), 0) << "key 39, a hand clap, is not in the kit";

    // A piece in the title's manner: pan flute, strings, harp, contrabass and crystal at once;
    // each is heard alone, and together they stay below full scale.
    const auto part_of = [](int channel, int program, int key) {
        formats::midi_track part;
        part.channel(0, 0xC0, channel, program);
        for (std::uint32_t at = 0; at < 3840; at += 480) {
            const int pitch = key + static_cast<int>(at / 480 % 3) * 4;
            part.channel(at, 0x90, channel, pitch, 96);
            part.channel(at + 440, 0x80, channel, pitch, 0);
        }
        return part;
    };
    const std::vector<formats::midi_track> parts{part_of(0, 75, 72), part_of(1, 49, 60),
                                                 part_of(2, 46, 67), part_of(3, 43, 36),
                                                 part_of(4, 98, 79)};
    const auto together = formats::decode_midi(formats::encode_midi(480, parts, 3840));
    ASSERT_TRUE(together) << together.error().message;
    const auto piece = audio::render_midi(*together, *bank, rate);
    ASSERT_TRUE(piece) << piece.error().message;
    EXPECT_EQ(piece->frames(), static_cast<std::size_t>(4 * rate));
    EXPECT_GT(loudest(piece->samples), 1000);
    EXPECT_LT(loudest(piece->samples), 32767);
    for (std::size_t second = 0; second < 4; ++second) {
        int most = 0;
        for (std::size_t i = second * 2 * rate; i < (second + 1) * 2 * rate; ++i)
            most = std::max(most, std::abs(static_cast<int>(piece->samples[i])));
        EXPECT_GT(most, 300) << "second " << second;
    }

    // The three Ebb instruments are on bank 1: chosen there they
    // sound, and not as bank 0's pianos do.
    const auto one_note = [&](int bank_number, int program) {
        formats::midi_track part;
        part.channel(0, 0xB0, 0, 0, bank_number);
        part.channel(0, 0xC0, 0, program);
        part.channel(0, 0x90, 0, 62, 84);
        part.channel(480, 0x80, 0, 62, 0);
        const std::vector<formats::midi_track> one{part};
        const auto note = formats::decode_midi(formats::encode_midi(480, one));
        if (!note)
            return std::vector<std::int16_t>{};
        const auto out = audio::render_midi(*note, *bank, rate);
        return out ? out->samples : std::vector<std::int16_t>{};
    };
    for (int program = 0; program < 3; ++program) {
        const auto ebb = one_note(1, program);
        const auto piano = one_note(0, program);
        ASSERT_FALSE(ebb.empty());
        EXPECT_TRUE(std::ranges::any_of(ebb, [](std::int16_t s) { return std::abs(s) > 300; }))
            << "Ebb instrument " << program;
        EXPECT_NE(ebb, piano) << "program " << program;
    }
}

TEST(long_ebb, the_display_settings_have_the_two_cinematic_lines_now_that_the_game_has_views) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_cinematic_lines"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    ASSERT_TRUE(press(walk, "key:down"));
    ASSERT_TRUE(press(walk, "key:return"));
    for (int i = 0; i < 3 && walk.screen_name() != "settings"; ++i)
        ASSERT_TRUE(walk.run_ticks(1));
    ASSERT_EQ(walk.screen_name(), "settings");
    for (int i = 0; i < 3; ++i)
        ASSERT_TRUE(press(walk, "key:down"));
    ASSERT_TRUE(press(walk, "key:return"));
    const auto* const menu =
        dynamic_cast<const games::screens::cockpit_menu_screen*>(run.session->screens().top());
    ASSERT_NE(menu, nullptr);
    std::vector<std::string> words;
    for (const auto& item : menu->items())
        words.push_back(item.label.substr(0, item.label.find(':')));
    // The Display page as it was (the size, the card, the screen, the detail, the blows, the label
    // and the field of view), after them the three lines of a game that has cinematic views, the
    // line of a game that has rooms and that of one with a star map in three dimensions.
    EXPECT_EQ(words, (std::vector<std::string>{"Window size", "Graphics", "Full screen", "Detail",
                                               "Hit effects", "View label", "Field of view",
                                               "Cinematic views", "Automatic shots", "Free camera",
                                               "Talks as menus", "Star map turns by itself"}));
}

TEST(long_ebb, the_display_settings_offer_a_field_of_view_from_sixty_to_one_hundred_and_twenty) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_fov_page"));
    ASSERT_TRUE(run.start());
    // (The pages of words, where Return steps a value on as the arrows do.)
    run.preferences->change([](settings::settings& s) { s.menus.new_pages = false; });
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    ASSERT_TRUE(press(walk, "key:down"));
    ASSERT_TRUE(press(walk, "key:return"));
    for (int i = 0; i < 3 && walk.screen_name() != "settings"; ++i)
        ASSERT_TRUE(walk.run_ticks(1));
    ASSERT_EQ(walk.screen_name(), "settings");
    // (Controls, Keys, Sound, Display: the fourth page; its seventh line is the field of view, after
    // the hit effects and the view label.)
    for (int i = 0; i < 3; ++i)
        ASSERT_TRUE(press(walk, "key:down"));
    ASSERT_TRUE(press(walk, "key:return"));
    for (int i = 0; i < 6; ++i)
        ASSERT_TRUE(press(walk, "key:down"));
    EXPECT_EQ(run.preferences->values().video.field_of_view, 0);
    ASSERT_TRUE(press(walk, "key:return"));
    EXPECT_EQ(run.preferences->values().video.field_of_view, 95) << "the first step from 90";
    ASSERT_TRUE(press(walk, "key:left"));
    ASSERT_TRUE(press(walk, "key:left"));
    EXPECT_EQ(run.preferences->values().video.field_of_view, 85) << "the arrows go both ways";
    for (int i = 0; i < 30; ++i)
        ASSERT_TRUE(press(walk, "key:right"));
    const int last = run.preferences->values().video.field_of_view;
    EXPECT_GE(last, 60);
    EXPECT_LE(last, 120);
    EXPECT_EQ(last % 5, 0);
}
