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
/// The original's texts carry the line breaks of its own text window: a carriage return (or
/// CR LF) at the end of each short line, and words hyphenated across the break ("guaran-" CR
/// "tees"). This joins the lines into running text: a hyphen before a break is dropped so the
/// word is whole again, any other break becomes a single space, and runs of spaces collapse.
/// (A genuinely hyphenated word split exactly at its hyphen is joined too; the original's
/// layout does not say them apart.)
std::string unwrap_text(std::string_view text);

std::vector<text_run> find_text_runs(core::byte_view file, std::size_t min_length = 4);

}  // namespace starspeed::formats
