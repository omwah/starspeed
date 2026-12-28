#pragma once
// What a pack's engine room (`layouts/engine_room.json`) has for the items in the hold: an entry
// for each under `keepsakes/slots`, by the item's id, with its name, some words and a picture. Of
// the engine room the studio changes these, and the name of a part where the room says that an
// empty socket takes it (`empty_about` under `board`). A new item gets an entry without a picture,
// for which the room draws a plain mark. Where a tool of the pack's writes the engine room, its
// entry in `tools/made_files.json` says with `"hold_slots": true` that it makes such an entry for
// each item it knows no picture of, as `hold_slot_words` words it.

#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"

#include <optional>
#include <string>
#include <string_view>

namespace starspeed::studio {

inline constexpr const char* engine_room_file = "layouts/engine_room.json";

struct hold_slots {
    bool there = false;       ///< the engine room has entries for the items in the hold
    bool full = false;        ///< it has as many as the game reads
    std::string tool;         ///< the tool that writes the room and does not say so (empty: none)
    std::optional<int> entry; ///< the item's place among the entries
    bool pictured = false;    ///< whether that entry has a picture
};
/// What the engine room has for the item `id` (empty: a new one).
core::result<hold_slots> hold_slots_of(const project& pack, const held_game& game,
                                       const std::string& id);

/// Whether the engine room `after` is `before` but for those entries.
bool only_hold_slots_differ(std::string_view before, std::string_view after);

/// What the entry of an item called `name` says of it, where the trade page's line is `line`: the
/// line without the name before it.
std::string hold_slot_words(const std::string& name, const std::string& line);

core::result<void> add_hold_slot(data_edit& edit, const std::string& id, const std::string& name,
                                 const std::string& line);
/// Gives the entry at `entry` the item's new name and line, where it had the old ones.
core::result<void> change_hold_slot(data_edit& edit, int entry, const std::string& old_name,
                                    const std::string& old_line, const std::string& name,
                                    const std::string& line);
core::result<void> remove_hold_slot(data_edit& edit, int entry);

/// Has the engine room say `name` of the empty sockets of which it says `old_name`, as in "This
/// socket takes a spin coil.": the first letter stays small where it was, and `a` becomes `an`
/// where it has to. Where a tool writes the room and does not say with `"socket_words": true` that
/// it words them so, nothing is changed.
core::result<void> change_socket_words(data_edit& edit, const project& pack, const held_game& game,
                                       const std::string& old_name, const std::string& name);
/// `words` with `name` in the place of `old_name`, so written.
std::string with_part_name(const std::string& words, const std::string& old_name,
                           const std::string& name);

/// Whether the engine room `after` is `before` but for what it says of its empty sockets.
bool only_socket_words_differ(std::string_view before, std::string_view after);

} // namespace starspeed::studio
