#pragma once
// Words a pack has at more than one place. `tools/made_files.json` says where: "same_words" are
// pairs of places that a person keeps alike, and a tool's "words" are the places it reads words at
// and those it writes them to as they are. A change of the words at one place is made at the
// others too, so that what the tools write stays what they would write.
//
// A place is a file, `#` and a place in it as json_edit.h names it, in which a part may be `*` for
// any. Every text at the place or below it is meant. The words of a script, which has no places,
// are those between quotes, and their place is told as `text 3`, the third.

#include "studio/core/made_files.h"

#include <compare>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// Where words are: a file of the pack and a place in it, a list's elements by their numbers.
struct word_at {
    std::string file, at;
    auto operator<=>(const word_at&) const = default;
};

/// The same words at two places. Where the tool `tool` copies them, `from` is what it reads;
/// where it is empty, a person keeps the two alike.
struct word_link {
    word_at from, to;
    std::string tool;
};

/// The text of a file of the pack, or null where it has none.
using file_text = std::function<const std::string*(const std::string& file)>;

/// The links of the pack's words as they are. A tool's are found by the words: those that `to` has
/// as often as `from`, in the same order. Two places that a person keeps alike are linked where
/// their words differ too.
std::vector<word_link> links_of(const std::vector<maker>& makers,
                                const std::vector<std::pair<std::string, std::string>>& same_words,
                                const file_text& read);

/// The texts of `text`, the JSON file or script `file`, at `pattern` (empty: all of them).
std::vector<std::pair<std::string, std::string>>
texts_at(std::string_view file, std::string_view text, std::string_view pattern = {});

/// The text at a place of a file as `word_at` names it; none where there is none.
std::optional<std::string> text_at(std::string_view file, std::string_view text,
                                   std::string_view at);
/// The file with `words` as the text at the place, all else as it was.
core::result<std::string> with_text_at(std::string_view file, std::string_view text,
                                       std::string_view at, const std::string& words);

/// A place at which two texts of a JSON file are not the same: a text that is another one, or
/// (`words` false) anything else that is another, there or not there.
struct difference {
    std::string at;
    bool words = false;
    std::string was, now;
};
std::vector<difference> differences(std::string_view before, std::string_view after);

/// Whether the change of the file `path`, which the tool writes, is only of words it copies.
bool only_copied_words_differ(const maker& tool, std::string_view path, std::string_view before,
                              std::string_view after);

/// Whether the place `at` of the file `path` is the one `pattern` names, below it or above it.
bool touches(std::string_view pattern, std::string_view path, std::string_view at);

} // namespace starspeed::studio
