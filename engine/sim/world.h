#pragma once

#include "core/sim_clock.h"

#include <cstdint>
#include <entt/entt.hpp>

namespace starspeed::sim {

/// All mutable game state: the ECS registry plus the simulation time.
///
/// Entities (ships, planets, species, ...) are ids in `ecs`; their data lives
/// in components, and extensions may add their own component types freely.
class world {
public:
    explicit world(core::sim_clock clock = core::sim_clock{}) : clock_(clock) {}

    entt::registry ecs;

    const core::sim_clock& clock() const { return clock_; }
    /// Number of ticks simulated so far.
    std::uint64_t tick() const { return tick_; }

private:
    friend class simulation;
    core::sim_clock clock_;
    std::uint64_t tick_ = 0;
};

} // namespace starspeed::sim
