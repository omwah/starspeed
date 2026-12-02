// Temporary: the cockpit's drawing as it was against the drawing through the compositor, on a
// cockpit made in code: with its picture and without it (the plain view).
#include "cockpit_test_assets.h"
#include "games/common/screens/cockpit_panel.h"
#include "render/indexed_renderer.h"

#include <gtest/gtest.h>

using namespace starspeed;

namespace {

void compare_over_ticks(bool with_cockpit) {
    auto a = test::cockpit_assets(games::screens::original_cockpit_layout(), with_cockpit);
    games::screens::combat_screen cockpit(std::move(a), core::shared_rng(7));
    const auto bindings = games::ui::default_bindings();
    input::input_state in(bindings);
    const auto font = test::block_font();
    games::ui::theme theme;
    render::indexed_renderer play, old_r, new_r;
    games::ui::install_ui_palette(old_r);
    games::ui::install_ui_palette(new_r);
    games::ui::screen_context ctx{play, in, font, theme};
    games::ui::screen_context old_ctx{old_r, in, font, theme};
    games::ui::screen_context new_ctx{new_r, in, font, theme};
    bool target = false, no_target = false, banner = false, no_banner = false;
    for (int tick = 0; tick < 300; ++tick) {
        if (tick == 5)
            cockpit.say("A LINE");
        (void)cockpit.update(ctx);
        const auto now = cockpit.compare_now();
        EXPECT_EQ(now.cockpit, with_cockpit);
        (now.target ? target : no_target) = true;
        (now.banner ? banner : no_banner) = true;
        cockpit.compare_draw_both(old_ctx, new_ctx);
        ASSERT_EQ(old_r.screen_image().pixels, new_r.screen_image().pixels) << "tick " << tick;
    }
    EXPECT_TRUE(target);
    EXPECT_TRUE(banner && no_banner);
    (void)no_target;
}

} // namespace

TEST(cockpit_compare_unit, the_cockpit_made_in_code_draws_as_before) {
    compare_over_ticks(true);
}

TEST(cockpit_compare_unit, the_plain_view_draws_as_before) {
    compare_over_ticks(false);
}

TEST(cockpit_compare_unit, the_panel_of_the_pages_composes_as_before) {
    games::screens::cockpit_panel::assets a;
    a.picture = test::pattern(320, 200, 3);
    content::palette pal;
    games::screens::cockpit_panel panel(a, pal);
    bool dark = false, bright = false, many = false, few = false, none = false;
    for (int wait = 0; wait < 800; wait += 37)
        for (int missiles = -1; missiles < 13; ++missiles)
            for (int speed = -5; speed < 80; speed += 9)
                for (int fuel = -10; fuel < 620; fuel += 47) {
                    games::screens::instrument_readings r;
                    r.gun_wait = wait, r.missiles = missiles, r.speed = speed, r.fuel = fuel;
                    const auto old_picture = panel.old_compose(r);
                    ASSERT_EQ(panel.compose(r), old_picture);
                    (wait > 0 ? dark : bright) = true;
                    (missiles > 5 ? many : missiles > 0 ? few : none) = true;
                }
    EXPECT_TRUE(dark && bright && many && few && none);
}
