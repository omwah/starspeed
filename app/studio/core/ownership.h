#pragma once
// Which scripts the studio wrote: its first line says so and holds the checksum of the rest. A
// script without that line, or changed by hand since, is only read.

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace starspeed::studio {

enum class script_owner {
    hand,   ///< written by a person: only read
    studio, ///< written by the studio and unchanged: the studio may write it again
    changed ///< written by the studio, then changed by hand: only read
};

/// `body` (lines ended by "\n") under the line that says the studio wrote it.
std::string owned_script(std::string_view body);

/// Who `text` belongs to. Line ends of either kind count the same.
script_owner owner_of(std::string_view text);

/// The key of an encounter's file that says the studio wrote it (a comment to the game).
inline constexpr std::string_view encounter_owner_key = "_studio";

/// `doc` (an encounter, without the key) as the file the studio writes: the key first, with the
/// checksum of the rest, and one member or one ship to a line.
std::string owned_encounter(const nlohmann::ordered_json& doc);

/// Who the encounter file `text` belongs to. Its layout counts for nothing, its values and their
/// order do.
script_owner owner_of_encounter(std::string_view text);

/// "hand-written", "studio" or "changed by hand".
std::string_view owner_words(script_owner owner);

} // namespace starspeed::studio
