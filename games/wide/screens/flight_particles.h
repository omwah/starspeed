#pragma once
// The particles of a flight in the wide world (see games/wide/present/particles.h, which works them
// out): what the emitters of the ships' and craft's models give off (`content/model_looks.json`),
// and the bursts of the blows and blasts (`rules/fight_effects.json`). It reads the fight at each
// of its frames and changes nothing of it, and nothing of a fight reads it.

#include "core/sim_clock.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/combat/hit_boxes.h"
#include "games/common/supply/lighting.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/present/particles.h"
#include "games/wide/screens/burst_effects.h"
#include "games/wide/screens/render_clock.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// How strongly the drive of the body `index` burns, 0 to 100: the share of its top speed it asks
/// its engines for, and nothing while they are not worked.
int drive_level(const combat::wide::wide_world& world, int index);

/// The hull damage of the body `index` in per cent, 0 to 100 (not the player's ship's, whose hull
/// is the cockpit's to know).
int hull_damage(const combat::wide::wide_world& world, int index);

/// How strongly an emitter that begins at `from` per cent of damage runs at `damage`, 0 to 100: a
/// quarter as it begins, and more the worse the hull is.
int leak_level(int from, int damage);

/// The way out of the hull at `at`, a point on the box `box` of a body (both in the body's own
/// axes, `at` in fine units): straight out of the side it is on, or away from the body's middle
/// where the box is not known.
std::array<double, 3> way_out(const std::array<std::int32_t, 3>& at,
                              const std::optional<combat::hit_box>& box);

class flight_particles {
public:
    /// The frames of the fight in a second, as they come: the game runs 70 ticks in one.
    static constexpr int frames_a_second = static_cast<int>(core::sim_clock::default_rate_hz) *
                                           render_clock::fight_frames / render_clock::fight_ticks;
    static_assert(frames_a_second == 15);

    /// Gives off the kinds of particles of `lighting` (null: none).
    void set_lighting(std::shared_ptr<const supply::pack_lighting> lighting);
    /// Whether there are kinds of particles to give off.
    bool has_kinds() const { return sources_.has_value(); }
    /// Forgets all that was given off.
    void clear();

    /// The emitters of a model, by its number (null: none).
    using emitters_of = std::function<const std::vector<supply::model_emitter>*(std::uint16_t)>;
    /// Where the parts of the model of a body are (null: where its file leaves them).
    using parts_of = std::function<std::unique_ptr<present::carried_parts>(int body)>;
    /// Takes the emitters as the fight has them at its frame `frame`: told at each frame, one after
    /// the other. `ship_damage` is the hull damage of the player's ship, in per cent. An emitter
    /// fixed to a part goes where `parts` has it (empty: nowhere).
    void note(const combat::wide::wide_world& world, std::int64_t frame, int ship_damage,
              const emitters_of& of, const parts_of& parts = {});
    /// The bursts `kinds` of the blow `blow`, at the frame `frame`. `box` is the box it struck.
    void blow(const std::vector<std::string>& kinds, const combat::strike& blow,
              const combat::wide::wide_world& world, const std::optional<combat::hit_box>& box,
              std::int64_t frame);
    /// The bursts of the look `look` for a body destroyed at the frame `frame`, at `at` (fine
    /// units) with the velocity `going` (fine units a frame).
    void blast(const combat::burst_look& look, const std::array<std::int64_t, 3>& at,
               const std::array<std::int32_t, 3>& going, std::int64_t frame);
    /// The bursts of those of `shown` that have just begun.
    void blasts(const combat::fight_effects& effects, const burst_effects& shown,
                std::int64_t frame);

    /// The particles in flight at `now` (in frames, which may be between two), as seen from `eye`
    /// (see `present::particle_sources::at`). `inside` is the body looked out of: the picture has
    /// none of its hull, and nothing of what its emitters give off (-1: none).
    std::vector<present::view_particle> at(double now, const combat::wide::vec& eye, double density,
                                           int most, int inside = -1) const;

private:
    std::shared_ptr<const supply::pack_lighting> lighting_;
    std::optional<present::particle_sources> sources_;
    /// What was in each place of the fight's table at the frame before.
    struct body_was {
        std::uint32_t set_downs = 0;
        std::uint16_t model = 0;
        std::uint8_t category = 0;
    };
    std::map<int, body_was> were_;
    bool told_ = false; ///< it has been told of a frame
};

} // namespace starspeed::games::screens
