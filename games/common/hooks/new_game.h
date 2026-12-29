#pragma once
// Where a new game starts. The original games start in the cockpit, in their opening fight; a game
// that gives `rules/new_game.json` names the place instead: any screen it can show, a room, a 3D
// scene, a sequence or a page of its menus, or several of them one after another.
#include <cstddef>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::hooks {

/// One place a new game opens.
struct new_game_place {
    enum class kind {
        room,     ///< the room `name`, entered by `entry` (empty: none) with `arguments`
        scene3d,  ///< the 3D scene `name`, played with `arguments`
        sequence, ///< the sequence `name` (sequences/<name>.json)
        screen,   ///< the screen `name` of the game's catalogue, asked for with `numbers`, `texts`
        page,     ///< the page `name` of the game's menus (menus.json)
    };
    kind what = kind::screen;
    std::string name;
    std::string entry;
    std::string arguments; ///< as JSON (empty: none)
    std::map<std::string, int, std::less<>> numbers;
    std::map<std::string, std::string, std::less<>> texts;

    friend bool operator==(const new_game_place&, const new_game_place&) = default;
};

struct new_game_start {
    /// The most places one after another.
    static constexpr std::size_t most_places = 16;

    /// The places, in the order they open: each opens as the one before it is left (none: a new
    /// game starts as it does without the file).
    std::vector<new_game_place> places;
    /// The system the ship is at, by its name (empty: the first of the cluster).
    std::string system;

    friend bool operator==(const new_game_start&, const new_game_start&) = default;
};

/// The key a place of this kind is written with (`room`, `scene3d`, `sequence`, `screen`, `page`).
std::string_view key_of(new_game_place::kind what);

/// Sets `out` from the object of a `rules/new_game.json`: `starts` (a place, or a list of 1 to 16
/// of them) and optionally `system`. Throws `std::runtime_error` naming the place if it is not one;
/// `out` is then as it was.
void read_new_game(const nlohmann::json& file, new_game_start& out);

} // namespace starspeed::games::hooks
