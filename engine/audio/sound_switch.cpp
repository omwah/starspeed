#include "audio/sound_switch.h"

#include <algorithm>
#include <utility>

namespace starspeed::audio {

void sound_switch::use(sound_device device) {
    if (device.driver)
        device.driver->set_enabled(music_, effects_);
    sound_device old;
    {
        std::lock_guard lock(mutex_);
        old = std::exchange(device_, std::move(device));
    }
    old.driver.reset(); // (before its synthesiser)
}

void sound_switch::play(int effect, int argument) {
    if (device_.driver)
        device_.driver->play(effect, argument);
}

void sound_switch::stop() {
    if (device_.driver)
        device_.driver->stop();
}

void sound_switch::set_enabled(bool music, bool effects) {
    music_ = music, effects_ = effects;
    if (device_.driver)
        device_.driver->set_enabled(music, effects);
}

void sound_switch::tick() {
    if (device_.driver)
        device_.driver->tick();
}

bool sound_switch::closing_tune_done() const {
    return !device_.driver || device_.driver->closing_tune_done();
}

std::string_view sound_switch::device() const {
    return device_.driver ? device_.driver->device() : std::string_view();
}

mt32_music_player* sound_switch::mt32_music() {
    return device_.driver ? device_.driver->mt32_music() : nullptr;
}

void sound_switch::render(std::span<std::int16_t> frames, int sample_rate) {
    std::lock_guard lock(mutex_);
    if (device_.synth)
        device_.synth->render(frames, sample_rate);
    else
        std::fill(frames.begin(), frames.end(), std::int16_t{0});
}

} // namespace starspeed::audio
