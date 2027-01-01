#pragma once
// The data files of a pack's own (`data/<name>.json`, which its scripts read with
// `starspeed.data`): the schema the pack gives one beside it tells its values as the program's
// schemas tell those of the program's files. One without a schema has the values it gives, each
// of which stays of its kind.

#include "studio/core/project.h"

#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::studio {

/// Whether `path` is a data file of a pack's own, which a script can read.
bool is_own_data_file(std::string_view path);

/// The schema beside the data file `path` with the changes held, or null where it has none; an
/// error, as a sentence, where the schema cannot be used.
core::result<std::shared_ptr<const nlohmann::ordered_json>> own_schema(const project& pack,
                                                                       const std::string& path);

/// Why the data file `path` may not hold `after` in the place of `before`, as a sentence: it is no
/// data file any more, or is not as its schema says at a place where it was. Nothing where it may.
std::optional<std::string> own_data_fault(const project& pack, const std::string& path,
                                          const std::string& before, const std::string& after);

} // namespace starspeed::studio
