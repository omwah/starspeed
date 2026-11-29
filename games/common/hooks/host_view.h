#pragma once
#include "games/common/hooks/campaign_front.h"
#include "games/common/hooks/campaign_view.h"

#include "content/content.h"
#include "content/tables.h"
#include "core/rng.h"
#include "ext/event_bus.h"
#include "ext/registry.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <memory>

namespace starspeed::games {
class preferences;
}

namespace starspeed::games::hooks {

class screen_catalog;

/// Loaded things that several screens share.
struct shared_assets {
    content::font text;    ///< the font of most screens
    content::font cockpit; ///< the cockpit's small lettering (empty: `text` serves)
    std::shared_ptr<const content::image> cockpit_picture; ///< the fight's cockpit, or null
};

/// The program as front ends and modules see it. What it returns lasts as long as the run.
class host_view {
public:
    virtual ~host_view() = default;

    /// The game's files, with the mods' over them.
    virtual const vfs::vfs& files() const = 0;
    /// What was taken from the program file.
    virtual const content::game_content& content() const = 0;
    /// The game's one stream of random numbers (every copy shares it).
    virtual core::shared_rng random() const = 0;
    virtual games::preferences& preferences() = 0;
    virtual const std::filesystem::path& save_dir() const = 0;
    virtual const shared_assets& assets() const = 0;
    /// The campaign, or null when this copy of the game cannot run one.
    virtual campaign_view* campaign() = 0;
    virtual campaign_front* front() = 0;
    virtual screen_catalog& screens() = 0;
    /// The behaviours modules provide and wrap.
    virtual ext::registry& hooks() = 0;
    virtual ext::event_bus& events() = 0;
};

} // namespace starspeed::games::hooks
