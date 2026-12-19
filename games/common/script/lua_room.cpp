// A Lua mod's rooms (see the header).
#include "games/common/script/lua_room.h"

#include "games/common/script/lua_args.h"
#include "games/common/script/lua_store.h"

#include <algorithm>
#include <cstdint>
#include <lauxlib.h>
#include <lua.h>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace starspeed::games::script {

using args::field;
using args::json_at;
using args::only_keys;
using args::string_field;
using args::whole_field;
using starspeed::script::lua_mod;
using starspeed::script::lua_runtime;

namespace {

/// A room as its script registered it.
struct registered {
    lua_mod* mod = nullptr;
    int function = LUA_NOREF, on_leave = LUA_NOREF;
    room::room_options options;
};

/// What a mod's rooms call through: the functions of `r`, and the metatable of an object's handle.
struct mod_calls {
    int functions = LUA_NOREF;
    int object = LUA_NOREF;
};

constexpr const char* no_game_random =
    "no random number of the game's is drawn in a room: r.random gives the room's own";

class lua_playing;

} // namespace

struct lua_rooms {
    lua_runtime& runtime;
    std::shared_ptr<hooks::script_requests> requests;
    const hooks::game_data* data = nullptr;
    std::weak_ptr<const void> there;
    std::map<std::string, registered, std::less<>> rooms;
    std::vector<std::string> order; ///< the names, as they were registered
    std::map<lua_mod*, mod_calls> calls;

    /// The room being run now: by a thread of its script's (its place among the playing's threads,
    /// from 1), or by a plain call (an `on_frame` or an `on_leave`: it cannot wait).
    struct running {
        room::director* room = nullptr;
        lua_mod* mod = nullptr;
        lua_playing* playing = nullptr;
        std::uint64_t serial = 0;
        bool plain = false;
        std::size_t thread = 0;
    };
    running now;
    std::uint64_t playings = 0;

    lua_rooms(lua_runtime& r, std::shared_ptr<hooks::script_requests> q, const hooks::game_data* d,
              std::weak_ptr<const void> t)
        : runtime(r), requests(std::move(q)), data(d), there(std::move(t)) {}

    /// The room being run by `mod`: raises an error in `l` naming `call` where none is.
    running& room_of(lua_State* l, lua_mod& mod, const char* call) {
        if (!now.room || now.mod != &mod)
            luaL_error(l, "%s: is for a room that is being played", call);
        return now;
    }
};

namespace {

/// While one lives, the room `now` is the one being run.
class running_scope {
public:
    running_scope(lua_rooms& state, lua_rooms::running now)
        : state_(state), before_(std::exchange(state.now, now)),
          refusal_(state.runtime, no_game_random) {}
    ~running_scope() { state_.now = before_; }
    running_scope(const running_scope&) = delete;
    running_scope& operator=(const running_scope&) = delete;

private:
    lua_rooms& state_;
    lua_rooms::running before_;
    lua_runtime::random_refusal refusal_;
};

// ---- a playing -------------------------------------------------------------------------------

class lua_playing final : public room::room_script {
public:
    /// A thread of the room's: what it was started with (until it is), and what it waits for.
    struct thread {
        starspeed::script::thread_id id = 0;
        bool blocking = false;
        bool started = false, over = false;
        int function = LUA_NOREF;   ///< (until started)
        std::vector<int> arguments; ///< (until started)
        enum class wait { none, ticks, tag } waits = wait::none;
        std::int64_t until = 0; ///< ticks: the tick it goes on at
        int object = -1;        ///< tag: the object whose tag it waits to end
        std::uint64_t ends = 0; ///< and how often the tag had ended when it began to wait
    };

    lua_playing(std::shared_ptr<lua_rooms> state, std::string name, registered room,
                nlohmann::json arguments)
        : state_(std::move(state)), name_(std::move(name)), room_(room),
          arguments_(std::move(arguments)), serial_(++state_->playings) {}
    ~lua_playing() override {
        drop();
        if (!live())
            return;
        lua_State* const l = room_.mod->state();
        for (const int ref : {r_, args_, handles_})
            luaL_unref(l, LUA_REGISTRYINDEX, ref);
    }
    lua_playing(const lua_playing&) = delete;
    lua_playing& operator=(const lua_playing&) = delete;

    const std::string& name() const override { return name_; }
    const room::room_options& options() const override { return room_.options; }
    std::uint64_t serial() const { return serial_; }

    state begin(room::director& d) override {
        if (!usable())
            return state::failed;
        if (!make_tables())
            return fail("its tables could not be made");
        lua_State* const l = room_.mod->state();
        thread t;
        t.blocking = true;
        lua_rawgeti(l, LUA_REGISTRYINDEX, room_.function);
        t.function = luaL_ref(l, LUA_REGISTRYINDEX);
        t.arguments = {copy_ref(l, r_), copy_ref(l, args_)};
        threads_.push_back(std::move(t));
        return run(d);
    }

    state run(room::director& d) override {
        if (!usable())
            return state::failed;
        // (Each thread whose wait is over, in the order they were started; one started meanwhile
        // runs in this tick too.)
        for (std::size_t i = 0; i < threads_.size(); ++i) {
            if (!ready(threads_[i], d))
                continue;
            if (resume_one(i, d) == state::failed)
                return state::failed;
            if (d.leaving())
                break;
        }
        std::erase_if(threads_, [](const thread& t) { return t.over; });
        return state::running;
    }

    state click(room::director& d, int index, bool& taken) override {
        taken = false;
        if (!usable())
            return state::failed;
        if (blocking() || !handled(index, d))
            return state::running;
        lua_State* const l = room_.mod->state();
        thread t;
        t.blocking = true;
        push_handle(l, index, d);
        lua_pushliteral(l, "on_click");
        if (lua_rawget(l, -2) != LUA_TFUNCTION) {
            lua_pop(l, 2);
            return state::running;
        }
        t.function = luaL_ref(l, LUA_REGISTRYINDEX);
        t.arguments = {luaL_ref(l, LUA_REGISTRYINDEX)};
        threads_.push_back(std::move(t));
        taken = true;
        return run(d);
    }

    state frame_events(room::director& d,
                       const std::vector<std::pair<int, std::string>>& events) override {
        if (!usable())
            return state::failed;
        lua_State* const l = room_.mod->state();
        for (const auto& [index, name] : events) {
            if (!handled(index, d))
                continue;
            push_handle(l, index, d);
            lua_pushliteral(l, "on_frame");
            if (lua_rawget(l, -2) != LUA_TFUNCTION) {
                lua_pop(l, 2);
                continue;
            }
            lua_insert(l, -2); // (the function, then the handle)
            lua_pushlstring(l, name.data(), name.size());
            if (!plain_call(2, "on_frame", d))
                return state::failed;
            if (d.leaving())
                break;
        }
        return state::running;
    }

    bool blocking() const override {
        return std::ranges::any_of(threads_, [](const thread& t) { return t.blocking && !t.over; });
    }

    void left(room::director& d) override {
        drop();
        if (room_.on_leave == LUA_NOREF || !usable() || !make_tables())
            return;
        lua_State* const l = room_.mod->state();
        lua_rawgeti(l, LUA_REGISTRYINDEX, room_.on_leave);
        lua_rawgeti(l, LUA_REGISTRYINDEX, r_);
        lua_rawgeti(l, LUA_REGISTRYINDEX, args_);
        static_cast<void>(plain_call(2, "on_leave", d));
    }

    void drop() override {
        const bool alive = live();
        for (auto& t : threads_) {
            if (alive) {
                if (t.id != 0)
                    room_.mod->kill_thread(t.id);
                unref_start(t);
            }
            t.over = true;
        }
        threads_.clear();
    }

    std::string error() const override { return error_; }

    // ---- for the calls ---------------------------------------------------------------------

    /// The thread being run (from 1) waits `ticks`.
    void wait_ticks(std::size_t at, std::int64_t until) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::ticks;
        t.until = until;
    }
    /// The thread being run waits for the object's tag to end.
    void wait_tag(std::size_t at, int object, std::uint64_t ends) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::tag;
        t.object = object;
        t.ends = ends;
    }
    /// The thread being run waits for nothing more (it is left where it is: the room is left).
    void wait_never(std::size_t at) { threads_[at - 1].waits = thread::wait::none; }
    /// A thread that blocks nothing, of the function at `index` of `l`, given `r`: run in this
    /// tick, after the one running.
    void start_background(lua_State* l, int index) {
        thread t;
        lua_pushvalue(l, index);
        t.function = luaL_ref(l, LUA_REGISTRYINDEX);
        t.arguments = {copy_ref(l, r_)};
        threads_.push_back(std::move(t));
    }
    std::size_t thread_count() const { return threads_.size(); }

    /// Pushes the handle of the object at `index` (made the first time, and the same table after).
    void push_handle(lua_State* l, int index, const room::director& d) {
        const auto& id = d.at(index).record.id;
        lua_rawgeti(l, LUA_REGISTRYINDEX, handles_);
        lua_pushlstring(l, id.data(), id.size());
        if (lua_rawget(l, -2) == LUA_TTABLE) {
            lua_remove(l, -2);
            return;
        }
        lua_pop(l, 1);
        lua_createtable(l, 0, 2);
        lua_pushliteral(l, "id");
        lua_pushlstring(l, id.data(), id.size());
        lua_rawset(l, -3);
        lua_pushliteral(l, "room");
        lua_pushinteger(l, static_cast<lua_Integer>(serial_));
        lua_rawset(l, -3);
        lua_rawgeti(l, LUA_REGISTRYINDEX, state_->calls[room_.mod].object);
        lua_setmetatable(l, -2);
        lua_pushlstring(l, id.data(), id.size());
        lua_pushvalue(l, -2);
        lua_rawset(l, -4); // handles[id] = the handle
        lua_remove(l, -2);
        handled_.insert(id);
    }

private:
    bool live() const { return !state_->there.expired(); }
    /// The count of instructions of the director's tick (from nothing at a new tick).
    std::uint64_t& budget(const room::director& d) {
        if (spent_tick_ != d.tick()) {
            spent_tick_ = d.tick();
            spent_ = 0;
        }
        return spent_;
    }
    bool usable() {
        if (!live()) {
            error_ = "the scripts are gone";
            return false;
        }
        if (!room_.mod->active()) {
            error_ = "its mod (" + room_.mod->id() + ") is switched off";
            return false;
        }
        return true;
    }
    state fail(std::string why) {
        error_ = std::move(why);
        return state::failed;
    }
    /// Whether the script has a handle of the object at `index` (and so may have handlers on it).
    bool handled(int index, const room::director& d) const {
        return index >= 0 && index < d.count() && handled_.contains(d.at(index).record.id);
    }

    /// A fresh reference to what `ref` refers to (made on `l`: the mod's state, or the thread of
    /// its being run; they share the registry).
    static int copy_ref(lua_State* l, int ref) {
        lua_rawgeti(l, LUA_REGISTRYINDEX, ref);
        return luaL_ref(l, LUA_REGISTRYINDEX);
    }
    void unref_start(thread& t) {
        lua_State* const l = room_.mod->state();
        luaL_unref(l, LUA_REGISTRYINDEX, std::exchange(t.function, LUA_NOREF));
        for (const int a : t.arguments)
            luaL_unref(l, LUA_REGISTRYINDEX, a);
        t.arguments.clear();
    }

    static bool ready(const thread& t, const room::director& d) {
        if (t.over)
            return false;
        if (!t.started)
            return true;
        switch (t.waits) {
        case thread::wait::none:
            return false;
        case thread::wait::ticks:
            return d.tick() >= t.until;
        case thread::wait::tag:
            return t.object >= 0 && t.object < d.count() && d.at(t.object).ends > t.ends;
        }
        return false;
    }

    state resume_one(std::size_t at, room::director& d) {
        lua_mod& mod = *room_.mod;
        lua_State* const l = mod.state();
        const running_scope scope(*state_, {&d, &mod, this, serial_, false, at + 1});
        const lua_mod::shared_count counted(mod, budget(d));
        if (!threads_[at].started) {
            auto& t = threads_[at];
            t.started = true;
            lua_rawgeti(l, LUA_REGISTRYINDEX, t.function);
            for (const int a : t.arguments)
                lua_rawgeti(l, LUA_REGISTRYINDEX, a);
            const int count = static_cast<int>(t.arguments.size());
            unref_start(t);
            auto made = mod.start_thread(count);
            if (!made) {
                state_->runtime.log(mod.id(), "room '" + name_ + "': " + made.error().message);
                threads_[at].over = true;
                return fail(made.error().message);
            }
            threads_[at].id = *made;
        }
        threads_[at].waits = thread::wait::none;
        auto ran = mod.resume(threads_[at].id, 0);
        if (!ran) {
            // (The runtime has said why in the log; the room is left, and the mod stays on.)
            mod.kill_thread(std::exchange(threads_[at].id, 0));
            threads_[at].over = true;
            return fail(ran.error().message);
        }
        lua_pop(l, ran->values);
        if (ran->finished) {
            mod.kill_thread(std::exchange(threads_[at].id, 0));
            threads_[at].over = true;
        }
        return state::running;
    }

    /// Calls the function below `arguments` values on the top of the stack once, as a plain call
    /// that cannot wait; an error is said in the log, and the room is left.
    bool plain_call(int arguments, const char* what, room::director& d) {
        lua_mod& mod = *room_.mod;
        const running_scope scope(*state_, {&d, &mod, this, serial_, true, 0});
        const lua_mod::shared_count counted(mod, budget(d));
        if (const auto ran = mod.call(arguments, 0); !ran) {
            state_->runtime.log(mod.id(),
                                "room '" + name_ + "': " + what + ": " + ran.error().message);
            error_ = std::string(what) + ": " + ran.error().message;
            return false;
        }
        return true;
    }

    /// Makes `r`, the arguments' table and the table of the objects' handles, the first time.
    bool make_tables() {
        if (r_ != LUA_NOREF)
            return true;
        lua_State* const l = room_.mod->state();
        const lua_mod::program_work work(*room_.mod);
        const auto& calls = state_->calls[room_.mod];
        lua_newtable(l);
        lua_rawgeti(l, LUA_REGISTRYINDEX, calls.functions);
        lua_pushnil(l);
        while (lua_next(l, -2) != 0) {
            lua_pushvalue(l, -2);
            lua_insert(l, -2);
            lua_rawset(l, -5);
        }
        lua_pop(l, 1);
        r_ = luaL_ref(l, LUA_REGISTRYINDEX);
        push_json(l, arguments_.is_object() || arguments_.is_array() ? arguments_
                                                                     : nlohmann::json::object());
        args_ = luaL_ref(l, LUA_REGISTRYINDEX);
        lua_newtable(l);
        handles_ = luaL_ref(l, LUA_REGISTRYINDEX);
        return true;
    }

    std::shared_ptr<lua_rooms> state_;
    std::string name_;
    registered room_;
    nlohmann::json arguments_;
    std::uint64_t serial_;
    /// The instructions the room's threads and handlers have run in the tick `spent_tick_`: one
    /// call's worth (the sandbox's limit) for all of them in a tick, so that a tick always ends.
    std::uint64_t spent_ = 0;
    std::int64_t spent_tick_ = -1;
    std::vector<thread> threads_;
    std::set<std::string, std::less<>> handled_;
    int r_ = LUA_NOREF, args_ = LUA_NOREF, handles_ = LUA_NOREF;
    std::string error_;
};

class service final : public hooks::room_scripts {
public:
    explicit service(std::shared_ptr<lua_rooms> state) : state_(std::move(state)) {}

    std::vector<std::string> names() const override { return state_->order; }

    std::optional<room::room_options> options(std::string_view name) const override {
        const auto at = state_->rooms.find(name);
        if (at == state_->rooms.end())
            return std::nullopt;
        return at->second.options;
    }

    std::string mod_of(std::string_view name) const override {
        const auto at = state_->rooms.find(name);
        return at == state_->rooms.end() || state_->there.expired() ? std::string()
                                                                    : at->second.mod->id();
    }

    std::shared_ptr<room::room_script> play(std::string_view name, const std::string& arguments,
                                            std::string& why) override {
        if (state_->there.expired()) {
            why = "the scripts are gone";
            return nullptr;
        }
        const auto at = state_->rooms.find(name);
        if (at == state_->rooms.end()) {
            why = "no script registered a room called '" + std::string(name) + "'";
            return nullptr;
        }
        if (!at->second.mod->active()) {
            why = "the script of the room '" + std::string(name) + "' (mod " +
                  at->second.mod->id() + ") is switched off";
            return nullptr;
        }
        nlohmann::json given = nlohmann::json::object();
        if (!arguments.empty()) {
            try {
                given = nlohmann::json::parse(arguments);
            } catch (const nlohmann::json::exception&) {
                why = "its arguments are not JSON";
                return nullptr;
            }
        }
        return std::make_shared<lua_playing>(state_, std::string(name), at->second,
                                             std::move(given));
    }

private:
    std::shared_ptr<lua_rooms> state_;
};

// ---- the calls of `r` and of the objects' handles -----------------------------------------------

/// The technical ceiling of a room's threads at once.
constexpr std::size_t most_threads = 4096;

void give_calls(const std::shared_ptr<lua_rooms>& state, lua_mod& mod) {
    lua_State* const l = mod.state();
    auto& calls = state->calls[&mod];
    lua_rooms* const st = state.get();
    lua_mod* const m = &mod;
    const auto room_now = [st, m](lua_State* l, const char* call) -> lua_rooms::running& {
        return st->room_of(l, *m, call);
    };
    // The object an object's handle at `index` is: its room and its place there.
    const auto object_at = [st, m, room_now](lua_State* l, int index,
                                             const char* call) -> std::pair<room::director*, int> {
        auto& now = room_now(l, call);
        index = lua_absindex(l, index);
        bool ours = false;
        if (lua_istable(l, index) && lua_getmetatable(l, index)) {
            lua_rawgeti(l, LUA_REGISTRYINDEX, st->calls[m].object);
            ours = lua_rawequal(l, -1, -2) != 0;
            lua_pop(l, 2);
        }
        if (!ours)
            luaL_error(l,
                       "%s: an object's handle is wanted (as r.object gives one; call it as "
                       "o:%s)",
                       call, std::string_view(call).substr(2).data());
        const auto serial = whole_field(l, index, "room", 0, INT64_MAX, call);
        if (!serial || static_cast<std::uint64_t>(*serial) != now.serial)
            luaL_error(l, "%s: the object is of another room, or of this room entered before",
                       call);
        const auto id = string_field(l, index, "id", call).value_or("");
        const int slot = now.room->find(id);
        if (slot < 0)
            luaL_error(l, "%s: the room has no object \"%s\"", call, id.c_str());
        return {now.room, slot};
    };
    const auto may_wait = [](lua_rooms::running& now, lua_State* l, const char* call) {
        if (now.plain || now.thread == 0)
            luaL_error(l, "%s: an on_frame or an on_leave cannot wait", call);
    };

    // The metatable of an object's handle: its calls (`o:set_state("spin")`).
    lua_newtable(l);
    lua_pushliteral(l, "room object");
    lua_setfield(l, -2, "__name");
    lua_newtable(l);
    const auto method = [&](const char* name, starspeed::script::host_function fn) {
        lua_rawgeti(l, LUA_REGISTRYINDEX, mod.make_function(std::move(fn)));
        lua_setfield(l, -2, name);
    };
    method("set_state", [object_at](lua_State* l) {
        constexpr const char* call = "o:set_state";
        const auto [d, slot] = object_at(l, 1, call);
        const char* const name = luaL_checkstring(l, 2);
        if (auto done = d->set_state(slot, name); !done)
            return luaL_error(l, "%s: %s", call, done.error().message.c_str());
        return 0;
    });
    method("state", [object_at](lua_State* l) {
        const auto [d, slot] = object_at(l, 1, "o:state");
        const auto& state = d->at(slot).state;
        if (state.empty())
            lua_pushnil(l);
        else
            lua_pushlstring(l, state.data(), state.size());
        return 1;
    });
    method("play", [object_at](lua_State* l) {
        constexpr const char* call = "o:play";
        const auto [d, slot] = object_at(l, 1, call);
        const char* const tag = luaL_checkstring(l, 2);
        if (auto done = d->play(slot, tag); !done)
            return luaL_error(l, "%s: %s", call, done.error().message.c_str());
        return 0;
    });
    method("wait_tag", [object_at, room_now, may_wait](lua_State* l) {
        constexpr const char* call = "o:wait_tag";
        const auto [d, slot] = object_at(l, 1, call);
        auto& now = room_now(l, call);
        may_wait(now, l, call);
        if (!d->at(slot).figure)
            return luaL_error(l, "%s: the object has no sprite to play", call);
        now.playing->wait_tag(now.thread, slot, d->at(slot).ends);
        return lua_mod::yield(l, 0);
    });
    method("show", [object_at](lua_State* l) {
        const auto [d, slot] = object_at(l, 1, "o:show");
        d->show(slot, true);
        return 0;
    });
    method("hide", [object_at](lua_State* l) {
        const auto [d, slot] = object_at(l, 1, "o:hide");
        d->show(slot, false);
        return 0;
    });
    method("shown", [object_at](lua_State* l) {
        const auto [d, slot] = object_at(l, 1, "o:shown");
        lua_pushboolean(l, d->at(slot).record.shown ? 1 : 0);
        return 1;
    });
    method("place", [object_at](lua_State* l) {
        constexpr const char* call = "o:place";
        const auto [d, slot] = object_at(l, 1, call);
        const lua_Integer x = luaL_checkinteger(l, 2);
        const lua_Integer y = luaL_checkinteger(l, 3);
        if (x < -room::ceilings::place || x > room::ceilings::place || y < -room::ceilings::place ||
            y > room::ceilings::place)
            return luaL_error(l, "%s: a place is two whole numbers from %d to %d", call,
                              -room::ceilings::place, room::ceilings::place);
        d->place(slot, static_cast<int>(x), static_cast<int>(y));
        return 0;
    });
    method("at", [object_at](lua_State* l) {
        const auto [d, slot] = object_at(l, 1, "o:at");
        lua_pushinteger(l, d->at(slot).record.x);
        lua_pushinteger(l, d->at(slot).record.y);
        return 2;
    });
    method("set_name", [object_at](lua_State* l) {
        constexpr const char* call = "o:set_name";
        const auto [d, slot] = object_at(l, 1, call);
        if (lua_isnoneornil(l, 2)) {
            d->rename(slot, std::nullopt);
            return 0;
        }
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 2, &size);
        if (size == 0 ||
            !room::letters_within(std::string_view(text, size), room::ceilings::letters))
            return luaL_error(l, "%s: a name is 1 to %d letters (nil: none, not pointed at)", call,
                              room::ceilings::letters);
        d->rename(slot, std::string(text, size));
        return 0;
    });
    method("name", [object_at](lua_State* l) {
        const auto [d, slot] = object_at(l, 1, "o:name");
        if (const auto& name = d->at(slot).record.name)
            lua_pushlstring(l, name->data(), name->size());
        else
            lua_pushnil(l);
        return 1;
    });
    lua_setfield(l, -2, "__index");
    calls.object = luaL_ref(l, LUA_REGISTRYINDEX);

    // The functions of `r`.
    lua_newtable(l);
    const auto fn = [&](const char* name, starspeed::script::host_function f) {
        lua_rawgeti(l, LUA_REGISTRYINDEX, mod.make_function(std::move(f)));
        lua_setfield(l, -2, name);
    };
    fn("object", [room_now](lua_State* l) {
        constexpr const char* call = "r.object";
        auto& now = room_now(l, call);
        auto& d = *now.room;
        if (lua_type(l, 1) == LUA_TSTRING) {
            const char* const id = lua_tostring(l, 1);
            const int slot = d.find(id);
            if (slot < 0)
                return luaL_error(l, "%s: the room has no object \"%s\"", call, id);
            now.playing->push_handle(l, slot, d);
            return 1;
        }
        if (lua_type(l, 1) != LUA_TTABLE)
            return luaL_error(l,
                              "%s: give an object's id, or a table of an object's keys to make "
                              "one (and not r:object: r.object)",
                              call);
        const auto given = json_at(l, 1, call);
        const auto record = room::read_object(given, call, "the object");
        if (!record)
            return luaL_error(l, "%s", record.error().message.c_str());
        const auto made = d.add(*record);
        if (!made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        now.playing->push_handle(l, *made, d);
        return 1;
    });
    fn("wait", [room_now, may_wait](lua_State* l) {
        constexpr const char* call = "r.wait";
        auto& now = room_now(l, call);
        if (!lua_isinteger(l, 1))
            return luaL_error(l,
                              "%s: give a whole number of ticks, from 1 (and not r:wait: "
                              "r.wait)",
                              call);
        const lua_Integer ticks = lua_tointeger(l, 1);
        luaL_argcheck(l, ticks >= 1 && ticks <= room::ceilings::ticks, 1,
                      "a number of ticks from 1 to 2147483647");
        may_wait(now, l, call);
        now.playing->wait_ticks(now.thread, now.room->tick() + ticks);
        return lua_mod::yield(l, 0);
    });
    fn("tick", [room_now](lua_State* l) {
        lua_pushinteger(l, static_cast<lua_Integer>(room_now(l, "r.tick").room->tick()));
        return 1;
    });
    fn("space", [room_now](lua_State* l) {
        const auto& space = room_now(l, "r.space").room->setup().space;
        lua_pushinteger(l, space.width);
        lua_pushinteger(l, space.height);
        return 2;
    });
    fn("random", [room_now](lua_State* l) {
        auto& now = room_now(l, "r.random");
        const lua_Integer below = luaL_checkinteger(l, 1);
        luaL_argcheck(l, below > 0 && below <= 32767, 1, "a number from 1 to 32767");
        lua_pushinteger(l, now.room->random(static_cast<int>(below)));
        return 1;
    });
    fn("thread", [room_now](lua_State* l) {
        constexpr const char* call = "r.thread";
        auto& now = room_now(l, call);
        luaL_checktype(l, 1, LUA_TFUNCTION);
        if (now.playing->thread_count() >= most_threads)
            return luaL_error(l,
                              "%s: a room runs %d threads at once at the most (a technical "
                              "ceiling)",
                              call, static_cast<int>(most_threads));
        now.playing->start_background(l, 1);
        return 0;
    });
    fn("leave", [room_now](lua_State* l) {
        auto& now = room_now(l, "r.leave");
        now.room->leave();
        if (now.plain || now.thread == 0)
            return 0;
        now.playing->wait_never(now.thread);
        return lua_mod::yield(l, 0);
    });
    fn("caption", [room_now](lua_State* l) {
        constexpr const char* call = "r.caption";
        auto& now = room_now(l, call);
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"text", "x", "y", "colour", "align", "ticks"}, call);
        room::caption c;
        const auto text = string_field(l, 1, "text", call);
        if (!text)
            return luaL_error(l, "%s: 'text' is needed", call);
        if (!room::letters_within(*text, room::ceilings::letters))
            return luaL_error(l, "%s: 'text' has more than %d letters", call,
                              room::ceilings::letters);
        c.text = *text;
        c.x = static_cast<int>(whole_field(l, 1, "x", -65536, 65536, call).value_or(0));
        c.y = static_cast<int>(whole_field(l, 1, "y", -65536, 65536, call).value_or(0));
        c.colour = static_cast<int>(whole_field(l, 1, "colour", 0, 255, call).value_or(255));
        const auto align = string_field(l, 1, "align", call).value_or("left");
        if (align != "left" && align != "centre" && align != "right")
            return luaL_error(l, "%s: 'align' must be \"left\", \"centre\" or \"right\"", call);
        c.align = align == "centre"  ? sequence::align::centre
                  : align == "right" ? sequence::align::right
                                     : sequence::align::left;
        const auto ticks = whole_field(l, 1, "ticks", 0, room::ceilings::ticks, call).value_or(0);
        c.until = ticks > 0 ? now.room->tick() + ticks : -1;
        auto made = now.room->add_caption(std::move(c));
        if (!made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        lua_pushinteger(l, static_cast<lua_Integer>(*made));
        return 1;
    });
    fn("clear", [room_now](lua_State* l) {
        auto& now = room_now(l, "r.clear");
        if (lua_isnoneornil(l, 1)) {
            now.room->clear_captions();
            return 0;
        }
        const lua_Integer id = luaL_checkinteger(l, 1);
        now.room->clear_caption(static_cast<std::int64_t>(id));
        return 0;
    });
    // (A name the game has no sound of plays nothing, and the log says so once.)
    const auto cue_known = [st, m, told = std::make_shared<std::set<std::string, std::less<>>>()](
                               std::string_view name) {
        if (!st->data || st->data->cues.find(name) != nullptr)
            return true;
        if (told->emplace(name).second)
            st->runtime.log(m->id(), "the game has no sound called '" + std::string(name) + "'");
        return false;
    };
    fn("sound", [room_now, cue_known](lua_State* l) {
        auto& now = room_now(l, "r.sound");
        const char* const cue = luaL_checkstring(l, 1);
        auto made = now.room->sound(cue_known(cue) ? cue : std::string());
        if (!made)
            return luaL_error(l, "r.sound: %s", made.error().message.c_str());
        lua_pushinteger(l, static_cast<lua_Integer>(*made));
        return 1;
    });
    fn("stop_sound", [room_now](lua_State* l) {
        auto& now = room_now(l, "r.stop_sound");
        const lua_Integer handle = luaL_checkinteger(l, 1);
        const lua_Integer ticks = luaL_optinteger(l, 2, 0);
        luaL_argcheck(l, ticks >= 0 && ticks <= room::ceilings::ticks, 2,
                      "a number of ticks to fade over");
        if (auto stopped = now.room->stop_sound(static_cast<std::int64_t>(handle), ticks); !stopped)
            return luaL_error(l, "r.stop_sound: %s", stopped.error().message.c_str());
        return 0;
    });
    fn("music", [room_now, cue_known](lua_State* l) {
        auto& now = room_now(l, "r.music");
        const char* const cue = luaL_checkstring(l, 1);
        if (std::string_view(cue) == "stop" || cue_known(cue))
            if (auto asked = now.room->music(cue); !asked)
                return luaL_error(l, "r.music: %s", asked.error().message.c_str());
        return 0;
    });
    calls.functions = luaL_ref(l, LUA_REGISTRYINDEX);
}

} // namespace

std::shared_ptr<lua_rooms> make_room_state(lua_runtime& runtime,
                                           std::shared_ptr<hooks::script_requests> requests,
                                           const hooks::game_data* data,
                                           std::weak_ptr<const void> there) {
    return std::make_shared<lua_rooms>(runtime, std::move(requests), data, std::move(there));
}

void forget_rooms(lua_rooms& state, const lua_mod& mod) {
    // (Their functions are let go of in the mod's registry, where its state is still there.)
    for (const auto& [name, room] : state.rooms)
        if (room.mod == &mod && room.mod->state())
            for (const int ref : {room.function, room.on_leave})
                luaL_unref(room.mod->state(), LUA_REGISTRYINDEX, ref);
    std::erase_if(state.rooms, [&](const auto& entry) { return entry.second.mod == &mod; });
    std::erase_if(state.order,
                  [&](const std::string& name) { return !state.rooms.contains(name); });
}

std::unique_ptr<hooks::room_scripts> room_service(std::shared_ptr<lua_rooms> state) {
    return std::make_unique<service>(std::move(state));
}

void give_rooms(const std::shared_ptr<lua_rooms>& state, lua_mod& mod,
                const std::function<void(std::string_view)>& unsettled) {
    give_calls(state, mod);
    lua_rooms* const st = state.get();
    mod.define("room", [st, &mod, unsettled](lua_State* l) {
        unsettled("room");
        constexpr const char* call = "ss.room";
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string name(text, size);
        const bool with_options = lua_type(l, 2) == LUA_TTABLE;
        const int function = with_options ? 3 : 2;
        luaL_checktype(l, function, LUA_TFUNCTION);
        if (!mod.loading())
            return luaL_error(l, "ss.room is for the mod's main chunk");
        if (!room::room_name(name))
            return luaL_error(l,
                              "%s: '%s' is no name of a room (1 to 24 lower case letters, "
                              "digits and '_', starting with a letter)",
                              call, text);
        if (const auto at = st->rooms.find(name); at != st->rooms.end())
            return luaL_error(l, "%s: the room '%s' is registered already (by mod %s)", call, text,
                              at->second.mod->id().c_str());
        registered room;
        room.mod = &mod;
        room.options.set = name;
        if (with_options) {
            only_keys(l, 2, {"set", "music", "music_after", "seed", "leave", "on_leave"}, call);
            room.options.music = string_field(l, 2, "music", call).value_or("keep");
            if (room.options.music.empty())
                return luaL_error(l, "%s: 'music' must be \"keep\", \"silence\" or a cue", call);
            if (st->data && room.options.music != "keep" && room.options.music != "silence" &&
                !st->data->cues.find(room.options.music))
                st->runtime.log(mod.id(), "ss.room: the game has no sound called '" +
                                              room.options.music + "'");
            const auto after = string_field(l, 2, "music_after", call).value_or("keep");
            if (after != "keep" && after != "stop")
                return luaL_error(l, "%s: 'music_after' must be \"keep\" or \"stop\"", call);
            room.options.music_stops_after = after == "stop";
            room.options.seed = whole_field(l, 2, "seed", 0, 2147483647, call).value_or(1);
            const auto leave = string_field(l, 2, "leave", call).value_or("key");
            if (leave != "key" && leave != "script")
                return luaL_error(l, "%s: 'leave' must be \"key\" or \"script\"", call);
            room.options.leave_by_key = leave == "key";
            const int set = field(l, 2, "set");
            if (set == LUA_TBOOLEAN && !lua_toboolean(l, -1))
                room.options.set.reset();
            else if (set == LUA_TSTRING && room::room_name(lua_tostring(l, -1)))
                room.options.set = lua_tostring(l, -1);
            else if (set != LUA_TNIL)
                return luaL_error(l,
                                  "%s: 'set' must be the name of a set file of rooms/, or "
                                  "false for none",
                                  call);
            lua_pop(l, 1);
            const int leaving = field(l, 2, "on_leave");
            if (leaving == LUA_TFUNCTION) {
                room.on_leave = luaL_ref(l, LUA_REGISTRYINDEX);
            } else {
                lua_pop(l, 1);
                if (leaving != LUA_TNIL)
                    return luaL_error(l, "%s: 'on_leave' must be a function", call);
            }
        }
        lua_pushvalue(l, function);
        room.function = luaL_ref(l, LUA_REGISTRYINDEX);
        st->rooms.emplace(name, room);
        st->order.push_back(name);
        return 0;
    });
    mod.define("room_open", [st, &mod, unsettled](lua_State* l) {
        unsettled("room_open");
        constexpr const char* call = "ss.room_open";
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string name(text, size);
        if (mod.loading())
            return luaL_error(l, "a request is not for the mod's main chunk");
        if (!st->rooms.contains(name))
            return luaL_error(l, "%s: there is no room '%s'", call, text);
        hooks::script_request request;
        request.what = hooks::script_request::kind::room;
        request.name = name;
        request.mod = mod.id();
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            request.texts["arguments"] = json_at(l, 2, call).dump();
        }
        st->requests->ask(std::move(request));
        return 0;
    });
}

} // namespace starspeed::games::script
