#pragma once

#include "core/error.h"
#include "ext/context.h"
#include "ext/mod_manifest.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::ext {

/// Runs the code of one kind of mod.
class code_loader {
public:
    virtual ~code_loader() = default;
    virtual mod_kind kind() const = 0;
    /// Runs a mod's code; what it registers through `ctx` is put to its name. An error names the
    /// mod and the cause.
    virtual core::result<void> load(const mod_manifest& mod, context& ctx) = 0;
};

/// Loads modules and mods into a context: the built-in modules first, in the order they are named, then the mods
/// in the order their manifests resolve to.
class module_loader {
public:
    /// Makes a built-in module available under `id`.
    void register_builtin(std::string id, module_fn fn);
    /// Makes a compiled-in module available under `id`. A manifest with
    /// `kind = "static"` and this id (or its `entry`) runs this function.
    void register_static(std::string id, module_fn fn);
    /// Adds what runs the mods of a kind; one for the same kind replaces what was there.
    void register_kind(std::shared_ptr<code_loader> loader);

    /// Loads the built-ins named, then `mods`, so later ones decorate earlier ones. Stops at the
    /// first failure; a load order that cannot be resolved loads nothing.
    ///
    /// A data mod has no code. A compiled-in mod runs its registered module, and a mod of a kind
    /// that has a loader is run by it. The code of any other, and of a compiled-in mod the program
    /// does not hold, is not run: such a mod is listed in `skipped` as well.
    core::result<void> load(const std::vector<std::string>& builtins, std::vector<mod_manifest> mods, context& ctx);
    core::result<void> load(std::vector<mod_manifest> mods, context& ctx) { return load({}, std::move(mods), ctx); }

    /// Ids of everything loaded so far, in load order.
    const std::vector<std::string>& loaded() const { return loaded_; }
    /// Ids of the mods loaded, without the built-ins.
    const std::vector<std::string>& player_loaded() const { return player_loaded_; }
    /// Ids of the mods whose code was not run.
    const std::vector<std::string>& skipped() const { return skipped_; }

private:
    std::map<std::string, module_fn> builtins_;
    std::map<std::string, module_fn> static_modules_;
    std::map<mod_kind, std::shared_ptr<code_loader>> kinds_;
    std::vector<std::string> loaded_, player_loaded_, skipped_;
};

} // namespace starspeed::ext
