#pragma once

// What the parts of the exporter share.

#include "dos16/audio/adlib_data.h"
#include "dos16/formats/adlib_files.h"
#include "dos16/import/exporter.h"
#include "formats/original/pic.h"

#include <string>
#include <string_view>
#include <toml++/toml.hpp>

namespace starspeed::import::detail {

/// The file name of `path` without its directory and extension.
std::string stem(const std::string& path);

/// Game text as UTF-8: a byte above 0x7F becomes the code point of the same number.
std::string to_utf8(std::string_view bytes);

/// `to_utf8`, with the original's line breaks (CR, or CR LF) written as new lines.
std::string to_lines(std::string_view bytes);

/// A stretch of a tune: the cue that begins it.
struct tune_part {
    int effect = 0;
    int argument = 0;
    std::string label;
};

/// The parts of the tune that effect `tune` starts: itself, the arrangements it can be asked for,
/// and the cues of `later` that move it on.
std::vector<tune_part> tune_parts(const audio::sound_scripts& scripts, int tune,
                                  const std::vector<tune_cues>& later);

/// The tune as a MIDI file: the engine's sequencer is run through its parts, each until it has
/// stopped or come round. Nothing, with the reason in `error`, if the driver is not `d`'s.
std::optional<core::byte_vector> tune_midi(core::byte_view driver_file, const adlib_description& d,
                                           const std::vector<tune_part>& parts, std::string& error);

/// An Ad Lib song as a MIDI file.
core::byte_vector song_midi(const formats::song& song);

struct exporter {
    const vfs::vfs& game;
    pack_writer& out;
    export_report report;
    /// The members of the game's palette catalogs, by name in capitals.
    std::map<std::string, formats::palette_range> palettes = {};

    void put(const std::string& path, core::byte_view data);
    void put_text(const std::string& path, std::string_view text);
    /// A TOML document, under a comment that says what it is.
    void put_toml(const std::string& path, const toml::table& t, std::string_view comment = {});
    void skip(const std::string& file, const std::string& why);

    /// A `.BIN` file: a cluster, a list of texts or a species' dialogue, told apart by its layout.
    void data_file(const std::string& file, core::byte_view data);
    /// Reads `palettes` from the game's catalogs, for the models' colours.
    void load_palettes();
    /// A model catalog (`.ZDT`) as OBJ files, beside the original.
    void model(const std::string& file, core::byte_view data);
    /// A palette catalog (`.CAT`).
    void catalog(const std::string& file, core::byte_view data);
    /// The AdLib driver: tables as text and its effects as WAV files.
    void adlib_driver_file(const std::string& file, core::byte_view data,
                           const export_options& options);
    /// An Ad Lib instrument bank (`.BNK`) and song (`.ROL`).
    void instrument_bank(const std::string& file, core::byte_view data);
    void song(const std::string& file, core::byte_view data);
};

} // namespace starspeed::import::detail
