#pragma once
// How a run of a game made of files (a pack) goes (run_policy.h): it runs on the module its
// manifest names, with the mods it bundles and its own script; it gives its data itself before
// the modules load and its display after; its saved games are kept apart, its window is titled
// with its name and sized as it says; and its frames are shown as they come.

#include "games/common/host/run_policy.h"
#include "games/common/pack/pack_manifest.h"

#include <memory>

namespace starspeed::games::host {

/// The policy of a run of the pack `manifest` says.
std::unique_ptr<run_policy> make_pack_run_policy(pack::pack_manifest manifest);

} // namespace starspeed::games::host
