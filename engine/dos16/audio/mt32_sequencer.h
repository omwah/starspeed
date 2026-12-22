#pragma once

#include "audio/midi_sink.h"
#include "dos16/audio/adlib_sequencer.h" // the scripts of effects and beat callbacks, which both drivers share

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace starspeed::audio {

/// Where things are in the data image of the original games' Roland MT-32 driver file (its data
/// segment holds the sounds it uploads to the synthesiser and every tune), and how the two games'
/// drivers differ. Offsets are into that image.
struct mt32_layout {
    /// The paragraph at which the data segment starts in the driver's loaded image, which the file
    /// states at byte 0x2A of the image (this tells the drivers of the two games apart).
    std::uint16_t data_paragraph = 0;
    std::uint16_t random_seed = 0;    ///< a word: the generator the F2 command draws from
    std::uint16_t sysex_header = 0;   ///< what begins each system-exclusive message, up to an FF
    std::uint16_t sysex_messages = 0; ///< the messages (address and data), each ended by FF, the list by another
    std::uint16_t silence = 0;        ///< a sequence of one rest, which stops a voice
    int first_tune = 0;               ///< the effect the tunes with arrangements are counted from
    std::vector<int> channels;        ///< the MIDI channel (0-15) of each voice
    bool releases_before_note = false;    ///< a new note ends the one sounding
    bool keeps_held_chord_notes = false;  ///< a chord does not strike again a note held in the same place
    bool centres_pan_at_sweep_end = false;///< ending a pan sweep puts the sound back in the middle
    bool silences_after_upload = false;   ///< the sounds are followed by a second silencing at start-up
    int effects = 0;                      ///< how many effects (tunes and sounds) there are
};

/// The sequencer of the Roland MT-32 driver: its voices read their tunes, a list of notes and
/// commands, and play them as MIDI messages, one step per tick of the game's frame clock.
///
/// It is written from the original driver step by step, quirks included, so that the stream of
/// bytes is the same one.
class mt32_sequencer {
public:
    /// Reads the driver file (which must be the one `layout` describes).
    /// Returns nullptr and says why in `error` if it is not.
    static std::unique_ptr<mt32_sequencer> create(std::span<const std::uint8_t> driver_file,
                                                  const mt32_layout& layout, sound_scripts scripts,
                                                  midi_sink& synth, std::string& error);
    ~mt32_sequencer();

    /// Uploads the game's sounds to the synthesiser (the first call the game makes).
    void init();
    /// Starts effect `n`; `argument` picks the arrangement a tune goes on in. Effects there are not
    /// are ignored.
    void play(int n, int argument = 0);
    /// Silences everything.
    void stop();
    /// One tick of the game's frame clock.
    void tick();
    /// How many ticks there have been.
    int ticks() const;
    /// The driver's data image, which some effects and commands change as they go.
    std::span<const std::uint8_t> image() const;

private:
    struct state;
    explicit mt32_sequencer(std::unique_ptr<state> s);
    std::unique_ptr<state> s_;
};

} // namespace starspeed::audio
