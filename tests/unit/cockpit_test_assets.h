#pragma once
// A cockpit made in code, for tests that need no game's files: the angle tables worked out in
// code, no models, pictures of the layout's size made of a pattern, and one enemy ship ahead.

#include "games/common/combat/combat.h"
#include "games/common/combat/world.h"
#include "games/common/present/original_presentation.h"
#include "games/common/screens/screens.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/ui/ui.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace starspeed::test {

/// A species with one ship, standing still ahead of the player, that does nothing.
class still_species final : public games::combat::dos_enemy_species {
public:
    int number() const override { return 2; }
    void spawn_encounter(games::combat::world& w, int, int) const override {
        const int n = w.allocate();
        auto& s = w.objects[static_cast<std::size_t>(n)];
        s.model = 0x100;
        s.set_state(0x205);
        s.hull = 0x100;
        s.radius = 0x100;
        s.y = 0x800;
    }
    void think(games::combat::world&, int, const games::combat::senses&) const override {}
};

/// A picture of `w` x `h` with every pixel by chance (from `seed`), about a third of them one of
/// the colours the cockpit swaps (its lights' and its bars').
inline std::shared_ptr<content::image> pattern(int w, int h, unsigned seed) {
    auto image = std::make_shared<content::image>();
    image->width = w, image->height = h;
    std::mt19937 chance(seed);
    const std::uint8_t lights[] = {73, 168, 174, 13, 10, 0x49, 0};
    image->pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (auto& p : image->pixels)
        p = chance() % 3 == 0 ? lights[chance() % 7] : static_cast<std::uint8_t>(chance() % 256);
    return image;
}

/// A font of the letters and digits, each a 3 x 5 block.
inline content::font block_font() {
    content::font f;
    f.first_char = 32;
    f.glyph_count = 96;
    f.height = 5;
    f.spacing = 1;
    f.fixed_width = 3;
    for (int c = 0; c < 96; ++c)
        f.glyphs.push_back(std::vector<std::uint8_t>(5, c == 0 ? 0 : 0xE0));
    return f;
}

/// The assets of a cockpit laid out as `layout` (with no cockpit picture: the plain view).
inline games::screens::combat_screen::assets
cockpit_assets(const games::screens::cockpit_layout& layout, bool with_cockpit = true) {
    games::screens::combat_screen::assets a;
    a.layout = layout;
    const auto tables = games::space3d::computed_trig_tables();
    a.player.trig = std::make_shared<games::space3d::trig>(tables.tables, tables.octants);
    // (Drawn with the original games' presentation: the models are the original's.)
    static const auto original = games::present::make_original_presentation();
    a.player.presentation = original.get();
    a.player.models = std::make_shared<formats::model_catalog>();
    a.enemy = std::make_shared<formats::model_catalog>();
    a.math = std::make_shared<games::flight::flight_math>(games::space3d::computed_sine_table());
    a.boxes = std::make_shared<games::combat::hit_boxes>(core::byte_view{}, 0, 0);
    a.species = std::make_shared<still_species>();
    a.approach = true;
    a.detail = std::make_shared<int>(3);
    for (int i = 0; i < 256; ++i)
        a.player.palette.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                                static_cast<std::uint8_t>(255 - i),
                                                                static_cast<std::uint8_t>(i / 2)};
    a.enemy_palette = a.player.palette;
    const int w = layout.space.width, h = layout.space.height;
    if (with_cockpit) {
        a.cockpit = pattern(w, h, 1);
        a.missile_panel = pattern(w, h, 2);
    }
    auto bracket = std::make_shared<content::image>();
    bracket->width = 17, bracket->height = 11;
    bracket->pixels.assign(17 * 11, 0x77);
    a.bracket = bracket;
    a.message_font = block_font();
    a.star_tables.colours = {15, 14, 13, 12, 11};
    for (auto& s : a.star_tables.speeds)
        s = 10;
    return a;
}

} // namespace starspeed::test
