// A Lua mod's pages of controls (see the header).
#include "games/wide/script/lua_controls.h"

#include "games/common/ui/control_schemes.h"
#include "games/wide/screens/control_page_screen.h"
#include "games/wide/script/lua_args.h"
#include "games/wide/supply/control_page_json.h"
#include "script/lua_runtime.h"

#include <algorithm>
#include <lauxlib.h>
#include <lua.h>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::script {

using screens::control_page_state;
using starspeed::script::lua_mod;
using starspeed::script::lua_runtime;
using supply::page_control;
using supply::page_part;

namespace {

/// The technical ceiling of a mod's pages.
constexpr int most_pages = 64;

constexpr const char* no_random_in_fight =
    "no random number is drawn while a fight is on: the page was opened over it";

/// The keys of a page's file, any of which `ss.controls` may give.
constexpr std::string_view page_keys[] = {"space", "shape",  "area",  "palette",
                                          "skin",  "scheme", "theme", "controls"};

/// A page as its script registered it.
struct registered {
    lua_mod* mod = nullptr;
    int function = LUA_NOREF;
    std::optional<std::string> layout; ///< its file's name (none: it has no file)
    nlohmann::json over = nlohmann::json::object();
};

std::string text_at(lua_State* l, int index) {
    std::size_t size = 0;
    const char* const text = luaL_checklstring(l, index, &size);
    return {text, size};
}

/// The page's rows or choices at `index`: what the page's own reader takes.
nlohmann::json list_at(lua_State* l, int index, const char* call) {
    luaL_checktype(l, index, LUA_TTABLE);
    return args::json_at(l, index, call);
}

class lua_page;

} // namespace

struct lua_control_pages {
    lua_runtime& runtime;
    std::shared_ptr<hooks::script_requests> requests;
    std::weak_ptr<const void> there;
    std::map<std::string, registered, std::less<>> pages;
    std::vector<std::string> order;     ///< the names, as they were registered
    std::map<const lua_mod*, int> calls; ///< each mod's table of a page's calls, in its registry

    /// The page whose function is being run.
    struct running {
        control_page_state* page = nullptr;
        lua_page* script = nullptr;
        const lua_mod* mod = nullptr;
    };
    running now;
};

namespace {

/// While one lives, a function of the page `now` is being run.
class running_scope {
public:
    running_scope(lua_control_pages& state, lua_control_pages::running now)
        : state_(state), before_(std::exchange(state.now, now)) {
        if (state.requests && state.requests->fight_on())
            refusal_.emplace(state.runtime, no_random_in_fight);
    }
    ~running_scope() { state_.now = before_; }
    running_scope(const running_scope&) = delete;
    running_scope& operator=(const running_scope&) = delete;

private:
    lua_control_pages& state_;
    lua_control_pages::running before_;
    std::optional<lua_runtime::random_refusal> refusal_;
};

/// A page that is up, as its script runs it: what is run as each control is worked.
class lua_page final : public screens::control_page_script {
public:
    lua_page(std::shared_ptr<lua_control_pages> state, std::string name, lua_mod& mod)
        : state_(std::move(state)), name_(std::move(name)), mod_(mod) {}
    ~lua_page() override {
        if (state_->there.expired())
            return;
        for (const auto& [id, function] : handlers_)
            luaL_unref(mod_.state(), LUA_REGISTRYINDEX, function);
    }
    lua_page(const lua_page&) = delete;
    lua_page& operator=(const lua_page&) = delete;

    bool usable() const override { return !state_->there.expired() && mod_.active(); }

    /// Runs the page's own function, once.
    bool begin(control_page_state& page, int function,
               const std::map<std::string, int, std::less<>>& numbers,
               const std::map<std::string, std::string, std::less<>>& texts) {
        lua_State* const l = mod_.state();
        lua_rawgeti(l, LUA_REGISTRYINDEX, function);
        lua_rawgeti(l, LUA_REGISTRYINDEX, state_->calls.at(&mod_));
        lua_createtable(l, 0, static_cast<int>(numbers.size() + texts.size()));
        for (const auto& [key, value] : texts) {
            lua_pushlstring(l, key.data(), key.size());
            lua_pushlstring(l, value.data(), value.size());
            lua_rawset(l, -3);
        }
        for (const auto& [key, value] : numbers) {
            lua_pushlstring(l, key.data(), key.size());
            lua_pushinteger(l, value);
            lua_rawset(l, -3);
        }
        return run(page, 2, "its function");
    }

    bool worked(control_page_state& page, const std::string& id, int row) override {
        if (!usable())
            return false;
        const auto at = handlers_.find(id);
        const auto* const control = page.find(id);
        if (at == handlers_.end() || !control)
            return true;
        lua_State* const l = mod_.state();
        lua_rawgeti(l, LUA_REGISTRYINDEX, at->second);
        int given = 1;
        if (row > 0)
            lua_pushinteger(l, row);
        else if (!push_value(l, *control))
            given = 0;
        return run(page, given, "the function of '" + id + "'");
    }

    /// Has the function at the top of `l` run as `id` is worked, in place of any before it (nil:
    /// nothing).
    void handle(lua_State* l, const std::string& id) {
        if (const auto at = handlers_.find(id); at != handlers_.end()) {
            luaL_unref(l, LUA_REGISTRYINDEX, at->second);
            handlers_.erase(at);
        }
        if (lua_isnil(l, -1))
            lua_pop(l, 1);
        else
            handlers_[id] = luaL_ref(l, LUA_REGISTRYINDEX);
    }

    /// Pushes a control's value; nothing (and false) for one that has none.
    static bool push_value(lua_State* l, const page_control& c) {
        switch (c.part) {
        case page_part::toggle:
            lua_pushboolean(l, c.value != 0);
            return true;
        case page_part::slider:
            lua_pushinteger(l, c.value);
            return true;
        case page_part::choice:
        case page_part::tabs:
            lua_pushinteger(l, c.value + 1);
            return true;
        case page_part::text_field:
            lua_pushlstring(l, c.typed.data(), c.typed.size());
            return true;
        default:
            return false;
        }
    }

    const std::string& error() const { return error_; }

private:
    /// Calls the function below its `arguments` on the stack. An error is said in the log and ends
    /// the page, not the mod.
    bool run(control_page_state& page, int arguments, const std::string& what) {
        const running_scope scope(*state_, {&page, this, &mod_});
        const auto ran = mod_.call(arguments, 0);
        if (ran)
            return true;
        error_ = "page of controls '" + name_ + "', " + what + ": " + ran.error().message;
        state_->runtime.log(mod_.id(), error_ + " (the page is closed)");
        return false;
    }

    std::shared_ptr<lua_control_pages> state_;
    std::string name_;
    lua_mod& mod_;
    std::map<std::string, int, std::less<>> handlers_; ///< by the control's id, in the registry
    std::string error_;
};

// ---- the calls of `p` ---------------------------------------------------------------------------

/// What a page's call is made on: the page being run, and the control its first argument names.
struct called {
    control_page_state* page = nullptr;
    lua_page* script = nullptr;
    page_control* control = nullptr;
    std::string id;
};

/// The page being run by `mod`: raises an error naming `call` where none is.
called page_now(lua_State* l, const lua_control_pages& state, const lua_mod& mod,
                const char* call) {
    if (!state.now.page || state.now.mod != &mod)
        luaL_error(l,
                   "%s: works only while a function of the page runs: the one ss.controls was "
                   "given, or one p.on was given",
                   call);
    return {state.now.page, state.now.script, nullptr, {}};
}

called control_now(lua_State* l, const lua_control_pages& state, const lua_mod& mod,
                   const char* call) {
    auto out = page_now(l, state, mod, call);
    out.id = text_at(l, 1);
    out.control = out.page->find(out.id);
    if (!out.control)
        luaL_error(l, "%s: no control of the page has the id '%s'", call,
                   supply::page_letters(out.id).c_str());
    return out;
}

/// Raises an error saying what a control of this kind cannot do.
int cannot(lua_State* l, const char* call, const called& on, const char* what) {
    return luaL_error(l, "%s: '%s' is a %s, which %s", call, on.id.c_str(),
                      std::string(supply::page_part_name(on.control->part)).c_str(), what);
}

bool is_worked(page_part part) {
    switch (part) {
    case page_part::button:
    case page_part::toggle:
    case page_part::slider:
    case page_part::choice:
    case page_part::text_field:
    case page_part::tabs:
    case page_part::list:
        return true;
    default:
        return false;
    }
}

/// Gives a control the value at 2.
int set_value(lua_State* l, const called& on) {
    constexpr const char* call = "p.set";
    auto& c = *on.control;
    const auto whole = [&](int low, int high) {
        int is_whole = 0;
        const lua_Integer value = lua_tointegerx(l, 2, &is_whole);
        if (lua_type(l, 2) != LUA_TNUMBER || !is_whole || value < low || value > high)
            luaL_error(l, "%s: '%s' is a %s, whose value is a whole number from %d to %d", call,
                       on.id.c_str(), std::string(supply::page_part_name(c.part)).c_str(), low,
                       high);
        return static_cast<int>(value);
    };
    const auto words = [&] {
        if (lua_type(l, 2) != LUA_TSTRING && lua_type(l, 2) != LUA_TNUMBER)
            luaL_error(l, "%s: '%s' is a %s, which takes words", call, on.id.c_str(),
                       std::string(supply::page_part_name(c.part)).c_str());
        auto text = supply::page_letters(text_at(l, 2));
        if (text.size() > supply::page_ceilings::text_bytes)
            luaL_error(l, "%s: '%s' is given more than %d letters", call, on.id.c_str(),
                       static_cast<int>(supply::page_ceilings::text_bytes));
        return text;
    };
    switch (c.part) {
    case page_part::toggle:
        if (!lua_isboolean(l, 2))
            return luaL_error(l, "%s: '%s' is a toggle, whose value is true or false", call,
                              on.id.c_str());
        c.value = lua_toboolean(l, 2);
        break;
    case page_part::slider:
        c.value = whole(c.low, c.high);
        break;
    case page_part::choice:
    case page_part::tabs:
        c.value = whole(1, static_cast<int>(c.names.size())) - 1;
        break;
    case page_part::text_field: {
        auto text = words();
        if (text.size() > static_cast<std::size_t>(c.count))
            return luaL_error(l, "%s: '%s' takes at most %d letters", call, on.id.c_str(),
                              c.count);
        c.typed = std::move(text);
        break;
    }
    case page_part::words:
    case page_part::button:
    case page_part::panel: {
        auto text = words();
        // (A button is told from the others by its id, but shows its words.)
        c.text = std::move(text);
        break;
    }
    default:
        return cannot(l, call, on, "has no value to set");
    }
    on.page->touch();
    return 0;
}

int fill(lua_State* l, const called& on) {
    constexpr const char* call = "p.fill";
    auto& c = *on.control;
    const std::string what = std::string(call) + "('" + on.id + "')";
    if (c.part == page_part::list) {
        auto rows = supply::read_page_rows(list_at(l, 2, call), c.shares.size(), what);
        if (!rows)
            return luaL_error(l, "%s", rows.error().message.c_str());
        c.rows = std::move(*rows);
    } else if (c.part == page_part::choice) {
        auto names = supply::read_page_choices(list_at(l, 2, call), what);
        if (!names)
            return luaL_error(l, "%s", names.error().message.c_str());
        c.names = std::move(*names);
        c.value = std::min(c.value, static_cast<int>(c.names.size()) - 1);
    } else {
        return cannot(l, call, on, "is not filled: only a list and a choice are");
    }
    on.page->touch();
    return 0;
}

/// The words at `index` that say why a control is greyed (none: nothing).
std::string why_at(lua_State* l, int index) {
    return lua_isnoneornil(l, index) ? std::string() : supply::page_letters(text_at(l, index));
}

/// Makes the table of a page's calls for `mod`; its number in the registry.
int make_calls(const std::shared_ptr<lua_control_pages>& state, lua_mod& mod) {
    lua_State* const l = mod.state();
    // (The functions live in the mod's state, which goes before what the mods share does.)
    const auto* const st = state.get();
    const auto* const m = &mod;
    lua_newtable(l);
    const auto give = [&](const char* name, starspeed::script::host_function fn) {
        lua_pushstring(l, name);
        lua_rawgeti(l, LUA_REGISTRYINDEX, mod.make_function(std::move(fn)));
        lua_rawset(l, -3);
    };
    give("get", [st, m](lua_State* l) {
        const auto on = control_now(l, *st, *m, "p.get");
        if (!lua_page::push_value(l, *on.control))
            return cannot(l, "p.get", on, "has no value");
        return 1;
    });
    give("set", [st, m](lua_State* l) {
        luaL_checkany(l, 2);
        return set_value(l, control_now(l, *st, *m, "p.set"));
    });
    give("fill", [st, m](lua_State* l) { return fill(l, control_now(l, *st, *m, "p.fill")); });
    give("enable", [st, m](lua_State* l) {
        const auto on = control_now(l, *st, *m, "p.enable");
        luaL_checktype(l, 2, LUA_TBOOLEAN);
        if (!is_worked(on.control->part))
            return cannot(l, "p.enable", on, "the player does not work, and is never greyed");
        on.control->options.enabled = lua_toboolean(l, 2) != 0;
        on.control->options.why = why_at(l, 3);
        on.page->touch();
        return 0;
    });
    give("show", [st, m](lua_State* l) {
        const auto on = control_now(l, *st, *m, "p.show");
        luaL_checktype(l, 2, LUA_TBOOLEAN);
        on.control->shown = lua_toboolean(l, 2) != 0;
        on.page->touch();
        return 0;
    });
    give("on", [st, m](lua_State* l) {
        const auto on = control_now(l, *st, *m, "p.on");
        if (!lua_isnil(l, 2))
            luaL_checktype(l, 2, LUA_TFUNCTION);
        if (!is_worked(on.control->part))
            return cannot(l, "p.on", on, "the player does not work");
        lua_pushvalue(l, 2);
        on.script->handle(l, on.id);
        return 0;
    });
    give("scheme", [st, m](lua_State* l) {
        const auto on = page_now(l, *st, *m, "p.scheme");
        if (!lua_isnoneornil(l, 1)) {
            const auto name = supply::page_letters(text_at(l, 1));
            if (ui::scheme_index(name) < 0)
                return luaL_error(l, "p.scheme: %s", ui::no_such_scheme(name).c_str());
            if (const auto used = on.page->use_scheme(name); !used)
                return luaL_error(l, "p.scheme: %s", used.error().message.c_str());
        }
        lua_pushlstring(l, on.page->scheme().data(), on.page->scheme().size());
        return 1;
    });
    give("close", [st, m](lua_State* l) {
        page_now(l, *st, *m, "p.close").page->close();
        return 0;
    });
    return luaL_ref(l, LUA_REGISTRYINDEX);
}

// ---- registering, and the game's side ------------------------------------------------------------

void give_controls(const std::shared_ptr<lua_control_pages>& state, lua_mod& mod,
                   const std::function<void(std::string_view)>& unsettled) {
    state->calls[&mod] = make_calls(state, mod);
    auto* const st = state.get();
    mod.define("controls", [st, &mod, unsettled](lua_State* l) {
        unsettled("controls");
        constexpr const char* call = "ss.controls";
        const std::string name = text_at(l, 1);
        const int function = lua_isfunction(l, 2) ? 2 : 3;
        luaL_checktype(l, function, LUA_TFUNCTION);
        if (!mod.loading())
            return luaL_error(l, "%s: is for the mod's main chunk", call);
        if (!supply::control_id(name))
            return luaL_error(l,
                              "%s: a page's name has 1 to 24 lower case letters, digits and '_', "
                              "and starts with a letter, for example \"order_book\"",
                              call);
        if (st->pages.contains(name))
            return luaL_error(l, "%s: there is a page called '%s' already: each needs a name of "
                                 "its own",
                              call, name.c_str());
        if (std::ranges::count_if(st->pages, [&mod](const auto& p) {
                return p.second.mod == &mod;
            }) >= most_pages)
            return luaL_error(l, "%s: a mod has at most %d pages of controls", call, most_pages);
        registered page;
        page.mod = &mod;
        page.layout = name;
        if (function == 3) {
            luaL_checktype(l, 2, LUA_TTABLE);
            // (`layout` is taken out of a copy: what is left is the page's own.)
            const int type = args::field(l, 2, "layout");
            if (type == LUA_TSTRING)
                page.layout = text_at(l, -1);
            else if (type == LUA_TBOOLEAN && !lua_toboolean(l, -1))
                page.layout.reset();
            else if (type != LUA_TNIL)
                return luaL_error(l,
                                  "%s: 'layout' must be the name of a file of layouts/controls/, "
                                  "for example \"order_book\", or false for a page with no file",
                                  call);
            if (page.layout && !supply::control_id(*page.layout))
                return luaL_error(l,
                                  "%s: 'layout' must be a name of 1 to 24 lower case letters, "
                                  "digits and '_', for example \"order_book\" for the file "
                                  "layouts/controls/order_book.json",
                                  call);
            lua_pop(l, 1);
            page.over = args::json_at(l, 2, call);
            if (page.over.is_array())
                page.over = nlohmann::json::object(); // (an empty table)
            page.over.erase("layout");
            for (const auto& [key, value] : page.over.items())
                if (std::ranges::find(page_keys, key) == std::end(page_keys))
                    return luaL_error(l,
                                      "%s: there is nothing called '%s'. A page is given layout, "
                                      "space, shape, area, palette, skin, scheme, theme and "
                                      "controls",
                                      call, supply::page_letters(key).c_str());
        }
        lua_pushvalue(l, function);
        page.function = luaL_ref(l, LUA_REGISTRYINDEX);
        st->pages.emplace(name, std::move(page));
        st->order.push_back(name);
        return 0;
    });
}

class service final : public hooks::control_pages {
public:
    explicit service(std::shared_ptr<lua_control_pages> state) : state_(std::move(state)) {}

    std::vector<std::string> names() const override { return state_->order; }

    std::string mod_of(std::string_view name) const override {
        const auto at = state_->pages.find(name);
        return at == state_->pages.end() || state_->there.expired() ? std::string()
                                                                    : at->second.mod->id();
    }

    std::string file_of(std::string_view name) const override {
        const auto at = state_->pages.find(name);
        return at == state_->pages.end() || !at->second.layout
                   ? std::string()
                   : supply::control_page_path(*at->second.layout);
    }

    core::result<void> check(std::string_view name,
                             const hooks::control_page_sources& sources) const override {
        const auto at = state_->pages.find(name);
        if (at == state_->pages.end())
            return core::fail(core::errc::not_found, no_page(name));
        const auto page = whole(name, at->second, sources);
        if (!page)
            return std::unexpected(page.error());
        if (auto read = supply::read_control_page(page->json, page->what, sources.files,
                                                  sources.pictures);
            !read)
            return std::unexpected(read.error());
        return {};
    }

    std::unique_ptr<ui::screen> open(std::string_view name,
                                     const std::map<std::string, int, std::less<>>& numbers,
                                     const std::map<std::string, std::string, std::less<>>& texts,
                                     const hooks::control_page_sources& sources,
                                     std::string& why) override {
        if (state_->there.expired()) {
            why = "the scripts are gone";
            return nullptr;
        }
        const auto at = state_->pages.find(name);
        if (at == state_->pages.end()) {
            why = no_page(name);
            return nullptr;
        }
        lua_mod& mod = *at->second.mod;
        if (!mod.active()) {
            why = "the script of the page of controls '" + std::string(name) + "' (mod " +
                  mod.id() + ") is switched off";
            return nullptr;
        }
        auto page = whole(name, at->second, sources);
        if (!page) {
            why = page.error().message;
            return nullptr;
        }
        auto read =
            supply::read_control_page(page->json, page->what, sources.files, sources.pictures);
        if (!read) {
            why = read.error().message;
            return nullptr;
        }
        auto state = std::make_unique<control_page_state>(
            std::move(*read), [page = std::move(*page), sources](const std::string& scheme) {
                return supply::read_control_page_look(page.json, page.what, sources.files,
                                                      sources.pictures, scheme);
            });
        auto script = std::make_unique<lua_page>(state_, std::string(name), mod);
        if (!script->begin(*state, at->second.function, numbers, texts)) {
            why = script->error();
            return nullptr;
        }
        return std::make_unique<screens::control_page_screen>(
            std::string(screen_prefix) + std::string(name), std::move(state), std::move(script));
    }

private:
    /// All that describes a page, and what to call it where it is wrong.
    struct described {
        nlohmann::json json;
        std::string what;
    };

    static std::string no_page(std::string_view name) {
        return "no script registered a page of controls called '" + std::string(name) + "'";
    }

    static core::result<described> whole(std::string_view name, const registered& page,
                                         const hooks::control_page_sources& sources) {
        described out;
        out.json = nlohmann::json::object();
        const std::string call = "ss.controls(\"" + std::string(name) + "\")";
        if (page.layout) {
            auto read = supply::read_control_page_file(sources.files, *page.layout);
            if (!read)
                return std::unexpected(read.error());
            out.json = std::move(*read);
            out.what = supply::control_page_path(*page.layout);
            if (!page.over.empty())
                out.what += " with " + call;
        } else {
            out.what = call;
        }
        for (const auto& [key, value] : page.over.items())
            out.json[key] = value;
        return out;
    }

    std::shared_ptr<lua_control_pages> state_;
};

class controls_part final : public lua_part {
public:
    explicit controls_part(const lua_part_sources& sources)
        : state_(std::make_shared<lua_control_pages>(
              *sources.runtime, sources.requests, sources.there,
              std::map<std::string, registered, std::less<>>{}, std::vector<std::string>{},
              std::map<const lua_mod*, int>{}, lua_control_pages::running{})) {}
    void give(lua_mod& mod, const std::function<void(std::string_view)>& unsettled) override {
        give_controls(state_, mod, unsettled);
    }
    void forget(const lua_mod& mod) override {
        std::erase_if(state_->pages, [&](const auto& page) { return page.second.mod == &mod; });
        std::erase_if(state_->order,
                      [&](const std::string& name) { return !state_->pages.contains(name); });
    }
    std::unique_ptr<hooks::control_pages> control_pages() const override {
        return std::make_unique<service>(state_);
    }

private:
    std::shared_ptr<lua_control_pages> state_;
};

} // namespace

std::unique_ptr<lua_part> make_lua_controls_part(const lua_part_sources& sources) {
    return std::make_unique<controls_part>(sources);
}

} // namespace starspeed::games::script
