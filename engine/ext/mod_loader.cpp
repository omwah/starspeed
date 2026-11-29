#include "ext/mod_loader.h"

#include "ext/load_order.h"

#include <algorithm>

namespace starspeed::ext {

using core::errc;
using core::fail;

core::result<std::vector<mod_manifest>> discover_mods(const vfs::vfs& files) {
    std::vector<mod_manifest> found;
    for (const auto& path : files.list()) {
        // Exactly mods/<name>/mod.toml.
        if (!path.starts_with("mods/") || !path.ends_with("/mod.toml"))
            continue;
        if (std::count(path.begin(), path.end(), '/') != 2)
            continue;
        auto data = files.read(path);
        if (!data)
            return std::unexpected(data.error());
        auto m = parse_manifest(
            std::string_view(reinterpret_cast<const char*>(data->data()), data->size()));
        if (!m)
            return fail(m.error().code, path + ": " + m.error().message);
        found.push_back(std::move(*m));
    }
    std::ranges::sort(found, {}, &mod_manifest::id);
    return found;
}

void module_loader::register_builtin(std::string id, module_fn fn) {
    builtins_[std::move(id)] = std::move(fn);
}

void module_loader::register_static(std::string id, module_fn fn) {
    static_modules_[std::move(id)] = std::move(fn);
}

core::result<void> module_loader::load(const std::vector<std::string>& builtins, std::vector<mod_manifest> mods,
                                       context& ctx) {
    auto ordered = resolve_load_order(std::move(mods));
    if (!ordered)
        return std::unexpected(ordered.error());
    for (const auto& id : builtins) {
        const auto it = builtins_.find(id);
        if (it == builtins_.end())
            return fail(errc::not_found, "no built-in module named '" + id + "'");
        ctx.as_mod(id, it->second);
        loaded_.push_back(id);
    }

    for (const auto& m : *ordered) {
        if (m.kind != mod_kind::static_module) {
            return fail(errc::unsupported,
                        "mod '" + m.id + "': only static mods can be loaded so far");
        }
        const std::string& key = m.entry.empty() ? m.id : m.entry;
        auto it = static_modules_.find(key);
        if (it == static_modules_.end()) {
            return fail(errc::not_found,
                        "mod '" + m.id + "': no compiled-in module named '" + key + "'");
        }
        ctx.as_mod(m.id, it->second);
        loaded_.push_back(m.id);
    }
    return {};
}

} // namespace starspeed::ext
