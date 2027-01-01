#pragma once
// The mouth of one who speaks a line, worked out from the line's letters: how wide it is open, and
// whether it is drawn wide or round, at any moment while the line is typed out or said. It knows
// nothing of what has the mouth: a model in a 3D scene, and anything else that speaks, asks it the
// same. The same line begun at the same tick moves a mouth the same way in every playing. For looks
// alone: no rule of a game reads it.

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace starspeed::games::animation {

/// What a mouth does for a letter.
enum class mouth_sound : std::uint8_t {
    shut, ///< closed: a pause, and the letters said with the lips together
    half, ///< a little open: most consonants
    open, ///< "ah"
    wide, ///< "ee"
    round ///< "oh"
};

/// What a mouth does for each letter of `text` (UTF-8), its spaces and signs too: as many as
/// `letters_in` counts. The letters of alphabets it does not know each do one of these things, the
/// same one always.
std::vector<mouth_sound> sounds_of(std::string_view text);

/// How many letters (and spaces and signs) `text` has.
std::int64_t letters_in(std::string_view text);

/// How fast a line is said that is there at once, in letters a second.
inline constexpr int said_a_second = 15;

/// How many ticks `letters` letters take at `a_second` of them a second (at least one letter a
/// second).
std::int64_t ticks_to_say(std::int64_t letters, int a_second, int ticks_per_second);
/// How many letters have come `gone` ticks after the line began.
std::int64_t letters_come(std::int64_t gone, int a_second, int ticks_per_second);

/// A line being said.
struct spoken_line {
    std::shared_ptr<const std::vector<mouth_sound>> sounds; ///< (null: nothing is said)
    std::int64_t begun = 0;                                 ///< the tick of its first letter
    int a_second = said_a_second;
    int ticks_per_second = 70;
    std::int64_t ended = -1; ///< the tick it was broken off at (-1: it was not)
};

/// How a mouth stands: each from 0 (not at all) to 1. At most one of the three is far from 0.
struct mouth_shape {
    double open = 0, wide = 0, round = 0;
    bool shut() const { return !(open > 0) && !(wide > 0) && !(round > 0); }
};

/// The mouth at the tick `now`, which may lie between two. It is shut before the line begins and
/// from its last letter on; where the line is broken off it goes shut in a twelfth of a second.
mouth_shape mouth_at(const spoken_line& line, double now);

} // namespace starspeed::games::animation
