#pragma once

#include "core/bytes.h"
#include "core/error.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::formats {

/// A 3D model catalog (`*3D.ZDT`, once unpacked): a list of objects, each with levels of detail.
///
///   u16 count, then u16 offset of each object's detail table
///   detail table: pairs (u16 limit, u16 offset); the last has a limit of 0x8000 or more
///   model: u16 radius, u16 parts, (parts-1) x (angle slot:u8, axis:u8), (parts-1) x pivot (3 x
///   i16),
///          i16 vertex count, i16 face count (negative: faces are ordered by a BSP tree),
///          face records, per-face vertex lists, [BSP tree], vertices, edges, face drawing lists
struct model_condition {
    std::uint8_t slot = 0; ///< which animation value is tested
    std::int8_t want = 0;  ///< the value it must have
};

/// What precedes a face's normal in its record: a switch of the part its light and camera vectors
/// are taken from, or a condition on an animation value.
struct model_face_prefix {
    enum class kind { part, condition } what = kind::part;
    std::uint8_t part = 0;
    model_condition condition;
};

struct model_face {
    std::vector<model_face_prefix> prefix;
    std::int16_t nx = 0, ny = 0, nz = 0;
    std::int32_t distance = 0;          ///< plane constant, in the model's 32-bit scale
    std::vector<std::uint8_t> vertices; ///< the vertices this face needs when it is visible
    std::uint16_t list = 0;             ///< offset of the face's drawing list in `model::data`
};

struct model_vertex {
    std::int16_t x = 0, y = 0, z = 0;
    std::uint8_t part = 0; ///< the part whose matrix transforms it
};

struct model_edge {
    std::uint8_t a = 0, b = 0;
};

/// One command of a face drawing list.
struct model_command {
    enum class kind { polygon, lines, points, condition, end } what = kind::end;
    std::vector<std::uint8_t> items; ///< polygon/lines: edge numbers; points: vertex numbers
    std::uint8_t color = 0;          ///< index into the object's colour table
    model_condition condition; ///< for `condition`: the next command is skipped unless it holds
};

struct model {
    std::uint16_t radius = 0;
    std::uint16_t part_count = 0;
    struct part_link {
        std::uint8_t angle_slot = 0, axis = 0;
        std::array<std::int16_t, 3> pivot{};
    };
    std::vector<part_link> parts; ///< parts after the first
    std::int16_t vertex_count =
        0; ///< negative: the vertices are indices into a table the game provides
    std::int16_t face_count = 0; ///< negative: BSP ordered
    std::vector<model_face> faces;
    std::vector<std::uint8_t> bsp; ///< root node, then two child bytes per node (0xFF none)
    std::vector<model_vertex> vertices;
    std::vector<std::uint8_t> vertex_refs; ///< when `vertex_count` is negative
    std::vector<model_edge> edges;
    std::vector<std::vector<model_command>>
        lists;              ///< one drawing list per face, or the single list
    core::byte_vector data; ///< the whole catalog (the renderer reads streams by offset)
};

struct model_lod {
    std::uint16_t limit = 0; ///< used while the viewing distance does not exceed it
    std::uint16_t offset = 0;
    model body;
};

struct model_object {
    std::vector<model_lod> detail;
};

struct model_catalog {
    std::vector<model_object> objects;
    std::string
        name; ///< the name it is known by as content (as a rule its file's), set by who loads it
};

/// Decodes an unpacked catalog.
core::result<model_catalog> parse_model_catalog(core::byte_view unpacked);

/// The level of detail drawn at `distance` (the first whose limit is not exceeded; the last if
/// none).
const model_lod& model_lod_for(const model_object& object, std::uint16_t distance);

/// The limit that marks an object's second level as its plain version, which the lowest graphics detail draws at
/// every distance.
inline constexpr std::uint16_t plain_lod_limit = 0x8001;

/// The level drawn at the lowest graphics detail: the plain version where the object has one.
const model_lod& plain_model_lod_for(const model_object& object, std::uint16_t distance);

} // namespace starspeed::formats
