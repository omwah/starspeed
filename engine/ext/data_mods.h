#pragma once
#include "core/error.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::ext {

struct data_mods {
    std::vector<std::string> mounted; ///< ids, in the order their files were layered (later ones win)
    std::vector<std::string> skipped; ///< mods of a kind that cannot be loaded yet (Lua, plugins, compiled-in)
};

/// Layers the data mods found in `mods_dir` (each `<id>/mod.toml` with `kind = "data"`) onto `files`, in load
/// order, so a mod's files shadow the game's: a mod replaces a file by giving the same path. A missing directory
/// is no mods. A malformed manifest, a missing dependency or a conflict is an error naming it.
/// With `enabled`, only the mods it names are loaded, and a name that is not there is an error.
core::result<data_mods> mount_data_mods(vfs::vfs& files, const std::filesystem::path& mods_dir,
                                        const std::optional<std::vector<std::string>>& enabled = std::nullopt);

} // namespace starspeed::ext
