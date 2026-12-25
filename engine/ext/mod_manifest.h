#pragma once

#include "core/error.h"

#include <compare>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::ext {

/// A semantic version, `major.minor.patch`.
struct version {
    std::uint32_t major = 0, minor = 0, patch = 0;
    friend constexpr auto operator<=>(const version&, const version&) = default;
};

/// Parses "1", "1.2" or "1.2.3".
core::result<version> parse_version(std::string_view text);
std::string to_string(const version& v);

/// The major version of the program's mod interface, which every mod's `api` must name.
inline constexpr int api_version = 1;

/// How a mod is delivered; see docs/modding.
enum class mod_kind {
    static_module, ///< C++ code linked into the program
    data,          ///< TOML/JSON overrides and replacement assets only
    lua,           ///< Lua scripts
    plugin,        ///< a shared library using the stable C ABI
};

/// A dependency on another mod, optionally at least a given version.
struct mod_dependency {
    std::string id;
    version minimum; ///< 0.0.0 means any version
};

/// Whether a name in `depends`, `load_after` or `conflicts` is one of the program's own modules. A mod's id cannot
/// hold a '.', so the two never meet.
inline bool names_builtin(std::string_view id) { return id.starts_with("starspeed."); }

/// The contents of a mod's `mod.toml`:
///
///     id = "better-trade"            # required; lower-case letters, digits, '-' and '_'
///     name = "Better Trade"          # optional display name
///     version = "1.2.0"              # required
///     kind = "lua"                   # required: static | data | lua | plugin
///     entry = "main.lua"             # optional: script, library or module name
///     depends = ["core-fixes >= 1.0"]   # must be present, and load first
///     load_after = ["other-mod"]        # soft: load after it if it is present
///     conflicts = ["old-trade"]         # must not be present together
///
/// `depends` and `conflicts` may name a built-in module (`starspeed.hyperspeed`, without a
/// version): such a mod is for the games that run, or do not run, that module.
///     api = 1                           # required: the mod interface written for (`api_version`)
///     experimental = true               # optional
struct mod_manifest {
    std::string id;
    std::string name;
    version ver;
    mod_kind kind = mod_kind::data;
    std::string entry;
    /// Modules of the mod's own that are required, in this order, after its entry has run (a pack's
    /// `scripts/movements/` and `scripts/studio/`; no `mod.toml` names any). With some and no entry, only these are run.
    std::vector<std::string> then_required;
    std::vector<mod_dependency> depends;
    std::vector<std::string> load_after;
    std::vector<std::string> conflicts;
    int api = 0; ///< `api`: the version of the mod interface written for; 0 when not said
    bool experimental = false; ///< `experimental`: the mod uses parts that may still change
};

core::result<mod_manifest> parse_manifest(std::string_view toml_text);

} // namespace starspeed::ext
