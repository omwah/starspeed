#pragma once
// The words the studio's window shows, by key. The English ones (app/studio/lang/en.json) are
// built into the program; a language file beside the program is laid over them, so that a key it
// has not is shown in English. See docs/modding/experimental/studio.md, "Words".

#include "core/error.h"

#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>

namespace starspeed::studio {

/// The words of `key` (the key itself, where no language has it).
const std::string& tr(std::string_view key);

/// The words of `key`, with `{0}`, `{1}` and on replaced by `values`.
std::string tr(std::string_view key, std::initializer_list<std::string_view> values);

/// Whether the English words have `key`.
bool has_words(std::string_view key);

/// Takes the words from here on from English with `<dir>/en.json` and then `<dir>/<language>.json`
/// over them. A file that is not there is passed over; one that is no object of texts is refused,
/// and leaves the words as they were.
core::result<void> load_language(const std::filesystem::path& dir, const std::string& language);

} // namespace starspeed::studio
