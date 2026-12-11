// starspeed-pack: checks a pack, checks its provenance ledger and writes a new one.
//
//   starspeed-pack check <dir> [--provenance <ledger.toml>] [--unused <trace>...]
//   starspeed-pack new <dir>
#include "pack/pack_tool.h"

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    return starspeed::tools::pack::run(args, std::cout, std::cerr);
}
