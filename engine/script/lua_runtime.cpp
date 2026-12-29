#include "script/lua_runtime.h"

#include "core/script_watch.h"
#include "core/words.h"
#include "script/lua_fail.h"

// (Lua is built here as C++: its headers are included as they are.)
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <new>
#include <starspeed_config.h>
#include <stdexcept>
#include <utility>

namespace starspeed::script {

namespace {
/// What the sandbox keeps in a state's registry, under these addresses.
const char numbers_key = 'n'; ///< the numbers given to values, by value
const char modules_key = 'm'; ///< what `require` has loaded, by name
const char program_key = 'p'; ///< the `starspeed` table
constexpr const char* too_long = "lua_runtime.too_long";
constexpr const char* closing = "lua_runtime.closing";
/// How many instructions are run between two looks at whether the program is closing (well under a
/// hundredth of a second's).
constexpr std::uint64_t look_step = 100'000;
/// The elements a loop of the library's own goes over between two looks.
constexpr lua_Integer longest_loop = 65'536;

/// Numbers in ascending order, then strings by their bytes; made before any code of a mod's runs.
constexpr const char* sorted_pairs_source = R"(
local type, next, error, rawget, sort, move = type, next, error, rawget, table.sort, table.move
return function(t)
    if type(t) ~= "table" then error("sorted_pairs takes a table", 2) end
    local numbers, names = {}, {}
    for k in next, t do
        local kind = type(k)
        if kind == "number" then numbers[#numbers + 1] = k
        elseif kind == "string" then names[#names + 1] = k
        else error("sorted_pairs takes keys that are numbers or strings, not " .. kind, 2) end
    end
    sort(numbers)
    sort(names)
    local keys = move(names, 1, #names, #numbers + 1, numbers)
    local i = 0
    return function()
        i = i + 1
        local k = keys[i]
        if k ~= nil then return k, rawget(t, k) end
    end
end
)";
} // namespace

struct lua_mod::internals {
    static lua_mod& of(lua_State* l) { return **static_cast<lua_mod**>(lua_getextraspace(l)); }

    static void* allocate(void* ud, void* block, std::size_t old_size, std::size_t new_size) {
        auto& mod = *static_cast<lua_mod*>(ud);
        const std::size_t had =
            block ? old_size : 0; // (for a new block the old size says what it is for)
        if (new_size == 0) {
            std::free(block);
            mod.memory_used_ -= had;
            return nullptr;
        }
        // (Only growth in a call can be refused: outside one an error would have nowhere to go.)
        if (mod.depth_ > 0 && !mod.program_works_ && new_size > had &&
            mod.memory_used_ - had + new_size > mod.memory_limit_)
            return nullptr;
        void* const moved = std::realloc(block, new_size);
        if (moved)
            mod.memory_used_ += new_size - had;
        return moved;
    }

    /// Ends the call: from here every instruction fails, so that nothing the mod catches lets it go
    /// on.
    static void end_call(lua_State* l, ending why) {
        of(l).ending_ = why;
        lua_sethook(l, &count, LUA_MASKCOUNT, 1);
    }

    /// Raises the error of a call that is to end.
    static int fail_ending(lua_State* l) {
        return lua_fail(l, of(l).ending_ == ending::stopped ? closing : too_long);
    }

    /// Asks now and then whether the program is closing. It changes nothing unless it is.
    static void look(lua_State* l, std::uint64_t units) {
        auto& mod = of(l);
        mod.unlooked_ = added(mod.unlooked_, units);
        if (mod.unlooked_ < look_step)
            return;
        mod.unlooked_ = 0;
        if (!mod.began_)
            mod.began_ = std::chrono::steady_clock::now();
        if (core::script_stop::look(*mod.began_))
            end_call(l, ending::stopped);
    }

    static std::uint64_t added(std::uint64_t a, std::uint64_t b) {
        return b > UINT64_MAX - a ? UINT64_MAX : a + b;
    }

    /// Counts `units` instructions, and raises an error where the call may run no more.
    static void run_on(lua_State* l, std::uint64_t units) {
        auto& mod = of(l);
        const auto& limits = mod.owner_.limits();
        if (mod.ending_ == ending::none) {
            mod.instructions_ = added(mod.instructions_, units);
            const auto past = [&](std::uint64_t limit) {
                return limit > 0 && mod.instructions_ >= limit;
            };
            const std::uint64_t game = limits.instructions_per_call,
                                tool = limits.instructions_for_tool;
            if (past(tool) && (game == 0 || tool < game))
                core::note_tool_script_limit_reached(), end_call(l, ending::tool_limit);
            else if (past(game))
                end_call(l, ending::game_limit);
            else
                look(l, units);
            if (mod.ending_ == ending::none)
                return;
        }
        fail_ending(l);
    }

    static void count(lua_State* l, lua_Debug*) {
        run_on(l, static_cast<std::uint64_t>(of(l).owner_.limits().hook_step));
    }

    /// Counts work a function of Lua's own is about to do, which runs no instruction, as that many
    /// instructions.
    static void charge(lua_State* l, std::uint64_t units) { run_on(l, units); }

    /// A look from inside a loop that was charged for whole before it began.
    static void look_in_loop(lua_State* l) {
        look(l, look_step);
        if (of(l).ending_ != ending::none)
            fail_ending(l);
    }

    /// How many a range of whole numbers holds.
    static std::uint64_t range(lua_Integer first, lua_Integer last) {
        if (last < first)
            return 0;
        const std::uint64_t span =
            static_cast<std::uint64_t>(last) - static_cast<std::uint64_t>(first);
        return span == UINT64_MAX ? span : span + 1;
    }

    // `string.rep` and the functions of `table` loop as often as their caller says, running no
    // instruction: each is charged for its loop first. So that the length charged for is the length
    // used, a table that says its own length (`__len`) is not taken.
    static lua_Integer plain_length(lua_State* l) {
        luaL_checktype(l, 1, LUA_TTABLE);
        if (luaL_getmetafield(l, 1, "__len") != LUA_TNIL)
            luaL_argerror(l, 1, core::tr("lua_runtime.table_len_not_taken").c_str());
        return static_cast<lua_Integer>(lua_rawlen(l, 1));
    }

    static int repeat_string(lua_State* l) {
        std::size_t size = 0, between = 0;
        luaL_checklstring(l, 1, &size);
        const lua_Integer times = luaL_checkinteger(l, 2);
        luaL_optlstring(l, 3, "", &between);
        const std::uint64_t each = std::uint64_t{size} + between;
        if (times > 0 && each == 0) {
            lua_pushliteral(l, "");
            return 1;
        }
        // (A result past the mod's memory is refused by the memory it would take.)
        const std::uint64_t most = of(l).memory_limit_;
        if (times > 0 && static_cast<std::uint64_t>(times) <= most / each)
            charge(l, static_cast<std::uint64_t>(times) * each / 64);
        return pass_on(l);
    }

    static int insert_value(lua_State* l) {
        const lua_Integer length = plain_length(l);
        if (lua_gettop(l) == 3) {
            const lua_Integer at = luaL_checkinteger(l, 2);
            if (at >= 1 && at <= length)
                charge(l, range(at, length));
        }
        return pass_on(l);
    }

    static int remove_value(lua_State* l) {
        const lua_Integer length = plain_length(l);
        const lua_Integer at = luaL_optinteger(l, 2, length);
        if (at >= 1 && at < length)
            charge(l, range(at, length));
        return pass_on(l);
    }

    static int concat_values(lua_State* l) {
        const lua_Integer length = plain_length(l);
        const lua_Integer first = luaL_optinteger(l, 3, 1), last = luaL_optinteger(l, 4, length);
        const std::uint64_t count = range(first, last);
        charge(l, count);
        if (count <= static_cast<std::uint64_t>(longest_loop))
            return pass_on(l);
        // (As the library's own, which cannot be stopped: a range may be far longer than what the
        // table holds, where its metatable answers for the rest.)
        std::size_t between_size = 0;
        const char* const between = luaL_optlstring(l, 2, "", &between_size);
        lua_settop(l, 2);
        luaL_Buffer joined;
        luaL_buffinit(l, &joined);
        for (lua_Integer i = first;; ++i) {
            lua_geti(l, 1, i);
            if (!lua_isstring(l, -1))
                return luaL_error(l, "invalid value (at index %I) in table for 'concat'",
                                  static_cast<LUAI_UACINT>(i));
            luaL_addvalue(&joined);
            if (i == last)
                break;
            luaL_addlstring(&joined, between, between_size);
            if (i % longest_loop == 0)
                look_in_loop(l);
        }
        luaL_pushresult(&joined);
        return 1;
    }

    static int sort_values(lua_State* l) {
        charge(l, static_cast<std::uint64_t>(plain_length(l)));
        return pass_on(l);
    }

    static int move_values(lua_State* l) {
        const lua_Integer first = luaL_checkinteger(l, 2), last = luaL_checkinteger(l, 3);
        const std::uint64_t count = range(first, last);
        charge(l, count);
        // (What the library refuses it refuses itself: a range or a place that wraps round.)
        const lua_Integer to = luaL_checkinteger(l, 4);
        if (count <= static_cast<std::uint64_t>(longest_loop) ||
            (first <= 0 && last >= LUA_MAXINTEGER + first) || to > LUA_MAXINTEGER - (last - first))
            return pass_on(l);
        // (As the library's own, which cannot be stopped: the range may be of any length, whatever
        // the table holds.)
        const int into = lua_isnoneornil(l, 5) ? 1 : 5;
        if (!lua_istable(l, into) ||
            (!lua_istable(l, 1) && luaL_getmetafield(l, 1, "__index") == LUA_TNIL))
            return pass_on(l);
        const auto copy = [&](lua_Integer i) {
            lua_geti(l, 1, first + i);
            lua_seti(l, into, to + i);
            if (i % longest_loop == 0)
                look_in_loop(l);
        };
        const lua_Integer most = last - first;
        // (Backwards where the places overlap and are ahead, so that none is written before it is
        // read.)
        if (to > last || to <= first || (into != 1 && !lua_compare(l, 1, into, LUA_OPEQ)))
            for (lua_Integer i = 0; i <= most; ++i)
                copy(i);
        else
            for (lua_Integer i = most; i >= 0; --i)
                copy(i);
        lua_pushvalue(l, into);
        return 1;
    }

    /// A function of the sandbox's that calls the program: no C++ exception goes into Lua.
    template <lua_CFunction Fn> static int guarded(lua_State* l) {
        try {
            return Fn(l);
        } catch (const starspeed_lua_unwind&) {
            throw;
        } catch (const std::exception& e) {
            lua_pushstring(l, e.what());
        } catch (...) {
            lua_pushliteral(l, "the program failed");
        }
        of(l).host_failed_ = true;
        return lua_error(l);
    }

    /// A function of the program's: no C++ exception goes through Lua.
    static int run_host(lua_State* l) {
        auto* const fn = static_cast<host_function*>(lua_touserdata(l, lua_upvalueindex(1)));
        try {
            return (*fn)(l);
        } catch (const starspeed_lua_unwind&) {
            throw; // (a Lua error the function raised: only Lua may catch it)
        } catch (const std::exception& e) {
            lua_pushstring(l, e.what());
        } catch (...) {
            lua_pushliteral(l, "the program failed");
        }
        of(l).host_failed_ = true;
        return lua_error(l);
    }

    /// Pushes the text of a value as a mod may see it: a table, a function and the like is
    /// numbered, never shown by where it is.
    static const char* push_shown(lua_State* l, int index) {
        index = lua_absindex(l, index);
        const int type = lua_type(l, index);
        if (!hidden(type))
            return luaL_tolstring(l, index, nullptr);
        if (luaL_getmetafield(l, index, "__tostring") != LUA_TNIL) {
            lua_pop(l, 1);
            return luaL_tolstring(l, index, nullptr);
        }
        lua_rawgetp(l, LUA_REGISTRYINDEX, &numbers_key);
        lua_pushvalue(l, index);
        lua_rawget(l, -2);
        lua_Integer number = lua_tointeger(l, -1);
        lua_pop(l, 1);
        if (number == 0) {
            number = static_cast<lua_Integer>(++of(l).values_numbered_);
            lua_pushvalue(l, index);
            lua_pushinteger(l, number);
            lua_rawset(l, -3);
        }
        lua_pop(l, 1);
        const int named = luaL_getmetafield(l, index, "__name");
        const char* const name = named == LUA_TSTRING ? lua_tostring(l, -1) : lua_typename(l, type);
        const char* const text = lua_pushfstring(l, "%s #%I", name, number);
        if (named != LUA_TNIL)
            lua_remove(l, -2);
        return text;
    }

    static bool hidden(int type) {
        return type == LUA_TTABLE || type == LUA_TFUNCTION || type == LUA_TUSERDATA ||
               type == LUA_TLIGHTUSERDATA || type == LUA_TTHREAD;
    }

    /// Calls the function kept in the first upvalue with the arguments as they are.
    static int pass_on(lua_State* l) {
        lua_pushvalue(l, lua_upvalueindex(1));
        lua_insert(l, 1);
        lua_call(l, lua_gettop(l) - 1, LUA_MULTRET);
        return lua_gettop(l);
    }

    static int load_text(lua_State* l) {
        lua_settop(l, lua_gettop(l) < 4 ? 3 : 4);
        if (lua_isnil(l, 2)) {
            lua_pushliteral(l, "=(load)");
            lua_replace(l, 2);
        }
        lua_pushliteral(l, "t"); // (never a compiled chunk)
        lua_replace(l, 3);
        return pass_on(l);
    }

    static int collect_garbage(lua_State* l) {
        const char* const what = luaL_optstring(l, 1, "collect");
        luaL_argcheck(l, std::strcmp(what, "count") == 0, 1,
                      core::tr("lua_runtime.only_count_may_asked").c_str());
        const int kilobytes = lua_gc(l, LUA_GCCOUNT);
        const int bytes = lua_gc(l, LUA_GCCOUNTB);
        lua_pushnumber(l,
                       static_cast<lua_Number>(kilobytes) + static_cast<lua_Number>(bytes) / 1024);
        return 1;
    }

    static int set_metatable(lua_State* l) {
        if (lua_istable(l, 2)) {
            lua_pushliteral(l, "__gc");
            // (When a finalizer would run depends on the machine.)
            luaL_argcheck(l, lua_rawget(l, 2) == LUA_TNIL, 2,
                          core::tr("lua_runtime.finalizer_gc_not_allowed").c_str());
            lua_pop(l, 1);
        }
        return pass_on(l);
    }

    static int to_string(lua_State* l) {
        luaL_checkany(l, 1);
        push_shown(l, 1);
        return 1;
    }

    static int format_string(lua_State* l) {
        std::size_t size = 0;
        const char* const format = luaL_checklstring(l, 1, &size);
        for (std::size_t i = 0; i < size; ++i) {
            if (format[i] != '%')
                continue;
            ++i;
            while (i < size && format[i] != '\0' && std::strchr("-+ #0123456789.", format[i]))
                ++i;
            luaL_argcheck(l, i >= size || format[i] != 'p', 1,
                          core::tr("lua_runtime.p_not_allowed").c_str());
        }
        for (int i = 2; i <= lua_gettop(l); ++i)
            if (hidden(lua_type(l, i))) {
                push_shown(l, i);
                lua_replace(l, i);
            }
        return pass_on(l);
    }

    static int print(lua_State* l) {
        auto& mod = of(l);
        const int given = lua_gettop(l);
        std::string line;
        for (int i = 1; i <= given; ++i) {
            if (i > 1)
                line += '\t';
            push_shown(l, i);
            std::size_t size = 0;
            const char* const text = lua_tolstring(l, -1, &size);
            line.append(text, size);
            lua_pop(l, 1);
        }
        charge(l, line.size());
        mod.owner_.log(mod.id_, line);
        return 0;
    }

    /// `pcall` and `xpcall`, which do not let a call that ran too long go on. In a thread what they
    /// call may yield: the rest is done as the thread is resumed.
    static int caught_call(lua_State* l) {
        lua_pushvalue(l, lua_upvalueindex(1));
        lua_insert(l, 1);
        lua_callk(l, lua_gettop(l) - 1, LUA_MULTRET, 0, &caught_call_done);
        return caught_call_done(l, LUA_OK, 0);
    }

    static int caught_call_done(lua_State* l, int, lua_KContext) {
        if (of(l).ending_ != ending::none)
            return fail_ending(l);
        of(l).host_failed_ =
            false; // (an error the mod caught is not why a later one ends the call)
        return lua_gettop(l);
    }

    /// A message handler of the mod's, as `xpcall` is given it here. An error that ends a call
    /// which ran too long is raised where nothing is counted, so no code of the mod's may run for
    /// it.
    static int handle_error(lua_State* l) {
        if (of(l).ending_ != ending::none)
            return 1; // (the error as it is)
        lua_pushvalue(l, lua_upvalueindex(1));
        lua_insert(l, 1);
        lua_call(l, lua_gettop(l) - 1, 1);
        return 1;
    }

    static int caught_call_handled(lua_State* l) {
        luaL_checktype(l, 2, LUA_TFUNCTION);
        lua_pushvalue(l, 2);
        lua_pushcclosure(l, &handle_error, 1);
        lua_replace(l, 2);
        return caught_call(l);
    }

    static int require(lua_State* l) {
        auto& mod = of(l);
        const std::string name = luaL_checkstring(l, 1);
        bool good = !name.empty() && name.front() != '.' && name.back() != '.' &&
                    name.find("..") == std::string::npos;
        for (const char c : name)
            good = good && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.');
        luaL_argcheck(l, good, 1, core::tr("lua_runtime.not_name_file_mods").c_str());
        lua_settop(l, 1);
        lua_rawgetp(l, LUA_REGISTRYINDEX, &modules_key);
        if (lua_getfield(l, 2, name.c_str()) != LUA_TNIL)
            return 1;
        lua_pop(l, 1);
        std::string path = name;
        for (char& c : path)
            if (c == '.')
                c = '/';
        path += ".lua";
        charge(l, 1000); // (a file asked for again and again is read each time it fails)
        {
            // (`starspeed.<name>` is a script the program carries, never a file of the mod's.)
            const bool carried = name.starts_with("starspeed.");
            const auto& services = mod.owner_.services();
            const auto source = !carried ? services.read(mod.id_, path)
                                : services.carried
                                    ? services.carried(path)
                                    : core::result<std::string>(core::fail(
                                          core::errc::not_found,
                                          core::tr("lua_runtime.program_carries_no_scripts")));
            if (!source)
                return carried ? starspeed::script::lua_fail(
                                     l, "lua_runtime.program_carries_no_script", {name.c_str()})
                               : starspeed::script::lua_fail(l, "lua_runtime.mod_has_no_file",
                                                             {path.c_str()});
            charge(l, source->size() / 16);
            const std::string chunk = carried ? "@" + path : "@" + mod.id_ + "/" + path;
            if (luaL_loadbufferx(l, source->data(), source->size(), chunk.c_str(), "t") != LUA_OK)
                return lua_error(l);
        }
        lua_pushvalue(l, 1);
        lua_call(l, 1, 1);
        if (lua_isnil(l, -1)) {
            lua_pop(l, 1);
            lua_pushboolean(l, 1);
        }
        lua_pushvalue(l, -1);
        lua_setfield(l, 2, name.c_str());
        return 1;
    }

    /// What goes with an error out of a call: its words, and the calls that led to it.
    static int explain(lua_State* l) {
        if (of(l).ending_ == ending::none) // (as above: showing a value can run the mod's code)
            push_shown(l, 1);
        luaL_traceback(l, l, nullptr, 1);
        of(l).traceback_ = lua_tostring(l, -1);
        lua_pop(l, 1);
        return 1;
    }

    /// Replaces `table[name]` with `fn`, which has the function that was there as its upvalue.
    static void wrap(lua_State* l, int table, const char* name, lua_CFunction fn) {
        table = lua_absindex(l, table);
        lua_getfield(l, table, name);
        lua_pushcclosure(l, fn, 1);
        lua_setfield(l, table, name);
    }

    static void remove(lua_State* l, const char* table, std::initializer_list<const char*> names) {
        lua_getglobal(l, table);
        for (const char* name : names) {
            lua_pushnil(l);
            lua_setfield(l, -2, name);
        }
        lua_pop(l, 1);
    }

    /// Makes the sandbox in a new state.
    static int set_up(lua_State* l) {
        for (const auto& [name, open] :
             {std::pair<const char*, lua_CFunction>{LUA_GNAME, luaopen_base},
              {LUA_TABLIBNAME, luaopen_table},
              {LUA_STRLIBNAME, luaopen_string},
              {LUA_MATHLIBNAME, luaopen_math},
              {LUA_UTF8LIBNAME, luaopen_utf8}}) {
            luaL_requiref(l, name, open, 1);
            lua_pop(l, 1);
        }
        lua_newtable(l); // (weak, so that a value's number does not keep it)
        lua_newtable(l);
        lua_pushliteral(l, "k");
        lua_setfield(l, -2, "__mode");
        lua_setmetatable(l, -2);
        lua_rawsetp(l, LUA_REGISTRYINDEX, &numbers_key);
        lua_newtable(l);
        lua_rawsetp(l, LUA_REGISTRYINDEX, &modules_key);

        remove(l, LUA_GNAME, {"dofile", "loadfile", "warn"});
        remove(l, LUA_STRLIBNAME, {"dump"});
        remove(l, LUA_MATHLIBNAME, {"random", "randomseed"});
        lua_pushglobaltable(l);
        wrap(l, -1, "load", &load_text);
        wrap(l, -1, "setmetatable", &set_metatable);
        wrap(l, -1, "pcall", &caught_call);
        wrap(l, -1, "xpcall", &caught_call_handled);
        for (const auto& [name, fn] :
             {std::pair<const char*, lua_CFunction>{"collectgarbage", &collect_garbage},
              {"tostring", &to_string},
              {"print", &guarded<&print>},
              {"require", &guarded<&require>}}) {
            lua_pushcfunction(l, fn);
            lua_setfield(l, -2, name);
        }
        lua_pop(l, 1);
        lua_getglobal(l, LUA_STRLIBNAME);
        wrap(l, -1, "format", &format_string);
        wrap(l, -1, "rep", &repeat_string);
        lua_pop(l, 1);
        lua_getglobal(l, LUA_TABLIBNAME);
        for (const auto& [name, fn] :
             {std::pair<const char*, lua_CFunction>{"insert", &insert_value},
              {"remove", &remove_value},
              {"concat", &concat_values},
              {"sort", &sort_values},
              {"move", &move_values}})
            wrap(l, -1, name, fn);
        lua_pop(l, 1);

        lua_newtable(l);
        if (luaL_loadbufferx(l, sorted_pairs_source, std::strlen(sorted_pairs_source), "=starspeed",
                             "t") != LUA_OK)
            return lua_error(l);
        lua_call(l, 0, 1);
        lua_setfield(l, -2, "sorted_pairs");
        lua_pushvalue(l, -1);
        lua_rawsetp(l, LUA_REGISTRYINDEX, &program_key);
        lua_setglobal(l, "starspeed");
        return 0;
    }
};

lua_mod::lua_mod(lua_runtime& owner, std::string id) : owner_(owner), id_(std::move(id)) {
    memory_limit_ = owner.limits().memory_bytes;
    state_ = lua_newstate(&internals::allocate, this);
    if (!state_)
        throw std::bad_alloc();
    *static_cast<lua_mod**>(lua_getextraspace(state_)) = this;
    lua_pushcfunction(state_, &internals::set_up);
    if (lua_pcall(state_, 0, 0, 0) != LUA_OK) {
        const std::string why = lua_tostring(state_, -1);
        lua_close(state_);
        throw std::runtime_error(core::tr("lua_runtime.sandbox_could_not_made", {why}));
    }

    define("log", [](lua_State* l) {
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        auto& mod = internals::of(l);
        internals::charge(l, size);
        mod.owner_.log(mod.id_, {text, size});
        return 0;
    });
    define("random15", [](lua_State* l) {
        auto& mod = internals::of(l);
        if (mod.loading_)
            return starspeed::script::lua_fail(l, "lua_runtime.no_random_number_drawn_while");
        if (const char* const why = mod.owner_.random_refused())
            return luaL_error(l, "%s", why);
        ++mod.owner_.random_drawn_;
        lua_pushinteger(l, mod.owner_.stream().next15());
        return 1;
    });
    define("random", [](lua_State* l) {
        auto& mod = internals::of(l);
        const lua_Integer below = luaL_checkinteger(l, 1);
        luaL_argcheck(l, below > 0 && below <= 32767, 1,
                      core::tr("lua_runtime.number_from_1_32767").c_str());
        if (mod.loading_)
            return starspeed::script::lua_fail(l, "lua_runtime.no_random_number_drawn_while");
        if (const char* const why = mod.owner_.random_refused())
            return luaL_error(l, "%s", why);
        ++mod.owner_.random_drawn_;
        lua_pushinteger(l, mod.owner_.stream().below(static_cast<std::int16_t>(below)));
        return 1;
    });
}

lua_mod::~lua_mod() {
    if (state_)
        lua_close(state_);
}

void lua_mod::push_program_table() {
    lua_rawgetp(state_, LUA_REGISTRYINDEX, &program_key);
}

void lua_mod::define(std::string_view path, host_function fn) {
    push_program_table();
    for (auto dot = path.find('.'); dot != std::string_view::npos; dot = path.find('.')) {
        const std::string name(path.substr(0, dot));
        lua_pushstring(state_, name.c_str());
        if (lua_rawget(state_, -2) != LUA_TTABLE) {
            lua_pop(state_, 1);
            lua_newtable(state_);
            lua_pushstring(state_, name.c_str());
            lua_pushvalue(state_, -2);
            lua_rawset(state_, -4);
        }
        lua_remove(state_, -2);
        path.remove_prefix(dot + 1);
    }
    functions_.push_back(std::move(fn));
    lua_pushlstring(state_, path.data(), path.size());
    lua_pushlightuserdata(state_, &functions_.back());
    lua_pushcclosure(state_, &internals::run_host, 1);
    lua_rawset(state_, -3);
    lua_pop(state_, 1);
}

int lua_mod::make_function(host_function fn) {
    functions_.push_back(std::move(fn));
    lua_pushlightuserdata(state_, &functions_.back());
    lua_pushcclosure(state_, &internals::run_host, 1);
    return luaL_ref(state_, LUA_REGISTRYINDEX);
}

void lua_mod::begin_count() {
    instructions_ = shared_ ? *shared_ : 0;
    unlooked_ = 0;
    began_.reset();
    ending_ = ending::none;
    host_failed_ = false;
    traceback_.clear();
}

script_error_kind lua_mod::ending_kind() const {
    return ending_ == ending::stopped ? script_error_kind::stopped
                                      : script_error_kind::instruction_limit;
}

std::string lua_mod::ending_words() const {
    if (ending_ == ending::stopped)
        return core::tr(closing);
    const auto& limits = owner_.limits();
    return ending_ == ending::tool_limit ? core::tr("lua_runtime.too_long_for_tool",
                                                    {std::to_string(limits.instructions_for_tool)})
                                         : core::tr("lua_runtime.too_long_for_game",
                                                    {std::to_string(limits.instructions_per_call)});
}

std::expected<void, script_error> lua_mod::call(int arguments, int results) {
    const int below = lua_gettop(state_) - arguments - 1;
    if (!active_) {
        lua_settop(state_, below);
        return std::unexpected(script_error{
            id_, script_error_kind::runtime, core::tr("lua_runtime.mod_switched_off"), {}});
    }
    if (core::script_stop::stopped()) {
        lua_settop(state_, below);
        return std::unexpected(
            script_error{id_, script_error_kind::stopped, core::tr(closing), {}});
    }
    if (depth_ == 0) {
        begin_count();
        lua_sethook(state_, &internals::count, LUA_MASKCOUNT, owner_.limits().hook_step);
    }
    lua_pushcfunction(state_, &internals::explain);
    lua_insert(state_, below + 1);
    ++depth_;
    const bool program_worked = std::exchange(program_works_, false);
    const int status = lua_pcall(state_, arguments, results, below + 1);
    program_works_ = program_worked;
    --depth_;
    if (depth_ == 0 && shared_)
        *shared_ = instructions_;
    if (ending_ != ending::none && running_)
        // (A call made by a thread's function: the thread runs no further instruction either.)
        lua_sethook(running_, &internals::count, LUA_MASKCOUNT, 1);
    if (status == LUA_OK && ending_ == ending::none) {
        lua_remove(state_, below + 1);
        return {};
    }
    script_error error{id_, script_error_kind::runtime, {}, traceback_};
    if (ending_ != ending::none) {
        error.kind = ending_kind();
        error.message = ending_words();
    } else if (status == LUA_ERRMEM) {
        error.kind = script_error_kind::memory_limit;
    } else if (host_failed_) {
        error.kind = script_error_kind::host;
    }
    if (error.message.empty()) {
        const char* const words =
            lua_type(state_, -1) == LUA_TSTRING ? lua_tostring(state_, -1) : nullptr;
        error.message = words ? words : core::tr("lua_runtime.error_no_words");
    }
    lua_settop(state_, below);
    return std::unexpected(std::move(error));
}

void lua_mod::switch_off(const script_error& why) {
    if (!active_)
        return;
    active_ = false;
    // (As the program closes, only the mod whose call was stopped is told of.)
    if (why.kind == script_error_kind::stopped && ending_ != ending::stopped)
        return;
    owner_.log(id_, core::tr("lua_runtime.switched_off", {why.message}));
}

std::expected<thread_id, script_error> lua_mod::start_thread(int arguments) {
    const int below = lua_gettop(state_) - arguments - 1;
    const auto refuse = [&](script_error_kind kind, std::string why) {
        lua_settop(state_, below);
        return std::unexpected(script_error{id_, kind, std::move(why), {}});
    };
    if (!active_)
        return refuse(script_error_kind::runtime, core::tr("lua_runtime.mod_switched_off"));
    if (lua_type(state_, below + 1) != LUA_TFUNCTION)
        return refuse(script_error_kind::host, core::tr("lua_runtime.thread_made_function"));
    const program_work work(*this);
    lua_State* const thread = lua_newthread(state_);
    if (!lua_checkstack(thread, arguments + 1))
        return refuse(script_error_kind::memory_limit,
                      core::tr("lua_runtime.no_room_threads_arguments"));
    lua_insert(state_, below + 1);
    lua_xmove(state_, thread, arguments + 1);
    thread_record record;
    record.state = thread;
    record.ref = luaL_ref(state_, LUA_REGISTRYINDEX); // (takes the thread)
    const thread_id id = ++owner_.threads_made_;
    threads_.emplace(id, record);
    return id;
}

std::expected<thread_resumed, script_error> lua_mod::resume(thread_id id, int arguments) {
    const int below = lua_gettop(state_) - arguments;
    const auto refuse = [&](std::string why) {
        lua_settop(state_, below);
        return std::unexpected(script_error{id_, script_error_kind::runtime, std::move(why), {}});
    };
    const auto it = threads_.find(id);
    if (it == threads_.end())
        return refuse(core::tr("lua_runtime.mod_has_no_such_thread"));
    thread_record& record = it->second;
    if (record.status == thread_status::running)
        return refuse(core::tr("lua_runtime.thread_running"));
    if (record.status != thread_status::suspended)
        return refuse(core::tr("lua_runtime.thread_has_ended"));
    if (running_)
        return refuse(core::tr("lua_runtime.thread_not_resumed_from_inside"));
    if (!active_) {
        end_thread(id, record, thread_status::failed, thread_end::failed);
        return refuse(core::tr("lua_runtime.mod_switched_off"));
    }
    if (depth_ > 0 && ending_ != ending::none)
        return refuse(ending_words());
    if (core::script_stop::stopped())
        return refuse(core::tr(closing));
    lua_State* const thread = record.state;
    {
        const program_work work(*this);
        if (!lua_checkstack(thread, arguments)) {
            lua_settop(state_, below);
            return std::unexpected(script_error{id_,
                                                script_error_kind::memory_limit,
                                                core::tr("lua_runtime.no_room_what_thread_given"),
                                                {}});
        }
    }
    lua_xmove(state_, thread, arguments);
    const int given = record.started ? arguments : lua_gettop(thread) - 1;
    if (depth_ == 0) {
        begin_count();
        // (The main state's too, for a call the thread's functions make into the mod.)
        lua_sethook(state_, &internals::count, LUA_MASKCOUNT, owner_.limits().hook_step);
    }
    lua_sethook(thread, &internals::count, LUA_MASKCOUNT,
                ending_ != ending::none ? 1 : owner_.limits().hook_step);
    record.status = thread_status::running;
    record.started = true;
    running_ = thread;
    ++depth_;
    const bool program_worked = std::exchange(program_works_, false);
    int values = 0;
    const int status = lua_resume(thread, state_, given, &values);
    program_works_ = program_worked;
    --depth_;
    if (depth_ == 0 && shared_)
        *shared_ = instructions_;
    running_ = nullptr;
    // (`record` stays where it is: nothing ends a running thread but its own resume.)

    if (record.end_asked) {
        end_thread(id, record, thread_status::none, *record.end_asked);
        threads_.erase(id);
        return thread_resumed{true, 0};
    }
    const bool ended_well = status == LUA_OK && ending_ == ending::none;
    if ((status == LUA_YIELD && ending_ == ending::none) || ended_well) {
        bool room = false;
        {
            const program_work work(*this);
            room = lua_checkstack(state_, values) != 0;
        }
        if (room) {
            lua_xmove(thread, state_, values);
            if (status == LUA_YIELD)
                record.status = thread_status::suspended;
            else
                end_thread(id, record, thread_status::finished, thread_end::finished);
            return thread_resumed{ended_well, values};
        }
    }

    script_error error{id_, script_error_kind::runtime, {}, {}};
    if (ending_ != ending::none) {
        error.kind = ending_kind();
        error.message = ending_words();
    } else if (status == LUA_ERRMEM) {
        error.kind = script_error_kind::memory_limit;
    } else if (host_failed_) {
        error.kind = script_error_kind::host;
    }
    {
        const program_work work(*this);
        if (status == LUA_OK || status == LUA_YIELD) {
            if (error.message.empty()) {
                error.kind = script_error_kind::memory_limit;
                error.message = core::tr("lua_runtime.no_room_what_thread_gave");
            }
        } else if (error.message.empty()) {
            // (Read raw: no code of the mod's runs outside a resume.)
            const int type = lua_type(thread, -1);
            if (type == LUA_TSTRING || type == LUA_TNUMBER) {
                std::size_t size = 0;
                const char* const words = lua_tolstring(thread, -1, &size);
                error.message.assign(words, size);
            } else {
                error.message = core::tr("lua_runtime.error", {lua_typename(thread, type)});
            }
        }
        if (status != LUA_OK && status != LUA_YIELD) {
            luaL_traceback(state_, thread, nullptr, 0);
            error.traceback = lua_tostring(state_, -1);
            lua_pop(state_, 1);
        }
    }
    lua_settop(state_, below);
    owner_.log(id_, "a thread ended: " + error.message);
    end_thread(id, record, thread_status::failed, thread_end::failed);
    return std::unexpected(std::move(error));
}

void lua_mod::end_thread(thread_id id, thread_record& record, thread_status now, thread_end why) {
    const bool was_live =
        record.status == thread_status::suspended || record.status == thread_status::running;
    record.status = now;
    if (record.ref != LUA_NOREF) {
        luaL_unref(state_, LUA_REGISTRYINDEX, record.ref);
        record.ref = LUA_NOREF;
    }
    record.state = nullptr;
    if (was_live)
        owner_.tell_thread_end(*this, id, why);
}

thread_status lua_mod::thread_state(thread_id id) const {
    const auto it = threads_.find(id);
    return it == threads_.end() ? thread_status::none : it->second.status;
}

std::size_t lua_mod::live_threads() const {
    return static_cast<std::size_t>(std::ranges::count_if(threads_, [](const auto& entry) {
        return entry.second.status == thread_status::suspended ||
               entry.second.status == thread_status::running;
    }));
}

void lua_mod::kill_thread(thread_id id) {
    const auto it = threads_.find(id);
    if (it == threads_.end())
        return;
    if (it->second.status == thread_status::running) {
        it->second.end_asked = thread_end::killed;
        return;
    }
    end_thread(id, it->second, thread_status::none, thread_end::killed);
    threads_.erase(it);
    if (depth_ == 0) {
        const program_work work(*this);
        lua_gc(state_, LUA_GCCOLLECT);
    }
}

void lua_mod::drop_threads() {
    bool any = false;
    for (auto it = threads_.begin(); it != threads_.end();) {
        if (it->second.status == thread_status::running) {
            it->second.end_asked = thread_end::dropped;
            ++it;
            continue;
        }
        any = any || it->second.state != nullptr;
        end_thread(it->first, it->second, thread_status::none, thread_end::dropped);
        it = threads_.erase(it);
    }
    if (any && depth_ == 0) {
        const program_work work(*this);
        lua_gc(state_, LUA_GCCOLLECT);
    }
}

int lua_mod::yield(lua_State* l, int values) {
    if (!lua_isyieldable(l))
        return starspeed::script::lua_fail(l, "lua_runtime.only_thread_program_runs_may");
    return lua_yield(l, values);
}

void lua_runtime::drop_all_threads() {
    for (auto& [id, mod] : mods_)
        mod->drop_threads();
}

lua_runtime::lua_runtime(runtime_services services, sandbox_limits limits)
    : services_(std::move(services)), limits_(limits) {}

lua_runtime::~lua_runtime() = default;

void lua_runtime::log(std::string_view mod, std::string_view line) const {
    if (services_.log)
        services_.log(mod, line);
}

lua_mod& lua_runtime::open(std::string id) {
    auto made = std::unique_ptr<lua_mod>(new lua_mod(*this, id));
    auto& place = mods_[std::move(id)];
    if (place)
        place->drop_threads();
    place = std::move(made);
    return *place;
}

lua_mod* lua_runtime::mod(std::string_view id) {
    const auto it = mods_.find(id);
    return it == mods_.end() ? nullptr : it->second.get();
}

std::expected<void, script_error> lua_runtime::compile(lua_mod& mod, std::string_view text,
                                                       const std::string& chunk) {
    ++mod.depth_; // (the memory a chunk takes to compile is the mod's)
    const int status = luaL_loadbufferx(mod.state_, text.data(), text.size(), chunk.c_str(), "t");
    --mod.depth_;
    if (status == LUA_OK)
        return {};
    script_error error{mod.id_,
                       status == LUA_ERRMEM ? script_error_kind::memory_limit
                                            : script_error_kind::syntax,
                       lua_tostring(mod.state_, -1),
                       {}};
    lua_pop(mod.state_, 1);
    return std::unexpected(std::move(error));
}

std::expected<void, script_error> lua_runtime::run_text(lua_mod& mod, std::string_view text,
                                                        const std::string& named) {
    if (auto compiled = compile(mod, text, "@" + named); !compiled)
        return compiled;
    return mod.call(0, 0);
}

std::expected<void, script_error> lua_runtime::run_main(lua_mod& mod, std::string_view path) {
    const std::string chunk = "@" + mod.id_ + "/" + std::string(path);
    const auto source =
        services_.read ? services_.read(mod.id_, path)
                       : core::result<std::string>(
                             core::fail(core::errc::not_found, core::tr("lua_runtime.no_files")));
    if (!source)
        return std::unexpected(
            script_error{mod.id_,
                         script_error_kind::runtime,
                         core::tr("lua_runtime.mod_has_no_file", {std::string(path)}),
                         {}});
    if (auto compiled = compile(mod, *source, chunk); !compiled)
        return compiled;
    mod.loading_ = true;
    auto ran = mod.call(0, 0);
    mod.loading_ = false;
    return ran;
}

std::expected<void, script_error> lua_runtime::run_required(lua_mod& mod, std::string_view name) {
    lua_pushcfunction(mod.state_, &lua_mod::internals::guarded<&lua_mod::internals::require>);
    lua_pushlstring(mod.state_, name.data(), name.size());
    mod.loading_ = true;
    auto ran = mod.call(1, 0);
    mod.loading_ = false;
    return ran;
}

} // namespace starspeed::script
