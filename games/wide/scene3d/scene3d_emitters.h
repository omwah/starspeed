#pragma once
// The particles of a 3D scene (see the header of games/wide/present/particles.h): what its bodies'
// emitters (`content/model_looks.json`) and its script's bursts give off. For drawing alone: the
// scene is read and never told of them.

#include "games/wide/combat/wide_world.h"
#include "games/wide/present/particles.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace starspeed::games::scene3d {

class director;

class emitters {
public:
    /// The emitters of `scene`, which is to outlive this.
    explicit emitters(const director& scene);

    /// Takes the emitters as the scene has them at `tick`, and the bursts `let_off` at it (told
    /// each tick, one after the other).
    void note(const director& scene, std::int64_t tick);

    /// The particles in flight at `now` (in ticks, which may be between two), seen from `eye`,
    /// `density` times as many as the effects give, and about `most` at the most.
    std::vector<present::view_particle> at(double now, const combat::wide::vec& eye, double density,
                                           int most = present::most_worked_out) const;

    /// The runs of emitters kept.
    std::size_t kept() const { return sources_.kept(); }

private:
    present::particle_sources sources_;
    /// Where each body was at the tick before, by its slot, how far it had come in that tick (fine
    /// units), and whether it was put there and not moved.
    struct body_was {
        std::uint64_t serial = 0;
        combat::wide::vec at{};
        std::array<double, 3> step{};
        bool put = false;
    };
    std::map<int, body_was> were_;
};

} // namespace starspeed::games::scene3d
