// Reading the music files of a pack.
#include "formats/modern/midi_read.h"

#include <gtest/gtest.h>

using namespace starspeed;

TEST(midi_read, reads_back_what_the_games_own_writer_makes) {
    std::vector<formats::midi_track> tracks(2);
    tracks[0].tempo(0, 500000);
    tracks[0].text(0, 0x03, "melody");
    tracks[0].channel(0, 0x90, 1, 60, 100);
    tracks[0].channel(480, 0x80, 1, 60, 0);
    tracks[0].channel(480, 0xC0, 2, 5);
    tracks[1].bend_range(10, 3, 12);
    tracks[1].bend(20, 3, -100);
    const auto file = formats::encode_midi(480, tracks, 2000);
    const auto read = formats::decode_midi(file);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->division, 480);
    ASSERT_EQ(read->tracks.size(), 2u);
    for (std::size_t t = 0; t < 2; ++t) {
        ASSERT_EQ(read->tracks[t].events.size(), tracks[t].events.size()) << t;
        for (std::size_t i = 0; i < tracks[t].events.size(); ++i) {
            EXPECT_EQ(read->tracks[t].events[i].time, tracks[t].events[i].time) << t << " " << i;
            EXPECT_EQ(read->tracks[t].events[i].data, tracks[t].events[i].data) << t << " " << i;
        }
        EXPECT_EQ(read->ends[t], 2000u);
    }
}

TEST(midi_read, follows_running_status) {
    // Two note-ons the second of which leaves out its status.
    const core::byte_vector file{'M', 'T', 'h', 'd', 0,    0,    0, 6, 0,    0,    0,    1,  0,
                                 96,  'M', 'T', 'r', 'k',  0,    0, 0, 14,   0,    0x90, 60, 100,
                                 10,  62,  100, 0,   0xFF, 0x2F, 0, 0, 0xFF, 0x2F, 0};
    auto fixed = file;
    fixed[21] = 12; // (the track's length: its bytes, up to the second end-of-track mark, which is
                    // not read)
    const auto read = formats::decode_midi(fixed);
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->tracks.size(), 1u);
    ASSERT_EQ(read->tracks[0].events.size(), 2u);
    EXPECT_EQ(read->tracks[0].events[1].time, 10u);
    EXPECT_EQ(read->tracks[0].events[1].data, (core::byte_vector{0x90, 62, 100}));
}

TEST(midi_read, refuses_what_is_cut_short_or_of_a_kind_it_does_not_read) {
    EXPECT_FALSE(formats::decode_midi(core::byte_vector{}));
    EXPECT_FALSE(formats::decode_midi(core::byte_vector{'h', 'i'}));
    std::vector<formats::midi_track> tracks(1);
    tracks[0].channel(0, 0x90, 0, 60, 100);
    auto file = formats::encode_midi(96, tracks);
    auto cut = file;
    cut.resize(cut.size() - 4);
    EXPECT_FALSE(formats::decode_midi(cut));
    auto format_two = file;
    format_two[9] = 2;
    EXPECT_FALSE(formats::decode_midi(format_two));
    auto frames = file;
    frames[12] = 0xE7; // (a time in frames to the second)
    EXPECT_FALSE(formats::decode_midi(frames));
}

TEST(midi_read, a_meta_event_ends_running_status_and_a_time_that_does_not_fit_is_refused) {
    // A note-on, a text event, then data bytes with no status: refused, as running status ended.
    const core::byte_vector after_meta{'M', 'T', 'h', 'd',  0,    0,   0, 6,  0,   0,  0,   1,
                                       0,   96,  'M', 'T',  'r',  'k', 0, 0,  0,   13, 0,   0x90,
                                       60,  100, 0,   0xFF, 0x01, 0,   0, 62, 100, 0,  0xFF};
    EXPECT_FALSE(formats::decode_midi(after_meta));
    // Two delays of 0x0FFFFFFF (the most a quantity holds) four times over do fit; a sum past 32
    // bits does not.
    core::byte_vector long_track{'M', 'T', 'h', 'd', 0,   0,   0,   6, 0, 0, 0,
                                 1,   0,   96,  'M', 'T', 'r', 'k', 0, 0, 0, 0};
    for (int i = 0; i < 17; ++i)
        long_track.insert(long_track.end(), {0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0x01, 0x00});
    long_track[21] = static_cast<std::uint8_t>(long_track.size() - 22);
    EXPECT_FALSE(formats::decode_midi(long_track));
    // Format 0 holds one track.
    core::byte_vector two_tracks{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 2, 0, 96};
    EXPECT_FALSE(formats::decode_midi(two_tracks));
}
