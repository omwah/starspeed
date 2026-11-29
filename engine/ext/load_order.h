#pragma once

#include "core/error.h"
#include "ext/mod_manifest.h"

#include <vector>

namespace starspeed::ext {

/// Decides the order in which a set of mods is loaded (and therefore the
/// order their decorators are applied: later mods wrap earlier ones).
///
/// Rules:
///  - every `depends` entry must be present (at its minimum version) and
///    loads before the mod that names it;
///  - a `depends` entry naming a built-in module is passed over here (the loader, which knows the built-ins, checks
///    it);
///  - a `load_after` entry loads first if present, and is ignored if not;
///  - two mods that conflict cannot both be present;
///  - otherwise mods keep the order they were given in (the caller passes
///    them sorted, e.g. base game first, then by id), so the result is
///    deterministic.
///
/// @return the manifests in load order, or an error naming the problem
///         (missing dependency, conflict, dependency cycle, duplicate id).
core::result<std::vector<mod_manifest>> resolve_load_order(std::vector<mod_manifest> mods);

} // namespace starspeed::ext
