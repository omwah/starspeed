#pragma once
// Where a game may be saved. The original games save from the cockpit, outside a battle; a game
// that declares its own `rules/saving.json` names the screens it may be saved at (checkpoints), the
// pages that sit inside a checkpoint (a save made there resumes at the checkpoint, and nothing that
// is only on the page, such as an offer on a table, is written), and the checkpoint a save made
// anywhere else resumes at.
#include <cstddef>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::hooks {

struct save_points {
    /// The most names a file may give in a list, and the longest a name may be.
    static constexpr std::size_t most_names = 32, longest_name = 32;

    /// Whether the game gave a file at all: without one, saving is as the original games have it.
    bool declared = false;
    /// The screens (names of the catalogue) a game may be saved at.
    std::vector<std::string> checkpoints;
    /// The pages that are inside a checkpoint, by name: a save made on one resumes there.
    std::map<std::string, std::string> inside;
    /// The checkpoint a save made on a screen that is neither resumes at (default: the first).
    std::string resume;

    /// Whether `screen` is a checkpoint.
    bool is_checkpoint(std::string_view screen) const;
    /// Where a save made on `screen` resumes: the screen itself at a checkpoint, the checkpoint a
    /// page is inside, else the default; empty when saving is not declared at all.
    std::string resume_for(std::string_view screen) const;
    /// Whether the game may be saved on `screen`: not declared (the originals' rule decides),
    /// or a checkpoint, or a page inside one.
    bool allows(std::string_view screen) const;

    friend bool operator==(const save_points&, const save_points&) = default;
};

/// Sets `out` from the object of a `rules/saving.json`: `checkpoints` (1 to 32 plain names, no name
/// twice), and optionally `inside` (an object from a page's name to a checkpoint) and `resume` (a
/// checkpoint). Throws `std::runtime_error` naming the place if it is not one; `out` is then as it
/// was.
void read_save_points(const nlohmann::json& file, save_points& out);

} // namespace starspeed::games::hooks
