#pragma once
// The 3D view's picture: the ships of an encounter with their real models, drawn by the game's own
// 3D scenes from a camera the view puts where it likes. A scene of the studio's own (no file of
// the pack's) is played on a stage; each picture moves its bodies to where they are asked for.

#include "content/content.h"
#include "core/error.h"
#include "engine/render/gpu_surface.h"
#include "games/common/supply/body_layout.h"
#include "studio/core/project.h"
#include "studio/window/stage.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

/// A ship of the picture. `species` and `kind` are empty for the player's.
struct layout_ship {
    std::string species, kind;
    std::array<int, 3> place{};
    int heading = 0, pitch = 0; ///< 65536 to a turn
    bool shown = true;
    friend bool operator==(const layout_ship&, const layout_ship&) = default;
};

/// What one picture shows: the player's ship first, then the others in the encounter's order.
struct layout_shot {
    std::vector<layout_ship> ships;
    std::array<int, 3> eye{}, aim{0, 1000, 0};
    int fov = 50; ///< degrees across
    bool cockpit =
        false; ///< from the pilot's seat of the first ship: `eye`, `aim` and `fov` say nothing
    friend bool operator==(const layout_shot&, const layout_shot&) = default;
};

/// A body of the star system: its name in the game (`sys.world`...), where it is from the
/// encounter's origin and its radius, in units.
struct layout_body {
    std::string id;
    std::array<double, 3> at{};
    double radius = 0;
};

/// The pilot's view as the game has it: where the eye is from the ship's middle, along the ship's
/// own axes, and the part of the picture the view fills.
struct layout_cockpit {
    std::array<double, 3> eye{};
    stage::window through;
};

/// Where the pictures from behind the player's ship are seen from, along the ship's own axes.
struct layout_behind {
    std::array<double, 3> at{}, look_at{};
    int fov = 45;
};

class layout_scene {
public:
    /// The pictures kept beside each other: each view's own.
    static constexpr int most_views = 4;

    /// The star system `system` of the pack (empty: none) with no ship in it, each body named in
    /// `moved` at that place. `gpu` draws the pictures (null: software).
    static core::result<std::unique_ptr<layout_scene>>
    open(const project& pack, const std::string& system, const games::supply::body_places& moved,
         std::shared_ptr<render::gpu_surface> gpu);
    ~layout_scene();
    layout_scene(const layout_scene&) = delete;
    layout_scene& operator=(const layout_scene&) = delete;

    /// The picture of `shot` for the view `view` (null: it could not be drawn, and `trouble` says
    /// why). Good until the next call for that view; drawn again only where the shot has changed,
    /// which `drawn` counts.
    const content::image* picture(const layout_shot& shot, int view = 0);
    int drawn(int view = 0) const;
    /// How long the last picture drawn took, in milliseconds.
    double took() const;
    /// The view from the seat (found by drawing it once; none: `trouble` says why).
    const std::optional<layout_cockpit>& cockpit();
    /// The pack's own view from behind its ship, the `chase` of its `layouts/cinematic.json`; a
    /// pack without one has it behind and above a ship of the radius `size`.
    layout_behind behind(int size) const;
    const std::string& trouble() const;
    /// The system's sun and worlds, known once a picture has been drawn.
    const std::vector<layout_body>& bodies() const;
    /// How tall a pixel of the picture is (1: square).
    double squash() const;
    /// The model `<set>:<number>` a species' kind of ship is drawn with (empty: not known).
    std::string model(const std::string& species, const std::string& kind) const;

private:
    struct state;
    explicit layout_scene(std::unique_ptr<state> held);
    std::unique_ptr<state> state_;
};

} // namespace starspeed::studio
