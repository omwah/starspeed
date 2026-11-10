#include <gtest/gtest.h>

#include <cmath>

#include "audio/opl_synth.h"

using namespace starspeed::audio;
using namespace std::chrono_literals;

namespace {

/// Programs channel 0 as a plain sine-ish tone at roughly `hz` and keys it on.
void play_tone(opl_synth& s, double hz) {
    s.write(0x01, 0x20);                  // enable waveform select
    s.write(0x20, 0x01);                  // modulator: multiplier 1
    s.write(0x40, 0x3F);                  // modulator silent (volume off): pure carrier
    s.write(0x60, 0xF0), s.write(0x80, 0x00);
    s.write(0x23, 0x01);                  // carrier: multiplier 1
    s.write(0x43, 0x00);                  // carrier at full volume
    s.write(0x63, 0xF0), s.write(0x83, 0x00);
    s.write(0xC0, 0x01);                  // additive connection
    const int block = 4;
    const int fnum = static_cast<int>(hz * (1 << (20 - block)) / s.native_rate() + 0.5);
    s.write(0xA0, static_cast<std::uint8_t>(fnum & 0xFF));
    s.write(0xB0, static_cast<std::uint8_t>(0x20 | (block << 2) | (fnum >> 8)));  // key on
}

int zero_crossings(const std::vector<std::int16_t>& v) {
    int n = 0;
    for (std::size_t i = 1; i < v.size(); ++i) n += (v[i - 1] < 0) != (v[i] < 0);
    return n;
}

}  // namespace

TEST(opl_synth, runs_at_the_chips_native_rate) {
    opl_synth s;
    EXPECT_NEAR(static_cast<double>(s.native_rate()), 49716.0, 1.0);
}

TEST(opl_synth, is_silent_until_programmed) {
    opl_synth s;
    std::vector<std::int16_t> out(2000);
    s.generate(out);
    for (auto v : out) EXPECT_EQ(v, 0);
}

TEST(opl_synth, plays_a_tone_at_the_requested_pitch) {
    opl_synth s;
    play_tone(s, 440.0);
    std::vector<std::int16_t> out(s.native_rate());  // one second
    s.generate(out);
    int peak = 0;
    for (auto v : out) peak = std::max(peak, std::abs(static_cast<int>(v)));
    EXPECT_GT(peak, 1000);
    // 440 Hz crosses zero twice per cycle.
    EXPECT_NEAR(zero_crossings(out), 880, 6);
}

TEST(opl_synth, key_off_ends_the_note) {
    opl_synth s;
    play_tone(s, 440.0);
    std::vector<std::int16_t> out(s.native_rate() / 4);
    s.generate(out);
    s.write(0xB0, 0x00);                     // key off
    s.write(0x83, 0xFF);                     // fast release
    s.generate(out);                          // release time
    s.generate(out);
    int peak = 0;
    for (auto v : out) peak = std::max(peak, std::abs(static_cast<int>(v)));
    EXPECT_LT(peak, 200);
}

TEST(opl_synth, identical_writes_give_identical_output) {
    opl_synth a, b;
    play_tone(a, 523.0);
    play_tone(b, 523.0);
    std::vector<std::int16_t> x(5000), y(5000);
    a.generate(x);
    b.generate(y);
    EXPECT_EQ(x, y);
}

TEST(opl_synth, reset_silences_and_clears_the_buffer) {
    opl_synth s;
    play_tone(s, 440.0);
    s.advance(100ms);
    EXPECT_GT(s.buffered(), 0u);
    s.reset();
    EXPECT_EQ(s.buffered(), 0u);
    std::vector<std::int16_t> out(1000);
    s.generate(out);
    for (auto v : out) EXPECT_EQ(v, 0);
}

TEST(opl_synth, advance_tracks_time_exactly) {
    opl_synth s;
    // One second in awkward slices: the native sample count must match the rate, with no drift.
    for (int i = 0; i < 1000; ++i) s.advance(1ms, 2000ms);
    const double expected = 49716.0;
    EXPECT_NEAR(static_cast<double>(s.buffered()), expected, 2.0);
}

TEST(opl_synth, buffer_is_capped_so_latency_cannot_build_up) {
    opl_synth s;
    s.advance(10s, 100ms);
    EXPECT_LE(s.buffered(), s.native_rate() / 10 + 1);
}

TEST(opl_synth, render_resamples_to_the_device_rate) {
    opl_synth s;
    play_tone(s, 440.0);
    s.advance(1s, 2000ms);
    std::vector<std::int16_t> out(2 * 44100);  // one second of stereo at 44.1 kHz
    s.render(out, 44100);
    std::vector<std::int16_t> left;
    for (std::size_t i = 0; i < out.size(); i += 2) {
        EXPECT_EQ(out[i], out[i + 1]);
        left.push_back(out[i]);
    }
    EXPECT_NEAR(zero_crossings(left), 880, 8);   // the pitch survives resampling
    EXPECT_LT(s.buffered(), 600u);               // nearly everything was consumed
}

TEST(opl_synth, render_is_silent_when_the_buffer_runs_dry) {
    opl_synth s;
    std::vector<std::int16_t> out(100, 77);
    s.render(out, 44100);
    for (auto v : out) EXPECT_EQ(v, 0);
}

TEST(sound_driver, the_default_driver_is_silent_and_harmless) {
    silent_driver d;
    d.play(5, 0);
    d.tick();
    d.stop();
    SUCCEED();
}
