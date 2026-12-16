// The pins of the original games' fights: a fixed script of keys flown in a practice fight of each
// species that fights, at level 2, with the hash of the fight's objects every thirty frames and of
// the picture every hundred and fifty. They freeze how the fights go and look, so that a change
// meant for other code that moves them is found at once. The pins are in fight_pins.txt, next to
// this file. To take them anew (only when a change to the fights is approved), see
// docs/contributing/fight_pins.md.
#include "game_data.h"
#include "games/common/campaign/campaign.h"
#include "games/common/preferences.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "hyperspeed_pack.h"
#include "original_campaign.h"
#include "temp_root.h"
#include "tests/fight_pin_script.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>

namespace {

using namespace starspeed;
namespace fs = std::filesystem;

/// Frames of the script.
constexpr int frames = 600;
/// The numbers the species of the games' fights go by.
constexpr int first_species = 2, last_species = 31;

/// The text of the file of pins.
std::string recorded_pins() {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/tests/assets/fight_pins.txt",
                     std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// What a fight was flown on: the game started to a campaign, with the session that runs it.
struct started_game {
    std::unique_ptr<test::hyperspeed_pack> second;
    std::unique_ptr<games::common::campaign> first;
    std::unique_ptr<games::session> session;
    games::common::campaign* engine = nullptr;
};

/// Starts the game in `files`, as a walk starts it, with the random numbers seeded.
bool start(started_game& out, vfs::vfs& files, bool hyperspeed, const fs::path& saves) {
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

/// The fight of `species` at level 2 flown with the script on a game of its own.
/// @return false if the species has no fight.
bool flown(vfs::vfs& files, bool hyperspeed, int species, test::pinned_fight& out) {
    started_game game;
    if (!start(game, files, hyperspeed,
               test_files::temp_root() / (hyperspeed ? "starspeed_pins_2" : "starspeed_pins_1")))
        return false;
    auto screen = game.engine->make_combat(species, 2);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    if (!cockpit)
        return false;
    const auto watching = cockpit->watch();
    game.session->screens().push(std::move(screen));
    games::headless_run run(*game.session);
    out = test::fly_pinned_fight(run, watching, frames);
    return true;
}

/// Every species' fight of one game flown twice (the two must agree) and its pin compared with
/// the recorded one.
void pinned(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto pins = test::pins_of(recorded_pins());
    const std::string prefix = hyperspeed ? "second_" : "first_";
    std::set<std::string> flown_names;
    for (int species = first_species; species <= last_species; ++species) {
        const std::string name = prefix + std::to_string(species);
        test::pinned_fight first, second;
        if (!flown(files, hyperspeed, species, first))
            continue;
        ASSERT_TRUE(flown(files, hyperspeed, species, second));
        ASSERT_EQ(test::pin_line(name, first), test::pin_line(name, second))
            << "the same script gives two fights";
        flown_names.insert(name);
        const auto line = test::pin_line(name, first);
        if (test::recording_pins()) {
            std::fprintf(stderr, "%s\n", line.c_str());
            continue;
        }
        const auto at = pins.find(name);
        ASSERT_NE(at, pins.end()) << "no pin is recorded for " << name << ":\n" << line;
        EXPECT_EQ(line, at->second)
            << "the fight of species " << species << " no longer goes as it did";
    }
    if (test::recording_pins())
        return;
    EXPECT_GE(flown_names.size(), 10u) << "fights that were flown";
    for (const auto& [name, line] : pins)
        if (name.rfind(prefix, 0) == 0) {
            EXPECT_TRUE(flown_names.count(name)) << name << " is pinned but its fight is not flown";
        }
}

} // namespace

TEST(fight_pins, the_first_games_fights_go_as_they_did) {
    pinned("lightspd.exe", false);
}
TEST(fight_pins, the_second_games_fights_go_as_they_did) {
    pinned("HYPER.EXE", true);
}
