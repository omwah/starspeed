// The hum of the spindrive: a game whose cues have it hears the whole spin-up as the rush begins,
// the steady note if it comes into the rush late, a short fade as the rush ends or is left, and the
// fall once; a game without the cues hears nothing of it.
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

/// A driver that does nothing.
struct quiet_driver final : audio::sound_driver {
    void play(int, int) override {}
    void stop() override {}
    void tick() override {}
};

/// The drive's cues with a different steady value for each, so that what is sounding is read from
/// one frame: the whole run 100, the steady note 200, the fall 4000 (for 1000 frames).
constexpr auto drive_cues = R"({"cues": {
    "effect.drive.run": {"sources": [{"recording": "run.wav", "loop": true}]},
    "effect.drive.loop": {"sources": [{"recording": "loop.wav", "loop": true}]},
    "effect.drive.spin_down": {"sources": [{"recording": "down.wav"}]}}})";

/// A player of the cues in `text` over a mixer that renders at 1000 frames a second, and a screen
/// context to run a cockpit with.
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
    /// Whether a cue of the drive's was asked for that the game does not have.
    bool asked_for_a_drive_cue() const {
        for (const auto& name : unknown)
            if (name.rfind("effect.drive.", 0) == 0)
                return true;
        return false;
    }
    /// The next frame of what is sounding.
    int frame() {
        std::vector<std::int16_t> out(2);
        mixed.render(out, 1000);
        return out[0];
    }
    /// Skips `frames` frames of it.
    void skip(int frames) {
        for (int i = 0; i < frames; ++i)
            frame();
    }
    /// One update and draw of the cockpit.
    ui::screen_action tick(screens::combat_screen& screen) {
        auto action = screen.update(ctx);
        screen.draw(ctx);
        input.end_tick();
        return action;
    }
};

/// A cockpit that is in the rush for `frames` game frames.
screens::combat_screen::assets rush_assets(int frames) {
    auto a = test::cockpit_assets(screens::original_cockpit_layout());
    a.approach = true;
    a.drive_frames = frames;
    return a;
}

/// Updates the cockpit until it asks for something, at most `most` times; its first request.
ui::screen_action run_to_the_end(rig& r, screens::combat_screen& screen, int most = 4000) {
    for (int i = 0; i < most; ++i)
        if (auto action = r.tick(screen); action.what != ui::screen_action::kind::none)
            return action;
    ADD_FAILURE() << "the rush does not end";
    return {};
}

} // namespace

TEST(drive_sound, the_rush_begins_with_the_whole_spin_up_and_goes_on_as_one_voice) {
    rig r(drive_cues);
    auto screen_made = games::make_cockpit_maker()->make(rush_assets(60), core::shared_rng(5));
    auto& screen = *screen_made;
    EXPECT_EQ(r.mixed.effects_playing(), 0) << "nothing sounds before the cockpit runs";
    ASSERT_EQ(r.tick(screen).what, ui::screen_action::kind::none);
    EXPECT_EQ(r.mixed.effects_playing(), 1);
    EXPECT_EQ(r.frame(), 100) << "the run: the spin-up with the steady note after it";
    for (int i = 0; i < 20; ++i)
        r.tick(screen);
    EXPECT_TRUE(screen.driving());
    EXPECT_EQ(r.mixed.effects_playing(), 1) << "it is not started again each tick";
    EXPECT_EQ(r.frame(), 100);
}

TEST(drive_sound, the_rush_that_ends_fades_the_hum_out_and_plays_the_fall_once) {
    rig r(drive_cues);
    auto screen_made = games::make_cockpit_maker()->make(rush_assets(30), core::shared_rng(5));
    auto& screen = *screen_made;
    r.tick(screen);
    r.skip(1);
    // (The cockpit has nothing to go on to: it leaves.)
    const auto action = run_to_the_end(r, screen);
    EXPECT_EQ(action.what, ui::screen_action::kind::pop);
    // The fall is heard from the first frame and the hum fades under it for 30 frames, not at once
    // (which would click) and not for longer.
    const int first = r.frame();
    EXPECT_GT(first, 4000) << "the hum has not stopped dead";
    EXPECT_LE(first, 4100);
    int last = first;
    for (int i = 1; i < 30; ++i) {
        const int now = r.frame();
        EXPECT_LE(now, last) << "the hum only falls away, frame " << i;
        last = now;
    }
    EXPECT_EQ(r.frame(), 4000) << "the hum is gone, the fall plays on";
    EXPECT_EQ(r.mixed.effects_playing(), 1);
    EXPECT_FALSE(r.asked_for_a_drive_cue());
}

TEST(drive_sound, a_cockpit_that_follows_the_rush_plays_the_fall_and_the_rush_does_not) {
    rig r(drive_cues);
    auto a = rush_assets(30);
    a.after_drive = []() -> std::unique_ptr<ui::screen> {
        auto arrival = test::cockpit_assets(screens::original_cockpit_layout());
        arrival.approach = true;
        auto next = games::make_cockpit_maker()->make(std::move(arrival), core::shared_rng(6));
        next->come_out_of_drive();
        return next;
    };
    auto screen_made = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
    auto& screen = *screen_made;
    r.tick(screen);
    auto action = run_to_the_end(r, screen);
    ASSERT_EQ(action.what, ui::screen_action::kind::replace);
    auto* const arrival = dynamic_cast<screens::combat_screen*>(action.next.get());
    ASSERT_NE(arrival, nullptr);
    ASSERT_TRUE(arrival->coming_in());
    // The hum fades out after the rush's last update and nothing else sounds until the way in is
    // run: it plays the fall, so that it is not heard twice.
    EXPECT_GE(r.frame(), 1);
    r.skip(40);
    EXPECT_EQ(r.mixed.effects_playing(), 0);
    EXPECT_EQ(r.frame(), 0);
    r.tick(*arrival);
    EXPECT_EQ(r.mixed.effects_playing(), 1);
    EXPECT_EQ(r.frame(), 4000);
    r.tick(*arrival);
    EXPECT_EQ(r.mixed.effects_playing(), 1) << "the fall is played once";
}

TEST(drive_sound, a_rush_met_late_is_the_steady_note_and_a_lost_voice_is_begun_again_as_it) {
    rig r(drive_cues);
    auto screen_made = games::make_cockpit_maker()->make(rush_assets(600), core::shared_rng(5));
    auto& screen = *screen_made;
    // The sound is switched off as the rush begins, and on again some way into it.
    r.ctx.sound = nullptr;
    for (int i = 0; i < 10; ++i)
        r.tick(screen);
    EXPECT_EQ(r.mixed.effects_playing(), 0);
    r.ctx.sound = r.player.get();
    r.tick(screen);
    EXPECT_EQ(r.mixed.effects_playing(), 1);
    EXPECT_EQ(r.frame(), 200) << "the steady note: the spin-up was not heard";
    // The voice is lost (the mixer is cleared, as switching the sound off and on does).
    r.mixed.stop_all();
    r.tick(screen);
    EXPECT_EQ(r.mixed.effects_playing(), 1);
    EXPECT_EQ(r.frame(), 200) << "begun again as the steady note, not the spin-up";
    r.tick(screen);
    EXPECT_EQ(r.mixed.effects_playing(), 1);
}

TEST(drive_sound, a_game_without_the_cues_hears_nothing_of_the_drive) {
    for (const char* const cues : {R"({"cues": {}})", R"({"cues": {
            "effect.drive.loop": {"sources": [{"recording": "loop.wav", "loop": true}]},
            "effect.drive.spin_down": {"sources": [{"recording": "down.wav"}]}}})"}) {
        rig r(cues);
        auto screen_made = games::make_cockpit_maker()->make(rush_assets(30), core::shared_rng(5));
        auto& screen = *screen_made;
        for (int i = 0; i < 5; ++i)
            r.tick(screen);
        EXPECT_EQ(r.mixed.effects_playing(), 0) << "no hum without a run cue: " << cues;
        const auto action = run_to_the_end(r, screen);
        EXPECT_EQ(action.what, ui::screen_action::kind::pop);
        EXPECT_EQ(r.frame(), 0) << "and no fall, for a hum that was not begun";
        EXPECT_EQ(r.mixed.effects_playing(), 0);
        EXPECT_FALSE(r.asked_for_a_drive_cue())
            << "the drive's cues are not asked for where they are not";
    }
}
