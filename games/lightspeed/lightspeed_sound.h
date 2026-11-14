#pragma once

#include "audio/adlib_sequencer.h"

namespace starspeed::games::lightspeed {

/// Where the tables are in Lightspeed's AdLib driver file (`ASOUND.LT`), and what each of its
/// sixty-two effects and forty-two beat callbacks does. These are positions in the user's own copy
/// of the driver, which holds the music itself.
audio::sequencer_layout sound_layout();
audio::sound_scripts sound_scripts();

} // namespace starspeed::games::lightspeed
