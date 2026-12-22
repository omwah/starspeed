// starspeed-import: converts the user's own copy of Lightspeed or Hyperspeed
// into a modern content pack (PNG images, TOML text) that can be edited or
// used as a starting point for mods. Reads <game-dir>, writes <output-dir>.
#include "dos16/import/detect.h"
#include "dos16/import/exporter.h"
#include "import/port_files.h"
#include "vfs/vfs.h"

#include <cstdio>

using namespace starspeed;

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: starspeed-import <game-dir> <output-dir>\n");
        return 2;
    }
    auto src = vfs::directory_source::open(argv[1]);
    if (!src) {
        std::fprintf(stderr, "%s\n", src.error().message.c_str());
        return 1;
    }
    vfs::vfs game;
    game.mount("game", std::move(*src));
    auto build = import::detect_game(game);
    if (!build) {
        std::fprintf(stderr, "%s", build.error().message.c_str());
        return 1;
    }
    std::printf("Found %s\n", build->build->description.c_str());

    import::directory_writer writer(argv[2]);
    auto report = import::export_pack(game, *build, writer, tools::port_files(game, *build->build));
    if (!report) {
        std::fprintf(stderr, "%s\n", report.error().message.c_str());
        return 1;
    }
    std::printf("Wrote %zu files to %s\n", report->written.size(), argv[2]);
    if (!report->skipped.empty()) {
        std::printf("Not converted (%zu):\n", report->skipped.size());
        for (const auto& s : report->skipped)
            std::printf("  %s\n", s.c_str());
    }
    return 0;
}
