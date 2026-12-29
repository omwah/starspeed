#include "games/lightspeed/lightspeed_sound.h"

#include "core/words.h"
#include "games/dos16/audio/embedded_sound.h"
#include "games/dos16/audio/sound_data.h"

namespace starspeed::games::lightspeed {

// The tables' places in the driver file and what each effect and beat callback does are the game's
// `sound.json` (read by games/dos16/audio/sound_data); they are positions in the player's own copy
// of the driver.
const sound_data::description& shipped_sound() {
    static const auto read =
        sound_data::parse(sound_data::embedded("lightspeed")).value_or(sound_data::description{});
    return read;
}
const sound_data::mt32_description& shipped_mt32_sound() {
    static const auto read = sound_data::parse_mt32(sound_data::embedded("lightspeed_mt32"))
                                 .value_or(sound_data::mt32_description{});
    return read;
}

audio::sequencer_layout sound_layout() {
    return shipped_sound().layout;
}
audio::sound_scripts sound_scripts() {
    return shipped_sound().scripts;
}

std::unique_ptr<audio::adlib_driver> make_sound_driver(const vfs::vfs& files,
                                                       audio::opl_synth& synth,
                                                       std::chrono::nanoseconds tick_period,
                                                       std::string& error) {
    auto file = files.read("asound.lt");
    if (!file) {
        error = core::tr("lightspeed_sound.no_sound_driver_games_files");
        return nullptr;
    }
    auto description = sound_data::for_game(files, shipped_sound());
    if (!description) {
        error = description.error().message;
        return nullptr;
    }
    return audio::adlib_driver::create(*file, description->layout, description->scripts, synth,
                                       tick_period, error);
}

audio::mt32_layout mt32_sound_layout() {
    return shipped_mt32_sound().layout;
}
audio::sound_scripts mt32_sound_scripts() {
    return shipped_mt32_sound().scripts;
}

std::unique_ptr<audio::mt32_driver> make_mt32_driver(const vfs::vfs& files, audio::midi_sink& synth,
                                                     std::chrono::nanoseconds tick_period,
                                                     std::string& error) {
    auto file = files.read("rsound.lt");
    if (!file) {
        error = core::tr("lightspeed_sound.no_mt_32_sound_driver");
        return nullptr;
    }
    auto description = sound_data::mt32_for_game(files, shipped_mt32_sound());
    if (!description) {
        error = description.error().message;
        return nullptr;
    }
    return audio::mt32_driver::create(*file, description->layout, description->scripts, synth,
                                      tick_period, error);
}

} // namespace starspeed::games::lightspeed
