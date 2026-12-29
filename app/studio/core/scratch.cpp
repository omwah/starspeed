#include "studio/core/scratch.h"

#include "studio/core/strings.h"

#include <algorithm>
#include <random>
#include <system_error>

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

core::result<void> refuse(const std::string& why) {
    return core::fail(core::errc::io, tr("scratch.studio_needs_copy_pack_set", {why}));
}

std::string words_of(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

} // namespace

scratch::scratch(const fs::path& pack) {
    std::error_code error;
    const auto named = fs::temp_directory_path(error);
    // (Without it a name alone is left, which would lie in whatever folder is the present one.)
    const auto base = error ? fs::path() : fs::canonical(named, error);
    if (error || base.empty()) {
        made_ = refuse(tr("scratch.systems_temporary_folder_not_there"));
        return;
    }
    const auto inside = fs::weakly_canonical(pack, error);
    if (!error && std::ranges::mismatch(inside, base).in1 == inside.end()) {
        made_ = refuse(tr("scratch.systems_temporary_folder_inside_pack", {words_of(base)}));
        return;
    }
    std::random_device random;
    for (int tries = 0; tries < 64; ++tries) {
        const auto at = base / ("starspeed-studio-" + std::to_string(random()));
        if (fs::create_directory(at, error)) {
            dir_ = at;
            return;
        }
    }
    made_ = refuse(tr("scratch.studio_cannot_write_systems_temporary", {words_of(base)}));
}

scratch::~scratch() {
    std::error_code ignored;
    if (!dir_.empty())
        fs::remove_all(dir_, ignored);
}

} // namespace starspeed::studio
