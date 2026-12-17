// What a script hears of a fight as its step goes, in the Long Ebb: the blows on the tug and the
// enemies destroyed. A whole fight flown by the pilot goes the same, tick by tick, picture by
// picture and number by number, whether a script hears them or not, and the handlers draw no
// number there.
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <string>
#include <vector>

namespace long_ebb_tests {
namespace {

/// Hears the blows and the enemies destroyed, and does all a handler may there: tries to draw
/// (refused, the error caught), writes its own variables, emits, asks for a screen.
constexpr const char* hears_the_blows = R"(
    local ss = starspeed
    local function tried()
        if pcall(ss.random, 6) or pcall(ss.random15) then ss.vars.set("drew", 1) end
    end
    ss.on("ship_hit", function(e)
        local n = ss.vars.add("hits", 1)
        ss.vars.add(e.result, 1)
        ss.vars.add("amount", e.amount)
        ss.vars.add("broken", #e.broken)
        if e.weapon == "bolt" then ss.vars.add("bolts", 1) end
        tried()
        ss.emit("blow", {n = n})
        if n == 1 then ss.screen.open("chart") end
    end)
    ss.on("enemy_destroyed", function(e)
        ss.vars.add("destroyed", 1)
        ss.vars.set("destroyed_species", e.species)
        if e.model ~= 0 then ss.vars.set("destroyed_model", 1) end
        tried()
    end)
    ss.on("named:blow", function(e)
        ss.vars.add("emitted", 1)
        tried()
    end)
)";

/// Draws in the handler of a blow, with nothing to catch the error: the script is switched off at
/// its first, as any script whose handler fails is.
constexpr const char* draws_at_a_blow = R"(
    local ss = starspeed
    ss.on("ship_hit", function()
        ss.vars.add("tries", 1)
        ss.random(6)
    end)
)";

struct blows_seen {
    std::vector<std::uint64_t> fight;    ///< the fight's hash before every tick
    std::vector<std::uint64_t> pictures; ///< a picture every 32 ticks
    std::uint64_t stream = 0;
    fight_record record;
    std::map<std::string, std::int64_t> vars;
};

std::uint64_t fnv(const content::image& picture) {
    std::uint64_t h = 1469598103934665603ull;
    for (const auto byte : picture.pixels)
        h = (h ^ byte) * 1099511628211ull;
    return h;
}

/// A fight against `species` at `level`, of a game begun, flown by the pilot to its end.
blows_seen fly(const std::string& name, int species, int level, bool listening) {
    blows_seen seen;
    const auto root = test_files::temp_root() / ("starspeed_fight_events_" + name);
    std::filesystem::remove_all(root);
    {
        long_ebb_run run(root / "saves");
        run.request.intro = false;
        if (listening) {
            run.more_mods.push_back(script_mod(root, hears_the_blows));
            run.more_mods.push_back(script_mod(root, draws_at_a_blow, "drawer"));
        }
        const auto started = run.start();
        EXPECT_TRUE(started);
        if (!started)
            return seen;
        games::headless_run walk(*run.session);
        walk.run_ticks(2);
        EXPECT_NE(run.game->start_new_game(1), nullptr);
        auto& stack = run.session->screens();
        while (!stack.empty())
            stack.pop();
        run.host->random().seed(5);
        auto screen = run.game->make_combat(species, level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        EXPECT_NE(cockpit, nullptr);
        if (!cockpit)
            return seen;
        const auto watching = cockpit->watch();
        stack.push(std::move(screen));
        seen.record = fly_cockpit(walk, cockpit, species, level, 5, [&](int tick) {
            if (watching.expired())
                return;
            seen.fight.push_back(cockpit->sim().hash());
            if (tick % 32 == 0)
                seen.pictures.push_back(fnv(run.session->draw()));
        });
        seen.stream = run.host->random().state();
        if (const auto* vars = run.game->mod_variables())
            for (const auto& [key, value] : *vars)
                if (key.rfind("mod.", 0) == 0)
                    seen.vars[key] = value;
    }
    std::filesystem::remove_all(root);
    return seen;
}

std::int64_t var(const blows_seen& seen, const char* name, const char* mod = "listener") {
    const auto at = seen.vars.find(std::string("mod.") + mod + "." + name);
    return at == seen.vars.end() ? 0 : at->second;
}

} // namespace

TEST(long_ebb_fight_events, a_whole_fight_goes_the_same_whether_its_blows_are_heard_or_not) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto plain = fly("plain", 4, 1, false);
    const auto heard = fly("heard", 4, 1, true);
    ASSERT_FALSE(plain.fight.empty());
    ASSERT_EQ(plain.fight.size(), heard.fight.size()) << "the fight lasted as long";
    for (std::size_t i = 0; i < plain.fight.size(); ++i)
        ASSERT_EQ(plain.fight[i], heard.fight[i]) << "the fight differs at tick " << i;
    ASSERT_EQ(plain.pictures.size(), heard.pictures.size());
    for (std::size_t i = 0; i < plain.pictures.size(); ++i)
        ASSERT_EQ(plain.pictures[i], heard.pictures[i]) << "the picture of tick " << 32 * i;
    EXPECT_EQ(plain.stream, heard.stream) << "the fight's stream is its ships' alone";
    EXPECT_EQ(plain.record.won, heard.record.won);
    EXPECT_EQ(plain.record.hits, heard.record.hits);
    EXPECT_EQ(plain.record.parts_lost, heard.record.parts_lost);
    EXPECT_EQ(plain.record.kills, heard.record.kills);
    EXPECT_EQ(var(plain, "hits"), 0);

    // The script heard the blows, each once, and the enemies destroyed.
    EXPECT_GT(var(heard, "hits"), 0) << "the tug was hit";
    EXPECT_EQ(var(heard, "hits"), var(heard, "hull") + var(heard, "shield") + var(heard, "turned"));
    EXPECT_GT(var(heard, "hull"), 0);
    EXPECT_GT(var(heard, "amount"), 0);
    EXPECT_GT(var(heard, "bolts"), 0) << "the fleet's bolts";
    EXPECT_GT(var(heard, "destroyed"), 0);
    EXPECT_EQ(var(heard, "destroyed_species"), 4);
    EXPECT_EQ(var(heard, "destroyed_model"), 1);
    EXPECT_EQ(var(heard, "emitted"), var(heard, "hits")) << "what it emitted was told";
    EXPECT_EQ(var(heard, "drew"), 0) << "no handler drew a number while the fight was on";
    if (heard.record.parts_lost > 0) {
        EXPECT_GT(var(heard, "broken"), 0) << "the systems the blows broke parts of";
    }
    // The script whose handler failed to draw was switched off at its first, and the fight went on
    // the same.
    EXPECT_EQ(var(heard, "tries", "drawer"), 1);
}

} // namespace long_ebb_tests
