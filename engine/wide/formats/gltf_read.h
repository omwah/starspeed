#pragma once
// Reading a glTF model: the triangles of its meshes, in the place each node puts them.

#include "core/bytes.h"
#include "core/error.h"
#include "wide/formats/model_motion.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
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
    /// Of a material whose picture cuts holes in it (alpha mode MASK): what its alpha times the
    /// base colour's is to come to for the mesh to be there (0: nothing is cut out of it).
    float cutoff = 0;
    /// The material's emissive colour (red, green, blue), or none: it gives light of its own.
    std::array<float, 3> emissive = {0, 0, 0};
    /// The material's colour run (its `extras.colours`: one to eight rows of red, green and blue,
    /// 0 to 255), or none: the colours a face steps through as it turns to the light, the first
    /// what it shows turned away from it. Anything else there is read as none.
    std::vector<std::array<std::uint8_t, 3>> run;
    /// The part of the model's tree (`gltf_model::motion`) the mesh is, or -1.
    int node = -1;
    /// The skin that bends it (in `model_motion::skins`), or -1, and how much each joint of the
    /// skin has of each point: those of point n are `pulls[pulls_from[n]]` up to, not with,
    /// `pulls[pulls_from[n + 1]]`, and come to 1 (none: the point goes with the mesh's own part).
    struct pull {
        std::uint32_t joint = 0; ///< in the skin's `joints`
        float weight = 0;
    };
    int skin = -1;
    std::vector<std::uint32_t> pulls_from;
    std::vector<pull> pulls;
    /// Where its points were taken from its own space, if not to where its part is: a mesh that a
    /// skin bends is where the skin's joints have it, whatever the place of its part says.
    std::optional<affine> laid;
    /// The shapes its points can take (those of its part, `motion_node::shapes`), and how far the
    /// whole of each moves a point and tips its normal from where they are here: those of point n
    /// are `shifts[shifts_from[n]]` up to, not with, `shifts[shifts_from[n + 1]]` (both lists
    /// empty: it has no shapes). What the file leaves it in of them is in its points already.
    struct shift {
        std::uint32_t shape = 0; ///< in the part's `shapes`
        std::array<float, 3> by{}, tip{};
    };
    std::vector<std::uint32_t> shifts_from;
    std::vector<shift> shifts;
};

/// A model read from a glTF file.
struct gltf_model {
    std::vector<gltf_mesh> meshes;
    /// The pictures meshes are painted with: the bytes of each (a PNG or JPEG file, see
    /// `decode_picture`) as the model holds them, and what each is called (its name in the file, or
    /// its number from 1).
    std::vector<core::byte_vector> images;
    std::vector<std::string> image_names;
    /// Why a picture has no bytes, a sentence each (empty: it has).
    std::vector<std::string> image_faults;
    /// The model's parts, skins and clips (null: what the file says of them is damaged, and
    /// `motion_fault` tells how, in a sentence; the model is then whole, and still).
    std::shared_ptr<const model_motion> motion;
    std::string motion_fault;
    /// What the file holds that the game makes nothing of, a sentence each: shapes of a mesh whose
    /// numbers are damaged, cameras, lights, a picture's own shift on a mesh.
    std::vector<std::string> ignored;
};

/// What moves in a model, without its meshes and pictures.
struct gltf_motion {
    std::shared_ptr<const model_motion> motion; ///< (as `gltf_model::motion`)
    std::string motion_fault;
    /// What of its clips is left out, a sentence each: shapes moved by damaged numbers.
    std::vector<std::string> ignored;
};

/// Reads a binary glTF file (.glb), or a text one whose data is inside it (as base64). A file that
/// names others, or is cut short, or has an index beyond its data, or more than a million
/// triangles, or a coordinate that is no finite number, is refused.
/// What moves in the model never has it refused: see `gltf_model::motion_fault`.
core::result<gltf_model> decode_gltf(std::span<const std::uint8_t> file);

/// Reads the parts, skins and clips of such a file alone.
core::result<gltf_motion> decode_gltf_motion(std::span<const std::uint8_t> file);

} // namespace starspeed::formats
