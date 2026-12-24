#pragma once
// The files of a benchmark set: their hashes, and whether they are those its `SET.json` lists. A
// set's figures are of those files alone.

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::benchmark {

/// Every file of the folder `dir` by its name from there (`models/tug.glb`), with its SHA-256.
/// Hidden files, Python's caches and links are no part of a set.
std::map<std::string, std::string> file_hashes(const std::filesystem::path& dir);

/// One hash of all of them: of each file's name and hash, in the order of the names.
std::string hash_of_files(const std::map<std::string, std::string>& files);

/// How the files of `dir` differ from those its `SET.json` lists (which does not list itself),
/// one line a file: none where they are the same. `SET.json` missing or unreadable is one.
std::vector<std::string> differences_from_set_list(const std::filesystem::path& dir);

/// What `SET.json` says of the set itself.
struct set_list {
    std::string set;            ///< its name ("standard"; empty: it does not say)
    std::optional<int> version; ///< none: it does not say
    /// Whether the set is fixed: the figures of one that is not may be of other files tomorrow.
    bool frozen = false;
};

/// That of `dir/SET.json` (none: there is no such file, or it is not an object).
std::optional<set_list> read_set_list(const std::filesystem::path& dir);

} // namespace starspeed::games::benchmark
