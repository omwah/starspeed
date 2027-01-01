#pragma once
// The lists a pack keeps of its own files and items beside its data, which a change of the data has
// to keep true: the ledgers, with a checksum of each file, and a script's list of the items' ids.

#include "core/error.h"
#include "studio/core/project.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// Whether `path` is a ledger: `ASSETS.toml`, or a .toml file in the pack's folder `ledger/`.
bool is_ledger(std::string_view path);

/// The checksum that the ledger `text` has of `file`; none where it does not list the file.
std::optional<std::string> checksum_in(std::string_view text, std::string_view file);

/// The ledger `text` with `checksum` as that of `file`, which it lists.
std::string with_checksum(std::string text, std::string_view file, std::string_view checksum);

/// The ledger `text` with an entry for the new file `file`, written as that of a file of the same
/// folder that no tool makes; none where the ledger lists no such file.
std::optional<std::string> with_new_file(std::string_view text, const std::string& file,
                                         std::string_view checksum);

/// What a change of files asks of the pack's ledgers.
struct ledger_changes {
    std::vector<file_change> ledgers; ///< those to be changed with it
    std::vector<std::string> says;    ///< what a person is told of them, a sentence each
};

/// The ledgers of `pack` with the checksums of the files of `changes` (each with what it held
/// before) brought up to date. A checksum that was wrong before the change is left, and so is a
/// ledger that a tool of the pack's writes: `says` tells of it. A new file of a conversation is
/// given an entry in the ledger that lists those of its folder. Ledgers among `changes` are not
/// looked at.
core::result<ledger_changes> ledgers_after(const project& pack,
                                           const std::vector<file_change>& changes);

/// Whether `after` is the ledger `before` with entries more, and checksums changed or not.
bool only_entries_added(std::string_view before, std::string_view after);

/// Whether two texts of a ledger differ only in checksums.
bool only_checksums_differ(std::string_view before, std::string_view after);

/// The script that lists the ids of the items in their order, one to a line in quotes, as the pack
/// says under `item_list` in `tools/made_files.json`; empty where it names none.
core::result<std::string> item_list_of(const project& pack);

/// The ids that the script lists, in its order.
std::vector<std::string> ids_listed(std::string_view text);

/// The script with `id` after the last one it lists, and without the line of `id`.
std::string with_id(std::string_view text, const std::string& id);
std::string without_id(std::string_view text, const std::string& id);

/// Whether two texts of the script differ only in the lines of ids.
bool only_ids_differ(std::string_view before, std::string_view after);

} // namespace starspeed::studio
