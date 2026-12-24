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

/// The version `dir/SET.json` gives (none: it does not say).
std::optional<int> set_version(const std::filesystem::path& dir);

} // namespace starspeed::games::benchmark
