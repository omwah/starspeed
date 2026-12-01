#include "games/common/pack/pack_game.h"

#include "games/common/campaign/game_data_files.h"
#include "games/common/module/builtin_module.h"
#include "games/common/pack/pack_content.h"
#include "games/common/pack/pack_module.h"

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
    return manifest.module == common_module_id ? std::string(pack_module_id) : manifest.module;
}

core::result<loaded_pack> load_pack(const vfs::vfs& files, const std::filesystem::path& save_dir,
                                    core::shared_rng chance) {
    auto manifest = read_manifest(files);
    if (!manifest)
        return std::unexpected(manifest.error());
    common::campaign::start from;
    from.build_id = manifest->build_id();
    // A pack has no conversations of an original's unless its options name some, and no saved game
    // of one.
    from.data.program.conversations.clear();
    from.data.program.save_layout = 0;
    if (!manifest->options.empty() && manifest->options != "{}")
        if (auto added = common::add_game_data(from.data, "game.json", manifest->options); !added)
            return core::fail(added.error().code, "game.toml: " + added.error().message);
    auto content = read_pack_content(files);
    if (!content)
        return std::unexpected(content.error());
    from.content = std::move(*content);
    auto campaign =
        common::campaign::load_with(files, save_dir, std::move(from), std::move(chance));
    if (!campaign)
        return std::unexpected(campaign.error());
    return loaded_pack{std::move(*manifest), std::move(*campaign)};
}

} // namespace starspeed::games::pack
