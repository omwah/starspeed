#pragma once

#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/error.h"

namespace starspeed::formats {

/// One member of a `.CAT` catalog (for example PAL3D.CAT, a set of palettes).
struct cat_entry {
    std::string name;       ///< up to 12 characters
    std::uint32_t size = 0;
    std::uint32_t offset = 0;  ///< from the start of the catalog file
};

/// Parses a catalog directory: `count:u16`, then `count` 24-byte entries
/// `name[12] (NUL padded), u32 (unused), u32 size, u32 offset`.
/// Fails if any member lies outside the file.
core::result<std::vector<cat_entry>> parse_cat(core::byte_view file);

/// The bytes of one member.
core::byte_view cat_member(core::byte_view file, const cat_entry& e);

}  // namespace starspeed::formats
