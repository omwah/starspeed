#pragma once

#include "games/common/campaign/ending_report.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// The words the ending is made of: the 52 strings of its data file (`ending.bin`: the 17 species'
/// names, the phrases and the two clusters' names), and the short pieces the program itself holds
/// (the words of the time taken and the lines that close the page, in the program's order).
struct ending_words {
    std::vector<std::string> file;
    std::vector<std::string> program;
    static constexpr std::size_t file_count = 52, program_count = 22;
    bool complete() const { return file.size() >= file_count && program.size() >= program_count; }
};

/// The strings of `ending.bin`: a count, that many offsets, the size of the text, then the NUL-ended
/// strings the offsets point into. Empty if the file is not of that shape.
std::vector<std::string> parse_ending_strings(const std::vector<std::uint8_t>& file);
/// The program's own pieces, a run of NUL-ended strings.
std::vector<std::string> split_strings(const std::vector<std::uint8_t>& bytes);

/// The page of the ending, as paragraphs (not yet broken into lines), and the line that asks for a
/// key.
struct ending_page {
    std::vector<std::string> paragraphs;
    std::string prompt;
    std::string narration; ///< Hyperspeed: the line set over the scene while the mother ship arrives
    /// Hyperspeed: after the colours have changed, these are set over the planet and a key is waited for
    /// (instead of the planet being carried off).
    std::string closing_title, closing_line;
    /// A pack's outcome that gives its picture and no words: there is no page, and the scene goes
    /// on to the planet.
    bool picture_only = false;
    /// Hyperspeed: an animation played after that, to its end or a key (its file's name; empty for none).
    std::string closing_scene;
};
ending_page make_ending_page(const ending_state& state, const ending_words& words,
                             const ending_outcome& outcome);

} // namespace starspeed::games::common
