#pragma once
// A campaign of an original game as the tests run it, with no modules: the common rules and the
// original games' species, which a game's module registers when the program runs it.
#include "games/common/campaign/campaign.h"
#include "games/originals/originals.h"

#include <filesystem>
#include <memory>
#include <utility>

namespace starspeed::test_support {

/// `campaign::load`, then the rules a campaign runs on without modules, with the originals'
/// species.
inline core::result<std::unique_ptr<games::common::campaign>>
load_original(const vfs::vfs& files, const std::filesystem::path& save_dir,
              core::shared_rng chance = {}) {
    auto game = games::common::campaign::load(files, save_dir, std::move(chance));
    if (game)
        (*game)->use_own_services(games::originals::default_rules());
    return game;
}

} // namespace starspeed::test_support
