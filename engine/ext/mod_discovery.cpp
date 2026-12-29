#include "ext/mod_discovery.h"

#include "core/words.h"
#include "ext/load_order.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace starspeed::ext {

namespace fs = std::filesystem;

core::result<player_mods>
find_player_mods(const std::filesystem::path& mods_dir,
                 const std::optional<std::vector<std::string>>& enabled,
                 std::span<const std::pair<std::string_view, std::string_view>> renamed,
                 const builtin_names& builtins, std::span<const fs::path> bundled) {
    player_mods out;
    std::error_code ec;
    std::vector<fs::path> dirs;
    if (!fs::is_directory(mods_dir, ec)) {
        if (enabled && !enabled->empty() && bundled.empty())
            return core::fail(
                core::errc::not_found,
                core::tr("mod_discovery.no_mod", {enabled->front(), mods_dir.string()}));
    } else {
        for (const auto& entry : fs::directory_iterator(mods_dir, ec))
            if (entry.is_directory() && fs::exists(entry.path() / "mod.toml"))
                dirs.push_back(entry.path());
        std::sort(dirs.begin(), dirs.end());
    }

    std::vector<found_mod> found;
    const auto read_dir = [&](const fs::path& dir, bool by_game) -> core::result<void> {
        std::ifstream in(dir / "mod.toml");
        if (!in)
            return core::fail(core::errc::not_found,
                              core::tr("mod_discovery.cannot_read", {(dir / "mod.toml").string()}));
        std::stringstream text;
        text << in.rdbuf();
        auto manifest = parse_manifest(text.str());
        if (!manifest)
            return core::fail(manifest.error().code,
                              (dir / "mod.toml").string() + ": " + manifest.error().message);
        found.push_back({std::move(*manifest), dir, by_game});
        return {};
    };
    for (const auto& dir : bundled)
        if (auto read = read_dir(dir, true); !read)
            return std::unexpected(read.error());
    for (const auto& dir : dirs)
        if (auto read = read_dir(dir, false); !read)
            return std::unexpected(read.error());
    if (enabled)
        for (const auto& id : *enabled)
            if (std::none_of(found.begin(), found.end(),
                             [&](const found_mod& m) { return m.manifest.id == id; }))
                return core::fail(core::errc::not_found,
                                  core::tr("mod_discovery.no_mod", {id, mods_dir.string()}));
    // (By id, so that the order depends on the manifests alone; the game's own first.)
    std::stable_sort(found.begin(), found.end(), [](const found_mod& a, const found_mod& b) {
        if (a.by_game != b.by_game)
            return a.by_game;
        return a.manifest.id < b.manifest.id;
    });

    std::vector<mod_manifest> wanted;
    for (const auto& mod : found) {
        const auto& id = mod.manifest.id;
        if (!mod.by_game && enabled &&
            std::find(enabled->begin(), enabled->end(), id) == enabled->end()) {
            out.not_enabled.push_back(id);
            continue;
        }
        wanted.push_back(mod.manifest);
    }
    // Those not for this game: first by the built-in modules they name, then whatever depends on
    // one of those.
    const auto in = [](const std::vector<std::string>& list, const std::string& name) {
        return std::find(list.begin(), list.end(), name) != list.end();
    };
    std::vector<std::string> gone;
    const auto leave_out = [&](const mod_manifest& m, std::string reason) {
        gone.push_back(m.id);
        out.left_out.push_back({m.id, std::move(reason)});
    };
    for (const auto& m : wanted) {
        std::string reason;
        for (const auto& d : m.depends) {
            if (!names_builtin(d.id))
                continue;
            if (!in(builtins.known, d.id))
                return core::fail(
                    core::errc::not_found,
                    core::tr("mod_discovery.mod_needs_which_no_module", {m.id, d.id}));
            if (!in(builtins.running, d.id) && reason.empty())
                reason = "needs " + d.id;
        }
        for (const auto& c : m.conflicts) {
            if (!names_builtin(c))
                continue;
            if (!in(builtins.known, c))
                return core::fail(core::errc::not_found,
                                  core::tr("mod_discovery.mod_names_which_no_module", {m.id, c}));
            if (in(builtins.running, c) && reason.empty())
                reason = core::tr("mod_discovery.conflicts", {c});
        }
        if (!reason.empty())
            leave_out(m, std::move(reason));
    }
    for (bool more = true; more;) {
        more = false;
        for (const auto& m : wanted) {
            if (in(gone, m.id))
                continue;
            const auto needs =
                std::find_if(m.depends.begin(), m.depends.end(),
                             [&](const mod_dependency& d) { return in(gone, d.id); });
            if (needs != m.depends.end()) {
                leave_out(m, "needs " + needs->id);
                more = true;
            }
        }
    }
    std::erase_if(wanted, [&](const mod_manifest& m) { return in(gone, m.id); });
    auto ordered = resolve_load_order(std::move(wanted));
    if (!ordered)
        return std::unexpected(ordered.error());
    for (auto& manifest : *ordered) {
        const auto at = std::find_if(found.begin(), found.end(), [&](const found_mod& m) {
            return m.manifest.id == manifest.id;
        });
        // (Asked of the mods to be loaded: one not enabled, or for another game, stops nothing.)
        if (manifest.api != api_version) {
            const std::string says =
                manifest.api == 0 ? core::tr("mod_discovery.names_no_mod_interface_written")
                                  : core::tr("mod_discovery.written_mod_interface_which_program",
                                             {std::to_string(manifest.api)});
            return core::fail(core::errc::bad_format,
                              core::tr("mod_discovery.mod_mod_toml_needs_api",
                                       {manifest.id, says, (at->dir / "mod.toml").string(),
                                        std::to_string(api_version)}));
        }
        if (!renamed.empty()) {
            auto source = vfs::directory_source::open(at->dir);
            if (!source)
                return std::unexpected(source.error());
            for (const auto& [old, now] : renamed)
                if ((*source)->exists(std::string(old)))
                    return core::fail(core::errc::bad_format,
                                      core::tr("mod_discovery.mod_has_been_renamed",
                                               {manifest.id, std::string(old), std::string(now)}));
        }
        out.mods.push_back({std::move(manifest), at->dir, at->by_game});
    }
    return out;
}

core::result<void> mount_player_mods(vfs::vfs& files, const player_mods& mods) {
    for (const auto& mod : mods.mods) {
        if (mod.own_script)
            continue;
        auto source = vfs::directory_source::open(mod.dir);
        if (!source)
            return std::unexpected(source.error());
        files.mount("mod:" + mod.manifest.id, std::move(*source));
    }
    return {};
}

} // namespace starspeed::ext
