#pragma once
// The pictures of a room's people and things that are 3D models, painted anew as they move: each is
// then drawn as the picture of a sprite is, in the same order, behind the same walk-behinds, over
// its shadow and in the light of the room's lamps. They are painted on the processor, with a
// graphics card or without, so that a room looks the same on both.

#include "content/content.h"
#include "games/common/screens/sprite_colour.h"
#include "games/wide/present/figure_painter.h"
#include "games/wide/room/full_colour.h"
#include "games/wide/room/room_director.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace starspeed::games::room {

/// How they are painted: so many pixels to a unit of the room, and in the palette `entries` alone,
/// with hard edges (none: in all colours, with soft ones).
struct live_look {
    int per_unit = 1;
    const content::palette* entries = nullptr;
};

class live_pictures {
public:
    /// A picture ready to draw, its corner at (`x`, `y`) of the room and `w` by `h` units large
    /// (null: nothing of it is seen).
    struct placed {
        const content::image* picture = nullptr;
        int x = 0, y = 0, w = 0, h = 0;
    };
    /// Paints the objects `which` of the room `d`, those that are not as they were last painted:
    /// several at once, where the machine has the processors for it. Where more than `at_ease` have
    /// changed they take turns, and one that moves is painted every second tick, so that a full
    /// room costs about half as much (each is where it is at every tick all the same).
    void prepare(const director& d, const std::vector<int>& which, const live_look& look);
    /// The picture of the object `index` in `light`, which was prepared.
    placed of(const director& d, int index, const screens::sprite_light& light,
              const live_look& look);
    /// How many pictures the last `prepare` painted (for tests and measurements).
    int painted() const { return painted_; }

    /// So many are painted at every tick.
    static constexpr int at_ease = 4;

private:
    /// A model as it stands, and where: what its picture is made from.
    struct stood {
        std::shared_ptr<const model_figure> of;
        present::model_pose pose;
        std::optional<scene3d::hold_order> held; ///< by the piece `by`
        int by = -1;
        bool operator==(const stood&) const = default;
    };
    struct key {
        std::vector<stood> pieces; ///< the figure, and then what it holds
        present::figure_view view;
        bool operator==(const key&) const = default;
        /// Whether `other` is of the same models in the same hands, standing in another way.
        bool same_things(const key& other) const;
    };
    struct kept {
        key made_of;
        bool made = false;
        int per_unit = 0;
        std::int64_t tick = 0; ///< when it was painted
        /// The room as it was from there, in pixels from the figure's origin (`figure_view`).
        std::array<int, 4> room{};
        present::figure_painter painter;
        std::vector<present::posed_mesh> posed;
        present::figure_picture picture;
        /// That in the light it was last drawn in, and in the palette's entries.
        std::uint64_t version = 0, lit_version = 0;
        screens::sprite_light light;
        bool in_entries = false;
        content::image shown;
    };
    static std::array<int, 4> room_about(const director& d, int index, int per_unit);
    key key_of(const director& d, int index, int per_unit) const;
    void paint(kept& one, const figure_light& light, int per_unit) const;
    /// The pictures on a model's surfaces, which all who wear it share.
    struct surfaces {
        std::shared_ptr<const present::mesh_model> mesh;
        std::vector<present::picture_levels> pictures;
    };
    std::map<const present::mesh_model*, surfaces> surfaces_;
    std::map<int, std::unique_ptr<kept>> kept_;
    std::optional<nearest_entries> entries_;
    int painted_ = 0;
};

} // namespace starspeed::games::room
