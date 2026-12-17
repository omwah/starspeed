// What a mod hears of the original games' fights as their step goes: the blows on the ship, the
// enemies destroyed and the craft launched and recalled. The fights of the pins' script go the
// same, hash by hash and picture by picture, whether a mod hears them or not, and its handlers draw
// no number there.
#include "ext/mod_manifest.h"
#include "game_data.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "temp_root.h"
#include "tests/fight_pin_script.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <string>

namespace {

using namespace starspeed;
namespace fs = std::filesystem;

/// Hears what the step tells and tries to draw at each (the error caught), writes its own
/// variables and emits.
constexpr const char* listener = R"(
    local ss = starspeed
    local function tried()
        if pcall(ss.random, 6) or pcall(ss.random15) then ss.vars.set("drew", 1) end
    end
    ss.on("ship_hit", function(e)
        ss.vars.add("hits", 1)
        ss.vars.add(e.result, 1)
        ss.vars.add(e.weapon, 1)
        ss.vars.add("broken", #e.broken)
        tried()
        ss.emit("blow", {})
    end)
    ss.on("enemy_destroyed", function(e)
        ss.vars.add("destroyed", 1)
        tried()
    end)
    ss.on("craft_launched", function() ss.vars.add("launched", 1); tried() end)
    ss.on("craft_recalled", function() ss.vars.add("recalled", 1); tried() end)
    ss.on("named:blow", function() ss.vars.add("emitted", 1); tried() end)
)";
/// Draws at a blow with nothing to catch the error: switched off at its first.
constexpr const char* drawer = R"(
    local ss = starspeed
    ss.on("ship_hit", function() ss.vars.add("tries", 1); ss.random(6) end)
)";

struct flown_fight {
    test::pinned_fight pins;
    std::uint32_t stream = 0;
    std::map<std::string, std::int64_t> vars;
};

ext::found_mod script(const fs::path& root, const std::string& id, const char* source) {
    const auto dir = root / id;
    fs::create_directories(dir);
    std::ofstream(dir / "main.lua", std::ios::binary) << source;
    ext::found_mod mod;
    mod.manifest.id = id;
    mod.manifest.kind = ext::mod_kind::lua;
    mod.manifest.api = 1;
    mod.manifest.experimental = true;
    mod.dir = dir;
    return mod;
}

/// The fight of `species` at level 2 in a game begun, flown with the pins' script.
bool fly(vfs::vfs& files, int species, bool listening, flown_fight& out) {
    const auto root =
        test_files::temp_root() /
        ("starspeed_fight_events_" + std::to_string(species) + (listening ? "_heard" : ""));
    fs::remove_all(root);
    bool flown = false;
    {
        auto host = games::host::game_host::open(files);
        EXPECT_TRUE(host) << host.error().message;
        if (!host)
            return false;
        ext::player_mods mine;
        if (listening) {
            mine.mods.push_back(script(root, "listener", listener));
            mine.mods.push_back(script(root, "drawer", drawer));
        }
        (*host)->random().seed(7);
        const auto loaded = (*host)->load_modules(games::builtin_modules(), mine);
        EXPECT_TRUE(loaded) << loaded.error().message;
        if (!loaded)
            return false;
        auto made = games::common::campaign::load(files, root / "saves", (*host)->random());
        EXPECT_TRUE(made) << made.error().message;
        if (!made)
            return false;
        auto* const game = (*host)->keep(std::move(*made));
        game->use_services((*host)->services());
        game->use_events((*host)->events());
        game->use_game_data((*host)->data());
        game->set_player_mods((*host)->player_mod_records());
        game->set_mod_states((*host)->mod_states());
        games::session session(game->font(), games::ui::default_bindings(), game->cockpit_font());
        session.set_events(&(*host)->events());
        session.set_requests((*host)->requests(), nullptr);
        EXPECT_NE(game->start_new_game(1), nullptr);
        (*host)->random().seed(7);
        auto screen = game->make_combat(species, 2);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (cockpit) {
            const auto watching = cockpit->watch();
            session.screens().push(std::move(screen));
            games::headless_run run(session);
            out.pins = test::fly_pinned_fight(run, watching, 600);
            out.stream = (*host)->random().state();
            if (const auto* vars = game->mod_variables())
                for (const auto& [key, value] : *vars)
                    if (key.rfind("mod.", 0) == 0)
                        out.vars[key] = value;
            flown = true;
        }
    }
    fs::remove_all(root);
    return flown;
}

std::int64_t var(const flown_fight& f, const std::string& name, const char* mod = "listener") {
    const auto at = f.vars.find(std::string("mod.") + mod + "." + name);
    return at == f.vars.end() ? 0 : at->second;
}

void the_same_heard_or_not(const char* program) {
    const auto dir = test::find_game_dir(program);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    std::map<std::string, std::int64_t> told;
    int fights = 0;
    for (int species = 2; species <= 31; ++species) {
        flown_fight plain, heard;
        if (!fly(files, species, false, plain))
            continue;
        ASSERT_TRUE(fly(files, species, true, heard));
        ++fights;
        EXPECT_EQ(test::pin_line("fight", plain.pins), test::pin_line("fight", heard.pins))
            << "the fight of species " << species << " goes otherwise when it is heard";
        EXPECT_EQ(plain.stream, heard.stream) << species;
        EXPECT_TRUE(plain.vars.empty());
        EXPECT_EQ(var(heard, "drew"), 0) << "a handler drew in the fight of species " << species;
        EXPECT_EQ(var(heard, "emitted"), var(heard, "hits")) << species;
        EXPECT_EQ(var(heard, "hits"),
                  var(heard, "hull") + var(heard, "shield") + var(heard, "turned"))
            << species;
        EXPECT_EQ(var(heard, "tries", "drawer"), var(heard, "hits") > 0 ? 1 : 0)
            << "the mod whose handler failed is switched off at its first";
        for (const char* name :
             {"hits", "hull", "shield", "destroyed", "launched", "bolt", "ram", "broken"})
            told[name] += var(heard, name);
    }
    ASSERT_GE(fights, 10);
    // (Across the fights the script flies: the ship is hit by bolts and rams, the shields take
    // some, a blow breaks something, enemies are destroyed and the fighter goes out.)
    for (const char* name :
         {"hits", "hull", "shield", "bolt", "ram", "broken", "destroyed", "launched"})
        EXPECT_GT(told[name], 0) << name;
}

} // namespace

TEST(fight_events, the_first_games_fights_go_the_same_whether_a_mod_hears_them_or_not) {
    the_same_heard_or_not("lightspd.exe");
}
TEST(fight_events, the_second_games_fights_go_the_same_whether_a_mod_hears_them_or_not) {
    the_same_heard_or_not("HYPER.EXE");
}
