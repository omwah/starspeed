#pragma once

#include "core/error.h"
#include "ext/context.h"
#include "ext/mod_manifest.h"
#include "vfs/vfs.h"

#include <map>
#include <string>
#include <vector>

namespace starspeed::ext {

/// Finds the mods in a virtual file system: every `mods/<name>/mod.toml`.
/// Manifests are returned sorted by id so the result does not depend on
/// directory enumeration order. A malformed manifest is an error naming the file.
core::result<std::vector<mod_manifest>> discover_mods(const vfs::vfs& files);

/// Loads modules and mods into a context: the built-in modules first, in the order they are named, then the mods
/// in the order their manifests resolve to.
class module_loader {
public:
    /// Makes a built-in module available under `id`.
    void register_builtin(std::string id, module_fn fn);
    /// Makes a compiled-in module available under `id`. A manifest with
    /// `kind = "static"` and this id (or its `entry`) runs this function.
    void register_static(std::string id, module_fn fn);

    /// Loads the built-ins named, then `mods`, so later ones decorate earlier ones. Stops at the first failure; a
    /// load order that cannot be resolved loads nothing.
    ///
    /// Data, Lua and plugin mods are not supported yet and are reported as
    /// `unsupported` rather than silently ignored.
    core::result<void> load(const std::vector<std::string>& builtins, std::vector<mod_manifest> mods, context& ctx);
    core::result<void> load(std::vector<mod_manifest> mods, context& ctx) { return load({}, std::move(mods), ctx); }

    /// Ids of everything loaded so far, in load order.
    const std::vector<std::string>& loaded() const { return loaded_; }

private:
    std::map<std::string, module_fn> builtins_;
    std::map<std::string, module_fn> static_modules_;
    std::vector<std::string> loaded_;
};

} // namespace starspeed::ext
