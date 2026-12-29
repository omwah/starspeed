#pragma once

#include "core/error.h"
#include "input/input.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::input {

/// A run's input written down: what was pressed, moved and pushed at which tick, and the marks
/// where the state of the game is to be compared. Text, one line to a step:
///
///     starspeed-input 1
///     seed 7                  (the random stream's start; optional)
///     intro 0                 (whether the logos were shown at the start; optional)
///     menus 1                 (the menus' new pages were on; optional)
///     map_turns 0             (the star map in three dimensions did not turn by itself; optional)
///     key_repeat 35 3         (a key held down repeats by itself: see `max_key_repeat`; optional)
///     3 down key:return       (a key, pad button or mouse button goes down)
///     4 up key:return
///     9 repeat key:down       (a held key's automatic repeat)
///     12 pointer 160 100      (the pointer is at these pixels of the picture)
///     14 stick 0 -128         (a stick is pushed this far, a signed byte each way)
///     20 mark first_menu      (the state is hashed here)
///     25 check 0f3a...        (the state's hash as recorded here, 16 hex digits; a replay must
///                              come to the same)
///     30 end                  (the run lasts until this tick; optional)
///
/// A step at tick N is seen by the Nth tick (ticks are counted from 0). Blank lines and lines
/// that start with # are left out. Steps are in the order of their ticks.
struct recorded_step {
    enum class kind { input, mark, check };
    kind type = kind::input;
    std::uint64_t tick = 0;
    input_event event; ///< for an input
    std::string mark;  ///< for a mark: its name
    std::uint64_t hash = 0; ///< for a check: the state's hash
};

struct recording {
    std::vector<recorded_step> steps;
    std::uint32_t seed = 1;
    bool has_seed = false;
    bool intro = false;
    bool has_intro = false;
    bool new_menus = false; ///< recorded with the menus' new pages (`menus 1`)
    /// The player's setting for the star map in three dimensions: it turned by itself. (The pointer
    /// chooses a system by where it is on the page, so a replay needs it.) `map_turns 0`: it did
    /// not.
    bool map_turns = true;
    std::uint64_t end = 0; ///< the tick the run lasts until (at least the last step's)
};

/// Limits of what is read (a file from elsewhere is not trusted): size, steps, ticks and names.
constexpr std::size_t max_recording_bytes = 64u * 1024 * 1024;
constexpr std::size_t max_recording_steps = 1'000'000;
constexpr std::uint64_t max_recording_tick = 100'000'000;
constexpr std::size_t max_recorded_name = 64;
/// The most ticks either number of a `key_repeat <delay> <every>` line may be. With the line, a key
/// held for `delay` ticks repeats, and again every `every` ticks until it goes up, another key goes
/// down or the run ends, as a keyboard's does: the last key pressed alone, and no modifier, button
/// of a mouse or button of a pad. The repeats are put among the steps as the file is read, each
/// after the steps written for its tick; a recording made of a game that was played has its own
/// and no such line.
constexpr long long max_key_repeat = 10'000;

/// Reads a recording. Anything it does not know, a number out of range, a name that is too long or
/// not in the form, and steps out of order are refused with the line's number; `what` names the
/// file in the message.
core::result<recording> parse_recording(std::string_view text, const std::string& what);

/// The recording as text (what `parse_recording` reads back).
std::string recording_text(const recording& r);

/// Whether `name` can name a mark: letters, digits, '_', '.' and '-', at most `max_recorded_name`.
bool valid_mark_name(std::string_view name);

/// Writes down what a run is given, as it is given.
class recorder {
public:
    /// Notes an input at `tick`.
    void note(std::uint64_t tick, const input_event& e);
    /// Notes the state's hash at `tick`.
    void check(std::uint64_t tick, std::uint64_t hash);
    /// Notes a mark at `tick`. @return false for a name that cannot be one.
    bool mark(std::uint64_t tick, const std::string& name);
    /// The recording so far, lasting until `tick`.
    recording finish(std::uint64_t tick) const;
    void set_seed(std::uint32_t seed) {
        rec_.seed = seed;
        rec_.has_seed = true;
    }
    void set_new_menus(bool on) { rec_.new_menus = on; }
    void set_map_turns(bool on) { rec_.map_turns = on; }
    void set_intro(bool intro) {
        rec_.intro = intro;
        rec_.has_intro = true;
    }

private:
    recording rec_;
};

} // namespace starspeed::input
