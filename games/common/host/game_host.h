#pragma once
#include "core/error.h"
#include "core/rng.h"
#include "ext/context.h"
#include "ext/mod_loader.h"
#include "import/detect.h"
#include "vfs/vfs.h"

#include <memory>
#include <utility>

namespace starspeed::games::common {
class campaign;
}

namespace starspeed::games::host {

/// What a run of the program is made of, outside the screens: the player's files and what was found in them, the
/// registry and the events modules register with, the mod loader, the one stream of random numbers, and the game
/// that was loaded.
class game_host {
public:
    /// Looks at `files` (the player's game directory, with any data mods over it), which must outlive the host.
    static core::result<std::unique_ptr<game_host>> open(const vfs::vfs& files);

    game_host(const game_host&) = delete;
    game_host& operator=(const game_host&) = delete;

    const vfs::vfs& files() const { return files_; }
    const import::detection& detected() const { return detected_; }
    ext::registry& services() { return services_; }
    ext::event_bus& events() { return events_; }
    ext::mod_loader& loader() { return loader_; }
    /// The game's one stream of random numbers: whoever loads a game gives it this handle.
    core::shared_rng& random() { return random_; }

    /// Keeps the loaded game for as long as the host lives, with the campaign it runs on (null: it has none).
    template <class Game> Game* keep(std::unique_ptr<Game> game, common::campaign* campaign) {
        Game* const kept = game.get();
        game_ = std::shared_ptr<Game>(std::move(game));
        campaign_ = campaign;
        return kept;
    }
    common::campaign* campaign() const { return campaign_; }

private:
    game_host(const vfs::vfs& files, import::detection detected) : files_(files), detected_(std::move(detected)) {}

    const vfs::vfs& files_;
    import::detection detected_;
    ext::registry services_;
    ext::event_bus events_;
    ext::mod_loader loader_;
    core::shared_rng random_;
    std::shared_ptr<void> game_; ///< last: what it holds may use everything above
    common::campaign* campaign_ = nullptr;
};

} // namespace starspeed::games::host
