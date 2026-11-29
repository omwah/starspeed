#include "ext/data_mods.h"

#include "ext/load_order.h"
#include "ext/mod_manifest.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace starspeed::ext {

core::result<data_mods> mount_data_mods(vfs::vfs& files, const std::filesystem::path& mods_dir,
                                        const std::optional<std::vector<std::string>>& enabled,
                                        std::span<const std::pair<std::string_view, std::string_view>> renamed) {
    namespace fs = std::filesystem;
    data_mods out;
    std::error_code ec;
    if (!fs::is_directory(mods_dir, ec)) {
        if (enabled && !enabled->empty())
            return core::fail(core::errc::not_found, "no mod '" + enabled->front() + "' in " + mods_dir.string());
        return out;
    }
    std::vector<std::string> found;
    std::vector<fs::path> dirs;
    for (const auto& entry : fs::directory_iterator(mods_dir, ec))
        if (entry.is_directory() && fs::exists(entry.path() / "mod.toml"))
            dirs.push_back(entry.path());
    std::sort(dirs.begin(), dirs.end());
    std::vector<mod_manifest> manifests;
    std::vector<fs::path> where;
    for (const auto& dir : dirs) {
        std::ifstream in(dir / "mod.toml");
        std::stringstream text;
        text << in.rdbuf();
        auto m = parse_manifest(text.str());
        if (!m)
            return core::fail(m.error().code, (dir / "mod.toml").string() + ": " + m.error().message);
        found.push_back(m->id);
        if (enabled && std::find(enabled->begin(), enabled->end(), m->id) == enabled->end())
            continue;
        if (m->kind != mod_kind::data) {
            out.skipped.push_back(m->id);
            continue;
        }
        manifests.push_back(*m);
        where.push_back(dir);
    }
    if (enabled)
        for (const auto& id : *enabled)
            if (std::find(found.begin(), found.end(), id) == found.end())
                return core::fail(core::errc::not_found, "no mod '" + id + "' in " + mods_dir.string());
    auto ordered = resolve_load_order(manifests);
    if (!ordered)
        return std::unexpected(ordered.error());
    for (const auto& m : *ordered) {
        for (std::size_t i = 0; i < manifests.size(); ++i) {
            if (manifests[i].id != m.id)
                continue;
            auto source = vfs::directory_source::open(where[i]);
            if (!source)
                return std::unexpected(source.error());
            for (const auto& [old, now] : renamed)
                if ((*source)->exists(std::string(old)))
                    return core::fail(core::errc::bad_format, "mod '" + m.id + "': " + std::string(old) +
                                                                  " has been renamed to " + std::string(now));
            files.mount("mod:" + m.id, std::move(*source));
            out.mounted.push_back(m.id);
        }
    }
    return out;
}

} // namespace starspeed::ext
