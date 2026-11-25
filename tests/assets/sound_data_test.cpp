// The sound scripts as data: what the code builds, written and read back, is the same description.
#include <gtest/gtest.h>

#include "games/common/audio/embedded_sound.h"
#include "games/common/audio/sound_data.h"
#include "games/hyperspeed/hyperspeed_sound.h"
#include "games/lightspeed/lightspeed_sound.h"

using namespace starspeed;

TEST(sound_data, the_shipped_files_read_back_as_written) {
    for (const char* game : {"lightspeed", "hyperspeed"}) {
        const auto text = std::string(games::sound_data::embedded(game));
        const auto d = games::sound_data::parse(text);
        ASSERT_TRUE(d) << game << ": " << d.error().message;
        EXPECT_EQ(games::sound_data::write(*d), text) << game;
    }
}

TEST(sound_data, the_shipped_descriptions_have_every_effect_and_callback) {
    EXPECT_EQ(games::lightspeed::sound_layout().effects, 62);
    EXPECT_EQ(games::lightspeed::sound_scripts().effects.size(), 62u);
    EXPECT_EQ(games::lightspeed::sound_scripts().callbacks.size(), 42u);
    EXPECT_EQ(games::hyperspeed::sound_layout().effects, 75);
    EXPECT_EQ(games::hyperspeed::sound_scripts().effects.size(), 75u);
}

TEST(sound_data, a_bad_file_is_refused) {
    EXPECT_FALSE(games::sound_data::parse("not json"));
    EXPECT_FALSE(games::sound_data::parse("{\"layout\": {}}"));
}
