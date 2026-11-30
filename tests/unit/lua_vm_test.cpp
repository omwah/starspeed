// The vendored Lua: as it is built here, an error unwinds C++ frames, and what a script sees does
// not change from run to run.
#include <gtest/gtest.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <memory>
#include <string>

namespace {

struct closes {
    void operator()(lua_State* l) const { lua_close(l); }
};
using state = std::unique_ptr<lua_State, closes>;

state fresh() {
    state l(luaL_newstate());
    luaL_requiref(l.get(), "_G", luaopen_base, 1);
    luaL_requiref(l.get(), "table", luaopen_table, 1);
    lua_pop(l.get(), 2);
    return l;
}

std::string result_of(lua_State* l, const char* script) {
    if (luaL_dostring(l, script) != LUA_OK)
        return std::string("error: ") + lua_tostring(l, -1);
    const char* text = lua_tostring(l, -1);
    return text ? text : "";
}

TEST(lua_vm, an_error_raised_under_a_cpp_frame_runs_its_destructors) {
    static int destroyed = 0;
    struct counted {
        ~counted() { ++destroyed; }
    };
    const auto l = fresh();
    lua_register(l.get(), "fail", [](lua_State* s) -> int {
        const counted held;
        return luaL_error(s, "no");
    });
    EXPECT_EQ(result_of(l.get(), "local ok = pcall(fail) return tostring(ok)"), "false");
    EXPECT_EQ(destroyed, 1);
}

TEST(lua_vm, the_order_of_a_tables_names_is_the_same_in_every_state) {
    static constexpr const char* walk = R"(
        local t = {}
        for i = 1, 40 do t["name" .. i] = i end
        local order = {}
        for k in pairs(t) do order[#order + 1] = k end
        return table.concat(order, " "))";
    const auto first = fresh();
    const std::string order = result_of(first.get(), walk);
    EXPECT_NE(order.find("name1"), std::string::npos) << order;
    for (int i = 0; i < 4; ++i) {
        const auto again = fresh();
        EXPECT_EQ(result_of(again.get(), walk), order);
    }
}

} // namespace
