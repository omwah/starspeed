// Threads of a mod's: coroutines the program makes, resumes and drops, in the mod's sandbox.
#include "script/lua_runtime.h"

#include <gtest/gtest.h>
#include <lauxlib.h>
#include <lua.h>
#include <map>
#include <string>
#include <vector>

namespace {

using starspeed::script::lua_mod;
using starspeed::script::lua_runtime;
using starspeed::script::sandbox_limits;
using starspeed::script::script_error;
using starspeed::script::script_error_kind;
using starspeed::script::thread_end;
using starspeed::script::thread_id;
using starspeed::script::thread_resumed;
using starspeed::script::thread_status;
namespace core = starspeed::core;

/// A runtime whose mods' files are held here, each given `starspeed.wait`, which yields what it is
/// given to the program.
struct box {
    std::map<std::string, std::string> files; ///< by "<mod>/<path>"
    std::vector<std::string> log;
    std::vector<std::string> ends; ///< what was told as threads ended
    core::shared_rng stream{77};
    lua_runtime runtime;

    explicit box(sandbox_limits limits = {})
        : runtime(
              {stream,
               [this](std::string_view mod, std::string_view path) -> core::result<std::string> {
                   const auto it = files.find(std::string(mod) + "/" + std::string(path));
                   if (it == files.end())
                       return core::fail(core::errc::not_found, "no such file");
                   return it->second;
               },
               [this](std::string_view mod, std::string_view line) {
                   log.push_back(std::string(mod) + ": " + std::string(line));
               },
               {}},
              limits) {
        runtime.on_thread_end([this](const lua_mod& mod, thread_id id, thread_end why) {
            static const char* const names[] = {"finished", "failed", "killed", "dropped"};
            ends.push_back(mod.id() + " " + std::to_string(id) + " " +
                           names[static_cast<int>(why)]);
        });
    }

    /// Loads `source` as the main chunk of a mod; the mod.
    lua_mod& load(const std::string& source, const std::string& id = "m") {
        files[id + "/main.lua"] = source;
        lua_mod& mod = runtime.open(id);
        mod.define("wait", [](lua_State* l) { return lua_mod::yield(l, lua_gettop(l)); });
        const auto ran = runtime.run_main(mod, "main.lua");
        EXPECT_TRUE(ran) << (ran ? "" : ran.error().message);
        return mod;
    }

    /// A thread of the mod's global function `name`, given the whole numbers `args`.
    static thread_id start(lua_mod& mod, const char* name, std::vector<lua_Integer> args = {}) {
        lua_getglobal(mod.state(), name);
        for (const lua_Integer arg : args)
            lua_pushinteger(mod.state(), arg);
        const auto made = mod.start_thread(static_cast<int>(args.size()));
        EXPECT_TRUE(made) << (made ? "" : made.error().message);
        return made.value_or(0);
    }

    /// Resumes a thread with `given` (strings) and says what came back: "yield:" or "return:"
    /// with its values joined by ",", or "error:" with the error's words.
    static std::string resume(lua_mod& mod, thread_id id, std::vector<std::string> given = {}) {
        lua_State* const l = mod.state();
        const int before = lua_gettop(l);
        for (const auto& text : given)
            lua_pushstring(l, text.c_str());
        const auto came = mod.resume(id, static_cast<int>(given.size()));
        if (!came) {
            EXPECT_EQ(lua_gettop(l), before);
            return "error:" + came.error().message;
        }
        EXPECT_EQ(lua_gettop(l), before + came->values);
        std::string out = came->finished ? "return:" : "yield:";
        for (int i = 0; i < came->values; ++i) {
            const int at = lua_gettop(l) - came->values + 1 + i;
            out += (i ? "," : "") +
                   std::string(lua_isstring(l, at) ? lua_tostring(l, at) : luaL_typename(l, at));
        }
        lua_pop(l, came->values);
        return out;
    }
};

sandbox_limits small() {
    sandbox_limits limits;
    limits.memory_bytes = 4u * 1024u * 1024u;
    limits.instructions_per_call = 100'000;
    return limits;
}

TEST(lua_threads, yield_what_they_wait_for_and_take_the_programs_answers) {
    box b;
    lua_mod& mod = b.load(R"(
        function scene(a, b, c)
            local got = starspeed.wait("ticks", a + b)
            local key, more = starspeed.wait("key", got, c)
            return "done", key .. more
        end)");
    const thread_id id = box::start(mod, "scene", {2, 3});
    EXPECT_NE(id, 0u);
    EXPECT_EQ(mod.thread_state(id), thread_status::suspended);
    EXPECT_EQ(box::resume(mod, id, {"9"}), "yield:ticks,5");
    EXPECT_EQ(mod.thread_state(id), thread_status::suspended);
    EXPECT_EQ(box::resume(mod, id, {"7"}), "yield:key,7,9");
    EXPECT_EQ(box::resume(mod, id, {"x", "y"}), "return:done,xy");
    EXPECT_EQ(mod.thread_state(id), thread_status::finished);
    EXPECT_EQ(mod.live_threads(), 0u);
    EXPECT_EQ(box::resume(mod, id), "error:the thread has ended");
    EXPECT_EQ(b.ends, (std::vector<std::string>{"m " + std::to_string(id) + " finished"}));
    EXPECT_EQ(lua_gettop(mod.state()), 0);
}

TEST(lua_threads, wait_inside_pcall_and_xpcall) {
    box b;
    lua_mod& mod = b.load(R"(
        local wait = starspeed.wait
        function scene()
            local ok1, v1 = pcall(wait, "a")
            local ok2, v2 = pcall(function() local r = wait("b") error("after " .. r, 0) end)
            local ok3, v3 = xpcall(function() return wait("c") end, function(e) return "h:" .. e end)
            local ok4, v4 = xpcall(function() wait("d") error("boom", 0) end, function(e) return "h:" .. e end)
            local ok5, v5 = pcall(pcall, function() return wait("e") end)
            return tostring(ok1) .. v1, tostring(ok2) .. v2, tostring(ok3) .. v3, tostring(ok4) .. v4,
                   tostring(ok5) .. tostring(v5)
        end)");
    const thread_id id = box::start(mod, "scene");
    EXPECT_EQ(box::resume(mod, id), "yield:a");
    EXPECT_EQ(box::resume(mod, id, {"1"}), "yield:b");
    EXPECT_EQ(box::resume(mod, id, {"2"}), "yield:c");
    EXPECT_EQ(box::resume(mod, id, {"3"}), "yield:d");
    EXPECT_EQ(box::resume(mod, id, {"4"}), "yield:e");
    EXPECT_EQ(box::resume(mod, id, {"5"}), "return:true1,falseafter 2,true3,falseh:boom,truetrue");
    EXPECT_TRUE(b.log.empty());
}

TEST(lua_threads, end_alone_on_an_error_and_leave_the_mod_on) {
    box b;
    lua_mod& mod = b.load("function bad()\n starspeed.wait('x')\n local t\n return t.y\nend\n"
                          "function good() starspeed.wait('g') return 'fine' end\n"
                          "function plain() return 'called' end\n"
                          "function thrown() error({}) end");
    const thread_id bad = box::start(mod, "bad");
    const thread_id good = box::start(mod, "good");
    EXPECT_EQ(box::resume(mod, bad), "yield:x");
    EXPECT_EQ(box::resume(mod, good), "yield:g");
    lua_pushliteral(mod.state(), "kept");
    const auto failed = mod.resume(bad, 0);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().kind, script_error_kind::runtime);
    EXPECT_EQ(failed.error().mod, "m");
    EXPECT_NE(failed.error().message.find("m/main.lua:4"), std::string::npos)
        << failed.error().message;
    EXPECT_NE(failed.error().traceback.find("main.lua:4"), std::string::npos)
        << failed.error().traceback;
    EXPECT_EQ(lua_gettop(mod.state()), 1) << "what was below the resume stays";
    lua_pop(mod.state(), 1);
    EXPECT_EQ(mod.thread_state(bad), thread_status::failed);
    EXPECT_TRUE(mod.active());
    ASSERT_EQ(b.log.size(), 1u);
    EXPECT_EQ(b.log[0].rfind("m: a thread ended: m/main.lua:4", 0), 0u) << b.log[0];
    EXPECT_EQ(box::resume(mod, good), "return:fine");
    lua_getglobal(mod.state(), "plain");
    EXPECT_TRUE(mod.call(0, 0));

    const thread_id thrown = box::start(mod, "thrown");
    EXPECT_EQ(box::resume(mod, thrown), "error:an error that is a table");
    EXPECT_EQ(b.ends, (std::vector<std::string>{"m " + std::to_string(bad) + " failed",
                                                "m " + std::to_string(good) + " finished",
                                                "m " + std::to_string(thrown) + " failed"}));

    // A mod switched off resumes nothing more.
    const thread_id late = box::start(mod, "good");
    mod.switch_off({"m", script_error_kind::runtime, "off", {}});
    EXPECT_EQ(box::resume(mod, late), "error:the mod is switched off");
    EXPECT_EQ(mod.thread_state(late), thread_status::failed);
    lua_getglobal(mod.state(), "good");
    EXPECT_FALSE(mod.start_thread(0));
    EXPECT_EQ(lua_gettop(mod.state()), 0);
}

TEST(lua_threads, are_made_of_a_function_only) {
    box b;
    lua_mod& mod = b.load("");
    lua_pushinteger(mod.state(), 3);
    lua_pushinteger(mod.state(), 4);
    const auto made = mod.start_thread(1);
    ASSERT_FALSE(made);
    EXPECT_EQ(made.error().kind, script_error_kind::host);
    EXPECT_EQ(lua_gettop(mod.state()), 0);
    EXPECT_EQ(box::resume(mod, 12345), "error:the mod has no such thread");
}

TEST(lua_threads, are_stopped_when_a_resume_runs_too_long_whatever_they_catch) {
    box b(small());
    lua_mod& mod = b.load(R"(
        function spin() starspeed.wait() while true do end end
        function hide() starspeed.wait() while true do pcall(function() while true do end end) end end
        function handled()
            while true do xpcall(function() while true do end end, function() while true do end end) end
        end
        function steady()
            for i = 1, 50 do
                for j = 1, 30000 do end
                starspeed.wait(i)
            end
            return "steady"
        end
        function plain() for i = 1, 30000 do end end)");
    for (const char* name : {"spin", "hide", "handled"}) {
        const thread_id id = box::start(mod, name);
        if (std::string(name) != "handled") {
            EXPECT_EQ(box::resume(mod, id), "yield:");
        }
        const auto ran = mod.resume(id, 0);
        ASSERT_FALSE(ran) << name;
        EXPECT_EQ(ran.error().kind, script_error_kind::instruction_limit) << name;
        EXPECT_EQ(mod.thread_state(id), thread_status::failed);
    }
    EXPECT_TRUE(mod.active());
    // Each resume has the ceiling afresh: fifty of these run more than one resume may.
    const thread_id steady = box::start(mod, "steady");
    for (int i = 1; i <= 50; ++i)
        ASSERT_EQ(box::resume(mod, steady), "yield:" + std::to_string(i));
    EXPECT_EQ(box::resume(mod, steady), "return:steady");
    for (int i = 0; i < 5; ++i) {
        lua_getglobal(mod.state(), "plain");
        EXPECT_TRUE(mod.call(0, 0));
    }
}

TEST(lua_threads, keep_within_the_mods_memory_and_free_it_when_killed) {
    box b(small());
    lua_mod& mod = b.load(R"(
        function hog() starspeed.wait() local t = {} while true do t[#t + 1] = string.rep('x', 4096) .. #t end end
        function bomb() return tostring(pcall(string.rep, 'x', 100000000) == false), #string.rep('x', 1000) end
        function hold() local held = string.rep('x', 1 << 20) .. "!" starspeed.wait() return #held end)");
    const thread_id hog = box::start(mod, "hog");
    EXPECT_EQ(box::resume(mod, hog), "yield:");
    const auto ran = mod.resume(hog, 0);
    ASSERT_FALSE(ran);
    EXPECT_EQ(ran.error().kind, script_error_kind::memory_limit);
    EXPECT_LE(mod.memory_used(), small().memory_bytes);
    EXPECT_TRUE(mod.active());
    EXPECT_EQ(box::resume(mod, box::start(mod, "bomb")), "return:true,1000");

    mod.kill_thread(hog);
    const std::size_t before = mod.memory_used();
    const thread_id hold = box::start(mod, "hold");
    EXPECT_EQ(box::resume(mod, hold), "yield:");
    EXPECT_GT(mod.memory_used(), before + (1u << 20));
    mod.kill_thread(hold);
    EXPECT_EQ(mod.thread_state(hold), thread_status::none);
    EXPECT_LT(mod.memory_used(), before + (1u << 18));
    EXPECT_EQ(b.ends.back(), "m " + std::to_string(hold) + " killed");
    EXPECT_EQ(box::resume(mod, hold), "error:the mod has no such thread");
}

TEST(lua_threads, call_the_programs_functions_as_the_mod) {
    box b;
    lua_mod& mod = b.load(R"(
        function scene()
            local first = starspeed.random(6)
            print("in a thread", first)
            starspeed.log("logged")
            local again = starspeed.wait(first)
            return first, starspeed.random15(), tostring({}), again
        end)",
                          "teller");
    core::shared_rng same(77);
    const thread_id id = box::start(mod, "scene");
    const auto first = same.below(6);
    EXPECT_EQ(box::resume(mod, id), "yield:" + std::to_string(first));
    EXPECT_EQ(box::resume(mod, id, {"z"}), "return:" + std::to_string(first) + "," +
                                               std::to_string(same.next15()) + ",table #1,z");
    EXPECT_EQ(b.stream.state(), same.state());
    EXPECT_EQ(b.log, (std::vector<std::string>{"teller: in a thread\t" + std::to_string(first),
                                               "teller: logged"}));
}

TEST(lua_threads, wait_only_where_a_thread_can) {
    box b;
    lua_mod& mod = b.load(R"(
        function outside() return starspeed.wait("x") end
        function sorting() table.sort({3, 2, 1}, function(x, y) starspeed.wait() return x < y end) end
        function required() require("waits") end)");
    b.files["m/waits.lua"] = "starspeed.wait()";
    lua_getglobal(mod.state(), "outside");
    const auto called = mod.call(0, 1);
    ASSERT_FALSE(called);
    EXPECT_NE(called.error().message.find("only a thread the program runs may wait"),
              std::string::npos)
        << called.error().message;
    EXPECT_TRUE(mod.active());
    for (const char* name : {"sorting", "required"}) {
        const std::string came = box::resume(mod, box::start(mod, name));
        EXPECT_NE(came.find("only a thread the program runs may wait"), std::string::npos)
            << name << ": " << came;
    }
}

TEST(lua_threads, keep_to_the_sandbox) {
    box b;
    lua_mod& mod = b.load(R"(
        function scene()
            local seen = {}
            for _, name in ipairs{"io", "os", "debug", "coroutine", "package", "dofile", "loadfile"} do
                seen[#seen + 1] = name .. "=" .. type(_G[name])
            end
            starspeed.wait(table.concat(seen, " "))
            local chunk = load("\27Lua", "c", "b")
            local ok = pcall(setmetatable, {}, {__gc = function() end})
            return tostring(chunk), tostring(ok), tostring(pcall(string.format, "%p", {}))
        end)");
    const thread_id id = box::start(mod, "scene");
    EXPECT_EQ(box::resume(mod, id),
              "yield:io=nil os=nil debug=nil coroutine=nil package=nil dofile=nil loadfile=nil");
    EXPECT_EQ(box::resume(mod, id), "return:nil,false,false");
}

TEST(lua_threads, are_dropped_all_at_once_and_told_of) {
    box b;
    lua_mod& first = b.load("function scene() starspeed.wait() starspeed.wait() end", "a");
    lua_mod& second = b.load("function scene() starspeed.wait() end", "b");
    const thread_id one = box::start(first, "scene");
    const thread_id two = box::start(second, "scene");
    const thread_id done = box::start(second, "scene");
    EXPECT_EQ(box::resume(first, one), "yield:");
    EXPECT_EQ(box::resume(second, done), "yield:");
    EXPECT_EQ(box::resume(second, done), "return:");
    EXPECT_EQ(first.live_threads(), 1u);
    EXPECT_EQ(second.live_threads(), 1u);
    b.runtime.drop_all_threads();
    EXPECT_EQ(first.live_threads(), 0u);
    EXPECT_EQ(second.live_threads(), 0u);
    for (const thread_id id : {two, done})
        EXPECT_EQ(second.thread_state(id), thread_status::none);
    EXPECT_EQ(box::resume(first, one), "error:the mod has no such thread");
    EXPECT_EQ(b.ends, (std::vector<std::string>{"b " + std::to_string(done) + " finished",
                                                "a " + std::to_string(one) + " dropped",
                                                "b " + std::to_string(two) + " dropped"}));
    // A thread's number is never given again, whichever mod makes it.
    const thread_id later = box::start(first, "scene");
    EXPECT_GT(later, done);
    // A mod loaded again has none of the threads it had.
    b.ends.clear();
    lua_mod& again = b.load("function scene() end", "a");
    EXPECT_EQ(again.thread_state(later), thread_status::none);
    EXPECT_EQ(b.ends, (std::vector<std::string>{"a " + std::to_string(later) + " dropped"}));
}

TEST(lua_threads, end_when_killed_or_dropped_while_running) {
    box b;
    lua_mod& mod = b.load(R"(
        function scene(asked) starspeed.end_me(asked) starspeed.wait("still here") end)");
    thread_id current = 0;
    mod.define("end_me", [&](lua_State* l) {
        if (lua_tointeger(l, 1) == 1)
            mod.kill_thread(current);
        else
            b.runtime.drop_all_threads();
        EXPECT_EQ(mod.thread_state(current), thread_status::running);
        return 0;
    });
    for (const lua_Integer asked : {1, 2}) {
        current = box::start(mod, "scene", {asked});
        EXPECT_EQ(box::resume(mod, current), "return:");
        EXPECT_EQ(mod.thread_state(current), thread_status::none);
        EXPECT_EQ(b.ends.back(),
                  "m " + std::to_string(current) + (asked == 1 ? " killed" : " dropped"));
    }
    EXPECT_EQ(b.ends.size(), 2u);
}

TEST(lua_threads, do_not_resume_one_another) {
    box b;
    lua_mod& mod = b.load("function inner() starspeed.wait() end\n"
                          "function outer() return starspeed.resume_inner() end");
    thread_id inner = 0;
    std::string said;
    mod.define("resume_inner", [&](lua_State*) {
        said = box::resume(mod, inner);
        return 0;
    });
    inner = box::start(mod, "inner");
    EXPECT_EQ(box::resume(mod, box::start(mod, "outer")), "return:");
    EXPECT_EQ(said, "error:a thread is not resumed from inside another");
    EXPECT_EQ(mod.thread_state(inner), thread_status::suspended);
}

TEST(lua_threads, run_the_same_way_every_time) {
    const auto transcript = [] {
        box b(small());
        lua_mod& mod = b.load(R"(
            function scene(n)
                local t, out = {}, {}
                for i = 1, n do
                    t[#t + 1] = {starspeed.random(100), tostring({})}
                    if i % 7 == 0 then starspeed.wait(i) end
                end
                for _, v in ipairs(t) do out[#out + 1] = v[1] .. v[2] end
                return table.concat(out, ";")
            end
            function spin() while true do starspeed.random15() end end)");
        std::string all;
        for (const lua_Integer n : {30, 60}) {
            const thread_id id = box::start(mod, "scene", {n});
            for (std::string came; came.rfind("return:", 0) != 0 && came.rfind("error:", 0) != 0;) {
                came = box::resume(mod, id);
                // (Not the memory used: Lua seeds its tables' hashes anew with each state, so the
                // bytes a run holds are not the same from run to run.)
                all += came + "\n";
            }
        }
        all += box::resume(mod, box::start(mod, "spin")) + "|" + std::to_string(b.stream.state());
        return all;
    };
    const std::string first = transcript();
    EXPECT_NE(first.find("too long"), std::string::npos);
    EXPECT_EQ(transcript(), first);
}

} // namespace
