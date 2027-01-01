#pragma once
// What tells a room's story: a script's functions that the room's screen runs a tick at a time (Lua
// threads of the mod that registered the room, games/wide/script/lua_room.h). The room's own
// function runs as the room is entered; an object's `on_click` as the player clicks it (or chooses
// it with the keys). Each runs as a thread that may wait; only one that blocks runs at a time, and
// while it runs the player's pointer and keys do nothing but leave. Threads started with
// `r.thread` run beside them and block nothing. The screen owns the picture, the keys and the
// clock; the script says what happens.

#include "games/wide/room/room_director.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::room {

/// A talk a room shows (`r.talk`): the conversation of a species (at the cluster the ship is in),
/// or the one that belongs to a name, its words said by an object of the room.
struct room_talk {
    std::string by; ///< the id of the object that speaks (empty: each `r.talk` of it says which)
    int species = 0;
    std::string talk{}; ///< the name the conversation belongs to (empty: it is the species')
    friend bool operator==(const room_talk&, const room_talk&) = default;
};

/// The program's own actions a room's script may ask of whether they are down (`r.down`), beside
/// those it registered.
inline constexpr std::array<std::string_view, 7> keys_told{
    "ui.left", "ui.right", "ui.up", "ui.down", "room.act", "room.next", "room.previous"};

/// How a room is played, as its script registered it.
struct room_options {
    /// The talks it shows, by name (`talks`).
    std::map<std::string, room_talk, std::less<>> talks;
    /// Its set file's name in `rooms/` (none: it has none, and makes its objects itself).
    std::optional<std::string> set;
    /// The tune as it is entered: `keep` what plays, `silence`, or a cue.
    std::string music = "keep";
    /// The tune as it is left: kept, or stopped.
    bool music_stops_after = false;
    std::int64_t seed = 1; ///< its own random numbers' (`r.random`), with the set's
    /// `seed` is `"game"`: two numbers of the game's are drawn as it is entered, for its seed, so
    /// that it plays other numbers in another game.
    bool seed_of_game = false;
    /// Whether the leave key (Escape, a pad's East) leaves it; otherwise only `r.leave` does.
    bool leave_by_key = true;
    /// Whether it gives a `skip`: the leave key, the act key and a click then call that
    /// (`room_script::skip`), and do nothing else.
    bool skips = false;
    /// For a room that skips: a small line at the foot of its picture, `%s` in it being the name
    /// of the leave key, or of the pad's control where a pad was used last (empty: none).
    std::string skip_hint;
    /// The same line for a room that does not skip and that the leave key leaves (empty: none).
    std::string leave_hint;
};

class room_script {
public:
    virtual ~room_script() = default;
    /// The room's name (the screen is `room.<name>`).
    virtual const std::string& name() const = 0;
    virtual const room_options& options() const = 0;

    enum class state { running, failed };
    /// Runs the room's function from its start, at the director's first tick (a thread that
    /// blocks), until it waits or returns.
    virtual state begin(director& d) = 0;
    /// Runs on each thread whose wait is over at the director's tick, in the order they were
    /// started, each until it waits again or returns.
    virtual state run(director& d) = 0;
    /// The player clicked (or chose) the object at `index`: its `on_click` starts as the thread
    /// that blocks and runs until it waits or returns. `taken` says whether it had one.
    virtual state click(director& d, int index, bool& taken) = 0;
    /// The actions (of the player's keys) the script listens for, in the order it asked for them.
    virtual std::vector<std::string> keys() const { return {}; }
    /// The key of the action `name` was pressed while the room takes the player's clicks: the
    /// function the script gave for it starts as the thread that blocks, as an `on_click` does.
    virtual state key(director& d, std::string_view name) {
        static_cast<void>(d), static_cast<void>(name);
        return state::running;
    }
    /// The names the objects' frames fired: each object's `on_frame` is called with the name, as a
    /// plain call that cannot wait.
    virtual state frame_events(director& d,
                               const std::vector<std::pair<int, std::string>>& events) = 0;
    /// The trade page a script asked for, with the object `index` as its trader (-1: none), has
    /// opened over the room (`what` "open", `deals` 0) or closed (`what` "close", `deals` the deals
    /// made on it): the object's `on_trade` is called, as a plain call that cannot wait.
    virtual state traded(director& d, int index, std::string_view what, int deals) = 0;
    /// The player asked to skip what the room plays: the script's `skip` is called, as a plain call
    /// that cannot wait, with every thread going on after it unless it leaves the room.
    virtual state skip(director& d) = 0;
    /// While what it answers lives, the script's functions that a talk shown in the room calls (its
    /// actions, its answers) may use the room's calls, as a plain call that cannot wait may. Null:
    /// they may not.
    virtual std::shared_ptr<void> lend(director& d) {
        static_cast<void>(d);
        return nullptr;
    }
    /// Whether a thread that blocks is running (waiting or not): the player's pointer and keys do
    /// nothing meanwhile but leave.
    virtual bool blocking() const = 0;
    /// The player leaves the room: every thread is dropped and the script's `on_leave` runs once.
    virtual void left(director& d) = 0;
    /// Every thread is dropped with nothing run.
    virtual void drop() = 0;
    /// Why the script last failed (empty: it has not).
    virtual std::string error() const { return {}; }
};

} // namespace starspeed::games::room
