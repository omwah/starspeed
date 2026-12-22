// The original games' cockpit held 4 refreshes a frame at 60 Hz, end to end: an original game's
// practice fight on a session, run by the launcher's pass of the main loop (app/starspeed/main.cpp)
// as it decides what each pass does, on a display the test models (a refresh every period, a
// present with vsync coming back just after the next refresh, a little late by a varying amount;
// no window, no sleeps). The pass is copied here from the launcher: the clock that runs the ticks
// (sim::display_clock) to the time the pass clock asks, the refresh grid fed by the presents that
// waited, the cadence kept only for an original game's screen that counts its frames, with vsync,
// the grid locked and the display at 59.5 to 60.5 Hz, and the picture drawn afresh or the one kept
// presented again. What each refresh shows is recorded: the frame it was drawn at and its hash.
// Whether a screen's frames are counted for the cadence is the run's policy's, as in the launcher:
// the one the program picks for the game's files (games::run_policy_for: an original game's), or a
// pack's (games::host::make_pack_run_policy), run as they are, not copied.
//
// What this does not cover: the launcher's own code (the loop is copied, and a test below checks
// that the lines it copies are still the launcher's, word for word); a real window, its presents
// and their timing; the GPU executor's path (a picture told in layers, which is not kept); a window
// hidden, covered or changed; the readout. A pack is modelled by its policy alone, over the
// original game's fight (a pack's fights count no frames either: combat_screen::frames_made is
// empty in the wide world).
#include "core/fnv.h"
#include "core/sim_clock.h"
#include "dos16/sim/frame_cadence.h"
#include "game_data.h"
#include "games/builtin_modules.h"
#include "games/common/host/run_policy.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/wide/host/pack_run.h"
#include "sim/display_clock.h"
#include "sim/frame_pacing.h"
#include "sim/refresh_grid.h"
#include "sim/schedule.h"
#include "sim/simulation.h"
#include "sim/world.h"
#include "started_game.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;

/// A lateness of 0 to `most` ns that varies from call to call, the same in every run.
struct lateness {
    std::uint64_t state = 123456789;
    std::uint64_t most;
    explicit lateness(std::uint64_t m) : most(m) {}
    std::uint64_t draw() {
        if (most == 0)
            return 0;
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        return (state >> 33) % (most + 1);
    }
};

/// The display the loop presents to.
struct display {
    double real_hz = 60.0;   ///< how often it refreshes
    double stated_hz = 60.0; ///< what the platform says it refreshes at (0: not known)
    bool vsync = true;
    std::uint64_t most_late = 2'000'000; ///< the most a present or a wake comes after its refresh
    std::uint64_t phase = 0; ///< how long after a refresh the game's clock is set going (ns)
};

/// What a refresh showed.
struct shown {
    std::uint64_t frame = 0;   ///< the frames the screen had made when the picture was drawn
    std::uint64_t picture = 0; ///< the picture's hash
    std::uint64_t screen = 0;  ///< the screen on display when it was drawn
    bool cadenced = false;     ///< the pass kept the cadence
    bool fresh = false;        ///< the pass drew a new picture
};

/// The hash of a picture: its size, pixels and colours (as headless_run::picture_hash).
std::uint64_t hash_of(const content::image& p) {
    core::fnv1a hash;
    hash.add_number(static_cast<std::uint64_t>(p.width));
    hash.add_number(static_cast<std::uint64_t>(p.height));
    hash.add(p.pixels.data(), p.pixels.size() * sizeof(p.pixels[0]));
    if (p.pal)
        for (const auto& c : p.pal->colors) {
            hash.add_byte(c.r);
            hash.add_byte(c.g);
            hash.add_byte(c.b);
        }
    return hash.value();
}

/// The launcher's loop over `run`'s session, at 70 ticks a second, presenting to `screen`, the run
/// going as `policy` says (an original game's, or a pack's). `before_pass(k)` is called before the
/// pass of refresh `k` (to give the game input). Returns what each of `count` refreshes showed,
/// from the first refresh after the first present.
std::vector<shown> loop(games::session& session, const display& screen,
                        const games::host::run_policy& policy, int count,
                        const std::function<void(int)>& before_pass = {}) {
    sim::world world{core::sim_clock{70}};
    sim::schedule schedule;
    schedule.add("screens", [&](sim::world&) { session.tick(); });
    ext::event_bus events;
    sim::simulation simulation(world, schedule, events);
    sim::display_clock clock(simulation, true);
    const double period = 1e9 / screen.real_hz;
    const double first = 1'000.0 * 1e9;
    const auto vblank = [&](std::int64_t k) {
        return static_cast<std::uint64_t>(first + period * static_cast<double>(k));
    };
    // (The first refresh after `t`.)
    const auto next_vblank = [&](std::uint64_t t) {
        auto k = static_cast<std::int64_t>((static_cast<double>(t) - first) / period);
        while (vblank(k) <= t)
            ++k;
        return k;
    };
    lateness late(screen.most_late);
    clock.start(vblank(0) + screen.phase);
    sim::display_pacing pacing{
        screen.vsync,
        screen.stated_hz > 0 ? static_cast<std::uint64_t>(1e9 / screen.stated_hz) : 0};
    sim::refresh_grid refreshes;
    refreshes.set_period(sim::refresh_or_usual(pacing));
    sim::pass_clock run_to;
    sim::frame_cadence cadence;
    bool cadenced = false;
    content::image held;
    bool held_ready = false;
    const std::uint64_t not_kept_screen = 0;
    std::uint64_t last_drawn_ns = 0;
    bool first_pass = true;

    std::map<std::int64_t, shown> at_refresh; // what each refresh shows, by its number
    shown on_glass;
    std::int64_t glass_from = 0;
    std::uint64_t now = vblank(0) + late.draw();
    int pass_of_refresh = -1;
    while (true) {
        const auto k = next_vblank(now) - 1; // the refresh this pass woke after
        if (k >= count)
            break;
        if (before_pass && k != pass_of_refresh)
            before_pass(static_cast<int>(k));
        pass_of_refresh = static_cast<int>(k);
        sim::loop_pass pass;
        const auto woke = now;
        const auto advanced_to = run_to.next(
            woke, sim::drawn_time(refreshes, clock.between_ticks() && pacing.vsync, woke),
            refreshes.period());
        pass.ticks_run = clock.pass(advanced_to);
        pass.visible = true;
        pass.moves_between_ticks = clock.between_ticks() && session.moves_between_ticks();
        pass.first = std::exchange(first_pass, false);
        if (!pacing.vsync)
            refreshes.reset();
        refreshes.set_period(sim::refresh_or_usual(pacing));
        const auto made = policy.cadence_frames(session);
        cadenced = made && pass.visible && pacing.vsync && refreshes.locked(woke) &&
                   sim::held_refreshes(pacing.refresh_ns) > 0 &&
                   session.on_display() != not_kept_screen;
        if (!cadenced) {
            cadence.reset();
            held_ready = false;
        } else {
            pass.moves_between_ticks = true;
        }
        const bool draws = sim::pass_draws(pass);
        const bool fresh =
            !draws || !cadenced ||
            cadence.draws_new(refreshes.refresh_number(woke), *made, session.on_display()) ||
            !held_ready;
        if (draws) {
            last_drawn_ns = now;
            shown s;
            s.cadenced = cadenced;
            s.fresh = fresh;
            if (fresh) {
                const auto& frame = session.draw(clock.sub_tick());
                held_ready = cadenced;
                if (held_ready)
                    held = frame;
                s.picture = hash_of(frame);
                s.frame = session.frames_made().value_or(0);
                s.screen = session.on_display();
            } else {
                s.picture = hash_of(held);
                s.frame = on_glass.frame;
                s.screen = on_glass.screen;
            }
            // (Drawing takes a moment; with vsync the present waits for the next refresh and
            // comes back a little after it, else at once.)
            const auto began = now + 300'000;
            std::uint64_t ended = began + 100'000;
            std::int64_t shown_at = next_vblank(began);
            if (pacing.vsync)
                ended = vblank(shown_at) + late.draw();
            if (pacing.vsync && sim::present_waited(began, ended, refreshes.period()))
                refreshes.presented(ended);
            // (What was on the glass stays until this is shown.)
            for (auto r = glass_from; r < shown_at; ++r)
                at_refresh[r] = on_glass;
            on_glass = s;
            glass_from = shown_at;
            now = ended;
        }
        const auto wake = sim::wait_until(
            pacing, draws, pass.moves_between_ticks, now,
            sim::next_tick_wall(refreshes, clock.between_ticks() && pacing.vsync, woke, advanced_to,
                                static_cast<std::uint64_t>(simulation.until_next_tick().count())),
            last_drawn_ns);
        // (A wake is a little late, and never sooner than asked.)
        now = std::max(now, wake) + (wake > now ? late.draw() / 4 : 0) + 1;
    }
    for (auto r = glass_from; r < count; ++r)
        at_refresh[r] = on_glass;
    std::vector<shown> out;
    for (std::int64_t r = 1; r < count; ++r)
        out.push_back(at_refresh.count(r) ? at_refresh[r] : shown{});
    return out;
}

/// The runs of refreshes on which the same frame of the same screen stayed, from `from` to `to`
/// (the first and the last run, cut short, left out), and whether each new frame was the one after.
struct holds {
    std::map<int, int> lengths; ///< refreshes held: how many frames were
    int skipped = 0;            ///< frames never shown
    int went_back = 0;          ///< times a screen's count of frames went down (never expected)
    /// Refreshes presented again (the pass drew nothing new) whose picture was not the one before.
    int not_kept = 0;
    int presented_again = 0; ///< refreshes presented again
    std::string pattern;
};

holds holds_of(const std::vector<shown>& s, std::size_t from, std::size_t to) {
    holds out;
    std::size_t i = from;
    while (i < to && s[i].frame == s[from].frame && s[i].screen == s[from].screen)
        ++i;
    while (i < to) {
        std::size_t j = i;
        while (j < to && s[j].frame == s[i].frame && s[j].screen == s[i].screen) {
            // (The same frame is drawn again at each refresh of its hold, what else changes, such
            // as the sight's blinking and the glowing colours, with it; only a pass at which a
            // new frame waits for its refresh presents the last picture again.)
            if (j > i && !s[j].fresh) {
                ++out.presented_again;
                if (s[j].picture != s[j - 1].picture)
                    ++out.not_kept;
            }
            ++j;
        }
        if (j == to)
            break;
        ++out.lengths[static_cast<int>(j - i)];
        if (out.pattern.size() < 32)
            out.pattern += std::to_string(j - i);
        if (s[j].screen == s[i].screen && s[j].frame != s[i].frame + 1) {
            // (A screen's count of frames never goes down; were it to, the difference would wrap.)
            if (s[j].frame < s[i].frame) {
                ADD_FAILURE() << "the frames made went down from " << s[i].frame << " to "
                              << s[j].frame << " at refresh " << j;
                ++out.went_back;
            } else {
                out.skipped += static_cast<int>(s[j].frame - s[i].frame - 1);
            }
        }
        i = j;
    }
    return out;
}

std::string told(const holds& h) {
    std::string out;
    for (const auto& [n, count] : h.lengths)
        out += std::to_string(n) + ":" + std::to_string(count) + " ";
    return out + "skipped " + std::to_string(h.skipped) + ", presented again " +
           std::to_string(h.presented_again) +
           " (not the picture before: " + std::to_string(h.not_kept) + "), " + h.pattern + "...";
}

/// A practice fight of the first game (species 2, level 2) on a session of its own, with nothing
/// pressed: the cockpit is on top.
struct practice {
    test::started_game game;
    games::screens::combat_screen* cockpit = nullptr;
    bool open(vfs::vfs& files) {
        if (!test::start_game(game, files, false,
                              test_files::temp_root() / "starspeed_cadence_loop"))
            return false;
        auto screen = game.engine->make_combat(2, 2);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return false;
        game.session->screens().push(std::move(screen));
        return true;
    }
};

class cadence_loop : public ::testing::Test {
protected:
    void SetUp() override {
        const auto dir = test::find_game_dir("lightspd.exe");
        if (dir.empty())
            GTEST_SKIP() << "STARSPEED_DATA has no directory with lightspd.exe";
        auto source = vfs::directory_source::open(dir);
        ASSERT_TRUE(source);
        files.mount("game", std::move(*source));
        // (The policy the program picks for the game's files, and a pack's.)
        auto picked = games::run_policy_for(files);
        ASSERT_TRUE(picked) << picked.error().message;
        original_policy = std::move(*picked);
        pack_policy = games::host::make_pack_run_policy({});
        ASSERT_TRUE(fight.open(files));
    }
    vfs::vfs files;
    std::unique_ptr<games::host::run_policy> original_policy;
    std::unique_ptr<games::host::run_policy> pack_policy;
    practice fight;
};

/// The refresh from which every pass of `s` kept the cadence (`s.size()` if none did for good).
std::size_t held_from(const std::vector<shown>& s) {
    std::size_t at = s.size();
    for (std::size_t i = s.size(); i-- > 0;) {
        if (!s[i].cadenced)
            break;
        at = i;
    }
    return at;
}

} // namespace

TEST_F(cadence_loop, an_original_fight_at_sixty_hertz_holds_each_frame_four_refreshes) {
    // (At every phase of the ticks against the refreshes, by 4 ms: at some, frames shown as they
    // come would stay 3, 4 or 5 refreshes.)
    int presented_again = 0;
    for (std::uint64_t phase = 0; phase < 17'000'000; phase += 4'000'000) {
        practice again;
        ASSERT_TRUE(again.open(files));
        display d;
        d.phase = phase;
        const auto s = loop(*again.game.session, d, *original_policy, 60 * 10);
        const auto from = held_from(s);
        ASSERT_LT(from, std::size_t{60})
            << "the grid locks and the cadence is kept within a second";
        const auto h = holds_of(s, from, s.size());
        std::printf("[ measure  ] 60 Hz, phase %2d ms, kept from refresh %zu: %s\n",
                    static_cast<int>(phase / 1'000'000), from + 1, told(h).c_str());
        EXPECT_EQ(h.lengths.size(), 1u) << told(h);
        EXPECT_GT(h.lengths.count(4) ? h.lengths.at(4) : 0, 120) << told(h);
        EXPECT_EQ(h.skipped, 0);
        // (A new frame that comes before its refresh waits, the last picture presented again; at
        // most 2 refreshes a frame.)
        presented_again += h.presented_again;
        EXPECT_LE(h.presented_again, sim::frame_cadence::most_wait * 150) << told(h);
        EXPECT_EQ(h.not_kept, 0) << "a picture presented again is the one presented before";
    }
    EXPECT_GT(presented_again, 0) << "no frame waited for its refresh at any phase";
}

TEST_F(cadence_loop, the_hold_is_kept_from_fifty_nine_and_a_half_to_sixty_and_a_half_hertz) {
    for (const double hz : {59.6, 59.951, 60.4}) {
        practice again;
        ASSERT_TRUE(again.open(files));
        const auto s = loop(*again.game.session, display{hz, hz}, *original_policy, 60 * 20);
        const auto from = held_from(s);
        ASSERT_LT(from, std::size_t{60}) << hz;
        const auto h = holds_of(s, from, s.size());
        std::printf("[ measure  ] %.3f Hz: %s\n", hz, told(h).c_str());
        const int fours = h.lengths.count(4) ? h.lengths.at(4) : 0;
        int others = 0;
        for (const auto& [n, count] : h.lengths)
            if (n != 4) {
                others += count;
                EXPECT_TRUE(n == 3 || n == 5) << hz << ": " << told(h);
            }
        // (A refresh's drift each way is about (60 - hz) * 20 s refreshes: a hold of 3 or 5 for
        // each.)
        EXPECT_LE(others, static_cast<int>(std::abs(60.0 - hz) * 20.0) + 2)
            << hz << ": " << told(h);
        EXPECT_GT(fours, 250) << hz;
        EXPECT_EQ(h.skipped, 0) << hz;
        EXPECT_GT(h.presented_again, 0) << hz;
        EXPECT_EQ(h.not_kept, 0) << hz;
    }
}

TEST_F(cadence_loop, outside_sixty_hertz_without_vsync_or_with_the_rate_unknown_nothing_is_held) {
    struct one {
        display d;
        const char* why;
    };
    for (const auto& [d, why] :
         {one{{59.4, 59.4}, "59.4 Hz"}, one{{60.6, 60.6}, "60.6 Hz"}, one{{75.0, 75.0}, "75 Hz"},
          one{{144.0, 144.0}, "144 Hz"}, one{{60.0, 0.0}, "a rate not known"},
          one{{60.0, 60.0, false}, "no vsync"}}) {
        practice again;
        ASSERT_TRUE(again.open(files));
        const auto s = loop(*again.game.session, d, *original_policy, 60 * 5);
        for (const auto& r : s)
            ASSERT_FALSE(r.cadenced) << why;
    }
}

TEST_F(cadence_loop, a_pack_is_not_held) {
    // (The launcher keeps the cadence for an original game alone; the same fight, as a pack's.)
    const auto s = loop(*fight.game.session, display{}, *pack_policy, 60 * 10);
    for (const auto& r : s)
        ASSERT_FALSE(r.cadenced);
    // (And a pass that draws draws afresh: frames are shown as they come, 3, 4 or 5 refreshes.)
    for (const auto& r : s)
        ASSERT_TRUE(r.fresh);
    // (At some phases of the ticks against the refreshes, frames shown as they come stay 3, 4 or
    // 5 refreshes: what the cadence evens out for an original.)
    bool uneven = false;
    for (std::uint64_t phase = 0; phase < 17'000'000 && !uneven; phase += 2'000'000) {
        practice again;
        ASSERT_TRUE(again.open(files));
        display d;
        d.phase = phase;
        const auto as_pack = loop(*again.game.session, d, *pack_policy, 60 * 4);
        const auto h = holds_of(as_pack, 60, as_pack.size());
        std::printf("[ measure  ] as a pack's, phase %d ms: %s\n",
                    static_cast<int>(phase / 1'000'000), told(h).c_str());
        uneven = h.lengths.size() > 1;
        if (uneven) {
            practice original;
            ASSERT_TRUE(original.open(files));
            const auto o = loop(*original.game.session, d, *original_policy, 60 * 4);
            const auto held = holds_of(o, held_from(o), o.size());
            std::printf("[ measure  ] as an original's:      %s\n", told(held).c_str());
            EXPECT_EQ(held.lengths.size(), 1u) << told(held);
        }
    }
    EXPECT_TRUE(uneven);
}

TEST_F(cadence_loop, another_screen_on_top_starts_the_cadence_again) {
    // The pause menu over the fight (Escape) for three seconds, then the fight again.
    constexpr int paused_at = 60 * 6, resumed_at = 60 * 9;
    auto& session = *fight.game.session;
    const auto key = [&](bool down) {
        session.feed({input::input_event::kind::button, "key:escape", down, 0, 0});
    };
    const auto s = loop(session, display{}, *original_policy, 60 * 16, [&](int k) {
        if (k == paused_at || k == resumed_at)
            key(true);
        if (k == paused_at + 2 || k == resumed_at + 2)
            key(false);
    });
    const auto fight_screen = s[50].screen;
    std::size_t menu_from = 0, back_at = 0;
    for (std::size_t i = paused_at; i < s.size(); ++i)
        if (!menu_from && s[i].screen != fight_screen)
            menu_from = i;
        else if (menu_from && !back_at && s[i].screen == fight_screen)
            back_at = i;
    ASSERT_GT(menu_from, 0u) << "the pause menu came over the fight";
    ASSERT_GT(back_at, menu_from) << "the fight came back";
    for (std::size_t i = menu_from; i < back_at; ++i)
        ASSERT_FALSE(s[i].cadenced) << "a menu counts no frames: refresh " << i;
    // (The fight's first picture again is drawn at once, and the cadence is kept from there.)
    EXPECT_TRUE(s[back_at].fresh);
    const auto before = holds_of(s, 60, menu_from);
    const auto after = holds_of(s, back_at, s.size());
    std::printf("[ measure  ] before the menu: %s\n[ measure  ] after it:        %s\n",
                told(before).c_str(), told(after).c_str());
    EXPECT_EQ(before.lengths.size(), 1u) << told(before);
    EXPECT_EQ(after.lengths.size(), 1u) << told(after);
    EXPECT_EQ(after.lengths.count(4), 1u) << told(after);
    EXPECT_EQ(after.skipped, 0);
    EXPECT_EQ(after.not_kept, 0);
    for (std::size_t i = back_at; i < s.size(); ++i)
        ASSERT_TRUE(s[i].cadenced) << "refresh " << i;
}

TEST(cadence_loop_source, the_lines_modelled_are_still_the_launchers) {
    // The loop above copies these statements of the launcher's pass; one changed there must be
    // changed here too (compared with the spaces and line breaks taken out). (The policies' own
    // answers are not copied: the loop asks the policies themselves.)
    const auto squeezed = [](std::string s) {
        s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return std::isspace(c); }),
                s.end());
        return s;
    };
    const auto source = [&](const char* file) {
        std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/" + file, std::ios::binary);
        EXPECT_TRUE(in) << file;
        return squeezed(
            std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
    };
    const std::string text = source("app/starspeed/main.cpp");
    // (The policy the launcher keeps the cadence by is the one the program picks for the game's
    // files, as the fixture picks it: a pack's where they hold one, else an original game's.)
    const std::string picker = source("games/builtin_modules.cpp");
    for (const char* line : {
             "core::result<std::unique_ptr<host::run_policy>> run_policy_for(const vfs::vfs& "
             "files) { if (!pack::holds_pack(files)) return host::make_original_run_policy(); "
             "auto read = pack::read_manifest(files, pack_module_names()); if (!read) return "
             "std::unexpected(read.error()); return host::make_pack_run_policy(std::move(*read)); "
             "}",
         })
        EXPECT_NE(picker.find(squeezed(line)), std::string::npos)
            << "not in the program's choice of policy: " << line;
    for (const char* line : {
             "auto picked = games::run_policy_for(files);",
             "const auto policy = std::move(*picked);",
             "const auto advanced_to = run_to.next( woke, sim::drawn_time(refreshes, "
             "clock.between_ticks() && pacing.vsync, woke), refreshes.period());",
             "const int ticks_run = clock.pass(advanced_to);",
             "pass.moves_between_ticks = clock.between_ticks() && session.moves_between_ticks();",
             "if (!pacing.vsync) refreshes.reset(); "
             "refreshes.set_period(sim::refresh_or_usual(pacing));",
             "const auto made = policy->cadence_frames(session);",
             "cadenced = made && pass.visible && pacing.vsync && refreshes.locked(woke) && "
             "sim::held_refreshes(pacing.refresh_ns) > 0 && session.on_display() != "
             "not_kept_screen;",
             "if (!cadenced) { cadence.reset(); held_ready = false; } else { "
             "pass.moves_between_ticks = true;",
             "const bool draws = sim::pass_draws(pass);",
             "const bool fresh = !draws || !cadenced || "
             "cadence.draws_new(refreshes.refresh_number(woke), *made, session.on_display()) || "
             "!held_ready;",
             "if (!fresh) { after_drawing = std::chrono::steady_clock::now(); width = held.width; "
             "return presented([&] { return (*plat)->present(held); }); }",
             "const auto& frame = session.draw(sub_tick()); after_drawing = "
             "std::chrono::steady_clock::now(); width = frame.width; held_ready = cadenced; if "
             "(held_ready) held = frame;",
             "if (pacing.vsync && sim::present_waited(began, ended, refreshes.period())) "
             "refreshes.presented(ended);",
             // (The whole wait, every argument: the model passes its own clock, `now`, where
             // the launcher reads `now_ns()`.)
             "wait_for(sim::wait_until( pacing, draws, pass.moves_between_ticks, now_ns(), "
             "sim::next_tick_wall(refreshes, clock.between_ticks() && pacing.vsync, woke, "
             "advanced_to, static_cast<std::uint64_t>(simulation.until_next_tick().count())), "
             "last_drawn_ns));",
         })
        EXPECT_NE(text.find(squeezed(line)), std::string::npos) << "not in the launcher: " << line;
}
