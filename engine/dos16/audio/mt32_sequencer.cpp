#include "dos16/audio/mt32_sequencer.h"

#include "dos16/audio/adlib_data.h" // reading a driver file

#include <algorithm>
#include <array>

namespace starspeed::audio {

namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;

/// A voice's record, as the driver keeps it: scripts set bytes of it by their place.
namespace field {
constexpr int ticks = 0x00;       ///< left of the note; 0 = the voice is off
constexpr int bend_step = 0x01;   ///< ... of the pitch-bend, volume and pan sweeps; 0 = none
constexpr int volume_step = 0x02;
constexpr int pan_step = 0x03;
constexpr int note = 0x04;
constexpr int program = 0x05;
constexpr int velocity = 0x06;
constexpr int gap = 0x07;         ///< signed: how long before its end a note stops
constexpr int release_in = 0x08;
constexpr int volume_count = 0x09;
constexpr int bend_count = 0x0A;
constexpr int pan_count = 0x0B;
constexpr int volume = 0x0C;
constexpr int bend = 0x0D;
constexpr int pan = 0x0E;
constexpr int volume_period = 0x0F;
constexpr int bend_period = 0x10;
constexpr int pan_period = 0x11;
constexpr int bend_length = 0x12;
constexpr int start = 0x14;       ///< words from here: where the sequence begins,
constexpr int position = 0x16;    ///< the next step,
constexpr int inner_mark = 0x18;  ///< where the repeats go back to,
constexpr int outer_mark = 0x1A;
constexpr int inner_count = 0x1C; ///< how many times they still will,
constexpr int outer_count = 0x1E;
constexpr int restart = 0x20;     ///< and where the sequence carries on when it ends (0: its start)
constexpr int size = 0x22;
} // namespace field

struct voice {
    std::array<u8, field::size> b{};
    u16 w(int f) const { return static_cast<u16>(b[f] | b[f + 1] << 8); }
    void set(int f, int v) { b[f] = static_cast<u8>(v); }
    void set_w(int f, int v) {
        b[f] = static_cast<u8>(v);
        b[f + 1] = static_cast<u8>(v >> 8);
    }
};

constexpr u8 no_note = 0xFF;
constexpr int first_command = 0xF2;
/// More than any sequence or message list holds: a damaged file does not hang the program.
constexpr int most_steps = 100000;

} // namespace

struct mt32_sequencer::state {
    explicit state(midi_sink& s) : synth(s) {}

    mt32_layout layout;
    sound_scripts scripts;
    midi_sink& synth;
    std::vector<u8> m; ///< the data image
    std::vector<voice> voices;
    std::array<std::array<u8, 4>, 16> held{}; ///< per channel the notes it sounds, ended by `no_note`

    bool ready = false; ///< the voices have been reset: the sequencer runs
    bool uploaded = false;
    int ticks = 0;
    u8 status = 0;  ///< the last status byte remembered: a message with the same one leaves it out
    int channel = 0;
    // The engine's drone on the eighth channel, and the ramp of its pitch.
    bool drone = false;
    u16 bend = 0x2000, bend_step = 0;
    // The beat of the tune playing, and the callback waiting for it.
    int beat_tune = 0;
    u16 beat_period = 0, beat_count = 0;
    u16 callback = 0, callback_in = 0;
    u16 variant = 0;

    void put(int byte) { synth.write(static_cast<u8>(byte)); }

    u16 word(u16 at) const { return static_cast<u16>(m[at] | m[static_cast<u16>(at + 1)] << 8); }

    // ---- messages -----------------------------------------------------------

    void say_status(int base) {
        const auto s = static_cast<u8>(base | channel);
        if (status != s) {
            put(s);
            status = s;
        }
    }
    void note_on(int note, int velocity) {
        say_status(0x90);
        put(note);
        put(velocity);
    }
    void program_change(int program) {
        say_status(0xC0);
        put(program);
    }
    void control(int number, int value) {
        say_status(0xB0);
        put(number);
        put(value);
    }
    void send_volume(int v) { control(7, v); }
    void send_pan(int v) { control(10, v); }
    void send_bend(int v) {
        say_status(0xE0);
        put(0);
        put(v);
    }

    /// One system-exclusive message: the header, the bytes from `at` up to an FF, their checksum
    /// and the end. Returns where the FF is.
    u16 send_sysex(u16 at) {
        u16 h = layout.sysex_header;
        for (int i = 0; i < 16 && m[h] != 0xFF; ++i, ++h)
            put(m[h]);
        int sum = 0;
        for (int i = 0; i < 0x1000 && m[at] != 0xFF; ++i, ++at) {
            sum += m[at];
            put(m[at]);
        }
        put(-sum & 0x7F);
        put(0xF7);
        return at;
    }

    void reset_voices() {
        for (auto& v : voices)
            for (int f = field::ticks; f <= field::pan_step; ++f)
                v.set(f, 0);
        ready = true;
        drone = false;
        bend = 0x2000;
        bend_step = 0;
    }

    /// Effect 0: notes and controllers off on every channel in use, and the game's name on the
    /// synthesiser's display (the first of the messages).
    void silence() {
        reset_voices();
        for (int ch = 9; ch > 0; --ch)
            for (const int byte : {0xB0 | ch, 0x7B, 0, 0x79, 0, 7, 100, 10, 64})
                put(byte);
        send_sysex(layout.sysex_messages);
    }

    void upload() {
        if (uploaded)
            return;
        silence();
        u16 at = layout.sysex_messages;
        for (int i = 0; i < 0x1000; ++i) {
            at = static_cast<u16>(send_sysex(at) + 1);
            if (m[at] == 0xFF)
                break;
        }
        uploaded = true;
    }

    // ---- scripts ------------------------------------------------------------

    void start(voice& v, int sequence, int restart) {
        for (const int f : {field::bend_step, field::volume_step, field::pan_step, field::gap})
            v.set(f, 0);
        v.set(field::volume_period, 0xFF);
        v.set(field::volume, 100);
        v.set(field::bend, 0x20);
        v.set(field::pan, 0x40);
        for (const int f : {field::start, field::position, field::inner_mark, field::outer_mark})
            v.set_w(f, sequence);
        v.set_w(field::inner_count, 0);
        v.set_w(field::outer_count, 0);
        v.set_w(field::restart, restart);
        v.set(field::ticks, 1);
    }

    void drone_on(int program) {
        drone = true;
        put(0xC7);
        put(program);
        status = 0x97;
        for (const int byte : {0x97, 0x2B, 0x69})
            put(byte);
    }
    void drone_off() {
        drone = false;
        status = 0x97;
        for (const int byte : {0x97, 0x2B, 0})
            put(byte);
    }

    struct cue {
        int effect = 0;
        int argument = 0;
        u16 from_tick = 0; ///< what a start that restarts "where the tick left off" restarts at
    };

    voice* at(int n) {
        return n >= 0 && static_cast<std::size_t>(n) < voices.size() ? &voices[static_cast<std::size_t>(n)]
                                                                     : nullptr;
    }

    /// False if the script ends here.
    bool run(const script& s, const cue& c) {
        using K = script_op::kind;
        for (const auto& op : s) {
            voice* v = at(op.voice);
            switch (op.what) {
            case K::reset:
                silence();
                break;
            case K::silence_all:
                for (auto& each : voices)
                    each.set_w(field::position, layout.silence);
                break;
            case K::tune:
                beat_tune = c.effect;
                beat_period = static_cast<u16>(op.a);
                beat_count = static_cast<u16>(op.a + 1);
                break;
            case K::start:
                if (v)
                    start(*v, op.seq, op.loop_from_tick ? c.from_tick : op.loop);
                break;
            case K::stop_if_playing:
                if (v && (!op.require_playing || v->b[field::ticks] != 0) && v->w(field::start) == op.seq)
                    return false;
                break;
            case K::voice_byte:
                if (v && op.field >= 0 && op.field < field::size)
                    v->set(op.field, op.value);
                break;
            case K::jump:
                if (v)
                    v->set_w(field::position, op.seq);
                break;
            case K::rebase:
                if (v) {
                    v->set_w(field::position, v->w(field::position) - v->w(field::start) + op.seq);
                    v->set_w(field::start, op.seq);
                }
                break;
            case K::patch:
                m[static_cast<u16>(op.seq)] = static_cast<u8>(op.value);
                break;
            case K::variant:
                // The arrangement for the tune whose beat was set last, at its next beat. (Without
                // one the number is outside the callbacks and nothing comes of it.)
                variant = static_cast<u16>(c.argument);
                callback = static_cast<u16>(
                    static_cast<u16>((2 * (beat_tune - layout.first_tune)) * 2 + (variant != 0 ? 2 : 0)) / 2);
                callback_in = beat_count;
                break;
            case K::schedule:
                callback = static_cast<u16>(op.a);
                callback_in = beat_count;
                break;
            case K::if_variant:
                if (!run(variant == op.a ? op.then : op.otherwise, c))
                    return false;
                break;
            case K::if_drone_idle:
                if (!drone && !run(op.then, c))
                    return false;
                break;
            case K::drone:
                drone_on(op.a);
                break;
            case K::drone_off:
                drone_off();
                break;
            case K::sweep:
                bend_step = static_cast<u16>(op.a);
                break;
            case K::laser:
            case K::laser_if_idle:
            case K::end_sweep:
            case K::closing:
                break; // (the AdLib driver's)
            }
        }
        return true;
    }

    // ---- the tick -----------------------------------------------------------

    u16 random() {
        const auto v = static_cast<u16>(0x9248 + word(layout.random_seed));
        const auto r = static_cast<u16>(v >> 3 | v << 13);
        m[layout.random_seed] = static_cast<u8>(r);
        m[static_cast<u16>(layout.random_seed + 1)] = static_cast<u8>(r >> 8);
        return r;
    }

    /// Moves the drone's pitch, which stops it when it has fallen back. Returns whether it sent
    /// anything, which is what a beat's callback of the same tick finds "left off".
    bool ramp() {
        if (bend_step == 0)
            return false;
        const bool falling = (bend_step & 0x8000) != 0;
        auto v = static_cast<u16>(bend_step + bend);
        if (falling && v <= 0x2000) {
            drone_off();
            v = 0x2000;
            bend_step = 0;
        } else if (!falling && v >= 0x3F00) {
            v = 0x3F00;
            bend_step = 0;
        }
        bend = v;
        if (status != 0xE7) {
            status = 0xE7;
            put(0xE7);
        }
        put(bend & 0x7F);
        put((bend << 1) >> 8 & 0x7F);
        return true;
    }

    std::array<u8, 4>& notes() { return held[static_cast<std::size_t>(channel)]; }

    void release() {
        for (auto& n : notes()) {
            if (n == no_note)
                break;
            note_on(n, 0);
            n = no_note;
        }
    }

    void repeat(voice& v, u16 p, bool outer) {
        const int count = outer ? field::outer_count : field::inner_count;
        const int mark = outer ? field::outer_mark : field::inner_mark;
        const auto past = [&] {
            v.set_w(field::position, v.w(field::position) + 2);
            v.set_w(mark, v.w(field::position));
        };
        if (v.w(count) == 0) {
            const u8 times = m[static_cast<u16>(p + 1)];
            if (times == 0) {
                past();
                v.set_w(field::inner_count, 0);
                if (outer)
                    v.set_w(field::outer_count, 0);
            } else {
                v.set_w(count, static_cast<std::int8_t>(times));
                v.set_w(field::position, v.w(mark));
            }
            return;
        }
        v.set_w(count, v.w(count) - 1);
        if (v.w(count) == 0) {
            past();
            if (outer)
                v.set_w(field::inner_mark, v.w(field::position));
        } else {
            v.set_w(field::position, v.w(mark));
        }
    }

    /// The command at `p`. True after a chord, which is the voice's step for this time.
    bool command(voice& v, u16 p) {
        const auto byte = [&](int i) { return m[static_cast<u16>(p + i)]; };
        const u8 a = byte(1), b = byte(2), c = byte(3);
        const auto skip = [&](int n) { v.set_w(field::position, v.w(field::position) + n); };
        switch (byte(0)) {
        case 0xFF:
            repeat(v, p, false);
            break;
        case 0xFE:
            repeat(v, p, true);
            break;
        case 0xFD: // the end: the whole sequence again, or on to where it carries on
            if (v.w(field::restart) == 0) {
                v.set_w(field::position, v.w(field::start));
            } else {
                for (const int f : {field::start, field::position, field::inner_mark, field::outer_mark})
                    v.set_w(f, v.w(field::restart));
            }
            break;
        case 0xFC:
            v.set(field::program, a);
            skip(2);
            program_change(a);
            break;
        case 0xFB:
            v.set(field::gap, a);
            skip(2);
            break;
        case 0xFA: // a pitch-bend sweep: period, step, length
            v.set(field::bend_period, a);
            v.set(field::bend_step, b);
            v.set(field::bend_length, c);
            v.set(field::bend_count, 1);
            skip(4);
            break;
        case 0xF9:
            v.set(field::velocity, a);
            skip(2);
            break;
        case 0xF8: // a volume sweep: period, step
            v.set(field::volume_period, a);
            v.set(field::volume_step, b);
            v.set(field::volume_count, 1);
            skip(3);
            break;
        case 0xF7:
            v.set(field::bend, a);
            skip(2);
            send_bend(a);
            break;
        case 0xF6:
            v.set(field::volume, a);
            skip(2);
            send_volume(a);
            break;
        case 0xF5: { // a chord: how many notes, the notes, the length
            const int n = static_cast<std::int8_t>(a);
            u16 q = static_cast<u16>(p + 1);
            int i = 0;
            for (; i < n; ++i) {
                const u8 note = m[++q];
                // (Only four places are kept; a longer chord's further notes would fall in the
                // next channel's, which no tune does.)
                u8& place = notes()[static_cast<std::size_t>(i & 3)];
                if (layout.keeps_held_chord_notes && place == note && note < 0x80)
                    continue;
                place = note;
                note_on(note, v.b[field::velocity]);
            }
            for (; i < 4; ++i)
                notes()[static_cast<std::size_t>(i & 3)] = no_note;
            v.set(field::ticks, m[static_cast<u16>(q + 1)]);
            v.set(field::release_in, v.b[field::ticks] - v.b[field::gap]);
            skip(n + 3);
            return true;
        }
        case 0xF4:
            v.set(field::pan, a);
            send_pan(a);
            skip(2);
            break;
        case 0xF3: // a pan sweep: period, step
            v.set(field::pan_period, a);
            v.set(field::pan_step, b);
            if (layout.centres_pan_at_sweep_end && b == 0)
                send_pan(64);
            v.set(field::pan_count, 1);
            skip(3);
            break;
        case 0xF2: { // one of n values, put further on: n, the values, how far on
            const int n = static_cast<std::int8_t>(a);
            const auto q = static_cast<u16>(p + 2);
            random();
            const int k = static_cast<std::int8_t>(static_cast<u8>((n - 1) & word(layout.random_seed)));
            const u8 value = m[static_cast<u16>(q + k)];
            const int on = static_cast<std::int8_t>(m[static_cast<u16>(q + n)]);
            m[static_cast<u16>(q + n + 1 + on)] = value;
            skip(n + 3);
            break;
        }
        default:
            break;
        }
        return false;
    }

    /// The voice's next note once its time is up, after the commands before it.
    void step(voice& v) {
        if (v.b[field::release_in] != 0) {
            v.set(field::release_in, v.b[field::release_in] - 1);
            if (v.b[field::release_in] == 0)
                release();
        }
        v.set(field::ticks, v.b[field::ticks] - 1);
        if (v.b[field::ticks] != 0)
            return;
        for (int n = 0; n < most_steps; ++n) {
            const u16 p = v.w(field::position);
            if (m[p] < first_command)
                break;
            if (command(v, p))
                return;
        }
        const u16 p = v.w(field::position);
        v.set(field::note, m[p]);
        v.set(field::ticks, m[static_cast<u16>(p + 1)]);
        v.set_w(field::position, v.w(field::position) + 2);
        if (v.b[field::note] == 0 || v.b[field::ticks] == 0) { // a rest
            release();
            return;
        }
        v.set(field::release_in, v.b[field::ticks] - v.b[field::gap]);
        // With a negative gap the same note again is tied to the one sounding.
        if (static_cast<std::int8_t>(v.b[field::gap]) >= 0 || notes()[0] != v.b[field::note]) {
            if (layout.releases_before_note)
                release();
            note_on(v.b[field::note], v.b[field::velocity]);
        }
        notes()[0] = v.b[field::note];
    }

    void sweeps(voice& v) {
        const auto due = [&](int count, int period) {
            v.set(count, v.b[count] - 1);
            if (v.b[count] != 0)
                return false;
            v.set(count, v.b[period]);
            return true;
        };
        if (v.b[field::volume_step] != 0 && due(field::volume_count, field::volume_period)) {
            v.set(field::volume, v.b[field::volume] + v.b[field::volume_step]);
            send_volume(v.b[field::volume]);
        }
        if (v.b[field::bend_step] != 0) {
            if (due(field::bend_count, field::bend_period)) {
                v.set(field::bend, v.b[field::bend] + v.b[field::bend_step]);
                send_bend(v.b[field::bend]);
            }
            v.set(field::bend_length, v.b[field::bend_length] - 1);
            if (v.b[field::bend_length] == 0)
                v.set(field::bend_step, 0);
        }
        if (v.b[field::pan_step] != 0 && due(field::pan_count, field::pan_period)) {
            v.set(field::pan, v.b[field::pan] + v.b[field::pan_step]);
            send_pan(v.b[field::pan]);
        }
    }

    void tick() {
        ++ticks;
        random();
        const u16 from_tick = ramp() ? 1 : 0;
        if (!ready)
            return;
        if (callback_in != 0 && --callback_in == 0 && callback < scripts.callbacks.size())
            run(scripts.callbacks[callback], {0, 0, from_tick});
        if (beat_count != 0 && --beat_count == 0)
            beat_count = beat_period;
        for (std::size_t i = 0; i < voices.size(); ++i) {
            channel = layout.channels[i] & 15;
            if (voices[i].b[field::ticks] != 0)
                step(voices[i]);
            sweeps(voices[i]);
        }
    }
};

mt32_sequencer::mt32_sequencer(std::unique_ptr<state> s) : s_(std::move(s)) {}
mt32_sequencer::~mt32_sequencer() = default;

std::unique_ptr<mt32_sequencer> mt32_sequencer::create(std::span<const std::uint8_t> driver_file,
                                                       const mt32_layout& layout, sound_scripts scripts,
                                                       midi_sink& synth, std::string& error) {
    auto s = std::make_unique<state>(synth);
    s->m = driver_image(driver_file, layout.data_paragraph, error);
    if (s->m.empty())
        return nullptr;
    s->layout = layout;
    s->scripts = std::move(scripts);
    s->voices.resize(layout.channels.size());
    return std::unique_ptr<mt32_sequencer>(new mt32_sequencer(std::move(s)));
}

void mt32_sequencer::init() {
    s_->upload();
    if (s_->layout.silences_after_upload)
        s_->silence();
}

void mt32_sequencer::play(int n, int argument) {
    if (n < 0 || static_cast<std::size_t>(n) >= s_->scripts.effects.size())
        return;
    s_->run(s_->scripts.effects[static_cast<std::size_t>(n)], {n, argument, 0});
}

void mt32_sequencer::stop() { s_->silence(); }
void mt32_sequencer::tick() { s_->tick(); }
int mt32_sequencer::ticks() const { return s_->ticks; }
std::span<const std::uint8_t> mt32_sequencer::image() const { return s_->m; }

} // namespace starspeed::audio
