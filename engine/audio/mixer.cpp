#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace starspeed::audio {

namespace {

/// A volume as a whole-number gain, 65536 for full.
std::int64_t gain_of(double volume) {
    return static_cast<std::int64_t>(std::lround(std::clamp(volume, 0.0, 1.0) * 65536.0));
}

/// The sample of channel `channel` (0 left, 1 right) at frame `frame`: a mono clip is heard on
/// both.
std::int32_t sample_at(const sample_clip& clip, std::size_t frame, int channel) {
    const auto c = static_cast<std::size_t>(clip.channels);
    return clip.samples[frame * c + (clip.channels > 1 ? static_cast<std::size_t>(channel) : 0)];
}

} // namespace

void mixer::play_music(std::shared_ptr<const sample_clip> clip, const voice_settings& how) {
    std::lock_guard lock(mutex_);
    music_ = {};
    if (!clip || clip->frames() == 0 || !music_on_)
        return;
    music_.clip = std::move(clip);
    music_.how = how;
    music_.started = next_++;
}

bool mixer::play_effect(std::shared_ptr<const sample_clip> clip, const voice_settings& how) {
    return play_effect_voice(std::move(clip), how) != 0;
}

voice_id mixer::play_effect_voice(std::shared_ptr<const sample_clip> clip,
                                  const voice_settings& how) {
    std::lock_guard lock(mutex_);
    if (!clip || clip->frames() == 0 || !effects_on_)
        return 0;
    voice* chosen = nullptr;
    for (auto& v : effects_)
        if (!v.active()) {
            chosen = &v;
            break;
        }
    if (!chosen) {
        for (auto& v : effects_)
            if (!chosen || v.how.priority < chosen->how.priority ||
                (v.how.priority == chosen->how.priority && v.started < chosen->started))
                chosen = &v;
        if (chosen->how.priority >= how.priority)
            return 0;
    }
    *chosen = {};
    chosen->clip = std::move(clip);
    chosen->how = how;
    chosen->started = next_++;
    return chosen->started + 1;
}

void mixer::stop_effect(voice_id id, double seconds) {
    std::lock_guard lock(mutex_);
    if (id == 0)
        return;
    for (auto& v : effects_) {
        if (!v.active() || v.started + 1 != id)
            continue;
        if (seconds <= 0)
            v = {};
        else if (v.fade_seconds <= 0) // (a fade under way goes on as it was)
            v.fade_seconds = seconds, v.fade_left = -1;
        return;
    }
}

bool mixer::effect_playing(voice_id id) const {
    std::lock_guard lock(mutex_);
    return id != 0 && std::any_of(effects_.begin(), effects_.end(), [id](const voice& v) {
               return v.active() && v.started + 1 == id;
           });
}

void mixer::stop_music() {
    std::lock_guard lock(mutex_);
    music_ = {};
}

void mixer::fade_music(double seconds) {
    std::lock_guard lock(mutex_);
    if (!music_.active())
        return;
    if (seconds <= 0) {
        music_ = {};
        return;
    }
    if (music_.fade_seconds > 0)
        return; // (a fade under way goes on as it was: it does not start again from full)
    music_.fade_seconds = seconds;
    music_.fade_left = -1;
}

void mixer::stop_all() {
    std::lock_guard lock(mutex_);
    music_ = {};
    for (auto& v : effects_)
        if (v.fade_seconds <= 0)
            v = {};
}

bool mixer::play_ambience(std::shared_ptr<const sample_clip> clip, const voice_settings& how) {
    if (!clip || clip->frames() == 0)
        return false;
    std::lock_guard lock(mutex_);
    if (!effects_on_)
        return false;
    // (A free place; with all of them fading out, the one nearest its end.)
    auto* into = &beds_.front();
    for (auto& v : beds_) {
        if (!v.active()) {
            into = &v;
            break;
        }
        if (v.fade_left >= 0 && (into->fade_left < 0 || v.fade_left < into->fade_left))
            into = &v;
    }
    for (auto& v : beds_)
        if (&v != into && v.active() && v.fade_seconds <= 0)
            v = {};
    *into = {};
    into->clip = std::move(clip);
    into->how = how;
    return true;
}

void mixer::stop_ambience(double seconds) {
    std::lock_guard lock(mutex_);
    for (auto& v : beds_) {
        if (seconds <= 0)
            v = {};
        else if (v.active() && v.fade_seconds <= 0)
            v.fade_seconds = seconds, v.fade_left = -1;
    }
}

bool mixer::ambience_playing() const {
    std::lock_guard lock(mutex_);
    return std::any_of(beds_.begin(), beds_.end(),
                       [](const voice& v) { return v.active() && v.fade_seconds <= 0; });
}

void mixer::set_enabled(bool music, bool effects) {
    std::lock_guard lock(mutex_);
    music_on_ = music, effects_on_ = effects;
    if (!music)
        music_ = {};
    if (!effects) {
        for (auto& v : effects_)
            v = {};
        for (auto& v : beds_)
            v = {};
    }
}

bool mixer::music_playing() const {
    std::lock_guard lock(mutex_);
    return music_.active();
}

int mixer::effects_playing() const {
    std::lock_guard lock(mutex_);
    return static_cast<int>(
        std::count_if(effects_.begin(), effects_.end(), [](const voice& v) { return v.active(); }));
}

bool mixer::mix(voice& v, std::span<std::int16_t> frames, int sample_rate) {
    const auto& clip = *v.clip;
    const std::uint64_t length = clip.frames();
    const std::uint64_t loop_start = std::min<std::uint64_t>(v.how.loop_start, length - 1);
    const std::uint64_t step =
        (static_cast<std::uint64_t>(clip.rate) << 32) / static_cast<std::uint64_t>(sample_rate);
    const std::int64_t gain = gain_of(v.how.volume);
    if (v.fade_seconds > 0 && v.fade_left < 0) {
        v.fade_length = std::max<std::int64_t>(1, std::llround(v.fade_seconds * sample_rate));
        v.fade_left = v.fade_length;
    }
    const std::int64_t rise =
        v.how.fade_in > 0 ? std::max<std::int64_t>(1, std::llround(v.how.fade_in * sample_rate)) : 0;
    for (std::size_t out = 0; out + 1 < frames.size(); out += 2) {
        std::uint64_t at = v.position >> 32;
        if (at >= length) {
            if (!v.how.loop)
                return false;
            v.position = (loop_start << 32) + (v.position & 0xFFFFFFFFu) + ((at - length) << 32);
            at = v.position >> 32;
            if (at >= length) // (a step longer than the loop)
                v.position = loop_start << 32, at = loop_start;
        }
        const std::uint64_t next = at + 1 < length ? at + 1 : (v.how.loop ? loop_start : at);
        const auto part = static_cast<std::int64_t>(v.position & 0xFFFFFFFFu);
        std::int64_t fade = 65536;
        if (v.fade_left >= 0) {
            if (v.fade_left == 0)
                return false;
            fade = (v.fade_left * 65536) / v.fade_length;
            --v.fade_left;
        }
        if (v.risen < rise)
            fade = fade * v.risen++ / rise;
        for (int channel = 0; channel < 2; ++channel) {
            const std::int64_t a = sample_at(clip, at, channel);
            const std::int64_t b = sample_at(clip, next, channel);
            std::int64_t s = a + (((b - a) * part) >> 32);
            s = (s * gain) >> 16;
            s = (s * fade) >> 16;
            auto& into = frames[out + static_cast<std::size_t>(channel)];
            into = static_cast<std::int16_t>(std::clamp<std::int64_t>(into + s, -32768, 32767));
        }
        v.position += step;
    }
    // (One that has played its last frame lets go of its clip now, not at the next render.)
    return v.how.loop || (v.position >> 32) < length;
}

void mixer::render(std::span<std::int16_t> frames, int sample_rate) {
    if (under_)
        under_->render(frames, sample_rate);
    else
        std::fill(frames.begin(), frames.end(), std::int16_t{0});
    if (sample_rate <= 0)
        return;
    std::lock_guard lock(mutex_);
    if (music_.active() && !mix(music_, frames, sample_rate))
        music_.clip.reset(); // (the clip is held elsewhere too: nothing is freed here)
    for (auto& v : effects_)
        if (v.active() && !mix(v, frames, sample_rate))
            v.clip.reset();
    for (auto& v : beds_)
        if (v.active() && !mix(v, frames, sample_rate))
            v.clip.reset();
}

} // namespace starspeed::audio
