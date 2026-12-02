// TEMPORARY: the system view drawn by its layout record against the code it replaced, frame by
// frame over every state the page has.
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "games/common/world/components.h"
#include "render/indexed_renderer.h"

#include <array>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

/// A font whose letters all differ, so that a word drawn anywhere else shows.
content::font varied_font() {
    content::font f;
    f.first_char = 32;
    f.glyph_count = 95;
    f.height = 5;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = 5;
    f.row_bytes = 1;
    for (int c = 0; c < 95; ++c) {
        std::vector<std::uint8_t> g(6);
        for (int y = 0; y < 6; ++y)
            g[static_cast<std::size_t>(y)] =
                static_cast<std::uint8_t>(((c * 7 + y * 13) & 0xF8) | 0x80);
        f.glyphs.push_back(std::move(g));
    }
    return f;
}

struct predicates {
    std::array<int, 2> any_deposit{}, mined_seen{}, odd_count{}, message{}, chosen_last{};
    void note(int which, bool value) {
        auto& p = which == 0   ? any_deposit
                  : which == 1 ? mined_seen
                  : which == 2 ? odd_count
                  : which == 3 ? message
                               : chosen_last;
        ++p[value ? 1 : 0];
    }
};

/// Draws the screen both ways at two line heights and compares every pixel.
void compare(screens::system_screen& page, const content::font& font, int& frames) {
    input::bindings b = ui::default_bindings();
    input::input_state in(b);
    ui::theme theme;
    for (const int line_height : {9, 12}) {
        render::indexed_renderer a, n;
        ui::screen_context ca{a, in, font, theme, line_height};
        ui::screen_context cn{n, in, font, theme, line_height};
        page.old_draw(ca);
        page.draw(cn);
        const auto& pa = a.screen_image().pixels;
        const auto& pn = n.screen_image().pixels;
        ASSERT_EQ(pa.size(), pn.size());
        int differ = 0;
        for (std::size_t i = 0; i < pa.size(); ++i)
            differ += pa[i] != pn[i];
        EXPECT_EQ(differ, 0) << "frame " << frames;
        ++frames;
    }
}

} // namespace

TEST(system_view_compare, draws_every_state_as_the_code_it_replaced) {
    int frames = 0;
    predicates seen;
    const auto font = varied_font();
    // Each species, each kind of system, and deposits from none to eleven, mined and not.
    struct case_ {
        int species, kind;
        std::vector<int> deposits; // (slot, byte)
        bool at_ship;
    };
    const std::vector<case_> cases{
        {1, 2, {}, true},
        {5, 2, {1, 2}, true},
        {3, 1, {0, 0x11, 1, 3}, false},
        {0, 0xFF, {0, 4, 2, 0x12, 4, 1}, true},
        {17, 0, {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 0x10, 6, 1, 7, 2, 8, 3, 9, 4, 10, 0x13}, true},
        {2, 1, {10, 2}, true},
    };
    for (const auto& c : cases) {
        entt::registry world;
        content::string_table strings;
        strings.set("species.name.0", "BROODMASTER");
        strings.set("species.name.3", "FEL");
        content::cluster cl;
        content::star_system here;
        here.name = "A SYSTEM OF A LONGER NAME";
        here.x = -12, here.y = 345, here.z = 6;
        here.species = static_cast<std::uint8_t>(c.species);
        here.trailer = {0, 0, 0, 0, 0, static_cast<std::uint8_t>(c.kind)};
        here.deposits.fill(0xFF);
        for (std::size_t i = 0; i + 1 < c.deposits.size(); i += 2)
            here.deposits[static_cast<std::size_t>(c.deposits[i])] =
                static_cast<std::uint8_t>(c.deposits[i + 1]);
        content::star_system there = here;
        there.name = "AWAY";
        cl.systems = {here, there};
        const auto systems = spawn_cluster(world, cl);
        ensure_player(world, c.at_ship ? systems[0] : systems[1]);
        session s{font, ui::default_bindings()};
        const auto talk = [](int species) -> std::unique_ptr<ui::screen> {
            return species == 5 ? std::make_unique<screens::alert_screen>("x", 1, nullptr, nullptr)
                                : nullptr;
        };
        const auto none = []() -> std::unique_ptr<ui::screen> { return nullptr; };
        s.screens().push(std::make_unique<screens::system_screen>(
            screens::environment{world, strings}, systems[0], talk, nullptr, none, none));
        auto* page = dynamic_cast<screens::system_screen*>(s.screens().top());
        ASSERT_NE(page, nullptr);
        bool message = false;
        const auto note = [&] {
            const auto& slots = world.get<system_deposits>(systems[0]).slots;
            int count = 0;
            bool mined = false;
            for (const auto b : slots)
                if (b != 0xFF)
                    ++count, mined |= (b & 0x10) != 0;
            seen.note(0, count > 0);
            seen.note(1, mined);
            seen.note(2, count % 2 == 1);
            seen.note(3, message);
            compare(*page, font, frames);
        };
        note();
        // Every line of the menu in turn, both ways round.
        for (int i = 0; i < 7; ++i) {
            s.tap("key:down");
            note();
        }
        for (int i = 0; i < 7; ++i) {
            s.tap("key:up");
            note();
        }
        // Mining until there is nothing (or no pod) left, where the ship is.
        if (c.at_ship) {
            if (c.species == 5) // (the cursor starts on TALK, the line above MINE)
                s.tap("key:down");
            for (int i = 0; i < 8 && s.screens().top() == page; ++i) {
                s.tap("key:return");
                message = true;
                note();
            }
        }
    }
    EXPECT_GT(seen.any_deposit[0], 0);
    EXPECT_GT(seen.any_deposit[1], 0);
    EXPECT_GT(seen.mined_seen[0], 0);
    EXPECT_GT(seen.mined_seen[1], 0);
    EXPECT_GT(seen.odd_count[0], 0);
    EXPECT_GT(seen.odd_count[1], 0);
    EXPECT_GT(seen.message[0], 0);
    EXPECT_GT(seen.message[1], 0);
    std::printf("system view: %d frames compared\n", frames);
}
