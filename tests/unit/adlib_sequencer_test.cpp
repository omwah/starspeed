#include "dos16/audio/adlib_sequencer.h"

#include <gtest/gtest.h>
#include <map>
#include <vector>

using namespace starspeed::audio;

namespace {

struct recording_chip : opl_port {
    std::vector<std::pair<int, int>> writes;
    void write(std::uint8_t reg, std::uint8_t value) override { writes.emplace_back(reg, value); }
    int last(int reg) const {
        for (auto it = writes.rbegin(); it != writes.rend(); ++it)
            if (it->first == reg)
                return it->second;
        return -1;
    }
};

constexpr int paragraph = 4;
constexpr int header = 32;
constexpr int data = header + paragraph * 16;
constexpr int tune = 0x300; // where the test's sequence is in the image

sequencer_layout layout() {
    sequencer_layout l;
    l.data_paragraph = paragraph;
    l.instruments = 0x50;
    l.channel_operators = 0x100;
    l.operator_registers = 0x120;
    l.note_frequencies = 0x140;
    l.level_registers = 0x160;
    l.rhythm_flags = 0x170;
    l.random_seed = 0x180;
    l.vibrato_seed = 0x182;
    l.sweep_frequency = 0x184;
    l.silence = 0x200;
    l.effects = 3;
    return l;
}

/// A driver file with just enough in it: a program header, then an image with one tune of a single
/// note of three ticks that repeats, and a one-rest sequence.
std::vector<std::uint8_t> driver_file() {
    std::vector<std::uint8_t> f(data + 0x400, 0);
    f[0] = 'M';
    f[1] = 'Z';
    f[8] = header / 16;
    f[header + 0x2A] = paragraph;
    auto image = [&](int at) -> std::uint8_t& { return f[static_cast<std::size_t>(data + at)]; };
    for (int i = 0; i < 12; ++i) { // note frequencies
        image(0x140 + i * 2) = static_cast<std::uint8_t>(0x10 + i);
        image(0x141 + i * 2) = 1;
    }
    for (int ch = 0; ch < 9; ++ch) {
        image(0x100 + ch * 2) = static_cast<std::uint8_t>(ch);
        image(0x101 + ch * 2) = static_cast<std::uint8_t>(ch + 3);
        image(0x160 + ch) = static_cast<std::uint8_t>(0x43 + ch);
    }
    for (int op = 0; op < 24; ++op)
        image(0x120 + op) = static_cast<std::uint8_t>(op);
    image(0x200) = 1; // silence: a rest of one tick...
    image(0x201) = 1;
    image(0x202) = 0xFD;
    image(tune) = 30; // ...and the tune: a note of three ticks, and round again
    image(tune + 1) = 3;
    image(tune + 2) = 0xFD;
    return f;
}

sound_scripts scripts() {
    sound_scripts s;
    s.effects.resize(3);
    script_op reset;
    reset.what = script_op::kind::reset;
    script_op begin;
    begin.what = script_op::kind::start;
    begin.seq = tune;
    s.effects[0] = {reset};
    s.effects[1] = {begin};
    return s;
}

} // namespace

TEST(adlib_sequencer, only_the_driver_the_layout_describes_is_accepted) {
    recording_chip chip;
    std::string error;
    auto file = driver_file();
    EXPECT_NE(adlib_sequencer::create(file, layout(), scripts(), chip, error), nullptr);

    auto other = layout();
    other.data_paragraph = paragraph + 1;
    EXPECT_EQ(adlib_sequencer::create(file, other, scripts(), chip, error), nullptr);
    EXPECT_FALSE(error.empty());

    file[0] = 'X';
    error.clear();
    EXPECT_EQ(adlib_sequencer::create(file, layout(), scripts(), chip, error), nullptr);
    EXPECT_FALSE(error.empty());

    error.clear();
    EXPECT_EQ(adlib_sequencer::create(std::vector<std::uint8_t>(8), layout(), scripts(), chip, error),
              nullptr);
    EXPECT_FALSE(error.empty());
}

TEST(adlib_sequencer, init_clears_the_whole_chip_and_enables_waveforms) {
    recording_chip chip;
    std::string error;
    auto seq = adlib_sequencer::create(driver_file(), layout(), scripts(), chip, error);
    ASSERT_NE(seq, nullptr) << error;
    seq->init();
    ASSERT_GT(chip.writes.size(), 255u);
    EXPECT_EQ(chip.writes.front(), std::make_pair(4, 0x60)); // the timers, to detect the chip
    EXPECT_EQ(chip.writes.back(), std::make_pair(1, 0x20));  // waveform select on
}

TEST(adlib_sequencer, an_effect_that_does_not_exist_is_refused) {
    recording_chip chip;
    std::string error;
    auto seq = adlib_sequencer::create(driver_file(), layout(), scripts(), chip, error);
    ASSERT_NE(seq, nullptr) << error;
    EXPECT_EQ(seq->play(1), 0);
    EXPECT_EQ(seq->play(3), 3);
    EXPECT_EQ(seq->play(99), 99);
}

TEST(adlib_sequencer, a_voice_plays_its_note_for_its_ticks_and_goes_round_again) {
    recording_chip chip;
    std::string error;
    auto seq = adlib_sequencer::create(driver_file(), layout(), scripts(), chip, error);
    ASSERT_NE(seq, nullptr) << error;
    seq->init();
    seq->play(1);
    chip.writes.clear();

    seq->tick(); // the voice reads its first note
    EXPECT_NE(chip.last(0xB0) & 0x20, 0) << "the note is keyed on";
    EXPECT_EQ(chip.last(0xA0), 0x10 + 6); // note 30: the sixth semitone of its octave
    const int pitch_writes = static_cast<int>(chip.writes.size());

    seq->tick();
    seq->tick();
    EXPECT_EQ(static_cast<int>(chip.writes.size()), pitch_writes) << "it holds the note";
    seq->tick(); // the three ticks are over: the tune goes round and the note is struck again
    EXPECT_GT(static_cast<int>(chip.writes.size()), pitch_writes);
    EXPECT_EQ(seq->ticks(), 4);
}

TEST(adlib_sequencer, stop_silences_every_voice) {
    recording_chip chip;
    std::string error;
    auto seq = adlib_sequencer::create(driver_file(), layout(), scripts(), chip, error);
    ASSERT_NE(seq, nullptr) << error;
    seq->init();
    seq->play(1);
    seq->tick();
    chip.writes.clear();
    seq->stop();
    EXPECT_GE(chip.writes.size(), 255u);
    chip.writes.clear();
    for (int i = 0; i < 10; ++i)
        seq->tick();
    EXPECT_TRUE(chip.writes.empty()) << "nothing plays after a stop";
}
