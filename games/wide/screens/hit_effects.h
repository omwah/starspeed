#pragma once

#include "engine/render/renderer.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/flight/attitude.h"
#include "games/common/space3d/view.h"
#include "games/wide/screens/blow_art.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace starspeed::games::screens {

class hull_cover;
namespace effect {
struct brush;
}

/// What the screen of a wide fight shows where a blow struck (`combat::strike`): a flash and
/// sparks at the place, in the palette entries the pack names, and marks on the cockpit's window
/// when the ship's own hull is struck. Only drawn, never part of the fight: nothing here is read
/// by the simulation. Whole numbers only, and nothing random (the sparks' ways come from a count
/// of the blows shown).
///
/// A pack may name a strip of sprites for a look (`hit_look::picture`), drawn over the flash and
/// sparks frame by frame (`draw_flash`), and sprites for the window's marks, drawn over the soot
/// and cracks (`draw_window`); a look without one is drawn as it always was.
class hit_effects {
public:
    /// One effect on its way: where it is in the world follows its victim (`follow`).
    struct item {
        int weapon = 0, result = 0;
        bool ours = false;
        int victim = 0;
        std::array<std::int32_t, 3> offset{}; ///< from the victim's place, in fine units
        std::array<std::int32_t, 3> where{};  ///< in the world, in fine units
        int age = 0;
        unsigned seed = 0;
    };
    /// A mark on the window: where (thousandths across and down), how big and how heavy.
    struct mark {
        int fx = 500, fy = 500, size = 3;
        int age = 0;
        unsigned seed = 0;
    };

    void set_effects(std::shared_ptr<const combat::fight_effects> effects) {
        effects_ = std::move(effects);
    }
    /// The sprites the effects' `picture`s are cut from (null: none are drawn).
    void set_art(std::shared_ptr<const blow_art> art) { art_ = std::move(art); }
    bool has_effects() const { return effects_ && effects_->given; }
    /// Forgets everything shown (a new fight, or the effects switched off).
    void clear();

    /// A blow that struck, as the world told it; `at` is where its victim now is (fine units).
    void add(const combat::strike& blow, const std::array<std::int32_t, 3>& victim_at);
    /// One frame further on: ages what is shown and drops what is over.
    void step();
    std::vector<item>& items() { return items_; }
    const std::vector<item>& items() const { return items_; }

    /// Marks the window for a blow that struck the ship's hull (see `viewport_look`): the number
    /// of marks, their places and the flash. Returns the damage that counted (0: none).
    int mark_window(const combat::strike& blow);
    const std::vector<mark>& marks() const { return marks_; }
    /// Frames of the window's flash left, and the length it began with.
    int flash_left() const { return flash_left_; }

    /// Draws the flashes and sparks as seen from `eye_at` (fine units) through `camera` in
    /// `window`, over what is already drawn. `square_pixels` as for `flight::project_point`. With
    /// `in_particles` the picture has particles, and a look that names some
    /// (`hit_look::particles`) has them in place of its sparks. What the view's `hulls` hide of a
    /// flash is left out (null: all of it is drawn over them).
    void draw_flash(render::renderer& r, const std::array<std::int32_t, 3>& eye_at,
                    const flight::matrix& camera, const space3d::view_window& window,
                    bool square_pixels = false, bool in_particles = false,
                    hull_cover* hulls = nullptr) const;
    /// Draws the window's flash and marks over `window`.
    void draw_window(render::renderer& r, const space3d::view_window& window) const;

private:
    void paint_flash(effect::brush& draw, const std::array<std::int32_t, 3>& eye_at,
                     const flight::matrix& camera, const space3d::view_window& window,
                     bool square_pixels, bool in_particles) const;

    std::shared_ptr<const combat::fight_effects> effects_;
    std::shared_ptr<const blow_art> art_;
    std::vector<item> items_;
    std::vector<mark> marks_;
    int flash_left_ = 0, flash_total_ = 0;
    unsigned made_ = 0;
};

} // namespace starspeed::games::screens
