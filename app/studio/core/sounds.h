#pragma once
// The sounds of a pack: what the game asks for by name or by number and when, what `cues.json`
// plays then, and what of it is missing. The commands `sound.show` and `sound.set` go by it.

#include "core/error.h"
#include "studio/core/commands.h"
#include "studio/core/held_game.h"

#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

inline constexpr std::string_view cues_file = "cues.json";

/// A sound the program itself asks for in a pack's game.
struct program_sound {
    std::string_view name;
    /// The screen of the game that asks for it, as the screens' catalogue names it (empty: any), or
    /// `call` for calls over the cockpit, `doors` for the doors of a bay, and `arrival` for the
    /// scene of the arrival that a script takes from the program.
    std::string_view screen;
    std::string_view when; ///< a sentence
    bool optional = false; ///< the game is as it should be without it
    /// The number a fight asks for it by (-1: it is asked for by name). The name is then only the
    /// one the studio gives a sound made for the number.
    int number = -1;
    bool loops = false; ///< it is to go on until the game stops it
    bool waits = false; ///< the game waits for its end
};

/// Those sounds, in the order in which a game comes to them.
const std::vector<program_sound>& program_sounds();

/// The names of `cue_names.h` that no pack's game asks for: they are the original games' own.
const std::vector<std::string_view>& sounds_of_the_originals();

/// One sound: asked for by the game, given by `cues.json`, or both.
struct pack_sound {
    std::string name;
    std::string kind;               ///< `music`, `effect`, `ambience` or `control`
    bool there = false;             ///< `cues.json` has it
    bool optional = false;          ///< it is not missed where it is not there
    std::vector<std::string> heard; ///< when the game itself asks for it, a sentence each
    std::vector<std::string> named; ///< what of the pack names it: resources' ids, or files
    std::vector<int> numbers;       ///< the numbers that play it
    /// The numbers something asks for by which `cues.json` gives to no sound: a sound made under
    /// this name is to have them.
    std::vector<int> numbers_wanted;
    int people = 0;                    ///< whose talk's tune it is to be, where it has no number
    std::vector<std::string> troubles; ///< why it is not heard, a sentence each
    bool loops = false, waits = false; ///< as of `program_sound`

    bool asked() const { return !heard.empty() || !named.empty(); }
    /// `plays`, `missing`, `broken` (a file it names is not there) or `unasked`.
    std::string_view state() const;
};

/// All of them by name: those asked for and those `cues.json` has. `game` is the pack's as read.
std::map<std::string, pack_sound> sounds_of(studio_session& on, const held_game& game);

/// The sound as `sound.show` lists it, and as it shows it alone, with the length of its files and
/// the values that can be changed.
nlohmann::ordered_json sound_listed(const project& pack, const pack_sound& one);
nlohmann::ordered_json sound_shown(const project& pack, const pack_sound& one);

/// The kind a sound's name says (empty: it is no sound's name).
std::string kind_of_sound(std::string_view name);

/// Whether the file is a recording or a MIDI file by its ending.
bool is_recording(std::string_view path);
bool is_midi(std::string_view path);

/// What a sound file of the pack is, read as the game reads it; an error in a sentence where the
/// game could not play it.
struct sound_file {
    double seconds = 0;
    int channels = 0, rate = 0; ///< of a recording
};
core::result<sound_file> read_sound_file(const project& pack, const std::string& path);

} // namespace starspeed::studio
