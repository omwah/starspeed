#pragma once
// The painter of the wide world's view: the sky and the dust, the bodies (ships, shots, blasts,
// struck shields as their boxes), the bodies of the system's scenery and of its sky as meshes,
// the beams and the ray, and the radar's marks, drawn from the eye of any body of a
// `combat::wide_fight`. It draws whatever world it is given: the fight's, which the cockpit
// (`combat_screen`) draws through it, or a world no fight runs, whose bodies are placed by hand.
// It reads the world and changes nothing of it but what a look counts down (`look_from_wide`):
// the picture's own state (where the dust was last moved, the mesh layer, which view is shown)
// is the caller's.

#include "formats/original/model.h"
#include "games/common/combat/hit_boxes.h"
#include "games/common/flight/radar.h"
#include "games/common/flight/sky.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/fight_view_shapes.h"
#include "games/common/screens/scenery_bodies.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/screens/fight_view_wide.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace starspeed::render {
class renderer;
}

namespace starspeed::games::screens {

class burst_effects;
class cockpit_compositor;

/// What the painter draws a world with. Nothing here is owned: each points at what the caller
/// keeps for as long as the painter draws.
struct wide_view_assets {
    /// The model catalogues, by the high byte of a body's model number (its low seven bits are
    /// the object in the catalogue). A fight has the player's ships at 0 and the met species'
    /// fleet at 1; a number whose high byte is past the table is drawn from the catalogue at 0.
    std::vector<const formats::model_catalog*> catalogs;
    /// The solid box a struck shield shows in place of a ship, and the boxes of each ship's shape,
    /// those of the species `box_species`.
    const formats::model_catalog* shield_box = nullptr;
    const combat::hit_boxes* boxes = nullptr;
    int box_species = 0;
    /// The species whose boxes the models of the files 2 and up have (`box_species` is file 1's).
    std::vector<int> box_allies;
    int box_species_of(std::uint16_t model) const;
    /// The boxes of the body at an index of the world, in place of `boxes` (null: `boxes`'s for
    /// the body's model and `box_species`): a world whose model numbers are not a fight's.
    std::function<const std::vector<combat::hit_box>*(int index)> boxes_of;
    /// The sky, the dust, the streaks, the glare's colour, square pixels, the target's mark.
    const cockpit_layout* layout = nullptr;
    /// What draws the meshes (null: the original's painter, which draws no scenery).
    const present::presentation* presentation = nullptr;
    /// The scenery's and the sky's bodies, and the place in the world of each (-1: not placed):
    /// the index of each of `scenery_bodies->items` among the world's bodies, and the place of
    /// each of `scenery_sky->items` in the world's sky.
    const wide_scenery_bodies* scenery_bodies = nullptr;
    const wide_sky_bodies* scenery_sky = nullptr;
    const std::vector<int>* scenery_index = nullptr;
    const std::vector<int>* sky_index = nullptr;
    /// The bursts a pack's effects show a body's end with: a blast they cover has no models
    /// (null: every blast is drawn as its models).
    const burst_effects* bursts = nullptr;

    /// The catalogue a body of `model` is drawn from (null where the table has none there).
    const formats::model_catalog* catalog_of(std::uint16_t model) const;
    /// Where the view has a sun (`view3d::sun`): how much of it reaches a thing seen, 0 to 1, or
    /// none where the thing keeps its own light. Asked of the ships and of the scenery's second
    /// body; never of a world or a sun. Empty: every thing keeps its own light.
    std::function<std::optional<float>(const seen_wide&)> sunlit;
    /// How far the lamps of a ship seen are turned down, in the order of its model's lamps
    /// (`present::draw_object::lamps`). Empty: none is.
    std::function<present::lamp_levels(const seen_wide&)> lamps;
    /// How the model of a body seen stands (none: as its file leaves it). Empty: all do.
    std::function<std::optional<present::model_pose>(const seen_wide&)> pose;
    /// The same of a body of the scenery.
    std::function<std::optional<present::model_pose>(const seen_wide&)> scenery_pose;
};

/// What the view of an eye holds in a frame: the things in view (farthest first), the beams, and a
/// ray's shape or the glare of one.
struct wide_look {
    std::vector<seen_wide> seen;
    std::vector<beam_shape> beams;
    bool glare = false; ///< a ray did its harm: the whole view flares
    std::optional<beam_shape> ray;
};

/// What is drawn of a look (see `wide_look`), read where it is kept.
struct wide_look_drawn {
    std::span<const seen_wide> seen;
    std::span<const beam_shape> beams;
    const beam_shape* ray = nullptr;
    bool glare = false;
};

/// How much nearer, and as much smaller, a body of scenery of `radius` units whose middle is
/// `away` units from the eye is drawn, so that all of it is within 60,000 units (1: where it is).
inline double scenery_nearer(double away, double radius) {
    const double reach = away + radius;
    return reach > 60000.0 ? 60000.0 / reach : 1.0;
}

/// The sky and the dust a view is drawn with, and how they are placed in this picture.
struct wide_sky_layers {
    const flight::sky* sky = nullptr;   ///< none, or one with no stars: no sky
    const flight::dust* dust = nullptr; ///< none, or one with no specks: no dust
    std::span<const std::uint8_t> sky_colours, dust_colours;
    /// How much of each star's push is drawn as a line (see `combat_screen::streak_percent`).
    int streak_percent = 0;
    /// The way the stars stream from, in the world's axes (each part within 2^22 either way), in
    /// place of what the body of the view does (its motion, or its nose); none: the body's own.
    /// A world no fight runs has bodies with no speed of their own: its caller says how they go.
    std::optional<std::array<std::int32_t, 3>> going;
    /// Where the specks are seen from, from where they were last moved about (see
    /// `flight::dust::project`: `shift` whole units, `beyond` fine ones).
    std::array<int, 3> dust_shift{};
    std::array<std::int32_t, 3> dust_beyond{};
};

class wide_view_painter {
public:
    /// Draws with `painter` (the meshes) and `compositor` (the sky and the dust), which must
    /// outlive it.
    wide_view_painter(present::model_painter& painter, cockpit_compositor& compositor)
        : painter_(&painter), compositor_(&compositor) {}

    void set_assets(wide_view_assets assets) { assets_ = std::move(assets); }
    const wide_view_assets& assets() const { return assets_; }

    /// What the view of `eye` holds now, through `window` (its last column and row are those the
    /// beams and the ray are cut to): `look_from_wide` with `tipped`, `advance` and `parts`, the
    /// beams, and the ray where `chance` is given (it draws the ray's edge and place; see
    /// `ray_shape_wide`) or the glare where the ray struck the body whose view it is.
    wide_look look(combat::wide_fight& fight, int eye, const space3d::view_window& window,
                   tipped_ships tipped, bool advance, bool parts,
                   const std::function<int(int)>* chance) const;

    /// The sky and the dust as the view of `eye` sees them, over the part of the compositor's
    /// picture at `left`, `top`, `w` by `h`, through a picture plane `focal` away.
    void draw_sky(const combat::wide_fight& fight, int eye, const wide_sky_layers& layers, int left,
                  int top, int w, int h, int focal);

    /// The things of `seen` drawn from `eye` into `target` through `view` (its camera the view's
    /// of `eye`): the models in their places, the shields as their boxes, the bodies of the
    /// scenery and of the sky as meshes, then the beams, the ray and the glare over `window`.
    /// Every body but those of the scenery and the sky is drawn `held_back` units further along
    /// the world's y (the way in from the drive); `plain` draws the models without shading. Where
    /// `after` is given it is called after each body's model is drawn, with the body, the model as
    /// it was drawn and the painter, in the same pass: what it draws there is hidden by what is
    /// nearer and hides what is farther, as the models do.
    using body_drawn =
        std::function<void(const seen_wide&, const present::draw_object&, present::model_painter&)>;
    void draw_objects(const combat::wide_fight& fight, int eye, const present::view3d& view,
                      const present::paint_target& target, const wide_look_drawn& seen,
                      const space3d::view_window& window, int held_back, bool plain,
                      const body_drawn* after = nullptr);

    /// A body of the scenery, and one of the sky, as meshes (see the .cpp), with the painter
    /// begun.
    void draw_scenery_body(const seen_wide& item, const flight::matrix& camera);
    void draw_sky_body(const seen_wide& item, const flight::matrix& camera);

    /// What the radar marks seen from `eye`: every body but the viewer's own and those no radar
    /// sees, `target` among them in the target mark's colour where the layout has the mark, and
    /// where `radar` marks bodies the scenery's and the sky's. The target mark is
    /// `mark_layout`'s where it is given (a cockpit of a 3D scene), the assets' layout's otherwise.
    std::vector<flight::radar::contact_wide>
    radar_marks(const combat::wide_fight& fight, int eye, int target, const flight::radar& radar,
                const cockpit_layout* mark_layout = nullptr) const;

    /// Puts the sky's and the dust's colours, where the layout gives them, in the palette.
    void apply_sky_colours(render::renderer& r) const;

    /// What the last picture drew: the stars and the specks as they were placed, and the bodies,
    /// the sky and the scenery as they were placed and turned (for tests).
    const std::vector<flight::sky::mark>& drawn_stars() const { return sky_marks_; }
    const std::vector<flight::dust::speck>& drawn_dust() const { return dust_specks_; }
    const std::vector<seen_wide>& drawn_things() const { return drawn_things_; }

private:
    /// Marks `drawn` as lit by the view's sun where the assets say `item` is.
    void light_by_sun(const seen_wide& item, present::draw_object& drawn) const;

    present::model_painter* painter_;
    cockpit_compositor* compositor_;
    wide_view_assets assets_;
    std::vector<flight::sky::mark> sky_marks_;
    std::vector<flight::dust::speck> dust_specks_;
    std::vector<seen_wide> drawn_things_;
};

} // namespace starspeed::games::screens
