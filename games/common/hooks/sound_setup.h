#pragma once
/// The sound of a game: the drivers made from the files of the player's copy. Each game's module
/// brings its own. Experimental.
#include "audio/midi_sink.h"
#include "audio/sound_driver.h"
#include "games/common/hooks/host_view.h"

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::audio {
class opl_synth; // (the original games' synthesiser, made on their side)
} // namespace starspeed::audio

namespace starspeed::games::hooks {

class sound_setup {
public:
    virtual ~sound_setup() = default;
    /// The AdLib driver (an `audio::adlib_driver` of the original games' side), playing on `synth`;
    /// null, with why in `error`, when it cannot be made.
    virtual std::unique_ptr<audio::sound_driver> adlib(host_view& host, audio::opl_synth& synth,
                                                       std::chrono::nanoseconds tick_period,
                                                       std::string& error) = 0;
    /// Whether the files hold what the MT-32 driver is made from.
    virtual bool has_mt32_driver(host_view& host) = 0;
    /// The MT-32 driver (an `audio::mt32_driver` of the original games' side), sending to `synth`;
    /// null, with why in `error`, when it cannot be made.
    virtual std::unique_ptr<audio::sound_driver> mt32(host_view& host, audio::midi_sink& synth,
                                                      std::chrono::nanoseconds tick_period,
                                                      std::string& error) = 0;
    /// The sound played as soon as there is a device, if any (a tune under the opening).
    virtual std::optional<std::string_view> startup_cue(host_view& host) = 0;
};

} // namespace starspeed::games::hooks
