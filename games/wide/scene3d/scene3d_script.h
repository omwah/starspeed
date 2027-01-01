#pragma once
// What tells a 3D scene's story: a script's function that the screen runs a tick at a time (a Lua
// thread of the mod that registered the scene, games/wide/script/lua_scene3d.h). The screen owns
// the picture, the skip key and the clock; the script says what happens and waits.

#include "games/wide/scene3d/scene3d_director.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::scene3d {

/// How a scene is played, as its script registered it.
struct scene_options {
    /// What skips it: Escape (or the pad's Back), any key, button or click, or nothing.
    enum class skip_by { escape, any, none };
    skip_by skip = skip_by::escape;
    /// The tune at its start: `keep` what plays, `silence`, or a cue started at its start.
    std::string music = "keep";
    /// The tune at its end: kept, or stopped.
    bool music_stops_after = false;
    std::int64_t seed = 1; ///< its own random numbers' (`s.random`)
    /// Its set file's name in `scenes/3d/` (none: it has none, and declares its bodies itself).
    std::optional<std::string> set;
    /// The arguments the walk plays it with, each a table as JSON (none given: one empty table).
    std::vector<std::string> walk_args;
};

class scene_script {
public:
    virtual ~scene_script() = default;
    /// The scene's name (the screen is `scene3d.<name>`).
    virtual const std::string& name() const = 0;
    virtual const scene_options& options() const = 0;
    /// The system the scene was played for (its arguments' `system`, a place in the cluster being
    /// played, from 0), which a set `at` `"trigger"` is in (none: not given), or an error with
    /// words where it is given and is not a whole number.
    virtual core::result<std::optional<std::int64_t>> trigger_system() const {
        return std::optional<std::int64_t>{};
    }

    enum class state { waiting, finished, failed };
    /// Runs the story at the director's tick, from where it waits (from its start, the first
    /// time), until it waits again or ends. What it does takes effect at this tick.
    virtual state resume(director& d) = 0;
    /// Tells the script's handler (`s.on_mark`) of the marks the bodies' clips have come to in this
    /// tick, before the story goes on. False where it failed (`error` says why): the scene ends.
    virtual bool marked(director& d) {
        (void)d;
        return true;
    }
    /// The player skipped the scene: the story is dropped and the script's `on_skip` runs, once.
    virtual void skipped(director& d) = 0;
    /// The story ended by itself (or by `s.done`): the script's `on_end` runs, once.
    virtual void ended(director& d) = 0;
    /// The story is dropped with nothing run (an error ended it, or the screen goes with a game a
    /// load or a new game leaves).
    virtual void drop() = 0;
    /// Why the story last failed, or why its `on_skip` or `on_end` did (empty: it has not).
    virtual std::string error() const { return {}; }
};

} // namespace starspeed::games::scene3d
