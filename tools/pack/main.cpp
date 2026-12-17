// starspeed-pack: checks a pack, checks its provenance ledger, writes a new one, brings a picture
// onto a pack's palette, tells which of its pictures are not on it, and writes the picture cuts
// its layouts use to look at, and finds (and moves) the JSON files that lie in the wrong folder.
//
//   starspeed-pack check <dir> [--provenance <ledger.toml>] [--unused <trace>...]
//   starspeed-pack new <dir>
//   starspeed-pack picture <in.png> <out.png> --palette <picture.png | palette.json> [--size WxH]
//                          [--fit contain|stretch] [--entries 1-239] [--pad clear|black] [--dither]
//   starspeed-pack palette <dir> [--reference <picture.png>]
//   starspeed-pack cuts <dir> <out dir>
//   starspeed-pack folders <dir> [--fix] [--all] [--ledger <file.toml>]...
#include "pack/pack_tool.h"

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    return starspeed::tools::pack::run(args, std::cout, std::cerr);
}
