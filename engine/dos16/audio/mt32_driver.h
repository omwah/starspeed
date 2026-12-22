#pragma once

#include "audio/sound_driver.h"
#include "dos16/audio/mt32_sequencer.h"

#include <chrono>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace starspeed::audio {

/// The original's Roland MT-32 sound driver as a `sound_driver`: the sequencer sends MIDI to a
/// synthesiser, stepped by the game's own timer as the AdLib driver is.
///
/// The original does not wait for the closing tune on this synthesiser, so it is "done" at once.
class mt32_driver final : public sound_driver {
public:
    /// `tick_period` is the time between calls of `tick`, which must be that of the frame
    /// interrupt (a seventieth of a second). Uploads the game's sounds to `synth`. Returns nullptr
    /// and says why in `error` if the driver file is not the one `layout` describes.
    static std::unique_ptr<mt32_driver> create(std::span<const std::uint8_t> driver_file,
                                               const mt32_layout& layout, sound_scripts scripts,
                                               midi_sink& synth, std::chrono::nanoseconds tick_period,
                                               std::string& error);
    ~mt32_driver() override;

    void set_enabled(bool music, bool effects) override; ///< (which cue is which: `kind`)

    /// What effect `n` is to the player's settings.
    static cue_kind kind(const sound_scripts& scripts, const mt32_layout& layout, int effect);

    void play(int effect, int argument = 0) override;
    void stop() override;
    void tick() override;
    std::string_view device() const override { return "mt32"; } ///< (for the cue map)

    /// How many effects (tunes and sounds) the driver has.
    int effects() const;
    /// How many ticks of the driver there have been (ticks the game skips are not counted).
    int driver_ticks() const;

private:
    struct impl;
    explicit mt32_driver(std::unique_ptr<impl> i);
    std::unique_ptr<impl> i_;
};

} // namespace starspeed::audio
