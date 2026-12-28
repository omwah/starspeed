#pragma once
// Reading a glTF model: the triangles of its meshes, in the place each node puts them.

#include "core/bytes.h"
#include "core/error.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace starspeed::formats {

/// The triangles of one primitive of a model, with its node's place applied.
struct gltf_mesh {
    std::string name;
    std::string material; ///< the material's name, or empty
    std::vector<std::array<float, 3>> positions;
    std::vector<std::array<float, 3>> normals;  ///< empty, or one for each position
    std::vector<std::array<float, 2>> uvs;      ///< empty, or one for each position
    std::vector<std::uint32_t> indices;         ///< three for each triangle
    std::array<float, 4> colour = {1, 1, 1, 1}; ///< the material's base colour
    int texture = -1; ///< the index in `gltf_model::images` of its base colour picture, or -1
    /// The material's emissive colour (red, green, blue), or none: it gives light of its own.
    std::array<float, 3> emissive = {0, 0, 0};
    /// The material's colour run (its `extras.colours`: one to eight rows of red, green and blue,
    /// 0 to 255), or none: the colours a face steps through as it turns to the light, the first
    /// what it shows turned away from it. Anything else there is read as none.
    std::vector<std::array<std::uint8_t, 3>> run;
};

/// A model read from a glTF file.
struct gltf_model {
    std::vector<gltf_mesh> meshes;
    /// The pictures meshes are painted with: the bytes of each (a PNG or JPEG file) as the model
    /// holds them.
    std::vector<core::byte_vector> images;
};

/// Reads a binary glTF file (.glb), or a text one whose data is inside it (as base64). A file that
/// names others, or is cut short, or has an index beyond its data, or more than a million
/// triangles, or a coordinate that is no finite number, is refused.
core::result<gltf_model> decode_gltf(std::span<const std::uint8_t> file);

} // namespace starspeed::formats
