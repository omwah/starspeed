#pragma once
// The data files of a pack's own: JSON files in its folder `data/`, which hold what the pack's
// scripts read with `starspeed.data(name)`. The program gives them no meaning. A file may have a
// schema beside it (`data/prices.schema.json` for `data/prices.json`), which the tools judge it by
// (games/wide/pack/data_schema.h).

#include "core/error.h"

#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// How deep the lists and objects of a data file may lie in one another: as deep as the tables of
/// the scripts, which a file is given to them as, may be copied.
inline constexpr int deepest_data = 64;

/// The path of the data file a script calls `name` (`fees/harbour` for
/// `data/fees/harbour.json`), or what is wrong with the name. A name is plain parts with `/`
/// between, so that no name leads out of the folder.
core::result<std::string> data_path(std::string_view name);

/// The name a script calls the data file at `path` by, or none where the file is not one that a
/// script can read: outside `data/`, a schema, not a `.json` or with another letter in its name.
std::optional<std::string> data_name(std::string_view path);

/// Whether `path` is the schema of a data file, and the path of the schema of the data file `path`.
bool is_data_schema(std::string_view path);
std::string data_schema_path(std::string_view path);

/// Why `text`, the data file or the schema `path`, cannot be read, as a sentence that names the
/// file; nothing where it can: it is JSON, an object or a list, and no deeper than `deepest_data`.
std::optional<std::string> data_text_fault(std::string_view path, std::string_view text);

} // namespace starspeed::games::supply
