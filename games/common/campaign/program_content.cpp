#include "games/common/campaign/program_content.h"

#include "formats/original/exe.h"
#include "import/manifest.h"

namespace starspeed::games::common {

core::result<content::game_content> read_program_content(const vfs::vfs& files,
                                                         const import::detection& detected) {
    auto manifest = import::shipped_manifest(detected.build->id);
    if (!manifest)
        return std::unexpected(manifest.error());
    auto exe = files.read(detected.exe_name);
    if (!exe)
        return std::unexpected(exe.error());
    auto prog = formats::build_program_image(*exe);
    if (!prog)
        return std::unexpected(prog.error());
    return import::extract_content(*prog, *manifest);
}

} // namespace starspeed::games::common
