#pragma once
// A room as the studio sees it: who may change its set file, which script registers it, and the
// script the studio keeps for it (`scripts/studio/room_<name>.lua`).
//
// That script holds what a click does, what happens as the room is entered or as time goes by, and
// the things the studio added to a set file it may not change. It is plain Lua; its second line
// holds the same as data, which is what the studio reads back. The first line's checksum keeps the
// two together: a script changed by hand is only read.

#include "core/error.h"
#include "studio/core/held_game.h"
#include "studio/core/ownership.h"
#include "studio/core/project.h"

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// The path of the studio's script of the room `name`.
std::string room_script_path(const std::string& name);

/// What makes the set file `text` at `path` and would write over a change to it: its `made_by`,
/// else the Tiled map beside it. None where a person has taken the file over (`improved_from`) or
/// has changed it by hand since it was made (its `made_print` no longer fits).
std::optional<std::string> room_made_by(const project& pack, const std::string& path,
                                        std::string_view text);

/// Why the studio does not change the set file at `path`, which `made_by` makes, and what to do.
std::string why_not_the_studios(const std::string& path, const std::string& made_by);

/// Who registers a room, and what the studio keeps for it.
struct room_scripts_of {
    /// A script a person wrote that registers the room (empty: none). Where a function that is
    /// given the name registers it, that is the script that names the room in its call, as far as
    /// can be told.
    std::string hand;
    /// Every script a person wrote that may answer for the room's things: `hand`, and where a
    /// function registers the room, the others that name it.
    std::vector<std::string> hands;
    /// Why it cannot be told whether a person's script registers the room, as the game's scripts do
    /// not load (empty: it can).
    std::string unsure;
    /// Whose the studio's script is, where it is there.
    std::optional<script_owner> studio;
    /// What it holds (an empty data block where it is not there or was changed by hand).
    nlohmann::ordered_json data;
};

core::result<room_scripts_of> scripts_of_room(const project& pack, const std::string& name);

/// The studio's script of a room from its data: `added` says that a person's script registers
/// the room, and that this one only adds to it. `actors` are the ids that are actors (the script
/// takes them with `r.actor`), `player` whether the room has a player's actor, and `talks` those
/// the person's script lets the room show (each talk of the steps is one of them; of no use where
/// the studio's script registers the room, and with it the talks).
std::string room_script(const std::string& name, const nlohmann::ordered_json& data, bool added,
                        const std::vector<std::string>& actors, bool player,
                        const std::vector<offered_talk>& talks = {});

/// Whom a talk step is with: the thing it names, or the one clicked, `clicked`, where it says
/// "thing".
std::string talk_with(const nlohmann::ordered_json& step, const std::string& clicked);

/// The one of `talks` that the talk step `step` with `with` shows: of the same conversation, and
/// said by `with` where there is one (null: none).
const offered_talk* talk_offered(const std::vector<offered_talk>& talks,
                                 const nlohmann::ordered_json& step, const std::string& with);

/// Takes the answer `answer` (from 0) out of the choice that is step `at` of `steps`. What counts
/// the answers follows: its `default`, and the `if` of the later steps that ask for its variable,
/// up to the next one that sets it. One that asked for the answer taken out asks for 0, which none
/// is.
void take_answer_out(nlohmann::ordered_json& steps, std::size_t at, std::size_t answer);

/// Whether (`x`, `y`) is on the floor of the set file `set` (its `walkable` areas less their
/// holes); true where the room has no floor.
bool on_floor(const nlohmann::ordered_json& set, double x, double y);

} // namespace starspeed::studio
