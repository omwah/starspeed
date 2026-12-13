#pragma once
// starspeed-mt32-render: renders a Standard MIDI File through the emulated Roland MT-32 into a WAV
// file, for auditioning a pack's music before it is listed in a cue. The MT-32's ROMs are the
// player's own: the tool has none and never writes them.
//
//   starspeed-mt32-render [--roms <dir>] <in.mid> <out.wav> [--seconds N] [--rate 44100]

#include "core/bytes.h"
#include "core/error.h"

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace starspeed::tools::mt32_render {

/// What the command line asks for.
struct options {
    std::optional<std::filesystem::path> roms; ///< the folder of ROMs (none: the usual places)
    std::filesystem::path input, output;
    std::optional<double> seconds; ///< how much to render (none: the song and what rings on after it)
    int rate = 44100;              ///< frames a second
};

/// The most seconds that may be asked for, and the rates the WAV may have.
inline constexpr double most_seconds = 900;
inline constexpr int slowest_rate = 8000;
inline constexpr int fastest_rate = 96000;

/// Reads the arguments (after the program's name). Fails, saying what is wrong, on an option it
/// does not know, a missing value or file, or a number out of range.
core::result<options> parse_args(std::span<const std::string> args);

/// The folders the ROMs are looked for in, in order. With `--roms`, that folder alone. Without it:
/// the variable STARSPEED_MT32_ROMS (`from_environment`), the folder the settings file names
/// (`from_settings`, where a leading `~/` is the home folder), and the game's own `mt32-roms`
/// folder in `data_dir`. Empty names are left out.
std::vector<std::filesystem::path> rom_folders(const options& asked,
                                               const std::string& from_environment,
                                               const std::string& from_settings,
                                               const std::filesystem::path& data_dir);

/// A 16-bit stereo WAV file of `frames` (left and right samples alternating).
core::byte_vector stereo_wav(std::span<const std::int16_t> frames, std::uint32_t rate);

/// Runs the tool: the report goes to `out`, what is wrong to `err`. 0 on success, 2 for a bad
/// command line, a file that cannot be read or is no MIDI file, or ROMs that cannot be found.
int run(std::span<const std::string> args, std::ostream& out, std::ostream& err);

} // namespace starspeed::tools::mt32_render
