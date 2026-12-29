#pragma once

#include "engine/render/renderer.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/flight/attitude.h"
#include "games/common/space3d/view.h"
#include "games/wide/screens/blow_art.h"

#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

class hull_cover;
namespace effect {
struct brush;
}

/// What the screen of a wide fight shows where a body was destroyed, when the pack's effects give
/// a burst for a body of its size (`combat::burst_look`): a short flash, a thin shell of gas, the
/// pieces of the hull and the glowing ones flying off, sparks, and small flashes among them. The
/// screen then leaves the models of the blast undrawn.
///
/// Only drawn, never part of the fight: it reads where the blast is, how it moves and how large
/// its body was, and nothing here is read by the simulation. Whole numbers only, and nothing
/// random: where each piece goes comes from a count of the bursts shown, so the fight's random
/// numbers are not drawn on. Every piece keeps the velocity it left with (the blast's own and its
/// own away from the middle): nothing slows down.
class burst_effects {
public:
    /// A blast of the fight as the screen reads it in a frame.
    struct blast {
        int index = 0;                          ///< its place in the fight's table
        int timer = 0;                          ///< what is left of it (it counts down)
        std::array<std::int32_t, 3> at{};       ///< where it is (fine units)
        std::array<std::int32_t, 3> velocity{}; ///< fine units a frame
        int radius = 0;                         ///< of the body destroyed (units)
    };
    /// One burst on its way.
    struct item {
        std::size_t look = 0;                ///< which of the effects' `destroyed`
        std::array<std::int64_t, 3> where{}; ///< its middle now (fine units)
        std::array<std::int32_t, 3> velocity{};
        int radius = 0;
        int age = 0;
        unsigned seed = 0;
    };

    void set_effects(std::shared_ptr<const combat::fight_effects> effects) {
        effects_ = std::move(effects);
    }
    /// The sprites the bursts' strips are cut from (null: the pieces are drawn as dots).
    void set_art(std::shared_ptr<const blow_art> art) { art_ = std::move(art); }
    /// Whether a destroyed body of `radius` shows a burst (and so not the blast's models).
    bool covers(int radius) const {
        return effects_ && effects_->given && effects_->burst_for(radius) != nullptr;
    }
    /// Forgets everything shown (a new fight).
    void clear();

    /// One frame further on: the bursts move and age, the ones that are over are dropped, and a
    /// blast of `blasts` (all the fight has now) that was not there the frame before begins one.
    void step(const std::vector<blast>& blasts);
    const std::vector<item>& items() const { return items_; }

    /// Draws the bursts as seen from `eye_at` (fine units) through `camera` in `window`, over
    /// what is already drawn. `square_pixels` as for `flight::project_point`. The bursts are laid
    /// out in the axes of the eye (right, ahead, up); `body_axes`, if given, is the rotation (as
    /// `combat::wide::mat`) that turns them into the world's, for a view from outside the body
    /// they are laid out about. With `in_particles` the picture has particles, and a look that
    /// names some (`burst_look::particles`) has them in place of its dots and lines: its flashes
    /// and the pictures of its pieces are drawn alone. What the view's `hulls` hide of any of it
    /// is left out (null: all of it is drawn over them).
    void draw(render::renderer& r, const std::array<std::int32_t, 3>& eye_at,
              const flight::matrix& camera, const space3d::view_window& window,
              bool square_pixels = false, const std::array<std::int32_t, 9>* body_axes = nullptr,
              bool in_particles = false, hull_cover* hulls = nullptr) const;

private:
    void paint(effect::brush& draw, const std::array<std::int32_t, 3>& eye_at,
               const flight::matrix& camera, const space3d::view_window& window, bool square_pixels,
               const std::array<std::int32_t, 9>* body_axes, bool in_particles) const;

    std::shared_ptr<const combat::fight_effects> effects_;
    std::shared_ptr<const blow_art> art_;
    std::vector<item> items_;
    /// The blasts of the frame before: each one's place in the table and what was left of it.
    std::vector<std::pair<int, int>> known_;
    unsigned made_ = 0;
};

} // namespace starspeed::games::screens
