// The pages drawn in the cockpit's window and the quit prompt: what their layout record moves.
#include "games/common/screens/cockpit_menu.h"
#include "games/common/session.h"
#include "games/common/ui/quit_prompt.h"

#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

content::font small_font() {
    content::font f;
    f.first_char = 32;
    f.glyph_count = 95;
    f.height = 5;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = 4;
    f.row_bytes = 1;
    for (int c = 0; c < 95; ++c)
        f.glyphs.push_back(std::vector<std::uint8_t>(6, 0xF0));
    return f;
}

class plain_screen final : public ui::screen {
public:
    std::string_view name() const override { return "plain"; }
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::none(); }
    void draw(ui::screen_context& ctx) override { ctx.renderer.clear(0, 7); }
};

combat::ship_systems a_ship;

screens::cockpit_menu_screen::assets blank_assets() {
    screens::cockpit_menu_screen::assets a;
    auto picture = std::make_shared<content::image>();
    picture->width = 320, picture->height = 200;
    picture->pixels.assign(320 * 200, 0);
    a.cockpit.picture = picture;
    a.font = small_font();
    a.instruments.ship = &a_ship;
    return a;
}

/// One notch of the wheel, as the platform gives it: down and up before the tick.
void notch(session& s, const char* code) {
    s.feed({input::input_event::kind::button, code, true, 0, 0});
    s.feed({input::input_event::kind::button, code, false, 0, 0});
    s.tick();
}

} // namespace

TEST(window_pages, a_notch_of_the_wheel_is_no_key_to_bind) {
    session s(small_font(), ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    auto made = std::make_unique<screens::cockpit_menu_screen>(
        "settings_keys", blank_assets(), "Keys",
        std::vector<screens::cockpit_menu_screen::item>{{"Fire", true}}, nullptr);
    auto* menu = made.get();
    s.screens().push(std::move(made));
    std::optional<input::input_code> bound;
    menu->capture("Fire", [&bound](const input::input_code& code) { bound = code; });
    s.tick();
    notch(s, "mouse:wheel_up");
    notch(s, "mouse:wheel_down");
    EXPECT_TRUE(menu->capturing());
    EXPECT_FALSE(bound);
    s.tap("key:f");
    s.tick();
    EXPECT_FALSE(menu->capturing());
    EXPECT_EQ(bound, input::input_code("key:f"));
}

TEST(window_pages, a_notch_of_the_wheel_does_not_answer_the_quit_prompt) {
    session s(small_font(), ui::default_bindings());
    s.screens().push(std::make_unique<plain_screen>());
    s.screens().push(std::make_unique<ui::quit_prompt>());
    for (const char* code : {"mouse:wheel_up", "mouse:wheel_down"}) {
        notch(s, code);
        s.tick();
        ASSERT_EQ(s.screens().top()->name(), "quit_prompt") << code;
    }
    s.tap("key:n");
    s.tick();
    s.tick();
    EXPECT_EQ(s.screens().top()->name(), "plain");
}
