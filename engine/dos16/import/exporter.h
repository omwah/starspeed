#pragma once

#include "core/bytes.h"
#include "core/error.h"
#include "dos16/audio/adlib_sequencer.h"
#include "dos16/import/detect.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::import {

/// Where an exported pack is written.
class pack_writer {
public:
    virtual ~pack_writer() = default;
    virtual core::result<void> write(const std::string& path, core::byte_view data) = 0;
};

/// Writes below a directory, creating folders as needed.
class directory_writer final : public pack_writer {
public:
    explicit directory_writer(std::filesystem::path root) : root_(std::move(root)) {}
    core::result<void> write(const std::string& path, core::byte_view data) override;

private:
    std::filesystem::path root_;
};

/// Collects the pack in memory (for tests).
class memory_writer final : public pack_writer {
public:
    core::result<void> write(const std::string& path, core::byte_view data) override {
        files[path].assign(data.begin(), data.end());
        return {};
    }
    std::map<std::string, core::byte_vector> files;
};

struct export_report {
    std::vector<std::string> written;
    /// Files that were not converted, each with the reason.
    std::vector<std::string> skipped;
};

/// A text file put into the pack as given.
struct pack_file {
    std::string path;
    std::string text;
};

/// Where the tables of an AdLib driver file are, and what its effects do.
struct adlib_description {
    audio::sequencer_layout layout;
    audio::sound_scripts scripts;
};

/// The cues by which the game moves a tune on to later parts, in the order it sends them.
struct tune_cues {
    int tune = 0; ///< the effect that starts the tune
    std::vector<int> cues;
};

/// What the caller adds to an export. The importer knows only the original's files; what the engine
/// itself ships (see `tools/import`) comes in through here.
struct export_options {
    std::vector<pack_file> files; ///< further files for the pack
    /// The description of the game's `ASOUND.LT`; without one the driver is not converted.
    std::optional<adlib_description> adlib;
    std::vector<tune_cues> later_cues; ///< what moves the driver's tunes on, for the MIDI files
    int music_seconds = 60;            ///< the longest a tune is rendered
    int effect_seconds = 10;           ///< the longest another effect is rendered
};

/// Converts the user's game files into a modern content pack:
///
///     images/<name>.png                 pictures (.PIC), with their own palette
///     animations/<name>/sprite_NN.png   animation frames (.PAN), bit depth in pan.toml
///     animations/<name>/pan.toml        canvas size, palette range, cel table, sprite list
///     animations/<name>/control.bin     the animation bytecode, unchanged
///     fonts/<name>_N.png, .toml         glyph sheets and metrics (.FNT)
///     models/<name>/object_NN.obj       3D models (.ZDT), with <name>.mtl and model.toml
///     models/<name>.zdt, <name>.bin     the model catalog, unchanged and unpacked
///     palettes/<member>.toml, .bin      palette catalog members (.CAT): colours, and unchanged
///     text/strings.toml, tables/*.toml  text and tables read from the program file
///     text/dialogue/<name>.toml         a species' dialogue (.BIN): nodes, their words and options
///     text/<name>.toml                  numbered lists of texts (.BIN)
///     clusters/<name>.toml              the star systems of a cluster (.BIN)
///     sound/adlib/                      the AdLib driver: tables as text, effects as WAV, tunes as MIDI
///     sound/<name>_bank.toml            Ad Lib instrument banks (.BNK)
///     sound/<name>_song.toml, .mid      Ad Lib songs (.ROL)
///     pack.toml                         what was exported and from which build
///
/// Files that are not converted are listed in the report with the reason. Individual files that
/// fail to decode are reported, not fatal.
core::result<export_report> export_pack(const vfs::vfs& game, const detection& build,
                                        pack_writer& out, const export_options& options = {});

} // namespace starspeed::import
