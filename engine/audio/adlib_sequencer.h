#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace starspeed::audio {

/// Where the sequencer writes: the registers of an OPL2.
class opl_port {
public:
    virtual ~opl_port() = default;
    virtual void write(std::uint8_t reg, std::uint8_t value) = 0;
};

/// Where the sequencer's tables are in the data image of the driver file (the AdLib driver the
/// original games load: its data segment holds the instrument bank, the note table, the
/// channel-to-operator tables and every tune). Offsets are into that image.
struct sequencer_layout {
    /// The paragraph at which the data segment starts in the driver's loaded image, which the file
    /// states at byte 0x2A of the image (this tells the drivers of the two games apart).
    std::uint16_t data_paragraph = 0;
    std::uint16_t instruments = 0;         ///< the first instrument; each is 0x2C bytes
    std::uint16_t channel_operators = 0;   ///< per channel two signed bytes: its two operators
    std::uint16_t operator_registers = 0;  ///< per operator: its register offset on the chip
    std::uint16_t note_frequencies = 0;    ///< twelve words: the chip's F-number for each semitone
    std::uint16_t level_registers = 0;     ///< per channel: the register of its carrier's level
    std::uint16_t rhythm_flags = 0;        ///< three bytes: depth bits and the rhythm switch
    std::uint16_t random_seed = 0;         ///< a word: the generator the F6 command draws from
    std::uint16_t vibrato_seed = 0;        ///< a word: the generator of the random-pitch voices
    std::uint16_t sweep_frequency = 0;     ///< a word: where the sweep of the laser sounds starts
    std::uint16_t silence = 0;             ///< a sequence of one rest, which stops a voice
    int effects = 0;                       ///< how many effects (tunes and sounds) there are
};

/// A step of what an effect, or a beat's callback, does.
///
/// The original drives its tunes from code that starts a sequence on each of the voices a tune uses
/// and, at a beat, changes their volumes, restarts or retunes them. Here that is data: a script is
/// a list of these.
struct script_op {
    enum class kind {
        reset,          ///< silence the chip and the sequencer (effect 0)
        silence_all,    ///< every voice jumps to the one-rest sequence
        tune,           ///< a tune begins: its beat is `a` ticks (`a` = 1 when it has no beat of its own)
        start,          ///< voice `voice` starts the sequence at `seq`, restarting at `loop`
        stop_if_playing,///< the rest of the script is skipped if `voice` plays the sequence `seq`
        voice_byte,     ///< the byte `field` of voice `voice` is made `value`
        jump,           ///< voice `voice` carries on from `seq`
        laser,          ///< a sweeping effect on the last channel, with instrument `a`
        laser_if_idle,  ///< as `laser`, unless one is going
        sweep,          ///< sets the step of the sweep to `a` (0 ends it)
        end_sweep,      ///< ends the sweep and lets the note go
        variant,        ///< the tune carries on in another arrangement at the next beat (`argument`)
        schedule,       ///< at the next beat, run callback `a`
        closing,        ///< marks the tune as one that ends the game's music
        rebase,         ///< voice `voice` moves to the arrangement `seq`, keeping its place
        patch,          ///< the byte at `seq` of the image is made `value`
        if_variant,     ///< runs `then` if the variant chosen is `a`, `otherwise` if not
        // The MT-32 driver's: an engine drone on a channel of its own, whose pitch `sweep` moves.
        drone,          ///< starts the drone with instrument `a`
        drone_off,
        if_drone_idle,  ///< runs `then` unless the drone is sounding
    };
    kind what = kind::reset;
    int voice = 0;
    int field = 0;
    int a = 0;
    int seq = 0;
    int loop = 0;
    int value = 0;
    bool require_playing = false; ///< (stop_if_playing) only counts if the voice is playing
    bool loop_from_tick = false;  ///< (start) the restart point is what the tick leaves in AX
    bool only_if_idle = false;    ///< (start) only when the voice is not playing
    std::vector<script_op> then;
    std::vector<script_op> otherwise;
};

using script = std::vector<script_op>;

/// The effects and callbacks of one driver.
struct sound_scripts {
    std::vector<script> effects;   ///< by effect number
    std::vector<script> callbacks; ///< by callback number
};

/// A voice's record fields a script may set (`script_op::field`).
namespace voice_field {
inline constexpr int pitch_slide = 1;
inline constexpr int volume = 5;
inline constexpr int detune = 0x18;
} // namespace voice_field

/// What an effect number is to the player's settings: music (a tune, or what carries one on), a sound effect, or a
/// control (silencing and the like), which is always obeyed.
enum class cue_kind { music, effect, control };
cue_kind kind_of_cue(const sound_scripts& scripts, const sequencer_layout& layout, int effect);
/// The same, given only the sequence of one rest, which stops a voice, and how many voices it takes
/// to tell a tune that has no beat of its own from a sound effect.
cue_kind kind_of_cue(const sound_scripts& scripts, std::uint16_t silence, int effect, int tune_voices);

/// What one of the sequencer's voices is doing, for tools that follow the music.
struct voice_report {
    bool playing = false; ///< its sequence goes on
    unsigned notes = 0; ///< how many notes (rests apart) it has begun since the sequencer was made
    std::uint8_t note = 0; ///< the last note of its sequence
    std::uint8_t instrument = 0;
    std::uint8_t level = 0; ///< how loud: 0 to 63, each step three quarters of a decibel
    bool key_down = false;  ///< the chip's channel has its key down
    std::uint16_t frequency_number = 0; ///< the channel's frequency, as the chip holds it
    std::uint8_t block = 0;             ///< ... and its octave
    /// If not 0, the instrument plays random pitches (a noise), for this many ticks a note.
    std::uint8_t noise_ticks = 0;
};

/// The AdLib driver's sequencer: seven voices read their tunes, a list of notes and commands, and
/// play them on the chip's channels, one step per tick of the game's frame clock.
///
/// It is written from the original driver step by step, quirks included, so that the stream of
/// register writes is the same one.
class adlib_sequencer {
public:
    /// Reads the driver file (which must be the one `layout` describes).
    /// Returns nullptr and says why in `error` if it is not.
    static std::unique_ptr<adlib_sequencer> create(std::span<const std::uint8_t> driver_file,
                                                   const sequencer_layout& layout,
                                                   sound_scripts scripts, opl_port& chip,
                                                   std::string& error);
    ~adlib_sequencer();

    /// Detects and resets the chip (the first call the game makes).
    void init();
    /// Starts effect `n`; `argument` picks the arrangement a tune goes on in. Returns 0, or `n`
    /// when there is no such effect.
    int play(int n, int argument = 0);
    /// Silences everything. Returns what the timer should do (see `tick`).
    int stop();
    /// One tick of the game's frame clock. Returns what the timer should do: 1 asks for the
    /// faster clock (the random-pitch voices need it), -1 for the normal one, 0 nothing.
    int tick();
    /// One tick of the faster clock, which moves the random-pitch voices.
    void fast_tick();
    /// How many frame ticks there have been.
    int ticks() const;
    /// Whether the tune playing is one of those that end the game's music.
    bool closing() const;

    static constexpr int voices = 7;
    /// What voice `voice` (0 to `voices` - 1, which is also its channel on the chip) is doing.
    voice_report report(int voice) const;
    /// Whether a cue is waiting for the next beat to take effect.
    bool callback_pending() const;
    /// Where voice `voice` is: everything that says what it will do next, apart from the random
    /// numbers and the driver's data. The same value again means the voice has come round. A repeat
    /// count of `long_repeat` or more is left out, so that a repeat of that many times counts as
    /// coming round each time.
    std::vector<std::uint16_t> position(int voice, int long_repeat = 0x10000) const;
    /// The arrangement asked for last, which later sequences can ask about.
    std::uint16_t arrangement() const;

private:
    struct state;
    explicit adlib_sequencer(std::unique_ptr<state> s);
    std::unique_ptr<state> s_;
};

} // namespace starspeed::audio
