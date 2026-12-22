#include "dos16/audio/mt32_driver.h"
#include "dos16/audio/mt32_sequencer.h"

#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace starspeed::audio;

namespace {

struct recording_synth : midi_sink {
    std::vector<int> bytes;
    std::chrono::nanoseconds time{};
    void write(std::uint8_t byte) override { bytes.push_back(byte); }
    void advance(std::chrono::nanoseconds t) override { time += t; }
    std::vector<int> take() { return std::exchange(bytes, {}); }
};

constexpr int paragraph = 4;
constexpr int header = 32;
constexpr int data = header + paragraph * 16;
constexpr int tune = 0x300; // where the test's sequence is in the image

mt32_layout layout() {
    mt32_layout l;
    l.data_paragraph = paragraph;
    l.random_seed = 0x180;
    l.sysex_header = 0x100;
    l.sysex_messages = 0x110;
    l.silence = 0x200;
    l.first_tune = 1;
    l.channels = {1, 2};
    return l;
}

/// A driver file with just enough in it: a program header, then an image with a message header, two
/// messages and a tune of a program change and two notes that repeats.
std::vector<std::uint8_t> driver_file() {
    std::vector<std::uint8_t> f(data + 0x400, 0);
    f[0] = 'M';
    f[1] = 'Z';
    f[8] = header / 16;
    f[header + 0x2A] = paragraph;
    auto put = [&](int at, std::initializer_list<int> bytes) {
        for (const int b : bytes)
            f[static_cast<std::size_t>(data + at++)] = static_cast<std::uint8_t>(b);
    };
    put(0x100, {0xF0, 0x41, 0x10, 0x16, 0x12, 0xFF});
    put(0x110, {0x20, 0x00, 0x01, 0xFF, 0x10, 0x00, 0x16, 0x64, 0xFF, 0xFF});
    put(0x200, {0, 1, 0xFD});
    // program 5, velocity 90, a note of three ticks, a rest of two, and round again
    put(tune, {0xFC, 5, 0xF9, 90, 60, 3, 0, 2, 0xFD});
    return f;
}

sound_scripts scripts() {
    sound_scripts s;
    s.effects.resize(2);
    script_op reset;
    reset.what = script_op::kind::reset;
    script_op begin;
    begin.what = script_op::kind::start;
    begin.seq = tune;
    s.effects[0] = {reset};
    s.effects[1] = {begin};
    return s;
}

/// A system-exclusive message with its checksum.
std::vector<int> message(std::vector<int> body) {
    int sum = 0;
    for (const int b : body)
        sum += b;
    std::vector<int> out = {0xF0, 0x41, 0x10, 0x16, 0x12};
    out.insert(out.end(), body.begin(), body.end());
    out.push_back(-sum & 0x7F);
    out.push_back(0xF7);
    return out;
}

/// Silencing: controllers on channels 10 down to 2, then the first message.
std::vector<int> silencing() {
    std::vector<int> out;
    for (int ch = 9; ch > 0; --ch)
        for (const int b : {0xB0 | ch, 0x7B, 0, 0x79, 0, 7, 100, 10, 64})
            out.push_back(b);
    const auto first = message({0x20, 0x00, 0x01});
    out.insert(out.end(), first.begin(), first.end());
    return out;
}

} // namespace

TEST(mt32_sequencer, uploads_the_messages_once) {
    recording_synth synth;
    std::string error;
    auto s = mt32_sequencer::create(driver_file(), layout(), scripts(), synth, error);
    ASSERT_TRUE(s) << error;
    s->init();
    auto expected = silencing();
    for (const auto& m : {message({0x20, 0x00, 0x01}), message({0x10, 0x00, 0x16, 0x64})})
        expected.insert(expected.end(), m.begin(), m.end());
    EXPECT_EQ(synth.take(), expected);
    s->init();
    EXPECT_TRUE(synth.take().empty());
    s->stop();
    EXPECT_EQ(synth.take(), silencing());
}

TEST(mt32_sequencer, plays_a_sequence_with_running_status) {
    recording_synth synth;
    std::string error;
    auto s = mt32_sequencer::create(driver_file(), layout(), scripts(), synth, error);
    ASSERT_TRUE(s) << error;
    s->init();
    synth.take();
    s->play(1);
    EXPECT_TRUE(synth.take().empty());
    s->tick();
    EXPECT_EQ(synth.take(), (std::vector<int>{0xC1, 5, 0x91, 60, 90}));
    s->tick();
    s->tick();
    EXPECT_TRUE(synth.take().empty()); // the note sounds for its three ticks...
    s->tick();
    // ...and the rest releases it, the status again left out. (The channel's other three places for
    // held notes start as zeros, so the first release lets note 0 go as well, as the original does.)
    EXPECT_EQ(synth.take(), (std::vector<int>{60, 0, 0, 0, 0, 0, 0, 0}));
    s->tick();
    s->tick();
    EXPECT_EQ(synth.take(), (std::vector<int>{0xC1, 5, 0x91, 60, 90}));
    EXPECT_EQ(s->ticks(), 6);
    s->play(7); // no such effect
    EXPECT_TRUE(synth.take().empty());
}

TEST(mt32_driver, skips_a_frame_in_seven_and_keeps_time) {
    recording_synth synth;
    std::string error;
    auto d = mt32_driver::create(driver_file(), layout(), scripts(), synth, std::chrono::milliseconds(14), error);
    ASSERT_TRUE(d) << error;
    for (int i = 0; i < 70; ++i)
        d->tick();
    EXPECT_EQ(d->driver_ticks(), 60);
    EXPECT_EQ(synth.time, std::chrono::milliseconds(14 * 70));
    EXPECT_TRUE(d->closing_tune_done());
}

TEST(mt32_sequencer, refuses_another_file) {
    recording_synth synth;
    std::string error;
    auto l = layout();
    l.data_paragraph = 5;
    EXPECT_FALSE(mt32_sequencer::create(driver_file(), l, scripts(), synth, error));
    EXPECT_FALSE(error.empty());
}
