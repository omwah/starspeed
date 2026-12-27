#pragma once
/// The particles of a room: dust in a beam of light, steam from a valve, drips. They are worked
/// out, not simulated, as a 3D scene's are (games/wide/present/particles.h): where one is follows
/// from the emitter, the tick and the particle's own number, so nothing of them is kept or saved, a
/// picture is the same however its tick is reached, and nothing of the room is read but its tick.
/// A room's emitters stand still, and are taken to have run always.
///
/// A room has air: a particle falls or rises, is slowed and wanders as its kind says
/// (`supply::particle_effect::fall`, `drag`, `sway`).

#include "games/common/supply/lighting.h"
#include "games/wide/room/room_set.h"
#include "render/frame.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace starspeed::games::room {

/// The emitters of a room that are drawn together, at one place among its objects.
struct emitter_group {
    std::optional<int> baseline; ///< their depth line (none: in front of everything)
    std::vector<emitter_record> emitters;
    /// The units their particles may reach, held to the room: the same at every tick.
    render::rect reach{};
};

/// How many particles a picture has, and at what size.
struct particle_amount {
    double density = 1; ///< times as many as the kinds say
    int most = 1000;    ///< at most so many of them
    int per_unit = 1;   ///< pixels to a unit
};

/// `emitters` by their depth lines, the farthest first and those in front of everything last. One
/// whose kind `effects` has not, or that gives none off steadily, is left out, and so is one none
/// of whose particles come into the room (`space`).
std::vector<emitter_group> groups_of(std::span<const emitter_record> emitters,
                                     const supply::particle_effects& effects,
                                     const core::layout_space& space);

/// `amount.density`, less where the groups would have more than `amount.most` particles or would
/// cover too much of the room: every emitter then gives as much less.
double density_held(std::span<const emitter_group> groups, const supply::particle_effects& effects,
                    const core::layout_space& space, const particle_amount& amount);

/// The particles of `group` at `tick`, as marks on a picture of its reach (its top left corner the
/// first pixel), `per_unit` pixels to a unit.
std::vector<render::gpu_particle> marks_of(const emitter_group& group,
                                           const supply::particle_effects& effects,
                                           std::int64_t tick, int ticks_per_second, double density,
                                           int per_unit);

/// Makes `layer` the picture of `marks`, for a renderer to put in (`renderer::place_layer`) at the
/// group's reach: a graphics card draws them itself, and the processor the same without one.
void put_marks(render::mesh_layer& layer, const render::rect& reach, int per_unit,
               std::vector<render::gpu_particle> marks);

} // namespace starspeed::games::room
