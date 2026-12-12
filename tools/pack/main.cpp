// starspeed-pack: checks a pack, checks its provenance ledger, writes a new one, brings a picture
// onto a pack's palette and tells which of its pictures are not on it.
//
//   starspeed-pack check <dir> [--provenance <ledger.toml>] [--unused <trace>...]
//   starspeed-pack new <dir>
//   starspeed-pack picture <in.png> <out.png> --palette <picture.png | palette.json> [--size WxH]
//                          [--fit contain|stretch] [--entries 1-239] [--pad clear|black] [--dither]
//   starspeed-pack palette <dir> [--reference <picture.png>]
#include "pack/pack_tool.h"

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    return starspeed::tools::pack::run(args, std::cout, std::cerr);
}
