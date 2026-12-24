// The ark's bridge as a room (rooms/bridge.json, scripts/bridge.lua), entered alone in a game
// begun: the first visit's walk to the desk and the brief, every thing walked to and acted on, the
// ways out, and the pilot drawn behind and before the Warden's desk as they stand.
#include "games/common/campaign/campaign.h"
#include "games/common/replay.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/room/room_screen.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The bridge entered by the hatch in a new game, nothing of the game's own screens under it.
struct on_the_bridge {
    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::room::screen* room = nullptr;
    bool left = false;
    std::string failure;
    std::vector<std::string> short_of;

    explicit on_the_bridge(const char* saves) : run(fresh_dir(saves)) {}

    auto& vars() { return run.game->world().get<games::variables>(player()).values; }
    entt::entity player() const {
        for (const auto e : run.game->world().view<games::player_tag, games::location>())
            return e;
        return entt::null;
    }
    /// `answers`: played with no player (none: the test plays). `pilot`: the pilot chosen (0:
    /// none).
    ::testing::AssertionResult enter(std::optional<std::vector<int>> answers, int pilot = 0) {
        if (auto ok = run.start(); !ok)
            return ok;
        static_cast<void>(run.game->start_new_game(1));
        run.host->requests()->drop_openings();
        if (pilot != 0)
            vars()["mod.long-ebb.pilot"] = pilot;
        run.game->set_room_answers(std::move(answers));
        run.game->set_room_done([this](const games::room::screen& ended) {
            left = true;
            failure = ended.failure();
            short_of = ended.short_of();
        });
        std::string why;
        auto made = run.game->make_room("bridge", "{}", why, {"hatch", 0, nullptr});
        room = dynamic_cast<games::room::screen*>(made.get());
        if (!room)
            return ::testing::AssertionFailure() << why;
        auto& stack = run.session->screens();
        while (!stack.empty())
            stack.pop();
        stack.push(std::move(made));
        walk = std::make_unique<games::headless_run>(*run.session);
        return ::testing::AssertionSuccess();
    }
    /// Ticks until the room waits for the player (or is left).
    bool rest(int most = 4000) {
        for (int k = 0; k < most && !left; ++k) {
            if (!walk->tick())
                break;
            if (!left && room->waits_for_player())
                return true;
        }
        return false;
    }
    std::pair<int, int> pilot() const {
        const auto& o = room->room().at(room->room().find("pilot"));
        return {static_cast<int>(o.fx / 256), static_cast<int>(o.fy / 256)};
    }
};

} // namespace

TEST(long_ebb_bridge, the_first_visit_walks_to_the_desk_and_opens_the_brief) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_first");
    ASSERT_TRUE(game.enter(std::nullopt));
    const auto hatch = game.pilot();
    for (int k = 0; k < 1000 && !game.room->talk(); ++k)
        ASSERT_TRUE(game.walk->tick());
    ASSERT_NE(game.room->talk(), nullptr) << "the Warden does not speak";
    EXPECT_GT(game.pilot().first, hatch.first + 300) << "the pilot stands at the desk";
    // Escape leaves in the middle of it.
    press(*game.walk, "key:escape");
    game.walk->run_ticks(3);
    EXPECT_TRUE(game.left);
    EXPECT_EQ(game.failure, "");
}

TEST(long_ebb_bridge, the_act_key_skips_the_walk_to_the_desk) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_skip");
    ASSERT_TRUE(game.enter(std::nullopt));
    game.walk->run_ticks(20);
    ASSERT_EQ(game.room->talk(), nullptr);
    press(*game.walk, "key:return");
    game.walk->run_ticks(5);
    EXPECT_NE(game.room->talk(), nullptr);
}

TEST(long_ebb_bridge, every_thing_is_walked_to_and_answers) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_things");
    // (3: the brief's Leave.)
    ASSERT_TRUE(game.enter(std::vector<int>{3}));
    ASSERT_TRUE(game.rest());
    // (Every thing pointed at is one the keys and a pad go through.)
    EXPECT_EQ(game.room->room().key_order().size(), 7u);
    for (const char* const id :
         {"window", "seats_left", "seats_right", "chart", "seed", "warden"}) {
        const int index = game.room->room().find(id);
        ASSERT_GE(index, 0) << id;
        ASSERT_TRUE(game.room->act_on(index)) << id;
        ASSERT_TRUE(game.rest()) << id << ": " << game.failure;
    }
    EXPECT_TRUE(game.room->short_of().empty()) << game.room->short_of().front();
    ASSERT_TRUE(game.room->act_on(game.room->room().find("hatch")));
    game.rest();
    EXPECT_TRUE(game.left) << "the hatch leaves";
    EXPECT_EQ(game.failure, "");
    EXPECT_TRUE(game.short_of.empty());
}

TEST(long_ebb_bridge, the_brief_ends_with_no_player_though_its_first_offers_come_back_to_it) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_alone");
    ASSERT_TRUE(game.enter(std::vector<int>{}));
    ASSERT_TRUE(game.rest()) << "the brief goes round for ever";
    std::vector<int> taken;
    for (const auto& met : game.room->choices_met())
        taken.push_back(met.taken);
    // (What is needed and CONTINUE, what may be paid with and CONTINUE twice, then Leave.)
    EXPECT_EQ(taken, (std::vector<int>{1, 1, 2, 1, 1, 3}));
}

TEST(long_ebb_bridge, a_later_day_has_the_wardens_usual_talk_at_the_desk) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_later");
    ASSERT_TRUE(game.enter(std::vector<int>{3}));
    ASSERT_TRUE(game.rest());
    const auto warden = game.room->room().find("warden");
    // The same day, the Warden has a line and no talk (its usual one greets a pilot come back).
    ASSERT_TRUE(game.room->act_on(warden));
    ASSERT_TRUE(game.rest());
    EXPECT_EQ(game.room->choices_met().size(), 1u);
    game.vars()["mod.long-ebb.day"] = 31;
    ASSERT_TRUE(game.room->act_on(warden));
    ASSERT_TRUE(game.rest()) << "the talk goes round for ever";
    const auto& met = game.room->choices_met();
    ASSERT_GE(met.size(), 4u) << "the days left, the fuel, and Leave";
    EXPECT_EQ(met.back().taken, met.back().shown.back()) << "it ends by its last answer";
    for (const char* const id : {"chart", "window"}) {
        ASSERT_TRUE(game.room->act_on(game.room->room().find(id)));
        ASSERT_TRUE(game.rest()) << id << ": " << game.failure;
    }
}

TEST(long_ebb_bridge, any_of_the_three_pilots_walks_it) {
    SKIP_WITHOUT_LARGE_FILES();
    const std::pair<int, const char*> chosen[] = {{0, "bridge_pilot_1"},
                                                  {1, "bridge_pilot_1"},
                                                  {2, "bridge_pilot_2"},
                                                  {3, "bridge_pilot_3"},
                                                  {4, "bridge_pilot_1"}};
    for (const auto& [number, costume] : chosen) {
        on_the_bridge game("starspeed_long_ebb_bridge_pilots");
        ASSERT_TRUE(game.enter(std::vector<int>{3}, number));
        ASSERT_TRUE(game.rest());
        const auto& pilot = game.room->room().at(game.room->room().find("pilot"));
        EXPECT_EQ(pilot.record.sprite, costume) << number;
        // (The movements scripts/bridge.lua chooses among as the Warden's words are read.)
        for (const std::string move : {"talk_", "open_", "weigh_", "nod_"})
            for (const char* const way : {"s", "n", "e", "w"})
                EXPECT_GE(pilot.sheet->tag_index(move + way), 0) << costume << ": " << move << way;
    }
}

TEST(long_ebb_bridge, the_pilot_moves_now_and_then_while_an_answer_is_chosen) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_moves");
    ASSERT_TRUE(game.enter(std::nullopt));
    for (int k = 0; k < 1000 && !game.room->talk(); ++k)
        ASSERT_TRUE(game.walk->tick());
    ASSERT_NE(game.room->talk(), nullptr);
    std::vector<std::string> moves;
    std::string last;
    for (int k = 0; k < 9000 && !game.left; ++k) {
        ASSERT_TRUE(game.walk->tick());
        const auto& pilot = game.room->room().at(game.room->room().find("pilot"));
        const std::string tag(pilot.figure->tag());
        if (tag != last && tag != "stand_e")
            moves.push_back(tag);
        last = tag;
    }
    EXPECT_FALSE(game.left) << game.failure;
    ASSERT_GE(moves.size(), 8u);
    for (std::size_t k = 1; k < moves.size(); ++k)
        EXPECT_NE(moves[k], moves[k - 1]) << "a movement twice running, at " << k;
}

TEST(long_ebb_bridge, the_desk_and_the_warden_hide_the_pilot_who_stands_behind_and_not_before) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_desk");
    ASSERT_TRUE(game.enter(std::vector<int>{3}));
    ASSERT_TRUE(game.rest());
    // The colours of a square of the picture with the pilot put at (x, y).
    const auto square = [&](int x, int y, int left, int top) {
        game.room->room().place(game.room->room().find("pilot"), x, y);
        // (No tick passes between the pictures, so nothing else moves.)
        const auto& shown = game.run.session->draw();
        std::vector<std::uint8_t> out;
        const int bytes = shown.format == content::pixel_format::rgba8 ? 4 : 1;
        for (int row = top; row < top + 40; ++row) {
            const auto* const at = shown.pixels.data() + (row * shown.width + left) * bytes;
            out.insert(out.end(), at, at + 40 * bytes);
        }
        return out;
    };
    // (The far corner of the floor, clear of the desk: the desk as it is.)
    const auto alone = square(300, 1000, 940, 760);
    const auto desk = game.room->room().at(game.room->room().find("warden")).record.baseline;
    ASSERT_TRUE(desk);
    EXPECT_EQ(square(960, *desk - 40, 940, 760), alone) << "behind the desk";
    EXPECT_NE(square(960, *desk + 60, 940, 760), alone) << "before the desk";
}
