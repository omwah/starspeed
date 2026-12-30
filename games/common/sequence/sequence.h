#pragma once
// A sequence: timed steps of pictures, words, sounds, waits and keys, which a game's files
// describe (`sequences/<name>.json`) and a screen plays.

#include "core/error.h"
#include "core/layout.h"
#include "games/common/sequence/front_json.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::sequence {

/// One step of a sequence. Each kind uses only some of the fields.
struct step {
    enum class kind {
        label,   ///< a place a jump goes to (`name`)
        clear,   ///< everything shown goes, and the page is of colour `number` (as a layout holds
                 ///< one: ui/colour_places.h)
        picture, ///< the picture `name` is shown at (`x`, `y`), its colours put up if `colours`
        text,    ///< the words `name` are shown at (`x`, `y`) in colour `number`, as `place` says
        sound,   ///< the sound `name` starts
        wait,    ///< what is shown stays for `number` ticks
        input,   ///< waits for a key, then goes to `then` (or on); on after `number` ticks (0: no)
        jump,    ///< goes on at the label `name`
        scene3d, ///< the 3D scene `name` is played over the sequence, which goes on when it has
                 ///< ended (at once where it cannot be played); it takes a tick at least
        room,    ///< the room `name` is entered over the sequence (by the entry `entry`, where
                 ///< one is given), which goes on when it has been left; a tick at least
    };
    kind what = kind::label;
    std::string name;
    int x = 0, y = 0;
    int number = 0;
    align place = align::left;
    std::string then;
    std::string entry; ///< room: the entry it is entered by (empty: none)
    bool colours = true;
    /// The step a jump, or an input's `then`, goes to (the reader finds it from the label).
    std::size_t to = 0;
};

/// A whole sequence: the space its places are in, and its steps. It ends after its last step.
struct sequence {
    core::layout_space space;
    std::vector<step> steps;
    /// The step a label stands at (the number of steps if there is no such label).
    std::size_t label_at(std::string_view label) const;
    /// The pictures the steps show, in order (once each).
    std::vector<std::string> pictures() const;
};

/// Reads a sequence from its JSON. `file` names it in errors, as do the steps' numbers: a key that
/// is not known, a value of the wrong kind or out of range, a label given twice, a jump to none,
/// or a loop that shows pictures or words again and again with nothing to clear them and no wait or
/// key in it, is refused.
/// `names` are the colours the pack names (see `json_reader`).
core::result<sequence> read_sequence(std::string_view text, const std::string& file,
                                     const ui::colour_names* names = nullptr);

} // namespace starspeed::games::sequence
