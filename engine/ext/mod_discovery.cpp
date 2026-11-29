#include "ext/mod_discovery.h"

#include "ext/load_order.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace starspeed::ext {

core::result<player_mods> find_player_mods(const std::filesystem::path& mods_dir,
                                           const std::optional<std::vector<std::string>>& enabled,
                                           std::span<const std::pair<std::string_view, std::string_view>> renamed) {
    namespace fs = std::filesystem;
    player_mods out;
    std::error_code ec;
    if (!fs::is_directory(mods_dir, ec)) {
        if (enabled && !enabled->empty())
            return core::fail(core::errc::not_found, "no mod '" + enabled->front() + "' in " + mods_dir.string());
        return out;
    }
    std::vector<fs::path> dirs;
    for (const auto& entry : fs::directory_iterator(mods_dir, ec))
        if (entry.is_directory() && fs::exists(entry.path() / "mod.toml"))
            dirs.push_back(entry.path());
    std::sort(dirs.begin(), dirs.end());

    std::vector<found_mod> found;
    for (const auto& dir : dirs) {
        std::ifstream in(dir / "mod.toml");
        std::stringstream text;
        text << in.rdbuf();
        auto manifest = parse_manifest(text.str());
        if (!manifest)
            return core::fail(manifest.error().code, (dir / "mod.toml").string() + ": " + manifest.error().message);
        found.push_back({std::move(*manifest), dir});
    }
    if (enabled)
        for (const auto& id : *enabled)
            if (std::none_of(found.begin(), found.end(), [&](const found_mod& m) { return m.manifest.id == id; }))
                return core::fail(core::errc::not_found, "no mod '" + id + "' in " + mods_dir.string());
    // (By id, so that the order depends on the manifests alone.)
    std::stable_sort(found.begin(), found.end(),
                     [](const found_mod& a, const found_mod& b) { return a.manifest.id < b.manifest.id; });

    std::vector<mod_manifest> wanted;
    for (const auto& mod : found) {
        const auto& id = mod.manifest.id;
        if (enabled && std::find(enabled->begin(), enabled->end(), id) == enabled->end()) {
            out.not_enabled.push_back(id);
            continue;
        }
        wanted.push_back(mod.manifest);
    }
    auto ordered = resolve_load_order(std::move(wanted));
    if (!ordered)
        return std::unexpected(ordered.error());
    for (auto& manifest : *ordered) {
        const auto at = std::find_if(found.begin(), found.end(),
                                     [&](const found_mod& m) { return m.manifest.id == manifest.id; });
        if (!renamed.empty()) {
            auto source = vfs::directory_source::open(at->dir);
            if (!source)
                return std::unexpected(source.error());
            for (const auto& [old, now] : renamed)
                if ((*source)->exists(std::string(old)))
                    return core::fail(core::errc::bad_format, "mod '" + manifest.id + "': " + std::string(old) +
                                                                  " has been renamed to " + std::string(now));
        }
        out.mods.push_back({std::move(manifest), at->dir});
    }
    return out;
}

core::result<void> mount_player_mods(vfs::vfs& files, const player_mods& mods) {
    for (const auto& mod : mods.mods) {
        auto source = vfs::directory_source::open(mod.dir);
        if (!source)
            return std::unexpected(source.error());
        files.mount("mod:" + mod.manifest.id, std::move(*source));
    }
    return {};
}

} // namespace starspeed::ext
