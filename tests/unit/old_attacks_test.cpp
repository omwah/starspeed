// For one step: the choices the code had, beside the rules read as data.
#include <gtest/gtest.h>

#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/travel.h"

#include <set>
#include <tuple>
#include <utility>
#include <vector>

using namespace starspeed::games;

TEST(old_attacks, the_rules_read_decide_and_draw_as_the_old_choices_did) {
    for (const bool second : {false, true}) {
        const auto data = common::shipped_game_data(second ? "starspeed.hyperspeed" : "starspeed.lightspeed");
        ASSERT_TRUE(data) << data.error().message;
        EXPECT_EQ(data->clusters.size(), second ? 4u : 2u);
        long attacking = 0, drawing = 0, asked = 0;
        for (const auto& cluster : data->clusters)
            for (const auto& species : data->species_list)
                for (int standing = 0; standing < 256; ++standing)
                    for (const int other : {0, 1, 128, 255})
                        // (Every remainder of the widest mask any rule has.)
                        for (int drawn = 0; drawn < 4; ++drawn) {
                            const auto run = [&](bool old) {
                                std::vector<std::pair<int, unsigned>> reads;
                                int draws = 0;
                                const auto byte = [&](int of, unsigned offset) {
                                    reads.emplace_back(of, offset);
                                    return offset == 1 ? standing : offset == 13 ? other : 77;
                                };
                                const auto random = [&] { ++draws; return 0x7ff0 + drawn; };
                                const bool attacks =
                                    old ? common::species_attacks(cluster.number, species.number, byte, random)
                                        : common::species_attacks(
                                              data->attack_rule_of(cluster.number, species.number), species.number,
                                              byte, random);
                                return std::tuple{attacks, draws, reads};
                            };
                            const auto before = run(true), now = run(false);
                            ASSERT_EQ(now, before) << "cluster " << cluster.number << " species " << species.number
                                                   << " standing " << standing << " other " << other << " drawn "
                                                   << drawn << " second game " << second;
                            attacking += std::get<0>(now);
                            drawing += std::get<1>(now);
                            ++asked;
                        }
        EXPECT_GT(attacking, asked / 10);
        EXPECT_LT(attacking, asked);
        EXPECT_GT(drawing, asked / 20);
    }
}
