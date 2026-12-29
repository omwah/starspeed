#include "ext/mod_loader.h"

#include "core/words.h"
#include "ext/load_order.h"

#include <algorithm>

namespace starspeed::ext {

using core::errc;
using core::fail;

void module_loader::register_builtin(std::string id, module_fn fn) {
    builtins_[std::move(id)] = std::move(fn);
}

void module_loader::register_static(std::string id, module_fn fn) {
    static_modules_[std::move(id)] = std::move(fn);
}

void module_loader::register_kind(std::shared_ptr<code_loader> loader) {
    const mod_kind kind = loader->kind();
    kinds_[kind] = std::move(loader);
}

core::result<void> module_loader::load(const std::vector<std::string>& builtins,
                                       std::vector<mod_manifest> mods, context& ctx) {
    auto ordered = resolve_load_order(std::move(mods));
    if (!ordered)
        return std::unexpected(ordered.error());
    const auto running = [&](const std::string& id) {
        return std::find(builtins.begin(), builtins.end(), id) != builtins.end();
    };
    for (const auto& m : *ordered) {
        for (const auto& d : m.depends)
            if (names_builtin(d.id) && !running(d.id))
                return fail(errc::not_found,
                            core::tr("mod_loader.mod_needs_which_not_loaded", {m.id, d.id}));
        for (const auto& c : m.conflicts)
            if (names_builtin(c) && running(c))
                return fail(errc::invalid, core::tr("mod_loader.mod_conflicts", {m.id, c}));
    }
    for (const auto& id : builtins) {
        const auto it = builtins_.find(id);
        if (it == builtins_.end())
            return fail(errc::not_found, core::tr("mod_loader.no_built_module_named", {id}));
        ctx.as_mod(id, it->second);
        loaded_.push_back(id);
    }

    for (const auto& m : *ordered) {
        if (m.kind == mod_kind::static_module) {
            const auto it = static_modules_.find(m.entry.empty() ? m.id : m.entry);
            if (it == static_modules_.end())
                skipped_.push_back(m.id);
            else
                ctx.as_mod(m.id, it->second);
        } else if (const auto it = kinds_.find(m.kind); it != kinds_.end()) {
            core::result<void> ran;
            ctx.as_mod(m.id, [&](context& c) { ran = it->second->load(m, c); });
            if (!ran)
                return ran;
        } else if (m.kind != mod_kind::data) {
            skipped_.push_back(m.id);
        }
        loaded_.push_back(m.id);
        player_loaded_.push_back(m.id);
    }
    return {};
}

} // namespace starspeed::ext
