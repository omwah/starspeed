#pragma once

#include "content/content.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/ui/screen.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace starspeed::games::screens {

/// The ship's engine room as the original shows it: a circuit board with every fitted item laid out
/// on it, the items that work moving, the spare parts in the hold down the right-hand side.
class engine_room {
public:
    struct cut {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    struct assets {
        std::shared_ptr<const content::image> backdrop, sheet_a, sheet_b;
        content::palette palette;
        std::vector<cut> rects_a, rects_b; ///< where each picture is cut from its sheet
        std::vector<std::uint8_t> frames;  ///< the lists of frames the pieces animate through
        std::vector<std::uint8_t> cells;   ///< which place each cell of the spares' rows is drawn at
        std::vector<std::uint8_t> places;  ///< the places (corners, and the picture of each)
    };
    static constexpr int spare_columns = 11, spare_rows = 3, animation_count = 18;

    /// What moves from one frame to the next: where each list of frames has got to, the lights down the
    /// middle of the board, and which row of each spare column is shown.
    struct animation {
        std::array<int, animation_count> position{};
        int lights = 0;
        std::array<int, spare_columns> row{};
        std::array<int, 8> flash{}; ///< the eight places that can be lit up (0: plain)
        void advance(const assets& a);
    };

    explicit engine_room(assets a);
    const assets& data() const { return assets_; }
    const content::palette& palette() const { return assets_.palette; }
    animation start() const;

    /// Draws the room for the ship (and steps the animation on, as the original does after each drawing).
    void draw(render::renderer& r, const combat::ship_systems& ship, animation& a) const;

private:
    assets assets_;
    std::vector<content::image> a_, b_;
    std::vector<std::uint16_t> initial_;
    int word(const std::vector<std::uint8_t>& v, std::size_t at) const;
    void sprite_a(render::renderer& r, int index, int x, int y) const;
    void sprite_b(render::renderer& r, int index, int x, int y) const;
};

/// The engine room as a screen: shown until back (or the pointer's second button) is pressed.
class engine_room_screen final : public ui::screen {
public:
    engine_room_screen(std::shared_ptr<const engine_room> room, combat::ship_systems& ship);
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

private:
    std::shared_ptr<const engine_room> room_;
    combat::ship_systems* ship_;
    engine_room::animation animation_;
};

} // namespace starspeed::games::screens
