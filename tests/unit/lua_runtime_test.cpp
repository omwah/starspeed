// What a mod written in Lua is given, and what it is kept from: each rule of the sandbox.
#include "core/script_watch.h"
#include "script/lua_runtime.h"

#include <chrono>
#include <gtest/gtest.h>
#include <lauxlib.h>
#include <lua.h>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using starspeed::script::lua_mod;
using starspeed::script::lua_runtime;
using starspeed::script::sandbox_limits;
using starspeed::script::script_error;
using starspeed::script::script_error_kind;
namespace core = starspeed::core;

/// A runtime whose mods' files are held here, with small limits where a test wants one reached.
struct box {
    std::map<std::string, std::string> files; ///< by "<mod>/<path>"
    std::vector<std::string> log;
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
              limits) {}

    /// Runs `source` as the main chunk of a mod "m"; the error's words, or "" for none.
    std::expected<void, script_error> run(const std::string& source, const std::string& id = "m") {
        files[id + "/main.lua"] = source;
        return runtime.run_main(runtime.open(id), "main.lua");
    }
    /// What `source` prints, line by line, joined by "|".
    std::string printed(const std::string& source) {
        log.clear();
        const auto ran = run(source);
        std::string all;
        for (const std::string& line : log)
            all += (all.empty() ? "" : "|") + line.substr(3);
        if (!ran)
            all += "error: " + ran.error().message;
        return all;
    }
    /// Calls the mod's global function `name`, which returns one value as text.
    std::expected<std::string, script_error> call(lua_mod& mod, const char* name) {
        lua_getglobal(mod.state(), name);
        if (const auto ran = mod.call(0, 1); !ran)
            return std::unexpected(ran.error());
        const std::string text = lua_isstring(mod.state(), -1) ? lua_tostring(mod.state(), -1) : "";
        lua_pop(mod.state(), 1);
        return text;
    }
};

sandbox_limits small() {
    sandbox_limits limits;
    limits.memory_bytes = 4u * 1024u * 1024u;
    limits.instructions_per_call = 100'000;
    return limits;
}

TEST(lua_runtime, gives_a_mod_five_libraries_and_none_that_reach_outside) {
    box b;
    EXPECT_EQ(b.printed(R"(
        for _, name in ipairs{"table", "string", "math", "utf8", "io", "os", "package", "debug", "coroutine",
                              "dofile", "loadfile", "warn"} do
            print(name, type(_G[name]))
        end
        print(type(string.dump), type(math.random), type(math.randomseed), type(math.floor)))"),
              "table\ttable|string\ttable|math\ttable|utf8\ttable|io\tnil|os\tnil|package\tnil|"
              "debug\tnil|"
              "coroutine\tnil|dofile\tnil|loadfile\tnil|warn\tnil|nil\tnil\tnil\tfunction");
}

TEST(lua_runtime, loads_text_and_never_a_compiled_chunk) {
    box b;
    EXPECT_EQ(b.printed(R"(
        print(load("return 1 + 1")())
        print(load("return x", "c", "t", {x = 5})())
        local chunk, why = load("\27Lua", "c", "b")
        print(chunk, why ~= nil))"),
              "2|5|nil\ttrue");
}

TEST(lua_runtime, counts_memory_and_does_nothing_else_with_the_collector) {
    box b;
    EXPECT_EQ(b.printed(R"(
        print(collectgarbage("count") > 0)
        for _, what in ipairs{"collect", "stop", "step", "incremental", "generational"} do
            print(pcall(collectgarbage, what) == false)
        end
        print(pcall(collectgarbage) == false))"),
              "true|true|true|true|true|true|true");
}

TEST(lua_runtime, refuses_a_finalizer) {
    box b;
    EXPECT_EQ(b.printed(R"(
        local ok, why = pcall(setmetatable, {}, {__gc = function() end})
        print(ok, why:match("__gc") ~= nil)
        print(getmetatable(setmetatable({}, {__index = {a = 1}})).__index.a))"),
              "false\ttrue|1");
}

TEST(lua_runtime, shows_no_address) {
    box b;
    const std::string script = R"(
        local t, u, f = {}, {}, function() end
        print(u, t, f, u)
        print(tostring(t), string.format("%s and %-12s|", f, u), ("%s"):format(t))
        print(tostring(setmetatable({}, {__name = "ship"})))
        print(tostring(setmetatable({}, {__tostring = function() return "mine" end})))
        print(tostring(12), tostring(1.5), tostring(nil), tostring(true), "text")
        print(pcall(string.format, "%p", t) == false, pcall(string.format, "%10p", t) == false)
        print(string.format("%%p %d", 3))
        local ok, why = pcall(error, t)
        print(ok, why == t))";
    const std::string expected =
        "table #1\ttable #2\tfunction #3\ttable #1|table #2\tfunction #3 and table #1    "
        "|\ttable #2|ship #4|mine|12\t1.5\tnil\ttrue\ttext|true\ttrue|%p 3|false\ttrue";
    EXPECT_EQ(b.printed(script), expected);
    EXPECT_EQ(b.printed(script), expected) << "a new state counts from the start";
    const auto ran = b.run("error({})");
    ASSERT_FALSE(ran);
    EXPECT_EQ(ran.error().message, "table #1");
}

TEST(lua_runtime, walks_a_table_in_order_of_its_keys) {
    box b;
    EXPECT_EQ(b.printed(R"(
        local ss = starspeed
        local t = {b = 2, a = 1, [3] = "c", [1] = "a", [2.5] = "half", B = 0}
        for k, v in ss.sorted_pairs(t) do print(k, v) end
        print(pcall(ss.sorted_pairs, {[true] = 1}) == false))"),
              "1\ta|2.5\thalf|3\tc|B\t0|a\t1|b\t2|true");
}

TEST(lua_runtime, orders_equal_things_the_same_in_every_run) {
    box b;
    // (Long, and badly arranged enough that a sort picks its pivots another way.)
    const std::string script = R"(
        local t = {}
        for i = 1, 3000 do t[i] = {rank = (i * 7919) % 5, name = i} end
        table.sort(t, function(x, y) return x.rank < y.rank end)
        local out = {}
        for i = 1, #t, 97 do out[#out + 1] = t[i].name end
        print(table.concat(out, " ")))";
    const std::string first = b.printed(script);
    EXPECT_FALSE(first.empty());
    EXPECT_EQ(b.printed(script), first);
}

TEST(lua_runtime, requires_only_the_mods_own_files) {
    box b;
    b.files["m/part.lua"] = "ran = (ran or 0) + 1 return {name = ...}";
    b.files["m/deeper/part.lua"] = "return nil";
    b.files["other/secret.lua"] = "return 1";
    EXPECT_EQ(b.printed(R"(
        local first = require("part")
        print(first == require("part"), ran, first.name)
        print(require("deeper.part"))
        for _, name in ipairs{"secret", "../other/secret", "other/secret", "deeper..part", ".part", "part.", "",
                              "C:part"} do
            print((pcall(require, name)))
        end)"),
              "true\t1\tpart|true|false|false|false|false|false|false|false|false");
}

TEST(lua_runtime, names_the_file_and_line_of_an_error) {
    box b;
    b.files["m/part.lua"] = "local x\nreturn x.y";
    const auto ran = b.run("require('part')");
    ASSERT_FALSE(ran);
    EXPECT_EQ(ran.error().mod, "m");
    EXPECT_EQ(ran.error().kind, script_error_kind::runtime);
    EXPECT_NE(ran.error().message.find("m/part.lua:2"), std::string::npos) << ran.error().message;
    EXPECT_NE(ran.error().traceback.find("m/main.lua:1"), std::string::npos)
        << ran.error().traceback;

    const auto broken = b.run("local = 3");
    ASSERT_FALSE(broken);
    EXPECT_EQ(broken.error().kind, script_error_kind::syntax);
    EXPECT_NE(broken.error().message.find("m/main.lua:1"), std::string::npos)
        << broken.error().message;

    const auto missing = b.runtime.run_main(b.runtime.open("none"), "main.lua");
    ASSERT_FALSE(missing);
    EXPECT_NE(missing.error().message.find("main.lua"), std::string::npos);
}

TEST(lua_runtime, stops_a_call_that_runs_too_long_whatever_it_catches) {
    box b(small());
    for (const char* source : {
             "while true do end",
             "for i = 1, math.maxinteger do end",
             "local function spin() while true do end end while true do pcall(spin) end",
             "while true do xpcall(function() while true do end end, function() while true do end "
             "end) end",
             "pcall(function() pcall(function() while true do end end) end) print('went on')",
             "local t <close> = setmetatable({}, {__close = function() while true do end end}) "
             "while true do end",
             "error(setmetatable({}, {__tostring = function() while true do end end}))",
             "xpcall(error, function() while true do end end) print('went on')",
             "local t = setmetatable({}, {__tostring = function() while true do end end}) "
             "xpcall(function() while true do end end, tostring) print(t)",
             "local deep = setmetatable({}, {__tostring = function() while true do end end}) "
             "xpcall(function() error(deep) end, function(e) return tostring(e) end) print('went "
             "on')",
         }) {
        const auto ran = b.run(source);
        ASSERT_FALSE(ran) << source;
        EXPECT_EQ(ran.error().kind, script_error_kind::instruction_limit) << source;
    }
    EXPECT_TRUE(b.log.empty());
}

TEST(lua_runtime, hands_an_error_to_the_mods_own_handler) {
    box b;
    EXPECT_EQ(b.printed(R"(
        print(xpcall(function() error("lost", 0) end, function(why) return "was " .. why end))
        print(xpcall(function(a, b) return a + b end, print, 2, 3))
        print((pcall(xpcall, print, 4)))
        print(pcall(error, "x", 0)))"),
              "false\twas lost|true\t5|false|false\tx");
    const auto ran = b.run("error(setmetatable({}, {__tostring = function() error('worse') end}))");
    ASSERT_FALSE(ran);
    EXPECT_EQ(ran.error().kind, script_error_kind::runtime);
}

TEST(lua_runtime, gives_each_call_its_own_count) {
    box b(small());
    ASSERT_TRUE(b.run("function work() for i = 1, 30000 do end return 'done' end "
                      "function spin() while true do end end"));
    lua_mod& mod = *b.runtime.mod("m");
    for (int i = 0; i < 20; ++i)
        EXPECT_EQ(b.call(mod, "work").value_or("failed"), "done");
    EXPECT_FALSE(b.call(mod, "spin"));
    EXPECT_EQ(b.call(mod, "work").value_or("failed"), "done");
    EXPECT_EQ(lua_gettop(mod.state()), 0);
}

TEST(lua_runtime, counts_a_call_made_inside_another_with_it) {
    box b(small());
    ASSERT_TRUE(b.run("function inner() for i = 1, 20000 do end end "
                      "function outer() for i = 1, 100 do again() end end"));
    lua_mod& mod = *b.runtime.mod("m");
    lua_getglobal(mod.state(), "starspeed");
    lua_pop(mod.state(), 1);
    mod.define("again", [&mod](lua_State* l) {
        lua_getglobal(l, "inner");
        if (const auto ran = mod.call(0, 0); !ran)
            return luaL_error(l, "%s", ran.error().message.c_str());
        return 0;
    });
    lua_getglobal(mod.state(), "starspeed");
    lua_getfield(mod.state(), -1, "again");
    lua_setglobal(mod.state(), "again");
    lua_pop(mod.state(), 1);
    const auto ran = b.call(mod, "outer");
    ASSERT_FALSE(ran);
    EXPECT_EQ(ran.error().kind, script_error_kind::instruction_limit);
}

TEST(lua_runtime, keeps_a_mod_within_its_memory) {
    box b(small());
    const auto ran =
        b.run("local t = {} while true do t[#t + 1] = string.rep('x', 4096) .. #t end");
    ASSERT_FALSE(ran);
    EXPECT_EQ(ran.error().kind, script_error_kind::memory_limit);
    EXPECT_LE(b.runtime.mod("m")->memory_used(), small().memory_bytes);

    EXPECT_EQ(
        b.printed(
            "print(pcall(string.rep, 'x', 100000000) == false) print(#string.rep('x', 1000))"),
        "true|1000");
    const auto huge = b.run("--" + std::string(5u * 1024u * 1024u, 'x'));
    EXPECT_TRUE(huge) << "a comment takes no memory to keep";
}

TEST(lua_runtime, has_64_mib_for_a_mod_and_no_limit_on_how_long_a_call_runs) {
    const sandbox_limits limits;
    EXPECT_EQ(limits.memory_bytes, 64u * 1024u * 1024u);
    EXPECT_EQ(limits.instructions_per_call, 0u);
    EXPECT_EQ(limits.instructions_for_tool, 0u);
    box b;
    EXPECT_EQ(
        b.printed(
            "local s = string.rep('x', 24 * 1024 * 1024) for i = 1, 40000000 do end print(#s)"),
        "25165824");
}

TEST(lua_runtime, ends_a_call_at_the_lower_of_the_games_limit_and_the_tools_and_says_whose_it_is) {
    const auto why = [](std::uint64_t game, std::uint64_t tool) {
        sandbox_limits limits;
        limits.instructions_per_call = game;
        limits.instructions_for_tool = tool;
        box b(limits);
        const auto ran = b.run("while true do end");
        EXPECT_FALSE(ran);
        EXPECT_EQ(ran.error().kind, script_error_kind::instruction_limit);
        return ran.error().message;
    };
    for (const auto& words : {why(50'000, 0), why(50'000, 70'000), why(50'000, 50'000)}) {
        EXPECT_NE(words.find("ran too long"), std::string::npos) << words;
        EXPECT_NE(words.find("50000"), std::string::npos) << words;
        EXPECT_NE(words.find("script_instructions"), std::string::npos) << words;
    }
    EXPECT_FALSE(why(0, 60'000).find("--script-limit") == std::string::npos);
    EXPECT_TRUE(core::tool_script_limit_reached());
    EXPECT_NE(why(90'000, 60'000).find("60000"), std::string::npos);
}

TEST(lua_runtime, reads_a_tools_limit) {
    EXPECT_EQ(core::script_limit_of("50000000"), 50'000'000u);
    EXPECT_EQ(core::script_limit_of("0"), 0u);
    for (const char* const wrong : {"", "-1", "1e9", "5 ", "many", "99999999999999999999"})
        EXPECT_FALSE(core::script_limit_of(wrong)) << wrong;
    EXPECT_EQ(core::tool_script_limit_for(7), 7u);
}

// A call with no limit is stopped as the player closes the game, whatever it catches or loops in,
// and no script is called after it until the stop is gone.
TEST(lua_runtime, stops_a_call_as_the_program_closes) {
    for (const char* const endless :
         {"while true do end", "while true do pcall(function() while true do end end) end",
          "local n = 0 while true do table.sort({3, 2, 1}) n = n + 1 end",
          "table.move({}, 1, math.maxinteger - 1, 2)",
          "table.move({}, 1, math.maxinteger - 1, 2, {})",
          "table.move('', 1, math.maxinteger - 1, 2, {})",
          "getmetatable('').__index = string.sub "
          "table.concat(setmetatable({}, {__index = ''}), '', 1, math.maxinteger)"}) {
        box b;
        ASSERT_TRUE(b.run("function add() return 'added' end", "other"));
        lua_mod& other = *b.runtime.mod("other");
        int asked = 0;
        {
            const core::script_stop stop([&asked](std::chrono::nanoseconds ran) {
                EXPECT_GE(ran, std::chrono::milliseconds(100));
                return ++asked == 2;
            });
            const auto ran = b.run(endless);
            ASSERT_FALSE(ran) << endless;
            EXPECT_EQ(ran.error().kind, script_error_kind::stopped) << ran.error().message;
            EXPECT_EQ(asked, 2);
            EXPECT_TRUE(core::script_stop::stopped());
            b.runtime.mod("m")->switch_off(ran.error());
            const auto after = b.call(other, "add");
            ASSERT_FALSE(after);
            EXPECT_EQ(after.error().kind, script_error_kind::stopped);
            EXPECT_EQ(lua_gettop(other.state()), 0);
        }
        EXPECT_EQ(b.log, (std::vector<std::string>{
                             "m: switched off: the script was stopped, as the game is closing"}));
        EXPECT_FALSE(core::script_stop::stopped());
        EXPECT_EQ(b.call(other, "add").value_or("failed"), "added");
    }
}

TEST(lua_runtime, a_call_that_is_asked_after_and_not_stopped_runs_as_ever) {
    const char* const work = "local n = 0 for i = 1, 60000000 do n = n + i % 7 end print(n)";
    box alone;
    const auto plain = alone.printed(work);
    int asked = 0;
    const core::script_stop stop([&asked](std::chrono::nanoseconds) { return ++asked < 0; });
    box b;
    EXPECT_EQ(b.printed(work), plain);
    EXPECT_GT(asked, 0);
}

// (A long loop of the library's is made of the sandbox's own steps: it comes to the same.)
TEST(lua_runtime, moves_and_joins_long_lists_as_the_library_does) {
    box b;
    EXPECT_EQ(b.printed(R"(
        local n = 200000
        local function list() local t = {} for i = 1, n do t[i] = i end return t end
        local function same(t, from, first)
            for i = 0, n - 1 do if t[from + i] ~= first + i then return "differs at " .. i end end
            return #t
        end
        print(same(table.move(list(), 1, n, 2), 2, 1))
        print(same(table.move(list(), 1, n, 3, {0, 0}), 3, 1))
        local back = table.move(list(), 1, n, -4)
        print(back[-4], back[n - 5], back[n - 4], back[n])
        local own = list()
        print(rawequal(table.move(own, 1, n, 5, own), own), own[4], own[5], own[n + 4])
        local text = table.concat(list(), ",")
        local wanted = 0
        for i = 1, n do wanted = wanted + #tostring(i) + 1 end
        print(#text == wanted - 1, text:sub(1, 8), text:sub(-13))
        print(#table.concat(list(), "", 2, n - 1), pcall(table.concat, list(), "", 1, n + 1))
        print(pcall(table.move, {}, 1, math.maxinteger, 2))
        print(pcall(table.move, {}, 0, math.maxinteger, 1))
        print((pcall(table.move, nil, 1, n, 2)), (pcall(table.move, {}, 1, n, 2, 7))))"),
              "200001|200002|1\t200000\t199996\t200000|true\t4\t1\t200000|"
              "true\t1,2,3,4,\t199999,200000|1088888\tfalse\tinvalid value (at index 200001) in "
              "table for 'concat'|false\tbad argument #4 to '?' (destination wrap around)|"
              "false\tbad argument #3 to '?' (too many elements to move)|false\tfalse");
}

TEST(lua_runtime, keeps_one_mods_globals_from_another) {
    box b;
    ASSERT_TRUE(b.run("shared = 'first' string.shout = string.upper", "first"));
    ASSERT_TRUE(b.run("assert(shared == nil and string.shout == nil)", "second"));
}

TEST(lua_runtime, draws_from_the_games_stream_and_not_while_loading) {
    box b;
    for (const char* source : {"starspeed.random(5)", "starspeed.random15()"}) {
        const auto ran = b.run(source);
        ASSERT_FALSE(ran) << source;
        EXPECT_NE(ran.error().message.find("while a mod loads"), std::string::npos)
            << ran.error().message;
    }
    EXPECT_EQ(b.stream.state(), core::shared_rng(77).state());

    ASSERT_TRUE(b.run("function six() return starspeed.random(6) end "
                      "function raw() return starspeed.random15() end "
                      "function none() return starspeed.random(0) end"));
    lua_mod& mod = *b.runtime.mod("m");
    core::shared_rng same(77);
    for (int i = 0; i < 8; ++i) {
        EXPECT_EQ(b.call(mod, "six").value_or("failed"), std::to_string(same.below(6)));
        EXPECT_EQ(b.call(mod, "raw").value_or("failed"), std::to_string(same.next15()));
    }
    EXPECT_EQ(b.stream.state(), same.state());
    EXPECT_FALSE(b.call(mod, "none"));
}

TEST(lua_runtime, makes_a_state_without_drawing_a_number) {
    box b;
    b.runtime.open("m");
    EXPECT_EQ(b.stream.state(), core::shared_rng(77).state());
}

TEST(lua_runtime, writes_to_the_log_with_the_mods_name) {
    box b;
    ASSERT_TRUE(b.run("print('a', 2) starspeed.log('b')", "chatty"));
    EXPECT_EQ(b.log, (std::vector<std::string>{"chatty: a\t2", "chatty: b"}));
}

TEST(lua_runtime, turns_a_failure_of_the_programs_into_an_error_of_the_mods) {
    box b;
    ASSERT_TRUE(b.run("function caught() local ok, why = pcall(starspeed.deep.fail) return "
                      "tostring(ok) .. why end "
                      "function loose() starspeed.deep.fail() end "
                      "function odd() starspeed.odd() end "
                      "function later() pcall(starspeed.deep.fail) error('mine') end"));
    lua_mod& mod = *b.runtime.mod("m");
    mod.define("deep.fail",
               [](lua_State*) -> int { throw std::runtime_error("the shelf is empty"); });
    mod.define("odd", [](lua_State*) -> int { throw 3; });
    EXPECT_EQ(b.call(mod, "caught").value_or("failed"), "falsethe shelf is empty");
    const auto loose = b.call(mod, "loose");
    ASSERT_FALSE(loose);
    EXPECT_EQ(loose.error().kind, script_error_kind::host);
    EXPECT_EQ(loose.error().message, "the shelf is empty");
    const auto odd = b.call(mod, "odd");
    ASSERT_FALSE(odd);
    EXPECT_EQ(odd.error().kind, script_error_kind::host);
    const auto later = b.call(mod, "later");
    ASSERT_FALSE(later);
    EXPECT_EQ(later.error().kind, script_error_kind::runtime);
    EXPECT_EQ(lua_gettop(mod.state()), 0);
}

TEST(lua_runtime, calls_a_switched_off_mod_no_more_and_says_why_once) {
    box b;
    ASSERT_TRUE(b.run("count = 0 function add() count = count + 1 return count end"));
    lua_mod& mod = *b.runtime.mod("m");
    EXPECT_EQ(b.call(mod, "add").value_or("failed"), "1");
    const script_error why{"m", script_error_kind::runtime, "it broke", {}};
    mod.switch_off(why);
    mod.switch_off(why);
    EXPECT_FALSE(mod.active());
    EXPECT_FALSE(b.call(mod, "add"));
    EXPECT_EQ(lua_gettop(mod.state()), 0);
    EXPECT_EQ(b.log, (std::vector<std::string>{"m: switched off: it broke"}));
}

// The library's own loops run no instruction: each is charged for before it runs.
TEST(lua_runtime, stops_the_librarys_loops_that_would_run_without_end) {
    const char* const endless[] = {
        R"(local t = setmetatable({}, {__index = rawequal, __newindex = rawequal}) for i = 0, 40 do rawset(t, 1 << i, 0) end rawset(t, 3, 0)
           table.move(t, 1, math.maxinteger - 1, 2))",
        R"(table.move({}, 1, math.maxinteger - 1, 2))",
        R"(table.concat(setmetatable({}, {__index = function() return "" end}), "", 1, math.maxinteger))",
        R"(getmetatable("").__index = string.sub
           table.concat(setmetatable({}, {__index = ""}), "", 1, math.maxinteger))",
        R"(for i = 1, math.maxinteger do table.sort({3, 2, 1}) string.rep("x", 1000000) end)",
        R"(local s = string.rep("x", 1 << 20) while true do print(s) end)",
        R"(while true do pcall(require, "none") end)"};
    for (const char* const script : endless) {
        box b{small()};
        const auto ran = b.run(script);
        ASSERT_FALSE(ran) << script;
        EXPECT_EQ(ran.error().kind, script_error_kind::instruction_limit)
            << script << ": " << ran.error().message;
    }
    box b;
    EXPECT_EQ(b.printed(R"(
        print(#string.rep("", math.maxinteger), string.rep("ab", 3, ","))
        local t = {}
        for i = 1, 2000 do table.insert(t, i) end
        table.insert(t, 1, 0)
        print(#t, table.remove(t, 1), table.remove(t), table.concat({1, 2, 3}, "+"))
        table.sort(t, function(a, c) return a > c end)
        print(t[1], table.move({1, 2}, 1, 2, 2)[3])
        local own = setmetatable({}, {__len = function() return math.maxinteger - 1 end})
        for _, call in ipairs{function() table.insert(own, 1, 0) end, function() table.remove(own) end,
                              function() table.concat(own) end, function() table.sort(own) end} do
            local ok, why = pcall(call)
            print(ok, why:match("__len") ~= nil)
        end)"),
              "0\tab,ab,ab|2001\t0\t2000\t1+2+3|1999\t2|false\ttrue|false\ttrue|false\ttrue|false\t"
              "true");
}

TEST(lua_runtime, keeps_a_failure_while_reading_a_file_an_error_in_words) {
    core::shared_rng stream{1};
    std::vector<std::string> log;
    lua_runtime runtime({stream,
                         [](std::string_view, std::string_view path) -> core::result<std::string> {
                             if (path == "main.lua")
                                 return std::string(R"(
                     local ok, why = pcall(require, "boom")
                     starspeed.log(tostring(ok) .. " " .. type(why) .. " " .. why)
                     ok, why = pcall(print, "fail")
                     starspeed.log(tostring(ok) .. " " .. why))");
                             throw std::runtime_error("the disk is gone");
                         },
                         [&log](std::string_view, std::string_view line) {
                             if (line == "fail")
                                 throw std::runtime_error("the log is full");
                             log.emplace_back(line);
                         },
                         {}});
    const auto ran = runtime.run_main(runtime.open("m"), "main.lua");
    ASSERT_TRUE(ran) << ran.error().message;
    EXPECT_EQ(log,
              (std::vector<std::string>{"false string the disk is gone", "false the log is full"}));
}

} // namespace
