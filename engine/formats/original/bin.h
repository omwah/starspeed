#pragma once

#include <string>
#include <vector>

#include "core/bytes.h"

namespace starspeed::formats {

/// A run of printable text found inside a `.BIN` data file.
struct text_run {
    std::size_t offset = 0;
    std::string text;
};

/// `.BIN` files hold the aliens' dialogue as record tables whose records point
/// at plain-text strings. The record structure belongs to the dialog engine;
/// this helper only lists the readable strings (each at least `min_length`
/// printable ASCII characters, including spaces and newlines) and where they are.
std::vector<text_run> find_text_runs(core::byte_view file, std::size_t min_length = 4);

}  // namespace starspeed::formats
