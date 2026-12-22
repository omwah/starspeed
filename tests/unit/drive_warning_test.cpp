// A warning in the spindrive that a fleet is near: the ship stays in the drive and the stars rush
// on, the line stays up and the klaxon sounds again and again; the probe key, the fleet engaging
// and the warning's end each lead on, and the klaxon stops with them; the warning keeps its state
// for a save; a game without the klaxon's cue hears nothing of it.
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "audio/sound_driver.h"
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "formats/modern/wav.h"
#include "games/builtin_modules.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;

struct quiet_driver final : audio::sound_driver {
    void play(int, int) override {}
    void stop() override {}
    void tick() override {}
};

/// The klaxon: a short sound of a steady 300 (5 frames of a mixer at 1000 a second), so that one
/// sounding is over long before the next.
constexpr auto klaxon_cues = R"({"cues": {
    "effect.cockpit.klaxon": {"sources": [{"recording": "klaxon.wav"}]}}})";

/// A player of the cues in `text`, a screen context to run a cockpit with, and how often the
/// klaxon has been started.
struct rig {
    audio::cue_map map;
    quiet_driver driver;
    audio::mixer mixed;
    std::unique_ptr<audio::cue_player> player;
    std::map<std::string, core::byte_vector, std::less<>> held;
    std::vector<std::string> unknown;
    render::indexed_renderer renderer{screens::original_cockpit_layout().space};
    content::font font = test::block_font();
    ui::theme theme;
    input::bindings bindings = ui::default_bindings();
    input::input_state input{bindings};
    ui::screen_context ctx{renderer, input, font, theme};

    explicit rig(std::string_view text) {
        auto parsed = audio::cue_map::parse(text);
        EXPECT_TRUE(parsed) << parsed.error().message;
        if (parsed)
            map = std::move(*parsed);
        held["klaxon.wav"] = formats::encode_wav(std::vector<std::int16_t>(5, 300), 1000);
        held["run.wav"] = formats::encode_wav(std::vector<std::int16_t>{100}, 1000);
        held["loop.wav"] = formats::encode_wav(std::vector<std::int16_t>{200}, 1000);
        held["down.wav"] = formats::encode_wav(std::vector<std::int16_t>(1000, 4000), 1000);
        player = std::make_unique<audio::cue_player>(map, driver);
        player->set_stop("control.stop");
        player->on_unknown([this](std::string_view name) { unknown.emplace_back(name); });
        player->play_recordings(mixed,
                                [this](std::string_view path) -> core::result<core::byte_vector> {
                                    const auto at = held.find(path);
                                    if (at == held.end())
                                        return core::fail(core::errc::not_found, "no such file");
                                    return at->second;
                                });
        ctx.sound = player.get();
    }
    /// The next frame of what is sounding.
    int frame() {
        std::vector<std::int16_t> out(2);
        mixed.render(out, 1000);
        return out[0];
    }
    void skip(int frames) {
        for (int i = 0; i < frames; ++i)
            frame();
    }
    /// One update and draw of the cockpit, with `code` pressed first if one is given.
    ui::screen_action tick(screens::combat_screen& screen, const char* code = nullptr) {
        if (code) {
            input.handle({input::input_event::kind::button, code, true, 0, 0});
            input.handle({input::input_event::kind::button, code, false, 0, 0});
        }
        auto action = screen.update(ctx);
        screen.draw(ctx);
        input.end_tick();
        return action;
    }
    bool asked_for_the_klaxon() const {
        for (const auto& name : unknown)
            if (name == "effect.cockpit.klaxon")
                return true;
        return false;
    }
};

/// A cockpit in the drive for `frames` game frames, warned of a fleet that engages at `engage_at`
/// (-1: never); `led_to` says what the warning led to.
struct warned {
    std::unique_ptr<screens::combat_screen> screen;
    std::string led_to;
    warned(int frames, int engage_at) {
        auto a = test::cockpit_assets(screens::original_cockpit_layout());
        a.approach = true;
        a.drive_frames = frames;
        screen = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
        screens::combat_screen::warning_plan plan;
        const auto lead = [this](const char* name) {
            return screens::combat_screen::next_fn([this, name]() -> std::unique_ptr<ui::screen> {
                led_to = name;
                return nullptr;
            });
        };
        plan.on_probe = lead("probe");
        plan.on_engage = lead("engage");
        plan.on_passed = lead("passed");
        plan.engage_at = engage_at;
        plan.species = 3;
        plan.level = 1;
        screen->warn("Ships near.", std::move(plan));
    }
    /// Runs updates until `frames` more game frames have gone or the warning has led on.
    void run(rig& r, int frames, const char* code = nullptr) {
        const int until = screen->frames() + frames;
        for (int i = 0; i < 4000; ++i) {
            const auto action = r.tick(*screen, i == 0 ? code : nullptr);
            if (action.what != ui::screen_action::kind::none || !led_to.empty())
                return;
            if (screen->frames() >= until)
                return;
        }
    }
};

} // namespace

TEST(drive_warning, the_ship_stays_in_the_drive_with_the_line_up_until_the_warning_has_run) {
    rig r(klaxon_cues);
    warned w(90, -1);
    EXPECT_TRUE(w.screen->warning());
    EXPECT_TRUE(w.screen->driving());
    w.run(r, 60);
    EXPECT_EQ(w.led_to, "") << "the fleet is not met before the warning has run";
    EXPECT_TRUE(w.screen->driving()) << "the stars still rush";
    EXPECT_FALSE(w.screen->passing()) << "the ship is not held as in a meeting";
    EXPECT_EQ(w.screen->banner(), "Ships near.");
    EXPECT_GE(w.screen->sim().at(0).speed, screens::combat_screen::coming_in_speed)
        << "at the drive's full speed";
    w.run(r, 60);
    EXPECT_EQ(w.led_to, "passed") << "the fleet is left behind and the journey goes on";
    EXPECT_FALSE(w.screen->warning());
}

TEST(drive_warning, the_klaxon_sounds_once_a_second_while_the_warning_lasts_and_stops_with_it) {
    rig r(klaxon_cues);
    warned w(90, -1);
    r.tick(*w.screen);
    EXPECT_EQ(r.mixed.effects_playing(), 1) << "the klaxon sounds as the warning begins";
    r.skip(10);
    EXPECT_EQ(r.mixed.effects_playing(), 0) << "one sounding is short";
    int soundings = 1;
    for (int i = 0; i < 4000 && w.led_to.empty(); ++i) {
        const int before = w.screen->frames();
        r.tick(*w.screen);
        if (w.screen->frames() != before && r.mixed.effects_playing() > 0) {
            ++soundings;
            r.skip(10);
        }
    }
    EXPECT_EQ(w.led_to, "passed");
    EXPECT_GE(soundings, 90 / screens::combat_screen::klaxon_frames - 1);
    EXPECT_LE(soundings, 90 / screens::combat_screen::klaxon_frames + 1);
    r.skip(100);
    EXPECT_EQ(r.mixed.effects_playing(), 0) << "nothing sounds once the warning is over";
}

TEST(drive_warning, the_klaxon_is_stopped_in_the_middle_of_a_sounding_when_the_probe_is_fired) {
    rig r(klaxon_cues);
    // (A long sounding: it would go on for a second if it were not stopped.)
    r.held["klaxon.wav"] = formats::encode_wav(std::vector<std::int16_t>(1000, 300), 1000);
    warned w(90, -1);
    r.tick(*w.screen);
    ASSERT_EQ(r.mixed.effects_playing(), 1);
    EXPECT_EQ(r.frame(), 300);
    w.run(r, 5, "key:p");
    EXPECT_EQ(w.led_to, "probe") << "the probe key drops the ship out to hail the fleet";
    r.skip(100);
    EXPECT_EQ(r.mixed.effects_playing(), 0) << "the klaxon has stopped";
}

TEST(drive_warning, a_fleet_that_engages_drops_the_ship_out_at_its_frame) {
    rig r(klaxon_cues);
    warned w(150, 40);
    w.run(r, 30);
    EXPECT_EQ(w.led_to, "") << "before the fleet engages the ship stays in the drive";
    w.run(r, 30);
    EXPECT_EQ(w.led_to, "engage");
}

TEST(drive_warning, other_keys_do_not_end_the_warning) {
    rig r(klaxon_cues);
    warned w(150, -1);
    w.run(r, 3, "key:return");
    w.run(r, 3, "key:space");
    w.run(r, 3, "key:=");
    EXPECT_EQ(w.led_to, "");
    EXPECT_TRUE(w.screen->warning());
}

TEST(drive_warning, the_warning_keeps_how_far_it_has_run_and_a_restored_one_goes_on_from_there) {
    rig r(klaxon_cues);
    warned w(150, 120);
    w.run(r, 45);
    const auto now = w.screen->warning_now();
    ASSERT_TRUE(now);
    EXPECT_GE(now->frames, 45);
    EXPECT_LE(now->frames, 50);
    EXPECT_EQ(now->engage_at, 120);
    EXPECT_EQ(now->species, 3);
    EXPECT_EQ(now->level, 1);
    // A cockpit made afresh, put where the first was: it engages after what is left.
    warned again(150, 120);
    again.screen->restore_warning(*now);
    again.run(r, 120 - now->frames - 5);
    EXPECT_EQ(again.led_to, "");
    again.run(r, 10);
    EXPECT_EQ(again.led_to, "engage");
}

TEST(drive_warning, a_cockpit_with_no_warning_has_none_to_keep) {
    auto a = test::cockpit_assets(screens::original_cockpit_layout());
    a.drive_frames = 60;
    auto screen_made = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
    auto& screen = *screen_made;
    EXPECT_FALSE(screen.warning());
    EXPECT_FALSE(screen.warning_now());
}

TEST(drive_warning, a_game_without_the_klaxon_hears_nothing_and_asks_for_nothing) {
    rig r(R"({"cues": {}})");
    warned w(60, -1);
    w.run(r, 90);
    EXPECT_EQ(w.led_to, "passed");
    EXPECT_FALSE(r.asked_for_the_klaxon());
    EXPECT_EQ(r.mixed.effects_playing(), 0);
}

TEST(drive_warning, a_rush_that_leads_into_a_warning_plays_no_fall_and_the_warning_hums_on) {
    // (The drive's cues with a steady value for each: the run 100, the steady note 200, the fall
    // 4000; no klaxon, so that the hum alone is heard.)
    rig r(R"({"cues": {
        "effect.drive.run": {"sources": [{"recording": "run.wav", "loop": true}]},
        "effect.drive.loop": {"sources": [{"recording": "loop.wav", "loop": true}]},
        "effect.drive.spin_down": {"sources": [{"recording": "down.wav"}]}}})");
    auto w = std::make_shared<warned>(90, -1);
    auto* const warning = w->screen.get();
    auto a = test::cockpit_assets(screens::original_cockpit_layout());
    a.approach = true;
    a.drive_frames = 30;
    a.after_drive = [w]() -> std::unique_ptr<ui::screen> { return std::move(w->screen); };
    auto rush_made = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
    auto& rush = *rush_made;
    ui::screen_action action;
    for (int i = 0; i < 4000 && action.what == ui::screen_action::kind::none; ++i)
        action = r.tick(rush);
    ASSERT_EQ(action.what, ui::screen_action::kind::replace);
    ASSERT_EQ(action.next.get(), warning) << "the rush leads into the warning";
    r.skip(100);
    EXPECT_NE(r.frame(), 4000) << "no fall: the ship stays in the drive";
    r.tick(*warning);
    r.skip(50);
    EXPECT_EQ(r.frame(), 200) << "the warning hums the steady note, not the spin-up again";
    EXPECT_TRUE(warning->driving());
}

namespace {

/// A page that is opened over a cockpit and does nothing.
class page_over final : public ui::screen {
public:
    std::string_view name() const override { return "page_over"; }
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::none(); }
    void draw(ui::screen_context&) override {}
};

/// A meeting held in the drive (the flow of the rule `journey_meetings`) of 1000 frames that never engages, with a
/// pause menu to open over it; or, with `warp` false, the plain warning of the original games.
struct held_meeting {
    std::unique_ptr<screens::combat_screen> screen;
    explicit held_meeting(bool warp = true) {
        auto a = test::cockpit_assets(screens::original_cockpit_layout());
        a.approach = true;
        a.drive_frames = 1000;
        a.on_pause = [](std::shared_ptr<screens::combat_screen::assets::pause_request>, bool,
                        bool) -> std::unique_ptr<ui::screen> { return std::make_unique<page_over>(); };
        screen = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
        screens::combat_screen::warning_plan plan;
        plan.species = 3;
        plan.level = 1;
        plan.hail_key = true;
        if (warp)
            screen->meet_in_warp("Ships near.", std::move(plan));
        else
            screen->warn("Ships near.", std::move(plan));
    }
    int frames() const { return screen->warning_now()->frames; }
    /// One update at the game's tick `tick`.
    ui::screen_action at(rig& r, std::uint64_t tick, const char* code = nullptr) {
        r.ctx.tick = tick;
        return r.tick(*screen, code);
    }
};

} // namespace

TEST(drive_warning, the_ticks_a_page_was_over_a_meeting_held_in_the_drive_are_counted_into_its_time) {
    rig r(klaxon_cues);
    held_meeting m;
    std::uint64_t tick = 1;
    for (; tick <= 20; ++tick)
        m.at(r, tick);
    const int before = m.frames();
    ASSERT_GT(before, 0);
    // The cockpit is not updated for 140 ticks (a page is over it, and the game's tick goes on): when it is, its time has
    // gone on by the frames those ticks make, 15 a second of 70 ticks, and its own tick's frame at most.
    tick += 140;
    m.at(r, tick);
    EXPECT_GE(m.frames() - before, 30) << "the time under the page is counted";
    EXPECT_LE(m.frames() - before, 32);
    // Without a gap, a tick runs at most a frame, as it did.
    const int then = m.frames();
    m.at(r, ++tick);
    EXPECT_LE(m.frames() - then, 1);
}

TEST(drive_warning, no_time_is_counted_where_the_game_keeps_no_tick_or_for_a_warning_that_is_not_a_meeting) {
    rig r(klaxon_cues);
    {
        // (A host or a test that does not count ticks leaves the context's tick at 0: nothing is taken to have passed.)
        held_meeting m;
        for (int i = 0; i < 20; ++i)
            m.at(r, 0);
        const int before = m.frames();
        for (int i = 0; i < 20; ++i)
            m.at(r, 0);
        EXPECT_LE(m.frames() - before, 6) << "twenty ticks, a frame in about every five";
    }
    {
        // (A warning in the drive of the original games is held by what is over it, as ever.)
        held_meeting w(false);
        std::uint64_t tick = 1;
        for (; tick <= 20; ++tick)
            w.at(r, tick);
        const int before = w.frames();
        w.at(r, tick + 700);
        EXPECT_LE(w.frames() - before, 1);
    }
}

TEST(drive_warning, the_time_under_the_pause_menu_is_not_counted_but_that_under_any_other_page_is) {
    rig r(klaxon_cues);
    held_meeting m;
    std::uint64_t tick = 1;
    for (; tick <= 20; ++tick)
        m.at(r, tick);
    const int before = m.frames();
    // The pause key opens the menu over the meeting; the menu is up for a quarter of a minute of ticks.
    ASSERT_EQ(m.at(r, tick, "key:escape").what, ui::screen_action::kind::push);
    tick += 70 * 15;
    ASSERT_EQ(m.at(r, tick).what, ui::screen_action::kind::none);
    EXPECT_LE(m.frames() - before, 2) << "nothing runs under the pause menu";
    // A page of any other kind (the chart, the Settings, a file dialog) is over it as a later tick's gap is: counted.
    const int then = m.frames();
    tick += 140;
    m.at(r, tick);
    EXPECT_GE(m.frames() - then, 30);
    EXPECT_LE(m.frames() - then, 32);
}
