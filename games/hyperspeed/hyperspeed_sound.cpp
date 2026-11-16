#include "games/hyperspeed/hyperspeed_sound.h"

#include "games/common/audio/script_ops.h"

namespace starspeed::games::hyperspeed {

using namespace sound_ops;

namespace {
constexpr int silence_at = 0x0DE4;  // the one-rest sequence
constexpr int tune_shift = 0x252;   // how far on the shared callbacks' tunes lie
} // namespace

audio::sequencer_layout sound_layout() {
    // The variables lie 0x22CC further on than in Lightspeed's driver (the music is longer).
    constexpr int lo = 0x22CC;
    audio::sequencer_layout l;
    l.data_paragraph = 0x215;
    l.instruments = 0x50;
    l.channel_operators = 0x2AF8 + lo;
    l.operator_registers = 0x2B0A + lo;
    l.note_frequencies = 0x2ADC + lo;
    l.level_registers = 0x2AD1 + lo;
    l.rhythm_flags = 0x2AF4 + lo;
    l.random_seed = 0x2ABE + lo;
    l.vibrato_seed = 0x2ADA + lo;
    l.sweep_frequency = 0x2AC0 + lo;
    l.silence = silence_at;
    l.effects = 75;
    return l;
}

audio::sound_scripts sound_scripts() {
    audio::sound_scripts t;
    auto& e = t.effects;
    e.resize(75);
    e[0] = {op(K::reset)};
    e[1] = {op(K::silence_all)};
    e[2] = {tune(0xD8), start(0, 0x0DEE, 0x0DFC), start(1, 0x100C, 0x1086), start(2, 0x10A2, 0x127A),
            start(3, 0x12A0, 0x1334), start(4, 0x134E, 0x13CE), start(5, 0x14A4, 0)};
    e[3] = {start(1, 0x19A0)};
    e[4] = {start(2, 0x19AE)};
    e[5] = {start(1, 0x19BC)};
    e[6] = {start(1, 0x19C4)};
    e[7] = {laser(0x2E)};
    e[8] = {start(3, 0x19E4)};
    e[9] = {start(3, 0x19EC)};
    e[10] = {start(5, 0x19F6)};
    e[11] = {start(4, 0x19DC)};
    e[12] = {start(4, 0x19D4)};
    e[13] = {start(2, 0x19CC)};
    e[14] = {laser(0x2F)};
    e[15] = {start(0, 0x1AD4)};
    e[16] = {op(K::laser_if_idle, 0x2E), op(K::sweep, 0xE)};
    e[17] = {};
    e[18] = {op(K::sweep, 0xFFF6)};
    e[19] = {start(0, 0x1A0C)};
    e[20] = {};
    e[21] = {start(1, 0x1A3E)};
    e[22] = {start(1, 0x1A5E), start(2, 0x1A6E), start(3, 0x1A86)};
    e[23] = {start(3, 0x1A46)};
    e[24] = {start(4, 0x1A94)};
    e[25] = {start(0, 0x1A32)};
    e[26] = {start(5, 0x1A22)};
    e[27] = {start(5, 0x1A2A)};
    e[28] = {op(K::end_sweep)};
    e[29] = {op(K::variant)};
    e[30] = {tune(1), start(0, 0x1ADC, 0x1AE2), start(1, 0x1B24, 0x1B28), start(2, 0x1B8A, 0x1B8E),
             start(3, 0x1BB2, 0x1BB6)};
    e[31] = {tune(0x50), start(0, 0x1CC4, 0x1CCA), start(1, 0x1CDC, 0x1CE4), start(2, 0x1CF6, 0x1CFE),
             start(3, 0x1D10, 0x1D16), start(4, 0x1D1A, 0x1D20)};
    e[32] = {tune(1), start(0, 0x1F32), start(1, 0x1F7E), start(3, 0x1FAE), start(4, 0x1FBE),
             start(2, 0x1F8E, 0x1F92)};
    e[33] = {tune(1), start(1, 0x1EE8), start(2, 0x1EFE), start(3, 0x1F0E), start(4, 0x1F20),
             start(0, 0x1ED2, 0x1ED6)};
    e[34] = {tune(1), start(0, 0x1DA6), start(1, 0x1DD2), start(3, 0x1E64), start(2, 0x1E10, 0x1E14)};
    e[35] = {tune(1), start(0, 0x256E, 0x258C), start(1, 0x2574, 0x258C), start(2, 0x257C, 0x258C),
             start(3, 0x2584, 0x258C)};
    e[36] = {tune(0x50), start(0, 0x1FCE), start(1, 0x1FEC), start(2, 0x200A), start(3, 0x2044)};
    e[37] = {tune(0x7E), start(2, 0x20FA), start(0, 0x207E, 0x2086), start(1, 0x20BC, 0x20C4)};
    e[38] = {tune(5), start(0, 0x1D26), start(1, 0x1D3C), start(2, 0x1D5C), start(3, 0x1D72),
             start(4, 0x1D8C, 0x1D90)};
    e[39] = {tune(1), start(0, 0x2120), start(1, 0x216C), start(2, 0x219E), start(3, 0x21CC)};
    e[40] = {tune(1), start(1, 0x1BFE), start(2, 0x1C44), start(0, 0x1BEC, 0x1BF0),
             start(3, 0x1C8A, 0x1C8E)};
    e[41] = {tune(1), start(0, 0x29F8), start(1, 0x2A68), start(2, 0x2AD2)};
    e[42] = {tune(1), start(0, 0x22DE), start(1, 0x2346), start(2, 0x239E), start(3, 0x23EE)};
    e[43] = {tune(0x3C), stop_if_playing(0, 0x2816, true), start(0, 0x2816), start(1, 0x2824),
             start(2, 0x2832)};
    e[44] = {start(0, 0x2422, 0x242C), start(1, 0x248C, 0x2496), start(2, 0x24F6, 0x24FE),
             start(3, 0x2566)};
    e[45] = {tune(1), start(0, 0x26AC, 0x26B0), start(1, 0x26FE, 0x2704), start(2, 0x26AC, 0x26B0),
             start(3, 0x2806, 0x280C)};
    e[46] = {tune(1), start(0, 0x220E), start(1, 0x222A), start(2, 0x2248), start(3, 0x22AE)};
    e[47] = {tune(0x5A), start(0, 0x2B00, 0x2B04), start(1, 0x2B5E), start(2, 0x2B74),
             start(3, 0x2B8A, 0x2B8E), start(4, 0x2BAE, 0x2BB2), volume(3, 0x1E), volume(4, 0x1E)};
    e[48] = {tune(1), start(0, 0x4500), start(1, 0x45B8), start(2, 0x4670), start(3, 0x47F2),
             start(4, 0x4972), start(5, 0x4AF4)};
    e[49] = {tune(1), start(0, 0x2D8E, 0x2D92), start(1, 0x2E22, 0x2E26), start(2, 0x2ECC),
             start(3, 0x2F74), start(4, 0x301C), volume(0, 0x28), volume(1, 0x28)};
    e[50] = {tune(0x60), stop_if_playing(0, 0x43C8, true), start(0, 0x43C8), start(1, 0x441C),
             start(2, 0x4446)};
    e[51] = {tune(1), start(0, 0x2BD2), start(1, 0x2C2E), start(2, 0x2C7E, 0x2C82),
             start(3, 0x2D14, 0x2D18)};
    e[52] = {tune(1), start(0, 0x355E), start(1, 0x35F6), start(2, 0x3656)};
    e[53] = {tune(1), start(0, 0x3684), start(1, 0x3712), start(2, 0x375A), start(3, 0x37D0),
             start(4, 0x382A), start(5, 0x386A)};
    e[54] = {tune(1), start(0, 0x4372, 0x4378), start(1, 0x438A, 0x4394), start(2, 0x43A4, 0x43AC),
             start(3, 0x43B6, 0x43BE)};
    e[55] = {tune(1), start(0, 0x31EA), start(1, 0x3392)};
    e[56] = {tune(1), start(0, 0x30B4), start(1, 0x310C), start(2, 0x3152), start(3, 0x31AA),
             start(4, 0x31DC)};
    e[57] = {tune(1), start(0, 0x38B8), start(1, 0x3930), start(2, 0x39AC), start(3, 0x39D6),
             start(4, 0x3902), start(5, 0x3978)};
    e[58] = {tune(1), start(0, 0x39F8), start(1, 0x3C60), start(2, 0x3EB4), start(3, 0x42E0),
             start(4, 0x4334), start(5, 0x4018), start(6, 0x417C)};
    e[59] = {tune(0xF0), start(0, 0x14C0), detune(0, 0x02), start(2, 0x14C0), detune(2, 0xFE)};
    e[60] = {schedule(58)};
    e[61] = {schedule(59)};
    e[62] = {schedule(60)};
    e[63] = {schedule(61)};
    e[64] = {op(K::closing), schedule(65)};
    e[65] = {op(K::closing), schedule(64)};
    e[66] = {op(K::closing), schedule(63)};
    e[67] = {schedule(62)};
    e[68] = {laser(0x3B)};
    e[69] = {laser(0x3A)};
    e[70] = {start(4, 0x1AAE)};
    e[71] = {start(4, 0x1AB6)};
    e[72] = {start(4, 0x1ABE)};
    e[73] = {start(4, 0x1AD2)};
    e[74] = {schedule(66)};

    auto& c = t.callbacks;
    c.resize(67);
    shared_callbacks(c, tune_shift, silence_at);
    c[34] = {start_if_idle(0, 0x2B00, 0x2B04), volume(3, 0x1E), volume(4, 0x1E)};
    c[35] = {if_variant(1, {start_if_idle(0, 0x2B00, 0x2B04), volume(3, 0), volume(4, 0)},
                        {jump(0, silence_at), volume(3, 0x1E), volume(4, 0x1E)})};
    c[38] = {volume(0, 0x28), volume(1, 0x28)};
    c[39] = {volume(0, 0), volume(1, 0)};
    // (the sequence the voice must not already be playing, and the three that start)
    const script tune_50 = {stop_if_playing(0, 0x43C8, true), start_ax(0, 0x43C8), start_ax(1, 0x441C),
                            start_ax(2, 0x4446)};
    c[40] = tune_50;
    c[41] = {stop_if_playing(0, 0x4464, true), start_ax(0, 0x4464), start_ax(1, 0x44B8),
             start_ax(2, 0x44E2)};
    c[42] = {volume(2, 0x34), volume(3, 0)};
    c[43] = {volume(2, 0), volume(3, 0x34)};
    for (const int n : {0x16, 0x19}) {
        script s;
        for (const int at : {0x4397, 0x4399, 0x439E, 0x43A0, 0x43BE})
            s.push_back(patch(at, n));
        c[n == 0x16 ? 48 : 49] = s;
    }
    c[58] = {start_ax(0, 0x14CC), start_ax(1, 0x14DC), start_ax(3, 0x14DC), detune(3, 0x01)};
    c[59] = {start_ax(1, 0x14EC), start_ax(3, 0x14EC), detune(3, 0xFF)};
    c[60] = {start_ax(1, 0x1508), start_ax(3, 0x1508), detune(3, 0xFF)};
    c[61] = {start_ax(1, 0x152A), start_ax(3, 0x152A), detune(3, 0x01)};
    c[62] = {start_ax(0, 0x14CC), start(1, 0x153C, 0x1542), start(2, 0x156A, 0x1572),
             start(3, 0x158C, 0x1592)};
    c[63] = {start_ax(0, 0x15AA), start_ax(1, 0x16B8), start_ax(2, 0x1780), start_ax(3, 0x1828)};
    c[64] = {start_ax(0, 0x18A8), start_ax(1, 0x1906), start_ax(2, 0x1934), start_ax(3, 0x1962)};
    c[65] = {start_ax(0, silence_at), start_ax(1, 0x1974), start_ax(2, 0x1934), start_ax(3, 0x1962)};
    c[66] = {start(0, 0x0EC2), start(1, 0x109C, 0x0EC2), start(2, 0x129A, 0x0EC2),
             start(3, 0x1348, 0x0EC2), start(4, 0x1452), start(5, silence_at)};
    return t;
}

std::unique_ptr<audio::adlib_driver> make_sound_driver(const vfs::vfs& files, audio::opl_synth& synth,
                                                       std::chrono::nanoseconds tick_period,
                                                       std::string& error) {
    auto file = files.read("asound.lt");
    if (!file) {
        error = "no sound driver in the game's files (asound.lt)";
        return nullptr;
    }
    return audio::adlib_driver::create(*file, sound_layout(), sound_scripts(), synth, tick_period,
                                       error);
}

} // namespace starspeed::games::hyperspeed
