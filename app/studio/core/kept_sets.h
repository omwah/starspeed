#pragma once
// Sets of the numbers of the fights (rules/fight.json and rules/fight_world.json) that a person
// keeps to go back to, to compare and to try. They lie with the pack's history in the studio's own
// folder, not in the pack.

#include "studio/core/data_edit.h"

#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

struct kept_set {
    std::string name;
    /// The numbers each file gave, by the file's path. (Those it left out are not here.)
    std::map<std::string, nlohmann::ordered_json> files;
    friend bool operator==(const kept_set&, const kept_set&) = default;
};

/// Whether a set may be called `name`; else why not.
core::result<void> may_be_called(const std::string& name);

/// The numbers of the pack as it is.
kept_set numbers_of(const held_game& game, const std::string& name);

/// The sets kept for the pack, by name. What cannot be read is told in `troubles`.
std::vector<kept_set> kept_sets(const project& pack, std::vector<std::string>* troubles = nullptr);
/// The one called `name`, whatever its letters' size; an error that names the others.
core::result<kept_set> kept_set_named(const project& pack, const std::string& name);
/// Keeps the set, in place of one of the same name.
core::result<void> keep_set(const project& pack, const kept_set& set);
core::result<void> forget_set(const project& pack, const std::string& name);

/// The pack with the numbers of a set in place of its own.
struct with_set {
    data_edit edit; ///< the change that makes it so, not held yet
    /// The two files as they would be, for those the pack has.
    std::map<std::string, std::string> texts;
    held_game game;
    std::vector<std::string> notes; ///< what could not be taken from the set, a sentence each
};
core::result<with_set> put_set(studio_session& on, const held_game& game, const kept_set& set);

/// In how many values the set differs from the pack.
std::size_t differs_in(const held_game& game, const kept_set& set);

/// The answer of `fight.compare`: the values in which the sets `a` and `b` differ (none: the pack
/// as it is), and what each comes to.
core::result<nlohmann::ordered_json> sets_compared(studio_session& on, const held_game& game,
                                                   const std::string& a,
                                                   const std::optional<std::string>& b);

} // namespace starspeed::studio
