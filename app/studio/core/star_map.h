#pragma once
// The star map in three dimensions of a pack: what its file `content/star_map.json` says, how each
// system looks by it, and a picture of it as the game draws it.

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::studio {

struct held_game;

inline constexpr std::string_view star_map_file = "content/star_map.json";

/// The `<name>` of the small picture that the studio makes of the sun of the system `key` (the name
/// its files call it by): `new_haven` for `new haven`.
std::string sun_picture_name(std::string key);
/// Whether `path` is where the studio puts the small picture of a sun, `pictures/suns/<name>.png`.
bool is_sun_picture(std::string_view path);
/// Whether `bytes` begin as a PNG picture's do.
bool is_png(std::string_view bytes);

/// How a picture of the map is taken.
struct star_map_shot {
    /// How far it is turned and how steeply it is looked down on, in degrees (none: as it opens).
    std::optional<double> yaw, tilt;
    int size = 0; ///< the longer side at most, in pixels (0: as the game draws it)
};

/// Why the pack has no star map in three dimensions, as a sentence; none where it has one.
std::optional<std::string> no_star_map(const held_game& game);

/// The answer of `starmap.show`: `look`, what the file says; `systems`, each with its colour, size,
/// shape, picture and frame, and what each is set by; `lines`, those the file lists.
nlohmann::ordered_json star_map_shown(const held_game& game);

} // namespace starspeed::studio
