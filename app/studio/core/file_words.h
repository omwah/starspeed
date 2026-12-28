#pragma once
// The words of a pack's files, for whoever looks for what mentions a thing: the texts and numbers
// of a JSON file and the texts of a script, each with its line.

#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// A text or a number of a file.
struct value_in {
    int line = 0;
    std::string text;
    std::vector<std::string> path; ///< the keys and places it is under (a script's has none)
    bool key = false;              ///< the name of a member
    bool number = false;
};

/// The values of a JSON file that can be read, in order, each with its line.
std::vector<value_in> values_of(std::string_view text);

/// A script without its comments (its lines stay where they are), and the texts between quotes.
std::string without_comments(std::string_view text, std::vector<value_in>& texts);

/// Whether `text` has `word` as a word of its own.
bool has_word(std::string_view text, std::string_view word);

std::vector<std::string> lines_of(std::string_view text);

/// The line `number` (from 1) without the blanks about it.
std::string bare_line(const std::vector<std::string>& lines, int number);

/// The start of a long text, on one line.
std::string shortened(std::string text);

} // namespace starspeed::studio
