#pragma once

#include "dos16/audio/adlib_driver.h"
#include "dos16/audio/adlib_sequencer.h"
#include "dos16/audio/mt32_driver.h"
#include "games/dos16/audio/sound_data.h"
#include "vfs/vfs.h"

#include <chrono>
#include <memory>
#include <string>

namespace starspeed::games::hyperspeed {

/// Where the tables are in Hyperspeed's AdLib driver file (`ASOUND.LT`), and what each of its
/// seventy-five effects and sixty-seven beat callbacks does. These are positions in the user's
/// own copy of the driver, which holds the music itself.
const sound_data::description& shipped_sound();
const sound_data::mt32_description& shipped_mt32_sound();

audio::sequencer_layout sound_layout();
audio::sound_scripts sound_scripts();

/// The game's AdLib driver, made from the driver file in the game's files. Returns nullptr and says
/// why in `error` if the file is missing or is not Hyperspeed's.
std::unique_ptr<audio::adlib_driver> make_sound_driver(const vfs::vfs& files, audio::opl_synth& synth,
                                                       std::chrono::nanoseconds tick_period,
                                                       std::string& error);

/// Where the tables are in the game's MT-32 driver file (rsound.lt), and what its effects and beat callbacks do.
audio::mt32_layout mt32_sound_layout();
audio::sound_scripts mt32_sound_scripts();

/// The game's MT-32 driver, made from the driver file in `files`, sending to `synth`.
std::unique_ptr<audio::mt32_driver> make_mt32_driver(const vfs::vfs& files, audio::midi_sink& synth,
                                                     std::chrono::nanoseconds tick_period, std::string& error);

} // namespace starspeed::games::hyperspeed
