// A Lua mod's 3D scenes (see the header).
#include "games/wide/script/lua_scene3d.h"

#include "core/words.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/script/lua_store.h"
#include "games/wide/scene3d/scene3d_hold.h"
#include "games/wide/scene3d/scene3d_script.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/script/lua_args.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "script/lua_fail.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <lauxlib.h>
#include <lua.h>
#include <optional>
#include <set>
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

/// A scene as its script registered it.
struct registered {
    lua_mod* mod = nullptr;
    int function = LUA_NOREF, on_skip = LUA_NOREF, on_end = LUA_NOREF;
    scene3d::scene_options options;
};

/// What a mod's scenes call through: the functions of `s`, and the metatables of its handles.
struct mod_calls {
    int functions = LUA_NOREF; ///< a table of the functions `s` is given
    int body = LUA_NOREF;      ///< the metatable of a body's handle
    int camera = LUA_NOREF;    ///< the metatable of a camera's handle
    int cockpit = LUA_NOREF;   ///< the metatable of a cockpit's handle
};

/// The furthest a shape of a face is taken either way, in per cent: a guard alone.
constexpr int most_level = 100000;

constexpr const char* no_game_random = "lua_scene3d.no_game_random";

} // namespace

struct lua_scene3d {
    lua_runtime& runtime;
    std::shared_ptr<hooks::script_requests> requests;
    const hooks::game_data* data = nullptr;
    std::function<std::map<std::string, std::int64_t>*()> variables;
    std::weak_ptr<const void> there;
    std::map<std::string, registered, std::less<>> scenes;
    std::vector<std::string> order; ///< the names, as they were registered
    std::map<lua_mod*, mod_calls> calls;

    /// The scene being run now (its script's function, or its `on_skip` or `on_end`).
    struct running {
        scene3d::director* scene = nullptr;
        lua_mod* mod = nullptr;
        std::uint64_t serial = 0;
        bool plain = false; ///< an `on_skip`, an `on_end` or a handler: it cannot wait
        std::string name;
        int* on_mark = nullptr; ///< where the handler of the marks is kept (`s.on_mark`)
    };
    running now;
    std::uint64_t playings = 0;

    lua_scene3d(lua_runtime& r, std::shared_ptr<hooks::script_requests> q,
                const hooks::game_data* d, std::function<std::map<std::string, std::int64_t>*()> v,
                std::weak_ptr<const void> t)
        : runtime(r), requests(std::move(q)), data(d), variables(std::move(v)),
          there(std::move(t)) {}

    /// The scene being run by `mod`: raises an error in `l` naming `call` where none is.
    running& scene_of(lua_State* l, lua_mod& mod, const char* call) {
        if (!now.scene || now.mod != &mod)
            starspeed::script::lua_fail(l, "lua_scene3d.s_function_3d_scene_playing", {call});
        return now;
    }
};

namespace {

/// While one lives, `scene` is the one being run.
class running_scope {
public:
    running_scope(lua_scene3d& state, lua_scene3d::running now)
        : state_(state), before_(std::exchange(state.now, std::move(now))),
          refusal_(state.runtime, core::tr(no_game_random).c_str()) {}
    ~running_scope() { state_.now = std::move(before_); }
    running_scope(const running_scope&) = delete;
    running_scope& operator=(const running_scope&) = delete;

private:
    lua_scene3d& state_;
    lua_scene3d::running before_;
    lua_runtime::random_refusal refusal_;
};

// ---- reading what the script gives
// -----------------------------------------------------------------

/// Three whole numbers `{x, y, z}` at `index`, each within `most` either way.
std::array<std::int64_t, 3> three_at(lua_State* l, int index, std::int64_t most, const char* call,
                                     const char* what) {
    index = lua_absindex(l, index);
    if (!lua_istable(l, index) || lua_rawlen(l, index) != 3)
        starspeed::script::lua_fail(l, "lua_scene3d.must_three_whole_numbers_x", {call, what});
    std::array<std::int64_t, 3> out{};
    for (int k = 0; k < 3; ++k) {
        lua_rawgeti(l, index, k + 1);
        int whole = 0;
        const lua_Integer v = lua_tointegerx(l, -1, &whole);
        lua_pop(l, 1);
        if (!whole || v < -most || v > most)
            luaL_error(l, "%s: %s must be three whole numbers from %I to %I", call, what,
                       static_cast<lua_Integer>(-most), static_cast<lua_Integer>(most));
        out[static_cast<std::size_t>(k)] = v;
    }
    return out;
}

/// A place (whole units) at `index`.
scene3d::vec64 place_at(lua_State* l, int index, const char* call, const char* what) {
    return scene3d::fine_place(three_at(l, index, scene3d::ceilings::place, call, what));
}

std::array<scene3d::angle, 3> angles_at(lua_State* l, int index, const char* call,
                                        const char* what) {
    const auto d = three_at(l, index, 360, call, what);
    return {scene3d::angle_of_degrees(d[0]), scene3d::angle_of_degrees(d[1]),
            scene3d::angle_of_degrees(d[2])};
}

scene3d::ease ease_field(lua_State* l, int index, const char* call) {
    const auto named = string_field(l, index, "ease", call);
    if (!named)
        return scene3d::ease::linear;
    const auto e = scene3d::ease_named(*named);
    if (!e)
        starspeed::script::lua_fail(l, "lua_scene3d.ease_must_linear_out_out", {call});
    return *e;
}

std::int64_t ticks_field(lua_State* l, int index, const char* call, std::int64_t otherwise) {
    return whole_field(l, index, "ticks", 0, scene3d::ceilings::ticks, call).value_or(otherwise);
}

// ---- the handles --------------------------------------------------------------------------------

/// Pushes a handle of `kind` (`body` or `camera`) for `id` of the scene `serial`.
void push_handle(lua_State* l, int metatable, std::string_view id, std::uint64_t serial) {
    lua_createtable(l, 0, 2);
    lua_pushliteral(l, "id");
    lua_pushlstring(l, id.data(), id.size());
    lua_rawset(l, -3);
    lua_pushliteral(l, "scene");
    lua_pushinteger(l, static_cast<lua_Integer>(serial));
    lua_rawset(l, -3);
    lua_rawgeti(l, LUA_REGISTRYINDEX, metatable);
    lua_setmetatable(l, -2);
}

/// Whether the value at `index` is a handle of `metatable`'s kind.
bool is_handle(lua_State* l, int index, int metatable) {
    index = lua_absindex(l, index);
    bool ours = false;
    if (lua_istable(l, index) && lua_getmetatable(l, index)) {
        lua_rawgeti(l, LUA_REGISTRYINDEX, metatable);
        ours = lua_rawequal(l, -1, -2) != 0;
        lua_pop(l, 2);
    }
    return ours;
}

/// The id of the handle at `index` (of `metatable`'s kind, of the scene `serial`).
std::string handle_id(lua_State* l, int index, int metatable, std::uint64_t serial,
                      const char* call, const char* kind) {
    index = lua_absindex(l, index);
    bool ours = false;
    if (lua_istable(l, index) && lua_getmetatable(l, index)) {
        lua_rawgeti(l, LUA_REGISTRYINDEX, metatable);
        ours = lua_rawequal(l, -1, -2) != 0;
        lua_pop(l, 2);
    }
    if (!ours)
        starspeed::script::lua_fail(l, "lua_scene3d.wanted_s_gives_one", {call, kind});
    const auto scene = whole_field(l, index, "scene", 0, INT64_MAX, call);
    if (!scene || static_cast<std::uint64_t>(*scene) != serial)
        starspeed::script::lua_fail(l, "lua_scene3d.another_3d_scene", {call, kind});
    return string_field(l, index, "id", call).value_or("");
}

} // namespace

// ---- a playing
// ------------------------------------------------------------------------------------

namespace {

class lua_playing final : public scene3d::scene_script {
public:
    lua_playing(std::shared_ptr<lua_scene3d> state, std::string name, registered scene,
                nlohmann::json arguments)
        : state_(std::move(state)), name_(std::move(name)), scene_(scene),
          arguments_(std::move(arguments)), serial_(++state_->playings) {}
    ~lua_playing() override {
        drop();
        if (!live())
            return;
        lua_State* const l = scene_.mod->state();
        luaL_unref(l, LUA_REGISTRYINDEX, s_);
        luaL_unref(l, LUA_REGISTRYINDEX, args_);
        luaL_unref(l, LUA_REGISTRYINDEX, on_mark_);
    }
    lua_playing(const lua_playing&) = delete;
    lua_playing& operator=(const lua_playing&) = delete;

    const std::string& name() const override { return name_; }
    const scene3d::scene_options& options() const override { return scene_.options; }
    core::result<std::optional<std::int64_t>> trigger_system() const override {
        if (!arguments_.is_object())
            return std::optional<std::int64_t>{};
        const auto at = arguments_.find("system");
        if (at == arguments_.end() || at->is_null())
            return std::optional<std::int64_t>{};
        if (at->is_number_integer())
            return std::optional<std::int64_t>{at->get<std::int64_t>()};
        // (A number of Lua's that is whole, 3.0, is taken as the whole number.)
        if (at->is_number_float()) {
            const double value = at->get<double>();
            constexpr double most = 9007199254740992.0; // 2^53: every whole number below is exact
            if (std::trunc(value) == value && value >= -most && value <= most)
                return std::optional<std::int64_t>{static_cast<std::int64_t>(value)};
        }
        return core::fail(core::errc::invalid,
                          core::tr("lua_scene3d.scenes_arguments_system_must_whole", {at->dump()}));
    }

    state resume(scene3d::director& d) override {
        if (!live() || !scene_.mod->active()) {
            error_ = live() ? core::tr("lua_scene3d.mod_switched_off", {scene_.mod->id()})
                            : core::tr("lua_scene3d.scripts_gone");
            return state::failed;
        }
        lua_mod& mod = *scene_.mod;
        lua_State* const l = mod.state();
        const running_scope scope(*state_, {&d, &mod, serial_, false, name_, &on_mark_});
        if (thread_ == 0) {
            if (!make_table_values(d)) {
                error_ = core::tr("lua_scene3d.tables_could_not_made");
                return state::failed;
            }
            lua_rawgeti(l, LUA_REGISTRYINDEX, scene_.function);
            lua_rawgeti(l, LUA_REGISTRYINDEX, s_);
            lua_rawgeti(l, LUA_REGISTRYINDEX, args_);
            auto made = mod.start_thread(2);
            if (!made) {
                state_->runtime.log(mod.id(), "3D scene '" + name_ + "': " + made.error().message);
                error_ = made.error().message;
                return state::failed;
            }
            thread_ = *made;
        }
        // (What the wait gives back: whether the key came, the answer taken, or the mark.)
        int given = 0;
        if (const auto back = d.take_resumed(); back.what != scene3d::resumed_with::kind::nothing) {
            if (back.what == scene3d::resumed_with::kind::flag)
                lua_pushboolean(l, back.value != 0);
            else if (back.what != scene3d::resumed_with::kind::text)
                lua_pushinteger(l, static_cast<lua_Integer>(back.value));
            else if (back.text.empty())
                lua_pushnil(l);
            else
                lua_pushlstring(l, back.text.data(), back.text.size());
            given = 1;
        }
        auto ran = mod.resume(thread_, given);
        if (!ran) {
            // (The runtime has said why in the log; the scene ends, and the mod stays on. The
            // thread's record is let go.)
            error_ = ran.error().message;
            mod.kill_thread(std::exchange(thread_, 0));
            return state::failed;
        }
        lua_pop(l, ran->values);
        if (ran->finished) {
            mod.kill_thread(std::exchange(thread_, 0));
            return state::finished;
        }
        if (d.finished()) {
            mod.kill_thread(std::exchange(thread_, 0));
            return state::finished;
        }
        return state::waiting;
    }

    bool marked(scene3d::director& d) override {
        if (on_mark_ == LUA_NOREF || !live() || !scene_.mod->active())
            return true;
        lua_mod& mod = *scene_.mod;
        lua_State* const l = mod.state();
        const running_scope scope(*state_, {&d, &mod, serial_, true, name_, &on_mark_});
        // (A copy: the handler may do what has others come.)
        const auto reached = d.reached();
        for (const auto& one : reached) {
            // (One before it may have set another handler, or ended the scene.)
            if (on_mark_ == LUA_NOREF || d.finished())
                break;
            lua_rawgeti(l, LUA_REGISTRYINDEX, on_mark_);
            push_handle(l, state_->calls[scene_.mod].body, one.body, serial_);
            lua_pushlstring(l, one.mark.data(), one.mark.size());
            lua_pushlstring(l, one.clip.data(), one.clip.size());
            if (const auto ran = mod.call(3, 0); !ran) {
                error_ = "s.on_mark: " + ran.error().message;
                state_->runtime.log(mod.id(), "3D scene '" + name_ + "': " + error_);
                return false;
            }
        }
        return true;
    }

    void skipped(scene3d::director& d) override {
        drop();
        plain_call(scene_.on_skip, "on_skip", d);
    }
    void ended(scene3d::director& d) override {
        drop();
        plain_call(scene_.on_end, "on_end", d);
    }
    std::string error() const override { return error_; }
    void drop() override {
        if (thread_ != 0 && live())
            scene_.mod->kill_thread(thread_);
        thread_ = 0;
    }

private:
    bool live() const { return !state_->there.expired(); }

    /// Makes `s` and the arguments' table in the mod's state, the first time.
    bool make_table_values(scene3d::director&) {
        if (s_ != LUA_NOREF)
            return true;
        lua_State* const l = scene_.mod->state();
        const lua_mod::program_work work(*scene_.mod);
        const auto& calls = state_->calls[scene_.mod];
        lua_newtable(l);
        lua_rawgeti(l, LUA_REGISTRYINDEX, calls.functions);
        lua_pushnil(l);
        while (lua_next(l, -2) != 0) {
            lua_pushvalue(l, -2);
            lua_insert(l, -2);
            lua_rawset(l, -5);
        }
        lua_pop(l, 1);
        s_ = luaL_ref(l, LUA_REGISTRYINDEX);
        push_json(l, arguments_.is_object() || arguments_.is_array() ? arguments_
                                                                     : nlohmann::json::object());
        args_ = luaL_ref(l, LUA_REGISTRYINDEX);
        return true;
    }

    /// Runs `function` (`on_skip` or `on_end`) once, as a plain call that cannot wait; an error is
    /// said in the log and leaves the mod on.
    void plain_call(int function, const char* what, scene3d::director& d) {
        if (function == LUA_NOREF || !live() || !scene_.mod->active())
            return;
        lua_mod& mod = *scene_.mod;
        lua_State* const l = mod.state();
        if (!make_table_values(d))
            return;
        const running_scope scope(*state_, {&d, &mod, serial_, true, name_, &on_mark_});
        lua_rawgeti(l, LUA_REGISTRYINDEX, function);
        lua_rawgeti(l, LUA_REGISTRYINDEX, s_);
        lua_rawgeti(l, LUA_REGISTRYINDEX, args_);
        if (const auto ran = mod.call(2, 0); !ran) {
            state_->runtime.log(mod.id(),
                                "3D scene '" + name_ + "': " + what + ": " + ran.error().message);
            error_ = std::string(what) + ": " + ran.error().message;
        }
    }

    std::shared_ptr<lua_scene3d> state_;
    std::string name_;
    registered scene_;
    nlohmann::json arguments_;
    std::uint64_t serial_;
    starspeed::script::thread_id thread_ = 0;
    int s_ = LUA_NOREF, args_ = LUA_NOREF, on_mark_ = LUA_NOREF;
    std::string error_;
};

class service final : public hooks::scene3d_scripts {
public:
    explicit service(std::shared_ptr<lua_scene3d> state) : state_(std::move(state)) {}

    std::vector<std::string> names() const override { return state_->order; }

    std::optional<scene3d::scene_options> options(std::string_view name) const override {
        const auto at = state_->scenes.find(name);
        if (at == state_->scenes.end())
            return std::nullopt;
        return at->second.options;
    }

    std::string mod_of(std::string_view name) const override {
        const auto at = state_->scenes.find(name);
        return at == state_->scenes.end() || state_->there.expired() ? std::string()
                                                                     : at->second.mod->id();
    }

    std::shared_ptr<scene3d::scene_script> play(std::string_view name, const std::string& arguments,
                                                std::string& why) override {
        if (state_->there.expired()) {
            why = core::tr("lua_scene3d.scripts_gone");
            return nullptr;
        }
        const auto at = state_->scenes.find(name);
        if (at == state_->scenes.end()) {
            why = core::tr("lua_scene3d.no_script_registered_3d_scene", {std::string(name)});
            return nullptr;
        }
        if (!at->second.mod->active()) {
            why = core::tr("lua_scene3d.script_3d_scene_mod_switched",
                           {std::string(name), at->second.mod->id()});
            return nullptr;
        }
        nlohmann::json given = nlohmann::json::object();
        if (!arguments.empty()) {
            try {
                given = nlohmann::json::parse(arguments);
            } catch (const nlohmann::json::exception&) {
                why = core::tr("lua_scene3d.arguments_not_json");
                return nullptr;
            }
        }
        return std::make_shared<lua_playing>(state_, std::string(name), at->second,
                                             std::move(given));
    }

private:
    std::shared_ptr<lua_scene3d> state_;
};

/// A place or a velocity in fine units, pushed as `{x, y, z}` in whole units.
void push_units(lua_State* l, const scene3d::vec64& v) {
    lua_createtable(l, 3, 0);
    const std::array<std::int64_t, 3> parts{v.x, v.y, v.z};
    for (int k = 0; k < 3; ++k) {
        lua_pushinteger(l, static_cast<lua_Integer>(parts[static_cast<std::size_t>(k)] >> 8));
        lua_rawseti(l, -2, k + 1);
    }
}

// ---- the calls of `s` and of the handles
// -----------------------------------------------------------

/// The calls a mod's scenes make, given to it once.
void give_calls(const std::shared_ptr<lua_scene3d>& state, lua_mod& mod) {
    lua_State* const l = mod.state();
    auto& calls = state->calls[&mod];
    lua_scene3d* const st = state.get();
    lua_mod* const m = &mod;
    const auto scene = [st, m](lua_State* l, const char* call) -> lua_scene3d::running& {
        return st->scene_of(l, *m, call);
    };
    // The colours a script of the scene may name.
    const auto names_of = [](const lua_scene3d::running& at) {
        return at.scene->setup().colour_names.get();
    };
    const auto body_slot = [st, m, scene](lua_State* l, int index,
                                          const char* call) -> std::pair<scene3d::director*, int> {
        auto& now = scene(l, call);
        const auto& c = st->calls[m];
        const std::string id = handle_id(l, index, c.body, now.serial, call, "body");
        const int slot = now.scene->bodies().slot_of(id);
        if (slot < 0)
            starspeed::script::lua_fail(l, "lua_scene3d.body_has_been_taken_out",
                                        {call, id.c_str()});
        return {now.scene, slot};
    };
    const auto log = [](scene3d::director& d, std::string line) { d.note(std::move(line)); };
    // A body the script moves: none of the star system's.
    const auto moved_slot = [body_slot](lua_State* l, int index,
                                        const char* call) -> std::pair<scene3d::director*, int> {
        const auto found = body_slot(l, index, call);
        if (found.first->bodies().of_system(found.second))
            starspeed::script::lua_fail(l, "lua_scene3d.body_star_system_which_stays",
                                        {call, found.first->bodies().id_of(found.second).c_str()});
        return found;
    };
    // A place in any of its forms, found at this tick: none where it names a body the scene has
    // not and is optional (the call then does nothing).
    const auto find_place = [st, m, scene](lua_State* l, int index, scene3d::director& d,
                                           const char* call,
                                           const char* key) -> std::optional<scene3d::spot> {
        index = lua_absindex(l, index);
        // (A key is named in quotes; "a place of 'path'" is named as it is.)
        const std::string named = std::string_view(key).find('\'') == std::string_view::npos
                                      ? "'" + std::string(key) + "'"
                                      : std::string(key);
        const bool form = lua_type(l, index) == LUA_TSTRING ||
                          (lua_istable(l, index) && lua_rawlen(l, index) == 0);
        if (!form) {
            scene3d::spot plain;
            plain.at = place_at(l, index, call, named.c_str());
            return plain;
        }
        // (A copy, a body it names by its handle named by its id.)
        nlohmann::json given;
        if (lua_istable(l, index)) {
            lua_newtable(l);
            lua_pushnil(l);
            while (lua_next(l, index) != 0) {
                lua_pushvalue(l, -2);
                lua_insert(l, -2);
                lua_rawset(l, -4);
            }
            for (const char* named : {"of", "toward"}) {
                if (field(l, index, named) == LUA_TTABLE) {
                    const auto id =
                        handle_id(l, -1, st->calls[m].body, scene(l, call).serial, call, "body");
                    lua_pushstring(l, id.c_str());
                    lua_setfield(l, -3, named);
                }
                lua_pop(l, 1);
            }
            given = json_at(l, -1, call);
            lua_pop(l, 1);
        } else {
            given = lua_tostring(l, index);
        }
        const auto place = scene3d::read_place(given, call, key);
        if (!place)
            luaL_error(l, "%s", place.error().message.c_str());
        const auto found = d.where(*place);
        if (!found)
            luaL_error(l, "%s: %s: %s", call, named.c_str(), found.error().message.c_str());
        return *found;
    };

    // The metatables of the handles: a body's has its calls (`b:move{...}`).
    lua_newtable(l); // body
    lua_pushliteral(l, "scene3d body");
    lua_setfield(l, -2, "__name");
    lua_newtable(l); // its calls
    const auto method = [&](const char* name, starspeed::script::host_function fn) {
        lua_rawgeti(l, LUA_REGISTRYINDEX, mod.make_function(std::move(fn)));
        lua_setfield(l, -2, name);
    };
    method("move", [moved_slot, find_place, log](lua_State* l) {
        constexpr const char* call = "body:move";
        const auto [d, slot] = moved_slot(l, 1, call);
        luaL_checktype(l, 2, LUA_TTABLE);
        only_keys(l, 2, {"to", "path", "curve", "ticks", "ease", "nose", "leave", "arrive"}, call);
        // (A velocity at an end makes it a curve: `arrive`, and `leave` where it does not start as
        // the body goes now.)
        const auto velocity_at = [&](const char* key) -> std::optional<scene3d::vec64> {
            std::optional<scene3d::vec64> out;
            if (field(l, 2, key) != LUA_TNIL)
                out = scene3d::fine_place(
                    three_at(l, -1, scene3d::ceilings::place, call,
                             core::tr("lua_scene3d.velocity_units_second").c_str()));
            lua_pop(l, 1);
            return out;
        };
        const auto arrive = velocity_at("arrive");
        const auto leave = velocity_at("leave");
        if (leave && !arrive)
            starspeed::script::lua_fail(l, "lua_scene3d.leave_given_arrive_velocity_end", {call});
        if (arrive)
            for (const char* key : {"path", "curve", "ease"}) {
                if (field(l, 2, key) != LUA_TNIL)
                    starspeed::script::lua_fail(l, "lua_scene3d.not_move_arrive_which_goes",
                                                {call, key});
                lua_pop(l, 1);
            }
        std::vector<scene3d::vec64> points;
        std::optional<std::array<scene3d::angle, 3>> docked;
        bool missing = false;
        const int to = field(l, 2, "to");
        const int path = field(l, 2, "path");
        if ((to == LUA_TNIL) == (path == LUA_TNIL))
            starspeed::script::lua_fail(l, "lua_scene3d.give_place_path_places_path", {call});
        if (to != LUA_TNIL) {
            if (const auto found = find_place(l, -2, *d, call, "to")) {
                points.push_back(found->at);
                docked = found->turn;
            } else {
                missing = true;
            }
        } else if (path == LUA_TSTRING) {
            const auto* named = d->path(lua_tostring(l, -1));
            if (!named)
                starspeed::script::lua_fail(l, "lua_scene3d.set_has_no_path",
                                            {call, lua_tostring(l, -1)});
            for (const auto& p : *named)
                points.push_back(scene3d::fine_place(p));
        } else {
            if (path != LUA_TTABLE || lua_rawlen(l, -1) < 1)
                starspeed::script::lua_fail(l, "lua_scene3d.path_must_list_places", {call});
            const auto count = lua_rawlen(l, -1);
            if (count > scene3d::ceilings::path_points)
                starspeed::script::lua_fail(
                    l, "lua_scene3d.path_more_than_points_technical",
                    {call, static_cast<int>(scene3d::ceilings::path_points)});
            for (lua_Unsigned i = 1; i <= count; ++i) {
                lua_rawgeti(l, -1, static_cast<lua_Integer>(i));
                if (const auto found =
                        find_place(l, -1, *d, call, core::tr("lua_scene3d.place_path").c_str()))
                    points.push_back(found->at);
                else
                    missing = true;
                lua_pop(l, 1);
            }
        }
        lua_pop(l, 2);
        const auto curve = string_field(l, 2, "curve", call).value_or("line");
        if (curve != "line" && curve != "smooth")
            starspeed::script::lua_fail(l, "lua_scene3d.curve_must_line_smooth", {call});
        const auto ticks = ticks_field(l, 2, call, -1);
        if (ticks < 0)
            starspeed::script::lua_fail(l, "lua_scene3d.ticks_needed", {call});
        const auto how = ease_field(l, 2, call);
        const bool nose = flag_field(l, 2, "nose", call).value_or(false);
        // (A place of a body the star system has not, and optional: nothing is done.)
        if (missing) {
            log(*d, std::string("body:move ") + d->bodies().id_of(slot) +
                        ": not made (a place of a body the scene has not)");
            return 0;
        }
        if (arrive) {
            d->bodies().curve(slot, points.front(), leave, *arrive, ticks, nose, d->tick());
        } else {
            d->bodies().move(slot, std::move(points), curve == "smooth", ticks, how, nose,
                             d->tick());
        }
        // (To a docking place with its attitude: turned to it over the same ticks.)
        if (docked && !nose)
            d->bodies().turn(slot, *docked, ticks, how, d->tick());
        log(*d, std::string("body:move ") + d->bodies().id_of(slot) + " in " +
                    std::to_string(ticks) + " ticks");
        return 0;
    });
    method("where", [body_slot](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "body:where");
        push_units(l, d->bodies().at(slot));
        return 1;
    });
    method("going", [body_slot](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "body:going");
        push_units(l, d->bodies().going(slot, d->tick()));
        return 1;
    });
    method("place", [moved_slot, find_place, log](lua_State* l) {
        constexpr const char* call = "body:place";
        const auto [d, slot] = moved_slot(l, 1, call);
        luaL_checktype(l, 2, LUA_TTABLE);
        only_keys(l, 2, {"at", "turn"}, call);
        scene3d::vec64 at = d->bodies().at(slot);
        std::optional<std::array<scene3d::angle, 3>> turn;
        if (field(l, 2, "at") != LUA_TNIL) {
            const auto found = find_place(l, -1, *d, call, "at");
            if (!found) {
                log(*d, std::string("body:place ") + d->bodies().id_of(slot) +
                            ": not made (a place of a body the scene has not)");
                return 0;
            }
            at = found->at;
            turn = found->turn;
        }
        lua_pop(l, 1);
        if (field(l, 2, "turn") != LUA_TNIL)
            turn = angles_at(l, -1, call, "'turn'");
        lua_pop(l, 1);
        d->bodies().place(slot, at, turn, d->tick());
        log(*d, std::string("body:place ") + d->bodies().id_of(slot));
        return 0;
    });
    method("velocity", [moved_slot, log](lua_State* l) {
        constexpr const char* call = "body:velocity";
        const auto [d, slot] = moved_slot(l, 1, call);
        const auto v = three_at(l, 2, scene3d::ceilings::place, call,
                                core::tr("lua_scene3d.velocity_units_second").c_str());
        d->bodies().velocity(slot, scene3d::fine_place(v), d->tick());
        log(*d, std::string("body:velocity ") + d->bodies().id_of(slot));
        return 0;
    });
    method("turn", [moved_slot, log](lua_State* l) {
        constexpr const char* call = "body:turn";
        const auto [d, slot] = moved_slot(l, 1, call);
        luaL_checktype(l, 2, LUA_TTABLE);
        only_keys(l, 2, {"to", "ticks", "ease"}, call);
        if (field(l, 2, "to") == LUA_TNIL)
            starspeed::script::lua_fail(l, "lua_scene3d.needed_heading_pitch_roll_degrees", {call});
        const auto to = angles_at(l, -1, call, "'to'");
        lua_pop(l, 1);
        const auto ticks = ticks_field(l, 2, call, 0);
        d->bodies().turn(slot, to, ticks, ease_field(l, 2, call), d->tick());
        log(*d, std::string("body:turn ") + d->bodies().id_of(slot));
        return 0;
    });
    method("spin", [moved_slot, log](lua_State* l) {
        constexpr const char* call = "body:spin";
        const auto [d, slot] = moved_slot(l, 1, call);
        luaL_checktype(l, 2, LUA_TTABLE);
        only_keys(l, 2, {"dps"}, call);
        if (field(l, 2, "dps") == LUA_TNIL)
            starspeed::script::lua_fail(l, "lua_scene3d.dps_needed_degrees_second_about", {call});
        const auto dps = three_at(l, -1, 100000, call, "'dps'");
        lua_pop(l, 1);
        d->bodies().spin(slot, dps, d->tick());
        log(*d, std::string("body:spin ") + d->bodies().id_of(slot));
        return 0;
    });
    method("face", [st, m, scene, moved_slot, find_place, log](lua_State* l) {
        constexpr const char* call = "body:face";
        const auto [d, slot] = moved_slot(l, 1, call);
        luaL_checktype(l, 2, LUA_TTABLE);
        only_keys(l, 2, {"toward", "ticks"}, call);
        int target = -1;
        scene3d::vec64 toward;
        if (field(l, 2, "toward") == LUA_TNIL)
            starspeed::script::lua_fail(l, "lua_scene3d.toward_needed_body_place", {call});
        if (lua_getmetatable(l, -1)) {
            lua_pop(l, 1);
            const auto id =
                handle_id(l, -1, st->calls[m].body, scene(l, call).serial, call, "body");
            target = d->bodies().slot_of(id);
            if (target < 0)
                starspeed::script::lua_fail(l, "lua_scene3d.body_has_been_taken_out",
                                            {call, id.c_str()});
        } else if (const auto found = find_place(l, -1, *d, call, "toward")) {
            toward = found->at;
        } else {
            log(*d, std::string("body:face ") + d->bodies().id_of(slot) +
                        ": not made (a place of a body the scene has not)");
            return 0;
        }
        lua_pop(l, 1);
        d->bodies().face(slot, target, toward, ticks_field(l, 2, call, 0), d->tick());
        log(*d, std::string("body:face ") + d->bodies().id_of(slot));
        return 0;
    });
    method("follow", [st, m, scene, moved_slot, log](lua_State* l) {
        constexpr const char* call = "body:follow";
        const auto [d, slot] = moved_slot(l, 1, call);
        luaL_checktype(l, 2, LUA_TTABLE);
        only_keys(l, 2, {"of", "offset", "part", "turn"}, call);
        if (field(l, 2, "of") == LUA_TNIL)
            starspeed::script::lua_fail(l, "lua_scene3d.needed_body_keeps", {call});
        const auto id = handle_id(l, -1, st->calls[m].body, scene(l, call).serial, call, "body");
        lua_pop(l, 1);
        const int leader = d->bodies().slot_of(id);
        if (leader < 0 || leader == slot)
            starspeed::script::lua_fail(l, "lua_scene3d.must_another_body_scene", {call});
        // (Held by a part of the other's model.)
        const bool held = field(l, 2, "part") != LUA_TNIL, turned = field(l, 2, "turn") != LUA_TNIL;
        lua_pop(l, 2);
        if (turned && !held)
            return starspeed::script::lua_fail(l, "lua_scene3d.follow_turn_needs_part", {call});
        if (held) {
            auto given = json_at(l, 2, call);
            given.erase("of");
            given["by"] = id;
            const auto order = scene3d::read_hold(given, call);
            if (!order)
                return luaL_error(l, "%s", order.error().message.c_str());
            if (const auto done = d->hold(slot, *order); !done)
                return luaL_error(l, "%s: %s", call, done.error().message.c_str());
            log(*d, std::string("body:follow ") + d->bodies().id_of(slot) + " of " + id + " " +
                        order->part);
            return 0;
        }
        scene3d::vec64 offset;
        if (field(l, 2, "offset") != LUA_TNIL)
            offset = place_at(l, -1, call, "'offset'");
        lua_pop(l, 1);
        d->bodies().follow(slot, leader, offset, d->tick());
        log(*d, std::string("body:follow ") + d->bodies().id_of(slot) + " of " + id);
        return 0;
    });
    method("show", [body_slot, log](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "body:show");
        d->bodies().show(slot, true);
        log(*d, std::string("body:show ") + d->bodies().id_of(slot));
        return 0;
    });
    method("hide", [body_slot, log](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "body:hide");
        d->bodies().show(slot, false);
        log(*d, std::string("body:hide ") + d->bodies().id_of(slot));
        return 0;
    });
    method("remove", [moved_slot, log](lua_State* l) {
        const auto [d, slot] = moved_slot(l, 1, "body:remove");
        log(*d, std::string("body:remove ") + d->bodies().id_of(slot));
        d->bodies().remove(slot);
        return 0;
    });
    method("glow", [body_slot, log](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "body:glow");
        const lua_Integer level = luaL_checkinteger(l, 2);
        luaL_argcheck(l, level >= 0 && level <= 100, 2,
                      core::tr("lua_scene3d.whole_number_from_0_100").c_str());
        d->glow(slot, static_cast<int>(level));
        log(*d, std::string("body:glow ") + d->bodies().id_of(slot) + " " + std::to_string(level));
        return 0;
    });
    method("light", [body_slot, log](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "body:light");
        const std::string id = luaL_checkstring(l, 2);
        const lua_Integer level = luaL_checkinteger(l, 3);
        luaL_argcheck(l, level >= 0 && level <= 100, 3,
                      core::tr("lua_scene3d.whole_number_from_0_100").c_str());
        // (A pack without lighting, or one whose model has no lamps, plays the line as nothing.)
        if (const auto* lamps = d->lamps_of(slot)) {
            std::string known;
            bool found = false;
            for (const auto& lamp : *lamps) {
                found = found || lamp.id == id;
                known += (known.empty() ? "'" : ", '") + lamp.id + "'";
            }
            if (!found)
                return starspeed::script::lua_fail(
                    l, "lua_scene3d.body_light_model_body_has",
                    {d->bodies().id_of(slot).c_str(), id.c_str(), known.c_str()});
        }
        d->light(slot, id, static_cast<int>(level));
        log(*d, std::string("body:light ") + d->bodies().id_of(slot) + " " + id + " " +
                    std::to_string(level));
        return 0;
    });
    method("emit", [body_slot, log](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "body:emit");
        const std::string id = luaL_checkstring(l, 2);
        const lua_Integer level = luaL_checkinteger(l, 3);
        luaL_argcheck(l, level >= 0 && level <= 100, 3,
                      core::tr("lua_scene3d.whole_number_from_0_100").c_str());
        // (A pack without lighting, or one whose model has no emitters, plays the line as nothing.)
        if (const auto* emitters = d->emitters_of(slot)) {
            std::string known;
            bool found = false;
            for (const auto& emitter : *emitters) {
                found = found || emitter.id == id;
                known += (known.empty() ? "'" : ", '") + emitter.id + "'";
            }
            if (!found)
                return starspeed::script::lua_fail(
                    l, "lua_scene3d.body_emit_model_body_has",
                    {d->bodies().id_of(slot).c_str(), id.c_str(), known.c_str()});
        }
        d->emit(slot, id, static_cast<int>(level));
        log(*d, std::string("body:emit ") + d->bodies().id_of(slot) + " " + id + " " +
                    std::to_string(level));
        return 0;
    });
    method("animate", [moved_slot, log](lua_State* l) {
        constexpr const char* call = "body:animate";
        const auto [d, slot] = moved_slot(l, 1, call);
        scene3d::clip_order order;
        if (lua_type(l, 2) == LUA_TSTRING) {
            nlohmann::json given = nlohmann::json::object();
            if (!lua_isnoneornil(l, 3)) {
                luaL_checktype(l, 3, LUA_TTABLE);
                only_keys(l, 3, {"loop", "speed", "start", "blend"}, call);
                given = json_at(l, 3, call);
                // (A table with nothing in it is a list as much as an object.)
                if (!given.is_object())
                    given = nlohmann::json::object();
            }
            given["clip"] = lua_tostring(l, 2);
            auto read = scene3d::read_clip(given, "");
            if (!read)
                return luaL_error(l, "%s", read.error().message.c_str());
            order = std::move(*read);
        } else if (lua_type(l, 2) != LUA_TBOOLEAN || lua_toboolean(l, 2)) {
            return starspeed::script::lua_fail(l, "lua_scene3d.animate_clip_or_false", {call});
        } else if (!lua_isnoneornil(l, 3)) {
            luaL_checktype(l, 3, LUA_TTABLE);
            only_keys(l, 3, {"blend"}, call);
            order.blend = whole_field(l, 3, "blend", 0, scene3d::ceilings::ticks, call).value_or(0);
        }
        if (const auto played = d->animate(slot, order); !played)
            return luaL_error(l, "%s: %s", call, played.error().message.c_str());
        log(*d, std::string("body:animate ") + d->bodies().id_of(slot) + " " +
                    (order.clip.empty() ? std::string("-") : order.clip));
        const auto lasts = d->bodies().clip_of(slot).ticks(d->bodies().ticks_per_second());
        if (lasts)
            lua_pushinteger(l, static_cast<lua_Integer>(*lasts));
        else
            lua_pushnil(l);
        return 1;
    });
    // The named part of a body's model that a call moves.
    const auto part_of = [](lua_State* l, scene3d::director& d, int slot, int index,
                            const char* call) {
        const std::string part = luaL_checkstring(l, index);
        if (const auto known = d.has_part(slot, part); !known)
            luaL_error(l, "%s: %s", call, known.error().message.c_str());
        return part;
    };
    method("turn_part", [moved_slot, part_of, log](lua_State* l) {
        constexpr const char* call = "body:turn_part";
        const auto [d, slot] = moved_slot(l, 1, call);
        const std::string part = part_of(l, *d, slot, 2, call);
        luaL_checktype(l, 3, LUA_TTABLE);
        only_keys(l, 3, {"to", "ticks", "ease", "dps"}, call);
        const bool to = field(l, 3, "to") != LUA_TNIL, on = field(l, 3, "dps") != LUA_TNIL;
        if (to == on)
            return starspeed::script::lua_fail(l, "lua_scene3d.turn_part_to_or_dps", {call});
        if (on)
            d->bodies().spin_part(slot, part, three_at(l, -1, 100000, call, "'dps'"), d->tick());
        else
            d->bodies().turn_part(slot, part, angles_at(l, -2, call, "'to'"),
                                  ticks_field(l, 3, call, 0), ease_field(l, 3, call), d->tick());
        log(*d, std::string("body:turn_part ") + d->bodies().id_of(slot) + " " + part);
        return 0;
    });
    method("slide_part", [moved_slot, part_of, log](lua_State* l) {
        constexpr const char* call = "body:slide_part";
        const auto [d, slot] = moved_slot(l, 1, call);
        const std::string part = part_of(l, *d, slot, 2, call);
        luaL_checktype(l, 3, LUA_TTABLE);
        only_keys(l, 3, {"to", "ticks", "ease"}, call);
        if (field(l, 3, "to") != LUA_TTABLE || lua_rawlen(l, -1) != 3)
            return starspeed::script::lua_fail(l, "lua_scene3d.slide_part_to", {call});
        // (Parts of a unit too: a door of a small model goes less than a few.)
        std::array<std::int64_t, 3> to{};
        for (int k = 0; k < 3; ++k) {
            lua_rawgeti(l, -1, k + 1);
            int number = 0;
            const lua_Number v = lua_tonumberx(l, -1, &number);
            lua_pop(l, 1);
            if (!number || !(std::abs(v) <= static_cast<lua_Number>(scene3d::ceilings::place)))
                return starspeed::script::lua_fail(l, "lua_scene3d.slide_part_to", {call});
            to[static_cast<std::size_t>(k)] = std::llround(v * 256);
        }
        d->bodies().slide_part(slot, part, {to[0], to[1], to[2]}, ticks_field(l, 3, call, 0),
                               ease_field(l, 3, call), d->tick());
        log(*d, std::string("body:slide_part ") + d->bodies().id_of(slot) + " " + part);
        return 0;
    });
    method("express", [moved_slot, log](lua_State* l) {
        constexpr const char* call = "body:express";
        const auto [d, slot] = moved_slot(l, 1, call);
        std::string look;
        if (lua_type(l, 2) == LUA_TSTRING && lua_rawlen(l, 2) > 0)
            look = lua_tostring(l, 2);
        else if (lua_type(l, 2) != LUA_TBOOLEAN || lua_toboolean(l, 2))
            return starspeed::script::lua_fail(l, "lua_scene3d.express_name_or_false", {call});
        int level = 100;
        std::int64_t ticks = 0;
        auto ease = scene3d::ease::linear;
        if (!lua_isnoneornil(l, 3)) {
            luaL_checktype(l, 3, LUA_TTABLE);
            only_keys(l, 3, {"level", "ticks", "ease"}, call);
            level = static_cast<int>(
                whole_field(l, 3, "level", -most_level, most_level, call).value_or(100));
            ticks = ticks_field(l, 3, call, 0);
            ease = ease_field(l, 3, call);
        }
        if (const auto shown = d->express(slot, look, level, ticks, ease); !shown)
            return luaL_error(l, "%s: %s", call, shown.error().message.c_str());
        log(*d, std::string("body:express ") + d->bodies().id_of(slot) + " " +
                    (look.empty() ? std::string("-") : look));
        return 0;
    });
    method("shape", [moved_slot, log](lua_State* l) {
        constexpr const char* call = "body:shape";
        const auto [d, slot] = moved_slot(l, 1, call);
        const std::string shape = luaL_checkstring(l, 2);
        const lua_Integer level = luaL_checkinteger(l, 3);
        if (level < -most_level || level > most_level)
            return starspeed::script::lua_fail(l, "lua_scene3d.shape_level", {call});
        std::int64_t ticks = 0;
        auto ease = scene3d::ease::linear;
        if (!lua_isnoneornil(l, 4)) {
            luaL_checktype(l, 4, LUA_TTABLE);
            only_keys(l, 4, {"ticks", "ease"}, call);
            ticks = ticks_field(l, 4, call, 0);
            ease = ease_field(l, 4, call);
        }
        if (const auto taken = d->shape(slot, shape, static_cast<int>(level), ticks, ease); !taken)
            return luaL_error(l, "%s: %s", call, taken.error().message.c_str());
        log(*d, std::string("body:shape ") + d->bodies().id_of(slot) + " " + shape + " " +
                    std::to_string(level));
        return 0;
    });
    method("lights", [body_slot, log](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "body:lights");
        const lua_Integer bits = luaL_checkinteger(l, 2);
        luaL_argcheck(l, bits >= 0 && bits <= 255, 2,
                      core::tr("lua_scene3d.whole_number_from_0_255").c_str());
        d->bodies().set_lights(slot, static_cast<int>(bits));
        log(*d, std::string("body:lights ") + d->bodies().id_of(slot) + " " + std::to_string(bits));
        return 0;
    });
    lua_setfield(l, -2, "__index");
    // (A handler of the marks asks whose it is: two of the same body are equal.)
    lua_pushcfunction(l, [](lua_State* at) {
        const auto same = [at](const char* key) {
            lua_getfield(at, 1, key);
            lua_getfield(at, 2, key);
            const bool equal = lua_rawequal(at, -1, -2) != 0;
            lua_pop(at, 2);
            return equal;
        };
        lua_pushboolean(
            at, lua_istable(at, 1) && lua_istable(at, 2) && same("id") && same("scene") ? 1 : 0);
        return 1;
    });
    lua_setfield(l, -2, "__eq");
    calls.body = luaL_ref(l, LUA_REGISTRYINDEX);
    lua_newtable(l); // camera
    lua_pushliteral(l, "scene3d camera");
    lua_setfield(l, -2, "__name");
    calls.camera = luaL_ref(l, LUA_REGISTRYINDEX);
    lua_newtable(l); // cockpit
    lua_pushliteral(l, "scene3d cockpit");
    lua_setfield(l, -2, "__name");
    calls.cockpit = luaL_ref(l, LUA_REGISTRYINDEX);

    // The functions of `s`.
    lua_newtable(l);
    const auto fn = [&](const char* name, starspeed::script::host_function f) {
        lua_rawgeti(l, LUA_REGISTRYINDEX, mod.make_function(std::move(f)));
        lua_setfield(l, -2, name);
    };
    fn("where", [scene, find_place](lua_State* l) {
        constexpr const char* call = "s.where";
        auto& now = scene(l, "where");
        if (const auto found = find_place(l, 1, *now.scene, call, "a place"))
            push_units(l, found->at);
        else
            lua_pushnil(l);
        return 1;
    });
    fn("offset", [scene](lua_State* l) {
        scene(l, "offset");
        const auto heading = scene3d::angle_of_degrees(luaL_checkinteger(l, 1));
        const auto pitch = scene3d::angle_of_degrees(luaL_checkinteger(l, 2));
        const std::int64_t length = luaL_checkinteger(l, 3);
        luaL_argcheck(l, length >= -scene3d::ceilings::place && length <= scene3d::ceilings::place,
                      3, core::tr("lua_scene3d.length_within_worlds_range").c_str());
        const auto part = [](std::int64_t of, std::int32_t q30) {
            return (of * q30 + (std::int64_t{1} << 29)) >> 30;
        };
        const std::int64_t level = part(length, combat::wide::cos30(pitch));
        const std::array<std::int64_t, 3> out{part(level, combat::wide::sin30(heading)),
                                              part(level, combat::wide::cos30(heading)),
                                              part(length, combat::wide::sin30(pitch))};
        lua_createtable(l, 3, 0);
        for (int k = 0; k < 3; ++k) {
            lua_pushinteger(l, static_cast<lua_Integer>(out[static_cast<std::size_t>(k)]));
            lua_rawseti(l, -2, k + 1);
        }
        return 1;
    });
    fn("wait", [scene, log](lua_State* l) {
        auto& now = scene(l, "wait");
        const lua_Integer ticks = luaL_checkinteger(l, 1);
        luaL_argcheck(l, ticks >= 1 && ticks <= scene3d::ceilings::ticks, 1,
                      core::tr("lua_scene3d.number_ticks_from_1_2147483647").c_str());
        if (now.plain)
            return starspeed::script::lua_fail(l, "lua_scene3d.s_wait_scenes_on_skip");
        now.scene->wait_ticks(ticks);
        log(*now.scene, "wait " + std::to_string(ticks));
        return lua_mod::yield(l, 0);
    });
    fn("wait_for", [scene, body_slot, log](lua_State* l) {
        const auto [d, slot] = body_slot(l, 1, "s.wait_for");
        if (scene(l, "wait_for").plain)
            return starspeed::script::lua_fail(l, "lua_scene3d.s_wait_scenes_on_skip_on");
        d->wait_body(slot);
        log(*d, std::string("wait_for ") + d->bodies().id_of(slot));
        return lua_mod::yield(l, 0);
    });
    fn("wait_clip", [scene, body_slot, log](lua_State* l) {
        constexpr const char* call = "s.wait_clip";
        const auto [d, slot] = body_slot(l, 1, call);
        if (scene(l, "wait_clip").plain)
            return starspeed::script::lua_fail(l, "lua_scene3d.cannot_wait_here", {call});
        const auto& clip = d->bodies().clip_of(slot);
        if (!clip.ticks(d->bodies().ticks_per_second()))
            return starspeed::script::lua_fail(
                l, "lua_scene3d.wait_clip_loops",
                {call, d->bodies().id_of(slot).c_str(), clip.clip.c_str()});
        d->wait_clip(slot);
        log(*d, std::string("wait_clip ") + d->bodies().id_of(slot));
        return lua_mod::yield(l, 0);
    });
    fn("wait_mark", [scene, body_slot, log](lua_State* l) {
        constexpr const char* call = "s.wait_mark";
        const auto [d, slot] = body_slot(l, 1, call);
        const std::string mark = luaL_optstring(l, 2, "");
        if (scene(l, "wait_mark").plain)
            return starspeed::script::lua_fail(l, "lua_scene3d.cannot_wait_here", {call});
        // (A name that no clip of the model has would be waited for for ever.)
        std::string known;
        bool has = false;
        if (const auto moves = d->moves_of(slot))
            for (const auto& clip : (*moves)->clips)
                for (const auto& one : clip.marks) {
                    has = has || mark.empty() || one.name == mark;
                    if (const auto named = "'" + one.name + "'"; !known.contains(named))
                        known += (known.empty() ? "" : ", ") + named;
                }
        if (known.empty())
            return starspeed::script::lua_fail(l, "lua_scene3d.model_has_no_marks",
                                               {call, d->bodies().id_of(slot).c_str()});
        if (!has)
            return starspeed::script::lua_fail(
                l, "lua_scene3d.model_has_no_mark",
                {call, d->bodies().id_of(slot).c_str(), mark.c_str(), known.c_str()});
        log(*d, std::string("wait_mark ") + d->bodies().id_of(slot) +
                    (mark.empty() ? std::string() : " " + mark));
        d->wait_mark(slot, mark);
        return lua_mod::yield(l, 0);
    });
    fn("on_mark", [scene, log](lua_State* l) {
        auto& now = scene(l, "on_mark");
        if (!lua_isnoneornil(l, 1))
            luaL_checktype(l, 1, LUA_TFUNCTION);
        luaL_unref(l, LUA_REGISTRYINDEX, std::exchange(*now.on_mark, LUA_NOREF));
        if (!lua_isnoneornil(l, 1)) {
            lua_pushvalue(l, 1);
            *now.on_mark = luaL_ref(l, LUA_REGISTRYINDEX);
        }
        log(*now.scene, "on_mark");
        return 0;
    });
    fn("wait_part", [scene, body_slot, part_of, log](lua_State* l) {
        constexpr const char* call = "s.wait_part";
        const auto [d, slot] = body_slot(l, 1, call);
        std::string part = part_of(l, *d, slot, 2, call);
        if (scene(l, "wait_part").plain)
            return starspeed::script::lua_fail(l, "lua_scene3d.cannot_wait_here", {call});
        for (const auto& moved : d->bodies().parts_of(slot))
            if (moved.part == part && moved.turn.what == scene3d::turn_track::kind::spin)
                return starspeed::script::lua_fail(
                    l, "lua_scene3d.wait_part_spins",
                    {call, d->bodies().id_of(slot).c_str(), part.c_str()});
        log(*d, std::string("wait_part ") + d->bodies().id_of(slot) + " " + part);
        d->wait_part(slot, std::move(part));
        return lua_mod::yield(l, 0);
    });
    fn("tick", [scene](lua_State* l) {
        lua_pushinteger(l, static_cast<lua_Integer>(scene(l, "tick").scene->tick()));
        return 1;
    });
    fn("space", [scene](lua_State* l) {
        const auto& space = scene(l, "space").scene->setup().space;
        lua_pushinteger(l, space.width);
        lua_pushinteger(l, space.height);
        return 2;
    });
    fn("done", [scene, log](lua_State* l) {
        auto& now = scene(l, "done");
        now.scene->finish();
        log(*now.scene, "done");
        if (now.plain)
            return 0;
        return lua_mod::yield(l, 0);
    });
    fn("random", [scene](lua_State* l) {
        auto& now = scene(l, "random");
        const lua_Integer below = luaL_checkinteger(l, 1);
        luaL_argcheck(l, below > 0 && below <= 32767, 1,
                      core::tr("lua_scene3d.number_from_1_32767").c_str());
        lua_pushinteger(l, now.scene->random(static_cast<int>(below)));
        return 1;
    });
    fn("body", [st, m, scene](lua_State* l) {
        auto& now = scene(l, "body");
        const char* const id = luaL_checkstring(l, 1);
        if (now.scene->bodies().slot_of(id) < 0) {
            if (scene3d::system_body_name(id))
                return luaL_error(l, "s.body: %s", now.scene->body_problem(id).c_str());
            return starspeed::script::lua_fail(l, "lua_scene3d.s_body_scene_has_no", {id});
        }
        push_handle(l, st->calls[m].body, id, now.serial);
        return 1;
    });
    fn("spawn", [st, m, scene, find_place, log](lua_State* l) {
        auto& now = scene(l, "spawn");
        luaL_checktype(l, 1, LUA_TTABLE);
        // (A copy of the table; a place found from a body is found here, and not read with the
        // rest.)
        lua_newtable(l);
        lua_pushnil(l);
        while (lua_next(l, 1) != 0) {
            lua_pushvalue(l, -2);
            lua_insert(l, -2);
            lua_rawset(l, -4);
        }
        std::optional<scene3d::spot> found;
        const int at = field(l, 1, "at");
        if (at == LUA_TSTRING || (at == LUA_TTABLE && lua_rawlen(l, -1) == 0)) {
            found = find_place(l, -1, *now.scene, "s.spawn", "at");
            if (!found)
                return starspeed::script::lua_fail(l, "lua_scene3d.s_spawn_bodys_not_optional");
            lua_pushnil(l);
            lua_setfield(l, -3, "at");
        }
        lua_pop(l, 1);
        const auto record = scene3d::read_body(json_at(l, -1, "s.spawn"), "s.spawn");
        lua_pop(l, 1);
        if (!record)
            return luaL_error(l, "%s", record.error().message.c_str());
        auto made = now.scene->bodies().add(*record, now.scene->setup().models, now.scene->tick());
        if (!made)
            return luaL_error(l, "s.spawn: %s", made.error().message.c_str());
        if (!record->animate.clip.empty())
            if (const auto played = now.scene->animate(*made, record->animate); !played)
                return luaL_error(l, "s.spawn: %s", played.error().message.c_str());
        if (!record->expression.empty())
            if (const auto shown = now.scene->express(*made, record->expression); !shown)
                return luaL_error(l, "s.spawn: %s", shown.error().message.c_str());
        if (record->held)
            if (const auto held = now.scene->hold(*made, *record->held); !held)
                return luaL_error(l, "s.spawn: %s", held.error().message.c_str());
        if (found) {
            auto turn = found->turn;
            if (!turn && record->turn != std::array<int, 3>{})
                turn = std::array<scene3d::angle, 3>{scene3d::angle_of_degrees(record->turn[0]),
                                                     scene3d::angle_of_degrees(record->turn[1]),
                                                     scene3d::angle_of_degrees(record->turn[2])};
            now.scene->bodies().place(*made, found->at, turn, now.scene->tick());
        }
        log(*now.scene, "spawn " + record->id + " (" + record->set + ":" + record->entry + ")");
        push_handle(l, st->calls[m].body, record->id, now.serial);
        return 1;
    });
    fn("camera", [st, m, scene](lua_State* l) {
        auto& now = scene(l, "camera");
        const char* const id = luaL_checkstring(l, 1);
        if (now.scene->camera_of(id) < 0)
            return starspeed::script::lua_fail(l, "lua_scene3d.s_camera_scene_has_no", {id});
        push_handle(l, st->calls[m].camera, id, now.serial);
        return 1;
    });
    fn("new_camera", [st, m, scene, log](lua_State* l) {
        constexpr const char* call = "s.new_camera";
        auto& now = scene(l, "new_camera");
        luaL_checktype(l, 1, LUA_TTABLE);
        // (A copy of the table, the bodies it names by their handles named by their ids.)
        lua_newtable(l);
        lua_pushnil(l);
        while (lua_next(l, 1) != 0) {
            lua_pushvalue(l, -2);
            lua_insert(l, -2);
            lua_rawset(l, -4);
        }
        for (const char* key : {"of", "target", "look"}) {
            if (field(l, 1, key) == LUA_TTABLE) {
                const auto id = handle_id(l, -1, st->calls[m].body, now.serial, call, "body");
                lua_pushstring(l, id.c_str());
                lua_setfield(l, -3, key);
            }
            lua_pop(l, 1);
        }
        auto given = json_at(l, -1, call);
        lua_pop(l, 1);
        const auto id = given.is_object() && given.contains("id") && given["id"].is_string()
                            ? given["id"].get<std::string>()
                            : std::string();
        if (!scene3d::scene_name(id))
            return starspeed::script::lua_fail(l, "lua_scene3d.s_new_camera_id_must");
        given.erase("id");
        auto record = scene3d::read_camera(given, id, "s.new_camera");
        if (!record)
            return luaL_error(l, "%s", record.error().message.c_str());
        for (const auto& [key, id] :
             {std::pair{"of", &record->of}, std::pair{"target", &record->target},
              std::pair{"look", &record->look}})
            if (!id->empty() && !scene3d::system_body_name(*id) &&
                now.scene->bodies().slot_of(*id) < 0)
                return starspeed::script::lua_fail(l, "lua_scene3d.s_new_camera_names_which",
                                                   {key, id->c_str()});
        if (auto made = now.scene->add_camera(std::move(*record)); !made)
            return starspeed::script::lua_fail(l, "lua_scene3d.s_new_camera",
                                               {made.error().message.c_str()});
        log(*now.scene, std::string("new_camera ") + id);
        push_handle(l, st->calls[m].camera, id, now.serial);
        return 1;
    });
    fn("view", [st, m, scene, log](lua_State* l) {
        constexpr const char* call = "s.view";
        auto& now = scene(l, "view");
        const auto& c = st->calls[m];
        const bool cockpit = is_handle(l, 1, c.cockpit);
        if (!cockpit && !is_handle(l, 1, c.camera))
            return starspeed::script::lua_fail(l, "lua_scene3d.camera_cockpit_wanted_s_camera",
                                               {call});
        const auto id = handle_id(l, 1, cockpit ? c.cockpit : c.camera, now.serial, call,
                                  cockpit ? "cockpit" : "camera");
        std::int64_t blend = 0;
        auto how = scene3d::ease::in_out;
        std::optional<scene3d::cockpit_record::hud_kind> hud;
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            only_keys(l, 2, {"blend", "ease", "hud"}, call);
            if (const auto named = string_field(l, 2, "hud", call)) {
                if (!cockpit)
                    return starspeed::script::lua_fail(
                        l, "lua_scene3d.hud_cockpits_camera_has_none", {call});
                if (*named == "layout")
                    hud = scene3d::cockpit_record::hud_kind::layout;
                else if (*named == "plain")
                    hud = scene3d::cockpit_record::hud_kind::plain;
                else if (*named == "none")
                    hud = scene3d::cockpit_record::hud_kind::none;
                else
                    return starspeed::script::lua_fail(l, "lua_scene3d.hud_must_layout_plain_none",
                                                       {call});
                if (hud == scene3d::cockpit_record::hud_kind::layout &&
                    now.scene->cockpit(now.scene->cockpit_of(id))->layout ==
                        scene3d::cockpit_record::layout_kind::none)
                    return starspeed::script::lua_fail(
                        l, "lua_scene3d.hud_layout_instruments_layout_which", {call, id.c_str()});
            }
            blend = whole_field(l, 2, "blend", 0, scene3d::ceilings::ticks, call).value_or(0);
            if (cockpit) {
                const bool eased = field(l, 2, "ease") != LUA_TNIL;
                lua_pop(l, 1);
                if (blend > 0 || eased)
                    return starspeed::script::lua_fail(
                        l, "lua_scene3d.cockpit_cut_blend_between_outside", {call});
            }
            if (const auto named = string_field(l, 2, "ease", call)) {
                const auto e = scene3d::ease_named(*named);
                if (!e)
                    return starspeed::script::lua_fail(l, "lua_scene3d.s_view_ease_must_linear");
                how = *e;
            }
        }
        if (cockpit) {
            now.scene->view_cockpit(now.scene->cockpit_of(id), hud);
            log(*now.scene, std::string("view cockpit ") + id);
            return 0;
        }
        now.scene->view(now.scene->camera_of(id), blend, how);
        log(*now.scene,
            "view " + id +
                (blend > 0 ? (std::string(" blended over ") + std::to_string(blend) + " ticks")
                           : std::string()));
        return 0;
    });
    fn("cockpit", [st, m, scene](lua_State* l) {
        auto& now = scene(l, "cockpit");
        const char* const id = luaL_checkstring(l, 1);
        if (now.scene->cockpit_of(id) < 0)
            return starspeed::script::lua_fail(l, "lua_scene3d.s_cockpit_scene_has_no", {id});
        push_handle(l, st->calls[m].cockpit, id, now.serial);
        return 1;
    });
    fn("new_cockpit", [st, m, scene, log](lua_State* l) {
        constexpr const char* call = "s.new_cockpit";
        auto& now = scene(l, "new_cockpit");
        luaL_checktype(l, 1, LUA_TTABLE);
        // (A copy of the table, the body it is of named by its handle named by its id.)
        lua_newtable(l);
        lua_pushnil(l);
        while (lua_next(l, 1) != 0) {
            lua_pushvalue(l, -2);
            lua_insert(l, -2);
            lua_rawset(l, -4);
        }
        if (field(l, 1, "of") == LUA_TTABLE) {
            const auto id = handle_id(l, -1, st->calls[m].body, now.serial, call, "body");
            lua_pushstring(l, id.c_str());
            lua_setfield(l, -3, "of");
        }
        lua_pop(l, 1);
        auto given = json_at(l, -1, call);
        lua_pop(l, 1);
        const auto id = given.is_object() && given.contains("id") && given["id"].is_string()
                            ? given["id"].get<std::string>()
                            : std::string();
        if (!scene3d::scene_name(id))
            return starspeed::script::lua_fail(l, "lua_scene3d.id_must_name_1_24", {call});
        given.erase("id");
        auto record = scene3d::read_cockpit(given, id, call);
        if (!record)
            return luaL_error(l, "%s", record.error().message.c_str());
        if (auto made = now.scene->add_cockpit(std::move(*record)); !made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        log(*now.scene, std::string("new_cockpit ") + id);
        push_handle(l, st->calls[m].cockpit, id, now.serial);
        return 1;
    });
    fn("readings", [st, m, scene, log](lua_State* l) {
        constexpr const char* call = "s.readings";
        auto& now = scene(l, "readings");
        const auto id = handle_id(l, 1, st->calls[m].cockpit, now.serial, call, "cockpit");
        luaL_checktype(l, 2, LUA_TTABLE);
        only_keys(l, 2,
                  {"speed", "throttle", "hull", "shields", "fuel", "missiles", "gun_wait", "target",
                   "target_hull", "message", "lamps", "charge", "flight_path", "label", "label_dim",
                   "compass"},
                  call);
        const int number = now.scene->cockpit_of(id);
        // (What is not given stays as it was.)
        auto r = *now.scene->readings(number);
        // (Any whole number a reading holds: the instruments show what is past their ends at them.)
        constexpr std::int64_t least = INT32_MIN, most = INT32_MAX;
        if (const auto v = whole_field(l, 2, "speed", least, most, call))
            r.speed = static_cast<int>(*v);
        if (const auto v = whole_field(l, 2, "throttle", least, most, call))
            r.throttle = static_cast<int>(*v);
        if (const auto v = whole_field(l, 2, "hull", 0, 100, call))
            r.hull = static_cast<int>(*v);
        if (const auto v = whole_field(l, 2, "fuel", least, most, call))
            r.fuel = static_cast<int>(*v);
        if (const auto v = whole_field(l, 2, "missiles", least, most, call))
            r.missiles = static_cast<int>(*v);
        if (const auto v = whole_field(l, 2, "gun_wait", least, most, call))
            r.gun_wait = static_cast<int>(*v);
        if (const auto v = whole_field(l, 2, "target_hull", 0, 100, call))
            r.target_hull = static_cast<int>(*v);
        if (const auto v = whole_field(l, 2, "charge", 0, 100, call))
            r.charge = static_cast<int>(*v);
        if (const int going = field(l, 2, "flight_path");
            going == LUA_TBOOLEAN && !lua_toboolean(l, -1))
            r.flight_path.reset();
        else if (going != LUA_TNIL)
            r.flight_path = three_at(l, -1, scene3d::ceilings::place, call,
                                     core::tr("lua_scene3d.flight_path_way_body_goes").c_str());
        lua_pop(l, 1);
        if (const int named = field(l, 2, "label");
            named == LUA_TBOOLEAN && !lua_toboolean(l, -1)) {
            r.label.clear();
            lua_pop(l, 1);
        } else {
            lua_pop(l, 1);
            if (const auto words = string_field(l, 2, "label", call)) {
                if (words->size() > scene3d::ceilings::message)
                    return starspeed::script::lua_fail(
                        l, "lua_scene3d.label_has_more_than_letters",
                        {call, static_cast<int>(scene3d::ceilings::message)});
                r.label = *words;
            }
        }
        if (const auto dim = flag_field(l, 2, "label_dim", call))
            r.label_dim = *dim;
        if (const int compass = field(l, 2, "compass");
            compass == LUA_TBOOLEAN && !lua_toboolean(l, -1)) {
            r.compass.reset();
            lua_pop(l, 1);
        } else if (compass == LUA_TTABLE) {
            constexpr const char* what = "s.readings: compass";
            const int at = lua_gettop(l);
            only_keys(l, at, {"bearing", "elevation", "name", "in_sight"}, what);
            scene3d::cockpit_readings::compass_place c;
            c.bearing =
                static_cast<int>(whole_field(l, at, "bearing", -360, 360, what).value_or(0));
            c.elevation =
                static_cast<int>(whole_field(l, at, "elevation", -90, 90, what).value_or(0));
            c.name = string_field(l, at, "name", what).value_or("");
            if (c.name.size() > scene3d::ceilings::message)
                return starspeed::script::lua_fail(
                    l, "lua_scene3d.name_has_more_than_letters",
                    {what, static_cast<int>(scene3d::ceilings::message)});
            c.in_sight = flag_field(l, at, "in_sight", what).value_or(false);
            lua_pop(l, 1);
            r.compass = std::move(c);
        } else {
            lua_pop(l, 1);
            if (compass != LUA_TNIL)
                return starspeed::script::lua_fail(
                    l, "lua_scene3d.compass_must_table_bearing_elevation", {call});
        }
        if (field(l, 2, "shields") != LUA_TNIL) {
            if (!lua_istable(l, -1) || lua_rawlen(l, -1) != 2)
                return starspeed::script::lua_fail(l, "lua_scene3d.shields_must_two_whole_numbers",
                                                   {call});
            std::array<int, 2> both{};
            for (int k = 0; k < 2; ++k) {
                lua_rawgeti(l, -1, k + 1);
                int whole = 0;
                const lua_Integer v = lua_tointegerx(l, -1, &whole);
                lua_pop(l, 1);
                if (!whole || v < 0 || v > 100)
                    return starspeed::script::lua_fail(
                        l, "lua_scene3d.shields_must_two_whole_numbers", {call});
                both[static_cast<std::size_t>(k)] = static_cast<int>(v);
            }
            r.shields = both;
        }
        lua_pop(l, 1);
        const int target = field(l, 2, "target");
        if (target == LUA_TBOOLEAN && !lua_toboolean(l, -1)) {
            r.target.clear();
        } else if (target == LUA_TTABLE) {
            r.target = handle_id(l, -1, st->calls[m].body, now.serial, call, "body");
        } else if (target == LUA_TSTRING) {
            r.target = lua_tostring(l, -1);
            if (now.scene->bodies().slot_of(r.target) < 0)
                return starspeed::script::lua_fail(l, "lua_scene3d.target_names_which_no_body",
                                                   {call, r.target.c_str()});
        } else if (target != LUA_TNIL) {
            return starspeed::script::lua_fail(l, "lua_scene3d.target_must_body_false_none",
                                               {call});
        }
        lua_pop(l, 1);
        if (const auto words = string_field(l, 2, "message", call)) {
            if (words->size() > scene3d::ceilings::message)
                return starspeed::script::lua_fail(
                    l, "lua_scene3d.message_has_more_than_letters",
                    {call, static_cast<int>(scene3d::ceilings::message)});
            r.message = *words;
        }
        const int lamps = field(l, 2, "lamps");
        if (lamps == LUA_TBOOLEAN && !lua_toboolean(l, -1)) {
            r.lamps.reset();
        } else if (lamps == LUA_TTABLE) {
            const auto count = lua_rawlen(l, -1);
            if (count > screens::cockpit_indicator::most)
                return starspeed::script::lua_fail(
                    l, "lua_scene3d.lamps_list_layouts_lamps_most",
                    {call, static_cast<int>(screens::cockpit_indicator::most)});
            std::vector<bool> lit;
            for (lua_Unsigned i = 1; i <= count; ++i) {
                lua_rawgeti(l, -1, static_cast<lua_Integer>(i));
                if (lua_type(l, -1) != LUA_TBOOLEAN)
                    return starspeed::script::lua_fail(l, "lua_scene3d.each_lamps_must_true_false",
                                                       {call});
                lit.push_back(lua_toboolean(l, -1) != 0);
                lua_pop(l, 1);
            }
            r.lamps = std::move(lit);
        } else if (lamps != LUA_TNIL) {
            return starspeed::script::lua_fail(l, "lua_scene3d.lamps_must_list_true_false", {call});
        }
        lua_pop(l, 1);
        now.scene->set_readings(number, std::move(r));
        log(*now.scene, "readings " + id);
        return 0;
    });
    fn("shake", [scene, log](lua_State* l) {
        auto& now = scene(l, "shake");
        const lua_Integer amount = luaL_checkinteger(l, 1);
        luaL_argcheck(l, amount >= 0 && amount <= 256, 1,
                      core::tr("lua_scene3d.whole_number_from_0_256").c_str());
        const lua_Integer ticks = luaL_checkinteger(l, 2);
        luaL_argcheck(l, ticks >= 1 && ticks <= scene3d::ceilings::ticks, 2,
                      core::tr("lua_scene3d.number_ticks_from_1_2147483647").c_str());
        now.scene->shake(static_cast<int>(amount), ticks);
        log(*now.scene, std::string("shake ") + std::to_string(amount) + " over " +
                            std::to_string(ticks) + " ticks");
        return 0;
    });
    // ---- the drive ------------------------------------------------------------------------------
    // s.drive(level, {ticks, ease, along}) or s.drive{to, ticks, ease, along}.
    fn("drive", [st, m, scene, log](lua_State* l) {
        constexpr const char* call = "s.drive";
        auto& now = scene(l, "drive");
        int options = 0;
        lua_Integer level = 0;
        if (lua_type(l, 1) == LUA_TTABLE) {
            only_keys(l, 1, {"to", "ticks", "ease", "along"}, call);
            const auto to = whole_field(l, 1, "to", 0, 100, call);
            if (!to)
                return starspeed::script::lua_fail(l, "lua_scene3d.needed_rush_from_0_100", {call});
            level = *to;
            options = 1;
        } else {
            int whole = 0;
            level = lua_tointegerx(l, 1, &whole);
            if (lua_type(l, 1) != LUA_TNUMBER || !whole || level < 0 || level > 100)
                return starspeed::script::lua_fail(l, "lua_scene3d.rush_must_whole_number_from",
                                                   {call});
            if (!lua_isnoneornil(l, 2)) {
                luaL_checktype(l, 2, LUA_TTABLE);
                only_keys(l, 2, {"ticks", "ease", "along"}, call);
                options = 2;
            }
        }
        std::int64_t ticks = 0;
        auto how = scene3d::ease::linear;
        std::optional<int> along;
        if (options > 0) {
            ticks = ticks_field(l, options, call, 0);
            how = ease_field(l, options, call);
            // (`along`: a body by its handle or its id, or false for none; left out, the one
            // before.)
            const int type = field(l, options, "along");
            if (type == LUA_TBOOLEAN && lua_toboolean(l, -1) == 0) {
                along = -1;
            } else if (type == LUA_TSTRING || type == LUA_TTABLE) {
                const std::string id = type == LUA_TSTRING ? std::string(lua_tostring(l, -1))
                                                           : handle_id(l, -1, st->calls[m].body,
                                                                       now.serial, call, "body");
                const int slot = now.scene->bodies().slot_of(id);
                if (slot < 0) {
                    if (scene3d::system_body_name(id))
                        return luaL_error(l, "%s: 'along': %s", call,
                                          now.scene->body_problem(id).c_str());
                    return starspeed::script::lua_fail(l, "lua_scene3d.along_scene_has_no_body",
                                                       {call, id.c_str()});
                }
                along = slot;
            } else if (type != LUA_TNIL) {
                return starspeed::script::lua_fail(l, "lua_scene3d.along_must_body_false_none",
                                                   {call});
            }
            lua_pop(l, 1);
        }
        now.scene->drive(static_cast<int>(level), ticks, how);
        if (along)
            now.scene->drive_along(*along);
        log(*now.scene,
            "drive " + std::to_string(level) +
                (ticks > 0 ? (std::string(" over ") + std::to_string(ticks) + " ticks") : "") +
                (along ? *along >= 0 ? " along " + now.scene->bodies().id_of(*along)
                                     : " along nothing"
                       : std::string()));
        return 0;
    });
    // ---- effects --------------------------------------------------------------------------------
    // The body a key names, by its handle or its id (-1: the key is not given).
    const auto body_at_key = [st, m, scene](lua_State* l, int index, const char* key,
                                            const char* call) -> int {
        auto& now = scene(l, call);
        const int type = field(l, index, key);
        if (type == LUA_TNIL) {
            lua_pop(l, 1);
            return -1;
        }
        std::string id;
        if (type == LUA_TSTRING)
            id = lua_tostring(l, -1);
        else
            id = handle_id(l, -1, st->calls[m].body, now.serial, call, "body");
        lua_pop(l, 1);
        const int slot = now.scene->bodies().slot_of(id);
        if (slot < 0) {
            if (scene3d::system_body_name(id))
                luaL_error(l, "%s: '%s': %s", call, key, now.scene->body_problem(id).c_str());
            starspeed::script::lua_fail(l, "lua_scene3d.scene_has_no_body",
                                        {call, key, id.c_str()});
        }
        return slot;
    };
    // A body or a place a key names: the body's slot (or -1) and the place (none: a place of a
    // body the scene has not, and optional).
    struct body_or_place {
        int body = -1;
        std::optional<scene3d::vec64> at;
    };
    const auto body_or_place_at = [st, m, scene, find_place,
                                   body_at_key](lua_State* l, int index, const char* key,
                                                const char* call) -> body_or_place {
        auto& now = scene(l, call);
        body_or_place out;
        const int type = field(l, index, key);
        const bool handle = type == LUA_TTABLE && is_handle(l, -1, st->calls[m].body);
        const bool id =
            type == LUA_TSTRING && now.scene->bodies().slot_of(lua_tostring(l, -1)) >= 0;
        lua_pop(l, 1);
        if (handle || id) {
            out.body = body_at_key(l, index, key, call);
            out.at = now.scene->bodies().at(out.body);
            return out;
        }
        field(l, index, key);
        if (const auto found = find_place(l, -1, *now.scene, call, key))
            out.at = found->at;
        lua_pop(l, 1);
        return out;
    };
    // The sound a key names: a cue, or false for none (none: not given).
    const auto sound_at = [scene](lua_State* l, int index,
                                  const char* call) -> std::optional<std::string> {
        auto& now = scene(l, call);
        const int type = field(l, index, "sound");
        if (type == LUA_TBOOLEAN && !lua_toboolean(l, -1)) {
            lua_pop(l, 1);
            return std::string();
        }
        lua_pop(l, 1);
        if (type != LUA_TNIL && type != LUA_TSTRING)
            starspeed::script::lua_fail(l, "lua_scene3d.sound_must_cues_name_false", {call});
        auto cue = string_field(l, index, "sound", call);
        // (An effect's sound has no handle to stop it by: one that plays until it is stopped is
        // for s.sound.)
        if (cue && now.scene->loops(*cue))
            starspeed::script::lua_fail(l, "lua_scene3d.sound_plays_until_stopped_play",
                                        {call, cue->c_str()});
        return cue;
    };
    const auto weapon_at = [](lua_State* l, int index, const char* call) {
        const auto named = string_field(l, index, "weapon", call).value_or("bolt");
        using w = combat::strike::weapon;
        for (const auto& [name, how] :
             {std::pair{"bolt", w::bolt}, std::pair{"missile", w::missile},
              std::pair{"ram", w::ram}, std::pair{"beam", w::beam}, std::pair{"ray", w::ray}})
            if (named == name)
                return how;
        starspeed::script::lua_fail(l, "lua_scene3d.weapon_must_bolt_missile_ram", {call});
        return w::bolt;
    };
    const auto result_at = [](lua_State* l, int index, const char* call) {
        const auto named = string_field(l, index, "result", call).value_or("hull");
        using r = combat::strike::result;
        if (named == "hull")
            return r::hull;
        if (named == "shield")
            return r::shield;
        if (named == "turned")
            return r::turned;
        starspeed::script::lua_fail(l, "lua_scene3d.result_must_hull_shield_turned", {call});
        return r::hull;
    };
    // A blow's keys (`weapon`, `result`, `damage`, `flash`, `sound`) into `order`.
    const auto blow_keys = [weapon_at, result_at, sound_at](lua_State* l, int index,
                                                            scene3d::hit_order& order,
                                                            const char* call) {
        order.how = weapon_at(l, index, call);
        order.what = result_at(l, index, call);
        if (const auto v = whole_field(l, index, "damage", 0, 1000000, call))
            order.damage = static_cast<int>(*v);
        if (const auto v = whole_field(l, index, "flash", 0, scene3d::ceilings::ticks, call))
            order.flash = *v;
        order.sound = sound_at(l, index, call).value_or("");
    };
    fn("blast", [scene, body_at_key, find_place, sound_at, log](lua_State* l) {
        constexpr const char* call = "s.blast";
        auto& now = scene(l, "blast");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"body", "at", "radius", "keep_velocity", "sound"}, call);
        scene3d::blast_order order;
        order.body = body_at_key(l, 1, "body", call);
        const bool at = field(l, 1, "at") != LUA_TNIL;
        if ((order.body >= 0) == at)
            return starspeed::script::lua_fail(l, "lua_scene3d.give_body_body_blown_up", {call});
        if (at) {
            const auto found = find_place(l, -1, *now.scene, call, "at");
            lua_pop(l, 1);
            if (!found) {
                log(*now.scene, "blast: not made (a place of a body the scene has not)");
                return 0;
            }
            order.at = found->at;
        } else {
            lua_pop(l, 1);
        }
        if (const auto r = whole_field(l, 1, "radius", 1, scene3d::ceilings::place, call))
            order.radius = static_cast<std::int32_t>(*r);
        else if (at)
            return starspeed::script::lua_fail(l, "lua_scene3d.blast_place_needs_radius_whole",
                                               {call});
        order.keep_velocity = flag_field(l, 1, "keep_velocity", call).value_or(false);
        order.sound = sound_at(l, 1, call);
        if (auto made = now.scene->blast(order); !made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        return 0;
    });
    fn("burst", [scene, body_at_key, find_place, log](lua_State* l) {
        constexpr const char* call = "s.burst";
        auto& now = scene(l, "burst");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"effect", "body", "at", "offset", "facing", "level"}, call);
        scene3d::particle_burst order;
        const auto effect = string_field(l, 1, "effect", call);
        if (!effect)
            return starspeed::script::lua_fail(l, "lua_scene3d.effect_needed_name_kind_particles",
                                               {call});
        order.effect = *effect;
        // (A pack without lighting plays the line as nothing.)
        if (const auto& kinds = now.scene->setup().particles; !kinds.empty()) {
            const auto kind = kinds.find(order.effect);
            if (kind == kinds.end())
                return starspeed::script::lua_fail(l, "lua_scene3d.content_particles_json_has_no",
                                                   {call, order.effect.c_str()});
            if (kind->second.burst <= 0)
                return starspeed::script::lua_fail(l, "lua_scene3d.kind_particles_has_no_burst",
                                                   {call, order.effect.c_str()});
        }
        order.body = body_at_key(l, 1, "body", call);
        const bool at = field(l, 1, "at") != LUA_TNIL;
        if ((order.body >= 0) == at)
            return starspeed::script::lua_fail(l, "lua_scene3d.give_body_body_leaves_place",
                                               {call});
        if (at) {
            const auto found = find_place(l, -1, *now.scene, call, "at");
            lua_pop(l, 1);
            if (!found) {
                log(*now.scene, "burst: not made (a place of a body the scene has not)");
                return 0;
            }
            order.at = found->at;
        } else {
            lua_pop(l, 1);
        }
        const auto whole_units = [&](const char* key, const char* named, scene3d::vec64& to) {
            if (field(l, 1, key) != LUA_TNIL)
                to = place_at(l, -1, call, named);
            lua_pop(l, 1);
        };
        whole_units("offset", "'offset'", order.offset);
        whole_units("facing", "'facing'", order.facing);
        if (at && order.offset != scene3d::vec64{})
            return starspeed::script::lua_fail(l, "lua_scene3d.offset_goes_body_leave_out", {call});
        if (order.facing == scene3d::vec64{})
            return starspeed::script::lua_fail(l, "lua_scene3d.facing_way_goes_must_not", {call});
        if (const auto v = whole_field(l, 1, "level", 1, 100, call))
            order.level = static_cast<int>(*v);
        log(*now.scene, "burst " + order.effect);
        now.scene->burst(std::move(order));
        return 0;
    });
    fn("hit", [scene, body_at_key, body_or_place_at, blow_keys](lua_State* l) {
        constexpr const char* call = "s.hit";
        auto& now = scene(l, "hit");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"body", "weapon", "result", "from", "offset", "damage", "flash", "sound"},
                  call);
        scene3d::hit_order order;
        order.body = body_at_key(l, 1, "body", call);
        if (order.body < 0)
            return starspeed::script::lua_fail(l, "lua_scene3d.body_needed_body_struck", {call});
        blow_keys(l, 1, order, call);
        if (field(l, 1, "offset") != LUA_TNIL)
            order.offset = place_at(l, -1, call, "'offset'");
        lua_pop(l, 1);
        if (field(l, 1, "from") != LUA_TNIL) {
            lua_pop(l, 1);
            order.from = body_or_place_at(l, 1, "from", call).at;
        } else {
            lua_pop(l, 1);
        }
        now.scene->hit(order);
        return 0;
    });
    fn("flash", [scene, body_at_key, log](lua_State* l) {
        constexpr const char* call = "s.flash";
        auto& now = scene(l, "flash");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"body", "ticks", "shield"}, call);
        const int body = body_at_key(l, 1, "body", call);
        if (body < 0)
            return starspeed::script::lua_fail(l, "lua_scene3d.body_needed", {call});
        const bool shield = flag_field(l, 1, "shield", call).value_or(false);
        // (As long as a fight's blow lights a body, where no ticks are given.)
        const int frame = std::max(1, now.scene->setup().env.frame_ticks);
        const auto ticks = ticks_field(l, 1, call, 4 * (shield ? frame / 2 : frame));
        now.scene->flash(body, ticks, shield);
        log(*now.scene, std::string("flash ") + now.scene->bodies().id_of(body) + " for " +
                            std::to_string(ticks) + " ticks" + (shield ? " (its shield)" : ""));
        return 0;
    });
    fn("beam", [scene, body_at_key](lua_State* l) {
        constexpr const char* call = "s.beam";
        auto& now = scene(l, "beam");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"from", "to", "ticks"}, call);
        const int from = body_at_key(l, 1, "from", call);
        const int to = body_at_key(l, 1, "to", call);
        if (from < 0 || to < 0)
            return starspeed::script::lua_fail(l, "lua_scene3d.from_needed_bodies", {call});
        if (from == to)
            return starspeed::script::lua_fail(l, "lua_scene3d.beam_from_one_body_another", {call});
        const auto ticks = ticks_field(l, 1, call, 0);
        if (ticks < 1)
            return starspeed::script::lua_fail(l, "lua_scene3d.ticks_needed_1_more", {call});
        if (auto made = now.scene->beam(from, to, ticks); !made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        return 0;
    });
    fn("shoot", [scene, body_or_place_at, blow_keys, sound_at](lua_State* l) {
        constexpr const char* call = "s.shoot";
        auto& now = scene(l, "shoot");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1,
                  {"from", "to", "model", "speed", "effect", "weapon", "result", "damage", "flash",
                   "radius", "sound"},
                  call);
        scene3d::shot_order order;
        for (const char* key : {"from", "to"})
            if (field(l, 1, key) == LUA_TNIL)
                return starspeed::script::lua_fail(l, "lua_scene3d.needed_body_place", {call, key});
            else
                lua_pop(l, 1);
        const auto from = body_or_place_at(l, 1, "from", call);
        const auto to = body_or_place_at(l, 1, "to", call);
        if (!from.at || !to.at) {
            now.scene->note("shoot: not made (a place of a body the scene has not)");
            lua_pushinteger(l, 0);
            return 1;
        }
        order.from = from.body;
        order.start = *from.at;
        order.target = to.body;
        order.to = *to.at;
        if (from.body >= 0 && from.body == to.body)
            return starspeed::script::lua_fail(l, "lua_scene3d.shot_goes_from_one_body", {call});
        const auto model = string_field(l, 1, "model", call).value_or("ships:4");
        const auto colon = model.find(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 == model.size())
            return starspeed::script::lua_fail(l, "lua_scene3d.model_must_set_mesh", {call});
        const auto& models = now.scene->setup().models;
        auto found = models
                         ? models(std::string_view(model).substr(0, colon),
                                  std::string_view(model).substr(colon + 1))
                         : core::result<scene3d::found_model>(core::fail(
                               core::errc::not_found, core::tr("lua_scene3d.game_has_no_models")));
        if (!found)
            return luaL_error(l, "%s: 'model': %s", call, found.error().message.c_str());
        order.model = *found;
        const auto speed = whole_field(l, 1, "speed", 1, scene3d::ceilings::ticks, call);
        if (!speed)
            return starspeed::script::lua_fail(l, "lua_scene3d.speed_needed_whole_units_second",
                                               {call});
        order.speed = *speed;
        // (What it does as it comes there: `then` is a word of Lua's own.)
        const auto effect = string_field(l, 1, "effect", call).value_or("hit");
        if (effect == "hit")
            order.end = scene3d::shot_order::then::hit;
        else if (effect == "blast")
            order.end = scene3d::shot_order::then::blast;
        else if (effect == "none")
            order.end = scene3d::shot_order::then::none;
        else
            return starspeed::script::lua_fail(l, "lua_scene3d.effect_must_hit_blast_none", {call});
        // (Its end's blow, or its end's blast: `sound` is what is heard at its end.)
        blow_keys(l, 1, order.hit, call);
        if (const auto r = whole_field(l, 1, "radius", 1, scene3d::ceilings::place, call))
            order.blast.radius = static_cast<std::int32_t>(*r);
        order.blast.sound = sound_at(l, 1, call);
        order.ours = from.body >= 0 && now.scene->bodies()
                                               .fight()
                                               .world_ref()
                                               .bodies[static_cast<std::size_t>(from.body)]
                                               .owner == 1;
        auto made = now.scene->shoot(std::move(order));
        if (!made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        // (The ticks to wait for its end to have come: it strikes as the scene settles in the tick
        // it comes there, after the script has run in it.)
        lua_pushinteger(l, static_cast<lua_Integer>(*made + 1));
        return 1;
    });
    fn("sky", [scene, log](lua_State* l) {
        auto& now = scene(l, "sky");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"stars", "dust"}, "s.sky");
        now.scene->set_sky(flag_field(l, 1, "stars", "s.sky"), flag_field(l, 1, "dust", "s.sky"));
        log(*now.scene, "sky");
        return 0;
    });
    fn("system", [scene, log](lua_State* l) {
        constexpr const char* call = "s.system";
        auto& now = scene(l, "system");
        luaL_checktype(l, 1, LUA_TTABLE);
        if (now.plain || now.scene->tick() != 0)
            return starspeed::script::lua_fail(l, "lua_scene3d.scene_set_star_system_before",
                                               {call});
        auto given = json_at(l, 1, call);
        const auto record = scene3d::read_system(given, "");
        if (!record)
            return luaL_error(l, "%s", record.error().message.c_str());
        if (auto placed = now.scene->set_system(*record); !placed)
            return luaL_error(l, "%s: %s", call, placed.error().message.c_str());
        log(*now.scene, "system");
        return 0;
    });
    fn("has", [scene](lua_State* l) {
        auto& now = scene(l, "has");
        const std::string_view id = luaL_checkstring(l, 1);
        const auto& bodies = now.scene->bodies();
        // (`<body>.dock`: whether the body is the scene's and has a docking place.)
        constexpr std::string_view dock = ".dock";
        if (id.size() > dock.size() && id.ends_with(dock)) {
            const int slot = bodies.slot_of(id.substr(0, id.size() - dock.size()));
            lua_pushboolean(l, slot >= 0 && bodies.dock_of(slot).has_value());
            return 1;
        }
        lua_pushboolean(l, bodies.slot_of(id) >= 0 || bodies.sky_of(id) >= 0);
        return 1;
    });
    // Over the picture: each answers its number, for `s.clear`.
    const auto put = [scene, log](lua_State* l, scene3d::overlay o, const char* call) {
        auto& now = scene(l, call);
        const auto ticks = ticks_field(l, 1, call, 0);
        o.until = ticks > 0 ? now.scene->tick() + ticks : -1;
        o.layer = static_cast<int>(whole_field(l, 1, "layer", -1000000, 1000000, call).value_or(0));
        auto made = now.scene->add_overlay(std::move(o));
        if (!made)
            return luaL_error(l, "%s: %s", call, made.error().message.c_str());
        log(*now.scene, std::string(call).substr(2) + " " + std::to_string(*made));
        lua_pushinteger(l, *made);
        return 1;
    };
    const auto spot = [](lua_State* l, scene3d::overlay& o, const char* call) {
        o.x = static_cast<int>(whole_field(l, 1, "x", -65536, 65536, call).value_or(0));
        o.y = static_cast<int>(whole_field(l, 1, "y", -65536, 65536, call).value_or(0));
    };
    fn("caption", [scene, names_of, put, spot](lua_State* l) {
        constexpr const char* call = "s.caption";
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"text", "x", "y", "colour", "align", "font", "ticks", "layer"}, call);
        scene3d::overlay o;
        o.what = scene3d::overlay::kind::caption;
        const auto text = string_field(l, 1, "text", call);
        if (!text)
            return starspeed::script::lua_fail(l, "lua_scene3d.text_needed", {call});
        if (text->size() > 4000)
            return starspeed::script::lua_fail(l, "lua_scene3d.text_has_more_than_4000", {call});
        o.text = *text;
        spot(l, o, call);
        o.colour = colour_field(l, 1, "colour", names_of(scene(l, "caption")), call).value_or(255);
        const auto align = string_field(l, 1, "align", call).value_or("left");
        if (align != "left" && align != "centre" && align != "right")
            return starspeed::script::lua_fail(l, "lua_scene3d.align_must_left_centre_right",
                                               {call});
        o.align = align == "centre" ? 1 : align == "right" ? 2 : 0;
        o.font = string_field(l, 1, "font", call).value_or("body");
        if (o.font != "body" && o.font != "small")
            return starspeed::script::lua_fail(l, "lua_scene3d.font_must_body_small", {call});
        return put(l, std::move(o), call);
    });
    fn("picture", [st, put, spot](lua_State* l) {
        constexpr const char* call = "s.picture";
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"name", "x", "y", "layer", "ticks", "slide"}, call);
        if (field(l, 1, "slide") != LUA_TNIL)
            return starspeed::script::lua_fail(l, "lua_scene3d.slide_not_read_yet_version", {call});
        lua_pop(l, 1);
        scene3d::overlay o;
        o.what = scene3d::overlay::kind::picture;
        const auto name = string_field(l, 1, "name", call);
        if (!name || name->empty())
            return starspeed::script::lua_fail(l, "lua_scene3d.name_needed_picture_pictures",
                                               {call});
        (void)st;
        o.text = *name;
        spot(l, o, call);
        return put(l, std::move(o), call);
    });
    fn("rect", [scene, names_of, put, spot](lua_State* l) {
        constexpr const char* call = "s.rect";
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"x", "y", "w", "h", "colour", "layer", "ticks"}, call);
        scene3d::overlay o;
        o.what = scene3d::overlay::kind::rect;
        spot(l, o, call);
        o.w = static_cast<int>(whole_field(l, 1, "w", 0, 65536, call).value_or(0));
        o.h = static_cast<int>(whole_field(l, 1, "h", 0, 65536, call).value_or(0));
        o.colour = colour_field(l, 1, "colour", names_of(scene(l, "rect")), call).value_or(0);
        return put(l, std::move(o), call);
    });
    fn("clear", [scene, log](lua_State* l) {
        auto& now = scene(l, "clear");
        const lua_Integer id = luaL_optinteger(l, 1, 0);
        now.scene->clear(static_cast<int>(std::clamp<lua_Integer>(id, -1, 1 << 30)));
        log(*now.scene, "clear " + std::to_string(id));
        return 0;
    });
    fn("fade", [scene, names_of, log](lua_State* l) {
        constexpr const char* call = "s.fade";
        auto& now = scene(l, "fade");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"to", "ticks", "out"}, call);
        scene3d::fade f;
        const int type = field(l, 1, "to");
        if (type == LUA_TNUMBER) {
            int whole = 0;
            const lua_Integer entry = lua_tointegerx(l, -1, &whole);
            if (!whole || entry < 0 || entry > 255)
                return starspeed::script::lua_fail(l, "lua_scene3d.must_black_white_entry_from",
                                                   {call});
            f.colour = scene3d::fade::to::entry;
            f.entry = static_cast<int>(entry);
        } else if (type == LUA_TTABLE ||
                   (type == LUA_TSTRING && std::string_view(lua_tostring(l, -1)) != "black" &&
                    std::string_view(lua_tostring(l, -1)) != "white")) {
            f.colour = scene3d::fade::to::entry;
            f.entry = *colour_field(l, 1, "to", names_of(now), call);
        } else if (type == LUA_TSTRING || type == LUA_TNIL) {
            if (type == LUA_TSTRING && std::string_view(lua_tostring(l, -1)) == "white")
                f.colour = scene3d::fade::to::white;
        } else {
            return starspeed::script::lua_fail(l, "lua_scene3d.must_black_white_entry_from",
                                               {call});
        }
        lua_pop(l, 1);
        f.ticks = ticks_field(l, 1, call, 0);
        f.out = flag_field(l, 1, "out", call).value_or(true);
        now.scene->set_fade(f);
        log(*now.scene, std::string("fade ") + (f.out ? "out" : "in") + " in " +
                            std::to_string(f.ticks) + " ticks");
        return 0;
    });
    // (A name the game has no sound of plays nothing, and the log says so once, as for
    // `ss.sound`: a game run with no sounds read still plays its scenes.)
    const auto cue_known = [st, m, told = std::make_shared<std::set<std::string, std::less<>>>()](
                               std::string_view name) {
        if (!st->data || st->data->cues.find(name) != nullptr)
            return true;
        if (told->emplace(name).second)
            st->runtime.log(m->id(),
                            core::tr("lua_scene3d.game_has_no_sound_called", {std::string(name)}));
        return false;
    };
    fn("sound", [scene, log, cue_known](lua_State* l) {
        auto& now = scene(l, "sound");
        const char* const cue = luaL_checkstring(l, 1);
        std::int64_t fade_in = 0;
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            only_keys(l, 2, {"fade_in"}, "s.sound");
            fade_in =
                whole_field(l, 2, "fade_in", 0, scene3d::ceilings::ticks, "s.sound").value_or(0);
        }
        auto made = now.scene->start_sound(cue_known(cue) ? cue : std::string(), fade_in);
        if (!made)
            return luaL_error(l, "s.sound: %s", made.error().message.c_str());
        log(*now.scene, "sound " + std::string(cue) + " (" + std::to_string(*made) + ")");
        lua_pushinteger(l, *made);
        return 1;
    });
    fn("stop_sound", [scene, log](lua_State* l) {
        auto& now = scene(l, "stop_sound");
        const lua_Integer handle = luaL_checkinteger(l, 1);
        const lua_Integer ticks = luaL_optinteger(l, 2, 0);
        luaL_argcheck(l, ticks >= 0 && ticks <= scene3d::ceilings::ticks, 2,
                      core::tr("lua_scene3d.number_ticks_fade_over").c_str());
        now.scene->stop_sound(static_cast<int>(std::clamp<lua_Integer>(handle, 0, 1 << 30)), ticks);
        log(*now.scene, std::string("stop_sound ") + std::to_string(handle));
        return 0;
    });
    fn("music", [scene, log, cue_known](lua_State* l) {
        auto& now = scene(l, "music");
        const char* const cue = luaL_checkstring(l, 1);
        std::int64_t fade = 0;
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            only_keys(l, 2, {"fade"}, "s.music");
            fade = whole_field(l, 2, "fade", 0, scene3d::ceilings::ticks, "s.music").value_or(0);
        }
        if (std::string_view(cue) == "stop" || cue_known(cue))
            now.scene->music(cue, fade);
        log(*now.scene, "music " + std::string(cue));
        return 0;
    });
    // Words and choices.
    const auto skips_by = [st](const lua_scene3d::running& now) {
        const auto at = st->scenes.find(now.name);
        return at == st->scenes.end() ? scene3d::scene_options::skip_by::escape
                                      : at->second.options.skip;
    };
    // The box at `index` (none: `otherwise`): the name of one of the scene's boxes of a kind
    // `kinds` takes, or a table of a box's keys laid over the scene's box of its kind's name. Its
    // name is put in `name`.
    const auto box_at = [](lua_State* l, int index, scene3d::director& d, const char* call,
                           std::initializer_list<ui::box_kind> kinds, const char* otherwise,
                           std::string& name) -> ui::box_record {
        index = lua_absindex(l, index);
        const auto kind_word = [](ui::box_kind k) {
            return k == ui::box_kind::words     ? "words"
                   : k == ui::box_kind::answers ? "answers"
                                                : "menu";
        };
        const auto takes = [&](ui::box_kind k) {
            return std::ranges::find(kinds, k) != kinds.end();
        };
        ui::box_record record;
        if (lua_isnoneornil(l, index)) {
            name = otherwise;
            if (const auto* own = d.boxes().find(name))
                record = *own;
            record.kind = name == "menu"      ? ui::box_kind::menu
                          : name == "answers" ? ui::box_kind::answers
                                              : ui::box_kind::words;
            return record;
        }
        if (lua_type(l, index) == LUA_TSTRING) {
            name = lua_tostring(l, index);
            if (const auto* own = d.boxes().find(name)) {
                if (!takes(own->kind))
                    starspeed::script::lua_fail(l, "lua_scene3d.box_box_which_call_does",
                                                {call, name.c_str(), kind_word(own->kind)});
                return *own;
            }
            for (const auto k : kinds)
                if (name == kind_word(k)) {
                    record.kind = k;
                    return record;
                }
            starspeed::script::lua_fail(l, "lua_scene3d.scene_has_no_box", {call, name.c_str()});
        }
        if (!lua_istable(l, index))
            starspeed::script::lua_fail(l, "lua_scene3d.box_must_name_box_table", {call});
        auto given = json_at(l, index, call);
        auto kind = *kinds.begin();
        if (const auto said = given.find("kind"); said != given.end() && said->is_string())
            for (const auto k : kinds)
                if (said->get<std::string>() == kind_word(k))
                    kind = k;
        auto read = supply::read_box(given, kind, call, "box", d.setup().colour_names.get());
        if (!read)
            luaL_error(l, "%s", read.error().message.c_str());
        name = kind_word(kind);
        if (const auto* own = d.boxes().find(name); own && own->kind == kind)
            record = ui::lay_over(*own, *read);
        else
            record = *read;
        record.kind = kind;
        return record;
    };
    // Words of a call's table at `key`: needed or not, at most `most` letters.
    const auto words_field = [](lua_State* l, int index, const char* key, const char* call,
                                std::size_t most, bool needed) -> std::string {
        const auto text = string_field(l, index, key, call);
        if (!text && needed)
            starspeed::script::lua_fail(l, "lua_scene3d.needed", {call, key});
        if (text && text->size() > most)
            starspeed::script::lua_fail(l, "lua_scene3d.has_more_than_letters_technical",
                                        {call, key, static_cast<int>(most)});
        return text.value_or("");
    };
    // Who says words, and how fast they are typed out.
    const auto spoken = [body_at_key](lua_State* l, int index, const char* call,
                                      scene3d::saying& said) {
        said.body = body_at_key(l, index, "body", call);
        said.letters_per_second = static_cast<int>(
            whole_field(l, index, "letters_per_second", 0, 1000, call).value_or(0));
    };
    fn("say", [scene, log, box_at, words_field, skips_by, spoken](lua_State* l) {
        constexpr const char* call = "s.say";
        auto& now = scene(l, "say");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1, {"text", "speaker", "box", "ticks", "key", "body", "letters_per_second"},
                  call);
        scene3d::saying said;
        said.text = words_field(l, 1, "text", call, scene3d::ceilings::words, true);
        said.speaker = words_field(l, 1, "speaker", call, scene3d::ceilings::message, false);
        spoken(l, 1, call, said);
        field(l, 1, "box");
        said.look = box_at(l, -1, *now.scene, call, {ui::box_kind::words}, "words", said.box);
        lua_pop(l, 1);
        if (const auto problem = now.scene->font_problem(said.look); !problem.empty())
            return luaL_error(l, "%s: %s", call, problem.c_str());
        const auto ticks = ticks_field(l, 1, call, 0);
        const bool key = flag_field(l, 1, "key", call).value_or(false);
        if (key && now.plain)
            return starspeed::script::lua_fail(l, "lua_scene3d.scenes_on_skip_on_end", {call});
        if (key && skips_by(now) == scene3d::scene_options::skip_by::any)
            return starspeed::script::lua_fail(l, "lua_scene3d.key_waits_key_any_key", {call});
        if (!key && ticks > 0)
            said.until = now.scene->tick() + ticks;
        const std::string box = said.box;
        log(*now.scene, "say " + box + (said.speaker.empty() ? "" : " (" + said.speaker + ")") +
                            ": " + said.text.substr(0, 60));
        now.scene->say(std::move(said));
        if (!key)
            return 0;
        now.scene->wait_key(ticks > 0 ? now.scene->tick() + ticks : -1, box);
        log(*now.scene,
            "wait_key" + (ticks > 0 ? (std::string(" for ") + std::to_string(ticks) + " ticks")
                                    : std::string()));
        return lua_mod::yield(l, 0);
    });
    fn("unsay", [scene, log](lua_State* l) {
        auto& now = scene(l, "unsay");
        const std::string box = luaL_optstring(l, 1, "words");
        now.scene->unsay(box);
        log(*now.scene, "unsay " + box);
        return 0;
    });
    fn("wait_key", [scene, log, skips_by](lua_State* l) {
        constexpr const char* call = "s.wait_key";
        auto& now = scene(l, "wait_key");
        std::int64_t ticks = 0;
        if (!lua_isnoneornil(l, 1)) {
            luaL_checktype(l, 1, LUA_TTABLE);
            only_keys(l, 1, {"ticks"}, call);
            ticks = ticks_field(l, 1, call, 0);
        }
        if (now.plain)
            return starspeed::script::lua_fail(l, "lua_scene3d.scenes_on_skip_on_end_cannot",
                                               {call});
        if (skips_by(now) == scene3d::scene_options::skip_by::any)
            return starspeed::script::lua_fail(l, "lua_scene3d.any_key_skips_scene_skip", {call});
        now.scene->wait_key(ticks > 0 ? now.scene->tick() + ticks : -1);
        log(*now.scene,
            "wait_key" + (ticks > 0 ? (std::string(" for ") + std::to_string(ticks) + " ticks")
                                    : std::string()));
        return lua_mod::yield(l, 0);
    });
    fn("choice", [scene, log, box_at, words_field, spoken](lua_State* l) {
        constexpr const char* call = "s.choice";
        auto& now = scene(l, "choice");
        luaL_checktype(l, 1, LUA_TTABLE);
        only_keys(l, 1,
                  {"words", "speaker", "box", "answers", "default", "timeout", "name", "body",
                   "letters_per_second"},
                  call);
        if (now.plain)
            return starspeed::script::lua_fail(l, "lua_scene3d.scenes_on_skip_on_end_cannot_wait",
                                               {call});
        scene3d::choice_up up;
        if (const auto name = string_field(l, 1, "name", call)) {
            if (!scene3d::scene_name(*name))
                return starspeed::script::lua_fail(l, "lua_scene3d.name_must_1_24_lower", {call});
            up.name = *name;
        }
        if (field(l, 1, "answers") != LUA_TTABLE || lua_rawlen(l, -1) < 1)
            return starspeed::script::lua_fail(l, "lua_scene3d.answers_must_list_one_more", {call});
        const auto count = lua_rawlen(l, -1);
        if (count > scene3d::ceilings::answers)
            return starspeed::script::lua_fail(
                l, "lua_scene3d.more_than_answers_technical_ceiling",
                {call, static_cast<int>(scene3d::ceilings::answers)});
        for (lua_Unsigned i = 1; i <= count; ++i) {
            lua_rawgeti(l, -1, static_cast<lua_Integer>(i));
            std::string text;
            bool shown = true;
            if (lua_type(l, -1) == LUA_TSTRING) {
                text = lua_tostring(l, -1);
            } else if (lua_istable(l, -1)) {
                only_keys(l, -1, {"text", "shown"}, call);
                text = words_field(l, -1, "text", call, scene3d::ceilings::words, true);
                shown = flag_field(l, -1, "shown", call).value_or(true);
            } else {
                return starspeed::script::lua_fail(l, "lua_scene3d.answer_must_words_table_text",
                                                   {call, static_cast<int>(i)});
            }
            if (text.size() > scene3d::ceilings::words)
                return starspeed::script::lua_fail(
                    l, "lua_scene3d.answer_has_more_than_letters",
                    {call, static_cast<int>(i), static_cast<int>(scene3d::ceilings::words)});
            lua_pop(l, 1);
            if (shown) {
                up.answers.push_back(std::move(text));
                up.numbers.push_back(static_cast<int>(i));
            }
        }
        lua_pop(l, 1);
        const auto fallback =
            whole_field(l, 1, "default", 1, static_cast<std::int64_t>(count), call);
        if (!fallback)
            return starspeed::script::lua_fail(
                l, "lua_scene3d.default_needed_answer_escape_timeout", {call});
        up.fallback = static_cast<int>(*fallback);
        if (up.shown_as(up.fallback) < 0)
            return starspeed::script::lua_fail(l, "lua_scene3d.default_answer_must_shown",
                                               {call, up.fallback});
        if (const auto t = whole_field(l, 1, "timeout", 0, scene3d::ceilings::ticks, call))
            up.timeout = *t;
        std::string box;
        field(l, 1, "box");
        up.look = box_at(l, -1, *now.scene, call, {ui::box_kind::answers, ui::box_kind::menu},
                         "answers", box);
        lua_pop(l, 1);
        if (const auto problem = now.scene->font_problem(up.look); !problem.empty())
            return luaL_error(l, "%s: %s", call, problem.c_str());
        std::optional<scene3d::saying> question;
        const auto words = words_field(l, 1, "words", call, scene3d::ceilings::words, false);
        const auto speaker = words_field(l, 1, "speaker", call, scene3d::ceilings::message, false);
        if (!words.empty() || !speaker.empty()) {
            question.emplace();
            question->box = "words";
            if (const auto* own = now.scene->boxes().find("words");
                own && own->kind == ui::box_kind::words)
                question->look = *own;
            if (const auto problem = now.scene->font_problem(question->look); !problem.empty())
                return luaL_error(l, "%s: %s", call, problem.c_str());
            question->text = words;
            question->speaker = speaker;
            spoken(l, 1, call, *question);
        }
        const auto shown = up.answers.size();
        now.scene->put_choice(std::move(up), std::move(question));
        log(*now.scene, std::string("choice ") + now.scene->choice()->name + ": " +
                            std::to_string(shown) + " answers shown of " + std::to_string(count) +
                            " (" + box + ")");
        return lua_mod::yield(l, 0);
    });
    calls.functions = luaL_ref(l, LUA_REGISTRYINDEX);
}

} // namespace

std::shared_ptr<lua_scene3d>
make_scene3d_state(lua_runtime& runtime, std::shared_ptr<hooks::script_requests> requests,
                   const hooks::game_data* data,
                   std::function<std::map<std::string, std::int64_t>*()> variables,
                   std::weak_ptr<const void> there) {
    return std::make_shared<lua_scene3d>(runtime, std::move(requests), data, std::move(variables),
                                         std::move(there));
}

void forget_scenes(lua_scene3d& state, const lua_mod& mod) {
    std::erase_if(state.scenes, [&](const auto& entry) { return entry.second.mod == &mod; });
    std::erase_if(state.order,
                  [&](const std::string& name) { return !state.scenes.contains(name); });
}

std::unique_ptr<hooks::scene3d_scripts> scene3d_service(std::shared_ptr<lua_scene3d> state) {
    return std::make_unique<service>(std::move(state));
}

void give_scene3d(const std::shared_ptr<lua_scene3d>& state, lua_mod& mod,
                  const std::function<void(std::string_view)>& unsettled) {
    give_calls(state, mod);
    lua_scene3d* const st = state.get();
    mod.define("scene3d", [st, &mod, unsettled](lua_State* l) {
        unsettled("scene3d");
        constexpr const char* call = "ss.scene3d";
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string name(text, size);
        const bool with_options = lua_type(l, 2) == LUA_TTABLE;
        const int function = with_options ? 3 : 2;
        luaL_checktype(l, function, LUA_TFUNCTION);
        if (!mod.loading())
            return starspeed::script::lua_fail(l, "lua_scene3d.ss_scene3d_mods_main_chunk");
        if (!scene3d::scene_name(name))
            return starspeed::script::lua_fail(l, "lua_scene3d.no_name_3d_scene_1", {call, text});
        if (const auto at = st->scenes.find(name); at != st->scenes.end())
            return starspeed::script::lua_fail(l, "lua_scene3d.3d_scene_registered_already_mod",
                                               {call, text, at->second.mod->id().c_str()});
        registered scene;
        scene.mod = &mod;
        scene.options.set = name;
        if (with_options) {
            only_keys(
                l, 2,
                {"skip", "music", "music_after", "on_skip", "on_end", "seed", "set", "walk_args"},
                call);
            const auto skip = string_field(l, 2, "skip", call).value_or("escape");
            if (skip == "escape")
                scene.options.skip = scene3d::scene_options::skip_by::escape;
            else if (skip == "any")
                scene.options.skip = scene3d::scene_options::skip_by::any;
            else if (skip == "none")
                scene.options.skip = scene3d::scene_options::skip_by::none;
            else
                return starspeed::script::lua_fail(l, "lua_scene3d.skip_must_escape_any_none",
                                                   {call});
            scene.options.music = string_field(l, 2, "music", call).value_or("keep");
            if (scene.options.music.empty())
                return starspeed::script::lua_fail(l, "lua_scene3d.music_must_keep_silence_cue",
                                                   {call});
            if (st->data && scene.options.music != "keep" && scene.options.music != "silence" &&
                !st->data->cues.find(scene.options.music))
                st->runtime.log(mod.id(), core::tr("lua_scene3d.ss_scene3d_game_has_no",
                                                   {scene.options.music}));
            const auto after = string_field(l, 2, "music_after", call).value_or("keep");
            if (after != "keep" && after != "stop")
                return starspeed::script::lua_fail(l, "lua_scene3d.music_after_must_keep_stop",
                                                   {call});
            scene.options.music_stops_after = after == "stop";
            scene.options.seed = whole_field(l, 2, "seed", 0, 2147483647, call).value_or(1);
            const int set = field(l, 2, "set");
            if (set == LUA_TBOOLEAN && !lua_toboolean(l, -1))
                scene.options.set.reset();
            else if (set == LUA_TSTRING && scene3d::scene_name(lua_tostring(l, -1)))
                scene.options.set = lua_tostring(l, -1);
            else if (set != LUA_TNIL)
                return starspeed::script::lua_fail(l, "lua_scene3d.set_must_name_set_file", {call});
            lua_pop(l, 1);
            // (The arguments the walk plays the scene with: a list of tables.)
            if (const int walk = field(l, 2, "walk_args"); walk != LUA_TNIL) {
                if (walk != LUA_TTABLE)
                    return starspeed::script::lua_fail(
                        l, "lua_scene3d.walk_args_must_list_argument", {call});
                const auto list = json_at(l, lua_gettop(l), call);
                if (!list.is_array() || list.empty())
                    return starspeed::script::lua_fail(l, "lua_scene3d.walk_args_must_list_one",
                                                       {call});
                for (const auto& one : list) {
                    if (!one.is_object() && !(one.is_array() && one.empty()))
                        return starspeed::script::lua_fail(
                            l, "lua_scene3d.walk_args_must_list_argument", {call});
                    scene.options.walk_args.push_back(one.is_object() ? one.dump()
                                                                      : std::string("{}"));
                }
            }
            lua_pop(l, 1);
            for (const auto& [key, place] :
                 {std::pair{"on_skip", &scene.on_skip}, std::pair{"on_end", &scene.on_end}}) {
                const int type = field(l, 2, key);
                if (type == LUA_TFUNCTION) {
                    *place = luaL_ref(l, LUA_REGISTRYINDEX);
                    continue;
                }
                lua_pop(l, 1);
                if (type != LUA_TNIL)
                    return starspeed::script::lua_fail(l, "lua_scene3d.must_function", {call, key});
            }
        }
        lua_pushvalue(l, function);
        scene.function = luaL_ref(l, LUA_REGISTRYINDEX);
        st->scenes.emplace(name, scene);
        st->order.push_back(name);
        return 0;
    });
    mod.define("play_scene3d", [st, &mod, unsettled](lua_State* l) {
        unsettled("play_scene3d");
        constexpr const char* call = "ss.play_scene3d";
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string name(text, size);
        if (mod.loading())
            return starspeed::script::lua_fail(l, "lua_scene3d.request_not_mods_main_chunk");
        if (!st->scenes.contains(name))
            return starspeed::script::lua_fail(l, "lua_scene3d.there_no_3d_scene", {call, text});
        hooks::script_request request;
        request.what = hooks::script_request::kind::scene3d;
        request.name = name;
        request.mod = mod.id();
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            request.texts["arguments"] = json_at(l, 2, call).dump();
        }
        bool once = true;
        std::optional<std::string> place;
        if (!lua_isnoneornil(l, 3)) {
            luaL_checktype(l, 3, LUA_TTABLE);
            only_keys(l, 3, {"once", "place"}, call);
            once = flag_field(l, 3, "once", call).value_or(true);
            place = string_field(l, 3, "place", call);
            if (place && *place != "before" && *place != "after" && *place != "instead")
                return starspeed::script::lua_fail(l, "lua_scene3d.place_must_before_after_instead",
                                                   {call});
        }
        // (`instead` only where the moment has a part of its own to replace; checked before
        // anything else, so that it is said wherever it is wrong.)
        hooks::scene_placing* const moment = st->requests->moment();
        if (place == "instead" && moment && !st->requests->moment_replaceable())
            return starspeed::script::lua_fail(l, "lua_scene3d.place_instead_moment_part_own",
                                               {call});
        request.numbers["once"] = once ? 1 : 0;
        // (Once a game: a scene the game has seen is not asked for again.)
        if (once)
            if (auto* const vars = st->variables ? st->variables() : nullptr)
                if (const auto seen = vars->find("scene3d." + name + ".seen");
                    seen != vars->end() && seen->second != 0) {
                    lua_pushboolean(l, 0);
                    return 1;
                }
        // (Nor is one asked once a game asked again while it waits.)
        if (once && st->requests->waits_once(name)) {
            lua_pushboolean(l, 0);
            return 1;
        }
        // (At a moment, the first placed is put at it; later ones, and any outside a moment's
        // handler, wait as any request does.)
        if (place && moment && !moment->placed) {
            moment->placed = true;
            request.place = *place;
            if (*place == "instead")
                request.replaced = moment->replace;
        }
        st->requests->ask(std::move(request));
        lua_pushboolean(l, 1);
        return 1;
    });
}

namespace {
class scene3d_part final : public lua_part {
public:
    explicit scene3d_part(const lua_part_sources& sources)
        : state_(make_scene3d_state(*sources.runtime, sources.requests, sources.data,
                                    sources.variables, sources.there)) {}
    void give(lua_mod& mod, const std::function<void(std::string_view)>& unsettled) override {
        give_scene3d(state_, mod, unsettled);
    }
    void forget(const lua_mod& mod) override { forget_scenes(*state_, mod); }
    std::unique_ptr<hooks::scene3d_scripts> scenes3d() const override {
        return scene3d_service(state_);
    }

private:
    std::shared_ptr<lua_scene3d> state_;
};
} // namespace

std::unique_ptr<lua_part> make_lua_scene3d_part(const lua_part_sources& sources) {
    return std::make_unique<scene3d_part>(sources);
}

} // namespace starspeed::games::script
