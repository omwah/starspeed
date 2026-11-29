#pragma once

#include "content/content.h"

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace starspeed::content {

/// One value in a data table: a number or a piece of text.
using cell = std::variant<std::int64_t, std::string>;

/// Rows of named columns: the neutral form of the original's record arrays
/// (species records, price tables, ...). Mods can replace a table by name.
struct data_table {
    std::vector<std::string> columns;
    std::vector<std::vector<cell>> rows;

    /// Index of a column, or -1.
    int column(const std::string& name) const {
        for (std::size_t i = 0; i < columns.size(); ++i) {
            if (columns[i] == name)
                return static_cast<int>(i);
        }
        return -1;
    }
    /// The integer in `row`, `name`; 0 if the column is missing or holds text.
    std::int64_t integer(std::size_t row, const std::string& name) const {
        const int c = column(name);
        if (c < 0 || row >= rows.size())
            return 0;
        const auto* v = std::get_if<std::int64_t>(&rows[row][static_cast<std::size_t>(c)]);
        return v ? *v : 0;
    }
    /// The text in `row`, `name`; empty if the column is missing or holds a number.
    const std::string& text(std::size_t row, const std::string& name) const {
        static const std::string none;
        const int c = column(name);
        if (c < 0 || row >= rows.size())
            return none;
        const auto* v = std::get_if<std::string>(&rows[row][static_cast<std::size_t>(c)]);
        return v ? *v : none;
    }
};

/// Everything the importer pulls out of the game's program file.
struct game_content {
    string_table strings;
    std::map<std::string, data_table> tables;
    /// Arrays of fixed-size records kept as raw bytes (price rows, grids): `blobs[id][row]`.
    std::map<std::string, std::vector<std::vector<std::uint8_t>>> blobs;
    /// Where each blob was read from (its manifest offset), for the blobs whose contents point into themselves.
    std::map<std::string, std::uint16_t> blob_offsets;
};

} // namespace starspeed::content
