#include "games/lightspeed/lightspeed_sound.h"

#include "games/common/audio/script_ops.h"

namespace starspeed::games::lightspeed {

using namespace sound_ops;

audio::sequencer_layout sound_layout() {
    audio::sequencer_layout l;
    l.data_paragraph = 0x1CD;
    l.instruments = 0x50;
    l.channel_operators = 0x2AF8;
    l.operator_registers = 0x2B0A;
    l.note_frequencies = 0x2ADC;
    l.level_registers = 0x2AD1;
    l.rhythm_flags = 0x2AF4;
    l.random_seed = 0x2ABE;
    l.vibrato_seed = 0x2ADA;
    l.sweep_frequency = 0x2AC0;
    l.silence = 0x0AF8;
    l.effects = 62;
    return l;
}

audio::sound_scripts sound_scripts() {
    audio::sound_scripts t;
    auto& e = t.effects;
    e.resize(62);
    e[0] = {op(K::reset)};
    e[1] = {op(K::silence_all)};
    e[2] = {start(0, 0x0B02), start(1, 0x0CC8), start(2, 0x0E18), start(3, 0x0FA0), start(4, 0x102C), start(5, 0x113A), start(6, 0x1162)};
    e[3] = {start(1, 0x1750)};
    e[4] = {start(2, 0x175E)};
    e[5] = {start(1, 0x176C)};
    e[6] = {start(1, 0x1774)};
    e[7] = {laser(0x2E)};
    e[8] = {start(3, 0x1794)};
    e[9] = {start(3, 0x179C)};
    e[10] = {start(5, 0x17A6)};
    e[11] = {start(4, 0x178C)};
    e[12] = {start(4, 0x1784)};
    e[13] = {start(2, 0x177C)};
    e[14] = {laser(0x2F)};
    e[15] = {start(0, 0x1882)};
    e[16] = {op(K::laser_if_idle, 0x2E), op(K::sweep, 0xE)};
    e[17] = {};
    e[18] = {op(K::sweep, 0xFFF6)};
    e[19] = {start(0, 0x17BA)};
    e[20] = {};
    e[21] = {start(1, 0x17EC)};
    e[22] = {start(1, 0x180C), start(2, 0x181C), start(3, 0x1834)};
    e[23] = {start(3, 0x17F4)};
    e[24] = {start(4, 0x1842)};
    e[25] = {start(0, 0x17E0)};
    e[26] = {start(5, 0x17D0)};
    e[27] = {start(5, 0x17D8)};
    e[28] = {op(K::end_sweep)};
    e[29] = {op(K::variant)};
    e[30] = {tune(1), start(0, 0x188A, 0x1890), start(1, 0x18D2, 0x18D6), start(2, 0x1938, 0x193C), start(3, 0x1960, 0x1964)};
    e[31] = {tune(0x50), start(0, 0x1A72, 0x1A78), start(1, 0x1A8A, 0x1A92), start(2, 0x1AA4, 0x1AAC), start(3, 0x1ABE, 0x1AC4), start(4, 0x1AC8, 0x1ACE)};
    e[32] = {tune(1), start(0, 0x1CE0), start(1, 0x1D2C), start(3, 0x1D5C), start(4, 0x1D6C), start(2, 0x1D3C, 0x1D40)};
    e[33] = {tune(1), start(1, 0x1C96), start(2, 0x1CAC), start(3, 0x1CBC), start(4, 0x1CCE), start(0, 0x1C80, 0x1C84)};
    e[34] = {tune(1), start(0, 0x1B54), start(1, 0x1B80), start(3, 0x1C12), start(2, 0x1BBE, 0x1BC2)};
    e[35] = {tune(1), start(0, 0x231C, 0x233A), start(1, 0x2322, 0x233A), start(2, 0x232A, 0x233A), start(3, 0x2332, 0x233A)};
    e[36] = {tune(0x50), start(0, 0x1D7C), start(1, 0x1D9A), start(2, 0x1DB8), start(3, 0x1DF2)};
    e[37] = {tune(0x7E), start(2, 0x1EA8), start(0, 0x1E2C, 0x1E34), start(1, 0x1E6A, 0x1E72)};
    e[38] = {tune(5), start(0, 0x1AD4), start(1, 0x1AEA), start(2, 0x1B0A), start(3, 0x1B20), start(4, 0x1B3A, 0x1B3E)};
    e[39] = {start(0, 0x1ECE), start(1, 0x1F1A), start(2, 0x1F4C), start(3, 0x1F7A)};
    e[40] = {tune(1), start(1, 0x19AC), start(2, 0x19F2), start(0, 0x199A, 0x199E), start(3, 0x1A38, 0x1A3C)};
    e[41] = {tune(1), start(0, 0x27A6), start(1, 0x2816), start(2, 0x2880)};
    e[42] = {tune(1), start(0, 0x208C), start(1, 0x20F4), start(2, 0x214C), start(3, 0x219C)};
    e[43] = {tune(0x3C), stop_if_playing(0, 0x25C4, true), start(0, 0x25C4), start(1, 0x25D2), start(2, 0x25E0)};
    e[44] = {start(0, 0x21D0, 0x21DA), start(1, 0x223A, 0x2244), start(2, 0x22A4, 0x22AC), start(3, 0x2314)};
    e[45] = {tune(1), start(0, 0x245A, 0x245E), start(1, 0x24AC, 0x24B2), start(2, 0x245A, 0x245E), start(3, 0x25B4, 0x25BA)};
    e[46] = {tune(1), start(0, 0x1FBC), start(1, 0x1FD8), start(2, 0x1FF6), start(3, 0x205C)};
    e[47] = {tune(0xF0), start(0, 0x1270), byte_of(0, field::detune, 0x02), start(2, 0x1270), byte_of(2, field::detune, 0xFE)};
    e[48] = {schedule(34)};
    e[49] = {schedule(35)};
    e[50] = {schedule(36)};
    e[51] = {schedule(37)};
    e[52] = {op(K::closing), schedule(41)};
    e[53] = {op(K::closing), schedule(40)};
    e[54] = {op(K::closing), schedule(39)};
    e[55] = {schedule(38)};
    e[56] = {laser(0x3B)};
    e[57] = {laser(0x3A)};
    e[58] = {start(4, 0x185C)};
    e[59] = {start(4, 0x1864)};
    e[60] = {start(4, 0x186C)};
    e[61] = {start(4, 0x1880)};

    auto& c = t.callbacks;
    c.resize(42);
    shared_callbacks(c, 0, 0x0AF8);
    // The closing tunes' beats: they start the voices (their restart point is what the tick left).
    c[34] = {start_ax(0, 0x127C), start_ax(1, 0x128C), start_ax(3, 0x128C), byte_of(3, field::detune, 0x01)};
    c[35] = {start_ax(1, 0x129C), start_ax(3, 0x129C), byte_of(3, field::detune, 0xFF)};
    c[36] = {start_ax(1, 0x12B8), start_ax(3, 0x12B8), byte_of(3, field::detune, 0xFF)};
    c[37] = {start_ax(1, 0x12DA), start_ax(3, 0x12DA), byte_of(3, field::detune, 0x01)};
    c[38] = {start_ax(0, 0x127C), start(1, 0x12EC, 0x12F2), start(2, 0x131A, 0x1322), start(3, 0x133C, 0x1342)};
    c[39] = {start_ax(0, 0x135A), start_ax(1, 0x1468), start_ax(2, 0x1530), start_ax(3, 0x15D8)};
    c[40] = {start_ax(0, 0x1658), start_ax(1, 0x16B6), start_ax(2, 0x16E4), start_ax(3, 0x1712)};
    c[41] = {start_ax(0, 0x0AF8), start_ax(1, 0x1724), start_ax(2, 0x16E4), start_ax(3, 0x1712)};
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

} // namespace starspeed::games::lightspeed
