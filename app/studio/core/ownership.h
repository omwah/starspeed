#pragma once
// Which scripts the studio wrote: its first line says so and holds the checksum of the rest. A
// script without that line, or changed by hand since, is only read.

#include <string>
#include <string_view>

namespace starspeed::studio {

enum class script_owner {
    hand,    ///< written by a person: only read
    studio,  ///< written by the studio and unchanged: the studio may write it again
    changed  ///< written by the studio, then changed by hand: only read
};

/// `body` (lines ended by "\n") under the line that says the studio wrote it.
std::string owned_script(std::string_view body);

/// Who `text` belongs to. Line ends of either kind count the same.
script_owner owner_of(std::string_view text);

/// "hand-written", "studio" or "changed by hand".
std::string_view owner_words(script_owner owner);

} // namespace starspeed::studio
