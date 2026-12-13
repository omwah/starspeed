// The Long Ebb, started from its own directory as the launcher starts a pack: it names its module,
// shows a 1920 by 1080 picture, plays its title with the tune, and goes from its menu to the map
// of the Shoal. Nothing here needs a file of an original game.
#include "audio/cue_map.h"
#include "audio/midi_render.h"
#include "audio/mixer.h"
#include "audio/soundfont_check.h"
#include "formats/modern/midi.h"
#include "formats/modern/midi_read.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/game_data.h"
#include "games/common/host/game_host.h"
#include "games/common/pack/pack_game.h"
#include "games/common/preferences.h"
#include "games/common/present/presentation.h"
#include "games/common/replay.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_module.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "render/raster.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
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
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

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

    // New game, its first line: the Warden's talk, and when it is left the chart: a map of the
    // Shoal at the same size, its seven systems each a star where the chart's view puts it.
    ASSERT_TRUE(press(walk, "key:return"));
    EXPECT_EQ(walk.screen_name(), "talk");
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

    // Each of the 128 programs strikes middle C for a second (at the default tempo, 960 ticks)
    // and rests one; then the kit's 17 keys on channel 10, one each second.
    constexpr int kit[] = {35, 36, 38, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 57, 59};
    constexpr int rate = 22050;
    formats::midi_track track;
    for (int program = 0; program < 128; ++program) {
        const auto at = static_cast<std::uint32_t>(program * 1920);
        track.channel(at, 0xC0, 0, program);
        track.channel(at, 0x90, 0, 60, 80);
        track.channel(at + 960, 0x80, 0, 60, 0);
    }
    const std::uint32_t drums_at = 128 * 1920;
    for (std::size_t i = 0; i < std::size(kit); ++i) {
        const auto at = drums_at + static_cast<std::uint32_t>(i * 960);
        track.channel(at, 0x90, 9, kit[i], 80);
        track.channel(at + 480, 0x80, 9, kit[i], 0);
    }
    const std::vector<formats::midi_track> tracks{track};
    const auto song = formats::decode_midi(
        formats::encode_midi(480, tracks, drums_at + static_cast<std::uint32_t>(std::size(kit)) * 960));
    ASSERT_TRUE(song) << song.error().message;
    const auto clip = audio::render_midi(*song, *bank, rate);
    ASSERT_TRUE(clip) << clip.error().message;
    // (The loudest sample of a stretch of the render, in frames.)
    const auto peak = [&](std::size_t from, std::size_t count) {
        int most = 0;
        for (std::size_t i = from * 2; i < (from + count) * 2 && i < clip->samples.size(); ++i)
            most = std::max(most, std::abs(static_cast<int>(clip->samples[i])));
        return most;
    };
    for (int program = 0; program < 128; ++program)
        EXPECT_GT(peak(static_cast<std::size_t>(program) * 2 * rate, rate), 300)
            << "program " << program << " is not heard";
    for (std::size_t i = 0; i < std::size(kit); ++i)
        EXPECT_GT(peak(256u * rate + i * rate, rate / 2), 300) << "drum key " << kit[i];

    // A piece in the title's manner: pan flute, strings, harp, contrabass and crystal at once;
    // each is heard alone, and together they stay below full scale.
    const auto part_of = [](int channel, int program, int key) {
        formats::midi_track part;
        part.channel(0, 0xC0, channel, program);
        for (std::uint32_t at = 0; at < 3840; at += 480) {
            const int struck = key + static_cast<int>(at / 480 % 3) * 4;
            part.channel(at, 0x90, channel, struck, 96);
            part.channel(at + 440, 0x80, channel, struck, 0);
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
    int loudest = 0;
    for (const auto s : piece->samples)
        loudest = std::max(loudest, std::abs(static_cast<int>(s)));
    EXPECT_GT(loudest, 1000);
    EXPECT_LT(loudest, 32767);
    for (std::size_t second = 0; second < 4; ++second) {
        int most = 0;
        for (std::size_t i = second * 2 * rate; i < (second + 1) * 2 * rate; ++i)
            most = std::max(most, std::abs(static_cast<int>(piece->samples[i])));
        EXPECT_GT(most, 300) << "second " << second;
    }

    // The three Ebb instruments the placeholder tune plays are on bank 1: chosen there they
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
    // and the field of view), and after them the two lines of a game that has cinematic views.
    EXPECT_EQ(words, (std::vector<std::string>{"Window size", "Graphics", "Full screen", "Detail",
                                               "Hit effects", "View label", "Field of view",
                                               "Cinematic views", "Automatic shots"}));
}

TEST(long_ebb, the_display_settings_offer_a_field_of_view_from_sixty_to_one_hundred_and_twenty) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_fov_page"));
    ASSERT_TRUE(run.start());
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
