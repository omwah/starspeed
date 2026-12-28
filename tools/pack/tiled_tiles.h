#pragma once
// The tiles of a Tiled map, for `starspeed-pack room import`: reading its tilesets (kept in the
// map, or in a
// `.tsj` or `.tsx` file beside it) and drawing its tile layers into one picture, the room's
// backdrop. docs/modding/experimental/tiled-rooms.md tells what is drawn and what is refused.

#include "content/content.h"
#include "core/error.h"

#include <cstdint>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::tools::pack {

/// The technical ceilings of tiles, kept only so that a damaged or hostile map cannot run the
/// import out of memory or time.
namespace tile_ceilings {
inline constexpr std::size_t file_bytes = 16u << 20;       ///< a tileset file's size
inline constexpr int nesting = 64;                         ///< parts inside each other in one
inline constexpr std::size_t tilesets = 256;               ///< tilesets of a map
inline constexpr std::uint64_t all_file_bytes = 64u << 20; ///< the tileset files, all together
inline constexpr std::size_t tiles = 1u << 16; ///< tiles the tilesets list one by one, all together
inline constexpr std::size_t cells = 1u << 20; ///< cells of a tile layer
inline constexpr long long tile_side = 4096;   ///< a tile's width or height, in pixels
inline constexpr std::uint64_t sheet_pixels = 1u << 24; ///< the tilesets' pictures, all together
inline constexpr std::size_t pictures = 4096;           ///< pictures of all the tilesets together
inline constexpr std::uint64_t drawn_pixels = 1u << 28; ///< pixels drawn, all the layers' together
} // namespace tile_ceilings

/// One layer drawn into the backdrop, the lowest first: a tile layer's cells, or an image layer's
/// picture.
struct drawn_layer {
    std::string told;                 ///< "layer 'ground'"
    std::vector<std::uint32_t> cells; ///< Tiled's number of each cell's tile, row by row
    std::filesystem::path picture;    ///< an image layer's picture; else empty
    int opacity = 255; ///< Tiled's Opacity of the layer, 0 (clear) to 255; only of full colour
};

/// The map the layers are of.
struct tile_grid {
    int across = 0, down = 0;                  ///< cells
    int tile_width = 0, tile_height = 0;       ///< a cell's size, in pixels
    std::string order = "right-down";          ///< Tiled's order of drawing the cells
    std::filesystem::path folder;              ///< the map's, which its files' paths are read from
    std::optional<std::filesystem::path> pack; ///< the pack its files must lie in, if any
    std::optional<content::palette> palette;   ///< the game's palette, where it is known
    bool full_colour = false; ///< drawn in red, green, blue and alpha, not on the palette
};

/// The layers drawn into one picture.
struct drawn_tiles {
    content::image picture; ///< of the map's size: a palette picture, or one in full colour
    std::vector<std::filesystem::path> files; ///< the files read for it, each once, in order
    std::vector<std::string> notes;           ///< what is told beside it
};

/// Draws `layers` with the tilesets of the map (`tilesets`, its list as Tiled writes it). Only the
/// tilesets that a cell names are read, and of a collection only the pictures of such tiles. An
/// error says where in the map it is, then what is wrong.
core::result<drawn_tiles> draw_tiles(const nlohmann::json& tilesets,
                                     const std::vector<drawn_layer>& layers, const tile_grid& grid);

/// Reads the text of a tileset file of Tiled's own XML form (`.tsx`) into the form of its JSON one
/// (`.tsj`), with the parts of it that drawing tiles needs. It is a reader of the plain XML that
/// Tiled writes: a text that declares a document type or entities of its own is refused.
core::result<nlohmann::json> tileset_of_xml(std::string_view text);

/// The files the tilesets of the map `map` (a Tiled map's JSON text, in `folder`) name: each
/// tileset file and every picture of a tileset, a tile drawn from it or not. What cannot be read,
/// or lies outside `pack`, is passed over.
std::vector<std::filesystem::path> tileset_files(std::string_view map,
                                                 const std::filesystem::path& folder,
                                                 const std::filesystem::path& pack);

/// A path from UTF-8 text, and a path as UTF-8 text with `/`: a path's own `string()` is of the
/// system's code page on Windows, and throws for a name that page has not.
std::filesystem::path path_of_utf8(std::string_view text);
std::string utf8_of_path(const std::filesystem::path& path);

/// Whether the last part of `path` ends in `ending` (`.png`), its letters large or small.
bool has_ending(const std::filesystem::path& path, std::string_view ending);

/// How deep the objects and lists of a JSON text go (its strings left out), counted without reading
/// it as JSON; it stops counting past `most`.
int depth_of(std::string_view text, int most);

/// The bytes of a file of at most `most` bytes, or why not, told as of `shown`.
core::result<std::string> read_bounded(const std::filesystem::path& path, std::uintmax_t most,
                                       const std::string& shown);

/// Words of a map's (a name, a path, a class) as they are told in a message: a control character
/// (NUL, ESC...) as \xNN, and text that is no UTF-8 as its bytes so; cut to 80 bytes.
std::string printable(std::string_view text);

} // namespace starspeed::tools::pack
