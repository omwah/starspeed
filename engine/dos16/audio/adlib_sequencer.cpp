#include "dos16/audio/adlib_sequencer.h"

#include "dos16/audio/adlib_data.h"

#include <algorithm>
#include <bit>

namespace starspeed::audio {

namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using i8 = std::int8_t;
using i16 = std::int16_t;

constexpr int voice_count = 7;
constexpr int channel_count = 9;
constexpr int instrument_size = 0x2C;
constexpr int operator_size = 0x16;

u16 ror3(u16 v) {
    return static_cast<u16>(v >> 3 | v << 13);
}

/// One voice: a cursor on a sequence of (note, ticks) pairs and commands, and what it is doing.
struct voice {
    u8 ticks_left = 0;      ///< ticks until the next step of the sequence
    u8 pitch_slide = 0;     ///< added to the pitch's low word each tick (signed)
    u8 volume_step = 0;     ///< added to the volume offset every `slide_period` ticks (signed)
    u8 note = 0;
    u8 instrument = 0;
    u8 volume = 0;
    u8 release_gap = 0;     ///< ticks the key is let up before the note ends
    u8 key_off_in = 0;      ///< ticks until the key comes up
    u8 slide_count = 0;
    u8 slide_period = 0;
    u16 start = 0;          ///< where the sequence began
    u16 cursor = 0;
    u16 loop_a = 0, loop_b = 0; ///< where the inner and the outer repeat begin
    u16 count_a = 0, count_b = 0;
    u16 restart = 0;        ///< where the end of the sequence goes back to (0: the start)
    u8 detune = 0;          ///< added to the note's F-number (signed)
    u8 volume_offset = 0;   ///< added to the volume (signed)
    unsigned notes = 0;     ///< notes begun (kept for `report`; the driver has no such count)
};

/// A voice borrowed for a random pitch: it plays noise-like pitches on a channel until it runs out.
struct random_voice {
    u8 left = 0;
    u8 channel = 0;
    u16 mask = 0;
    u16 base = 0;
    u16 step = 0;
};

/// What an instrument gives a channel that wants random pitches (one set per channel).
struct random_setup {
    u8 count = 0;
    u16 mask = 0, base = 0, step = 0;
};

} // namespace

struct adlib_sequencer::state {
    sequencer_layout layout;
    sound_scripts scripts;
    opl_port* chip = nullptr;
    std::vector<u8> image;
    std::array<u8, 256> shadow{};
    std::array<voice, voice_count> voices{};
    std::array<random_voice, 2> rv{};
    std::array<random_setup, channel_count> setups{};
    bool enabled = false;
    int rate_request = 0, rate_state = 0;
    u16 seed = 0, vibrato_seed = 0;
    u16 sweep_frequency = 0, sweep_step = 0;
    bool laser_on = false;
    u16 callback_wait = 0, callback_index = 0;
    u16 current_effect = 0; ///< the effect number of the tune playing
    u16 beat_period = 0, beat_phase = 0;
    u16 variant = 0;
    u8 toggle = 0; ///< which random-pitch voice the next one is given to
    u8 rhythm_bits = 0;
    int closing_flag = 0, frame_ticks = 0;

    // ---- the image
    u8 b(u16 o) const { return image[o]; }
    i8 sb(u16 o) const { return static_cast<i8>(image[o]); }
    u16 w(u16 o) const { return static_cast<u16>(image[o] | image[static_cast<u16>(o + 1)] << 8); }
    void set(u16 o, u8 v) { image[o] = v; }

    // ---- the chip
    u16 opl(u8 reg, u8 value) {
        shadow[reg] = value;
        chip->write(reg, value);
        return value;
    }
    u8 sh(u16 reg) const { return shadow[static_cast<u8>(reg)]; }
    void put(u16 reg, u16 value) { opl(static_cast<u8>(reg), static_cast<u8>(value)); }

    void frequency(u8 channel, u16 f) {
        opl(static_cast<u8>(channel + 0xA0), static_cast<u8>(f));
        opl(static_cast<u8>(channel + 0xB0), static_cast<u8>((f >> 8) | 0x20));
    }

    void next_random() { seed = ror3(static_cast<u16>(0x9248 + seed)); }

    // ---- the sweep (the laser sounds)
    u16 end_sweep() {
        sweep_step = 0;
        laser_on = false;
        return opl(0xB7, static_cast<u8>(sh(0xB7) & 0xDF));
    }

    u16 step_sweep() {
        u16 ax = sweep_step;
        if (ax == 0)
            return 0;
        if (static_cast<i16>(ax) >= 0) {
            ax = static_cast<u16>(ax + (sweep_frequency & 0x1DFF));
            if (ax & 0x200)
                ax = static_cast<u16>(ax + 0x200);
            ax |= 0x200;
            if (ax >= 0xA3F) {
                ax = 0xA3F;
                sweep_step = 0;
            }
        } else {
            ax = static_cast<u16>(ax + (sweep_frequency & 0x1DFF));
            if (ax & 0x200)
                ax = static_cast<u16>(ax - 0x200);
            ax |= 0x200;
            if (ax <= 0x63F) {
                ax = end_sweep();
                sweep_step = 0;
                return ax;
            }
        }
        sweep_frequency = ax;
        opl(0xA7, static_cast<u8>(ax));
        return opl(0xB7, static_cast<u8>((ax >> 8) | 0x22));
    }

    void ask_fast() {
        if (rate_state != 1) {
            rate_state = 1;
            rate_request = 1;
        }
    }

    // ---- starting a voice
    void start(int v, u16 seq, u16 loop) {
        const bool was = enabled;
        enabled = false;
        auto& r = voices[static_cast<std::size_t>(v)];
        r.pitch_slide = 0;
        r.slide_period = 0xFF;
        r.volume_step = 0;
        r.detune = 0;
        r.volume_offset = 0;
        r.start = r.cursor = r.loop_a = r.loop_b = seq;
        r.count_a = r.count_b = 0;
        r.release_gap = 0;
        r.restart = loop;
        r.ticks_left = 1;
        enabled = was;
    }

    void reset() {
        enabled = false;
        for (auto& r : voices) {
            r.ticks_left = 0;
            r.pitch_slide = 0;
            r.volume_step = 0;
        }
        rv[0].left = 0;
        rv[1].left = 0;
        rv[0].step = 0;
        rv[1].step = 0;
        enabled = true;
        for (int reg = 0xFF; reg != 0; --reg)
            opl(static_cast<u8>(reg), 0);
        opl(1, 0x20);
        beat_phase = 0;
        closing_flag = 0;
        laser_on = false;
        sweep_step = 0;
    }

    // ---- loading a note into the chip
    void carrier_level(int ch) {
        const int op = sb(static_cast<u16>(layout.channel_operators + ch * 2 + 1));
        const u16 reg = static_cast<u16>(sb(static_cast<u16>(layout.operator_registers + op)) + 0x40);
        u16 v = sh(reg) & 0xC0;
        const auto& r = voices[static_cast<std::size_t>(ch)];
        const u16 sum = static_cast<u16>((r.volume + static_cast<i8>(r.volume_offset)) & 0x3F);
        v |= static_cast<u16>(0x3F - sum);
        put(reg, v);
    }

    void note_frequency(int ch) {
        u16 reg = static_cast<u16>(ch + 0xA0);
        const auto& r = voices[static_cast<std::size_t>(ch)];
        const u8 semi = r.note % 12, octave = r.note / 12;
        const u16 f = static_cast<u16>(static_cast<i8>(r.detune) +
                                       w(static_cast<u16>(layout.note_frequencies + semi * 2)));
        put(reg, f & 0xFF);
        reg = static_cast<u16>(reg + 0x10);
        u8 v = sh(reg) & 0x20;
        v |= static_cast<u8>((f >> 8) | (octave << 2));
        put(reg, v);
    }

    void slide_pitch(int ch) {
        const u16 a = static_cast<u16>(ch + 0xA0), hb = static_cast<u16>(a + 0x10);
        u16 v = static_cast<u16>((sh(hb) & 0x1F) << 8);
        v = static_cast<u16>(v + sh(a) + static_cast<i8>(voices[static_cast<std::size_t>(ch)].pitch_slide));
        put(a, v & 0xFF);
        u8 hi = sh(hb) & 0x20;
        hi |= static_cast<u8>(v >> 8);
        put(hb, hi);
    }

    void key_off(int ch) {
        const u16 reg = static_cast<u16>(ch + 0xB0);
        put(reg, sh(reg) & 0xDF);
    }

    void play_note(int ch) {
        carrier_level(ch);
        const auto& setup = setups[static_cast<std::size_t>(ch)];
        if (setup.count == 0) {
            note_frequency(ch);
            const u16 reg = static_cast<u16>(ch + 0xB0);
            put(reg, sh(reg) | 0x20);
            return;
        }
        // An instrument with random pitches: the channel goes to one of two voices that the
        // fast clock moves.
        if (ch == rv[0].channel)
            toggle = 0;
        if (ch == rv[1].channel)
            toggle = 1;
        if (toggle == 0) {
            toggle = 1;
            if (rv[0].left) {
                const u16 reg = static_cast<u16>(rv[0].channel + 0xB0);
                put(reg, sh(reg) & 0xDF);
            }
            rv[0].channel = static_cast<u8>(ch);
            rv[0].left = setup.count;
            rv[0].mask = setup.mask;
            rv[0].base = setup.base;
            rv[0].step = setup.step;
        } else {
            toggle = 0;
            if (rv[0].left) { // (sic: it is the first voice that is asked)
                const u16 reg = static_cast<u16>(rv[1].channel + 0xB0);
                put(reg, sh(reg) & 0xDF);
            }
            rv[1].channel = static_cast<u8>(ch);
            rv[1].left = setup.count;
            rv[1].mask = setup.mask;
            rv[1].base = setup.base;
            rv[1].step = setup.step;
        }
        ask_fast();
    }

    // ---- instruments: two operators of 0x16 bytes, written to the chip's registers
    void write_global_flags() {
        u8 v = rhythm_bits & 0x3F;
        v |= b(layout.rhythm_flags) ? 0x80 : 0;
        v |= b(static_cast<u16>(layout.rhythm_flags + 1)) ? 0x40 : 0;
        put(0xBD, v);
        put(8, b(static_cast<u16>(layout.rhythm_flags + 2)) ? 0x40 : 0);
    }

    void write_operator(u16 def, u16 op_offset, u16 channel) {
        // level
        u16 v = static_cast<u16>(0x3F - (b(static_cast<u16>(def + 6)) & 0x3F));
        v |= static_cast<u16>(b(static_cast<u16>(def + 7)) << 6);
        put(static_cast<u16>(op_offset + 0x40), v);
        // feedback and connection
        v = static_cast<u16>(b(static_cast<u16>(def + 0xA)) << 1);
        v |= b(static_cast<u16>(def + 0xD)) ? 0 : 1;
        put(static_cast<u16>(channel + 0xC0), v);
        // attack and decay, sustain and release
        put(static_cast<u16>(op_offset + 0x60),
            static_cast<u16>(b(def) << 4 | (b(static_cast<u16>(def + 1)) & 0xF)));
        put(static_cast<u16>(op_offset + 0x80),
            static_cast<u16>(b(static_cast<u16>(def + 2)) << 4 | (b(static_cast<u16>(def + 3)) & 0xF)));
        // tremolo, vibrato, sustain, scaling, multiplier
        v = b(static_cast<u16>(def + 0xB)) ? 0x80 : 0;
        v = static_cast<u16>(v + (b(static_cast<u16>(def + 0xC)) ? 0x40 : 0));
        v = static_cast<u16>(v + (b(static_cast<u16>(def + 4)) ? 0x20 : 0));
        v = static_cast<u16>(v + (b(static_cast<u16>(def + 5)) ? 0x10 : 0));
        v = static_cast<u16>(v + (b(static_cast<u16>(def + 9)) & 0xF));
        put(static_cast<u16>(op_offset + 0x20), v);
        // waveform
        put(static_cast<u16>(op_offset + 0xE0), b(static_cast<u16>(def + 8)) & 3);
    }

    void load_instrument(int ch, u8 n) {
        const u16 key = static_cast<u16>(ch + 0xB0);
        put(key, sh(key) & 0xDF);
        const u16 ins = static_cast<u16>(n * instrument_size + layout.instruments);
        const auto op_reg = [&](int which) {
            return static_cast<u16>(sb(static_cast<u16>(
                layout.operator_registers +
                sb(static_cast<u16>(layout.channel_operators + ch * 2 + which)))));
        };
        write_global_flags();
        write_operator(ins, op_reg(0), static_cast<u16>(ch));
        auto& setup = setups[static_cast<std::size_t>(ch)];
        setup.count = b(static_cast<u16>(ins + 0xE));
        setup.mask = w(static_cast<u16>(ins + 0x10));
        setup.base = w(static_cast<u16>(ins + 0x12));
        setup.step = w(static_cast<u16>(ins + 0x14));
        write_global_flags();
        write_operator(static_cast<u16>(ins + operator_size), op_reg(1), static_cast<u16>(ch));
    }

    // ---- a tick of one voice
    void step_voice(int ch) {
        auto& v = voices[static_cast<std::size_t>(ch)];
        if (v.ticks_left != 0) {
            if (v.key_off_in != 0) {
                --v.key_off_in;
                if (v.key_off_in == 0)
                    key_off(ch);
            }
            --v.ticks_left;
            if (v.ticks_left == 0)
                read_sequence(ch, v);
        }
        if (v.pitch_slide != 0)
            slide_pitch(ch);
        if (v.slide_count != 0) {
            --v.slide_count;
            if (v.slide_count == 0) {
                v.slide_count = v.slide_period;
                if (v.volume_step != 0) {
                    v.volume_offset = static_cast<u8>(v.volume_offset + v.volume_step);
                    carrier_level(ch);
                }
            }
        }
    }

    void advance(voice& v, int by) { v.cursor = static_cast<u16>(v.cursor + by); }

    void read_sequence(int ch, voice& v) {
        for (;;) {
            u16 p = v.cursor;
            const i8 op = sb(p);
            if (!(op & 0x80) || op <= -12)
                break;
            switch (op + 11) {
            case 0: // F5 n: volume offset
                v.volume_offset = b(static_cast<u16>(p + 1));
                advance(v, 2);
                break;
            case 1: { // F6 n v0..vn-1 d: a random choice stored at p+2+n+1+d
                ++p;
                const i16 n = sb(p);
                ++p;
                next_random();
                const u16 idx = static_cast<u16>((n - 1) & seed);
                const u8 val = b(static_cast<u16>(p + idx));
                set(static_cast<u16>(p + n + 1 + sb(static_cast<u16>(p + n))), val);
                advance(v, n + 3);
                break;
            }
            case 2: // F7 n: detune
                v.detune = b(static_cast<u16>(p + 1));
                advance(v, 2);
                break;
            case 3: // F8 period step: volume slide
                v.slide_period = b(static_cast<u16>(p + 1));
                v.volume_step = b(static_cast<u16>(p + 2));
                v.slide_count = 1;
                advance(v, 3);
                break;
            case 4: // F9 n: volume
                v.volume = b(static_cast<u16>(p + 1));
                advance(v, 2);
                carrier_level(ch);
                break;
            case 5: // FA n: pitch slide
                v.pitch_slide = b(static_cast<u16>(p + 1));
                advance(v, 2);
                break;
            case 6: // FB n: release gap
                v.release_gap = b(static_cast<u16>(p + 1));
                advance(v, 2);
                break;
            case 7: // FC n: instrument
                v.instrument = b(static_cast<u16>(p + 1));
                advance(v, 2);
                load_instrument(ch, v.instrument);
                break;
            case 8: // FD: the end; back to the restart point, or to the start
                if (v.restart == 0) {
                    v.cursor = v.start;
                } else {
                    v.start = v.cursor = v.loop_a = v.loop_b = v.restart;
                }
                break;
            case 9: // FE n: the outer repeat
                if (v.count_b == 0) {
                    if (b(static_cast<u16>(p + 1)) == 0) {
                        advance(v, 2);
                        v.loop_b = v.cursor;
                        v.loop_a = v.cursor;
                        v.count_a = 0;
                        v.count_b = 0;
                    } else {
                        v.count_b = static_cast<u16>(sb(static_cast<u16>(p + 1)));
                        v.cursor = v.loop_b;
                    }
                } else {
                    --v.count_b;
                    if (v.count_b == 0) {
                        advance(v, 2);
                        v.loop_b = v.cursor;
                        v.loop_a = v.cursor;
                    } else {
                        v.cursor = v.loop_b;
                    }
                }
                break;
            case 10: // FF n: the inner repeat
                if (v.count_a == 0) {
                    if (b(static_cast<u16>(p + 1)) == 0) {
                        advance(v, 2);
                        v.loop_a = v.cursor;
                        v.count_a = 0;
                    } else {
                        v.count_a = static_cast<u16>(sb(static_cast<u16>(p + 1)));
                        v.cursor = v.loop_a;
                    }
                } else {
                    --v.count_a;
                    if (v.count_a == 0) {
                        advance(v, 2);
                        v.loop_a = v.cursor;
                    } else {
                        v.cursor = v.loop_a;
                    }
                }
                break;
            }
        }
        const u16 p = v.cursor;
        v.note = b(p);
        v.ticks_left = b(static_cast<u16>(p + 1));
        v.cursor = static_cast<u16>(p + 2);
        if (v.note == 0 || v.ticks_left == 0) {
            key_off(ch);
        } else {
            v.key_off_in = static_cast<u8>(v.ticks_left - v.release_gap);
            ++v.notes;
            play_note(ch);
        }
    }

    void step_voices() {
        for (int ch = 0; ch < voice_count; ++ch)
            step_voice(ch);
    }

    // ---- the frame tick
    int frame() {
        ++frame_ticks;
        next_random();
        const u16 ax = step_sweep();
        if (enabled) {
            if (callback_wait != 0) {
                --callback_wait;
                if (callback_wait == 0)
                    run_callback(callback_index, ax);
            }
            if (beat_phase != 0) {
                --beat_phase;
                if (beat_phase == 0)
                    beat_phase = beat_period;
            }
            step_voices();
        }
        if ((rv[0].left | rv[1].left) == 0) {
            if (rate_state != 0xFFFF) {
                rate_state = 0xFFFF;
                rate_request = 0xFFFF;
            }
            return take_request();
        }
        if (rv[0].left != 0) {
            rv[0].base = static_cast<u16>(rv[0].base + rv[0].step);
            u8 al = static_cast<u8>(rv[0].base);
            --rv[0].left;
            if (rv[0].left == 0) {
                bool go = true;
                if (rv[1].left != 0) {
                    al = rv[0].channel;
                    go = al != rv[1].channel;
                }
                if (go) {
                    opl(static_cast<u8>(al + 0xA0), 0);
                    opl(static_cast<u8>(al + 0xB0), 0);
                    const u8 reg = b(static_cast<u16>(layout.level_registers + rv[0].channel));
                    opl(reg, static_cast<u8>((sh(reg) & 0xC0) | 0x3F));
                }
            }
        }
        if (rv[1].left != 0) {
            rv[1].base = static_cast<u16>(rv[1].base + rv[1].step);
            u8 al = static_cast<u8>(rv[1].base);
            --rv[1].left;
            if (rv[1].left == 0) {
                bool go = true;
                if (rv[0].left == 0) {
                    al = rv[1].channel;
                    go = al != rv[0].channel;
                }
                if (go) {
                    opl(static_cast<u8>(al + 0xA0), 0);
                    opl(static_cast<u8>(al + 0xB0), 0);
                    const u8 reg = b(static_cast<u16>(layout.level_registers + rv[1].channel));
                    opl(reg, static_cast<u8>((sh(reg) & 0xC0) | 0x3F));
                }
            }
        }
        return take_request();
    }

    int take_request() {
        const int r = static_cast<i16>(rate_request);
        rate_request = 0;
        return r;
    }

    void fast() {
        const u16 bx = ror3(static_cast<u16>(0x9248 + vibrato_seed));
        vibrato_seed = bx;
        if (rv[0].left != 0)
            frequency(rv[0].channel, static_cast<u16>(static_cast<u16>((bx ^ 0xFFFF) & rv[0].mask) + rv[0].base));
        if (rv[1].left != 0)
            frequency(rv[1].channel, static_cast<u16>((vibrato_seed & rv[1].mask) + rv[1].base));
    }

    // ---- scripts
    struct run_context {
        u16 ax = 0;          ///< what the tick leaves in AX, for a callback's restart points
        int argument = 0;
        int effect = 0;
        bool stopped = false;
    };

    void run(const script& s, run_context& c) {
        for (const auto& op : s) {
            if (c.stopped)
                return;
            exec(op, c);
        }
    }

    u16 loop_of(const script_op& op, const run_context& c) const {
        return op.loop_from_tick ? c.ax : static_cast<u16>(op.loop);
    }

    void exec(const script_op& op, run_context& c) {
        using K = script_op::kind;
        const auto vi = static_cast<std::size_t>(op.voice);
        switch (op.what) {
        case K::reset:
            reset();
            break;
        case K::silence_all:
            for (auto& v : voices)
                v.cursor = static_cast<u16>(layout.silence);
            break;
        case K::tune:
            current_effect = static_cast<u16>(c.effect * 2);
            beat_period = static_cast<u16>(op.a);
            beat_phase = static_cast<u16>(op.a + 1);
            break;
        case K::start:
            if (op.only_if_idle && voices[vi].ticks_left != 0)
                break;
            start(op.voice, static_cast<u16>(op.seq), loop_of(op, c));
            break;
        case K::stop_if_playing:
            if ((!op.require_playing || voices[vi].ticks_left != 0) &&
                voices[vi].start == static_cast<u16>(op.seq))
                c.stopped = true;
            break;
        case K::voice_byte: {
            auto& v = voices[vi];
            if (op.field == voice_field::volume)
                v.volume = static_cast<u8>(op.value);
            else if (op.field == voice_field::pitch_slide)
                v.pitch_slide = static_cast<u8>(op.value);
            else if (op.field == voice_field::detune)
                v.detune = static_cast<u8>(op.value);
            break;
        }
        case K::jump:
            voices[vi].cursor = static_cast<u16>(op.seq);
            break;
        case K::laser:
            laser(static_cast<u8>(op.a));
            break;
        case K::laser_if_idle:
            if (!laser_on)
                laser(static_cast<u8>(op.a));
            break;
        case K::sweep:
            sweep_step = static_cast<u16>(op.a);
            break;
        case K::end_sweep:
            end_sweep();
            break;
        case K::variant: {
            variant = static_cast<u16>(c.argument);
            // (the tune that is playing, not this effect, says which arrangements there are)
            callback_index = static_cast<u16>(
                static_cast<u16>(((current_effect - 0x3C) << 1) + (c.argument ? 2 : 0)) >> 1);
            callback_wait = beat_phase;
            break;
        }
        case K::schedule:
            callback_index = static_cast<u16>(op.a);
            callback_wait = beat_phase;
            break;
        case K::closing:
            closing_flag = 1;
            break;
        case K::rebase: {
            auto& v = voices[vi];
            v.cursor = static_cast<u16>(v.cursor - v.start + op.seq);
            v.start = static_cast<u16>(op.seq);
            break;
        }
        case K::patch:
            set(static_cast<u16>(op.seq), static_cast<u8>(op.value));
            break;
        case K::if_variant:
            run(variant == op.a ? op.then : op.otherwise, c);
            break;
        case K::drone:
        case K::drone_off:
        case K::if_drone_idle:
            break; // (the MT-32 driver's)
        }
    }

    void laser(u8 instrument) {
        const bool was = enabled;
        enabled = false;
        load_instrument(7, instrument);
        laser_on = true;
        {
            // (The level goes to the register that its own value makes: the original's quirk.)
            const u8 bl = static_cast<u8>(0x3F - 0x37);
            opl(static_cast<u8>((sh(0x55) & 0xC0) | bl), bl);
        }
        const u16 f = 0x63F;
        sweep_frequency = f;
        opl(0xA7, static_cast<u8>(f));
        opl(0xB7, static_cast<u8>((f >> 8) | 0x20));
        enabled = was;
    }

    void run_callback(u16 index, u16 ax) {
        if (index >= scripts.callbacks.size())
            return;
        run_context c;
        c.ax = ax;
        run(scripts.callbacks[index], c);
    }
};

adlib_sequencer::adlib_sequencer(std::unique_ptr<state> s) : s_(std::move(s)) {}
adlib_sequencer::~adlib_sequencer() = default;

std::unique_ptr<adlib_sequencer>
adlib_sequencer::create(std::span<const std::uint8_t> file, const sequencer_layout& layout,
                        sound_scripts scripts, opl_port& chip, std::string& error) {
    auto image = driver_data(file, layout, error);
    if (image.empty())
        return nullptr;
    auto s = std::make_unique<state>();
    s->layout = layout;
    s->scripts = std::move(scripts);
    s->chip = &chip;
    s->image = std::move(image);
    s->seed = s->w(layout.random_seed);
    s->vibrato_seed = s->w(layout.vibrato_seed);
    s->sweep_frequency = s->w(layout.sweep_frequency);
    return std::unique_ptr<adlib_sequencer>(new adlib_sequencer(std::move(s)));
}

void adlib_sequencer::init() {
    auto& s = *s_;
    // The chip's detection: the timers are started and read back.
    s.opl(4, 0x60);
    s.opl(0x60, 0x80);
    s.opl(2, 0xFF);
    s.opl(4, 0x21);
    s.opl(4, 0x60);
    s.opl(0x60, 0x80);
    s.reset();
}

int adlib_sequencer::play(int n, int argument) {
    auto& s = *s_;
    if (n >= s.layout.effects)
        return n;
    if (static_cast<std::size_t>(n) < s.scripts.effects.size()) {
        state::run_context c;
        c.argument = argument;
        c.effect = n;
        s.run(s.scripts.effects[static_cast<std::size_t>(n)], c);
    }
    return 0;
}

int adlib_sequencer::stop() {
    s_->reset();
    const int r = static_cast<i16>(s_->rate_request);
    s_->rate_request = 0;
    return r;
}

int adlib_sequencer::tick() {
    return s_->frame();
}

void adlib_sequencer::fast_tick() {
    s_->fast();
}

int adlib_sequencer::ticks() const {
    return s_->frame_ticks;
}

bool adlib_sequencer::closing() const {
    return s_->closing_flag != 0;
}

voice_report adlib_sequencer::report(int voice) const {
    const auto& s = *s_;
    const auto& v = s.voices.at(static_cast<std::size_t>(voice));
    const u8 low = s.shadow[static_cast<std::size_t>(0xA0 + voice)];
    const u8 high = s.shadow[static_cast<std::size_t>(0xB0 + voice)];
    voice_report r;
    r.playing = v.ticks_left != 0;
    r.notes = v.notes;
    r.note = v.note;
    r.instrument = v.instrument;
    r.level = static_cast<u8>((v.volume + static_cast<i8>(v.volume_offset)) & 0x3F);
    r.key_down = (high & 0x20) != 0;
    r.frequency_number = static_cast<u16>(low | (high & 3) << 8);
    r.block = static_cast<u8>(high >> 2 & 7);
    r.noise_ticks = s.setups[static_cast<std::size_t>(voice)].count;
    return r;
}

bool adlib_sequencer::callback_pending() const {
    return s_->callback_wait != 0;
}

std::vector<std::uint16_t> adlib_sequencer::position(int voice, int long_repeat) const {
    const auto& v = s_->voices.at(static_cast<std::size_t>(voice));
    if (v.ticks_left == 0) // a stopped voice stays as it is
        return {0};
    const bool sliding = v.volume_step != 0; // (the slide's counter matters only then)
    auto count = [&](u16 c) { return c < long_repeat ? c : u16{0xFFFF}; };
    return {v.ticks_left,
            v.pitch_slide,
            v.volume_step,
            v.note,
            v.instrument,
            v.volume,
            v.release_gap,
            v.key_off_in,
            sliding ? v.slide_count : u8{0},
            sliding ? v.slide_period : u8{0},
            v.start,
            v.cursor,
            v.loop_a,
            v.loop_b,
            count(v.count_a),
            count(v.count_b),
            v.restart,
            v.detune,
            v.volume_offset};
}

std::uint16_t adlib_sequencer::arrangement() const {
    return s_->variant;
}

cue_kind kind_of_cue(const sound_scripts& scripts, const sequencer_layout& layout, int effect) {
    return kind_of_cue(scripts, layout.silence, effect, 4);
}

cue_kind kind_of_cue(const sound_scripts& scripts, std::uint16_t silence, int effect, int tune_voices) {
    using K = script_op::kind;
    if (effect < 0 || static_cast<std::size_t>(effect) >= scripts.effects.size())
        return cue_kind::control;
    unsigned voices = 0;
    bool sounds = false;
    for (const auto& op : scripts.effects[static_cast<std::size_t>(effect)]) {
        if (op.what == K::tune || op.what == K::schedule || op.what == K::closing || op.what == K::variant)
            return cue_kind::music;
        if (op.what == K::start && op.seq != silence)
            sounds = true, voices |= 1u << (op.voice & 7);
        else if (op.what == K::laser || op.what == K::laser_if_idle || op.what == K::drone ||
                 (op.what == K::sweep && op.a != 0))
            sounds = true;
    }
    // (A few tunes have no beat of their own; they are told by the number of voices they play on.)
    if (std::popcount(voices) >= tune_voices)
        return cue_kind::music;
    return sounds ? cue_kind::effect : cue_kind::control;
}

} // namespace starspeed::audio
