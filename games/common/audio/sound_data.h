#pragma once
// A game's AdLib driver description as data: where its tables are in the driver file, and the scripts of its
// effects and beat callbacks. One text file (JSON) per game, read by `parse_sound_data`.
#include "audio/adlib_sequencer.h"
#include "audio/mt32_sequencer.h"
#include "core/error.h"
#include "vfs/vfs.h"

#include <string>
#include <string_view>

namespace starspeed::games::sound_data {

struct description {
    audio::sequencer_layout layout;
    audio::sound_scripts scripts;
};

core::result<description> parse(std::string_view text);

/// The description shipped for a game ("lightspeed" or "hyperspeed"), read once; empty if the shipped file is bad.
const description& shipped(std::string_view game);

/// The description a game uses: the file `sound.json` of the layered files when a mod gives one, else the shipped one.
core::result<description> for_game(const vfs::vfs& files, std::string_view game);

/// The same for the MT-32 driver: the file `mt32.json`.
struct mt32_description {
    audio::mt32_layout layout;
    audio::sound_scripts scripts;
};
core::result<mt32_description> parse_mt32(std::string_view text);
const mt32_description& shipped_mt32(std::string_view game);
core::result<mt32_description> mt32_for_game(const vfs::vfs& files, std::string_view game);

/// The text `parse` reads back to the same description (one effect or callback to a line).
std::string write(const description& d);

} // namespace starspeed::games::sound_data
