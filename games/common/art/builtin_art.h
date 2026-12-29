#pragma once
// The pictures built into the program for the pages a pack gets by default (goods, planets, and the
// marks of menus and frames), so that a pack with no pictures of its own is not bare. They are made
// from Kenney's CC0 kits by the scripts in tools/; ASSETS.toml and LICENSE say what each is of.

#include "content/content.h"

#include <string>
#include <string_view>

namespace starspeed::games::art {

/// A file of this directory ("goods/rope.png"), as built into the program; empty for one there is
/// not.
std::string_view builtin_file(std::string_view name);

/// The built-in picture of that name ("goods/rope", "planets/3", "marks/talk") in full colour, or
/// null. It is read once and kept for the run.
const content::image* builtin_picture(std::string_view name);

/// How many planets there are ("planets/0" and on).
inline constexpr int builtin_planets = 10;

} // namespace starspeed::games::art
