#pragma once
/* Included before every source of Lua: the seed of its string hashes is the same in every run, so that nothing a
   script can see of a table's order changes from run to run. */
#define luai_makeseed(L) 0x5eed5eedu
