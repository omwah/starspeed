// The Settings and Pause pages of a pack game made of the interface's controls, which are the
// default, against the pages of words asked for (the settings' `[menus] new_pages = false`): every
// line of the one is on the other, the same choices leave the same settings, and keys, pad and pointer all reach them.

#include "formats/modern/png.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/world/components.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "settings/settings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The game at its main menu, with the old pages or the new, and the lines only a window has.
struct menus {
    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;

    /// `new_pages` none: the pages are left as the settings have them.
    menus(const char* folder, std::optional<bool> new_pages) : run(fresh_dir(folder)) {
        EXPECT_TRUE(run.start());
        if (new_pages)
            run.preferences->change(
                [new_pages](settings::settings& s) { s.menus.new_pages = *new_pages; });
        run.preferences->set_graphics([] { return std::string("vulkan, a card"); });
        run.preferences->set_vsync_offered(true);
        run.preferences->set_largest_percent(200);
        run.preferences->set_renderer_started(settings::renderer_choice::automatic);
        run.preferences->set_picture_offered(true, false);
        walk = std::make_unique<games::headless_run>(*run.session);
        EXPECT_TRUE(through_the_title(*walk));
    }

    const games::screens::cockpit_menu_screen* top() const {
        return dynamic_cast<const games::screens::cockpit_menu_screen*>(
            run.session->screens().top());
    }
    void tap(const char* code) {
        ASSERT_TRUE(press(*walk, code)) << code;
        walk->run_ticks(2);
    }
    void open_settings() {
        tap("key:down");
        tap("key:return");
        walk->run_ticks(3);
        ASSERT_EQ(walk->screen_name(), "settings");
    }
    /// Takes line `n` of the page on top, from its first.
    void take_line(int n) {
        for (int i = 0; i < n; ++i)
            tap("key:down");
        tap("key:return");
    }
    /// Moves the pointer to (x, y) of the page's units: the picture is two pixels to each.
    void point(int x, int y) {
        walk->feed({input::input_event::kind::pointer, {}, false, 2 * x, 2 * y});
        walk->run_ticks(2);
    }
    /// The control of line `n` of a new page.
    const games::ui::placed_control* control(int n) const {
        const auto* const menu = top();
        return menu ? menu->controls().find("page/lines/line" + std::to_string(n)) : nullptr;
    }
    /// Clicks `across` hundredths of the way along line `n`.
    void click(int n, int across = 50) {
        const auto* const c = control(n);
        ASSERT_TRUE(c && c->shown) << "line " << n;
        point(c->area.x + c->area.w * across / 100, c->area.y + c->area.h / 2);
        tap("mouse:left");
    }
    std::vector<std::string> labels() const {
        std::vector<std::string> out;
        if (const auto* const menu = top())
            for (const auto& item : menu->items())
                out.push_back(item.label.substr(0, item.label.find(':')));
        return out;
    }
    std::string settings_text() const {
        auto values = run.preferences->values();
        values.menus.new_pages = true;
        return settings::to_toml(values);
    }
    /// Writes the picture as `name`.png into the folder MENU_SHOTS names, if it names one.
    void keep(const std::string& name) {
        const char* const folder = std::getenv("MENU_SHOTS");
        if (!folder)
            return;
        walk->run_ticks(2);
        const auto png = formats::encode_png(run.session->draw());
        ASSERT_TRUE(png);
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
};

constexpr const char* pages[] = {"controls", "keys", "sound", "display"};

} // namespace

TEST(long_ebb_menu_pages, the_new_pages_are_the_default_and_the_old_can_be_asked_for) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool old : {false, true}) {
        menus game(old ? "starspeed_menus_asked_old" : "starspeed_menus_default", std::nullopt);
        if (old)
            game.run.preferences->change(
                [](settings::settings& s) { s.menus.new_pages = false; });
        EXPECT_EQ(game.run.preferences->values().menus.new_pages, !old);
        game.open_settings();
        ASSERT_NE(game.top(), nullptr);
        EXPECT_EQ(game.top()->controls().laid_out(), !old);
    }
}

TEST(long_ebb_menu_pages, every_line_of_every_old_page_is_a_control_of_the_new_one) {
    SKIP_WITHOUT_LARGE_FILES();
    menus before("starspeed_menus_lines_old", false);
    menus after("starspeed_menus_lines_new", true);
    for (auto* const game : {&before, &after}) {
        game->open_settings();
        game->keep(std::string(game == &before ? "old" : "new") + "_settings");
    }
    ASSERT_EQ(before.labels(), after.labels());
    ASSERT_NE(after.top(), nullptr);
    // (The pack's own colours, a black screen with no fill behind a line until it is chosen.)
    const auto& asked = after.top()->page_layout().menu_controls;
    ASSERT_TRUE(asked.colours);
    EXPECT_EQ(asked.theme.at("panel"), -1);
    EXPECT_EQ(asked.theme.at("button"), -1);
    for (int page = 0; page < 4; ++page) {
        before.take_line(page);
        after.take_line(page);
        EXPECT_EQ(before.labels(), after.labels()) << pages[page];
        const auto* const whole = after.top()->controls().find("page");
        ASSERT_NE(whole, nullptr);
        EXPECT_EQ(whole->area, after.top()->page_layout().window) << pages[page];
        const int count = static_cast<int>(after.labels().size());
        for (int i = 0; i < count; ++i)
            EXPECT_NE(after.control(i), nullptr) << pages[page] << " line " << i;
        for (auto* const game : {&before, &after})
            game->keep(std::string(game == &before ? "old_" : "new_") + pages[page]);
        if (page == 1) { // (the first page of keys, with its own lines)
            before.tap("key:return");
            after.tap("key:return");
            EXPECT_EQ(before.labels(), after.labels()) << "menu keys";
            before.keep("old_keys_menus");
            after.keep("new_keys_menus");
            after.tap("key:return");
            after.keep("new_keys_waiting");
            after.tap("key:escape");
            before.tap("key:return");
            before.keep("old_keys_waiting");
            before.tap("key:escape");
            before.tap("key:escape");
            after.tap("key:escape");
        }
        before.tap("key:escape");
        after.tap("key:escape");
        for (int i = 0; i < page; ++i) { // (back to the first line)
            before.tap("key:up");
            after.tap("key:up");
        }
    }
}

TEST(long_ebb_menu_pages, the_same_choices_leave_the_same_settings_by_keys_pad_and_pointer) {
    SKIP_WITHOUT_LARGE_FILES();
    menus before("starspeed_menus_same_old", false);
    menus keys("starspeed_menus_same_keys", true);
    menus pad("starspeed_menus_same_pad", true);
    menus pointer("starspeed_menus_same_pointer", true);
    for (auto* const game : {&before, &keys, &pad, &pointer})
        game->open_settings();

    // Controls: the mouse a step faster, airplane control on.
    before.take_line(0), keys.take_line(0), pad.take_line(0), pointer.click(0);
    before.tap("key:down"), before.tap("key:right"), before.tap("key:down"),
        before.tap("key:return");
    keys.tap("key:down"), keys.tap("key:right"), keys.tap("key:down"), keys.tap("key:return");
    pad.tap("pad:dpad_down"), pad.tap("pad:dpad_right"), pad.tap("pad:dpad_down"),
        pad.tap("pad:south");
    {
        const auto* const slider = pointer.control(1);
        ASSERT_TRUE(slider);
        // (The track is the right half, past the gutter; the fifth of sixteen steps is a little over a quarter.)
        const auto& o = slider->node->options;
        const int gutter =
            2 * std::max(6, pointer.run.session->font().rows_in_units() / 4);
        const int start = games::ui::slider_start(slider->area.w, o.label_room, gutter);
        const int track = slider->area.w - start - o.value_room - 1;
        pointer.point(slider->area.x + start + track * 4 / 15, slider->area.y + slider->area.h / 2);
        pointer.tap("mouse:left");
        pointer.click(2);
    }
    EXPECT_EQ(keys.settings_text(), before.settings_text());
    EXPECT_EQ(pad.settings_text(), before.settings_text());
    EXPECT_EQ(pointer.settings_text(), before.settings_text());
    EXPECT_DOUBLE_EQ(before.run.preferences->values().controls.mouse_speed, 1.25);
    EXPECT_TRUE(before.run.preferences->values().controls.airplane);

    // Back (the pointer's is its right button), and Sound: all sound off, music off.
    before.tap("key:escape"), keys.tap("key:escape"), pad.tap("pad:east"),
        pointer.tap("mouse:right");
    for (auto* const game : {&before, &keys, &pad, &pointer})
        ASSERT_EQ(game->walk->screen_name(), "settings");
    before.tap("key:down"), before.tap("key:down"), before.tap("key:return");
    keys.tap("key:down"), keys.tap("key:down"), keys.tap("key:return");
    pad.tap("pad:dpad_down"), pad.tap("pad:dpad_down"), pad.tap("pad:south");
    pointer.click(2);
    before.tap("key:return"), before.tap("key:down"), before.tap("key:down"),
        before.tap("key:return");
    keys.tap("key:return"), keys.tap("key:down"), keys.tap("key:down"), keys.tap("key:return");
    pad.tap("pad:south"), pad.tap("pad:dpad_down"), pad.tap("pad:dpad_down"), pad.tap("pad:south");
    pointer.click(0), pointer.click(2);
    EXPECT_EQ(keys.settings_text(), before.settings_text());
    EXPECT_EQ(pad.settings_text(), before.settings_text());
    EXPECT_EQ(pointer.settings_text(), before.settings_text());
}

TEST(long_ebb_menu_pages, a_key_is_taken_and_the_page_keeps_its_place) {
    SKIP_WITHOUT_LARGE_FILES();
    menus game("starspeed_menus_capture", true);
    game.open_settings();
    game.take_line(1);      // (Keys)
    game.tap("key:return"); // (the menus' keys)
    ASSERT_EQ(game.walk->screen_name(), "settings_keys");
    game.tap("key:down");
    game.tap("key:return");
    ASSERT_TRUE(game.top()->capturing());
    game.tap("key:j");
    ASSERT_FALSE(game.top()->capturing());
    EXPECT_EQ(game.top()->controls().focus(), "page/lines/line1");
    EXPECT_NE(game.settings_text().find("key:j"), std::string::npos);
    // (And by the pointer: a click on a line waits, and the next button is taken.)
    game.click(2);
    ASSERT_TRUE(game.top()->capturing());
    game.tap("key:escape");
    EXPECT_FALSE(game.top()->capturing());
    EXPECT_EQ(game.walk->screen_name(), "settings_keys");
    // (A key two actions have is told in both their lines, beside the name and not in it.)
    game.click(2);
    ASSERT_TRUE(game.top()->capturing());
    game.tap("key:j");
    for (const int line : {1, 2}) {
        const auto* const c = game.control(line);
        ASSERT_NE(c, nullptr);
        ASSERT_EQ(c->node->parts.size(), 2u);
        EXPECT_EQ(c->node->parts[0].find("also"), std::string::npos) << c->node->parts[0];
        EXPECT_NE(c->node->parts[1].find("(also: "), std::string::npos) << c->node->parts[1];
    }
}

TEST(long_ebb_menu_pages, the_pause_menu_has_its_lines_as_buttons) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool new_pages : {false, true}) {
        play game(new_pages ? "starspeed_menus_pause_new" : "starspeed_menus_pause_old");
        ASSERT_TRUE(game.begin());
        game.walk->run_ticks(10);
        if (game.walk->screen_name() != "cockpit") { // (the chart is left for the cockpit)
            ASSERT_TRUE(press(*game.walk, "key:escape"));
        }
        game.walk->run_ticks(400);
        ASSERT_EQ(game.walk->screen_name(), "cockpit");
        game.run.preferences->change(
            [new_pages](settings::settings& s) { s.menus.new_pages = new_pages; });
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        game.walk->run_ticks(4);
        ASSERT_EQ(game.walk->screen_name(), "pause_menu");
        const auto* const menu = dynamic_cast<const games::screens::cockpit_menu_screen*>(
            game.run.session->screens().top());
        ASSERT_NE(menu, nullptr);
        EXPECT_EQ(menu->controls().laid_out(), new_pages);
        if (const char* const folder = std::getenv("MENU_SHOTS")) {
            const auto png = formats::encode_png(game.run.session->draw());
            ASSERT_TRUE(png);
            std::ofstream out(std::filesystem::path(folder) /
                                  (new_pages ? "new_pause.png" : "old_pause.png"),
                              std::ios::binary);
            out.write(reinterpret_cast<const char*>(png->data()),
                      static_cast<std::streamsize>(png->size()));
        }
        if (new_pages) {
            EXPECT_EQ(menu->controls().focus(), "page/lines/line0") << "Resume";
            ASSERT_TRUE(press(*game.walk, "key:return"));
            game.walk->run_ticks(4);
            EXPECT_EQ(game.walk->screen_name(), "cockpit");
        }
    }
}
