#pragma once
/// The runtime of mods written in Lua: one sandboxed state for each mod, its limits and its errors.
/// It knows nothing of games; whoever loads the mods puts the game's functions into their
/// `starspeed` tables.
///
/// What a mod is given: `base` (without `dofile` and `loadfile`; `collectgarbage` only counts;
/// `load` takes text), `table`, `string` (without `dump`), `math` (without `random` and
/// `randomseed`) and `utf8`; `require` for the files of its own directory; `print`, to the log.
/// What it sees is the same from run to run: `tostring` of a table or a function numbers it, `%p`
/// is refused, finalizers are refused, and random numbers come from the game's stream. Two things
/// are not: the order `pairs` visits keys that are tables or functions, and when a table with weak
/// keys or values loses entries.
///
/// A mod has 64 MiB. A call into it (and a resume of a thread of its own) runs as long as it runs,
/// unless the game sets its scripts a limit, or the tool that runs them does (`sandbox_limits`).
/// Both count instructions, not time, so that a call ends at the same place on every machine. The
/// loops of `table.insert`, `remove`, `concat`, `sort` and `move`, what `string.rep` builds, what
/// is logged and each file required are charged as instructions (those `table` functions take no
/// table with `__len`). Other time spent inside Lua's own functions, such as matching a pattern or
/// joining long strings, is not counted. A call that runs long can be stopped from outside, as the
/// player closes the game (`core::script_stop`): then no mod is called again.
///
/// Nothing of a state is guarded outside `call`: whoever reads a value a mod gave, outside a call,
/// reads it raw
/// (`lua_rawget` and the like), so that no code of the mod's runs there.
#include "core/error.h"
#include "core/rng.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct lua_State;
struct lua_Debug;

namespace starspeed::script {

struct sandbox_limits {
    std::size_t memory_bytes = 64u * 1024u * 1024u; ///< for each mod's state
    /// For each call from the program into a mod, as the game says (0: no limit).
    std::uint64_t instructions_per_call = 0;
    /// The same, as the tool that runs the scripts says (0: no limit): `core::tool_script_limit`.
    std::uint64_t instructions_for_tool = 0;
    int hook_step = 1000; ///< how often the count is looked at
};

enum class script_error_kind {
    syntax,            ///< the chunk does not compile
    runtime,           ///< `error()`, or an operation that failed
    instruction_limit, ///< a call ran past the game's limit, or the tool's
    stopped,           ///< the program is closing, and stopped the call or did not make it
    memory_limit,      ///< the state wanted more memory than it may have
    host               ///< a function of the program's refused what it was given
};

struct script_error {
    std::string mod;
    script_error_kind kind = script_error_kind::runtime;
    std::string message;   ///< Lua's message, with the file and line where it knows them
    std::string traceback; ///< the calls that led there
};

/// A function of the program's that a mod can call: it takes its arguments from the state's stack
/// and says how many results it left. A C++ exception it throws reaches the mod as a Lua error.
/// (Called in a thread of the mod's, it is given the thread: it takes its arguments from the
/// `lua_State` it is given, never from `lua_mod::state`.)
using host_function = std::function<int(lua_State*)>;

/// The number of a thread of a mod's (see `lua_mod::start_thread`): never 0, never given twice in a
/// run, whichever mod the thread is of.
using thread_id = std::uint64_t;

/// Where a thread is.
enum class thread_status {
    none,      ///< no such thread: never made, killed, or dropped
    suspended, ///< made and not yet run, or waiting (it yielded)
    running,   ///< being resumed now
    finished,  ///< its function returned
    failed     ///< an error ended it
};

/// How a thread ended, as `lua_runtime::on_thread_end` is told.
enum class thread_end {
    finished, ///< its function returned
    failed,   ///< an error ended it, or its mod was switched off
    killed,   ///< the program killed it (`lua_mod::kill_thread`)
    dropped   ///< every thread was dropped (`lua_runtime::drop_all_threads`), or its mod's state
};

/// What a resume came to: the thread yielded (`finished` false) or returned; either way `values`
/// values are left on the top of the mod's main stack (`lua_mod::state`).
struct thread_resumed {
    bool finished = false;
    int values = 0;
};

/// What the runtime needs from outside.
struct runtime_services {
    core::shared_rng stream; ///< the game's one stream, for `ss.random` and `ss.random15`
    /// Reads a file of a mod's directory.
    std::function<core::result<std::string>(std::string_view mod, std::string_view path)> read;
    /// Writes a line to the log, for a mod.
    std::function<void(std::string_view mod, std::string_view line)> log;
    /// Reads a script the program carries, by its path (`starspeed/<name>.lua`): what `require`
    /// of `starspeed.<name>` reads, in place of any file of the mod's (none: it carries none).
    std::function<core::result<std::string>(std::string_view path)> carried;
};

class lua_runtime;

/// One mod's state.
class lua_mod {
public:
    lua_mod(const lua_mod&) = delete;
    lua_mod& operator=(const lua_mod&) = delete;
    ~lua_mod();

    const std::string& id() const { return id_; }
    /// Whether the mod is still called.
    bool active() const { return active_; }
    /// Stops calling the mod, and says why in the log, once.
    void switch_off(const script_error& why);
    /// Whether its main chunk is running (when what it registers is taken, and nothing may be
    /// drawn).
    bool loading() const { return loading_; }
    std::size_t memory_used() const { return memory_used_; }
    lua_State* state() { return state_; }

    /// While one lives, the program is at work for a call of this mod's (answering its `base`): the
    /// memory the program takes in the state is not refused, as outside a call, since an error
    /// raised there would have the program's own work to unwind through. A call made into the mod
    /// meanwhile is limited as ever.
    class program_work {
    public:
        explicit program_work(lua_mod& mod) : mod_(mod), before_(mod.program_works_) {
            mod.program_works_ = true;
        }
        ~program_work() { mod_.program_works_ = before_; }
        program_work(const program_work&) = delete;
        program_work& operator=(const program_work&) = delete;

    private:
        lua_mod& mod_;
        bool before_;
    };

    /// While one lives, the calls and resumes made into the mod from outside count their
    /// instructions together in `spent`, against one call's limit
    /// (`sandbox_limits`, where there is one), rather than each from nothing: what is run of the
    /// mod's for one thing (a room's tick: its threads and its handlers) is bounded as one call is.
    class shared_count {
    public:
        shared_count(lua_mod& mod, std::uint64_t& spent)
            : mod_(mod), before_(std::exchange(mod.shared_, &spent)) {}
        ~shared_count() { mod_.shared_ = before_; }
        shared_count(const shared_count&) = delete;
        shared_count& operator=(const shared_count&) = delete;

    private:
        lua_mod& mod_;
        std::uint64_t* before_;
    };

    /// Puts a function into the mod's `starspeed` table, under a name that may have dots
    /// (`vars.add`).
    void define(std::string_view path, host_function fn);

    /// A function of the program's as a value of the mod's, kept in the state's registry under the
    /// number returned.
    int make_function(host_function fn);

    /// Pushes the mod's `starspeed` table, whatever the mod has since made of the name.
    void push_program_table();

    /// Calls the function below `arguments` values on the top of the stack, under the call's
    /// limits, and leaves `results` values (`LUA_MULTRET` for all). A call made while another into
    /// this mod runs counts with it. On an error the function and its arguments are gone and
    /// nothing is left.
    std::expected<void, script_error> call(int arguments, int results);

    // Threads: coroutines of the mod's that the program makes and resumes (a scene that waits).
    // A mod cannot make one itself (it has no `coroutine` library); it waits by calling a function
    // of the program's that yields (`yield`). A thread runs in the mod's sandbox as a call does:
    // each resume is one call under the call's limits (`sandbox_limits`; its instructions are
    // counted afresh at each resume made outside a call; the mod's memory, shared with its other
    // calls), and its functions find the mod as from a call. `pcall` and `xpcall` can be yielded
    // across. An error in a thread, or a limit it reaches, ends that thread alone, said in the log
    // with the mod's name; the mod stays on. A thread is never saved:
    // `lua_runtime::drop_all_threads` drops them all when a game is begun or loaded. A to-be-closed
    // variable of a thread that is killed, dropped or fails is not closed.

    /// Makes a thread of the function below `arguments` values on the top of the stack, which are
    /// taken; it runs from its first resume, with these arguments and then that resume's. An error
    /// when the mod is switched off or the value is not a function.
    std::expected<thread_id, script_error> start_thread(int arguments);

    /// Runs a suspended thread of the mod's until it yields or returns, with the `arguments` values
    /// on the top of the stack (taken) as what its yield returns (or, at the first resume, as more
    /// arguments). What it yielded or returned is then left on the stack (`thread_resumed`). An
    /// error ends the thread (`failed`) and leaves nothing; so does a resume of a thread that is
    /// not suspended (which changes nothing), of a mod switched off (which drops the thread), or
    /// from inside a thread of the same mod. Made inside a call of the mod's, it counts with that
    /// call.
    std::expected<thread_resumed, script_error> resume(thread_id thread, int arguments);

    /// Where one of the mod's threads is.
    thread_status thread_state(thread_id thread) const;
    /// How many of the mod's threads are suspended or running.
    std::size_t live_threads() const;

    /// Forgets a thread: one that has not ended ends (`killed`) and nothing of it is kept, so that
    /// the memory it held is freed (a full collection is run). One that is running ends as its
    /// resume returns, which returns as if it had finished, with no values.
    void kill_thread(thread_id thread);

    /// For a function of the program's to wait with: yields the `values` values on the top of `l`'s
    /// stack to the program, which `resume` leaves on the main stack; the values the next resume
    /// is given are the function's results. Raises an error with words where `l` cannot yield (the
    /// main state, or a call of Lua's own that cannot be yielded across). Returns what the function
    /// should return.
    static int yield(lua_State* l, int values);

private:
    friend class lua_runtime;
    struct internals; ///< the sandbox's functions

    lua_mod(lua_runtime& owner, std::string id);

    struct thread_record {
        lua_State* state = nullptr; ///< (null once it has ended)
        int ref = -2;               ///< where the registry keeps it (`LUA_NOREF`: nowhere)
        thread_status status = thread_status::suspended;
        bool started = false;
        std::optional<thread_end> end_asked; ///< killed or dropped while it ran
    };
    /// Lets go of a thread's state and tells of its end.
    void end_thread(thread_id id, thread_record& record, thread_status now, thread_end why);
    /// Ends every thread (`dropped`); one that is running ends as its resume returns.
    void drop_threads();
    /// Starts the count of a call made from outside.
    void begin_count();
    /// The kind and the words of the error of a call that was made to end.
    script_error_kind ending_kind() const;
    std::string ending_words() const;

    lua_runtime& owner_;
    std::string id_;
    lua_State* state_ = nullptr;
    std::deque<host_function> functions_; ///< (their places stay as more are added)
    std::size_t memory_used_ = 0;
    std::size_t memory_limit_ = 0;
    std::uint64_t instructions_ = 0;
    int depth_ = 0;
    bool active_ = true;
    bool loading_ = false;
    /// Why the call that runs is to end, whatever the mod catches (none: it is not).
    enum class ending : std::uint8_t { none, game_limit, tool_limit, stopped };
    ending ending_ = ending::none;
    std::uint64_t unlooked_ = 0; ///< the instructions run since `core::script_stop` was last asked
    std::optional<std::chrono::steady_clock::time_point> began_; ///< (kept once a call runs long)
    bool host_failed_ = false;
    bool program_works_ = false; ///< (see `program_work`)
    std::uint64_t* shared_ = nullptr; ///< (see `shared_count`)
    std::uint64_t values_numbered_ = 0;
    std::string traceback_;
    std::map<thread_id, thread_record> threads_;
    lua_State* running_ = nullptr; ///< the thread being resumed (null: none)
};

class lua_runtime {
public:
    explicit lua_runtime(runtime_services services, sandbox_limits limits = {});
    ~lua_runtime();
    lua_runtime(const lua_runtime&) = delete;
    lua_runtime& operator=(const lua_runtime&) = delete;

    /// Makes a state for a mod; the one it had, if any, is gone. Draws nothing.
    lua_mod& open(std::string id);
    /// Runs a file of the mod's directory as its main chunk.
    std::expected<void, script_error> run_main(lua_mod& mod, std::string_view path);
    /// Requires the module `name` as the mod's own main chunk would: one it has required already
    /// is not run again.
    std::expected<void, script_error> run_required(lua_mod& mod, std::string_view name);
    /// Runs `text`, a script that is no file of the mod's, in the mod's state as a call made once
    /// it has loaded; `named` is what its errors call it.
    std::expected<void, script_error> run_text(lua_mod& mod, std::string_view text,
                                               const std::string& named);
    /// A mod's state by its id (null: none).
    lua_mod* mod(std::string_view id);

    const runtime_services& services() const { return services_; }
    void log(std::string_view mod, std::string_view line) const;
    core::shared_rng& stream() { return services_.stream; }
    const sandbox_limits& limits() const { return limits_; }

    /// While one lives, `ss.random` and `ss.random15` raise an error with `why` in every mod,
    /// instead of drawing (a handler of what is told while a fight runs: the fight's stream is its
    /// ships' alone).
    class random_refusal {
    public:
        random_refusal(lua_runtime& runtime, const char* why)
            : runtime_(runtime), before_(runtime.random_refused_) {
            runtime.random_refused_ = why;
        }
        ~random_refusal() { runtime_.random_refused_ = before_; }
        random_refusal(const random_refusal&) = delete;
        random_refusal& operator=(const random_refusal&) = delete;

    private:
        lua_runtime& runtime_;
        const char* before_;
    };
    /// Why no random number may be drawn now (null: one may).
    const char* random_refused() const { return random_refused_; }
    /// How many random numbers the mods have drawn, all told.
    std::uint64_t random_drawn() const { return random_drawn_; }

    /// Ends every thread of every mod (`thread_end::dropped`): a game is begun or loaded, and no
    /// thread of the game left goes on in it.
    void drop_all_threads();
    /// What is told as a thread ends, however it ends (to stop what it started, such as sounds),
    /// once for each thread, after the thread is gone; in the order they were added. It must not
    /// resume, start or kill a thread.
    using thread_end_listener = std::function<void(const lua_mod&, thread_id, thread_end)>;
    void on_thread_end(thread_end_listener listener) {
        thread_end_listeners_.push_back(std::move(listener));
    }

private:
    friend class lua_mod;
    /// Compiles `text` and leaves its function on the mod's stack; on an error leaves nothing.
    static std::expected<void, script_error> compile(lua_mod& mod, std::string_view text,
                                                     const std::string& chunk);
    void tell_thread_end(const lua_mod& mod, thread_id thread, thread_end why) const {
        for (const auto& listener : thread_end_listeners_)
            listener(mod, thread, why);
    }

    std::vector<thread_end_listener> thread_end_listeners_;
    thread_id threads_made_ = 0;
    runtime_services services_;
    const char* random_refused_ = nullptr;
    std::uint64_t random_drawn_ = 0;
    sandbox_limits limits_;
    std::map<std::string, std::unique_ptr<lua_mod>, std::less<>> mods_;
};

} // namespace starspeed::script
