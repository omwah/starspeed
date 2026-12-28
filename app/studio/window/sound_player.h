#pragma once
// A sound as the window has it heard: made ready beside the window, drawn as its loudness from end
// to end with a button that plays it, and played as loud as it is in the game, once or again and
// again. Without a window on show nothing is played.

#include "audio/mixer.h"
#include "core/error.h"

#include <SDL3/SDL_audio.h>
#include <cstdint>
#include <functional>
#include <future>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

/// `seconds` as minutes and seconds: "0:04.2".
std::string length_said(double seconds);

class sound_player {
public:
    /// Makes the sound, on a thread of its own.
    using maker = std::function<core::result<audio::sample_clip>()>;
    /// Gives a `maker`: asked on the window's own thread, and only where the sound is to be made.
    using source = std::function<maker()>;
    /// How it is played.
    struct manner {
        double volume = 1;
        bool loop = false; ///< from its end on again from `loop_start_ms`
        std::uint32_t loop_start_ms = 0;
    };

    /// `heard`: whether anything is played at all.
    explicit sound_player(bool heard) : heard_(heard) {}
    ~sound_player() { stop(); }
    sound_player(const sound_player&) = delete;
    sound_player& operator=(const sound_player&) = delete;

    /// Has the sound `id` made ready and played then, or plays it where it is ready. (One that
    /// could not be made is tried again.)
    void play(const std::string& id, const source& from);
    void stop();
    /// Forgets what is ready: what it was made from may be another now.
    void forget();
    /// Draws the sound `id`, `width` wide and `height` high (as the interface's size has them),
    /// with its button. `at_once`: it is waited for, for a picture of the window.
    void draw(const std::string& id, const source& from, const manner& how, float width,
              float height, bool at_once);

    /// How long the sound `id` is, in seconds (0: it is not ready).
    double seconds(const std::string& id) const;
    /// Why the sound `id` cannot be heard (empty: it can, or it is still made ready).
    const std::string& trouble(const std::string& id) const;
    bool playing() const { return device_ != nullptr; }

private:
    struct decoding {
        std::string id;
        std::future<core::result<audio::sample_clip>> made;
    };

    void reap();
    void ask(const std::string& id, const source& from);
    void start();
    void put(std::uint64_t from);
    /// The frame that is heard now.
    std::uint64_t place() const;

    bool heard_;
    std::optional<decoding> coming_;
    std::vector<std::future<core::result<audio::sample_clip>>> left_; ///< made for nothing now
    std::string id_, trouble_;
    std::optional<audio::sample_clip> clip_;
    std::vector<float> loud_;
    bool play_when_ready_ = false;
    manner how_;
    SDL_AudioStream* device_ = nullptr;
    std::uint64_t given_ = 0; ///< how many frames the device was given since the sound began
};

} // namespace starspeed::studio
