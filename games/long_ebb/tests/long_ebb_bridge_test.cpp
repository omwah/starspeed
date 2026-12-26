// The ark's bridge as a room (rooms/bridge.json, scripts/bridge.lua), entered alone in a game
// begun: the first visit's walk to the desk and the brief, every thing walked to and acted on, the
// ways out, the Warden's rounds and how it stops for the pilot, and the pilot drawn behind and
// before the Warden's desk as they stand.
#include "games/common/campaign/campaign.h"
#include "games/common/replay.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/room/room_screen.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <random>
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
    /// `answers`: played with no player (none: the test plays). `suit`: the suit chosen, as the
    /// pilot screen keeps it (empty: none).
    ::testing::AssertionResult enter(std::optional<std::vector<int>> answers,
                                     const std::string& suit = {}) {
        if (auto ok = run.start(); !ok)
            return ok;
        static_cast<void>(run.game->start_new_game(1));
        run.host->requests()->drop_openings();
        if (!suit.empty())
            run.game->world().get<games::variables>(player()).texts["pilot.suit"] = suit;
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
    const games::room::director::object& actor(const char* id) const {
        return room->room().at(room->room().find(id));
    }
    std::pair<int, int> pilot() const {
        const auto& o = actor("pilot");
        return {static_cast<int>(o.fx / 256), static_cast<int>(o.fy / 256)};
    }
    void put_pilot(int x, int y) { room->room().place(room->room().find("pilot"), x, y); }
    /// How far the pilot is from the Warden as the room's script counts it (squared).
    double apart2() const {
        const auto& a = actor("pilot").record;
        const auto& b = actor("warden").record;
        const double dx = a.x - b.x, dy = (a.y - b.y) * 2.5;
        return dx * dx + dy * dy;
    }
    /// The Warden walks, `most` ticks from now at the most.
    bool warden_walks(int most = 3000) {
        for (int k = 0; k < most && !left; ++k) {
            if (actor("warden").walk != 0)
                return true;
            if (!walk->tick())
                break;
        }
        return false;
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
    // Escape does not leave in the middle of it: it opens the Pause menu, and closes it again.
    press(*game.walk, "key:escape");
    game.walk->run_ticks(3);
    EXPECT_EQ(game.walk->screen_name(), "pause_menu");
    press(*game.walk, "key:escape");
    game.walk->run_ticks(3);
    EXPECT_FALSE(game.left);
    EXPECT_NE(game.room->talk(), nullptr) << "the talk goes on";
    EXPECT_EQ(game.vars()["species.5.met"], 0);
}

TEST(long_ebb_bridge, photo_mode_stands_the_room_still_and_saves_its_picture_without_words) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_photo");
    ASSERT_TRUE(game.enter(std::nullopt));
    ASSERT_TRUE(game.walk->run_ticks(30));
    const auto tick = game.room->room().tick();
    const auto hash = game.run.game->state_hash();
    press(*game.walk, "key:f2");
    ASSERT_TRUE(game.room->photo_mode());
    const auto all = *game.room->photo_part();
    for (int i = 0; i < 4; ++i)
        press(*game.walk, "mouse:wheel_up");
    game.walk->feed(long_ebb_tests::key("key:d", true));
    game.walk->run_ticks(40);
    game.walk->feed(long_ebb_tests::key("key:d", false));
    const auto part = *game.room->photo_part();
    EXPECT_EQ(part.w, all.w / 2) << "twice as close";
    EXPECT_GT(part.x, all.w / 4) << "and moved to the right of the middle";
    EXPECT_LE(part.x + part.w, all.w) << "and no further than the picture goes";
    press(*game.walk, "key:p");
    const auto saved =
        test_files::temp_root() / "starspeed_long_ebb_bridge_photo" / "pictures" / "photo-0001.png";
    EXPECT_TRUE(std::filesystem::exists(saved)) << saved;
    press(*game.walk, "key:escape");
    EXPECT_FALSE(game.room->photo_mode());
    EXPECT_EQ(game.walk->screen_name(), "room.bridge") << "Escape leaves photo mode only";
    EXPECT_EQ(game.run.game->state_hash(), hash);
    // (The room's own clock has run one tick, at most, since: the key let go.)
    EXPECT_LE(game.room->room().tick(), tick + 2);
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
    EXPECT_EQ(game.room->room().key_order().size(), 12u);
    for (const char* const id : {"window", "seats_left", "seats_right", "chart", "seed", "bottle",
                                 "painting", "plants", "cargo", "mending", "warden"}) {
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
    // (No suit chosen, or one the pack has not, is the first.)
    const std::pair<const char*, const char*> chosen[] = {{"", "bridge_pilot_1"},
                                                          {"flight", "bridge_pilot_1"},
                                                          {"work", "bridge_pilot_2"},
                                                          {"patched", "bridge_pilot_3"},
                                                          {"no_such", "bridge_pilot_1"}};
    for (const auto& [suit, costume] : chosen) {
        on_the_bridge game("starspeed_long_ebb_bridge_pilots");
        ASSERT_TRUE(game.enter(std::vector<int>{3}, suit));
        ASSERT_TRUE(game.rest());
        const auto& pilot = game.room->room().at(game.room->room().find("pilot"));
        EXPECT_EQ(pilot.record.sprite, costume) << suit;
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

TEST(long_ebb_bridge, the_warden_goes_its_rounds_with_the_pilot_out_of_its_way) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_rounds");
    ASSERT_TRUE(game.enter(std::vector<int>{3}));
    ASSERT_TRUE(game.rest());
    // The pilot beside it still, it stays where it is.
    const auto& warden = game.actor("warden");
    const auto at = [&] { return std::pair(warden.record.x, warden.record.y); };
    const auto desk = at();
    game.walk->run_ticks(2500);
    EXPECT_EQ(at(), desk);
    game.put_pilot(1381, 921);
    // The places it rests at (more than a second), and that it stands and walks on the floor alone.
    std::vector<std::pair<int, int>> rests;
    int still = 0;
    for (int k = 0; k < 70 * 180; ++k) {
        ASSERT_TRUE(game.walk->tick());
        still = warden.walk == 0 ? still + 1 : 0;
        if (still == 100)
            rests.push_back(at());
        ASSERT_GE(game.room->room().walks()->area_of(at()), 0) << at().first << ", " << at().second;
    }
    ASSERT_FALSE(game.left) << game.failure;
    ASSERT_GE(rests.size(), 6u);
    for (std::size_t k = 1; k < rests.size(); ++k)
        EXPECT_NE(rests[k], rests[k - 1]);
    std::ranges::sort(rests);
    EXPECT_EQ(std::ranges::unique(rests).begin() - rests.begin(), 4) << "every place, in time";
}

TEST(long_ebb_bridge, the_warden_stops_for_a_pilot_who_comes_near_and_goes_on_as_they_leave) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_near");
    ASSERT_TRUE(game.enter(std::vector<int>{3}));
    ASSERT_TRUE(game.rest());
    game.put_pilot(1381, 921);
    ASSERT_TRUE(game.warden_walks());
    game.walk->run_ticks(40);
    const auto& warden = game.actor("warden");
    ASSERT_NE(warden.walk, 0);
    for (const int side : {-1, 1}) {
        game.put_pilot(warden.record.x + side * 240, warden.record.y);
        game.walk->run_ticks(12);
        EXPECT_EQ(warden.walk, 0);
        EXPECT_EQ(warden.faces, side < 0 ? games::room::facing::w : games::room::facing::e);
    }
    const auto stood = std::pair(warden.record.x, warden.record.y);
    game.walk->run_ticks(1000);
    EXPECT_EQ(std::pair(warden.record.x, warden.record.y), stood) << "it waits on them";
    game.put_pilot(stood.first > 960 ? 300 : 1700, 1000);
    EXPECT_TRUE(game.warden_walks(300)) << "it goes on";
}

TEST(long_ebb_bridge, the_pilot_sent_to_the_warden_on_its_rounds_talks_beside_it) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_sent");
    ASSERT_TRUE(game.enter(std::nullopt));
    for (int k = 0; k < 1000 && !game.room->talk(); ++k)
        ASSERT_TRUE(game.walk->tick());
    // (The brief's Leave, by the keys.)
    for (int k = 0; k < 40 && !game.room->waits_for_player(); ++k) {
        press(*game.walk, "key:up");
        game.walk->run_ticks(3);
        press(*game.walk, "key:return");
        game.walk->run_ticks(3);
    }
    ASSERT_TRUE(game.room->waits_for_player());
    game.vars()["mod.long-ebb.day"] = 31;
    const auto& warden = game.actor("warden");
    const auto& pilot = game.actor("pilot");
    for (const auto& [x, y] : {std::pair{1381, 921}, std::pair{420, 1000}}) {
        game.put_pilot(x, y);
        ASSERT_TRUE(game.warden_walks());
        game.walk->run_ticks(60);
        ASSERT_TRUE(game.room->act_on(game.room->room().find("warden")));
        game.walk->run_ticks(8);
        const auto stood = std::pair(warden.record.x, warden.record.y);
        for (int k = 0; k < 1000 && !game.room->talk(); ++k)
            ASSERT_TRUE(game.walk->tick());
        ASSERT_NE(game.room->talk(), nullptr);
        EXPECT_EQ(std::pair(warden.record.x, warden.record.y), stood) << "it stopped at once";
        const int across = pilot.record.x - warden.record.x;
        EXPECT_GE(std::abs(across), 130);
        EXPECT_LE(std::abs(across), 330);
        EXPECT_EQ(warden.faces, across < 0 ? games::room::facing::w : games::room::facing::e);
        EXPECT_EQ(pilot.faces, across < 0 ? games::room::facing::e : games::room::facing::w);
        game.walk->run_ticks(1500);
        EXPECT_EQ(std::pair(warden.record.x, warden.record.y), stood) << "it stays for the talk";
        for (int k = 0; k < 60 && !game.room->waits_for_player(); ++k) {
            press(*game.walk, "key:up");
            game.walk->run_ticks(3);
            press(*game.walk, "key:return");
            game.walk->run_ticks(3);
        }
        ASSERT_TRUE(game.room->waits_for_player()) << "the talk ends";
    }
}

TEST(long_ebb_bridge, the_warden_and_the_pilot_never_walk_through_each_other) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_apart");
    ASSERT_TRUE(game.enter(std::vector<int>{3}));
    ASSERT_TRUE(game.rest());
    auto& d = game.room->room();
    const int pilot = d.find("pilot");
    std::mt19937 any(11);
    double nearest = 1e9;
    int clicks = 0;
    for (int k = 0; k < 70 * 240; ++k) {
        // (Sent about the floor, as a player's clicks do: often to where the Warden is.)
        if (!d.moving(pilot) && any() % 60 == 0) {
            const auto& w = game.actor("warden").record;
            const bool at_it = any() % 2 == 0;
            const int x = at_it ? w.x : 150 + static_cast<int>(any() % 1600);
            const int y = at_it ? w.y : 530 + static_cast<int>(any() % 500);
            ASSERT_TRUE(d.walk(pilot, x, y, false));
            ++clicks;
        }
        ASSERT_TRUE(game.walk->tick());
        nearest = std::min(nearest, game.apart2());
    }
    EXPECT_FALSE(game.left) << game.failure;
    EXPECT_GT(clicks, 50);
    // (A figure is some 50 units across at the window and 85 near: neither is in the other.)
    EXPECT_GT(nearest, 45.0 * 45.0);
}

TEST(long_ebb_bridge, the_porter_carries_its_part_to_the_fitter_and_away_round_who_stands_about) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_porter");
    ASSERT_TRUE(game.enter(std::vector<int>{3}));
    ASSERT_TRUE(game.rest());
    auto& d = game.room->room();
    const auto& part = game.actor("part");
    const auto& porter = game.actor("porter");
    const auto& fitter = game.actor("fitter");
    const auto place = [](const auto& o) { return std::pair(o.record.x, o.record.y); };
    const auto fetched = place(part), works = place(fitter);
    const auto nearest_to = [&](const char* id) {
        const auto& o = game.actor(id).record;
        const double dx = porter.record.x - o.x, dy = (porter.record.y - o.y) * 2.5;
        return dx * dx + dy * dy;
    };
    std::vector<std::pair<int, int>> laid{fetched};
    int looked = 0, sent = 0;
    double nearest = 1e9;
    std::string last;
    std::mt19937 any(5);
    const int pilot = d.find("pilot");
    for (int k = 0; k < 70 * 240; ++k) {
        // (The pilot is sent about the whole while, often to where the porter is.)
        if (!d.moving(pilot) && any() % 90 == 0) {
            const bool at_it = any() % 2 == 0;
            const int x = at_it ? porter.record.x : 300 + static_cast<int>(any() % 1400);
            const int y = at_it ? porter.record.y : 540 + static_cast<int>(any() % 450);
            ASSERT_TRUE(d.walk(pilot, x, y, false));
            ++sent;
        }
        ASSERT_TRUE(game.walk->tick());
        // (The part is on a case or in the porter's hands, never both or neither.)
        const std::string tag(porter.figure->tag());
        const bool in_hand = porter.record.sprite == "automaton_porter_loaded" ||
                             tag.starts_with("lift_") || tag.starts_with("hold_") ||
                             (tag.starts_with("set_") && !part.record.shown);
        ASSERT_NE(part.record.shown, in_hand) << tag << " at " << k;
        if (part.record.shown && place(part) != laid.back())
            laid.push_back(place(part));
        const std::string does(fitter.figure->tag());
        ASSERT_TRUE(does == "work_nw" || does == "look_nw") << does;
        looked += does == "look_nw" && last != does ? 1 : 0;
        last = does;
        nearest = std::min({nearest, nearest_to("pilot"), nearest_to("warden")});
    }
    ASSERT_FALSE(game.left) << game.failure;
    EXPECT_GT(sent, 40);
    EXPECT_EQ(place(fitter), works);
    ASSERT_GE(laid.size(), 5u) << "there and back twice";
    for (std::size_t k = 0; k < laid.size(); ++k)
        EXPECT_EQ(laid[k] == fetched, k % 2 == 0) << k;
    EXPECT_GE(looked, 5);
    EXPECT_GT(nearest, 40.0 * 40.0) << "it walks through someone";
}

TEST(long_ebb_bridge, a_thing_chosen_by_the_keys_shows_its_name_and_no_outline) {
    SKIP_WITHOUT_LARGE_FILES();
    on_the_bridge game("starspeed_long_ebb_bridge_outline");
    ASSERT_TRUE(game.enter(std::vector<int>{3}));
    ASSERT_TRUE(game.rest());
    const int painting = game.room->room().find("painting");
    const auto box = game.room->room().bounds(painting);
    ASSERT_TRUE(box);
    // The picture's pixels down the painting's left side, where an outline would be, and above it.
    const auto part = [&](int left, int top, int width, int height) {
        const auto& shown = game.run.session->draw();
        const int bytes = shown.format == content::pixel_format::rgba8 ? 4 : 1;
        std::vector<std::uint8_t> out;
        for (int row = top; row < top + height; ++row) {
            const auto* const at = shown.pixels.data() + (row * shown.width + left) * bytes;
            out.insert(out.end(), at, at + width * bytes);
        }
        return out;
    };
    const auto side = [&] { return part(box->x - 3, box->y, 4, box->h); };
    const auto above = [&] { return part(box->x, box->y - 24, box->w, 20); };
    const auto bare_side = side(), bare_above = above();
    for (int k = 0; k < 20 && game.room->pointed() != painting; ++k)
        ASSERT_TRUE(press(*game.walk, "key:tab"));
    ASSERT_EQ(game.room->pointed(), painting);
    EXPECT_TRUE(game.room->chosen_by_keys());
    EXPECT_EQ(side(), bare_side) << "no outline";
    EXPECT_NE(above(), bare_above) << "its name";
}

TEST(long_ebb_bridge, the_desk_hides_the_pilot_who_stands_behind_and_not_before) {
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
    game.room->room().place(game.room->room().find("warden"), 1095, 538);
    const auto alone = square(300, 1000, 940, 760);
    ASSERT_FALSE(game.room->room().walk_behinds().empty());
    const int desk = game.room->room().walk_behinds().front().baseline;
    EXPECT_EQ(square(960, desk - 40, 940, 760), alone) << "behind the desk";
    EXPECT_NE(square(960, desk + 60, 940, 760), alone) << "before the desk";
}

TEST(long_ebb_bridge, her_window_looks_out_ahead_of_her_on_the_sun_and_the_world) {
    SKIP_WITHOUT_LARGE_FILES();
    // She lies with her bow to both: the sun is left of the middle and the world right of it, on
    // black. The room stands before them: the window's bars and plants are not in its glass.
    on_the_bridge b("starspeed_long_ebb_bridge_window");
    ASSERT_TRUE(b.enter(std::nullopt));
    ASSERT_TRUE(b.walk->tick());
    b.run.session->draw();
    ASSERT_TRUE(b.room->panes());
    ASSERT_EQ(b.room->panes()->size(), 1u);
    const auto& p = b.room->panes()->front().picture;
    ASSERT_EQ(p.width, 1272);
    ASSERT_EQ(p.height, 380);
    long long left = 0, middle = 0, right = 0, black = 0, before = 0;
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x) {
            const auto* const at =
                &p.pixels[(static_cast<std::size_t>(y) * 1272 + static_cast<std::size_t>(x)) * 4];
            before += at[3] == 0;
            black += at[3] == 255 && at[0] + at[1] + at[2] == 0;
            const bool bright = at[3] == 255 && at[0] > 200;
            left += bright && x < 300;
            middle += bright && x >= 300 && x < 500;
            right += bright && x >= 500;
        }
    EXPECT_GT(left, 2000) << "the sun";
    EXPECT_GT(right, 10000) << "the world's day side";
    EXPECT_LT(middle, 200) << "and only stars between them";
    EXPECT_GT(black, p.width * p.height / 4);
    EXPECT_GT(before, p.width * p.height / 20);
}
