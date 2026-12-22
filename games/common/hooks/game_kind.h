#pragma once
// Which kind of game a run is: one of the original games, or a game made of files (a pack). It is
// decided once, as the game's host is opened (`host::game_host::open` or `open_pack`), and picks
// what each side of the program makes for the game (games/builtin_modules.h); nothing else tests
// it.

#include <cstdint>

namespace starspeed::games::hooks {

enum class game_kind : std::uint8_t {
    original, ///< one of the original games: their side's fights, opening, saved games
    pack,     ///< a game made of files: the wide side's fights, scenes and rooms
};

} // namespace starspeed::games::hooks
