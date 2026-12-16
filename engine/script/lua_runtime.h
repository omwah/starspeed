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
/// A mod has 64 MiB and each call into it ten million instructions, at least. The loops of
/// `table.insert`, `remove`, `concat`, `sort` and `move`, what `string.rep` builds, what is logged
/// and each file required are charged as instructions (those `table` functions take no table with
/// `__len`). Other time spent inside Lua's own functions, such as matching a pattern or joining
/// long strings, is not counted.
///
/// Nothing of a state is guarded outside `call`: whoever reads a value a mod gave, outside a call,
/// reads it raw
/// (`lua_rawget` and the like), so that no code of the mod's runs there.
#include "core/error.h"
#include "core/rng.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>

struct lua_State;
struct lua_Debug;

namespace starspeed::script {

struct sandbox_limits {
    std::size_t memory_bytes = 64u * 1024u * 1024u;   ///< for each mod's state
    std::uint64_t instructions_per_call = 10'000'000; ///< for each call from the program into a mod
    int hook_step = 1000;                             ///< how often the count is looked at
};

enum class script_error_kind {
    syntax,            ///< the chunk does not compile
    runtime,           ///< `error()`, or an operation that failed
    instruction_limit, ///< a call ran too long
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
using host_function = std::function<int(lua_State*)>;

/// What the runtime needs from outside.
struct runtime_services {
    core::shared_rng stream; ///< the game's one stream, for `ss.random` and `ss.random15`
    /// Reads a file of a mod's directory.
    std::function<core::result<std::string>(std::string_view mod, std::string_view path)> read;
    /// Writes a line to the log, for a mod.
    std::function<void(std::string_view mod, std::string_view line)> log;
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

private:
    friend class lua_runtime;
    struct internals; ///< the sandbox's functions

    lua_mod(lua_runtime& owner, std::string id);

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
    bool over_instructions_ = false;
    bool host_failed_ = false;
    bool program_works_ = false; ///< (see `program_work`)
    std::uint64_t values_numbered_ = 0;
    std::string traceback_;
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

private:
    runtime_services services_;
    const char* random_refused_ = nullptr;
    sandbox_limits limits_;
    std::map<std::string, std::unique_ptr<lua_mod>, std::less<>> mods_;
};

} // namespace starspeed::script
