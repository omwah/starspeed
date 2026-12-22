#pragma once

// Reading what the AdLib driver file holds, apart from playing it.

#include "dos16/audio/adlib_sequencer.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace starspeed::audio {

/// The data segment of a driver file as the sequencer addresses it: 64 KiB, filled from the file
/// and zero beyond it. Empty, with the reason in `error`, if the file is not the driver `layout`
/// describes.
std::vector<std::uint8_t> driver_data(std::span<const std::uint8_t> driver_file,
                                      const sequencer_layout& layout, std::string& error);

/// The same for any of the original's driver files, whose data segment starts at `data_paragraph`.
std::vector<std::uint8_t> driver_image(std::span<const std::uint8_t> driver_file,
                                       std::uint16_t data_paragraph, std::string& error);

/// One step of a voice's sequence: a note or a command.
struct sequence_step {
    enum class kind {
        note,          ///< `values`: note, ticks (note 0 is a rest; 0 ticks stops the voice)
        volume_offset, ///< F5: added to the volume (signed)
        random_choice, ///< F6: values to draw from, then where the one drawn is stored
        detune,        ///< F7: added to the note's frequency number (signed)
        volume_slide,  ///< F8: ticks between steps, step (signed)
        volume,        ///< F9
        pitch_slide,   ///< FA: added to the frequency each tick (signed)
        release_gap,   ///< FB: ticks the key is up before a note ends
        instrument,    ///< FC
        end,           ///< FD: back to the restart point
        outer_repeat,  ///< FE: 0 marks where it begins, another number repeats from there
        inner_repeat,  ///< FF: as the outer one, inside it
    };
    kind what = kind::note;
    std::uint16_t at = 0; ///< where the step is in the data segment
    std::vector<int> values;
};

/// The steps of the sequence that begins at `offset`, up to and including the step that ends it:
/// the end command or a note of no ticks. A sequence that does not end within the data (or within a
/// few thousand steps) is cut short.
std::vector<sequence_step> read_sequence_steps(std::span<const std::uint8_t> data,
                                               std::uint16_t offset);

} // namespace starspeed::audio
