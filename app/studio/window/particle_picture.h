#pragma once
// A kind of particles on its own, moving as the game draws it: for the small pictures and the
// previews of the window, and for `resource.preview`.

#include "content/content.h"
#include "games/common/supply/lighting.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::studio {

/// What one kind looks like as it is given off from one place, fitted to a picture: how large the
/// particles are among themselves is as in the game, how large they are on the screen is not.
class particle_show {
public:
    explicit particle_show(const games::supply::particle_effect& kind);

    /// The picture at `tick` (70 a second; before 0: a moment that shows it), `width` x `height`
    /// pixels, on a dark ground.
    content::image picture(std::int64_t tick, int width, int height) const;

private:
    /// A particle, in units of the show's own.
    struct speck {
        std::array<double, 2> head{}, tail{};
        double radius = 0;
        std::array<std::uint8_t, 4> rgba{};
    };
    std::vector<speck> at(std::int64_t tick) const;

    games::supply::particle_effects kinds_; ///< the one, so scaled that it is some units wide
    double lasts_ = 1;                      ///< ticks one lives
    std::int64_t still_ = 0;                ///< a moment with many of them in sight
    std::array<double, 4> seen_{};          ///< left, top, right and bottom of all it ever reaches
};

} // namespace starspeed::studio
