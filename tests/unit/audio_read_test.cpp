// Reading the recordings of a pack.
#include "formats/modern/audio_read.h"
#include "formats/modern/wav.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <vector>

namespace {

using namespace starspeed;

std::vector<std::uint8_t> fixture(const std::string& name) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/audio/" + name,
                     std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Where the tone's samples are largest: a sine of 440 Hz at 22050 Hz crosses zero about every 25
// frames.
int zero_crossings(const formats::audio_clip& clip) {
    int n = 0;
    for (std::size_t i = 1; i < clip.samples.size(); ++i)
        n += (clip.samples[i - 1] < 0) != (clip.samples[i] < 0);
    return n;
}

} // namespace

TEST(audio_read, reads_the_four_kinds_of_recording_as_the_same_tone) {
    for (const char* name : {"tone.wav", "tone.ogg", "tone.flac", "tone.mp3"}) {
        const auto file = fixture(name);
        ASSERT_FALSE(file.empty()) << name;
        const auto clip = formats::decode_audio(file);
        ASSERT_TRUE(clip) << name << ": " << clip.error().message;
        EXPECT_EQ(clip->rate, 22050) << name;
        EXPECT_EQ(clip->channels, 1) << name;
        // 0.05 seconds, give or take the padding the compressed kinds add.
        EXPECT_LE(clip->frames(), 1400u) << name;
        EXPECT_GE(clip->frames(), 1000u) << name;
        // A 440 Hz tone crosses zero 880 times a second: 44 times in this one.
        EXPECT_NEAR(zero_crossings(*clip), 44, 6) << name;
        const auto peak = *std::max_element(clip->samples.begin(), clip->samples.end());
        EXPECT_GT(peak, 3000) << name;
    }
}

TEST(audio_read, reads_what_the_games_own_wav_writer_makes) {
    std::vector<std::int16_t> samples;
    for (int i = 0; i < 100; ++i)
        samples.push_back(static_cast<std::int16_t>(i * 100 - 5000));
    const auto file = formats::encode_wav(samples, 11025);
    const auto clip = formats::decode_audio(file);
    ASSERT_TRUE(clip);
    EXPECT_EQ(clip->rate, 11025);
    EXPECT_EQ(clip->samples, samples);
}

TEST(audio_read, refuses_what_is_no_recording_or_is_cut_short) {
    EXPECT_FALSE(formats::decode_audio(std::vector<std::uint8_t>{}));
    EXPECT_FALSE(formats::decode_audio(
        std::vector<std::uint8_t>{'h', 'e', 'l', 'l', 'o', 0, 0, 0, 0, 0, 0, 0}));
    for (const char* name : {"tone.wav", "tone.ogg", "tone.flac"}) {
        auto file = fixture(name);
        file.resize(40);
        EXPECT_FALSE(formats::decode_audio(file)) << name;
    }
}
