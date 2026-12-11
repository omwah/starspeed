// A fleet that attacks on a journey in The Long Ebb is in view from the moment the tug drops out of
// the drive into its fight (the ambush when the meeting's time ends: the meeting before it is held in
// the drive, with only the stars in the view and the fleet's ship in the target's display; the rule
// `journey_meetings`).
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/hooks/game_data.h"
#include "games/common/replay.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// A fleet that attacks on a journey, and the game's variable that has it so.
struct attackers {
    const char* name;
    int species, level;
    const char* variable;
    std::int64_t value;
    std::int64_t orrow_standing = 16; ///< the grievance of the Orrow (16: where a new game has them, and they attack from 14)
};

/// Every size of every fleet that engages on a journey: the Orrow (at the grievance a new game
/// has), small and, late in the game, full; the Sesh of the gauntlet (two) and of the wager
/// (three).
constexpr attackers fleets[]{{"orrow_small", 3, 0, "mod.long-ebb.day", 0},
                             {"orrow_full", 3, 1, "mod.long-ebb.day", 30},
                             {"sesh_small", 4, 0, "ebb.gauntlet", 1},
                             {"sesh_full", 4, 1, "ebb.wing_wager", 1}};

/// A game sent on a journey on which `fleet` is met, up to the warning of it in the drive.
struct journey {
    journey(const attackers& fleet, const std::string& saves)
        : fleet(fleet), run(fresh_dir(saves.c_str())) {}

    ::testing::AssertionResult warned() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        auto& world = run.game->world();
        for (const auto player : world.view<games::player_tag>())
            world.get<games::variables>(player).values[fleet.variable] = fleet.value;
        for (const auto player : world.view<games::player_tag>())
            world.get<games::variables>(player).values["species.3.standing"] = fleet.orrow_standing;
        games::common::campaign_view_adapter(*run.game).meet_by_force(fleet.species);
        auto chart = run.game->make_named("chart", {});
        auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
        if (!map)
            return ::testing::AssertionFailure() << "there is no chart";
        run.session->screens().push(std::move(chart));
        walk->run_ticks(2);
        entt::entity to = entt::null;
        for (const auto e : world.view<games::star_system_info>())
            if (world.get<games::star_system_info>(e).index == 3)
                to = e;
        if (!map->select(to) || !press(*walk, "key:return"))
            return ::testing::AssertionFailure() << "the drive does not start";
        for (int t = 0; t < 3000; ++t) {
            if (cockpit() && cockpit()->warp_meeting())
                return ::testing::AssertionSuccess();
            walk->run_ticks(1);
        }
        return ::testing::AssertionFailure() << "no fleet is met";
    }

    games::screens::combat_screen* cockpit() {
        return dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
    }

    /// Runs to the first tick the tug has dropped out of the drive into the fleet's fight: the
    /// meeting held in the drive is over and the cockpit that follows it is falling in.
    bool drops_out() {
        for (int t = 0; t < 3000; ++t) {
            if (cockpit() && !cockpit()->journey_meeting() && cockpit()->coming_in())
                return true;
            walk->run_ticks(1);
        }
        return false;
    }

    /// Runs until the fight the ambush opens is on: the tug out of the meeting, the fleet's ships in the fight's
    /// table and the hostile phase begun.
    bool fight_opens() {
        for (int t = 0; t < 3000; ++t) {
            if (cockpit() && !cockpit()->journey_meeting() && cockpit()->sim().status().phase == 2) {
                int ships = 0;
                for (int i = 2; i < cockpit()->sim().count(); ++i)
                    ships += cockpit()->sim().at(i).category == 5 && cockpit()->sim().at(i).owner == fleet.species;
                return ships > 0;
            }
            walk->run_ticks(1);
        }
        return false;
    }

    /// One tick, and the picture after it. With `without_ships` the fleet is left out of that
    /// tick's view, and put back after the picture is drawn: the fight itself goes as it did.
    content::image tick(bool without_ships) {
        std::vector<int> left_out;
        auto* const before = cockpit();
        const auto leave_out = [&](games::screens::combat_screen* in) {
            if (!without_ships || !in)
                return;
            auto& world = wide_world_of(*in);
            for (int i = 2; i < world.count; ++i) {
                auto& b = world.bodies[static_cast<std::size_t>(i)];
                if (b.category == 5 && b.owner == fleet.species && !(b.model & 0x80)) {
                    b.model |= 0x80;
                    left_out.push_back(i);
                }
            }
        };
        leave_out(before);
        walk->run_ticks(1);
        if (cockpit() != before) {
            left_out.clear();
            leave_out(cockpit());
        }
        auto picture = walk->picture();
        for (const int i : left_out)
            wide_world_of(*cockpit()).bodies[static_cast<std::size_t>(i)].model &=
                static_cast<std::uint16_t>(~0x80);
        return picture;
    }

    attackers fleet;
    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

/// The largest patch of the cockpit's window (of the 1920 by 1080 picture) that two pictures differ
/// in: how many pixels, and its longer side.
struct patch {
    int pixels = 0, across = 0;
};

patch largest_patch(const content::image& a, const content::image& b) {
    constexpr int left = 128, top = 24, wide = 1664, high = 660;
    patch best;
    if (a.width != 1920 || b.width != 1920)
        return best;
    std::vector<char> differs(wide * high, 0);
    for (int y = 0; y < high; ++y)
        for (int x = 0; x < wide; ++x) {
            const std::size_t at =
                (static_cast<std::size_t>(y + top) * 1920 + static_cast<std::size_t>(x + left)) * 4;
            int sum = 0;
            for (std::size_t k = 0; k < 3; ++k)
                sum += std::abs(int(a.pixels[at + k]) - int(b.pixels[at + k]));
            differs[static_cast<std::size_t>(y * wide + x)] = sum > 36;
        }
    std::vector<int> open;
    for (int start = 0; start < wide * high; ++start) {
        if (!differs[static_cast<std::size_t>(start)])
            continue;
        differs[static_cast<std::size_t>(start)] = 0;
        open.assign(1, start);
        int pixels = 0, x0 = wide, x1 = 0, y0 = high, y1 = 0;
        while (!open.empty()) {
            const int at = open.back();
            open.pop_back();
            const int x = at % wide, y = at / wide;
            ++pixels;
            x0 = std::min(x0, x), x1 = std::max(x1, x);
            y0 = std::min(y0, y), y1 = std::max(y1, y);
            // (A model's pixels a pixel apart are one ship.)
            for (int ny = std::max(0, y - 2); ny <= std::min(high - 1, y + 2); ++ny)
                for (int nx = std::max(0, x - 2); nx <= std::min(wide - 1, x + 2); ++nx)
                    if (std::exchange(differs[static_cast<std::size_t>(ny * wide + nx)], 0))
                        open.push_back(ny * wide + nx);
        }
        if (pixels > best.pixels)
            best = {pixels, std::max(x1 - x0, y1 - y0) + 1};
    }
    return best;
}

/// A ship a player can notice: 16 pixels across of the picture's 1920, and 80 in all.
constexpr int noticed_pixels = 80, noticed_across = 16;

/// Runs a pair of the same journey, one of which leaves the ships out of its view, to the drop-out,
/// and gives the largest patch the ships make at each of the ticks asked for (counted from it).
std::vector<patch> ships_seen(journey& with, journey& without, const std::vector<int>& at) {
    std::vector<patch> seen;
    int tick = 0;
    for (const int wanted : at) {
        for (; tick < wanted; ++tick) {
            with.walk->run_ticks(1);
            without.tick(true);
        }
        const auto a = with.tick(false);
        const auto b = without.tick(true);
        ++tick;
        seen.push_back(largest_patch(a, b));
    }
    return seen;
}

/// How far from the tug the nearest ship of the fleet is.
double nearest(const games::screens::combat_screen& cockpit, int species) {
    double least = 1e18;
    const auto me = cockpit.sim().at(0);
    for (int i = 2; i < cockpit.sim().count(); ++i) {
        const auto o = cockpit.sim().at(i);
        if (o.category == 5 && o.owner == species)
            least = std::min(
                least, std::hypot(double(o.x - me.x), double(o.y - me.y), double(o.z - me.z)));
    }
    return least;
}

} // namespace

TEST(long_ebb_dropout, a_fleet_that_engages_is_seen_from_the_drop_out_into_its_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto& fleet : fleets) {
        SCOPED_TRACE(fleet.name);
        journey with(fleet, std::string("starspeed_long_ebb_dropout_a_") + fleet.name);
        journey without(fleet, std::string("starspeed_long_ebb_dropout_b_") + fleet.name);
        // (Balance tests run at the old speed until the fast setting is rebalanced.)
        at_a_ship_speed_of_100(with.run);
        at_a_ship_speed_of_100(without.run);
        ASSERT_TRUE(with.warned());
        ASSERT_TRUE(without.warned());
        EXPECT_FALSE(with.run.game->data().rules.meetings_show_the_fleet)
            << "the pack's game.json leaves the rule out: the flow has it by itself";
        EXPECT_TRUE(with.run.game->data().rules.journey_meetings) << "the pack's game.json";
        EXPECT_TRUE(with.cockpit()->driving()) << "the tug is held in the drive until the ambush";
        ASSERT_TRUE(with.drops_out());
        ASSERT_TRUE(without.drops_out());
        ASSERT_TRUE(with.cockpit()->coming_in()) << "the tug is dropping out into the fight";
        EXPECT_GT(nearest(*with.cockpit(), fleet.species), 10000)
            << "the fleet starts no nearer for being seen";
        // The first frame, a second on (the view still running in) and four seconds on.
        const auto seen = ships_seen(with, without, {4, 70, 280});
        const char* const when[]{"the first frame", "a second on", "four seconds on"};
        for (std::size_t i = 0; i < seen.size(); ++i) {
            EXPECT_GE(seen[i].pixels, noticed_pixels) << when[i];
            EXPECT_GE(seen[i].across, noticed_across) << when[i];
        }
        // And the fight itself opens, hostile, with the fleet in its table.
        EXPECT_TRUE(with.fight_opens()) << "the ambush opens the fight";
        EXPECT_EQ(with.cockpit()->sim().status().phase, 2);
    }
}

TEST(long_ebb_dropout, a_meeting_held_in_the_drive_has_only_the_stars_in_its_view) {
    SKIP_WITHOUT_LARGE_FILES();
    journey with(fleets[1], "starspeed_long_ebb_dropout_off_a");
    journey without(fleets[1], "starspeed_long_ebb_dropout_off_b");
    ASSERT_TRUE(with.warned());
    ASSERT_TRUE(without.warned());
    for (const auto& p : ships_seen(with, without, {4, 70, 280}))
        EXPECT_EQ(p.pixels, 0);
    EXPECT_TRUE(with.cockpit()->warp_meeting()) << "and the tug is in the drive still";
}

TEST(long_ebb_dropout, an_attack_a_hail_ends_in_is_seen_within_a_second_with_no_fall) {
    SKIP_WITHOUT_LARGE_FILES();
    // The probe fired in the meeting hails the fleet; a talk that ends in an attack opens the
    // fight at once, in the tug's own cockpit.
    for (auto fleet : {fleets[1], fleets[3]}) {
        fleet.orrow_standing = 13; // (a fleet that answers the hail: the Orrow do not attack below 14)
        SCOPED_TRACE(fleet.name);
        journey with(fleet, std::string("starspeed_long_ebb_dropout_c_") + fleet.name);
        journey without(fleet, std::string("starspeed_long_ebb_dropout_d_") + fleet.name);
        // (Balance tests run at the old speed until the fast setting is rebalanced.)
        at_a_ship_speed_of_100(with.run);
        at_a_ship_speed_of_100(without.run);
        for (auto* const game : {&with, &without}) {
            ASSERT_TRUE(game->warned());
            ASSERT_TRUE(press(*game->walk, "key:o"));
            // (The talk is left by its last line each time. Its end is what is tested, not what
            // is said in it: it is made to end hostile.)
            bool talked = false;
            for (int line = 0; line < 20; ++line) {
                auto* const wrapped =
                    dynamic_cast<games::common::then_screen*>(game->run.session->screens().top());
                auto* const talk =
                    wrapped ? dynamic_cast<games::screens::conversation_screen*>(wrapped->inner())
                            : nullptr;
                if (!talk || !talk->runner().current())
                    break;
                talked = true;
                auto& world = game->run.game->world();
                for (const auto player : world.view<games::player_tag>())
                    world.get<games::variables>(player).values["hostile"] = 2;
                const auto& state = *talk->runner().current();
                talk->pick(state.continue_to.empty()
                               ? talk->runner().lines().size() + state.choices.size() - 1
                               : 0);
                game->walk->run_ticks(6);
            }
            ASSERT_TRUE(talked) << "the probe opens the hail";
            ASSERT_NE(game->cockpit(), nullptr);
            EXPECT_FALSE(game->cockpit()->coming_in()) << "the fight opens with no fall";
        }
        // (The two have been in their cockpits for as long.)
        const auto seen = ships_seen(with, without, {0, 40});
        for (const auto& p : seen) {
            EXPECT_GE(p.pixels, noticed_pixels);
            EXPECT_GE(p.across, noticed_across);
        }
    }
}
