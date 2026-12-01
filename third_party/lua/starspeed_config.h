#pragma once
/* How Lua is built here: included before every one of its sources, and by the program where it must know how Lua
   unwinds. */

/* The seed of its string hashes is the same in every run, so that nothing a script can see of a table's order changes
   from run to run. */
#define luai_makeseed(L) 0x5eed5eedu
/* Nor may the order a sort leaves equal things in: where Lua would pick a pivot by the clock, it takes this. */
#define l_randomizePivot() 0x5eed5eedu

/* An error unwinds as a C++ exception of a type of its own, so that the program's functions can let it through. */
struct lua_longjmp;
struct starspeed_lua_unwind {
    struct lua_longjmp* to;
};
#define LUAI_THROW(L, c) throw starspeed_lua_unwind{c}
#define LUAI_TRY(L, c, a)                                                                                             \
    try {                                                                                                             \
        a                                                                                                             \
    } catch (...) {                                                                                                   \
        if ((c)->status == 0)                                                                                         \
            (c)->status = -1;                                                                                         \
    }
#define luai_jmpbuf int /* (not used) */
