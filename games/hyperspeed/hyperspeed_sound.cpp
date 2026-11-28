#include "games/hyperspeed/hyperspeed_sound.h"

#include "games/common/audio/sound_data.h"

namespace starspeed::games::hyperspeed {

// The tables' places in the driver file and what each effect and beat callback does are the game's `sound.json`
// (read by games/common/audio/sound_data); they are positions in the player's own copy of the driver.
audio::sequencer_layout sound_layout() { return sound_data::shipped("hyperspeed").layout; }
audio::sound_scripts sound_scripts() { return sound_data::shipped("hyperspeed").scripts; }

std::unique_ptr<audio::adlib_driver> make_sound_driver(const vfs::vfs& files, audio::opl_synth& synth,
                                                       std::chrono::nanoseconds tick_period,
                                                       std::string& error) {
    auto file = files.read("asound.lt");
    if (!file) {
        error = "no sound driver in the game's files (asound.lt)";
        return nullptr;
    }
    auto description = sound_data::for_game(files, "hyperspeed");
    if (!description) {
        error = description.error().message;
        return nullptr;
    }
    return audio::adlib_driver::create(*file, description->layout, description->scripts, synth, tick_period, error);
}

audio::mt32_layout mt32_sound_layout() { return sound_data::shipped_mt32("hyperspeed").layout; }
audio::sound_scripts mt32_sound_scripts() { return sound_data::shipped_mt32("hyperspeed").scripts; }

std::unique_ptr<audio::mt32_driver> make_mt32_driver(const vfs::vfs& files, audio::midi_sink& synth,
                                                     std::chrono::nanoseconds tick_period, std::string& error) {
    auto file = files.read("rsound.lt");
    if (!file) {
        error = "no MT-32 sound driver in the game's files (rsound.lt)";
        return nullptr;
    }
    auto description = sound_data::mt32_for_game(files, "hyperspeed");
    if (!description) {
        error = description.error().message;
        return nullptr;
    }
    return audio::mt32_driver::create(*file, description->layout, description->scripts, synth, tick_period, error);
}

} // namespace starspeed::games::hyperspeed
