#pragma once

#include "audio/audio_source.h"
#include "audio/sound_driver.h"

#include <memory>
#include <mutex>
#include <string_view>

namespace starspeed::audio {

/// A sound device: a driver, and the synthesiser it plays on.
struct sound_device {
    std::shared_ptr<audio_source> synth; ///< (the driver refers to it, so it lives as long)
    std::unique_ptr<sound_driver> driver;
};

/// One driver and audio source for the game and the platform to hold, over whichever device is in use. A device may be
/// put in its place at any time: the new one is silent until it is next told to play. Without a device everything is
/// silence.
///
/// `render` may be called from the audio thread; everything else from the game's.
class sound_switch final : public sound_driver, public audio_source {
public:
    void use(sound_device device);
    bool has_device() const { return device_.driver != nullptr; }

    void play(int effect, int argument = 0) override;
    void stop() override;
    void set_enabled(bool music, bool effects) override; ///< (kept for the devices to come)
    void tick() override;
    bool closing_tune_done() const override;
    std::string_view device() const override; ///< the device in use's
    mt32_music_player* mt32_music() override;  ///< the device in use's

    void render(std::span<std::int16_t> frames, int sample_rate) override;

private:
    sound_device device_;
    mutable std::mutex mutex_; ///< held while the synthesiser is changed or rendered from
    bool music_ = true, effects_ = true;
};

} // namespace starspeed::audio
