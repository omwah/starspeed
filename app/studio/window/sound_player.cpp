#include "studio/window/sound_player.h"

#include "studio/window/form_parts.h"
#include "studio/window/resource_picture.h"
#include "studio/window/strings.h"
#include "studio/window/theme.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <imgui.h>
#include <utility>

namespace starspeed::studio {

namespace {

/// The most sounds made ready at once: one no longer wanted cannot be stopped.
constexpr std::size_t most_decoded = 4;

/// In how many parts a sound's loudness is drawn.
constexpr std::size_t parts_drawn = 240;

bool ready(const std::future<core::result<audio::sample_clip>>& made) {
    return made.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

} // namespace

std::string length_said(double seconds) {
    char out[32];
    std::snprintf(out, sizeof out, "%d:%04.1f", static_cast<int>(seconds) / 60,
                  std::fmod(seconds, 60.0));
    return out;
}

/// Forgets the sounds no longer wanted that are ready by now.
void sound_player::reap() {
    std::erase_if(left_, ready);
}

/// Has the sound made ready, beside the window: a long tune takes a while.
void sound_player::ask(const std::string& id, const source& from) {
    if (coming_ && coming_->id == id)
        return;
    reap();
    if (left_.size() >= most_decoded)
        return; // (asked for again in the next frame)
    // (The one not wanted now is left to end by itself: letting go of it here would wait for it.)
    if (coming_)
        left_.push_back(std::move(coming_->made));
    const bool play = play_when_ready_;
    stop();
    play_when_ready_ = play;
    clip_.reset();
    loud_.clear();
    id_.clear();
    trouble_.clear();
    coming_ = decoding{
        id, std::async(std::launch::async, [make = from()]() -> core::result<audio::sample_clip> {
            try {
                return make();
            } catch (const std::exception& thrown) {
                return core::fail(core::errc::io, tr("assets.error.failed", {thrown.what()}));
            }
        })};
}

void sound_player::play(const std::string& id, const source& from) {
    if (id_ == id && clip_) {
        start();
        return;
    }
    play_when_ready_ = true;
    ask(id, from);
}

void sound_player::forget() {
    stop();
    if (coming_)
        left_.push_back(std::move(coming_->made));
    coming_.reset();
    clip_.reset();
    loud_.clear();
    id_.clear();
    trouble_.clear();
}

void sound_player::stop() {
    if (device_)
        SDL_DestroyAudioStream(device_);
    device_ = nullptr;
    play_when_ready_ = false;
}

/// Gives the device the sound from the frame `from` to its end.
void sound_player::put(std::uint64_t from) {
    const auto channels = static_cast<std::size_t>(clip_->channels);
    const auto frames = clip_->frames() - from;
    SDL_PutAudioStreamData(device_, clip_->samples.data() + from * channels,
                           static_cast<int>(frames * channels * sizeof(std::int16_t)));
    given_ += frames;
}

void sound_player::start() {
    stop();
    if (!clip_ || !heard_ || clip_->rate <= 0 || clip_->frames() == 0)
        return;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
        return;
    const SDL_AudioSpec spec{SDL_AUDIO_S16, clip_->channels, clip_->rate};
    device_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!device_)
        return;
    given_ = 0;
    SDL_SetAudioStreamGain(device_, static_cast<float>(how_.volume));
    put(0);
    if (!how_.loop)
        SDL_FlushAudioStream(device_);
    SDL_ResumeAudioStreamDevice(device_);
}

std::uint64_t sound_player::place() const {
    const auto left = static_cast<std::uint64_t>(std::max(SDL_GetAudioStreamQueued(device_), 0)) /
                      (sizeof(std::int16_t) * static_cast<std::size_t>(clip_->channels));
    const auto gone = given_ - std::min(given_, left), whole = clip_->frames();
    if (gone < whole)
        return gone;
    const auto start =
        std::min<std::uint64_t>(std::uint64_t{how_.loop_start_ms} * clip_->rate / 1000, whole - 1);
    return start + (gone - whole) % (whole - start);
}

double sound_player::seconds(const std::string& id) const {
    return clip_ && id_ == id && clip_->rate > 0
               ? static_cast<double>(clip_->frames()) / clip_->rate
               : 0;
}

const std::string& sound_player::trouble(const std::string& id) const {
    static const std::string none;
    return id_ == id ? trouble_ : none;
}

void sound_player::draw(const std::string& id, const source& from, const manner& how, float width,
                        float height, bool at_once) {
    reap();
    if (id_ != id)
        ask(id, from);
    if (coming_ && coming_->id == id && (at_once || ready(coming_->made))) {
        auto made = std::exchange(coming_, std::nullopt)->made.get();
        const bool play = std::exchange(play_when_ready_, false);
        id_ = id;
        how_ = how;
        if (made) {
            clip_ = std::move(*made);
            loud_ = loudness(*clip_, parts_drawn);
            if (play && !at_once)
                start();
        } else {
            trouble_ = made.error().message;
        }
    }
    if (id_ == id && !trouble_.empty()) {
        dim(trouble_);
        return;
    }
    if (id_ != id || !clip_) {
        dim(tr("assets.sound_coming"));
        return;
    }
    // (What is changed while it plays is heard at once; where it starts again, from there on.)
    if (device_ && how.loop != how_.loop)
        stop();
    how_ = how;
    const double whole = seconds(id);
    double at = 0;
    if (device_) {
        SDL_SetAudioStreamGain(device_, static_cast<float>(how_.volume));
        const auto rate = static_cast<std::uint64_t>(clip_->rate);
        const auto queued = [&] {
            return static_cast<std::uint64_t>(std::max(SDL_GetAudioStreamQueued(device_), 0)) /
                   (sizeof(std::int16_t) * static_cast<std::size_t>(clip_->channels));
        };
        if (how_.loop) {
            const auto start =
                std::min<std::uint64_t>(how_.loop_start_ms * rate / 1000, clip_->frames() - 1);
            // (Half a second ahead; a very short loop many times over.)
            for (int more = 0; more < 200 && queued() < rate / 2; ++more)
                put(start);
        }
        at = static_cast<double>(place()) / clip_->rate;
        if (queued() == 0)
            stop();
    }
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 size(width, height);
    ImGui::Dummy(size);
    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->AddRectFilled(corner, ImVec2(corner.x + size.x, corner.y + size.y), colour::back, px(4));
    const float step = size.x / static_cast<float>(loud_.size()), middle = corner.y + size.y / 2;
    const auto count = static_cast<double>(loud_.size());
    for (std::size_t i = 0; i < loud_.size(); ++i) {
        const float x = corner.x + step * (static_cast<float>(i) + .5f);
        const float half =
            std::max(loud_[i] * static_cast<float>(how_.volume) * size.y * .46f, .5f);
        const bool gone = device_ && static_cast<double>(i) < at / whole * count;
        d->AddLine(ImVec2(x, middle - half), ImVec2(x, middle + half),
                   gone ? colour::cream : colour::sound, std::max(step * .7f, 1.0f));
    }
    if (how_.loop && whole > 0) {
        const float x = corner.x + size.x * static_cast<float>(
                                                std::min(how_.loop_start_ms / 1000.0 / whole, 1.0));
        d->AddLine(ImVec2(x, corner.y), ImVec2(x, corner.y + size.y), colour::amber, px(2));
    }
    if (ImGui::Button(tr(device_ ? "assets.stop" : "assets.play").c_str())) {
        if (device_)
            stop();
        else
            start();
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(
        tr("assets.sound_at", {length_said(std::max(at, 0.0)), length_said(whole)}).c_str());
}

} // namespace starspeed::studio
