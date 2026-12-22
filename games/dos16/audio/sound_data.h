#pragma once
// A game's AdLib driver description as data: where its tables are in the driver file, and the scripts of its
// effects and beat callbacks. One text file (JSON) per game, read by `parse_sound_data`.
#include "core/error.h"
#include "dos16/audio/adlib_sequencer.h"
#include "dos16/audio/mt32_sequencer.h"
#include "vfs/vfs.h"

#include <string>
#include <string_view>

namespace starspeed::games::sound_data {

struct description {
    audio::sequencer_layout layout;
    audio::sound_scripts scripts;
};

core::result<description> parse(std::string_view text);

/// The description a game uses: `shipped`, with each mod's file `sound.json` read over it in the
/// order the mods are layered. A file with a "layout" is a whole description and takes the place of
/// what is beneath it. One without gives only what it changes, as `{"effects": {"7": [...]},
/// "callbacks": {...}}`.
core::result<description> for_game(const vfs::vfs& files, const description& shipped);

/// The same for the MT-32 driver: the file `mt32.json`.
struct mt32_description {
    audio::mt32_layout layout;
    audio::sound_scripts scripts;
};
core::result<mt32_description> parse_mt32(std::string_view text);
core::result<mt32_description> mt32_for_game(const vfs::vfs& files,
                                             const mt32_description& shipped);

/// The text `parse` reads back to the same description (one effect or callback to a line).
std::string write(const description& d);

} // namespace starspeed::games::sound_data
