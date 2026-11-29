#pragma once

#include "content/tables.h"
#include "core/error.h"
#include "formats/original/exe.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::import {

/// How one column of a record array is stored.
enum class field_type { u8, i8, u16, i16, u32, i32, cstring_ptr };

struct field_spec {
    std::string name;
    field_type type = field_type::u16;
    std::uint32_t offset = 0; ///< within the record
};

/// An array of near pointers (16-bit offsets in the data segment) to
/// NUL-terminated strings. Entry i becomes the string `<id>.<i>`.
struct string_array_spec {
    std::string id;
    std::uint16_t offset = 0;
    std::uint32_t count = 0;
    std::uint32_t stride = 2; ///< bytes between entries (the pointer is the first two)
};

/// An array of fixed-size records in the data segment.
struct table_spec {
    std::string id;
    std::uint16_t offset = 0;
    std::uint32_t count = 0;
    std::uint32_t stride = 0;
    std::vector<field_spec> fields;
};

/// An array of fixed-size records kept as raw bytes (for tables whose columns are numerous or
/// positional: price rows, grids). Row i is `blobs[id][i]`.
struct blob_table_spec {
    std::string id;
    std::uint16_t segment = 0; ///< a far data segment; 0 is the default data segment
    std::uint16_t offset = 0;
    std::uint32_t count = 0;
    std::uint32_t stride = 0;
};

/// Where a build keeps its data. A manifest holds only locations and layouts,
/// never any of the game's data, so it can be shipped with the engine.
///
///     build = "lightspeed-1990"
///
///     [[string_array]]
///     id = "species.name"        # strings species.name.0, species.name.1, ...
///     offset = 0x2EA          # data-segment offset of the pointer array
///     count = 17
///
///     [[blob_table]]          # records kept as raw bytes (optional segment, counted from the
///     image start, for far data) id = "trade.price" offset = 0x6950 count = 17 stride = 46
///
///     [[table]]
///     id = "species.record"
///     offset = 0x1234
///     count = 17
///     stride = 12
///     fields = [
///       { name = "standing", type = "i16", offset = 0 },
///       { name = "title",    type = "cstring_ptr", offset = 2 },
///     ]
struct import_manifest {
    std::string build;
    std::vector<string_array_spec> string_arrays;
    std::vector<table_spec> tables;
    std::vector<blob_table_spec> blob_tables;
};

core::result<import_manifest> parse_import_manifest(std::string_view toml_text);

/// The manifest shipped for a build id (see games/*/manifest.toml), or an
/// error if none exists for it yet.
core::result<import_manifest> shipped_manifest(std::string_view build_id);

/// Reads the manifest's strings and tables out of the program image.
/// Every pointer and record is bounds-checked; a manifest that does not match
/// the file is an error naming the offending entry, not garbage.
core::result<content::game_content> extract_content(const formats::program_image& prog,
                                                    const import_manifest& manifest);

} // namespace starspeed::import
