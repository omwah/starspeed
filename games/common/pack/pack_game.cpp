#include "games/common/pack/pack_game.h"

#include "games/common/campaign/game_data_files.h"
#include "games/common/module/builtin_module.h"
#include "games/common/pack/pack_content.h"
#include "games/common/pack/pack_module.h"
#include "games/common/present/mesh_painter.h"
#include "games/common/present/presentation.h"

#include <memory>
#include <utility>

namespace starspeed::games::pack {

bool holds_pack(const vfs::vfs& files) {
    return files.exists(manifest_file);
}

core::result<pack_manifest> read_manifest(const vfs::vfs& files) {
    const auto text = files.read(manifest_file);
    if (!text)
        return std::unexpected(text.error());
    return read_pack_manifest(std::string(text->begin(), text->end()));
}

std::string module_of(const pack_manifest& manifest) {
    return manifest.runs_on == common_module_id ? std::string(pack_module_id) : manifest.runs_on;
}

core::result<void> apply_pack_options(hooks::game_data& data, const pack_manifest& manifest) {
    data.program.conversations.clear();
    data.program.save_layout = 0;
    if (!manifest.options.empty() && manifest.options != "{}")
        if (auto added = common::add_game_data(data, "game.json", manifest.options); !added)
            return core::fail(added.error().code, "game.toml: " + added.error().message);
    return {};
}

void apply_display(ext::registry& services, const pack_manifest& manifest) {
    if (!manifest.display || !manifest.display->truecolour)
        return;
    const auto shown = *manifest.display;
    services.decorate<present::presentation>(
        "starspeed.display",
        [shown](std::unique_ptr<present::presentation>) -> std::unique_ptr<present::presentation> {
            return present::make_framed_presentation(shown.width, shown.height, {});
        });
}

core::result<void> read_pack_cues(const vfs::vfs& files, hooks::game_data& data,
                                  std::vector<std::string>& warnings) {
    // (The pack is the lowest mount that has a game.toml; what mods mount over it is theirs.)
    const auto manifests = files.read_layers(manifest_file);
    if (!manifests || manifests->empty())
        return core::fail(core::errc::not_found, "there is no pack here");
    const auto& pack = manifests->front().origin;
    audio::cue_map cues;
    if (const auto layers = files.read_layers(cues_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                auto read = audio::cue_map::parse(text, &warnings);
                if (!read)
                    return core::fail(read.error().code,
                                      std::string(cues_file) + ": " + read.error().message);
                cues = std::move(*read);
            }
    cues.allow_layers();
    data.cues = std::move(cues);
    return {};
}

core::result<loaded_pack> load_pack(const vfs::vfs& files, const std::filesystem::path& save_dir,
                                    core::shared_rng chance) {
    auto manifest = read_manifest(files);
    if (!manifest)
        return std::unexpected(manifest.error());
    return load_pack(files, std::move(*manifest), save_dir, std::move(chance));
}

core::result<loaded_pack> load_pack(const vfs::vfs& files, pack_manifest manifest,
                                    const std::filesystem::path& save_dir,
                                    core::shared_rng chance) {
    common::campaign::start from;
    from.build_id = manifest.build_id();
    if (auto applied = apply_pack_options(from.data, manifest); !applied)
        return std::unexpected(applied.error());
    std::vector<std::string>
        warnings; // (the launcher reads the cues for itself, and tells of these)
    if (auto cues = read_pack_cues(files, from.data, warnings); !cues)
        return std::unexpected(cues.error());
    auto content = read_pack_content(files);
    if (!content)
        return std::unexpected(content.error());
    from.content = std::move(*content);
    auto campaign =
        common::campaign::load_with(files, save_dir, std::move(from), std::move(chance));
    if (!campaign)
        return std::unexpected(campaign.error());
    return loaded_pack{std::move(manifest), std::move(*campaign)};
}

} // namespace starspeed::games::pack
