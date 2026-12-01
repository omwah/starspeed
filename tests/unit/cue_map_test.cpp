#include "audio/cue_map.h"
#include "games/common/audio/cue_names.h"
#include "games/common/audio/embedded_sound.h"
#include "games/common/audio/sound_data.h"
#include "games/common/campaign/game_data_files.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <string>
#include <utility>
#include <vector>

namespace audio = starspeed::audio;
namespace cues = starspeed::games::cues;
namespace sound_data = starspeed::games::sound_data;
using starspeed::games::common::shipped_game_data;

namespace {

/// A driver that notes what it is given.
struct noted final : audio::sound_driver {
    void play(int effect, int argument) override { played.push_back({effect, argument}); }
    void stop() override { ++stops; }
    void tick() override {}
    bool closing_tune_done() const override { return done; }
    std::vector<std::pair<int, int>> played;
    int stops = 0;
    bool done = true;
};

constexpr auto two =
    R"({"cues": {"effect.a": {"sources": [{"driver": "any", "effect": 3, "argument": 2}]},
    "control.b": {"class": "effect", "sources": [{"driver": "any", "effect": 4}]}}, "numbers": {"3": "effect.a"}})";

TEST(cue_map, reads_names_classes_sources_and_numbers) {
    const auto map = audio::cue_map::parse(two);
    ASSERT_TRUE(map) << map.error().message;
    EXPECT_EQ(map->names(), (std::vector<std::string>{"control.b", "effect.a"}));
    ASSERT_TRUE(map->find("effect.a"));
    EXPECT_EQ(map->find("effect.a")->effect, 3);
    EXPECT_EQ(map->find("effect.a")->argument, 2);
    EXPECT_EQ(map->find("control.b")->kind, audio::cue_class::effect);
    EXPECT_FALSE(map->find("effect.c"));
    EXPECT_EQ(map->by_number(3), map->find("effect.a"));
    EXPECT_FALSE(map->by_number(4));
}

TEST(cue_map, refuses_what_it_does_not_read) {
    const auto one = [](const std::string& name, const std::string& entry) {
        return audio::cue_map::parse("{\"cues\": {\"" + name + "\": " + entry + "}}");
    };
    const std::string good = R"({"sources": [{"driver": "any", "effect": 1}]})";
    EXPECT_TRUE(one("effect.x", good));
    for (const char* name :
         {"sound.x", "effect", "effect.", "effect..x", "Effect.x", "effect.X", ""})
        EXPECT_FALSE(one(name, good)) << name;
    for (const char* entry :
         {"{}", R"({"sources": []})", R"({"sources": [{"driver": "adlib", "effect": 1}]})",
          R"({"sources": [{"recording": "a.wav"}]})", R"({"sources": [{"driver": "any"}]})",
          R"({"sources": [{"driver": "any", "effect": 256}]})",
          R"({"sources": [{"driver": "any", "effect": -1}]})",
          R"({"sources": [{"driver": "any", "effect": 1.5}]})",
          R"({"volume": 1, "sources": [{"driver": "any", "effect": 1}]})",
          R"({"class": "tune", "sources": [{"driver": "any", "effect": 1}]})"}) {
        const auto read = one("effect.x", entry);
        ASSERT_FALSE(read) << entry;
        EXPECT_NE(read.error().message.find("effect.x"), std::string::npos) << read.error().message;
    }
    EXPECT_FALSE(audio::cue_map::parse("[]"));
    EXPECT_FALSE(audio::cue_map::parse("{}"));
    EXPECT_FALSE(audio::cue_map::parse(R"({"cues": {}, "numbers": {"1": "effect.x"}})"));
    EXPECT_FALSE(audio::cue_map::parse(R"({"cues": {}, "numbers": {"one": "effect.x"}})"));
}

TEST(cue_player, plays_names_and_numbers_on_the_driver) {
    const auto map = audio::cue_map::parse(two);
    ASSERT_TRUE(map);
    noted driver;
    audio::cue_player player(*map, driver);
    std::vector<std::string> unknown;
    player.on_unknown([&](std::string_view name) { unknown.emplace_back(name); });
    player.play("effect.a");
    player.play_number(3);
    player.play_number(200); // (no cue means it: the driver is given the number)
    player.play("effect.c");
    player.play("effect.c");
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{3, 2}, {3, 2}, {200, 0}}));
    EXPECT_EQ(unknown, std::vector<std::string>{"effect.c"});
    player.stop();
    EXPECT_EQ(driver.stops, 1);
    driver.done = false;
    EXPECT_FALSE(player.closing_tune_done());
}

class shipped_cues : public ::testing::TestWithParam<const char*> {};

TEST_P(shipped_cues, name_every_effect_of_the_sound_driver) {
    const std::string game = GetParam();
    const auto data = shipped_game_data("starspeed." + game);
    ASSERT_TRUE(data) << data.error().message;
    const auto adlib = sound_data::parse(sound_data::embedded(game));
    const auto mt32 = sound_data::parse_mt32(sound_data::embedded(game + "_mt32"));
    ASSERT_TRUE(adlib);
    ASSERT_TRUE(mt32);
    const int count = static_cast<int>(adlib->scripts.effects.size());
    ASSERT_EQ(mt32->scripts.effects.size(), adlib->scripts.effects.size());
    for (int n = 0; n < count; ++n) {
        const auto* c = data->cues.by_number(n);
        ASSERT_TRUE(c) << "effect " << n;
        EXPECT_EQ(c->effect, n) << c->name;
    }
    EXPECT_FALSE(data->cues.by_number(count));
    // A name's class is what the effect is to the player's settings.
    for (const auto& name : data->cues.names()) {
        const auto* c = data->cues.find(name);
        ASSERT_LT(c->effect, count) << name;
        const auto kind = audio::kind_of_cue(adlib->scripts, adlib->layout, c->effect);
        EXPECT_EQ(static_cast<int>(c->kind), static_cast<int>(kind)) << name;
    }
}

TEST_P(shipped_cues, have_every_name_the_program_asks_for) {
    const std::string game = GetParam();
    const auto data = shipped_game_data("starspeed." + game);
    ASSERT_TRUE(data);
    std::vector<cues::name> wanted{cues::stop,
                                   cues::silence,
                                   cues::title,
                                   cues::menu_departure,
                                   cues::confirm,
                                   cues::refused,
                                   cues::launch,
                                   cues::hit,
                                   cues::system_damaged,
                                   cues::ship_engines_start,
                                   cues::craft_engines_start,
                                   cues::engines_quiet,
                                   cues::ship_hum,
                                   cues::craft_hum,
                                   cues::drive_slowing,
                                   cues::pass_by,
                                   cues::passage_gone_by,
                                   cues::gun_ready,
                                   cues::pod_rush,
                                   cues::engine_room,
                                   cues::mine,
                                   cues::bay_arrival,
                                   cues::bay_turn,
                                   cues::bay_doors,
                                   cues::bay_doors_open,
                                   cues::ending_start,
                                   cues::ending_page};
    wanted.insert(wanted.end(), cues::ending_scene.begin(), cues::ending_scene.end());
    wanted.insert(wanted.end(), cues::ending_outcome.begin(), cues::ending_outcome.end());
    for (const auto name : wanted)
        EXPECT_TRUE(data->cues.find(name)) << name;
    for (const auto& s : data->species_list)
        EXPECT_TRUE(data->cues.find(std::string(cues::talk_prefix) + s.name)) << s.name;
    EXPECT_EQ(data->cues.find(cues::opening_next) != nullptr, game == "hyperspeed");
}

INSTANTIATE_TEST_SUITE_P(games, shipped_cues, ::testing::Values("lightspeed", "hyperspeed"),
                         [](const auto& info) { return std::string(info.param); });

} // namespace
