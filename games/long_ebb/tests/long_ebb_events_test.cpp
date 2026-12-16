// The events a script hears in the Long Ebb as the launcher runs it, and what it asks for: a fight
// goes the same whether a script hears it or not, what is asked for in a fight waits for a cockpit
// with no fight on, and the screens are told of.
#include "games/long_ebb/tests/long_ebb_frames.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace long_ebb_tests {
namespace {

/// A player's mod of `main.lua`, written to a directory of its own under `root`.
ext::found_mod listener(const std::filesystem::path& root, const std::string& source) {
    const auto dir = root / "listener";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "main.lua", std::ios::binary) << source;
    ext::found_mod mod;
    mod.manifest.id = "listener";
    mod.manifest.kind = ext::mod_kind::lua;
    mod.manifest.api = 1;
    mod.manifest.experimental = true;
    mod.dir = dir;
    return mod;
}

/// Hears the fight start and does all a handler may there: it tries to draw (refused), writes its
/// own variables, emits, asks for a screen and a sound.
constexpr const char* hears_the_fight = R"(
    local ss = starspeed
    ss.on("fight_started", function(e)
        local drew = pcall(ss.random, 6)
        ss.vars.set("heard", e.species)
        ss.vars.set("drew", drew and 1 or 0)
        ss.emit("fight", {species = e.species})
        ss.screen.open("chart")
        ss.sound("effect.ui.confirm")
    end)
    ss.on("named:fight", function(e)
        ss.vars.set("emitted", e.species)
        ss.vars.set("drew_after", pcall(ss.random15) and 1 or 0)
    end)
)";

/// What a run of a fight shows: a hash of every fourth tick's picture, the stream at the end, what
/// the listener wrote, and what waits.
struct fight_seen {
    std::vector<std::uint64_t> pictures;
    std::uint64_t stream = 0;
    std::int64_t heard = 0, drew = -1, emitted = 0, drew_after = -1;
    std::size_t waiting = 0;
    std::string top;
    bool takes_requests = true;
};

std::uint64_t fnv(const content::image& picture) {
    std::uint64_t h = 1469598103934665603ull;
    for (const auto byte : picture.pixels)
        h = (h ^ byte) * 1099511628211ull;
    return h;
}

fight_seen fly(const std::string& name, bool listening) {
    fight_seen seen;
    const auto root = test_files::temp_root() / ("starspeed_events_" + name);
    long_ebb_run run(root / "saves");
    run.request.species = 2;
    run.request.intro = false;
    if (listening)
        run.more_mods.push_back(listener(root, hears_the_fight));
    const auto started = run.start();
    EXPECT_TRUE(started);
    if (!started)
        return seen;
    const auto recording = input::parse_recording(practice_fight_keys(nullptr), "fight");
    EXPECT_TRUE(recording);
    if (!recording)
        return seen;
    games::headless_run walk(*run.session);
    std::size_t step = 0;
    for (std::uint64_t tick = 0; tick < 400; ++tick) {
        while (step < recording->steps.size() && recording->steps[step].tick == tick)
            walk.feed(recording->steps[step++].event);
        if (!walk.tick())
            break;
        if (tick % 4 == 3) // (a picture every fourth tick)
            seen.pictures.push_back(fnv(run.session->draw()));
    }
    seen.stream = run.host->random().state();
    if (const auto* vars = run.game->mod_variables()) {
        const auto read = [&](const char* n, std::int64_t otherwise) {
            const auto at = vars->find(std::string("mod.listener.") + n);
            return at == vars->end() ? otherwise : at->second;
        };
        seen.heard = read("heard", 0);
        seen.drew = read("drew", -1);
        seen.emitted = read("emitted", 0);
        seen.drew_after = read("drew_after", -1);
    }
    seen.waiting = run.host->requests()->openings().size();
    seen.top = std::string(run.session->screens().top()->name());
    seen.takes_requests = run.session->screens().top()->takes_requests();
    std::filesystem::remove_all(root);
    return seen;
}

} // namespace

TEST(long_ebb_events, a_fight_goes_the_same_whether_a_script_hears_it_or_not) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto plain = fly("plain", false);
    const auto heard = fly("heard", true);
    ASSERT_EQ(heard.heard, 2) << "the script heard the fight start";
    EXPECT_EQ(heard.drew, 0) << "and drew no number there";
    EXPECT_EQ(heard.emitted, 2) << "what it emitted was told";
    EXPECT_EQ(heard.drew_after, 0) << "and drew no number either";
    ASSERT_EQ(plain.pictures.size(), heard.pictures.size());
    ASSERT_EQ(plain.pictures.size(), 100u);
    for (std::size_t i = 0; i < plain.pictures.size(); ++i)
        ASSERT_EQ(plain.pictures[i], heard.pictures[i])
            << "the picture of tick " << 4 * i + 4 << " differs";
    EXPECT_EQ(plain.stream, heard.stream) << "the fight's stream is its ships' alone";
    // What it asked for waits: the fight is on, and the cockpit takes no requests.
    EXPECT_EQ(heard.top, "cockpit");
    EXPECT_FALSE(heard.takes_requests);
    EXPECT_EQ(heard.waiting, 1u);
}

TEST(long_ebb_events, what_a_script_asks_for_opens_over_a_cockpit_with_no_fight_on) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = test_files::temp_root() / "starspeed_events_quiet";
    long_ebb_run run(root / "saves");
    run.request.intro = false;
    run.more_mods.push_back(listener(root, R"(
        local ss = starspeed
        local seen, asked = {}, false
        ss.on("screen_opened", function(e)
            seen[#seen + 1] = e.name .. (e.resumed and " resumed" or "")
            if e.name == "cockpit" and not asked then
                asked = true
                ss.screen.open("chart")
            end
        end)
        ss.on("screen_closed", function(e) seen[#seen + 1] = "closed " .. e.name end)
        ss.on("before_save", function() ss.store.seen = seen end)
    )"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(walk.run_ticks(2));
    ASSERT_NE(run.game->start_new_game(1), nullptr);
    // A cockpit in open space, quiet: the chart asked for as it opened is put over it at the end of
    // that tick.
    auto& stack = run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(run.game->make_named("cockpit", {}));
    ASSERT_TRUE(walk.run_ticks(1));
    EXPECT_EQ(stack.names(), (std::vector<std::string>{"cockpit", "chart"}));
    EXPECT_FALSE(run.host->requests()->openings_waiting());
    ASSERT_NE(run.host->mod_states(), nullptr);
    run.host->events().publish(games::hooks::before_save{});
    const auto kept = run.host->mod_states()->collect();
    ASSERT_TRUE(kept.contains("listener")) << kept.dump();
    std::vector<std::string> told;
    for (const auto& line : kept["listener"]["store"]["seen"])
        told.push_back(line.get<std::string>());
    ASSERT_GE(told.size(), 3u) << kept.dump();
    // (The menus before the game are told too; then what the test put aside and opened.)
    EXPECT_EQ(told.front(), "main_menu") << kept.dump();
    EXPECT_EQ(std::vector<std::string>(told.end() - 2, told.end()),
              (std::vector<std::string>{"cockpit", "chart"}));
    std::filesystem::remove_all(root);
}

} // namespace long_ebb_tests
