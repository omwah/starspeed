#pragma once

#include "core/bytes.h"
#include "core/error.h"

#include <string>
#include <vector>

namespace starspeed::formats {

/// Parses a file that is a numbered list of texts (`ENDING.BIN`, `OPENING.BIN`).
///
/// Layout (little-endian): count:u16, count offsets:u16, size:u16, then `size` bytes of NUL
/// terminated texts the offsets point into (relative to their start). One NUL byte, the last text's
/// terminator, may follow. The texts are returned as stored, in the order of the offsets.
///
/// The file's size must be exactly what its header says, and every offset inside the texts.
core::result<std::vector<std::string>> parse_text_list(core::byte_view file);

} // namespace starspeed::formats
