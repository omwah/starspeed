#pragma once
// How a run of one of the original games goes (run_policy.h): the release is found by its files
// (dos16/import/detect.h), which also opens the game's host (`game_host::open`, defined with it);
// its saved games and window are the program's own; its models may be drawn by the GPU on request;
// and each frame of its cockpit is held for the same number of refreshes of a 60 Hz display.

#include "games/common/host/run_policy.h"

#include <memory>

namespace starspeed::games::host {

/// The policy of a run of one of the original games.
std::unique_ptr<run_policy> make_original_run_policy();

} // namespace starspeed::games::host
