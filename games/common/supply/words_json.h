#pragma once
// The game's words in JSON, and the changes mods make to them.

#include "core/error.h"
#include "games/common/supply/fight_words.h"
#include "games/common/supply/screen_words.h"
#include "games/common/supply/world_names.h"
#include "vfs/vfs.h"

#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::games::supply {

/// The families of words that mods change, each by the file `content/<family>.json`.
nlohmann::json words_to_json(const fight_words& words);
nlohmann::json words_to_json(const world_names& words);
nlohmann::json words_to_json(const screen_words& words);

/// Changes `base` by `patch`: an object of the same shape, of which only what is named changes
/// (a list is given whole). Anything `base` does not have, a value of another kind, or a null is
/// refused, with `where` and the key named.
core::result<void> patch_words(nlohmann::json& base, const nlohmann::json& patch,
                               const std::string& where);

/// Reads the changes the files hold, each layer over the one before, and makes them. Nothing is
/// asked for that no mod gave.
core::result<void> apply_word_changes(const vfs::vfs& files, fight_words& words);
core::result<void> apply_word_changes(const vfs::vfs& files, world_names& words);
core::result<void> apply_word_changes(const vfs::vfs& files, screen_words& words);

} // namespace starspeed::games::supply
