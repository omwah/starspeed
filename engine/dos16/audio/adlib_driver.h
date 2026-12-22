#pragma once

#include "audio/sound_driver.h"
#include "dos16/audio/adlib_sequencer.h"
#include "dos16/audio/opl_synth.h"

#include <chrono>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace starspeed::audio {

/// The original's AdLib sound driver as a `sound_driver`: the sequencer drives an OPL2 synth, and
/// the game's own timer is imitated, since the sequencer is stepped by it.
///
/// The original clocks the driver from the frame interrupt, 70 times a second, skipping one in
/// seven so the game runs at 60 (the driver's ratio of 4 says it was meant for it). While a tune
/// has random-pitch voices the driver asks for a clock four times as fast, which moves those
/// voices only.
class adlib_driver final : public sound_driver {
public:
    /// `tick_period` is the time between calls of `tick`, which must be that of the frame
    /// interrupt (a seventieth of a second). Returns nullptr and says why in `error` if the driver
    /// file is not the one `layout` describes.
    static std::unique_ptr<adlib_driver>
    create(std::span<const std::uint8_t> driver_file, const sequencer_layout& layout,
           sound_scripts scripts, opl_synth& synth, std::chrono::nanoseconds tick_period,
           std::string& error);
    ~adlib_driver() override;

    void set_enabled(bool music, bool effects) override; ///< (which cue is which: `kind_of_cue`)

    void play(int effect, int argument = 0) override;
    void stop() override;
    void tick() override;
    std::string_view device() const override { return "adlib"; } ///< (for the cue map)
    bool closing_tune_done() const override;

    /// How many ticks of the driver there have been (ticks the game skips are not counted).
    int driver_ticks() const;

private:
    struct impl;
    explicit adlib_driver(std::unique_ptr<impl> i);
    std::unique_ptr<impl> i_;
};

} // namespace starspeed::audio
