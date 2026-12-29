#pragma once
/// The particles of a scene. They are worked out, not simulated: where one is follows from when and
/// where it left, how fast, and its age, and the scatter from the emitter's own number and the
/// particle's. So a picture is the same however its moment is reached, between two ticks too, and
/// nothing of a game or of its random numbers is read but the places of the emitters.
///
/// Space has no air: a particle flies straight at the speed it left with, which is its emitter's
/// own and what the effect gives it.

#include "games/common/present/presentation.h"
#include "games/common/supply/lighting.h"

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::present {

/// The most particles the processor draws in a picture.
inline constexpr int software_particles = 300;
/// The most particles worked out for a picture, unless fewer are asked for: past it each emitter
/// and burst gives fewer. (Many of them may turn out to be beside the picture.)
inline constexpr int most_worked_out = 8000;

/// The number a name's scatter is made from.
std::uint32_t scatter_number(std::string_view name);
/// A number from 0 up to 1 that looks scattered and is the same every time: the `use`th of
/// particle `k` of the emitter `number`.
double scattered(std::uint32_t number, std::int64_t k, std::uint32_t use);
/// How strongly a particle of the kind `e` is drawn when `through` of its life (0 to 1) is over, 0
/// to 1: it comes up over the first part of its life and thins out over the last, as `e.fade` says.
double strength_at(const supply::particle_effect& e, double through);
/// Its colour then, opaque where it covers all that is behind it.
std::array<std::uint8_t, 4> colour_at(const supply::particle_effect& e, double through);

/// `view`'s particles as marks on the pixels of `target`, farthest first, at most `most` of them
/// and no more than so much of the picture covered: the steady ones go first, then those of the
/// bursts, and what is about to go fades. A particle smaller than a pixel is fainter in place of
/// smaller, and one right at the eye is left out.
std::vector<render::gpu_particle> particle_marks(const view3d& view, const paint_target& target,
                                                 int most);

/// The edges of an emitter's nozzle from its middle, to the side and up, in the model's axes and
/// units (nothing where it has none): square to the way it faces.
std::array<std::array<double, 3>, 2> nozzle_edges(const supply::model_emitter& emitter);

/// Where the emitters of a scene were over the last seconds, and the bursts let off.
class particle_sources {
public:
    using vec = std::array<double, 3>; ///< in the world's units and axes

    /// Where an emitter is at a tick, which way it faces (of any length) and how strongly it runs,
    /// in per cent.
    struct moment {
        vec at{}, facing{};
        float level = 0;
        /// The nozzle its particles leave from anywhere in: from `at` as far as these to both sides
        /// (nothing: all from `at`), in the world's axes; with corners, or round.
        vec across{}, up{};
        bool square = false;
    };

    /// `ticks_per_second` of the ticks below; `effects` are those the names stand for, and are to
    /// outlive this.
    particle_sources(const supply::particle_effects& effects, int ticks_per_second)
        : effects_(&effects), ticks_(ticks_per_second) {}

    /// The emitter `name` (its own in the scene) of the kind `effect`, as it is at `tick`: told
    /// each tick, one after the other. One that has `jumped` (its body was put somewhere else at
    /// once), or was not told of for long, begins anew, and what it gave off before flies on: as if
    /// it had been running all along where it is now, or, near where it was last told of, as if
    /// since then alone. One not told of for a while that is still near (its body was hidden) goes
    /// on, having given nothing off meanwhile. `body` is a number for the body it is on, for `at`
    /// to leave out (-1: none).
    void note(std::string_view name, const std::string& effect, std::int64_t tick,
              const moment& now, bool jumped = false, int body = -1);
    /// The same for an emitter whose body has only now come to be: it gave nothing off before
    /// `tick`, and what another of the name gave off before flies on.
    void begin(std::string_view name, const std::string& effect, std::int64_t tick,
               const moment& now, int body = -1);
    /// A burst of the kind `effect` at `tick`, from `from` and with the velocity `going` (units a
    /// second), `from.level` per cent of what the effect gives.
    void burst(const std::string& effect, std::int64_t tick, const moment& from, const vec& going);
    /// Lets go of what has been over for longer than the longest particle lasts.
    void forget_before(std::int64_t tick);

    /// The particles in flight at the moment `now` (in ticks, which may be between two), as seen
    /// from `eye`: `density` times as many as the effects say (at most 4), and about `most` of
    /// them at the most. What the emitters on the body `without` gave off is left out (-1: none
    /// is), as of a body looked out of.
    std::vector<view_particle> at(double now, const vec& eye, double density,
                                  int most = most_worked_out, int without = -1) const;

    /// The runs of emitters kept (each from where one began anew).
    std::size_t kept() const { return tracks_.size(); }

    bool empty() const { return tracks_.empty() && bursts_.empty(); }

private:
    struct track {
        std::uint32_t number = 0; ///< from the emitter's name: what its scatter is made from
        const supply::particle_effect* effect = nullptr;
        std::int64_t first = 0; ///< the tick of the first moment
        /// It gives nothing off before this tick: another run of the emitter did.
        std::int64_t since = 0;
        float strongest = 0; ///< the highest level it has had
        int body = -1;       ///< the body it is on, as it was told
        std::deque<moment> moments;
        std::int64_t last() const { return first + static_cast<std::int64_t>(moments.size()) - 1; }
    };
    struct burst_let_off {
        std::uint32_t number = 0;
        const supply::particle_effect* effect = nullptr;
        std::int64_t tick = 0;
        moment from;
        vec going{};
    };
    void begin_track(std::uint32_t number, const supply::particle_effect& effect, std::int64_t tick,
                     const moment& now, std::int64_t since, int body);
    void steady_at(const track& t, double now, const vec& eye, double density,
                   std::vector<view_particle>& out) const;

    const supply::particle_effects* effects_;
    int ticks_;
    std::vector<track> tracks_;
    std::vector<burst_let_off> bursts_;
    std::uint32_t bursts_made_ = 0;
};

} // namespace starspeed::games::present
