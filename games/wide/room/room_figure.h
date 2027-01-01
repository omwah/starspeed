#pragma once
// A person or a thing of a room that is a 3D model and not a sprite (`"costume": "ships:marine"`).
// To the room's rules it is a sprite: `figure_of_model` gives it a sheet with no pictures, whose
// tags are the model's clips by the names a room has for them, each for all eight ways it may face,
// timed in whole ticks, with the clips' marks as events and the box it stands in as every frame.
// So everything a room does with a sprite (states, tags waited for, the pointer, the place of
// words) it does with a model, in the same code. What a sprite has not, the turn it is at, the clip
// it is coming from, its face and what it holds, is in `live_state`, in whole numbers too; the
// picture is made from that alone (live_pictures.h).

#include "core/error.h"
#include "games/common/animation/speech.h"
#include "games/common/animation/sprite.h"
#include "games/common/present/model_pose.h"
#include "games/common/supply/content_source.h"
#include "games/common/supply/model_moves.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/room/people_look.h"
#include "games/wide/room/room_set.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/scene3d/scene3d_track.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::room {

/// How a room asks for a model: as its camera sees it, and how its object has it.
struct figure_ask {
    camera_record camera;
    model_record as;
};

/// A model as the objects of a room have it: what does not change as it plays.
struct model_figure {
    /// One thing it does.
    struct action {
        std::string clip;        ///< (empty: it stands as its file leaves it)
        std::int64_t length = 0; ///< the clip's, in millionths of a second
        bool backwards = false;
        int ticks = 1; ///< how long it takes to go through it
        int blend = 0; ///< ticks it takes to come to it
        int first = 0; ///< its first frame of the sheet
        /// The sounds of its marks, by the frame of the sheet they are heard at.
        std::vector<std::pair<int, std::string>> sounds;
    };
    /// A tag of the sheet: an action, and the way it is seen to face (none: as it does).
    struct tagged {
        int action = 0;
        std::optional<facing> way;
    };
    std::shared_ptr<const animation::sprite_sheet> sheet;
    std::vector<action> actions;
    std::vector<tagged> tags; ///< as the sheet's, in its order
    std::shared_ptr<const supply::model_moves> moves;
    std::shared_ptr<const present::mesh_model> mesh;
    /// The point of the model that is put at its place in the room, in the mesh's axes, and the
    /// room's units to one of the model's at a scale of 100 percent.
    std::array<double, 3> origin{};
    double per_unit = 1;
    figure_shape shape; ///< what its shadow and the light on it go by

    /// How far into the action `a` it is `gone` ticks after it began, in seconds of the clip.
    double seconds(int a, int gone) const;
};

/// The model whose mesh is `mesh` and which can move as `moves` says, as a room that asks for it so
/// has it. An error where there is nothing of it to draw.
core::result<std::shared_ptr<const model_figure>>
figure_of_model(std::shared_ptr<const present::mesh_model> mesh,
                std::shared_ptr<const supply::model_moves> moves, const figure_ask& ask);

/// How a sprite's name in a room says that it is a model of a set: "ships:marine".
bool names_model(std::string_view sprite);

/// What a room seen through `camera` asks of the model that `object` is.
figure_ask asked_by(const camera_record& camera, const object_record& object);

/// The models of a game as its rooms ask for them, each read once for as long as this lives.
class figure_store {
public:
    /// A mesh of a set as its list has it (null: the set has none of that name), and its moves.
    struct source {
        std::shared_ptr<const supply::mesh_alone> mesh;
        std::shared_ptr<const supply::model_moves> moves;
    };
    using reader =
        std::function<core::result<source>(const std::string& set, const std::string& mesh)>;
    explicit figure_store(reader read) : read_(std::move(read)) {}
    /// The models of a game's content, which outlives it.
    explicit figure_store(const supply::content_source& content);
    /// Those of a folder of lists (`models/`), whose files `read` reads by their plain names.
    explicit figure_store(
        std::function<core::result<core::byte_vector>(const std::string& file)> read);
    /// The model called `name` as a room that asks for it so has it, or why it cannot.
    core::result<std::shared_ptr<const model_figure>> find(const std::string& name,
                                                           const figure_ask& ask);

private:
    struct read_model {
        std::shared_ptr<const present::mesh_model> mesh;
        std::shared_ptr<const supply::model_moves> moves;
    };
    core::result<read_model> read(const std::string& name) const;
    reader read_;
    std::map<std::string, core::result<read_model>> models_;
    struct made {
        std::string name;
        figure_ask ask;
        std::shared_ptr<const model_figure> figure;
    };
    std::vector<made> made_;
};

/// The turn of a figure that faces a way: 0 to the viewer, a quarter to the picture's right.
scene3d::angle turn_of(facing way);
/// The way nearest to a turn.
facing way_of(scene3d::angle turn);

/// What a figure says. (Not a part of `live_state`: a class cannot use the defaults of a class in
/// it before its own end, and clang holds to that.)
struct spoken_words {
    animation::spoken_line line;
    std::int64_t words = 0; ///< the line's number in the room
    std::int64_t until = 0;
};

/// What a figure that is a model has beside what a sprite has, as it stands now.
struct live_state {
    std::shared_ptr<const model_figure> of;

    /// An action it comes from: how far into it it was as it was left, and when that was.
    struct left_action {
        int action = 0, gone = 0;
        std::int64_t at = 0;    ///< the tick it was left
        std::int64_t begun = 0; ///< the tick it began itself, for how far it had been come to
        int blend = 0;
    };
    std::vector<left_action> from; ///< the oldest first
    int action = -1;               ///< the one it plays (-1: none yet)
    std::int64_t begun = 0;        ///< the tick it began to come to it
    int blend = 0;

    /// Its turn: from one to another, the short way round.
    scene3d::angle turn_from{}, turn_to{};
    std::int64_t turn_begun = 0, turn_ticks = 0;

    std::vector<scene3d::shape_track> shapes; ///< of its face
    std::optional<spoken_words> says;
    std::optional<scene3d::hold_order> held; ///< what holds it

    scene3d::angle turn_at(std::int64_t now) const;
    /// It turns to `to` from as it stands at `now`, at once or as fast as a person does.
    void turn_toward(scene3d::angle to, std::int64_t now, bool at_once = false);
    /// The action `next` begins at `now`, `gone` ticks into the one there was.
    void play(int next, int gone, std::int64_t now);
    /// What has been left for good by `now` is let go of.
    void settle(std::int64_t now);
};

/// How the model stands at the tick `now`, `gone` ticks into the action it plays.
present::model_pose pose_of(const live_state& state, int gone, std::int64_t now);

} // namespace starspeed::games::room
