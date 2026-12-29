#pragma once
// The words the studio shows, by key: the window's (app/studio/lang/en.json) and those of its
// commands (app/studio/lang/commands/en.json), both built into the program. Files of words beside
// the program are laid over them, so that a key they have not is shown in English. See
// docs/modding/words.md.

#include "core/words.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// The words of `key` (the key itself, where no language has it).
const std::string& tr(std::string_view key);

/// The words of `key`, with `{0}`, `{1}` and on replaced by `values`.
std::string tr(std::string_view key, std::initializer_list<core::word_value> values);

/// Whether the English words have `key`.
bool has_words(std::string_view key);

/// Takes the words from here on from the files of `language` beside the program, in `program`:
/// the studio's and the game's (`core::load_words`). Returns a warning for each that cannot be
/// used.
std::vector<std::string> load_language(const std::filesystem::path& program,
                                       const std::string& language);

} // namespace starspeed::studio
