#pragma once
// An original game started for a test's fights, as a walk starts it: the game loaded from its
// files, its random numbers seeded and its title screen on a session of its own.
#include "games/common/campaign/campaign.h"
#include "games/common/preferences.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "hyperspeed_pack.h"
#include "original_campaign.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <memory>
#include <utility>

namespace starspeed::test {

/// What a fight is flown on: the game started to a campaign, with the session that runs it.
struct started_game {
    std::unique_ptr<test::hyperspeed_pack> second;
    std::unique_ptr<games::common::campaign> first;
    std::unique_ptr<games::session> session;
    games::common::campaign* engine = nullptr;
};

/// Starts the game in `files` (Hyperspeed with `hyperspeed`, else Lightspeed), as a walk starts
/// it, with the random numbers seeded, its saves in `saves`.
inline bool start_game(started_game& out, vfs::vfs& files, bool hyperspeed,
                       const std::filesystem::path& saves) {
    const auto kept = std::make_shared<games::preferences>(settings::settings{});
    const content::font* font = nullptr;
    if (hyperspeed) {
        auto game = test::hyperspeed_pack::load(files, saves);
        if (!game)
            return false;
        out.second = std::move(*game);
        out.engine = out.second->engine();
        font = &out.second->font();
    } else {
        auto game = test_support::load_original(files, saves);
        if (!game)
            return false;
        out.first = std::move(*game);
        out.engine = out.first.get();
        font = &out.first->font();
    }
    out.engine->seed_random(7);
    out.engine->set_preferences(kept);
    out.session = std::make_unique<games::session>(*font, games::ui::default_bindings(),
                                                   content::font{}, nullptr);
    out.session->set_preferences(kept);
    out.session->screens().push(out.engine->make_plain_title_screen());
    return true;
}

} // namespace starspeed::test
