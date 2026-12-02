#pragma once

#include "content/content.h"
#include "games/common/audio/cue_names.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/ui/screen.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// The ship's engine room as the original shows it: a circuit board with every fitted item laid out
/// on it, the items that work moving, the spare parts in the hold down the right-hand side.
class old_engine_room {
public:
    struct cut {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    struct assets {
        std::shared_ptr<const content::image> backdrop, sheet_a, sheet_b;
        content::palette palette;
        std::vector<cut> rects_a, rects_b; ///< where each picture is cut from its sheet
        std::vector<std::uint8_t> frames;  ///< the lists of frames the pieces animate through
        std::vector<std::uint8_t> cells;  ///< which place each cell of the spares' rows is drawn at
        std::vector<std::uint8_t> places; ///< the places (corners, and the picture of each)
        struct box {
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        };
        /// The boxes each group's fittings are picked at, in the order the original lists them,
        /// with the column of spares each takes from.
        struct pick {
            box area;
            int column = 0;
        };
        std::array<std::vector<pick>, 5> picks;
        std::vector<box> zones;             ///< the parts of the board that are named
        std::vector<std::string> zone_text; ///< and their names
        std::vector<std::string> words;     ///< what the spares are called, and how they are listed
        content::font font;                 ///< the words are set in this
    };
    static constexpr int spare_columns = 11, spare_rows = 3, animation_count = 18;

    /// What moves from one frame to the next: where each list of frames has got to, the lights down
    /// the middle of the board, and which row of each spare column is shown.
    struct animation {
        std::array<int, animation_count> position{};
        int lights = 0;
        std::array<int, spare_columns> row{};
        std::array<int, 8> flash{}; ///< the eight places that can be lit up (0: plain)
        void advance(const assets& a);
    };

    explicit old_engine_room(assets a);
    const assets& data() const { return assets_; }
    const content::palette& palette() const { return assets_.palette; }
    animation start() const;

    /// Turns each column of spares whose row shown has nothing in it to its next row that has. A
    /// click takes the row shown, so the screen turns the columns when it is made and before and
    /// after each click.
    void turn_spares(const combat::ship_systems& ship, animation& a) const;
    /// Draws the room for the ship (and steps the frames and lights on, as the original does after
    /// each drawing), with the pointer where it is (the part of the board it is on is named below,
    /// a spare part it is on is listed).
    void draw(render::renderer& r, const combat::ship_systems& ship, animation& a,
              int pointer_x = -1, int pointer_y = -1) const;

    /// What is under the pointer: a place a fitting goes (the group, the slot and the column of
    /// spares it takes from) or a column of spares.
    struct target {
        enum class kind { none, slot, spares } what = kind::none;
        int group = 0, slot = 0, column = 0;
    };
    target at(int x, int y) const;
    /// Where each fitting came from (the row of spares), so that taking it off puts it back.
    using sources = std::array<std::array<int, 13>, 5>;
    /// A click at a point: a place is filled from the spares (or emptied into them), or a column of
    /// spares is turned to its next row. Returns the sound to make (0: none).
    cues::name click(combat::ship_systems& ship, animation& a, sources& from, int x, int y) const;
    /// Which fitting is the one that is lit up (the original's eight lit places), as group and
    /// slot.
    static std::pair<int, int> flash_slot(int flash);

private:
    assets assets_;
    std::vector<content::image> a_, b_;
    std::vector<std::uint16_t> initial_;
    int word(const std::vector<std::uint8_t>& v, std::size_t at) const;
    void sprite_a(render::renderer& r, int index, int x, int y) const;
    void sprite_b(render::renderer& r, int index, int x, int y) const;
};

/// The engine room as a screen: shown until back (or the pointer's second button) is pressed.
class old_engine_room_screen final : public ui::screen {
public:
    std::string_view name() const override { return "old_engine_room"; }
    old_engine_room_screen(std::shared_ptr<const old_engine_room> room, combat::ship_systems& ship,
                           std::function<void()> on_leave = nullptr);
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

private:
    std::shared_ptr<const old_engine_room> room_;
    combat::ship_systems* ship_;
    std::function<void()> on_leave_;
    old_engine_room::animation animation_;
    old_engine_room::sources source_row_{}; ///< the row of spares each fitting came from
    int pointer_x_ = 300, pointer_y_ = 100;
    ui::screen_action leave();
};

} // namespace starspeed::games::screens
