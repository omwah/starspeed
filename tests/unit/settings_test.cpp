#include "settings/settings.h"
#include "settings/settings_file.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed::settings;

TEST(settings, empty_text_gives_defaults) {
    auto s = parse_settings("");
    ASSERT_TRUE(s);
    EXPECT_EQ(s->video.scale, 3);
    EXPECT_EQ(s->simulation.tick_rate, 70);
    EXPECT_TRUE(s->audio.music);
    EXPECT_FALSE(s->enabled_mods) << "no list: every mod found";
    EXPECT_FALSE(parse_settings(to_toml(*s))->enabled_mods);
    const auto none = parse_settings("[mods]\nenabled = []\n");
    ASSERT_TRUE(none && none->enabled_mods);
    EXPECT_TRUE(parse_settings(to_toml(*none))->enabled_mods) << "an empty list stays one: no mods";
}

TEST(settings, parses_all_sections) {
    auto s = parse_settings(R"(
        [video]
        scale = 4
        fullscreen = true
        [audio]
        volume = 0.5
        music = false
        [simulation]
        tick_rate = 60
        [mods]
        enabled = ["a", "b"]
        [bindings]
        fire = ["key:space", "pad:south"]
    )");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_EQ(s->video.scale, 4);
    EXPECT_TRUE(s->video.fullscreen);
    EXPECT_DOUBLE_EQ(s->audio.volume, 0.5);
    EXPECT_FALSE(s->audio.music);
    EXPECT_TRUE(s->audio.effects); // untouched default
    EXPECT_EQ(s->simulation.tick_rate, 60);
    EXPECT_EQ(s->enabled_mods.value(), (std::vector<std::string>{"a", "b"}));
    EXPECT_EQ(s->binding_overrides.codes("fire"),
              (std::vector<std::string>{"key:space", "pad:south"}));
}

TEST(settings, rejects_bad_values) {
    EXPECT_FALSE(parse_settings("[video]\nscale = 0"));
    EXPECT_FALSE(parse_settings("[video]\nscale = 'big'"));
    EXPECT_FALSE(parse_settings("[audio]\nvolume = 2.0"));
    EXPECT_FALSE(parse_settings("[simulation]\ntick_rate = 0"));
    EXPECT_FALSE(parse_settings("[mods]\nenabled = 'x'"));
    EXPECT_FALSE(parse_settings("[bindings]\nfire = [1]"));
    EXPECT_FALSE(parse_settings("not toml ="));
}

TEST(settings, round_trips) {
    settings s;
    s.video.scale = 5;
    s.audio.volume = 0.25;
    s.simulation.tick_rate = 35;
    s.enabled_mods = {"x"};
    s.binding_overrides.set("fire", {"mouse:left"});
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.scale, 5);
    EXPECT_DOUBLE_EQ(back->audio.volume, 0.25);
    EXPECT_EQ(back->simulation.tick_rate, 35);
    EXPECT_EQ(back->enabled_mods, s.enabled_mods);
    EXPECT_EQ(back->binding_overrides.codes("fire"), s.binding_overrides.codes("fire"));
}

TEST(settings, the_sound_device_is_named_and_kept) {
    EXPECT_EQ(parse_settings("")->audio.device, "adlib");
    EXPECT_FALSE(parse_settings("[audio]\ndevice = 'tandy'"));
    auto s = parse_settings("[audio]\ndevice = 'mt32'\nmt32_roms = '/roms'");
    ASSERT_TRUE(s) << s.error().message;
    auto back = parse_settings(to_toml(*s));
    ASSERT_TRUE(back);
    EXPECT_EQ(back->audio.device, "mt32");
    EXPECT_EQ(back->audio.mt32_roms, "/roms");
    // Changing it rewrites its line alone.
    auto after = *s;
    after.audio.device = "adlib";
    const auto text = edit_settings("[audio]\ndevice = \"mt32\" # mine\nmt32_roms = \"/roms\"\n", *s, after);
    ASSERT_TRUE(text) << text.error().message;
    EXPECT_EQ(*text, "[audio]\ndevice = 'adlib' # mine\nmt32_roms = \"/roms\"\n");
}

TEST(settings, an_action_name_can_be_quoted_or_spread_over_a_table) {
    auto s = parse_settings(R"(
        [bindings]
        "flight.fire" = ["key:f"]
        "flight.kamikaze" = ["key:z"]
        [bindings.ui]
        select = ["key:x", "pad:west"]
    )");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_EQ(s->binding_overrides.codes("flight.fire"), (std::vector<std::string>{"key:f"}));
    EXPECT_EQ(s->binding_overrides.codes("flight.kamikaze"), (std::vector<std::string>{"key:z"}));
    EXPECT_EQ(s->binding_overrides.codes("ui.select"),
              (std::vector<std::string>{"key:x", "pad:west"}));
    EXPECT_FALSE(parse_settings("[bindings.flight]\nfire = 3"));
    // and what is written reads back the same
    auto again = parse_settings(to_toml(*s));
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(again->binding_overrides.all(), s->binding_overrides.all());
}

TEST(settings, the_flight_control_layer_is_named_and_kept) {
    EXPECT_EQ(starspeed::settings::parse_settings("")->controls.flight, "original");
    const auto parsed = starspeed::settings::parse_settings("[controls]\nflight = \"mine\"\n");
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->controls.flight, "mine");
    EXPECT_EQ(starspeed::settings::parse_settings(starspeed::settings::to_toml(*parsed))->controls.flight, "mine");
    EXPECT_FALSE(starspeed::settings::parse_settings("[controls]\nflight = 3\n"));
    const auto quick = starspeed::settings::parse_settings("[controls]\nmouse_speed = 2\n");
    ASSERT_TRUE(quick);
    EXPECT_EQ(quick->controls.mouse_speed, 2.0);
    EXPECT_EQ(starspeed::settings::parse_settings(starspeed::settings::to_toml(*quick))->controls.mouse_speed, 2.0);
    EXPECT_FALSE(starspeed::settings::parse_settings("[controls]\nmouse_speed = 5\n"));
}

TEST(settings_file, only_the_changed_values_are_rewritten) {
    const std::string text = "# mine\n[video]\nscale = 4   # big\nunknown = 'kept'\n\n[audio]\nmusic = false\n"
                             "[bindings]\n\"flight.fire\" = [\n  \"key:f\", # f\n  \"pad:south\",\n]\n"
                             "\"flight.probe\" = [\"key:q\"] # q\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto after = *before;
    EXPECT_EQ(edit_settings(text, *before, after).value(), text);
    after.video.scale = 2;
    after.video.detail = 1;
    after.controls.mouse_speed = 1.5;
    after.binding_overrides.set("flight.fire", {"key:g"});
    after.binding_overrides = [&] {
        starspeed::input::bindings kept;
        kept.set("flight.fire", {"key:g"});
        kept.set("flight.kamikaze", {"key:z", "pad:west"});
        return kept;
    }();
    const auto made = edit_settings(text, *before, after);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(*made, "# mine\n[video]\ndetail = 1\nscale = 2   # big\nunknown = 'kept'\n\n[audio]\nmusic = false\n"
                     "[bindings]\n'flight.kamikaze' = ['key:z', 'pad:west']\n\"flight.fire\" = ['key:g']\n"
                     "\n[controls]\nmouse_speed = 1.5\n");
}

TEST(settings_file, other_ways_of_writing_a_table_are_changed_in_place_or_added_to) {
    for (const std::string text : {"controls.flight = 'original'\n", "controls = { flight = 'original' }\n",
                                   "[bindings.flight]\nfire = ['key:f']\n", ""}) {
        const auto before = parse_settings(text);
        ASSERT_TRUE(before) << text;
        auto after = *before;
        after.controls.flight = "quick";
        after.binding_overrides.set("flight.fire", {"key:g"});
        const auto made = edit_settings(text, *before, after);
        if (text.starts_with("controls = {")) {
            EXPECT_TRUE(made) << text << made.error().message;
        } else {
            ASSERT_TRUE(made) << text << made.error().message;
        }
        const auto read = parse_settings(*made);
        ASSERT_TRUE(read) << *made;
        EXPECT_EQ(read->controls.flight, "quick") << *made;
        EXPECT_EQ(read->binding_overrides.codes("flight.fire"), (std::vector<std::string>{"key:g"})) << *made;
    }
}

TEST(settings_file, it_is_made_when_first_changed_and_never_overwritten_when_it_does_not_parse) {
    namespace fs = std::filesystem;
    const auto folder = starspeed::test_files::temp_root() / "starspeed_settings_file_test";
    fs::remove_all(folder);
    const auto file = folder / "starspeed" / "settings.toml";
    const settings before;
    ASSERT_TRUE(save_settings(file, before, before));
    EXPECT_FALSE(fs::exists(file));
    auto after = before;
    after.audio.sound = false;
    ASSERT_TRUE(save_settings(file, before, after));
    const auto contents = [&] {
        std::ifstream in(file);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    EXPECT_EQ(contents(), "[audio]\nsound = false\n");
    std::ofstream(file) << "not toml =";
    EXPECT_FALSE(save_settings(file, after, before));
    EXPECT_EQ(contents(), "not toml =");
    fs::remove_all(folder);
}

TEST(settings, a_window_size_in_percent_is_read_checked_and_written_only_when_there_is_one) {
    EXPECT_EQ(parse_settings("")->video.window_percent, 0);
    EXPECT_EQ(parse_settings("[video]\nwindow_percent = 75")->video.window_percent, 75);
    for (const char* bad : {"[video]\nwindow_percent = 24", "[video]\nwindow_percent = 401",
                            "[video]\nwindow_percent = -50", "[video]\nwindow_percent = 'half'"})
        EXPECT_FALSE(parse_settings(bad)) << bad;
    // (The file of the original games is as it was: no key unless a game that names its own size
    // set it.)
    settings s;
    EXPECT_EQ(to_toml(s).find("window_percent"), std::string::npos);
    s.video.window_percent = 150;
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.window_percent, 150);
}

TEST(settings_file, a_window_size_in_percent_is_written_into_the_file_when_it_changes) {
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto after = *before;
    after.video.window_percent = 125;
    const auto made = edit_settings(text, *before, after);
    ASSERT_TRUE(made) << made.error().message;
    const auto back = parse_settings(*made);
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.window_percent, 125);
    EXPECT_EQ(back->video.scale, 4);
}

TEST(settings, a_field_of_view_is_read_checked_and_written_only_when_there_is_one) {
    EXPECT_EQ(parse_settings("")->video.field_of_view, 0);
    EXPECT_EQ(parse_settings("[video]\nfield_of_view = 75")->video.field_of_view, 75);
    for (const char* bad : {"[video]\nfield_of_view = 29", "[video]\nfield_of_view = 151",
                            "[video]\nfield_of_view = -90", "[video]\nfield_of_view = 'wide'"})
        EXPECT_FALSE(parse_settings(bad)) << bad;
    // (The file of the original games is as it was: no key unless a game that lets it be chosen
    // set it.)
    settings s;
    EXPECT_EQ(to_toml(s).find("field_of_view"), std::string::npos);
    s.video.field_of_view = 110;
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.field_of_view, 110);
}

TEST(settings_file, a_field_of_view_is_written_into_the_file_when_it_changes) {
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto after = *before;
    after.video.field_of_view = 65;
    const auto made = edit_settings(text, *before, after);
    ASSERT_TRUE(made) << made.error().message;
    const auto back = parse_settings(*made);
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.field_of_view, 65);
    EXPECT_EQ(back->video.scale, 4);
}

TEST(settings, hit_effects_are_on_unless_turned_off_and_written_only_when_off) {
    EXPECT_TRUE(parse_settings("")->video.hit_effects);
    EXPECT_FALSE(parse_settings("[video]\nhit_effects = false")->video.hit_effects);
    settings s;
    EXPECT_EQ(to_toml(s).find("hit_effects"), std::string::npos);
    s.video.hit_effects = false;
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_FALSE(back->video.hit_effects);
}

TEST(settings, vsync_is_on_unless_low_latency_is_asked_for_and_written_only_then) {
    EXPECT_TRUE(parse_settings("")->video.vsync);
    EXPECT_FALSE(parse_settings("[video]\nvsync = false")->video.vsync);
    settings s;
    EXPECT_EQ(to_toml(s).find("vsync"), std::string::npos) << "the usual file is as it was";
    s.video.vsync = false;
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_FALSE(back->video.vsync);
}

TEST(settings_file, low_latency_is_written_into_the_file_and_vsync_back_again) {
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto off = *before;
    off.video.vsync = false;
    const auto made = edit_settings(text, *before, off);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_FALSE(parse_settings(*made)->video.vsync);
    EXPECT_EQ(parse_settings(*made)->video.scale, 4);
    const auto again = edit_settings(*made, off, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_TRUE(parse_settings(*again)->video.vsync);
}

TEST(settings, drawing_between_the_ticks_is_on_unless_turned_off_and_written_only_then) {
    EXPECT_TRUE(parse_settings("")->video.interpolation);
    EXPECT_FALSE(parse_settings("[video]\ninterpolation = false")->video.interpolation);
    EXPECT_FALSE(parse_settings("[video]\ninterpolation = \"off\""))
        << "a word that is not true or false is refused, as any other key's";
    settings s;
    EXPECT_EQ(to_toml(s).find("interpolation"), std::string::npos) << "the usual file is as it was";
    s.video.interpolation = false;
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_FALSE(back->video.interpolation);
    // Edited into a file by hand and back.
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before);
    auto off = *before;
    off.video.interpolation = false;
    const auto made = edit_settings(text, *before, off);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_FALSE(parse_settings(*made)->video.interpolation);
    EXPECT_EQ(parse_settings(*made)->video.scale, 4);
    const auto again = edit_settings(*made, off, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_TRUE(parse_settings(*again)->video.interpolation);
}

TEST(settings, the_scenes_are_not_smoothed_unless_asked_for_and_written_only_then) {
    EXPECT_EQ(parse_settings("")->video.antialias, 0);
    EXPECT_EQ(parse_settings("[video]\nantialias = 8")->video.antialias, 8);
    for (const char* refused : {"2", "16", "-4", "true", "\"4x\""})
        EXPECT_FALSE(parse_settings(std::string("[video]\nantialias = ") + refused)) << refused;
    settings s;
    EXPECT_EQ(to_toml(s).find("antialias"), std::string::npos) << "the usual file is as it was";
    s.video.antialias = 4;
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.antialias, 4);
    // Edited into a file by hand and back.
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before);
    auto on = *before;
    on.video.antialias = 8;
    const auto made = edit_settings(text, *before, on);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(parse_settings(*made)->video.antialias, 8);
    EXPECT_EQ(parse_settings(*made)->video.scale, 4);
    const auto again = edit_settings(*made, on, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(parse_settings(*again)->video.antialias, 0);
}

TEST(settings, the_surface_detail_is_automatic_unless_chosen_and_written_only_then) {
    using starspeed::settings::detail_choice;
    using starspeed::settings::detail_drawn;
    EXPECT_EQ(parse_settings("")->video.surface_detail, detail_choice::automatic);
    EXPECT_EQ(parse_settings("[video]\nsurface_detail = \"On\"")->video.surface_detail,
              detail_choice::on);
    const auto refused = parse_settings("[video]\nsurface_detail = \"much\"");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("surface_detail = \"on\""), std::string::npos);
    EXPECT_TRUE(detail_drawn(detail_choice::automatic, true));
    EXPECT_FALSE(detail_drawn(detail_choice::automatic, false));
    EXPECT_TRUE(detail_drawn(detail_choice::on, false));
    EXPECT_FALSE(detail_drawn(detail_choice::off, true));
    settings s;
    EXPECT_EQ(to_toml(s).find("surface_detail"), std::string::npos);
    s.video.surface_detail = detail_choice::off;
    const auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.surface_detail, detail_choice::off);
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    auto on = *before;
    on.video.surface_detail = detail_choice::on;
    const auto made = edit_settings(text, *before, on);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(parse_settings(*made)->video.surface_detail, detail_choice::on);
}

TEST(settings, the_glass_is_automatic_unless_chosen_and_written_only_then) {
    using starspeed::settings::detail_choice;
    EXPECT_EQ(parse_settings("")->video.glass, detail_choice::automatic);
    EXPECT_EQ(parse_settings("[video]\nglass = \"Off\"")->video.glass, detail_choice::off);
    const auto refused = parse_settings("[video]\nglass = \"tinted\"");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("glass = \"on\""), std::string::npos);
    settings s;
    EXPECT_EQ(to_toml(s).find("glass"), std::string::npos);
    s.video.glass = detail_choice::off;
    const auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.glass, detail_choice::off);
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    auto on = *before;
    on.video.glass = detail_choice::on;
    const auto made = edit_settings(text, *before, on);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(parse_settings(*made)->video.glass, detail_choice::on);
}

TEST(settings, the_lighting_is_automatic_unless_chosen_and_written_only_then) {
    using starspeed::settings::lights_choice;
    using starspeed::settings::lights_drawn;
    EXPECT_EQ(parse_settings("")->video.lights, lights_choice::automatic);
    EXPECT_EQ(parse_settings("[video]\nlights = \"High\"")->video.lights, lights_choice::high);
    for (const char* refused : {"\"low\"", "1", "true"})
        EXPECT_FALSE(parse_settings(std::string("[video]\nlights = ") + refused)) << refused;
    settings s;
    EXPECT_EQ(to_toml(s).find("lights"), std::string::npos) << "the usual file is as it was";
    for (const auto choice : {lights_choice::off, lights_choice::medium, lights_choice::high}) {
        s.video.lights = choice;
        const auto back = parse_settings(to_toml(s));
        ASSERT_TRUE(back) << back.error().message;
        EXPECT_EQ(back->video.lights, choice);
        EXPECT_EQ(lights_drawn(choice, true), choice);
        EXPECT_EQ(lights_drawn(choice, false), choice);
    }
    EXPECT_EQ(lights_drawn(lights_choice::automatic, true), lights_choice::medium);
    EXPECT_EQ(lights_drawn(lights_choice::automatic, false), lights_choice::off);
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before);
    auto on = *before;
    on.video.lights = lights_choice::off;
    const auto made = edit_settings(text, *before, on);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(parse_settings(*made)->video.lights, lights_choice::off);
    EXPECT_EQ(parse_settings(*made)->video.scale, 4);
}

TEST(settings, the_original_models_on_the_gpu_are_off_unless_asked_for_and_written_only_then) {
    EXPECT_FALSE(parse_settings("")->video.gpu_models);
    EXPECT_TRUE(parse_settings("[video]\ngpu_models = true")->video.gpu_models);
    EXPECT_FALSE(parse_settings("[video]\ngpu_models = \"on\""));
    settings s;
    EXPECT_EQ(to_toml(s).find("gpu_models"), std::string::npos) << "the usual file is as it was";
    s.video.gpu_models = true;
    EXPECT_TRUE(parse_settings(to_toml(s))->video.gpu_models);
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before);
    auto on = *before;
    on.video.gpu_models = true;
    const auto made = edit_settings(text, *before, on);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_TRUE(parse_settings(*made)->video.gpu_models);
    const auto again = edit_settings(*made, on, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_FALSE(parse_settings(*again)->video.gpu_models);
}

TEST(settings, the_renderer_is_auto_unless_chosen_and_written_only_then) {
    EXPECT_EQ(parse_settings("")->video.renderer, renderer_choice::automatic);
    EXPECT_EQ(parse_settings("[video]\nrenderer = \"gpu\"")->video.renderer, renderer_choice::gpu);
    EXPECT_EQ(parse_settings("[video]\nrenderer = \"software\"")->video.renderer,
              renderer_choice::software);
    EXPECT_EQ(parse_settings("[video]\nrenderer = \"Auto\"")->video.renderer,
              renderer_choice::automatic)
        << "in any case";
    EXPECT_FALSE(parse_settings("[video]\nrenderer = \"vulkan\""));
    EXPECT_FALSE(parse_settings("[video]\nrenderer = 1"));
    settings s;
    EXPECT_EQ(to_toml(s).find("renderer"), std::string::npos) << "the usual file is as it was";
    for (const auto choice : {renderer_choice::gpu, renderer_choice::software}) {
        s.video.renderer = choice;
        auto back = parse_settings(to_toml(s));
        ASSERT_TRUE(back) << back.error().message;
        EXPECT_EQ(back->video.renderer, choice);
    }
}

TEST(settings, renderer_words_name_the_three_paths) {
    EXPECT_EQ(renderer_word(renderer_choice::automatic), "auto");
    EXPECT_EQ(renderer_word(renderer_choice::gpu), "gpu");
    EXPECT_EQ(renderer_word(renderer_choice::software), "software");
    EXPECT_EQ(renderer_of("GPU"), renderer_choice::gpu);
    EXPECT_EQ(renderer_of("software"), renderer_choice::software);
    EXPECT_EQ(renderer_of("auto"), renderer_choice::automatic);
    for (const char* none : {"", "automatic", "soft", " gpu", "vulkan"})
        EXPECT_EQ(renderer_of(none), std::nullopt) << none;
}

TEST(settings, the_scaling_is_auto_and_the_aspect_square_unless_chosen_and_written_only_then) {
    EXPECT_EQ(parse_settings("")->video.scaling, scaling_choice::automatic);
    EXPECT_FALSE(parse_settings("")->video.correct_aspect);
    for (const auto choice : {scaling_choice::automatic, scaling_choice::nearest,
                              scaling_choice::sharp, scaling_choice::linear}) {
        const auto word = scaling_word(choice);
        EXPECT_EQ(parse_settings("[video]\nscaling = \"" + word + "\"")->video.scaling, choice);
        EXPECT_EQ(scaling_of(word), choice);
    }
    EXPECT_EQ(scaling_word(scaling_choice::sharp), "sharp");
    EXPECT_EQ(scaling_word(scaling_choice::automatic), "auto");
    EXPECT_EQ(scaling_of("Sharp"), scaling_choice::sharp) << "in any case";
    for (const char* none : {"", "smooth", "bilinear", " nearest", "pixelart"})
        EXPECT_EQ(scaling_of(none), std::nullopt) << none;
    EXPECT_FALSE(parse_settings("[video]\nscaling = \"bilinear\""));
    EXPECT_FALSE(parse_settings("[video]\nscaling = 2"));
    EXPECT_TRUE(parse_settings("[video]\ncorrect_aspect = true")->video.correct_aspect);
    EXPECT_FALSE(parse_settings("[video]\ncorrect_aspect = \"4:3\""));
    settings s;
    EXPECT_EQ(to_toml(s).find("scaling"), std::string::npos) << "the usual file is as it was";
    EXPECT_EQ(to_toml(s).find("correct_aspect"), std::string::npos);
    s.video.scaling = scaling_choice::linear;
    s.video.correct_aspect = true;
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(back->video.scaling, scaling_choice::linear);
    EXPECT_TRUE(back->video.correct_aspect);
    // Edited into a file, with its comments kept, and back.
    const std::string text = "# mine\n[video]\nscale = 2\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before);
    const auto made = edit_settings(text, *before, s);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_NE(made->find("# mine"), std::string::npos);
    EXPECT_EQ(parse_settings(*made)->video.scaling, scaling_choice::linear);
    EXPECT_TRUE(parse_settings(*made)->video.correct_aspect);
    const auto again = edit_settings(*made, *parse_settings(*made), *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(parse_settings(*again)->video.scaling, scaling_choice::automatic);
    EXPECT_FALSE(parse_settings(*again)->video.correct_aspect);
}

TEST(settings_file, the_renderer_is_written_into_the_file_and_back_to_auto) {
    const std::string text = "# mine\n[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto chosen = *before;
    chosen.video.renderer = renderer_choice::software;
    const auto made = edit_settings(text, *before, chosen);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_NE(made->find("# mine"), std::string::npos);
    EXPECT_EQ(parse_settings(*made)->video.renderer, renderer_choice::software);
    EXPECT_EQ(parse_settings(*made)->video.scale, 4);
    const auto again = edit_settings(*made, chosen, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(parse_settings(*again)->video.renderer, renderer_choice::automatic);
    // (Unchanged, it is not written.)
    const auto same = edit_settings(text, *before, *before);
    ASSERT_TRUE(same);
    EXPECT_EQ(*same, text);
}

TEST(settings, the_view_label_is_on_unless_turned_off_and_written_only_when_off) {
    EXPECT_TRUE(parse_settings("")->video.view_label);
    EXPECT_FALSE(parse_settings("[video]\nview_label = false")->video.view_label);
    settings s;
    EXPECT_EQ(to_toml(s).find("view_label"), std::string::npos)
        << "the file of a game without it is as it was";
    s.video.view_label = false;
    auto back = parse_settings(to_toml(s));
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_FALSE(back->video.view_label);
    EXPECT_TRUE(back->video.hit_effects);
}

TEST(settings,
     the_cinematic_views_are_on_look_only_with_shots_by_themselves_and_the_usual_is_not_written) {
    const settings s;
    EXPECT_EQ(s.video.cinematic, cinematic_way::look);
    EXPECT_TRUE(s.video.cinematic_auto);
    EXPECT_EQ(to_toml(s).find("cinematic"), std::string::npos)
        << "the file of a game without the lines is as it was";
}

TEST(settings, the_cinematic_choices_are_read_checked_and_written_only_when_not_the_usual) {
    const auto none = parse_settings("[video]\nscale = 2\n");
    ASSERT_TRUE(none) << none.error().message;
    EXPECT_EQ(none->video.cinematic, cinematic_way::look) << "an old file keeps the defaults";
    EXPECT_TRUE(none->video.cinematic_auto);
    for (const auto way : {cinematic_way::steer, cinematic_way::look, cinematic_way::off}) {
        for (const bool automatic : {true, false}) {
            settings s;
            s.video.cinematic = way;
            s.video.cinematic_auto = automatic;
            const auto text = to_toml(s);
            EXPECT_EQ(text.find("cinematic = ") != std::string::npos, way != cinematic_way::look)
                << text;
            EXPECT_EQ(text.find("cinematic_auto") != std::string::npos, !automatic) << text;
            const auto back = parse_settings(text);
            ASSERT_TRUE(back) << back.error().message << "\n" << text;
            EXPECT_EQ(back->video.cinematic, way);
            EXPECT_EQ(back->video.cinematic_auto, automatic);
        }
    }
    const auto words = parse_settings("[video]\ncinematic = \"off\"\ncinematic_auto = false\n");
    ASSERT_TRUE(words) << words.error().message;
    EXPECT_EQ(words->video.cinematic, cinematic_way::off);
    EXPECT_FALSE(words->video.cinematic_auto);
    EXPECT_EQ(parse_settings("[video]\ncinematic = \"steer\"")->video.cinematic,
              cinematic_way::steer);
    EXPECT_EQ(cinematic_word(cinematic_way::steer), "steer");
    EXPECT_EQ(cinematic_word(cinematic_way::look), "look");
    EXPECT_EQ(cinematic_word(cinematic_way::off), "off");
}

TEST(settings, a_cinematic_choice_that_is_not_one_is_refused_naming_the_key) {
    for (const auto& [text, key] : std::vector<std::pair<std::string, std::string>>{
             {"[video]\ncinematic = \"sideways\"", "cinematic must be"},
             {"[video]\ncinematic = \"\"", "cinematic must be"},
             {"[video]\ncinematic = 1", "cinematic has the wrong type"},
             {"[video]\ncinematic_auto = \"yes\"", "cinematic_auto has the wrong type"}}) {
        const auto s = parse_settings(text);
        ASSERT_FALSE(s) << text;
        EXPECT_NE(s.error().message.find(key), std::string::npos) << s.error().message;
    }
}

TEST(settings_file, the_cinematic_choices_are_written_into_the_file_and_back_again) {
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto changed = *before;
    changed.video.cinematic = cinematic_way::off;
    changed.video.cinematic_auto = false;
    const auto made = edit_settings(text, *before, changed);
    ASSERT_TRUE(made) << made.error().message;
    const auto read = parse_settings(*made);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->video.cinematic, cinematic_way::off);
    EXPECT_FALSE(read->video.cinematic_auto);
    EXPECT_EQ(read->video.scale, 4);
    const auto again = edit_settings(*made, changed, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(parse_settings(*again)->video.cinematic, cinematic_way::look);
    EXPECT_TRUE(parse_settings(*again)->video.cinematic_auto);
}

TEST(settings_file, turning_the_view_label_off_is_written_into_the_file_and_back_on_again) {
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto off = *before;
    off.video.view_label = false;
    const auto made = edit_settings(text, *before, off);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_FALSE(parse_settings(*made)->video.view_label);
    EXPECT_TRUE(parse_settings(*made)->video.hit_effects);
    const auto again = edit_settings(*made, off, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_TRUE(parse_settings(*again)->video.view_label);
}

TEST(settings_file, turning_the_hit_effects_off_is_written_into_the_file_and_back_on_again) {
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto off = *before;
    off.video.hit_effects = false;
    const auto made = edit_settings(text, *before, off);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_FALSE(parse_settings(*made)->video.hit_effects);
    const auto again = edit_settings(*made, off, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_TRUE(parse_settings(*again)->video.hit_effects);
}

TEST(settings, the_star_maps_turning_is_on_read_checked_and_written_only_when_off) {
    settings s;
    EXPECT_TRUE(s.video.star_map_turns);
    EXPECT_EQ(to_toml(s).find("star_map_turns"), std::string::npos);
    s.video.star_map_turns = false;
    const auto text = to_toml(s);
    EXPECT_NE(text.find("star_map_turns = false"), std::string::npos) << text;
    const auto back = parse_settings(text);
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_FALSE(back->video.star_map_turns);
    // (And into a player's own file, which keeps what else it says.)
    const std::string own = "[video]\nscale = 4\n";
    const auto before = parse_settings(own);
    ASSERT_TRUE(before) << before.error().message;
    auto changed = *before;
    changed.video.star_map_turns = false;
    const auto made = edit_settings(own, *before, changed);
    ASSERT_TRUE(made) << made.error().message;
    const auto again = parse_settings(*made);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_FALSE(again->video.star_map_turns) << *made;
    EXPECT_EQ(again->video.scale, 4);
    const auto bad = parse_settings("[video]\nstar_map_turns = \"yes\"\n");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("star_map_turns"), std::string::npos) << bad.error().message;
}

TEST(settings, talks_as_menus_is_off_read_checked_and_written_only_when_on) {
    const settings s;
    EXPECT_FALSE(s.video.talks_as_menus);
    EXPECT_EQ(to_toml(s).find("talks_as_menus"), std::string::npos)
        << "the file of a game without rooms is as it was";
    settings on;
    on.video.talks_as_menus = true;
    const auto text = to_toml(on);
    EXPECT_NE(text.find("talks_as_menus = true"), std::string::npos) << text;
    const auto back = parse_settings(text);
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_TRUE(back->video.talks_as_menus);
    const auto wrong = parse_settings("[video]\ntalks_as_menus = \"yes\"");
    ASSERT_FALSE(wrong);
    EXPECT_NE(wrong.error().message.find("talks_as_menus has the wrong type"), std::string::npos)
        << wrong.error().message;
}

TEST(settings_file, talks_as_menus_is_written_into_the_file_and_back_again) {
    const std::string text = "[video]\nscale = 4\n";
    const auto before = parse_settings(text);
    ASSERT_TRUE(before) << before.error().message;
    auto changed = *before;
    changed.video.talks_as_menus = true;
    const auto made = edit_settings(text, *before, changed);
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_TRUE(parse_settings(*made)->video.talks_as_menus);
    const auto again = edit_settings(*made, changed, *before);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_FALSE(parse_settings(*again)->video.talks_as_menus);
}

TEST(settings, the_menus_new_pages_are_the_usual_ones_and_only_the_old_are_written) {
    EXPECT_TRUE(parse_settings("").value().menus.new_pages);
    EXPECT_TRUE(parse_settings("[video]\nscale = 2\n").value().menus.new_pages);
    EXPECT_EQ(to_toml(settings{}).find("new_pages"), std::string::npos);
    EXPECT_TRUE(parse_settings("[menus]\nnew_pages = true\n").value().menus.new_pages);
    const auto old = parse_settings("[menus]\nnew_pages = false\n");
    ASSERT_TRUE(old);
    EXPECT_FALSE(old->menus.new_pages);
    EXPECT_FALSE(parse_settings(to_toml(*old)).value().menus.new_pages);
}
