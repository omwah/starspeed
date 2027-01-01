#pragma once
// Models a game gives as meshes (glTF): a list of them by name, and the stand-in each has in the
// catalogue of models the fights, the viewer and the cockpit ask for.

#include "core/bytes.h"
#include "core/error.h"
#include "formats/original/model.h"
#include "games/common/supply/model_moves.h"
#include "render/gpu_surface.h"
#include "wide/formats/gltf_read.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// The most meshes in a list: a model's number is seven bits.
constexpr std::size_t mesh_list_most = 128;

/// The most coarser forms one mesh has.
constexpr std::size_t mesh_levels_most = 8;

/// A coarser form of a mesh: the file of its glTF model, and the radius in pixels of the picture
/// under which it is drawn in the mesh's place.
struct mesh_level_entry {
    std::string file;
    int under = 0;
    friend bool operator==(const mesh_level_entry&, const mesh_level_entry&) = default;
};

/// One mesh of a list: what it is called, the file of its glTF model (a plain name, a `.glb`), the
/// scale that turns its points into the game's units, and its radius in those units (what the
/// ship viewer sizes it by).
struct mesh_entry {
    std::string name, file;
    float scale = 1.0f;
    int radius = 1;
    /// How far in front of another face, in the file's own units (before `scale`), a face lies
    /// over it and is drawn as on it (`present::raise_decals`); 0: none is.
    double decal_gap = 0;
    /// Its surface closes on itself everywhere, each face's corners running anticlockwise as seen
    /// from outside: the painters leave out the faces turned away from the eye.
    bool closed = false;
    /// A world: the light moves evenly over it, in place of a step to a face
    /// (`present::light_evenly`).
    bool smooth = false;
    /// The picture the mesh is painted from as a smooth ball (a plain name, a `.png`; see
    /// `present::ball_levels`), or none: its radius is that of the mesh's farthest point from its
    /// middle, and the mesh's own triangles and colours are not drawn.
    std::string ball{};
    /// How much of its colours the night side of a ball whose picture is in full colour shows, in
    /// per cent (`present::mesh_model::ball_night`); none: as much as of any mesh.
    std::optional<int> ball_night{};
    /// Its coarser forms, each shown under fewer pixels than the one before it.
    std::vector<mesh_level_entry> levels{};
    /// Files of clips it plays beside its own (plain names, `.glb`), made for the same skeleton. Of
    /// two clips of a name, its own goes first, and then the file named first.
    std::vector<std::string> clips{};
    /// The looks of its face, by their names.
    std::vector<face_expression> expressions{};
    /// Its mouth (none given: found by the names of its shapes and parts, `mouth_by_names`).
    std::optional<model_mouth> mouth{};
    /// What it does for the names a room has (none given: clips of those names do).
    std::vector<model_action> actions{};
    /// What it does in flight, in the order it is laid over the model.
    std::vector<flight_move> moves{};
};

/// How the lamps of a set's meshes glow: how strongly and how far (`look`), and whether one glow
/// is drawn to each lamp (a set of triangles that meet) at its middle, in place of one to each
/// triangle (`present::glow_each_lamp`).
struct mesh_lamp_glow {
    render::glow_look look{};
    bool each_lamp = false;
    friend constexpr bool operator==(const mesh_lamp_glow&, const mesh_lamp_glow&) = default;
};

/// The meshes of one set, in order: a model's number in the game is its place in the list.
struct mesh_list {
    std::vector<mesh_entry> entries;
    mesh_lamp_glow lamp_glow{};
    /// The named moments of the clips, by the file a clip is in and its name.
    std::map<std::string, std::map<std::string, std::vector<clip_mark>, std::less<>>, std::less<>>
        marks{};
};

/// Reads a set's list from `text` (the file named `where`):
///
///     {"meshes": [{"name": "hull", "file": "hull.glb", "scale": 1.0, "radius": 50}, ...],
///      "lamp_glow": {"strength": 60, "reach": 70, "most": 12, "each": "lamp"},
///      "marks": {"hull.glb": {"Open": [{"at": 1.5, "name": "open", "sound": "effect.door"}]}}}
///
/// `scale` (above 0, at most 1000) may be left out (1); so may a mesh's `decal_gap` (0 to 1, in
/// the file's own units: 0, the default, raises no face), its `closed` (false), its `ball` and its
/// `levels` (at most `mesh_levels_most`, each `{"file": "hull_far.glb", "under": 40}` with `under`
/// 1 to 100000 and less than the one before), its `clips` (names of `.glb` files), its
/// `expressions` (`{"happy": {"smile": 100, "brows_up": 40}}`, shapes of the model in per cent) and
/// its `mouth` (`open`, `wide` and `round`, shapes of the model; `jaw`, a part of it, with `turn`;
/// `level`, 0 to 1000 per cent), and its `actions` (`{"walk": "Walk cycle", "wave": {"clip":
/// "Wave", "speed": 120, "loop": false, "blend": 10}}`, clips of the model), and its `moves` (what
/// it does in flight, a `flight_move` each: docs/modding/experimental/ship-content.md). `marks`, by
/// a
/// `.glb` file and a clip in it, is a list of moments: `at` (seconds from the clip's start), `name`
/// and, where it is heard, `sound` (a cue). `lamp_glow` may be left out, and each of its keys:
/// `strength` (0 to 100 per cent of the glow's weight, 100), `reach` (10 to 400 per cent of its
/// size, 100), `most` (0 to 1000 pixels a glow reaches at most past the lamp's own size, 0: no
/// limit) and `each` ("triangle", the default, or "lamp"). A key not named, a value of the wrong
/// kind or out of range, a file name that is not a plain `.glb`, a name used twice or more than
/// `mesh_list_most` meshes is refused, naming `where` and the place.
core::result<mesh_list> read_mesh_list_json(std::string_view text, const std::string& where);

/// The farthest a point of a mesh may be from the model's middle along an axis, in the game's units
/// (a mesh's `radius` is at most 32767 of them): what is worked out from it stays a number.
constexpr double farthest_point = 1e12;

/// The model in the glTF file `file`, which its list scales by `scale`: refused as `decode_gltf`
/// refuses it, and where a point then lies past `farthest_point`.
core::result<formats::gltf_model> read_mesh_file(std::span<const std::uint8_t> file, float scale);

/// The mouth of a model whose list tells of none: of its `shapes`, the first whose name, without
/// its case and signs, is one that tools give the shapes of speech ("mouthOpen", "jawOpen",
/// "viseme_aa"), and where it has none to open, a part called "jaw".
model_mouth mouth_by_names(const std::vector<std::string>& shapes,
                           const std::vector<std::string>& parts);

/// What of a model can be moved, from its `.glb` file with its points times `scale`: read without
/// its meshes and pictures.
core::result<model_moves> read_model_moves(std::span<const std::uint8_t> file, float scale);

/// Reads a file of the folder of the lists (`models/`) by its plain name.
using model_file_reader = std::function<core::result<core::byte_vector>(const std::string& file)>;

/// `own`, the motion of the model of `entry` of `list`, with the clips of the files it shares
/// beside its own: `own` itself where it shares none. `out` is given those clips and their marks.
/// Those of a file that cannot be read, or that was made for another skeleton, are left out, and
/// `out` told why.
std::shared_ptr<const formats::model_motion>
with_shared_clips(std::shared_ptr<const formats::model_motion> own, const mesh_list& list,
                  const mesh_entry& entry, const model_file_reader& read, model_moves& out);

/// What of the mesh `entry` of `list` can be moved, its shared clips and their marks among it. An
/// error where its own file cannot be read, which it names.
core::result<model_moves> moves_of_mesh(const mesh_list& list, const mesh_entry& entry,
                                        const model_file_reader& read);

struct mesh_alone;
/// The mesh `entry` of a list decoded, as its finest file has it. An error names its file.
core::result<std::shared_ptr<const mesh_alone>> read_mesh_alone(const mesh_entry& entry,
                                                                const model_file_reader& read);

/// The mesh of `list` called `name`, or whose number from 0 that is (null: it has none).
const mesh_entry* mesh_called(const mesh_list& list, std::string_view name);

/// A mesh decoded: its model, with the scale and radius its list gives.
struct mesh_model_entry {
    std::string name;
    formats::gltf_model model;
    float scale = 1.0f;
    int radius = 1;
};

/// One mesh of a set, decoded, with what its list says of it.
struct mesh_alone {
    mesh_entry entry;
    formats::gltf_model model;
};

/// The meshes of one set, decoded, in the list's order.
struct mesh_set {
    std::vector<mesh_model_entry> models;
};

/// The catalogue of models that stands for `list` where the game asks for one: an object for each
/// mesh, with one level of detail that has the mesh's radius and draws nothing itself, so that the
/// screens that size a model or choose one by its place find it there, and the painter draws the
/// mesh found by the catalogue's `name` and the object's number. Never null.
std::shared_ptr<const formats::model_catalog> stand_in_catalog(const mesh_list& list,
                                                               const std::string& name);

} // namespace starspeed::games::supply
