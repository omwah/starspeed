#pragma once

#include <string_view>

namespace starspeed::audio {

class mt32_music_player;

/// The original game's timer calls its sound driver 70 times a second and drops one call in this
/// many, so that it runs at 60.
inline constexpr int frames_per_skip = 7;

/// An overridable sound driver: what the game calls to start tunes and sound
/// effects. The default does nothing; a driver for the original's AdLib
/// sequences, or one that plays samples, is registered over it.
class sound_driver {
public:
    virtual ~sound_driver() = default;
    /// Starts tune or effect `effect` (with a driver-specific argument).
    virtual void play(int effect, int argument = 0) = 0;
    /// Stops everything.
    virtual void stop() = 0;

    /// The player's choice: with music or effects off, a driver does not start those.
    virtual void set_enabled(bool music, bool effects) { (void)music, (void)effects; }
    /// Called once per simulation tick; sequencers step here.
    virtual void tick() = 0;
    /// Whether the closing tune that was started has played to its end (a game that waits for it
    /// polls this). A driver that plays nothing is always done.
    virtual bool closing_tune_done() const { return true; }
    /// Which device it drives (`"adlib"`, `"mt32"`), for a cue that plays one way on each; empty
    /// for none of them.
    virtual std::string_view device() const { return {}; }
    /// Where a cue's `mt32` source plays: the player of tunes of the MT-32 this device has, which
    /// keeps its own time by the audio rendered. Null for a device with none, which is every one but
    /// the MT-32 of a game with no original driver (the original drivers send to theirs themselves,
    /// stepped by the game's ticks, and a mod on an original game never has an `mt32` source
    /// played).
    virtual mt32_music_player* mt32_music() { return nullptr; }
};

/// The default driver: silence.
class silent_driver final : public sound_driver {
public:
    void play(int, int) override {}
    void stop() override {}
    void tick() override {}
};

} // namespace starspeed::audio
