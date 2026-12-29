// A campaign loaded from the files of a release of an original game.
#include "games/dos16/campaign/original_campaign.h"

#include "core/words.h"
#include "dos16/import/detect.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/dos16/supply/original_content.h"

namespace starspeed::games::common {

using core::errc;
using core::fail;

core::result<std::unique_ptr<campaign>> campaign::load(const vfs::vfs& files,
                                                       const std::filesystem::path& save_dir,
                                                       core::shared_rng chance) {
    auto detected = import::detect_game(files);
    if (!detected)
        return std::unexpected(detected.error());
    // (Both games run on this engine, each fed from its own program file, models and data.)
    if (detected->build->module_id.empty())
        return fail(errc::unsupported, core::tr("original_campaign.pack_not_written_yet",
                                                {detected->build->description}));
    auto shipped = shipped_game_data(detected->build->module_id);
    if (!shipped)
        return std::unexpected(shipped.error());
    // The game's words and tables.
    auto made = supply::read_original_content(files, *detected);
    if (!made)
        return std::unexpected(made.error());
    return load_with(files, save_dir,
                     {detected->build->id, std::move(*shipped), std::move(*made), {}, {}},
                     std::move(chance));
}

} // namespace starspeed::games::common
