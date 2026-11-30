#pragma once
/// The program as front ends and modules see it. What it returns lasts as long as the run.
/// Experimental, and not complete: what a front end needs beyond this it still has from the
/// program's own classes.
#include "core/rng.h"
#include "ext/event_bus.h"
#include "ext/registry.h"
#include "vfs/vfs.h"

namespace starspeed::games::hooks {

class host_view {
public:
    virtual ~host_view() = default;

    /// The game's files, with the mods' over them.
    virtual const vfs::vfs& files() const = 0;
    /// The game's one stream of random numbers (every copy shares it).
    virtual core::shared_rng random() const = 0;
    /// The behaviours modules provide and wrap.
    virtual ext::registry& hooks() = 0;
    virtual ext::event_bus& events() = 0;
};

} // namespace starspeed::games::hooks
