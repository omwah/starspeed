// A Lua mod's rooms (see the header).
#include "games/wide/script/lua_room.h"

#include "core/words.h"
#include "games/common/hooks/hook_points.h"
#include "games/common/script/lua_store.h"
#include "games/common/script/lua_values.h"
#include "games/common/sequence/front_json.h"
#include "games/wide/room/room_script.h"
#include "games/wide/room/room_state.h"
#include "games/wide/scene3d/scene3d_hold.h"
#include "games/wide/script/lua_args.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "script/lua_fail.h"

#include <algorithm>
#include <cstdint>
#include <lauxlib.h>
#include <lua.h>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace starspeed::games::script {

using args::colour_field;
using args::field;
using args::flag_field;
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
    int function = LUA_NOREF, on_leave = LUA_NOREF, skip = LUA_NOREF;
    room::room_options options;
};

/// What a mod's rooms call through: the functions of `r`, and the metatable of an object's handle.
struct mod_calls {
    int functions = LUA_NOREF;
    int object = LUA_NOREF;
};

/// The furthest a shape of a face is taken either way, in per cent.
constexpr lua_Integer most_shape_level = 100000;

/// The easing the table at `index` names in `ease` (evenly, where it names none).
scene3d::ease ease_of(lua_State* l, int index, const char* call) {
    const auto named = string_field(l, index, "ease", call);
    if (!named)
        return scene3d::ease::linear;
    const auto e = scene3d::ease_named(*named);
    if (!e)
        starspeed::script::lua_fail(l, "lua_scene3d.ease_must_linear_out_out", {call});
    return *e;
}

/// The text at `index` of `l` (a string), refused before it is copied where it is longer than a
/// text may be: of 1 (or, where `empty` may be, 0) to the ceiling of letters and bytes. `what`
/// names it in the error.
std::string text_at(lua_State* l, int index, const char* call, const std::string& what,
                    bool empty = false) {
    std::size_t size = 0;
    const char* const text =
        lua_type(l, index) == LUA_TSTRING ? lua_tolstring(l, index, &size) : nullptr;
    if (!text)
        starspeed::script::lua_fail(l, "lua_room.must_words", {call, what.c_str()});
    if ((size == 0 && !empty) || size > static_cast<std::size_t>(room::ceilings::text_bytes) ||
        !room::letters_within(std::string_view(text, size), room::ceilings::letters))
        starspeed::script::lua_fail(
            l, "lua_room.must_technical_ceiling",
            {call, what.c_str(), empty ? "0" : "1", room::text_ceiling().c_str()});
    return std::string(text, size);
}

constexpr const char* no_game_random = "lua_room.no_game_random";

class lua_playing;

} // namespace

struct lua_rooms {
    lua_runtime& runtime;
    std::shared_ptr<hooks::script_requests> requests;
    const hooks::game_data* data = nullptr;
    std::weak_ptr<const void> there;
    std::map<std::string, registered, std::less<>> rooms;
    std::vector<std::string> order; ///< the names, as they were registered
    /// What `room_add` adds to a room's playing, by the room's name, in the order added.
    std::map<std::string, std::vector<std::pair<lua_mod*, int>>, std::less<>> added;
    std::map<lua_mod*, mod_calls> calls;
    /// The actions each mod registered for its rooms (their whole names).
    std::map<const lua_mod*, std::set<std::string, std::less<>>> actions;
    /// The actions of conversations each mod registered (`ss.action`), by their whole names: their
    /// functions, in the order registered.
    std::map<lua_mod*, std::map<std::string, std::vector<int>, std::less<>>> talk_actions;
    /// The game's variables (null: no game is being played).
    std::function<hooks::variable_map*()> variables;
    /// The place of the system the ship is at (none: no game is being played).
    std::function<std::optional<int>()> ship_system;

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
            starspeed::script::lua_fail(l, "lua_room.room_being_played", {call});
        return now;
    }
};

namespace {

/// While one lives, the room `now` is the one being run.
class running_scope {
public:
    running_scope(lua_rooms& state, lua_rooms::running now)
        : state_(state), before_(std::exchange(state.now, now)),
          refusal_(state.runtime, core::tr(no_game_random).c_str()) {}
    ~running_scope() { state_.now = before_; }
    running_scope(const running_scope&) = delete;
    running_scope& operator=(const running_scope&) = delete;

private:
    lua_rooms& state_;
    lua_rooms::running before_;
    lua_runtime::random_refusal refusal_;
};

/// While one lives, a script's function that is called for a talk of the room may use the room's
/// calls. (The game's own random numbers are not refused it: it is no function of the room's.)
class lent_room {
public:
    lent_room(std::shared_ptr<lua_rooms> state, lua_rooms::running now)
        : state_(std::move(state)), before_(std::exchange(state_->now, now)) {}
    ~lent_room() { state_->now = before_; }
    lent_room(const lent_room&) = delete;
    lent_room& operator=(const lent_room&) = delete;

private:
    std::shared_ptr<lua_rooms> state_;
    lua_rooms::running before_;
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
        enum class wait {
            none,
            ticks,
            tag,
            line,
            choice,
            talk,
            walk,
            trade,
            looks,
            visit
        } waits = wait::none;
        std::int64_t until = 0;  ///< ticks: the tick it goes on at
        int object = -1;         ///< tag: the object whose tag it waits to end
        std::uint64_t ends = 0;  ///< and how often the tag had ended when it began to wait
        std::int64_t line = 0;   ///< line: the words it waits to go
        int choice = 0;          ///< choice: the serial of the choice it waits on
        std::uint64_t talk = 0;  ///< talk: the serial of the talk it waits to end
        std::int64_t walk = 0;   ///< walk: the walk it waits to end
        std::uint64_t trade = 0; ///< trade: the serial of the trade page it waits to close
        std::uint64_t looks = 0; ///< looks: the serial of the page of looks it waits to close
        std::uint64_t visit = 0; ///< visit: the serial of the visit it waits to end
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
        for (const auto& [action, function] : keys_)
            luaL_unref(l, LUA_REGISTRYINDEX, function);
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
            return fail(core::tr("lua_room.tables_could_not_made"));
        lua_State* const l = room_.mod->state();
        // (What was added to the room runs first, so that the room's own function has the last
        // word on an object's handlers.)
        if (const auto more = state_->added.find(name_); more != state_->added.end())
            for (const auto& [mod, function] : more->second) {
                if (mod != room_.mod) {
                    state_->runtime.log(mod->id(),
                                        core::tr("lua_room.ss_room_add_room_another", {name_}));
                    continue;
                }
                thread first;
                first.blocking = true;
                lua_rawgeti(l, LUA_REGISTRYINDEX, function);
                first.function = luaL_ref(l, LUA_REGISTRYINDEX);
                first.arguments = {copy_ref(l, r_), copy_ref(l, args_)};
                threads_.push_back(std::move(first));
            }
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

    std::vector<std::string> keys() const override {
        std::vector<std::string> out;
        for (const auto& [action, function] : keys_)
            out.push_back(action);
        return out;
    }

    state key(room::director& d, std::string_view name) override {
        if (!usable())
            return state::failed;
        const auto at = std::ranges::find(keys_, name, &std::pair<std::string, int>::first);
        if (blocking() || at == keys_.end())
            return state::running;
        thread t;
        t.blocking = true;
        t.function = copy_ref(room_.mod->state(), at->second);
        t.arguments = {copy_ref(room_.mod->state(), r_)};
        threads_.push_back(std::move(t));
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

    state traded(room::director& d, int index, std::string_view what, int deals) override {
        if (!usable())
            return state::failed;
        if (!handled(index, d))
            return state::running;
        lua_State* const l = room_.mod->state();
        push_handle(l, index, d);
        lua_pushliteral(l, "on_trade");
        if (lua_rawget(l, -2) != LUA_TFUNCTION) {
            lua_pop(l, 2);
            return state::running;
        }
        lua_insert(l, -2); // (the function, then the handle)
        lua_pushlstring(l, what.data(), what.size());
        lua_pushinteger(l, deals);
        return plain_call(3, "on_trade", d) ? state::running : state::failed;
    }

    std::shared_ptr<void> lend(room::director& d) override {
        if (!usable())
            return nullptr;
        return std::make_shared<lent_room>(
            state_, lua_rooms::running{&d, room_.mod, this, serial_, true, 0});
    }

    bool blocking() const override {
        return std::ranges::any_of(threads_, [](const thread& t) { return t.blocking && !t.over; });
    }

    state skip(room::director& d) override {
        if (!usable() || !make_tables())
            return state::failed;
        if (room_.skip == LUA_NOREF)
            return state::running;
        lua_State* const l = room_.mod->state();
        lua_rawgeti(l, LUA_REGISTRYINDEX, room_.skip);
        lua_rawgeti(l, LUA_REGISTRYINDEX, r_);
        lua_rawgeti(l, LUA_REGISTRYINDEX, args_);
        return plain_call(2, "skip", d) ? state::running : state::failed;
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
    /// The thread being run waits for words to go, for a choice's answer, or for a talk to end.
    void wait_line(std::size_t at, std::int64_t line) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::line;
        t.line = line;
    }
    void wait_choice(std::size_t at, int serial) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::choice;
        t.choice = serial;
    }
    void wait_talk(std::size_t at, std::uint64_t serial) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::talk;
        t.talk = serial;
    }
    void wait_trade(std::size_t at, std::uint64_t serial) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::trade;
        t.trade = serial;
    }
    void wait_visit(std::size_t at, std::uint64_t serial) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::visit;
        t.visit = serial;
    }
    void wait_looks(std::size_t at, std::uint64_t serial) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::looks;
        t.looks = serial;
    }
    void wait_walk(std::size_t at, std::int64_t walk) {
        auto& t = threads_[at - 1];
        t.waits = thread::wait::walk;
        t.walk = walk;
    }
    /// Whether the thread being run (from 1) blocks.
    bool blocks(std::size_t at) const { return at >= 1 && threads_[at - 1].blocking; }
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
    /// The function at `index` of `l` is what the key of `action` runs from now on, in place of the
    /// one before (nil: nothing).
    void on_key(lua_State* l, int index, const std::string& action) {
        const auto at = std::ranges::find(keys_, action, &std::pair<std::string, int>::first);
        const bool there = at != keys_.end();
        if (lua_isnoneornil(l, index)) {
            if (there) {
                luaL_unref(l, LUA_REGISTRYINDEX, at->second);
                keys_.erase(at);
            }
            return;
        }
        // (The new one is kept before the old is let go: keeping it raises an error where the mod's
        // memory is spent.)
        lua_pushvalue(l, index);
        const int function = luaL_ref(l, LUA_REGISTRYINDEX);
        if (there)
            luaL_unref(l, LUA_REGISTRYINDEX, std::exchange(at->second, function));
        else
            keys_.emplace_back(action, function);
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
            error_ = core::tr("lua_room.scripts_gone");
            return false;
        }
        if (!room_.mod->active()) {
            error_ = core::tr("lua_room.mod_switched_off", {room_.mod->id()});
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
        case thread::wait::line:
            return !d.line_up(t.line);
        case thread::wait::choice:
            return !d.choice() || d.choice()->serial != t.choice;
        case thread::wait::talk:
            return d.talk_over(t.talk);
        case thread::wait::walk:
            return !d.walk_up(t.walk);
        case thread::wait::trade:
            return d.trade_over(t.trade);
        case thread::wait::looks:
            return d.looks_over(t.looks);
        case thread::wait::visit:
            return d.visit_over(t.visit);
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
        // (What the wait gives back: whether the words were skipped, or the answer taken.)
        int given = 0;
        switch (std::exchange(threads_[at].waits, thread::wait::none)) {
        case thread::wait::line:
            lua_pushboolean(l, d.take_line_end(threads_[at].line).value_or(false) ? 1 : 0);
            given = 1;
            break;
        case thread::wait::choice:
            if (const auto answer = d.take_answer(threads_[at].choice))
                lua_pushinteger(l, *answer);
            else
                lua_pushnil(l);
            given = 1;
            break;
        case thread::wait::walk:
            lua_pushboolean(l,
                            d.take_walk_end(threads_[at].walk) == room::walk_end::arrived ? 1 : 0);
            given = 1;
            break;
        case thread::wait::trade:
            lua_pushinteger(l, d.deals_of(threads_[at].trade));
            given = 1;
            break;
        case thread::wait::looks:
            lua_pushboolean(l, d.looks_changed(threads_[at].looks) ? 1 : 0);
            given = 1;
            break;
        default:
            break;
        }
        auto ran = mod.resume(threads_[at].id, given);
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
    /// call's worth for all of them in a tick, where the game or the tool sets a limit.
    std::uint64_t spent_ = 0;
    std::int64_t spent_tick_ = -1;
    /// What the script's keys run (`r.on_key`), each in the registry, in the order asked for.
    std::vector<std::pair<std::string, int>> keys_;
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

    bool played_by_keys(const std::function<std::string(const std::string&)>& read) const override {
        return std::ranges::any_of(state_->rooms, [&](const auto& one) {
            const auto& set = one.second.options.set;
            const auto doc = nlohmann::json::parse(set ? read(room::set_path(*set)) : std::string(),
                                                   nullptr, false);
            return doc.is_object() && doc.contains("arrows") && doc["arrows"] == "play";
        });
    }

    std::vector<std::string> actions(std::string_view mod) const override {
        std::vector<std::string> out;
        if (state_->there.expired())
            return out;
        for (const auto& [held, named] : state_->talk_actions)
            if (held->id() == mod)
                for (const auto& [name, functions] : named)
                    out.push_back(name);
        return out;
    }

    std::string mod_of(std::string_view name) const override {
        const auto at = state_->rooms.find(name);
        return at == state_->rooms.end() || state_->there.expired() ? std::string()
                                                                    : at->second.mod->id();
    }

    std::shared_ptr<room::room_script> play(std::string_view name, const std::string& arguments,
                                            std::string& why) override {
        if (state_->there.expired()) {
            why = core::tr("lua_room.scripts_gone");
            return nullptr;
        }
        const auto at = state_->rooms.find(name);
        if (at == state_->rooms.end()) {
            why = core::tr("lua_room.no_script_registered_room_called", {std::string(name)});
            return nullptr;
        }
        if (!at->second.mod->active()) {
            why = core::tr("lua_room.script_room_mod_switched_off",
                           {std::string(name), at->second.mod->id()});
            return nullptr;
        }
        nlohmann::json given = nlohmann::json::object();
        if (!arguments.empty()) {
            try {
                given = nlohmann::json::parse(arguments);
            } catch (const nlohmann::json::exception&) {
                why = core::tr("lua_room.arguments_not_json");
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
            starspeed::script::lua_fail(l, "lua_room.objects_handle_wanted_r_object",
                                        {call, std::string_view(call).substr(2).data()});
        const auto serial = whole_field(l, index, "room", 0, INT64_MAX, call);
        if (!serial || static_cast<std::uint64_t>(*serial) != now.serial)
            starspeed::script::lua_fail(l, "lua_room.object_another_room_room_entered", {call});
        const auto id = string_field(l, index, "id", call).value_or("");
        const int slot = now.room->find(id);
        if (slot < 0)
            starspeed::script::lua_fail(l, "lua_room.room_has_no_object", {call, id.c_str()});
        return {now.room, slot};
    };
    const auto may_wait = [](lua_rooms::running& now, lua_State* l, const char* call) {
        if (now.plain || now.thread == 0)
            starspeed::script::lua_fail(l, "lua_room.on_frame_on_leave_skip", {call});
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
            return starspeed::script::lua_fail(l, "lua_room.object_has_no_sprite_play", {call});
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
            return starspeed::script::lua_fail(
                l, "lua_room.place_two_whole_numbers_from",
                {call, -room::ceilings::place, room::ceilings::place});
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
        auto name = text_at(l, 2, call, core::tr("lua_room.name_nil_none_not_pointed"));
        // (A name is kept in a saved game, which holds UTF-8 text alone.)
        if (!room::utf8_text(name))
            return starspeed::script::lua_fail(l, "lua_room.name_must_utf_8_text", {call});
        d->rename(slot, std::move(name));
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
    // ---- the calls of an object that is a 3D model
    method("express", [object_at](lua_State* l) {
        constexpr const char* call = "o:express";
        const auto [d, slot] = object_at(l, 1, call);
        std::string look;
        if (lua_type(l, 2) == LUA_TSTRING && lua_rawlen(l, 2) > 0)
            look = lua_tostring(l, 2);
        else if (lua_type(l, 2) != LUA_TBOOLEAN || lua_toboolean(l, 2))
            return starspeed::script::lua_fail(l, "lua_room.express_name_or_false", {call});
        int level = 100;
        std::int64_t ticks = 0;
        auto ease = scene3d::ease::linear;
        if (!lua_isnoneornil(l, 3)) {
            luaL_checktype(l, 3, LUA_TTABLE);
            only_keys(l, 3, {"level", "ticks", "ease"}, call);
            level = static_cast<int>(
                whole_field(l, 3, "level", -most_shape_level, most_shape_level, call)
                    .value_or(100));
            ticks = whole_field(l, 3, "ticks", 0, room::ceilings::ticks, call).value_or(0);
            ease = ease_of(l, 3, call);
        }
        if (const auto shown = d->express(slot, look, level, ticks, ease); !shown)
            return luaL_error(l, "%s: %s", call, shown.error().message.c_str());
        return 0;
    });
    method("shape", [object_at](lua_State* l) {
        constexpr const char* call = "o:shape";
        const auto [d, slot] = object_at(l, 1, call);
        const std::string shape = luaL_checkstring(l, 2);
        const lua_Integer level = luaL_checkinteger(l, 3);
        if (level < -most_shape_level || level > most_shape_level)
            return starspeed::script::lua_fail(l, "lua_room.shape_level", {call});
        std::int64_t ticks = 0;
        auto ease = scene3d::ease::linear;
        if (!lua_isnoneornil(l, 4)) {
            luaL_checktype(l, 4, LUA_TTABLE);
            only_keys(l, 4, {"ticks", "ease"}, call);
            ticks = whole_field(l, 4, "ticks", 0, room::ceilings::ticks, call).value_or(0);
            ease = ease_of(l, 4, call);
        }
        if (const auto taken = d->shape(slot, shape, static_cast<int>(level), ticks, ease); !taken)
            return luaL_error(l, "%s: %s", call, taken.error().message.c_str());
        return 0;
    });
    method("turn", [object_at](lua_State* l) {
        constexpr const char* call = "o:turn";
        const auto [d, slot] = object_at(l, 1, call);
        if (!lua_isinteger(l, 2) || lua_tointeger(l, 2) < -360 || lua_tointeger(l, 2) > 360)
            return starspeed::script::lua_fail(l, "lua_room.turn_degrees", {call});
        if (const auto done = d->turn(slot, static_cast<int>(lua_tointeger(l, 2))); !done)
            return luaL_error(l, "%s: %s", call, done.error().message.c_str());
        return 0;
    });
    method("held", [object_at](lua_State* l) {
        constexpr const char* call = "o:held";
        const auto [d, slot] = object_at(l, 1, call);
        if (lua_gettop(l) == 1) { // (asked, and not told)
            if (const int by = d->holder_of(slot); by >= 0)
                lua_pushstring(l, d->at(by).record.id.c_str());
            else
                lua_pushnil(l);
            return 1;
        }
        if (lua_type(l, 2) == LUA_TBOOLEAN && !lua_toboolean(l, 2)) {
            d->let_go_of(slot);
            return 0;
        }
        if (!lua_istable(l, 2))
            return starspeed::script::lua_fail(l, "lua_room.held_table_or_false", {call});
        only_keys(l, 2, {"by", "part", "offset", "turn"}, call);
        // (Who holds it: a handle, or an id.)
        nlohmann::json given = nlohmann::json::object();
        if (field(l, 2, "by") == LUA_TTABLE)
            given["by"] = d->at(object_at(l, -1, call).second).record.id;
        else if (lua_type(l, -1) == LUA_TSTRING)
            given["by"] = lua_tostring(l, -1);
        lua_pop(l, 1);
        for (const char* key : {"part", "offset", "turn"}) {
            if (field(l, 2, key) != LUA_TNIL)
                given[key] = json_at(l, -1, call);
            lua_pop(l, 1);
        }
        const auto order = scene3d::read_hold(given, call);
        if (!order)
            return luaL_error(l, "%s", order.error().message.c_str());
        if (const auto done = d->hold(slot, *order); !done)
            return luaL_error(l, "%s: %s", call, done.error().message.c_str());
        return 0;
    });
    // An actor's calls (an object that is no actor raises an error naming the call).
    const auto actor_at = [object_at](lua_State* l, int index, const char* call) {
        const auto [d, slot] = object_at(l, index, call);
        if (!d->is_actor(slot))
            starspeed::script::lua_fail(l, "lua_room.object_no_actor",
                                        {call, d->at(slot).record.id.c_str()});
        return std::pair{d, slot};
    };
    // A place a call is given at `index`: two whole numbers (taking two places), or an object's
    // handle or id (its `walk_to` where `walking` and it has one, else its place). Answers the
    // place and how many arguments it took.
    const auto place_at = [object_at, room_now](lua_State* l, int index, const char* call,
                                                bool walking) {
        auto& now = room_now(l, call);
        if (lua_isinteger(l, index)) {
            const lua_Integer x = lua_tointeger(l, index);
            if (!lua_isinteger(l, index + 1))
                starspeed::script::lua_fail(l, "lua_room.place_two_whole_numbers_x", {call});
            const lua_Integer y = lua_tointeger(l, index + 1);
            if (x < -room::ceilings::place || x > room::ceilings::place ||
                y < -room::ceilings::place || y > room::ceilings::place)
                starspeed::script::lua_fail(l, "lua_room.place_two_whole_numbers_from",
                                            {call, -room::ceilings::place, room::ceilings::place});
            return std::tuple{static_cast<int>(x), static_cast<int>(y), 2};
        }
        int slot = -1;
        if (lua_type(l, index) == LUA_TSTRING) {
            slot = now.room->find(lua_tostring(l, index));
            if (slot < 0)
                starspeed::script::lua_fail(l, "lua_room.room_has_no_object",
                                            {call, lua_tostring(l, index)});
        } else if (lua_istable(l, index)) {
            slot = object_at(l, index, call).second;
        } else {
            starspeed::script::lua_fail(l, "lua_room.give_place_x_y_objects", {call});
        }
        const auto& r = now.room->at(slot).record;
        if (walking && r.walk_to)
            return std::tuple{r.walk_to->first, r.walk_to->second, 1};
        if (!walking) {
            // (Toward the middle of its area, where it has one.)
            if (const auto b = now.room->bounds(slot))
                return std::tuple{b->x + b->w / 2, b->y + b->h / 2, 1};
        }
        return std::tuple{r.x, r.y, 1};
    };
    method("walk_to", [actor_at, place_at, room_now, may_wait](lua_State* l) {
        constexpr const char* call = "a:walk_to";
        const auto [d, slot] = actor_at(l, 1, call);
        const auto [x, y, took] = place_at(l, 2, call, true);
        bool wait = true;
        const int options = 2 + took;
        if (!lua_isnoneornil(l, options)) {
            luaL_checktype(l, options, LUA_TTABLE);
            only_keys(l, options, {"wait"}, call);
            wait = flag_field(l, options, "wait", call).value_or(true);
        }
        auto& now = room_now(l, call);
        if (wait)
            may_wait(now, l, call);
        auto walk = d->walk(slot, x, y, wait);
        if (!walk)
            return luaL_error(l, "%s: %s", call, walk.error().message.c_str());
        if (!wait)
            return 0;
        now.playing->wait_walk(now.thread, *walk);
        return lua_mod::yield(l, 0);
    });
    method("stop", [actor_at](lua_State* l) {
        const auto [d, slot] = actor_at(l, 1, "a:stop");
        d->stop(slot);
        return 0;
    });
    method("moving", [actor_at](lua_State* l) {
        const auto [d, slot] = actor_at(l, 1, "a:moving");
        lua_pushboolean(l, d->moving(slot) ? 1 : 0);
        return 1;
    });
    method("face", [actor_at, place_at](lua_State* l) {
        constexpr const char* call = "a:face";
        const auto [d, slot] = actor_at(l, 1, call);
        if (lua_type(l, 2) == LUA_TSTRING) {
            if (const auto way = room::facing_of(lua_tostring(l, 2)); way) {
                d->face(slot, *way);
                return 0;
            }
            // (Else the id of an object to face.)
            if (d->find(lua_tostring(l, 2)) < 0)
                return starspeed::script::lua_fail(l, "lua_room.neither_way_s_sw_w",
                                                   {call, lua_tostring(l, 2)});
        }
        const auto [x, y, took] = place_at(l, 2, call, false);
        static_cast<void>(took);
        d->face_toward(slot, x, y);
        return 0;
    });
    method("dress", [actor_at](lua_State* l) {
        constexpr const char* call = "a:dress";
        const auto [d, slot] = actor_at(l, 1, call);
        const auto costume = text_at(l, 2, call, core::tr("lua_room.costume_sprite_sprites"));
        if (!sequence::plain_name(costume) && !room::names_model(costume))
            return starspeed::script::lua_fail(l, "lua_room.costume_name_sprite_sprites_made",
                                               {call});
        if (auto done = d->dress(slot, costume); !done)
            return luaL_error(l, "%s: %s", call, done.error().message.c_str());
        return 0;
    });
    method("keep_ground", [actor_at](lua_State* l) {
        constexpr const char* call = "a:keep_ground";
        const auto [d, slot] = actor_at(l, 1, call);
        int half[2] = {};
        for (int k = 0; k < 2; ++k) {
            if (!lua_isinteger(l, 2 + k) || lua_tointeger(l, 2 + k) < 0 ||
                lua_tointeger(l, 2 + k) > 4096)
                return starspeed::script::lua_fail(l, "lua_room.how_far_across_how_far", {call});
            half[k] = static_cast<int>(lua_tointeger(l, 2 + k));
        }
        d->keep_ground(slot, half[0], half[1]);
        return 0;
    });
    method("raise", [actor_at](lua_State* l) {
        constexpr const char* call = "a:raise";
        const auto [d, slot] = actor_at(l, 1, call);
        if (!lua_isinteger(l, 2) || lua_tointeger(l, 2) < -4096 || lua_tointeger(l, 2) > 4096)
            return starspeed::script::lua_fail(l, "lua_room.how_far_up_drawn_must", {call});
        d->raise(slot, static_cast<int>(lua_tointeger(l, 2)));
        return 0;
    });
    method("facing", [actor_at](lua_State* l) {
        const auto [d, slot] = actor_at(l, 1, "a:facing");
        const auto name = room::facing_name(d->at(slot).faces);
        lua_pushlstring(l, name.data(), name.size());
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
                return starspeed::script::lua_fail(l, "lua_room.room_has_no_object", {call, id});
            now.playing->push_handle(l, slot, d);
            return 1;
        }
        if (lua_type(l, 1) != LUA_TTABLE)
            return starspeed::script::lua_fail(l, "lua_room.give_objects_id_table_objects", {call});
        const auto given = json_at(l, 1, call);
        const auto record = room::read_object(given, call, core::tr("lua_room.object"));
        if (!record)
            return luaL_error(l, "%s", record.error().message.c_str());
        const auto made = d.add(*record);
        if (!made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        now.playing->push_handle(l, *made, d);
        return 1;
    });
    fn("actor", [room_now](lua_State* l) {
        constexpr const char* call = "r.actor";
        auto& now = room_now(l, call);
        auto& d = *now.room;
        if (lua_type(l, 1) == LUA_TSTRING) {
            const char* const id = lua_tostring(l, 1);
            const int slot = d.find(id);
            if (slot < 0 || !d.is_actor(slot))
                return starspeed::script::lua_fail(l, "lua_room.room_has_no_actor", {call, id});
            now.playing->push_handle(l, slot, d);
            return 1;
        }
        if (lua_type(l, 1) != LUA_TTABLE)
            return starspeed::script::lua_fail(l, "lua_room.give_actors_id_table_actors", {call});
        const auto given = json_at(l, 1, call);
        const auto record = room::read_actor(given, call, core::tr("lua_room.actor"));
        if (!record)
            return luaL_error(l, "%s", record.error().message.c_str());
        const auto made = d.add(*record);
        if (!made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        now.playing->push_handle(l, *made, d);
        return 1;
    });
    fn("player", [room_now](lua_State* l) {
        auto& now = room_now(l, "r.player");
        const int slot = now.room->player();
        if (slot < 0)
            lua_pushnil(l);
        else
            now.playing->push_handle(l, slot, *now.room);
        return 1;
    });
    fn("wait", [room_now, may_wait](lua_State* l) {
        constexpr const char* call = "r.wait";
        auto& now = room_now(l, call);
        if (!lua_isinteger(l, 1))
            return starspeed::script::lua_fail(l, "lua_room.give_whole_number_ticks_from", {call});
        const lua_Integer ticks = lua_tointeger(l, 1);
        luaL_argcheck(l, ticks >= 1 && ticks <= room::ceilings::ticks, 1,
                      core::tr("lua_room.number_ticks_from_1_2147483647").c_str());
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
        luaL_argcheck(l, below > 0 && below <= 32767, 1,
                      core::tr("lua_room.number_from_1_32767").c_str());
        lua_pushinteger(l, now.room->random(static_cast<int>(below)));
        return 1;
    });
    fn("lamp", [room_now](lua_State* l) {
        constexpr const char* call = "r.lamp";
        auto& now = room_now(l, call);
        if (lua_type(l, 1) != LUA_TSTRING)
            return starspeed::script::lua_fail(l, "lua_room.lamp_id_must_be_text", {call});
        const char* const id = lua_tostring(l, 1);
        if (!lua_isinteger(l, 2) || lua_tointeger(l, 2) < 0 || lua_tointeger(l, 2) > 100)
            return starspeed::script::lua_fail(l, "lua_room.lamp_level_must_be", {call});
        if (!now.room->turn_lamp(id, static_cast<int>(lua_tointeger(l, 2))))
            return starspeed::script::lua_fail(l, "lua_room.room_has_no_lamp", {call, id});
        return 0;
    });
    fn("thread", [room_now](lua_State* l) {
        constexpr const char* call = "r.thread";
        auto& now = room_now(l, call);
        luaL_checktype(l, 1, LUA_TFUNCTION);
        if (now.playing->thread_count() >= most_threads)
            return starspeed::script::lua_fail(l, "lua_room.room_runs_threads_once_most",
                                               {call, static_cast<int>(most_threads)});
        now.playing->start_background(l, 1);
        return 0;
    });
    fn("on_key", [st, room_now](lua_State* l) {
        constexpr const char* call = "r.on_key";
        auto& now = room_now(l, call);
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        if (!lua_isnoneornil(l, 2))
            luaL_checktype(l, 2, LUA_TFUNCTION);
        const std::string own = "mod." + now.mod->id() + ".";
        std::string name(text, size);
        if (!name.starts_with(own))
            name = own + name;
        const auto known = st->actions.find(now.mod);
        if (known == st->actions.end() || !known->second.contains(name))
            return starspeed::script::lua_fail(l, "lua_room.on_key_no_action",
                                               {call, text, name.c_str()});
        now.playing->on_key(l, 2, name);
        return 0;
    });
    fn("down", [st, room_now](lua_State* l) {
        constexpr const char* call = "r.down";
        auto& now = room_now(l, call);
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        std::string name(text, size);
        if (std::ranges::find(room::keys_told, name) == room::keys_told.end()) {
            const std::string own = "mod." + now.mod->id() + ".";
            if (!name.starts_with(own))
                name = own + name;
            const auto known = st->actions.find(now.mod);
            if (known == st->actions.end() || !known->second.contains(name))
                return starspeed::script::lua_fail(l, "lua_room.down_no_action",
                                                   {call, text, name.c_str()});
        }
        lua_pushboolean(l, now.room->down(name) ? 1 : 0);
        return 1;
    });
    fn("arrows", [room_now](lua_State* l) {
        constexpr const char* call = "r.arrows";
        auto& now = room_now(l, call);
        const std::string_view whose =
            lua_type(l, 1) == LUA_TSTRING ? lua_tostring(l, 1) : std::string_view();
        if (whose != "script" && whose != "room")
            return starspeed::script::lua_fail(l, "lua_room.arrows_script_or_room", {call});
        now.room->give_arrows(whose == "script");
        return 0;
    });
    fn("point", [room_now, object_at](lua_State* l) {
        constexpr const char* call = "r.point";
        auto& d = *room_now(l, call).room;
        if (lua_isnoneornil(l, 1)) {
            d.point_at(-1);
            return 0;
        }
        if (lua_type(l, 1) != LUA_TSTRING) {
            d.point_at(object_at(l, 1, call).second);
            return 0;
        }
        const int slot = d.find(lua_tostring(l, 1));
        if (slot < 0)
            return starspeed::script::lua_fail(l, "lua_room.room_has_no_object",
                                               {call, lua_tostring(l, 1)});
        d.point_at(slot);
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
    // The room a call names, with the entry and the arguments its table gives.
    const auto room_asked = [st](lua_State* l, const lua_rooms::running& now, const char* call) {
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        room::going_on next{std::string(text, size), {}, {}};
        if (!st->rooms.contains(next.room))
            starspeed::script::lua_fail(l, "lua_room.there_no_room", {call, next.room.c_str()});
        if (now.room->leaving())
            starspeed::script::lua_fail(l, "lua_room.room_being_left_already", {call});
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            only_keys(l, 2, {"entry", "args"}, call);
            if (const auto entry = string_field(l, 2, "entry", call)) {
                if (!room::room_name(*entry))
                    starspeed::script::lua_fail(l, "lua_room.entry_must_name_entry_room", {call});
                next.entry = *entry;
            }
            if (field(l, 2, "args") != LUA_TNIL) {
                luaL_checktype(l, -1, LUA_TTABLE);
                next.args = json_at(l, -1, call).dump();
            }
            lua_pop(l, 1);
        }
        return next;
    };
    fn("visit", [room_now, room_asked, may_wait](lua_State* l) {
        constexpr const char* call = "r.visit";
        auto& now = room_now(l, call);
        auto& d = *now.room;
        may_wait(now, l, call);
        if (!now.playing->blocks(now.thread))
            return starspeed::script::lua_fail(l, "lua_room.rooms_function_on_click_thread",
                                               {call});
        if (d.choice())
            return starspeed::script::lua_fail(l, "lua_room.choice_up", {call});
        now.playing->wait_visit(now.thread, d.ask_visit(room_asked(l, now, call)));
        return lua_mod::yield(l, 0);
    });
    fn("go_to", [room_now, room_asked](lua_State* l) {
        constexpr const char* call = "r.go_to";
        auto& now = room_now(l, call);
        now.room->go_to(room_asked(l, now, call));
        if (now.plain || now.thread == 0)
            return 0;
        now.playing->wait_never(now.thread);
        return lua_mod::yield(l, 0);
    });
    fn("hold", [room_now](lua_State* l) {
        constexpr const char* call = "r.hold";
        auto& now = room_now(l, call);
        if (lua_isnoneornil(l, 1)) {
            now.room->hold({});
        } else if (lua_isboolean(l, 1) && !lua_toboolean(l, 1)) {
            now.room->let_go();
        } else if (lua_type(l, 1) == LUA_TSTRING) {
            now.room->hold(text_at(l, 1, call, core::tr("lua_room.skip_hint")));
        } else {
            return starspeed::script::lua_fail(l, "lua_room.takes_words_skip_hint_s", {call});
        }
        return 0;
    });
    fn("skipped", [room_now](lua_State* l) {
        lua_pushboolean(l, room_now(l, "r.skipped").room->skipped() ? 1 : 0);
        return 1;
    });
    fn("entry", [room_now](lua_State* l) {
        const auto& entry = room_now(l, "r.entry").room->entry();
        if (entry.empty())
            lua_pushnil(l);
        else
            lua_pushlstring(l, entry.data(), entry.size());
        return 1;
    });
    fn("loaded", [room_now](lua_State* l) {
        lua_pushboolean(l, room_now(l, "r.loaded").room->restored() ? 1 : 0);
        return 1;
    });
    // (A room's variables: the game's `room.<room>.<name>`, whole numbers.)
    const auto room_variable =
        [st](lua_State* l, lua_rooms::running& now,
             const char* call) -> std::pair<hooks::variable_map*, std::string> {
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string name(text, size);
        if (!room::room_name(name))
            starspeed::script::lua_fail(l, "lua_room.rooms_variable_named_1_24", {call});
        auto* const values = st->variables ? st->variables() : nullptr;
        if (!values)
            starspeed::script::lua_fail(l, "lua_room.no_game_being_played", {call});
        return {values, room::room_variable(now.playing->name(), name)};
    };
    fn("var", [room_now, room_variable](lua_State* l) {
        auto& now = room_now(l, "r.var");
        const auto [values, name] = room_variable(l, now, "r.var");
        const auto at = values->find(name);
        lua_pushinteger(l, at == values->end() ? 0 : at->second);
        return 1;
    });
    fn("set_var", [room_now, room_variable](lua_State* l) {
        constexpr const char* call = "r.set_var";
        auto& now = room_now(l, call);
        const auto [values, name] = room_variable(l, now, call);
        if (room::reserved_room_variable(lua_tostring(l, 1)))
            return starspeed::script::lua_fail(l, "lua_room.variable_program_keeps_room_how",
                                               {call, lua_tostring(l, 1)});
        int whole = 0;
        const lua_Integer value = lua_tointegerx(l, 2, &whole);
        if (!whole || value < -room::room_variable_most || value > room::room_variable_most)
            return starspeed::script::lua_fail(
                l, "lua_room.value_must_whole_number_from",
                {call, -room::room_variable_most, room::room_variable_most});
        (*values)[name] = value;
        return 0;
    });
    fn("caption", [room_now](lua_State* l) {
        constexpr const char* call = "r.caption";
        auto& now = room_now(l, call);
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"text", "x", "y", "colour", "align", "ticks", "font"}, call);
        room::caption c;
        if (field(l, 1, "text") == LUA_TNIL)
            return starspeed::script::lua_fail(l, "lua_room.text_needed", {call});
        c.text = text_at(l, -1, call, "'text'", true);
        lua_pop(l, 1);
        c.x = static_cast<int>(whole_field(l, 1, "x", -65536, 65536, call).value_or(0));
        c.y = static_cast<int>(whole_field(l, 1, "y", -65536, 65536, call).value_or(0));
        c.colour =
            colour_field(l, 1, "colour", now.room->setup().colour_names.get(), call).value_or(255);
        const auto align = string_field(l, 1, "align", call).value_or("left");
        if (align != "left" && align != "centre" && align != "right")
            return starspeed::script::lua_fail(l, "lua_room.align_must_left_centre_right", {call});
        c.align = align == "centre"  ? sequence::align::centre
                  : align == "right" ? sequence::align::right
                                     : sequence::align::left;
        c.font = string_field(l, 1, "font", call).value_or("");
        if (const auto& has = now.room->setup().has_font; !c.font.empty() && (!has || !has(c.font)))
            return starspeed::script::lua_fail(l, "lua_room.caption_game_has_no_font",
                                               {call, c.font.c_str()});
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
            st->runtime.log(m->id(),
                            core::tr("lua_room.game_has_no_sound_called", {std::string(name)}));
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
                      core::tr("lua_room.number_ticks_fade_over").c_str());
        if (auto stopped = now.room->stop_sound(static_cast<std::int64_t>(handle), ticks); !stopped)
            return starspeed::script::lua_fail(l, "lua_room.r_stop_sound",
                                               {stopped.error().message.c_str()});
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
    // An action the script offers its conversations, run with no conversation: as in one shown in
    // the room, it may use the room's calls that do not wait.
    fn("action", [st, m, room_now](lua_State* l) {
        constexpr const char* call = "r.action";
        auto& now = room_now(l, call);
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string given(text, size);
        const auto colon = given.find(':');
        const hooks::points::talk_action_args asked{
            hooks::no_species, given.substr(0, colon),
            colon == std::string::npos ? std::string() : given.substr(colon + 1)};
        const auto& offered = st->talk_actions[m];
        const auto found = offered.find(asked.name);
        if (found == offered.end())
            return starspeed::script::lua_fail(l, "lua_room.action_none",
                                               {call, asked.name, "mod." + m->id() + ".ring"});
        bool handled = false;
        // (The one registered last has the first say, as in a conversation.)
        for (auto at = found->second.size(); at-- > 0 && !handled;) {
            lua_rawgeti(l, LUA_REGISTRYINDEX, found->second[at]);
            push_value(l, asked);
            const bool plain = std::exchange(now.plain, true);
            const int ran = lua_pcall(l, 1, 1, 0);
            now.plain = plain;
            if (ran != LUA_OK)
                return lua_error(l);
            if (!lua_istable(l, -1))
                return starspeed::script::lua_fail(l, "lua_room.action_answer", {call, asked.name});
            const bool opens = field(l, -1, "open") != LUA_TNIL;
            const int follows = field(l, -2, "follow_up");
            if (opens || (follows != LUA_TNIL && (follows != LUA_TSTRING || lua_rawlen(l, -1) > 0)))
                return starspeed::script::lua_fail(l, "lua_room.action_opens_page",
                                                   {call, asked.name});
            if (field(l, -3, "handled") != LUA_TBOOLEAN)
                return starspeed::script::lua_fail(l, "lua_room.action_answer", {call, asked.name});
            handled = lua_toboolean(l, -1) != 0;
            lua_pop(l, 4);
        }
        lua_pushboolean(l, handled ? 1 : 0);
        return 1;
    });
    // ---- speech, choices and talks ----------------------------------------------------------
    // The object a call's `by` names: a handle, or an object's id.
    const auto speaker_at = [object_at, room_now](lua_State* l, int index, const char* call) {
        index = lua_absindex(l, index);
        if (lua_type(l, index) == LUA_TSTRING) {
            auto& now = room_now(l, call);
            const char* const id = lua_tostring(l, index);
            const int slot = now.room->find(id);
            if (slot < 0)
                starspeed::script::lua_fail(l, "lua_room.room_has_no_object_2", {call, id});
            return slot;
        }
        if (!lua_istable(l, index))
            starspeed::script::lua_fail(l, "lua_room.must_objects_handle_id", {call});
        return object_at(l, index, call).second;
    };
    // A box's keys (`box`): the name of a box of the pack's of `kind`, or a table of its keys,
    // over the pack's box `own` (`speech` or `strip`) where it is of that kind.
    const auto box_of = [](lua_State* l, int index, room::director& d, const char* call,
                           ui::box_kind kind, const char* own) {
        index = lua_absindex(l, index);
        ui::box_record record;
        record.kind = kind;
        if (const auto* pack = d.setup().boxes.find(own); pack && pack->kind == kind)
            record = *pack;
        const char* const kind_word = kind == ui::box_kind::words ? "words" : "answers";
        if (lua_isnoneornil(l, index))
            return record;
        if (lua_type(l, index) == LUA_TSTRING) {
            const char* const name = lua_tostring(l, index);
            const auto* named = d.setup().boxes.find(name);
            if (!named)
                starspeed::script::lua_fail(l, "lua_room.box_game_has_no_box", {call, name});
            if (named->kind != kind)
                starspeed::script::lua_fail(l, "lua_room.box_box_not_box", {call, name, kind_word});
            record = *named;
        } else if (lua_istable(l, index)) {
            auto given = json_at(l, index, call);
            auto read = supply::read_box(given, kind, call, "box", d.setup().colour_names.get());
            if (!read)
                luaL_error(l, "%s", read.error().message.c_str());
            record = ui::lay_over(record, *read);
        } else {
            starspeed::script::lua_fail(l, "lua_room.box_must_name_box_table", {call});
        }
        record.kind = kind;
        if (!record.font.empty() && (!d.setup().has_font || !d.setup().has_font(record.font)))
            starspeed::script::lua_fail(l, "lua_room.box_game_has_no_font",
                                        {call, record.font.c_str()});
        return record;
    };
    // The words of a call's `text` (needed) or `words` key: 1 to the ceiling of letters.
    const auto words_of = [](lua_State* l, int index, const char* key, const char* call,
                             bool needed) -> std::optional<std::string> {
        if (field(l, index, key) == LUA_TNIL) {
            lua_pop(l, 1);
            if (needed)
                starspeed::script::lua_fail(l, "lua_room.needed", {call, key});
            return std::nullopt;
        }
        auto text = text_at(l, -1, call, std::string("'") + key + "'");
        lua_pop(l, 1);
        return text;
    };
    // A line of words from the table at `index`, with the keys `say` and `say_background` take
    // (`text` or, for a choice's question, `words`).
    const auto line_of = [speaker_at, box_of, words_of](lua_State* l, int index, room::director& d,
                                                        const char* call, const char* text_key,
                                                        bool talks) {
        index = lua_absindex(l, index);
        room::line said;
        said.text = *words_of(l, index, text_key, call, true);
        if (field(l, index, "by") != LUA_TNIL)
            said.object = speaker_at(l, -1, call);
        lua_pop(l, 1);
        if (field(l, index, "at") != LUA_TNIL) {
            if (!lua_istable(l, -1) || lua_rawlen(l, -1) != 2)
                starspeed::script::lua_fail(l, "lua_room.must_place_x_y_room", {call});
            int place[2] = {0, 0};
            for (int k = 0; k < 2; ++k) {
                lua_rawgeti(l, -1, k + 1);
                if (!lua_isinteger(l, -1) || lua_tointeger(l, -1) < -room::ceilings::place ||
                    lua_tointeger(l, -1) > room::ceilings::place)
                    starspeed::script::lua_fail(
                        l, "lua_room.must_two_whole_numbers_from",
                        {call, -room::ceilings::place, room::ceilings::place});
                place[k] = static_cast<int>(lua_tointeger(l, -1));
                lua_pop(l, 1);
            }
            said.at = std::pair{place[0], place[1]};
        }
        lua_pop(l, 1);
        if (said.object < 0 && !said.at)
            starspeed::script::lua_fail(l, "lua_room.object_place_needed", {call});
        if (const auto speaker = words_of(l, index, "speaker", call, false))
            said.speaker = *speaker;
        field(l, index, "box");
        said.look = box_of(l, -1, d, call, ui::box_kind::words, "speech");
        lua_pop(l, 1);
        if (const auto colour =
                colour_field(l, index, "colour", d.setup().colour_names.get(), call))
            said.look.colour = *colour;
        const auto letters = screens::spoken_letters(said.text);
        const auto ticks = whole_field(l, index, "ticks", 1, room::ceilings::ticks, call);
        said.until = d.tick() + (ticks ? *ticks : room::speaking_ticks(letters));
        if (!talks)
            return said;
        // (The object talks: the tag given, or its sprite's `talk` where it has one.)
        const int tag = field(l, index, "tag");
        if (tag == LUA_TSTRING) {
            said.tag = lua_tostring(l, -1);
            if (said.object < 0 || !d.at(said.object).figure ||
                d.at(said.object).figure->sheet().tag_index(said.tag) < 0)
                starspeed::script::lua_fail(l, "lua_room.tag_object_has_no_sprite",
                                            {call, said.tag.c_str()});
        } else if (tag == LUA_TNIL) {
            // (An actor talks the way it faces: its costume's talk_<way>.)
            if (said.object >= 0 && d.is_actor(said.object))
                said.tag = d.costume_tag(said.object, "talk");
            else if (said.object >= 0 && d.at(said.object).figure &&
                     d.at(said.object).figure->sheet().tag_index("talk") >= 0)
                said.tag = "talk";
        } else if (tag != LUA_TBOOLEAN || lua_toboolean(l, -1)) {
            starspeed::script::lua_fail(l, "lua_room.tag_must_tag_objects_sprite", {call});
        }
        lua_pop(l, 1);
        said.talk_until =
            d.tick() + std::min<std::int64_t>(room::speaking_ticks(letters), said.until - d.tick());
        return said;
    };
    fn("say", [room_now, may_wait, line_of](lua_State* l) {
        constexpr const char* call = "r.say";
        auto& now = room_now(l, call);
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"text", "by", "at", "speaker", "ticks", "tag", "colour", "box"}, call);
        may_wait(now, l, call);
        auto said = line_of(l, 1, *now.room, call, "text", true);
        said.waited = true;
        // (Only the words a thread that blocks waits on are ended by the speech-skip key.)
        said.skippable = now.playing->blocks(now.thread);
        auto made = now.room->say(std::move(said));
        if (!made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        now.playing->wait_line(now.thread, *made);
        return lua_mod::yield(l, 0);
    });
    fn("say_background", [room_now, line_of](lua_State* l) {
        constexpr const char* call = "r.say_background";
        auto& now = room_now(l, call);
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"text", "by", "at", "speaker", "ticks", "colour", "box"}, call);
        auto made = now.room->say(line_of(l, 1, *now.room, call, "text", false));
        if (!made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        lua_pushinteger(l, static_cast<lua_Integer>(*made));
        return 1;
    });
    fn("unsay", [room_now](lua_State* l) {
        auto& now = room_now(l, "r.unsay");
        if (lua_isnoneornil(l, 1)) {
            now.room->unsay_all();
            return 0;
        }
        now.room->unsay(static_cast<std::int64_t>(luaL_checkinteger(l, 1)));
        return 0;
    });
    fn("choice", [room_now, may_wait, line_of, box_of, words_of](lua_State* l) {
        constexpr const char* call = "r.choice";
        auto& now = room_now(l, call);
        auto& d = *now.room;
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1,
                  {"answers", "default", "timeout", "name", "words", "by", "at", "speaker", "box"},
                  call);
        may_wait(now, l, call);
        if (!now.playing->blocks(now.thread))
            return starspeed::script::lua_fail(l, "lua_room.rooms_function_on_click_thread",
                                               {call});
        room::choice_up up;
        if (const auto name = string_field(l, 1, "name", call)) {
            if (!room::room_name(*name))
                return starspeed::script::lua_fail(l, "lua_room.name_must_1_24_lower", {call});
            up.name = *name;
        }
        if (field(l, 1, "answers") != LUA_TTABLE || lua_rawlen(l, -1) < 1)
            return starspeed::script::lua_fail(l, "lua_room.answers_must_list_one_more", {call});
        const auto count = lua_rawlen(l, -1);
        std::size_t answer_bytes = 0;
        if (count > static_cast<lua_Unsigned>(room::ceilings::answers))
            return starspeed::script::lua_fail(l, "lua_room.more_than_answers_technical_ceiling",
                                               {call, room::ceilings::answers});
        for (lua_Unsigned i = 1; i <= count; ++i) {
            lua_rawgeti(l, -1, static_cast<lua_Integer>(i));
            std::string text;
            bool shown = true;
            if (lua_type(l, -1) == LUA_TSTRING) {
                text = text_at(l, -1, call, "answer " + std::to_string(i));
            } else if (lua_istable(l, -1)) {
                only_keys(l, -1, {"text", "shown"}, call);
                text = *words_of(l, -1, "text", call, true);
                shown = flag_field(l, -1, "shown", call).value_or(true);
            } else {
                return starspeed::script::lua_fail(l, "lua_room.answer_must_words_table_text",
                                                   {call, static_cast<int>(i)});
            }
            lua_pop(l, 1);
            // (All the answers together are held to a ceiling of their own, counted as they are
            // read: a choice of many long answers is refused before it is all copied.)
            answer_bytes += text.size();
            if (answer_bytes > room::ceilings::answer_bytes)
                return starspeed::script::lua_fail(
                    l, "lua_room.answers_come_more_than_bytes",
                    {call, static_cast<int>(room::ceilings::answer_bytes)});
            if (shown) {
                up.answers.push_back(std::move(text));
                up.numbers.push_back(static_cast<int>(i));
            }
        }
        lua_pop(l, 1);
        const auto fallback =
            whole_field(l, 1, "default", 1, static_cast<std::int64_t>(count), call);
        if (!fallback)
            return starspeed::script::lua_fail(l, "lua_room.default_needed_answer_timeout_takes",
                                               {call});
        up.fallback = static_cast<int>(*fallback);
        if (up.shown_as(up.fallback) < 0)
            return starspeed::script::lua_fail(l, "lua_room.default_answer_must_shown",
                                               {call, up.fallback});
        if (const auto t = whole_field(l, 1, "timeout", 0, room::ceilings::ticks, call);
            t && *t > 0)
            up.until = d.tick() + *t;
        field(l, 1, "box");
        up.look = box_of(l, -1, d, call, ui::box_kind::answers, "strip");
        lua_pop(l, 1);
        std::optional<room::line> question;
        if (field(l, 1, "words") != LUA_TNIL) {
            question = line_of(l, 1, d, call, "words", true);
            // (Said while the choice is up: it goes with it.)
            question->until = -1;
        }
        lua_pop(l, 1);
        auto serial = d.put_choice(std::move(up), std::move(question));
        if (!serial)
            return luaL_error(l, "%s: %s", call, serial.error().message.c_str());
        now.playing->wait_choice(now.thread, *serial);
        return lua_mod::yield(l, 0);
    });
    fn("talk", [room_now, may_wait, speaker_at](lua_State* l) {
        constexpr const char* call = "r.talk";
        auto& now = room_now(l, call);
        auto& d = *now.room;
        const char* const name = luaL_checkstring(l, 1);
        // (Who it is with this time: one talk may be had with several.)
        int with = -1;
        std::string called;
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            only_keys(l, 2, {"by", "name"}, call);
            if (field(l, 2, "by") != LUA_TNIL)
                with = speaker_at(l, -1, call);
            lua_pop(l, 1);
            if (field(l, 2, "name") != LUA_TNIL)
                called = text_at(l, -1, call, "name");
            lua_pop(l, 1);
        }
        may_wait(now, l, call);
        if (!now.playing->blocks(now.thread))
            return starspeed::script::lua_fail(l, "lua_room.rooms_function_on_click_thread",
                                               {call});
        const auto& talks = now.playing->options().talks;
        const auto at = talks.find(std::string_view(name));
        if (at == talks.end())
            return starspeed::script::lua_fail(l, "lua_room.room_has_no_talk_give", {call, name});
        if (with < 0 && at->second.by.empty())
            return starspeed::script::lua_fail(l, "lua_room.talk_has_no_by", {call, name});
        const int slot = with >= 0 ? with : d.find(at->second.by);
        if (slot < 0)
            return starspeed::script::lua_fail(l, "lua_room.talk_said_which_room_has",
                                               {call, name, at->second.by.c_str()});
        if (d.choice())
            return starspeed::script::lua_fail(l, "lua_room.choice_up", {call});
        now.playing->wait_talk(now.thread, d.ask_talk(name, at->second.species, at->second.talk,
                                                      slot, std::move(called)));
        return lua_mod::yield(l, 0);
    });
    fn("pilot_looks", [room_now, may_wait](lua_State* l) {
        constexpr const char* call = "r.pilot_looks";
        auto& now = room_now(l, call);
        auto& d = *now.room;
        may_wait(now, l, call);
        if (!now.playing->blocks(now.thread))
            return starspeed::script::lua_fail(l, "lua_room.rooms_function_on_click_thread",
                                               {call});
        if (d.choice())
            return starspeed::script::lua_fail(l, "lua_room.choice_up", {call});
        now.playing->wait_looks(now.thread, d.ask_looks());
        return lua_mod::yield(l, 0);
    });
    fn("trade", [room_now, may_wait, speaker_at](lua_State* l) {
        constexpr const char* call = "r.trade";
        auto& now = room_now(l, call);
        auto& d = *now.room;
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"species", "by"}, call);
        const auto species = whole_field(l, 1, "species", 2, 255, call);
        if (!species)
            return starspeed::script::lua_fail(l, "lua_room.species_needed_species_traded_2",
                                               {call});
        int trader = -1;
        if (field(l, 1, "by") != LUA_TNIL)
            trader = speaker_at(l, -1, call);
        lua_pop(l, 1);
        may_wait(now, l, call);
        if (!now.playing->blocks(now.thread))
            return starspeed::script::lua_fail(l, "lua_room.rooms_function_on_click_thread",
                                               {call});
        if (d.choice())
            return starspeed::script::lua_fail(l, "lua_room.choice_up", {call});
        now.playing->wait_trade(now.thread, d.ask_trade(static_cast<int>(*species), trader));
        return lua_mod::yield(l, 0);
    });
    calls.functions = luaL_ref(l, LUA_REGISTRYINDEX);
}

} // namespace

std::shared_ptr<lua_rooms>
make_room_state(lua_runtime& runtime, std::shared_ptr<hooks::script_requests> requests,
                const hooks::game_data* data, std::function<hooks::variable_map*()> variables,
                std::function<std::optional<int>()> ship_system, std::weak_ptr<const void> there) {
    auto made = std::make_shared<lua_rooms>(runtime, std::move(requests), data, std::move(there));
    made->variables = std::move(variables);
    made->ship_system = std::move(ship_system);
    return made;
}

void forget_rooms(lua_rooms& state, const lua_mod& mod) {
    // (Their functions are let go of in the mod's registry, where its state is still there.)
    for (const auto& [name, room] : state.rooms)
        if (room.mod == &mod && room.mod->state())
            for (const int ref : {room.function, room.on_leave, room.skip})
                luaL_unref(room.mod->state(), LUA_REGISTRYINDEX, ref);
    std::erase_if(state.rooms, [&](const auto& entry) { return entry.second.mod == &mod; });
    state.actions.erase(&mod);
    std::erase_if(state.talk_actions, [&](const auto& one) {
        if (one.first != &mod)
            return false;
        if (one.first->state())
            for (const auto& [name, functions] : one.second)
                for (const int ref : functions)
                    luaL_unref(one.first->state(), LUA_REGISTRYINDEX, ref);
        return true;
    });
    for (auto& [name, list] : state.added)
        std::erase_if(list, [&](const auto& one) {
            if (one.first != &mod)
                return false;
            if (one.first->state())
                luaL_unref(one.first->state(), LUA_REGISTRYINDEX, one.second);
            return true;
        });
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
    mod.define("room_add", [st, &mod, unsettled](lua_State* l) {
        unsettled("room_add");
        const char* const name = luaL_checkstring(l, 1);
        luaL_checktype(l, 2, LUA_TFUNCTION);
        if (!mod.loading())
            return starspeed::script::lua_fail(l, "lua_room.ss_room_add_mods_main");
        if (!room::room_name(name))
            return starspeed::script::lua_fail(l, "lua_room.ss_room_add_no_name", {name});
        lua_pushvalue(l, 2);
        st->added[name].emplace_back(&mod, luaL_ref(l, LUA_REGISTRYINDEX));
        return 0;
    });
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
            return starspeed::script::lua_fail(l, "lua_room.ss_room_mods_main_chunk");
        if (!room::room_name(name))
            return starspeed::script::lua_fail(l, "lua_room.no_name_room_1_24", {call, text});
        if (const auto at = st->rooms.find(name); at != st->rooms.end())
            return starspeed::script::lua_fail(l, "lua_room.room_registered_already_mod",
                                               {call, text, at->second.mod->id().c_str()});
        registered room;
        room.mod = &mod;
        room.options.set = name;
        if (with_options) {
            only_keys(l, 2,
                      {"set", "music", "music_after", "seed", "leave", "on_leave", "skip",
                       "skip_hint", "leave_hint", "talks"},
                      call);
            room.options.music = string_field(l, 2, "music", call).value_or("keep");
            if (room.options.music.empty())
                return starspeed::script::lua_fail(l, "lua_room.music_must_keep_silence_cue",
                                                   {call});
            if (st->data && room.options.music != "keep" && room.options.music != "silence" &&
                !st->data->cues.find(room.options.music))
                st->runtime.log(mod.id(),
                                core::tr("lua_room.ss_room_game_has_no", {room.options.music}));
            const auto after = string_field(l, 2, "music_after", call).value_or("keep");
            if (after != "keep" && after != "stop")
                return starspeed::script::lua_fail(l, "lua_room.music_after_must_keep_stop",
                                                   {call});
            room.options.music_stops_after = after == "stop";
            room.options.seed_of_game = field(l, 2, "seed") == LUA_TSTRING &&
                                        std::string_view(lua_tostring(l, -1)) == "game";
            lua_pop(l, 1);
            if (!room.options.seed_of_game)
                room.options.seed = whole_field(l, 2, "seed", 0, 2147483647, call).value_or(1);
            const auto leave = string_field(l, 2, "leave", call).value_or("key");
            if (leave != "key" && leave != "script")
                return starspeed::script::lua_fail(l, "lua_room.leave_must_key_script", {call});
            room.options.leave_by_key = leave == "key";
            const int set = field(l, 2, "set");
            if (set == LUA_TBOOLEAN && !lua_toboolean(l, -1))
                room.options.set.reset();
            else if (set == LUA_TSTRING && room::room_name(lua_tostring(l, -1)))
                room.options.set = lua_tostring(l, -1);
            else if (set != LUA_TNIL)
                return starspeed::script::lua_fail(l, "lua_room.set_must_name_set_file", {call});
            lua_pop(l, 1);
            // (The talks it shows: each by its name, said by an object, of a species.)
            const int talks = field(l, 2, "talks");
            if (talks == LUA_TTABLE) {
                lua_pushnil(l);
                while (lua_next(l, -2) != 0) {
                    if (lua_type(l, -2) != LUA_TSTRING || !room::room_name(lua_tostring(l, -2)))
                        return starspeed::script::lua_fail(l, "lua_room.talks_names_talks_1_24",
                                                           {call});
                    const std::string talk_name = lua_tostring(l, -2);
                    if (!lua_istable(l, -1))
                        return starspeed::script::lua_fail(l, "lua_room.talk_must_table_species",
                                                           {call, talk_name.c_str()});
                    only_keys(l, -1, {"by", "species", "talk"}, call);
                    room::room_talk talk;
                    // (One without is said by the object each `r.talk` of it gives.)
                    const auto by = string_field(l, -1, "by", call);
                    talk.by = by.value_or("");
                    if (by && !room::room_name(talk.by))
                        return starspeed::script::lua_fail(l, "lua_room.talk_needs_id_object_room",
                                                           {call, talk_name.c_str()});
                    // (A species' conversation, or the one that belongs to a name.)
                    const auto species = whole_field(l, -1, "species", 0, 255, call);
                    talk.talk = string_field(l, -1, "talk", call).value_or("");
                    if (species.has_value() != talk.talk.empty())
                        return starspeed::script::lua_fail(
                            l, "lua_room.talk_needs_species_number_species",
                            {call, talk_name.c_str()});
                    talk.species = static_cast<int>(species.value_or(0));
                    room.options.talks.emplace(talk_name, std::move(talk));
                    lua_pop(l, 1);
                }
            } else if (talks != LUA_TNIL) {
                return starspeed::script::lua_fail(l, "lua_room.talks_must_table_talks_name",
                                                   {call});
            }
            lua_pop(l, 1);
            const int leaving = field(l, 2, "on_leave");
            if (leaving == LUA_TFUNCTION) {
                room.on_leave = luaL_ref(l, LUA_REGISTRYINDEX);
            } else {
                lua_pop(l, 1);
                if (leaving != LUA_TNIL)
                    return starspeed::script::lua_fail(l, "lua_room.on_leave_must_function",
                                                       {call});
            }
            room.options.leave_hint = string_field(l, 2, "leave_hint", call).value_or("");
            const int skipping = field(l, 2, "skip");
            if (skipping == LUA_TFUNCTION) {
                room.skip = luaL_ref(l, LUA_REGISTRYINDEX);
                room.options.skips = true;
                room.options.skip_hint = string_field(l, 2, "skip_hint", call).value_or("");
            } else {
                lua_pop(l, 1);
                if (skipping != LUA_TNIL)
                    return starspeed::script::lua_fail(l, "lua_room.skip_must_function_function_r",
                                                       {call});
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
            return starspeed::script::lua_fail(l, "lua_room.request_not_mods_main_chunk");
        if (!st->rooms.contains(name))
            return starspeed::script::lua_fail(l, "lua_room.there_no_room", {call, text});
        hooks::script_request request;
        request.what = hooks::script_request::kind::room;
        request.name = name;
        request.mod = mod.id();
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            request.texts["arguments"] = json_at(l, 2, call).dump();
        }
        // (Its options: the entry it is entered by, and whether it is wanted only here and now.)
        if (!lua_isnoneornil(l, 3)) {
            luaL_checktype(l, 3, LUA_TTABLE);
            only_keys(l, 3, {"entry", "here"}, call);
            lua_getfield(l, 3, "here");
            if (!lua_isnil(l, -1) && !lua_isboolean(l, -1))
                return starspeed::script::lua_fail(l, "lua_room.here_must_true_false_entry",
                                                   {call});
            if (lua_toboolean(l, -1) != 0) {
                const auto where = [at = st->ship_system] {
                    return at ? at() : std::optional<int>();
                };
                request.still = [where, asked_at = where()] { return where() == asked_at; };
            }
            lua_pop(l, 1);
            if (const auto entry = string_field(l, 3, "entry", call)) {
                if (!room::room_name(*entry))
                    return starspeed::script::lua_fail(l, "lua_room.entry_must_name_entry_room",
                                                       {call});
                request.texts["entry"] = *entry;
            }
        }
        st->requests->ask(std::move(request));
        return 0;
    });
}

namespace {
class room_part final : public lua_part {
public:
    explicit room_part(const lua_part_sources& sources)
        : state_(make_room_state(*sources.runtime, sources.requests, sources.data,
                                 sources.variables, sources.ship_system, sources.there)) {}
    void give(lua_mod& mod, const std::function<void(std::string_view)>& unsettled) override {
        give_rooms(state_, mod, unsettled);
    }
    void room_action(const lua_mod& mod, const std::string& name) override {
        state_->actions[&mod].insert(name);
    }
    void talk_action(lua_mod& mod, const std::string& name, int function) override {
        lua_State* const l = mod.state();
        lua_pushvalue(l, function);
        state_->talk_actions[&mod][name].push_back(luaL_ref(l, LUA_REGISTRYINDEX));
    }
    void forget(const lua_mod& mod) override { forget_rooms(*state_, mod); }
    std::unique_ptr<hooks::room_scripts> rooms() const override { return room_service(state_); }

private:
    std::shared_ptr<lua_rooms> state_;
};
} // namespace

std::unique_ptr<lua_part> make_lua_room_part(const lua_part_sources& sources) {
    return std::make_unique<room_part>(sources);
}

} // namespace starspeed::games::script
