#pragma once
// The schema a pack gives a data file of its own (`data/<name>.schema.json` beside
// `data/<name>.json`, see games/common/supply/pack_data.h): a JSON Schema in which only the
// features are taken that starspeed-studio shows and asks for, so that what the checker demands of
// a file is what the editor tells a person. Any other feature is a fault of the schema's.

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::games::pack {

/// What is wrong at a place of a schema or of a data file.
struct data_fault {
    std::string at;   ///< the keys and the numbers that lead to it, with `/` between (empty: all)
    std::string what; ///< a sentence
    friend bool operator==(const data_fault&, const data_fault&) = default;
};

/// What the program does not take in `schema`, which lies no deeper than a data file may. One with
/// no faults can be given to `data_faults` and to the studio.
std::vector<data_fault> schema_faults(const nlohmann::ordered_json& schema);

/// Where the data file `doc` is not as `schema`, one without faults, says.
std::vector<data_fault> data_faults(const nlohmann::ordered_json& schema,
                                    const nlohmann::ordered_json& doc);

} // namespace starspeed::games::pack
