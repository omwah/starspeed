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
#include "games/common/combat/fight_object.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/flight/radar.h"
#include "games/common/flight/sky.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/fight_view_shapes.h"
#include "games/common/screens/fight_view_wide.h"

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

/// The bodies of a system as bodies of the fight's space, in the order they are placed (the world,
/// its still mesh, the sun): each by its mesh in the set `set`, its size in whole units, its place
/// in fine units from where the ship starts, its attitude (Q30, rows the world's axes, columns
/// right, nose, up), how long a turn takes (0: none), whether ships are kept out of it, and the
/// way its light comes from (world axes, used unless `eye_lit`). `list_radius` is the mesh's
/// radius in model units. The fight must allow them (`scenery_bodies`) or they are not placed.
struct wide_scenery_bodies {
    struct item {
        int mesh = 0, list_radius = 100;
        std::int32_t radius = 0;
        std::array<std::int32_t, 3> at{};
        std::array<std::int32_t, 9> facing{};
        int turn_seconds = 0;
        std::int32_t mass = 0; ///< what it weighs for gravity (mass units; 0: nothing)
        /// Its mark on the radar where the radar marks bodies: 0 none, 1 a dot, 2 the blip of a
        /// ship; in `radar_colour` (a colour of the palette; -1: the radar's own).
        int radar = 0, radar_colour = -1;
        bool solid = true, eye_lit = true;
        std::array<double, 3> light{0, 0, 1};
        /// Its hit boxes in the model's frame (empty: a sphere of its radius), and the place on
        /// it where the ship can dock (the terms are `dock_spec`'s).
        std::vector<combat::hit_box> hull;
        int hull_unit = 1; ///< each number of `hull` is this many units
        struct dock_item {
            std::array<int, 3> at{}, turn{};
            int tolerance = 20, approach = 80, speed = 2, lined = 2048, hold = 15;
            std::string docked; ///< what the console says on docking here (empty: the usual)
        };
        std::optional<dock_item> dock;
        /// What the scripts call it: `sys.world`, `sys.world_still`, `sys.second` or `sys.sun`
        /// (told as its docking place is used, and the name a 3D scene gives it).
        std::string id;
    };
    std::string set;
    std::vector<item> items;
};

/// The world and the sun of the system at their true size and distance, as bodies of the fight's
/// sky (`sky_bodies` of the fight's numbers must allow them, else they are not placed and the
/// bodies are as without): each by its mesh in the set `wide_scenery_bodies::set`, its size and
/// place in whole units (the place from where the ship starts), its attitude (as
/// `wide_scenery_bodies` has it), how long a turn takes (0: none), the way its light comes from
/// (unless `eye_lit`), what it weighs for gravity (`mass` times 2^`mass_shift`) and the colour of
/// its dot on the radar (a colour of the palette; -1: the radar's own). They are drawn by their
/// direction and angular size from the eye, in the ships' own pass, behind everything.
struct wide_sky_bodies {
    struct item {
        int mesh = 0, list_radius = 100;
        std::int64_t radius = 0;
        std::array<std::int64_t, 3> at{};
        std::array<std::int32_t, 9> facing{};
        int turn_seconds = 0;
        std::uint64_t mass = 0;
        int mass_shift = 0, radar_colour = -1;
        bool radar = true; ///< marked on the radar where it marks bodies
        bool eye_lit = true;
        std::array<double, 3> light{0, 0, 1};
        /// What the scripts call it: `sys.world`, `sys.world_still` or `sys.sun`.
        std::string id;
    };
    std::vector<item> items;
};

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
    present::model_painter* painter_;
    cockpit_compositor* compositor_;
    wide_view_assets assets_;
    std::vector<flight::sky::mark> sky_marks_;
    std::vector<flight::dust::speck> dust_specks_;
    std::vector<seen_wide> drawn_things_;
};

} // namespace starspeed::games::screens
