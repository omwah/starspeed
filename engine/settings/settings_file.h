#pragma once

#include "settings/settings.h"

#include <filesystem>
#include <string>
#include <string_view>

/// The settings file on disk. The program changes only the lines of the settings it changes: comments, order,
/// unknown keys and everything else a person wrote stay as they are.
namespace starspeed::settings {

/// Where the settings file is when none is named: `starspeed/settings.toml` in the user's configuration folder
/// (`$XDG_CONFIG_HOME`, else `~/.config`, else `%APPDATA%`). Empty when none of those is known.
std::filesystem::path default_settings_file();

/// Where the program keeps its own data (its saved games and its `mt32-roms` folder): `starspeed` in
/// `$XDG_DATA_HOME` (as it is, even when empty), else `~/.local/share/starspeed`, else `starspeed` in
/// `%APPDATA%`, else the folder `saves`.
std::filesystem::path default_data_dir();

/// `text` with the settings that differ between `before` and `after` set to those of `after` (a binding that is no
/// longer overridden loses its line). Fails if `text` does not parse, or cannot be changed without harm.
core::result<std::string> edit_settings(std::string_view text, const settings& before, const settings& after);

/// Makes the changes from `before` to `after` in the file at `file`, creating it (and its folder) if there is none.
/// The file is read afresh, so that what was written in it meanwhile stays; one that does not parse is left alone.
/// The new text takes the old file's place in one step.
core::result<void> save_settings(const std::filesystem::path& file, const settings& before, const settings& after);

} // namespace starspeed::settings
