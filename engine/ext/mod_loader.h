#pragma once

#include <map>
#include <string>
#include <vector>

#include "core/error.h"
#include "ext/context.h"
#include "ext/mod_manifest.h"
#include "vfs/vfs.h"

namespace starspeed::ext {

/// Finds the mods in a virtual file system: every `mods/<name>/mod.toml`.
/// Manifests are returned sorted by id so the result does not depend on
/// directory enumeration order. A malformed manifest is an error naming the file.
core::result<std::vector<mod_manifest>> discover_mods(const vfs::vfs& files);

/// Loads mods into a context: resolves their order, then runs each one.
class mod_loader {
public:
    /// Makes a compiled-in module available under `id`. A manifest with
    /// `kind = "static"` and this id (or its `entry`) runs this function.
    void register_static(std::string id, module_fn fn);

    /// Resolves the load order of `mods` and loads them one by one, so later
    /// mods decorate earlier ones. Stops at the first failure.
    ///
    /// Data, Lua and plugin mods are not supported yet and are reported as
    /// `unsupported` rather than silently ignored.
    core::result<void> load(std::vector<mod_manifest> mods, context& ctx);

    /// Ids of the mods loaded so far, in load order.
    const std::vector<std::string>& loaded() const { return loaded_; }

private:
    std::map<std::string, module_fn> static_modules_;
    std::vector<std::string> loaded_;
};

}  // namespace starspeed::ext
