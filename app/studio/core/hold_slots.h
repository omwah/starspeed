#pragma once
// What a pack's engine room (`layouts/engine_room.json`) has for the items. For each in the hold it
// has an entry under `keepsakes/slots`, by the item's id, with its name, some words and a picture.
// For each part of the ship it has a column under `columns`, by the part's place among the parts,
// with its names, some words and the picture of a spare. Of the engine room the studio changes
// these, of the columns only those without a picture, and the name of a part where the room says
// that an empty socket takes it (`empty_about` under `board`). A new item gets an entry or a
// column without one: the room shows the plain picture for it that the record's `unpictured`
// names, or, in the hold, draws a plain mark. Where a tool of the pack's writes the engine room,
// its entry in `tools/made_files.json` says with `"hold_slots": true` and `"part_columns": true`
// that it makes such an entry and such a column for each item it knows no picture of, as
// `hold_slot_words` and `several_of` word them.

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

/// What the engine room has for a part of a ship of the game's own shape.
struct part_column {
    bool room = false;        ///< the pack lays an engine room out for such a ship
    bool shows_plain = false; ///< it has a plain picture for parts without one, and a rack
    std::string tool;         ///< the tool that writes the room and does not say so (empty: none)
    std::size_t place = 0;    ///< the part's place among the parts, which is its column's
    bool within = false;      ///< the room has a column at that place
    bool named = false;       ///< that column has something in it
    bool pictured = false;    ///< it has a picture of its own
    /// It is there and has nothing in it, as one that keeps the later columns at their places.
    bool empty() const { return within && !named && !pictured; }
    /// The column is one that the studio may change: named, and without a picture.
    bool plain() const { return named && !pictured; }
};
/// What it has for the part `item` (-1: a new one).
core::result<part_column> part_column_of(const project& pack, const held_game& game, int item);

/// Whether the engine room `after` is `before` but for the entries of the hold (with `slots`) and
/// the columns of parts without pictures (with `columns`) and which columns the picks name then,
/// and what it says of empty sockets (with `sockets`).
bool only_room_items_differ(std::string_view before, std::string_view after, bool slots,
                            bool columns, bool sockets);

/// The word for several of a part called `name`.
std::string several_of(const std::string& name);

/// Adds the column of a new part, the last one.
core::result<void> add_part_column(data_edit& edit, const part_column& column,
                                   const std::string& name, const std::string& line);
/// Gives the column the part's new name and line, where it had the old ones.
core::result<void> change_part_column(data_edit& edit, const part_column& column,
                                      const std::string& old_name, const std::string& old_line,
                                      const std::string& name, const std::string& line);
/// Takes the column out. A pick that takes from a later one then names it by its new number, and
/// one that took from this names none.
core::result<void> remove_part_column(data_edit& edit, const part_column& column);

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

} // namespace starspeed::studio
