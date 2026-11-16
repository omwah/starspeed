#pragma once

#include "audio/adlib_sequencer.h"

#include <utility>
#include <vector>

/// The small pieces both games' sound scripts are written in. The two AdLib drivers are one
/// program with different music, so most of what an effect or a beat does is the same step with
/// other numbers.
namespace starspeed::games::sound_ops {

using audio::script;
using audio::script_op;
using K = script_op::kind;
namespace field = audio::voice_field;

// The seven voices, as the effects name them.
inline script_op start(int voice, int seq, int loop = 0) {
    script_op o;
    o.what = K::start;
    o.voice = voice, o.seq = seq, o.loop = loop;
    return o;
}
// A start whose restart point is whatever the frame tick leaves behind (the closing tunes' beats).
inline script_op start_ax(int voice, int seq) {
    script_op o = start(voice, seq);
    o.loop_from_tick = true;
    return o;
}
// A start that only happens if the voice has stopped.
inline script_op start_if_idle(int voice, int seq, int loop = 0) {
    script_op o = start(voice, seq, loop);
    o.only_if_idle = true;
    return o;
}
inline script_op op(K what, int a = 0) {
    script_op o;
    o.what = what;
    o.a = a;
    return o;
}
inline script_op tune(int period) { return op(K::tune, period); }
inline script_op schedule(int callback) { return op(K::schedule, callback); }
inline script_op laser(int instrument) { return op(K::laser, instrument); }
inline script_op byte_of(int voice, int f, int value) {
    script_op o;
    o.what = K::voice_byte;
    o.voice = voice, o.field = f, o.value = value;
    return o;
}
inline script_op volume(int voice, int value) { return byte_of(voice, field::volume, value); }
inline script_op detune(int voice, int value) { return byte_of(voice, field::detune, value); }
inline script_op jump(int voice, int seq) {
    script_op o;
    o.what = K::jump;
    o.voice = voice, o.seq = seq;
    return o;
}
inline script_op rebase(int voice, int seq) {
    script_op o;
    o.what = K::rebase;
    o.voice = voice, o.seq = seq;
    return o;
}
inline script_op stop_if_playing(int voice, int seq, bool must_be_playing) {
    script_op o;
    o.what = K::stop_if_playing;
    o.voice = voice, o.seq = seq, o.require_playing = must_be_playing;
    return o;
}
inline script_op patch(int at, int value) {
    script_op o;
    o.what = K::patch;
    o.seq = at, o.value = value;
    return o;
}
inline script_op if_variant(int which, script then, script otherwise = {}) {
    script_op o;
    o.what = K::if_variant;
    o.a = which;
    o.then = std::move(then);
    o.otherwise = std::move(otherwise);
    return o;
}
inline script volumes(int a, int b, int c, int d) {
    return {volume(0, a), volume(1, b), volume(2, c), volume(3, d)};
}
inline script join(script a, const script& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

/// The beat callbacks 0..33, which the two games share. The tunes they name lie further on in
/// Hyperspeed's driver by a fixed distance, `tune_shift`; `silence` is the one-rest sequence.
inline void shared_callbacks(std::vector<script>& c, int tune_shift, int silence) {
    auto at = [&](int seq) { return seq + tune_shift; };
    // The arrangements of the forty-first tune, which a beat moves the voices between.
    auto arrange_41 = [&] {
        return script{rebase(0, at(0x27A6)), rebase(1, at(0x2816)), rebase(2, at(0x2880))};
    };
    // The forty-second tune is retuned by changing its notes in place: a half-step up or down.
    auto retune_42 = [&](bool up) {
        const int d = up ? 1 : 0;
        script s;
        for (int p : {0x20A8, 0x20C6, 0x20C8, 0x20CA})
            s.push_back(patch(at(p), 0x2F + d));
        for (int p : {0x209E, 0x20A0, 0x20B0, 0x20B4, 0x20D8, 0x20DC, 0x20E2, 0x20E6})
            s.push_back(patch(at(p), 0x2A + d));
        s.push_back(patch(at(0x20DA), 0x36 + d));
        s.push_back(patch(at(0x20B2), 0x29 + d));
        s.push_back(patch(at(0x20E4), 0x29 + d));
        for (int p : {0x2102, 0x210A, 0x210E, 0x2112, 0x213C, 0x213E, 0x2142, 0x2146})
            s.push_back(patch(at(p), 0x2A + d));
        for (int p : {0x210C, 0x2110, 0x2140, 0x2144})
            s.push_back(patch(at(p), 0x29 + d));
        for (int p : {0x2184, 0x2188})
            s.push_back(patch(at(p), 0x23 + d));
        for (int p : {0x2178, 0x217A, 0x217C})
            s.push_back(patch(at(p), 0x1E + d));
        return s;
    };
    if (c.size() < 34)
        c.resize(34);
    c[0] = volumes(0x3C, 0x00, 0x28, 0x00);
    c[1] = {if_variant(1, volumes(0x3C, 0x00, 0x2A, 0x29), volumes(0x00, 0x3D, 0x2F, 0x2C))};
    c[2] = join(volumes(0x33, 0x34, 0x37, 0x00), {volume(4, 0)});
    c[3] = {if_variant(1, join(volumes(0x33, 0x34, 0x37, 0x00), {volume(4, 0)}),
                       {if_variant(2, join(volumes(0x31, 0x32, 0x35, 0x00), {volume(4, 0x30)}),
                                   join(volumes(0x31, 0x32, 0x35, 0x33), {volume(4, 0)}))})};
    c[4] = {volume(2, 0x00)};
    c[5] = {volume(2, 0x2D)};
    c[6] = {volume(0, 0x00)};
    c[7] = {volume(0, 0x36)};
    c[8] = {volume(2, 0x00)};
    c[9] = {volume(2, 0x37)};
    c[10] = {volume(1, 0x23), volume(2, 0x00), volume(3, 0x00)};
    c[11] = {volume(1, 0x2E), volume(2, 0x2A), volume(3, 0x24)};
    c[12] = {start(2, at(0x1DB8)), start(3, at(0x1DF2))};
    c[13] = {jump(2, silence), byte_of(2, field::pitch_slide, 0), jump(3, silence),
             byte_of(3, field::pitch_slide, 0)};
    c[14] = {start(0, at(0x1E2C), at(0x1E34)), start(1, at(0x1E6A), at(0x1E72))};
    c[15] = {jump(0, silence), jump(1, silence)};
    c[16] = {volume(4, 0x00)};
    c[17] = {volume(4, 0x2D)};
    c[20] = {volume(0, 0x00), volume(3, 0x00)};
    c[21] = {if_variant(1, {volume(0, 0x00)}, {volume(0, 0x2D)}), volume(3, 0x2D)};
    c[22] = arrange_41();
    c[23] = {if_variant(2, {rebase(0, at(0x269E)), rebase(1, at(0x270E)), rebase(2, at(0x2778))},
                        arrange_41())};
    c[24] = retune_42(true);
    c[25] = retune_42(false);
    c[26] = {stop_if_playing(0, at(0x25C4), false), start(0, at(0x25C4)), start(1, at(0x25D2)),
             start(2, at(0x25E0))};
    c[27] = {stop_if_playing(0, at(0x2608), true), start(0, at(0x2608)), start(1, at(0x265C)),
             start(2, at(0x266E))};
    c[30] = {volume(0, 0x30), volume(2, 0x30), volume(1, 0x30)};
    c[31] = {volume(0, 0x00), volume(2, 0x00), if_variant(1, {volume(1, 0x32)}, {volume(1, 0x37)})};
    const script tight = {byte_of(0, field::pitch_slide, 0x00), volume(0, 0x34),
                          byte_of(1, field::pitch_slide, 0x00), volume(1, 0x34)};
    const script loose = {byte_of(0, field::pitch_slide, 0x0D), volume(0, 0x37),
                          byte_of(1, field::pitch_slide, 0x0D), volume(1, 0x37)};
    c[32] = tight;
    c[33] = {if_variant(1, tight, loose)};
}

} // namespace starspeed::games::sound_ops
