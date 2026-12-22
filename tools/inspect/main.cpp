// starspeed-inspect: looks inside a game directory, for developers and for
// writing import manifests. It prints information about the user's own files
// to the terminal and writes nothing.
//
//   starspeed-inspect <game-dir> summary
//   starspeed-inspect <game-dir> strings [min-length]
//   starspeed-inspect <game-dir> dump <hex-offset> <length>     (default data segment)
//   starspeed-inspect <game-dir> pic <file.pic> <out.ppm> [index]  (the picture as a PPM, in its own colours or as its colour numbers)
#include "dos16/formats/exe.h"
#include "dos16/import/detect.h"
#include "formats/original/pic.h"
#include "vfs/vfs.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

using namespace starspeed;

namespace {

int usage() {
    std::fprintf(stderr, "usage: starspeed-inspect <game-dir> summary\n"
                         "       starspeed-inspect <game-dir> strings [min-length]\n"
                         "       starspeed-inspect <game-dir> dump <hex-offset> <length>\n"
                         "       starspeed-inspect <game-dir> pic <file.pic> <out.ppm>\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3)
        return usage();
    auto src = vfs::directory_source::open(argv[1]);
    if (!src) {
        std::fprintf(stderr, "%s\n", src.error().message.c_str());
        return 1;
    }
    vfs::vfs files;
    files.mount("game", std::move(*src));

    auto detected = import::detect_game(files);
    if (!detected) {
        std::fprintf(stderr, "%s", detected.error().message.c_str());
        return 1;
    }
    auto exe_bytes = files.read(detected->exe_name);
    auto prog = formats::build_program_image(*exe_bytes);
    if (!prog) {
        std::fprintf(stderr, "%s\n", prog.error().message.c_str());
        return 1;
    }

    const std::string cmd = argv[2];
    if (cmd == "summary") {
        std::printf("%s (%s)\n", detected->build->description.c_str(), detected->build->id.c_str());
        std::printf("program image: %zu bytes, data segment at paragraph 0x%04X\n",
                    prog->bytes.size(), prog->dgroup);
        std::printf("overlay records: %zu\n", prog->overlays.size());
        for (std::size_t i = 0; i < prog->overlays.size(); ++i) {
            const auto& o = prog->overlays[i];
            std::printf("  %3zu seg=%04X para=%04X flags=%04X size=%u paras relocs=%u\n", i,
                        o.segment, o.file_para, o.flags, o.paragraphs, o.relocation_count);
        }
        return 0;
    }
    if (cmd == "strings") {
        const std::size_t min_len = argc > 3 ? std::strtoul(argv[3], nullptr, 10) : 6;
        const std::size_t base = std::size_t{prog->dgroup} * 16;
        std::string run;
        std::size_t start = 0;
        for (std::size_t i = base; i <= prog->bytes.size(); ++i) {
            const unsigned char c = i < prog->bytes.size() ? prog->bytes[i] : 0;
            if (c >= 0x20 && c < 0x7F) {
                if (run.empty())
                    start = i;
                run += static_cast<char>(c);
            } else {
                if (run.size() >= min_len)
                    std::printf("%04zX  %s\n", start - base, run.c_str());
                run.clear();
            }
        }
        return 0;
    }
    if (cmd == "pic" && argc >= 5) {
        auto bytes = files.read(argv[3]);
        if (!bytes) {
            std::fprintf(stderr, "%s\n", bytes.error().message.c_str());
            return 1;
        }
        auto img = formats::load_pic_image(*bytes);
        if (!img) {
            std::fprintf(stderr, "%s\n", img.error().message.c_str());
            return 1;
        }
        std::FILE* f = std::fopen(argv[4], "wb");
        if (!f)
            return 1;
        std::fprintf(f, "P6\n%d %d\n255\n", img->width, img->height);
        for (const auto px : img->pixels) {
            const auto c = img->pal && argc < 6 ? img->pal->colors[px] : content::rgb{px, px, px};
            std::fputc(c.r, f), std::fputc(c.g, f), std::fputc(c.b, f);
        }
        std::fclose(f);
        std::printf("%dx%d, colours %d..%d\n", img->width, img->height, img->pal_first, img->pal_last);
        return 0;
    }
    if (cmd == "dump" && argc >= 5) {
        const auto off = static_cast<std::uint16_t>(std::strtoul(argv[3], nullptr, 16));
        const auto len = std::strtoul(argv[4], nullptr, 10);
        const auto bytes = prog->data(off, len);
        for (std::size_t i = 0; i < bytes.size(); i += 16) {
            std::printf("%04zX ", off + i);
            for (std::size_t j = i; j < i + 16 && j < bytes.size(); ++j)
                std::printf(" %02X", bytes[j]);
            std::printf("\n");
        }
        return 0;
    }
    return usage();
}
