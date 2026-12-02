#pragma once
// starspeed-pack: the checks and the scaffold of a pack (a game made of files), which judge a pack
// by the code that loads it.

#include "core/error.h"

#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

namespace starspeed::tools::pack {

/// One thing wrong with a pack, told as `file: place: what`.
struct problem {
    std::string file;  ///< the file, as a path in the pack
    std::string place; ///< where in it (a key, a page, a node), or "(file)" for the whole of it
    std::string what;  ///< what is wrong
    friend bool operator==(const problem&, const problem&) = default;
};

/// The line a problem is printed as.
std::string format(const problem& p);

/// Checks the pack in `dir`: its manifest and every data file the pack readers know are read by
/// the readers the game uses, and what the game would find only later is looked for (names that
/// lead nowhere, pictures and fonts that do not decode, conversations whose parts cannot be
/// reached, words wider than their place). Empty when there is nothing wrong.
std::vector<problem> check_pack(const std::filesystem::path& dir);

/// Checks the files of the pack in `dir` against the provenance ledger in `ledger` (see
/// docs/modding/experimental/pack-tool.md): every shipped file is listed with its hash, a licence
/// the ledger allows and what made it.
std::vector<problem> check_provenance(const std::filesystem::path& dir,
                                      const std::filesystem::path& ledger);

/// Writes the smallest pack that starts into `dir`, which must be empty or not yet there.
core::result<void> scaffold_pack(const std::filesystem::path& dir);

/// Runs the tool with the arguments after its name; the problems and the usage are written to
/// `out` and `err`. Returns the exit status: 0 clean, 1 problems, 2 usage.
int run(const std::vector<std::string>& args, std::ostream& out, std::ostream& err);

} // namespace starspeed::tools::pack
