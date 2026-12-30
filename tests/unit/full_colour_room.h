#pragma once
// A small room over a backdrop in full colour, for the tests of its drawing in software and by the
// GPU: an actor, a walk-behind over it, words and particles.

#include "content/content.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/ui/screen.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/room/room_set.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/sprite_json.h"
#include "input/input.h"
#include "render/renderer.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::test_rooms {

inline constexpr int room_w = 96, room_h = 64;
inline const core::layout_space room_space{room_w, room_h, core::layout_space::pixel_shape::square};

/// The backdrop's pixel at (x, y): a colour of its own nearly everywhere, half clear in the top
/// left corner, and clear in a strip at the foot.
inline std::array<std::uint8_t, 4> backdrop_at(int x, int y) {
    const int alpha = y >= room_h - 4 ? 0 : x < 16 && y < 16 ? 100 : 255;
    return {static_cast<std::uint8_t>(x * 2), static_cast<std::uint8_t>(y * 3 + 7),
            static_cast<std::uint8_t>((x * 5 + y * 11) & 0xFF), static_cast<std::uint8_t>(alpha)};
}

inline std::shared_ptr<content::image> full_backdrop() {
    auto out = std::make_shared<content::image>();
    out->width = room_w, out->height = room_h;
    out->format = content::pixel_format::rgba8;
    for (int y = 0; y < room_h; ++y)
        for (int x = 0; x < room_w; ++x) {
            const auto c = backdrop_at(x, y);
            out->pixels.insert(out->pixels.end(), c.begin(), c.end());
        }
    return out;
}

/// The game's palette of the tests: entry 5, under everything, and entry 7, the actor's.
inline content::palette room_palette() {
    content::palette pal{};
    pal.colors[5] = {30, 60, 90};
    pal.colors[7] = {10, 200, 10};
    return pal;
}

class idle_script final : public games::room::room_script {
public:
    const std::string& name() const override { return name_; }
    const games::room::room_options& options() const override { return options_; }
    state begin(games::room::director&) override { return state::running; }
    state run(games::room::director&) override { return state::running; }
    state click(games::room::director&, int, bool&) override { return state::running; }
    state frame_events(games::room::director&,
                       const std::vector<std::pair<int, std::string>>&) override {
        return state::running;
    }
    state traded(games::room::director&, int, std::string_view, int) override {
        return state::running;
    }
    state skip(games::room::director&) override { return state::running; }
    bool blocking() const override { return false; }
    void left(games::room::director&) override {}
    void drop() override {}

private:
    std::string name_ = "test";
    games::room::room_options options_;
};

/// A sprite of one frame, 20 by 20 in entry 7, its origin in its middle. Its own palette has
/// another colour there, which the room must not take where the game's is known.
inline std::shared_ptr<const games::animation::sprite_sheet> green_block() {
    auto read = games::supply::read_sprite(
        R"({"format": 1, "sheet": "a.png", "frames": [{"cut": [0, 0, 20, 20], "origin": [10, 10],
            "ticks": 1}], "tags": {"idle": {"from": 0, "to": 0}}})",
        "sprites/a.json",
        [](const std::string&) -> core::result<content::image> {
            content::image i;
            i.width = 20, i.height = 20;
            i.pixels.assign(400, 7);
            i.pal.emplace();
            i.pal->colors[7] = {200, 0, 200};
            return i;
        },
        {});
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return std::make_shared<const games::animation::sprite_sheet>(std::move(*read));
}

/// What tells the room whether a card draws its particles; its renderer is the test's own.
class card_told final : public games::present::presentation {
public:
    explicit card_told(int per_unit, bool card) : per_unit_(per_unit), card_(card) {}
    std::unique_ptr<render::renderer> make_renderer() override { return nullptr; }
    int pixels_per_unit(const core::layout_space&) const override { return per_unit_; }
    std::unique_ptr<games::present::model_painter>
    make_painter(const games::space3d::trig&) override {
        return nullptr;
    }
    bool draws_meshes() const override { return true; }
    bool meshes_on_gpu() const override { return card_; }

private:
    int per_unit_;
    bool card_;
};

/// The room: the block stands at (40, 30), of the baseline 40; a walk-behind of the baseline 50
/// covers its left half; and, where asked, particles over all of it.
struct full_colour_room {
    card_told presentation;
    std::unique_ptr<games::room::screen> screen;
    input::bindings keys;
    input::input_state in{keys};
    content::font font;
    games::ui::theme colours;

    explicit full_colour_room(int per_unit, bool card = false, bool particles = false,
                              bool palette_known = true,
                              std::shared_ptr<const content::image> backdrop = full_backdrop(),
                              const std::string& more_behinds = {},
                              std::bitset<256> stated = std::bitset<256>().set())
        : presentation(per_unit, card) {
        namespace rm = games::room;
        const auto set = rm::read_set(
            std::string(R"({"format": 5, "space": [96, 64], "shape": "square", "colour": 5,
                "objects": [{"id": "block", "sprite": "a", "at": [40, 30], "baseline": 40}],
                "walk_behinds": [{"poly": [[0, 0], [40, 0], [40, 64], [0, 64]], "baseline": 50})") +
                more_behinds + "]" +
                (particles ? R"(, "emitters": [{"id": "e", "effect": "steam", "at": [70, 40]}]})"
                           : "}"),
            "rooms/test.json");
        EXPECT_TRUE(set) << (set ? "" : set.error().message);
        rm::room_setup s;
        s.space = room_space;
        s.sprite = [sheet = green_block()](const std::string&)
            -> core::result<std::shared_ptr<const games::animation::sprite_sheet>> {
            return sheet;
        };
        rm::screen::assets a;
        a.room = std::make_unique<rm::director>(std::move(s));
        EXPECT_TRUE(a.room->take_set(*set));
        a.script = std::make_shared<idle_script>();
        a.colour = set->colour;
        a.backdrop = std::move(backdrop);
        if (palette_known)
            a.colours = room_palette(), a.stated = stated;
        a.emitters = set->emitters;
        games::supply::pack_lighting lighting;
        lighting.particles = 100;
        auto kinds = games::supply::read_particles_json(
            R"({"steam": {"shape": "puff", "colours": [[250, 250, 250]], "size": [6, 12],
                          "life": 2, "speed": [10, 20], "rate": 20}})",
            "content/particles.json");
        EXPECT_TRUE(kinds) << (kinds ? "" : kinds.error().message);
        lighting.effects = std::move(*kinds);
        a.lighting = std::make_shared<const games::supply::pack_lighting>(std::move(lighting));
        a.lights = std::make_shared<const settings::lights_choice>(settings::lights_choice::medium);
        a.presentation = &presentation;
        auto views = std::make_shared<games::screens::cinematic_layout>();
        views->views.emplace_back();
        a.views = std::move(views);
        a.camera_choice = std::make_shared<games::screens::cinematic_choice>();
        a.camera_choice->free_camera = true;
        screen = std::make_unique<rm::screen>(std::move(a));
    }

    void draw(render::renderer& r, int ticks = 0) {
        games::ui::screen_context ctx{r, in, font, colours};
        for (int t = 0; t < ticks; ++t)
            static_cast<void>(screen->update(ctx));
        r.begin_frame(room_space);
        screen->draw(ctx);
    }
};

/// The colour the room shows at the unit (x, y) with no particles.
inline std::array<std::uint8_t, 3> room_colour_at(int x, int y) {
    const auto pal = room_palette();
    const auto of = [](const content::rgb& c) { return std::array{c.r, c.g, c.b}; };
    const auto back = backdrop_at(x, y);
    // (Only the right half of the block is before the walk-behind, but where that is clear.)
    const bool block = x >= 30 && x < 50 && y >= 20 && y < 40;
    if (block && x >= 40)
        return of(pal.colors[7]);
    if (back[3] == 0)
        return of(pal.colors[5]);
    const auto under = of(pal.colors[5]);
    std::array<std::uint8_t, 3> out{};
    for (std::size_t c = 0; c < 3; ++c)
        out[c] =
            static_cast<std::uint8_t>((back[c] * back[3] + under[c] * (255 - back[3]) + 127) / 255);
    return out;
}

} // namespace starspeed::test_rooms
