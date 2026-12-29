#pragma once
/// How the program watches the calls it makes into scripts, beside what the runtime itself counts
/// (script/lua_runtime.h): the limit a tool sets itself, and the player's wish to close the game
/// while a script runs. The engine limits no call by itself: a game's script runs as long as it
/// runs, unless the game says otherwise (`script_instructions` in a pack's `game.toml`).

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace starspeed::core {

/// The instructions a tool with nobody at it (a check of a pack, a walk, a picture, a replay)
/// lets one call run unless it is told another number, so that a script that never ends is a fault
/// it reports: some seconds of a processor's time, far more than a call a player waits for takes.
inline constexpr std::uint64_t default_tool_script_limit = 1'000'000'000;

/// Sets the most instructions a call into a script may run in this process, whatever the game says
/// (0, as it starts: no limit). A runtime takes it as it is made.
void set_tool_script_limit(std::uint64_t instructions);
std::uint64_t tool_script_limit();
/// Whether a call was ended by that limit since the process began: what its script did from there
/// is not what the game does. (The runtime notes it.)
bool tool_script_limit_reached();
void note_tool_script_limit_reached();

/// The number of `--script-limit`, or of the variable STARSPEED_SCRIPT_LIMIT: a whole number from 0
/// (no limit); nothing where `text` is not one.
std::optional<std::uint64_t> script_limit_of(std::string_view text);
/// What a tool's run is limited to: `given` (its `--script-limit`), else the variable's number,
/// else `default_tool_script_limit`. (A variable that is not one is told of, and passed over.)
std::uint64_t tool_script_limit_for(const std::optional<std::uint64_t>& given);

/// While one lives, a call into a script that runs long is stopped once `asked` says so: the
/// player closed the window. `asked` is called on the thread that runs the script, from inside the
/// call, never sooner than a tenth of a second into it, and then some twenty times a second, with
/// how long the call has run. It must not call a script nor change the game. Once it has said yes,
/// no script is called again and no game is saved (`stopped`), until the `script_stop` is gone.
///
/// Used by the thread that runs the scripts alone. One at a time.
class script_stop {
public:
    using question = std::function<bool(std::chrono::nanoseconds ran)>;
    explicit script_stop(question asked);
    ~script_stop();
    script_stop(const script_stop&) = delete;
    script_stop& operator=(const script_stop&) = delete;

    /// Whether a call was stopped. What the tick it was in did since is not to be kept.
    static bool stopped();
    /// For the runtime: whether a call that began at `began` is to stop, asked where it is time to.
    static bool look(std::chrono::steady_clock::time_point began);
};

} // namespace starspeed::core
